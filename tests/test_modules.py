"""Host(..., modules=): the logic a "python" chart calls. pricing.total(x)
runs pricing.total(session, x), the session a view for the call."""

import pathlib
import types
import unittest

import tinyactors
from support import Logs, fixture, host_with

CONFIG = {"system": {"ticksPerSecond": 1000}}


def image(*paths):
    sources = [(path.split("/")[-1].split(".")[0] + ".scxml", fixture(path)) for path in paths]
    with tinyactors.compile_charts(sources) as compiled:
        return compiled.image


class Pricing:
    """A module: a class whose public attributes that are plain functions
    are its functions."""
    kept = []
    host = None

    def total(session, items, rate=1):
        items.append({"sku": "C-3", "price": 1000})  # a copy: the chart's items stay two
        session.discount = session.discount * 2       # a declared variable, written
        return sum(item["price"] for item in items[:2]) * rate - session.discount + session.In("open")

    def keep(session):
        Pricing.kept.append(session)
        return session.total

    def write_undeclared(session):
        session.undeclared = 1

    def read_event(session):
        return session._event

    def price(session, item):
        return item["price"]

    def later(session):
        async def coroutine():
            return 1
        return coroutine()

    def call_host(session):
        Pricing.host.spawn("order")


def run(*events, modules=None):
    logs = Logs()
    with host_with([("order.scxml", fixture("test_modules/order.python.scxml"))], log=logs,
                   modules={"pricing": Pricing} if modules is None else modules) as host:
        Pricing.host = host
        actor = host.spawn("order")
        for event, data in events:
            actor.send(event, data)
        host.run_until_idle()
    return logs


class Modules(unittest.TestCase):
    def test_a_chart_calls_a_module_function_with_its_session_first(self):
        logs = run(("price", 2))
        # (40 + 60) * 2 - 20 + True: the discount written through the view, In() read
        self.assertEqual(logs.labelled("total"), ["181"])
        self.assertEqual(logs.labelled("items"), ["2"])
        self.assertEqual(logs.labelled("error"), [])

    def test_the_view_is_stale_once_the_call_returned(self):
        Pricing.kept.clear()
        logs = run(("keep", None))
        self.assertEqual(logs.labelled("result"), ["0"])
        with self.assertRaises(tinyactors.StaleError):
            Pricing.kept[0].total
        with self.assertRaises(tinyactors.StaleError):
            Pricing.kept[0].total = 1

    def test_the_view_writes_declared_names_only_and_reads_no_event(self):
        logs = run(("undeclared", None), ("read-event", None))
        errors = logs.labelled("error")
        self.assertEqual(len(errors), 2)
        self.assertIn("'undeclared'", errors[0])
        self.assertIn("'_event'", errors[1])

    def test_a_module_function_used_as_a_value_is_refused(self):
        errors = run(("value", None)).labelled("error")
        self.assertEqual(len(errors), 1)
        self.assertIn("the module pricing is called", errors[0])

    def test_an_awaitable_result_is_error_execution(self):
        errors = run(("later", None)).labelled("error")
        self.assertEqual(len(errors), 1)
        self.assertIn("pricing.later returned an awaitable", errors[0])

    def test_a_missing_module_is_error_execution_naming_it(self):
        errors = run(("missing", None)).labelled("error")
        self.assertEqual(len(errors), 1)
        self.assertIn("`shipping`", errors[0])

    def test_a_module_calling_its_host_is_refused(self):
        errors = run(("host", None)).labelled("error")
        self.assertEqual(len(errors), 1)
        self.assertIn("StateError", errors[0])

    def test_a_module_whose_name_a_chart_declares_refuses_the_chart_naming_both(self):
        with self.assertRaises(tinyactors.UnsupportedError) as raised:
            tinyactors.Host(image("test_modules/clash.python.scxml"), system="t", config=CONFIG,
                            datamodels={"python": {}}, modules={"pricing": Pricing})
        self.assertIn("`clash`", str(raised.exception))
        self.assertIn("`pricing`", str(raised.exception))

    def test_a_python_chart_that_declares_a_portable_module_is_refused(self):
        source = fixture("test_modules/pricing.mjs")
        with tinyactors.compile_charts([("portable.scxml", fixture("test_modules/portable.python.scxml"))],
                                       lambda base, name: source) as compiled:
            with self.assertRaises(tinyactors.UnsupportedError) as raised:
                tinyactors.Host(compiled, system="t", config=CONFIG, datamodels={"python": {}})
        self.assertIn("chart `portable` (portable.scxml), the <script src> at line 2: a `.mjs` file is a portable "
                      "module of an \"ecmascript\" chart; a \"python\" chart gets its modules from the host's "
                      "`modules`", str(raised.exception))

    def test_registration_refuses_async_functions_generators_and_taken_names(self):
        async def total(session):
            return 1

        def items(session):
            yield 1

        async def stream(session):
            yield 1

        for modules in ({"pricing": types.SimpleNamespace(total=total)}, {"pricing": types.SimpleNamespace(items=items)},
                        {"pricing": types.SimpleNamespace(stream=stream)}, {"len": Pricing}, {"In": Pricing},
                        {"_pricing": Pricing}, {"for": Pricing}, ["pricing"]):
            with self.subTest(modules=modules):
                with self.assertRaises(TypeError):
                    tinyactors.Host([], system="t", datamodels={"python": {}}, modules=modules)

    def test_a_module_is_any_object_whose_public_functions_it_offers(self):
        module = types.ModuleType("pricing")
        exec("def total(session, items, rate=1):\n    return 7\n\ndef _private(session):\n    return 0\n", module.__dict__)
        self.assertEqual(run(("price", 1), modules={"pricing": module}).labelled("total"), ["7"])


def tally(add):
    return types.SimpleNamespace(add=add)


class Lifetimes(unittest.TestCase):
    """Nothing of a module is in a blob, a migration or a snapshot: a
    session that calls modules hibernates, moves and is restored as any."""

    MODULES = {"tally": tally(lambda session, count, by: count + by)}

    def test_hibernation(self):
        logs, store = Logs(), tinyactors.MemoryStore()
        with host_with([("counter.scxml", fixture("test_modules/counter.python.scxml"))], log=logs,
                       modules=self.MODULES, store=store) as host:
            actor = host.spawn("counter")
            actor.send("add", 2)
            host.run_until_idle()
            store.save(actor.id, host.hibernate(actor.id))
            actor.send("add", 3)
            host.run_until_idle()
        self.assertEqual(logs.labelled("count"), ["2", "5"])

    def test_migration(self):
        logs = Logs()
        version_2 = fixture("test_modules/counter.python.scxml").replace("tally.add(count, _event.data)",
                                                                           "tally.add(count, 10 * _event.data)")
        with host_with([("counter.scxml", fixture("test_modules/counter.python.scxml"))], log=logs,
                       modules=self.MODULES) as host:
            actor = host.spawn("counter")
            actor.send("add", 2)
            host.run_until_idle()
            with tinyactors.compile_charts([("counter.scxml", version_2)]) as compiled:
                host.add_image(compiled.image)
            host.migrate()
            host.run_until_idle()
            actor.send("add", 3)
            host.run_until_idle()
        self.assertEqual(logs.labelled("count"), ["2", "32"])

    def test_snapshot(self):
        logs = Logs()
        counter = image("test_modules/counter.python.scxml")
        with tinyactors.Host(counter, system="t", config=CONFIG, datamodels={"python": {}}, modules=self.MODULES) as host:
            actor = host.spawn("counter")
            actor.send("add", 2)
            host.run_until_idle()
            snapshot = host.snapshot()
        with tinyactors.Host.restore(snapshot, counter, system="t", config=CONFIG, datamodels={"python": {}},
                                     modules=self.MODULES, log=logs) as host:
            host.actor(actor.id).send("add", 3)
            host.run_until_idle()
        self.assertEqual(logs.labelled("count"), ["5"])


if __name__ == "__main__":
    unittest.main()


class PortableModules(unittest.TestCase):
    """The portable chart every implementation runs
    (tinyactors-core/tests/run/portable-modules/): an "ecmascript" chart
    whose `.mjs` modules compile_dir reads, QuickJS loads at attach, and
    the image's sessions share."""

    ROOT = pathlib.Path(__file__).parents[2] / "tinyactors-core" / "tests" / "run" / "portable-modules"

    def test_the_carts_end_with_the_fixture_s_done_data(self):
        done = {}
        with tinyactors.compile_dir(self.ROOT) as compiled:
            with tinyactors.Host(compiled, system="t", config=CONFIG, clock=tinyactors.SimulatedClock(),
                                 datamodels={"ecmascript": {}},
                                 on_done=lambda actor, data: done.__setitem__(actor.id, data)) as host:
                first = host.spawn("cart", name="cart-1")
                for price in (40, "free", 60):
                    first.send("item.added", {"price": price})
                first.send("checkout")
                host.run_until_idle()
                second = host.spawn("cart", name="cart-2")
                second.send("item.added", {"price": 10})
                second.send("checkout")
                host.run_until_idle()
        self.assertEqual(done, {first.id: {"due": 125, "receipt": 1}, second.id: {"due": 12.5, "receipt": 2}})
