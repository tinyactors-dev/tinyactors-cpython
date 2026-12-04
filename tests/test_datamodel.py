"""The "python" datamodel (AGENTS.md, "The "python" datamodel"): the
session's scope, the rewrite, _event, capture and In()."""

import signal
import unittest

import tinyactors
from support import APP, Logs, find, fixture, host_with, load, text


def run(document, events=(), params=None, processors=None):
    """Spawn the chart, send it the events, run until idle: its logs."""
    logs = Logs()
    host = host_with([("c.scxml", document)], processors, log=logs)
    session = host.spawn(host.chart("c"), params=params)
    for event in events:
        host.send(session, *event) if isinstance(event, tuple) else host.send(session, event)
    host.run_until_idle()
    host.close()
    return logs


class Scope(unittest.TestCase):
    def test_an_undeclared_location_is_error_execution(self):
        logs = run(fixture("test_datamodel/undeclared-location.python.scxml"), ["go"])
        self.assertEqual(logs.labelled("n"), ["0"])  # the rest of the block did not run

    def test_foreach_declares_variables_and_a_script_names_its_own(self):
        """A <foreach>'s item and index are the chart's variables, None
        until set (SCXML 4.6), and hibernate with the rest; a name a
        <script> assigns that the chart does not declare is the script's
        own, gone when it returns."""
        logs, store = Logs(), tinyactors.MemoryStore()
        with host_with([("c.scxml", fixture("test_datamodel/declared.python.scxml"))], log=logs, store=store) as host:
            session = host.spawn(host.chart("c"))
            host.run_until_idle()
            store.save(session.id, host.hibernate(session))
            host.send(session, "report")
            host.send(session, "seen")
            host.run_until_idle()
        self.assertEqual(logs.labelled("before"), ["[None, None]"])
        self.assertEqual(logs.labelled("after"), ["[4, 20, 1]"])
        self.assertEqual(logs.labelled("report"), ["[4, 20, 1]"])
        self.assertEqual(len(logs.labelled("error")), 1)
        self.assertIn("seen is not declared", logs.labelled("error")[0])

    def test_a_script_in_a_transition_runs_again(self):
        """A <script> in executable content runs at each execution, on both
        datamodels, as a function body: on quickjs its let, const and class
        are its own at each run; on "python" a name it assigns that the
        chart does not declare (k) is its own, and a declared one (n) the
        session's."""
        scripts = {
            "python": ("<script>k = n + 1\nn = min(k, 2)</script>", "<script>n = 0</script>", "f'{n}'"),
            "ecmascript": ("<script>let k = n + 1; const c = Math.min(k, LIMIT); class K {} n = c;</script>",
                           "<script>const LIMIT = 2;</script>", "'' + n"),
        }
        for datamodel, (script, top, report) in scripts.items():
            with self.subTest(datamodel=datamodel):
                document = ("<scxml xmlns='http://www.w3.org/2005/07/scxml' datamodel='%s' name='c' initial='s'>"
                            "<datamodel><data id='n' expr='0'/></datamodel>%s<state id='s'>"
                            "<transition event='go'>%s<log label='n' expr=\"%s\"/></transition>"
                            "<transition event='error.execution'><log label='error' expr=\"'error'\"/></transition>"
                            "</state></scxml>") % (datamodel, top, script, report)
                logs = run(document, ["go", "go", "go"])
                self.assertEqual(logs.labelled("n"), ["1", "2", "2"])
                self.assertEqual(logs.labelled("error"), [])

    def test_a_def_in_a_script_refuses_the_chart_at_its_line(self):
        with self.assertRaises(tinyactors.UnsupportedError) as raised:
            host_with([("c.scxml", fixture("test_datamodel/script-defs.python.scxml"))])
        self.assertIn("chart `c` (c.scxml), the <script> at line 6, line 2 of its text: def is not allowed",
                      str(raised.exception))
        self.assertIn("module", str(raised.exception))

    def test_error_execution_says_why(self):
        """The data of an error.execution the chart's code raised:
        {"reason": "exception", "message": "Type: text"}; none for a failure
        the host decides (an unknown <send> type)."""
        document = ("<scxml xmlns='http://www.w3.org/2005/07/scxml' datamodel='python' name='c' initial='s'>"
                    "<datamodel><data id='x' expr='0'/></datamodel><state id='s'>"
                    "<transition event='go'><script>x = 1 // 0</script></transition>"
                    "<transition event='type'><send event='x' type='urn:nosuch'/></transition>"
                    "<transition event='error.execution'><log label='why' expr=\"_event.data\"/></transition>"
                    "</state></scxml>")
        logs = run(document, ["go", "type"])
        why = logs.labelled("why")
        self.assertEqual(len(why), 2)
        self.assertTrue(why[0].startswith("{'reason': 'exception', 'message': 'ZeroDivisionError: "), why[0])
        self.assertEqual(why[1], "None")

    def test_a_system_variable_is_read_only(self):
        for location in ("_sessionid", "_event", "_name"):
            with self.subTest(location=location):
                document = load("test_datamodel/read-only.python.scxml")
                find(document, ".//assign").set("location", location)
                logs = run(text(document), ["go"])
                self.assertEqual(logs.labelled("e"), ["refused"])

    def test_comprehensions_see_session_variables(self):
        logs = run(fixture("test_datamodel/comprehensions.python.scxml"))
        self.assertEqual(logs.lines, [("l", "[10, 20]"), ("g", "23"), ("f", "10-2")])

    def test_refused_constructs_are_error_execution(self):
        for expression in ("lambda: 1", "__import__('os')", "open('x')", "k.__class__", "(y := 1)"):
            with self.subTest(expression=expression):
                document = load("test_datamodel/refused-construct.python.scxml")
                find(document, ".//log[@label='v']").set("expr", expression)
                logs = run(text(document))
                self.assertEqual(logs.labelled("e"), ["refused"])
                self.assertEqual(logs.labelled("v"), [])

    def test_a_blob_or_snapshot_holding_a_name_the_chart_does_not_declare_is_refused(self):
        """What a script assigned was the session's before scripts were
        function bodies: a blob or a snapshot holding such a name is refused
        (InvalidError, TA_ERROR_INVALID), naming it. One is made here by
        renaming the variable `marker` in the bytes."""
        with tinyactors.compile_charts([("c.scxml", fixture("test_datamodel/marker.python.scxml"))]) as compiled:
            image = compiled.image
        with tinyactors.Host(image, system="t", datamodels={"python": {}}) as host:
            actor = host.spawn("c")
            host.run_until_idle()
            blob = host.hibernate(actor.id)
            with self.assertRaises(tinyactors.InvalidError) as raised:
                host.wake(actor.id, blob.replace(b"marker", b"marked"))
            self.assertIn("the blob holds the variable `marked`", str(raised.exception))
            host.wake(actor.id, blob)
            host.run_until_idle()
            snapshot = host.snapshot()
        messages = []
        at = snapshot.find(b"marker")
        while at >= 0:  # the image holds the name too: the datamodel's state is one of them
            try:
                tinyactors.Host.restore(snapshot[:at] + b"marked" + snapshot[at + 6:], image, system="t",
                                        datamodels={"python": {}}).close()
            except tinyactors.InvalidError as error:
                messages.append(str(error))
            at = snapshot.find(b"marker", at + 1)
        self.assertTrue(any("the snapshot holds the variable `marked`" in message for message in messages), messages)

    def test_params_override_data(self):
        logs = run(fixture("test_datamodel/params.python.scxml"), params={"n": 7})
        self.assertEqual(logs.labelled("n"), ["7"])

    def test_content_that_is_no_expression_is_text(self):
        logs = run(fixture("test_datamodel/content-text.python.scxml"))
        self.assertEqual(logs.lines, [("t", "hello world"), ("l", "[1, 2]")])

    def test_system_variables(self):
        logs = run(fixture("test_datamodel/system-variables.python.scxml"))
        self.assertEqual(logs.labelled("n"), ["c"])
        self.assertEqual(logs.labelled("s"), ["1"])
        self.assertIn("scxml", logs.labelled("p")[0])


class Events(unittest.TestCase):
    def test_event_fields(self):
        logs = run(fixture("test_datamodel/event-fields.python.scxml"), [("go", {"k": 1})])
        self.assertEqual(logs.labelled("e"), ["('go', 'external', None, {'k': 1})"])

    def test_event_is_immutable(self):
        logs = run(fixture("test_datamodel/event-immutable.python.scxml"), ["go"])
        self.assertEqual(logs.labelled("e"), ["refused"])

    def test_in_and_foreach(self):
        logs = run(fixture("test_datamodel/in-foreach.python.scxml"))
        self.assertEqual(logs.lines, [("in", "(True, False)"), ("t", "8")])

    def test_captured_data_is_a_copy(self):
        got = []

        def processor(send):
            got.append(send.data)

        run(fixture("test_datamodel/captured-data.python.scxml"), processors={APP: processor})
        self.assertEqual(got, [{"v": [1, 2, 3]}])  # the session's later change is not seen

    def test_a_value_outside_the_table_does_not_cross(self):
        logs = run(fixture("test_datamodel/outside-table.python.scxml"), processors={APP: lambda send: None})
        self.assertEqual(logs.labelled("e"), ["refused"])


class Interrupts(unittest.TestCase):
    def test_a_base_exception_is_error_execution_and_raised_after_the_run(self):
        document = fixture("test_datamodel/endless-script.python.scxml")
        logs = Logs()
        host = host_with([("c.scxml", document)], log=logs)
        session = host.spawn(host.chart("c"))
        host.send(session, "go")

        class Stop(KeyboardInterrupt):
            pass

        def interrupt(number, frame):
            raise Stop()

        previous = signal.signal(signal.SIGALRM, interrupt)
        try:
            signal.setitimer(signal.ITIMER_REAL, 0.05)
            with self.assertRaises(Stop):
                host.run_until_idle()
        finally:
            signal.setitimer(signal.ITIMER_REAL, 0)
            signal.signal(signal.SIGALRM, previous)
        host.run_until_idle()
        self.assertEqual(logs.labelled("e"), ["execution"])
        host.close()


if __name__ == "__main__":
    unittest.main()
