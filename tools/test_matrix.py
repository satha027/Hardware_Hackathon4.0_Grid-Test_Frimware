"""Exact perfboard and mapping regressions; simulation evidence only."""
import itertools
import unittest
from matrix_map import MATRIX, generate_header
from matrix_scanner import PERFBOARD, Scanner, report, simulation_nodes
from scan_model import simulate


class MatrixTests(unittest.TestCase):
    """Verify resources, five opens, ten shorts and orientation faults."""
    def test_mapping(self):
        self.assertEqual(len(MATRIX), 64)
        self.assertEqual(MATRIX[0]["addresses"], [0x25, 0x3d])
        self.assertEqual(MATRIX[26]["bit"], 6)
        self.assertEqual(MATRIX[63]["gpio"], 23)
        self.assertEqual(sum(e["gpio"] is None for e in MATRIX), 21)
        self.assertIn('X(64,2,0,23,25,"2gmiso")', generate_header())
        import pathlib
        header = (pathlib.Path(__file__).resolve().parents[1]/"firmware/bsp/matrix_map.h").read_text()
        actual = [line.strip() for line in header.splitlines() if line.strip().startswith("X(")]
        expected = [line.strip() for line in generate_header().splitlines() if line.strip().startswith("X(")]
        self.assertEqual(actual, expected)

    def test_good(self):
        self.assertEqual(report(PERFBOARD, simulate(list(PERFBOARD.values())))["findings"], [])

    def test_five_opens(self):
        for name, pins in PERFBOARD.items():
            with self.subTest(net=name):
                result = report(PERFBOARD, simulate(list(PERFBOARD.values()), opens=(pins[0],)))
                self.assertTrue(any(f["kind"] == "OPEN" and name in f["nets"] for f in result["findings"]))

    def test_ten_shorts(self):
        for left, right in itertools.combinations(PERFBOARD, 2):
            with self.subTest(nets=(left, right)):
                bridge = (PERFBOARD[left][0], PERFBOARD[right][0])
                result = report(PERFBOARD, simulate(list(PERFBOARD.values()), bridges=(bridge,)))
                self.assertTrue(any(f["kind"] == "SHORT" for f in result["findings"]))

    def test_unused_bridge(self):
        result = report(PERFBOARD, simulate(list(PERFBOARD.values()), bridges=((1,9),)))
        self.assertTrue(any("UNUSED_01" in f.get("nets", []) for f in result["findings"]))

    def test_rotation(self):
        def rotate(pin):
            row, column = divmod(pin-1,8)
            return column*8+(7-row)+1
        rotated = [[rotate(pin) for pin in pins] for pins in PERFBOARD.values()]
        self.assertTrue(report(PERFBOARD, simulate(rotated))["findings"])
        # Half-pitch is not an integer needle permutation; treat as lost contact,
        # never round a 1.27 mm displacement to a fabricated neighboring channel.
        self.assertTrue(report(PERFBOARD, simulate([]))["findings"])


class AsyncScanTests(unittest.IsolatedAsyncioTestCase):
    """Exercise actual Python coordinator with explicit mock transports."""
    async def test_scan(self):
        rows, stats = await Scanner(simulation_nodes(), settle_s=0).scan()
        self.assertEqual(report(PERFBOARD, rows)["findings"], [])
        self.assertFalse(stats["hardware_timing_measured"])

    async def test_stuck_low(self):
        for pin in (1,9):  # one PCF and one GPIO channel
            with self.subTest(pin=pin):
                nodes = simulation_nodes(stuck_low=1 << (pin-1))
                with self.assertRaisesRegex(RuntimeError, "STUCK_LOW"):
                    await Scanner(nodes, settle_s=0).scan()
                self.assertFalse(nodes[1].shared)


if __name__ == "__main__":
    unittest.main()
