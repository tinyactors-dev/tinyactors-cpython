"""Host(..., datamodels=): the datamodels a host registers, in order, each
with its options; absent, {"ecmascript": {}} alone."""

import unittest

import tinyactors
from support import APP, Logs, Processor, fixture


def image(*paths):
    sources = [(path.split("/")[-1].split(".")[0] + ".scxml", fixture(path)) for path in paths]
    with tinyactors.compile_charts(sources) as compiled:
        return compiled.image


CONFIG = {"system": {"ticksPerSecond": 1000}}


class Datamodels(unittest.TestCase):
    def test_a_small_max_ops_stops_a_looping_ecmascript_chart(self):
        logs = Logs()
        with tinyactors.Host(image("test_datamodels/busy.ecmascript.scxml"), system="t", config=CONFIG, log=logs,
                             datamodels={"ecmascript": {"max_ops": 10}}) as host:
            host.spawn("busy").send("spin")
            host.run_until_idle()
        self.assertEqual(logs.labelled("error"), ["fuel"])

    def test_a_host_with_no_datamodels_refuses_a_python_chart_naming_it(self):
        with self.assertRaises(tinyactors.UnsupportedError) as raised:
            tinyactors.Host(image("test_datamodels/order.python.scxml"), system="t", config=CONFIG)
        self.assertIn("`order`", str(raised.exception))
        self.assertIn("`python`", str(raised.exception))

    def test_a_host_with_both_runs_both_side_by_side(self):
        logs = Logs()
        both = image("test_datamodels/order.python.scxml", "test_datamodels/cart.ecmascript.scxml")
        with tinyactors.Host(both, system="t", config=CONFIG, log=logs,
                             datamodels={"python": {}, "ecmascript": {"realm": "isolated"}}) as host:
            order, cart = host.spawn("order"), host.spawn("cart")
            for actor in (order, cart, order):
                actor.send("add", {"sku": "A-1"})
            host.run_until_idle()
        self.assertEqual(logs.labelled("python"), ["1", "2"])
        self.assertEqual(logs.labelled("ecmascript"), ["1"])

    def test_a_payload_of_an_effect_is_read_by_its_datamodel_in_any_order(self):
        """An effect names its payload's datamodel by its place among the
        host's datamodels: the order of datamodels= is the host's."""
        for datamodels in ({"ecmascript": {}}, {"python": {}, "ecmascript": {}}, {"ecmascript": {}, "python": {}}):
            with self.subTest(datamodels=list(datamodels)):
                charges = []
                with tinyactors.Host(image("test_datamodels/checkout.ecmascript.scxml"), system="t", config=CONFIG,
                                     datamodels=datamodels,
                                     io_processors={APP: Processor(lambda send: charges.append(send.data))}) as host:
                    host.spawn("checkout").send("pay", {"amount": 12})
                    host.run_until_idle()
                self.assertEqual(charges, [{"amount": 12, "currency": "EUR"}])

    def test_an_unknown_name_or_option_is_a_type_error(self):
        for datamodels in ({"node": {}}, {"ecmascript": {"heap": 1}}, {"python": {"max_ops": 1}},
                           {"ecmascript": []}, {}, ["ecmascript"], {"ecmascript": {"max_ops": "10"}}):
            with self.subTest(datamodels=datamodels):
                with self.assertRaises(TypeError):
                    tinyactors.Host([], system="t", datamodels=datamodels)
        for datamodels in ({"ecmascript": {"realm": "auto"}}, {"ecmascript": {"max_ops": -1}}):
            with self.subTest(datamodels=datamodels):
                with self.assertRaises(ValueError):
                    tinyactors.Host([], system="t", datamodels=datamodels)

    def test_restore_takes_the_datamodels_the_snapshot_was_taken_with(self):
        both = image("test_datamodels/order.python.scxml", "test_datamodels/cart.ecmascript.scxml")
        datamodels = {"python": {}, "ecmascript": {}}
        with tinyactors.Host(both, system="t", config=CONFIG, datamodels=datamodels) as host:
            host.spawn("order").send("add", 1)
            host.run_until_idle()
            blob = host.snapshot()
        for other in ({"ecmascript": {}, "python": {}}, {"python": {}}):
            with self.subTest(datamodels=other):
                with self.assertRaises((ValueError, tinyactors.TinyactorsError)):
                    tinyactors.Host.restore(blob, [], system="t", config=CONFIG, datamodels=other)
        logs = Logs()
        with tinyactors.Host.restore(blob, [], system="t", config=CONFIG, datamodels=datamodels, log=logs) as host:
            host.actor(1).send("add", 2)
            host.run_until_idle()
        self.assertEqual(logs.labelled("python"), ["2"])


if __name__ == "__main__":
    unittest.main()
