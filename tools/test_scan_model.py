"""Host digital-netlist tests; no hardware or motor timing claims."""
import unittest
from scan_model import ScanRow, analyze, bit, simulate


class ScanTests(unittest.TestCase):
    """Check ideal, broken, shorted and unavailable 64-bit channel observations."""
    def setUp(self):
        """Expected topology partitions all 64 channels into pairs."""
        self.nets = [[channel, channel + 1] for channel in range(1, 65, 2)]

    def test_healthy(self):
        """All expected connections must match an ideal digital model."""
        result = analyze(self.nets, simulate(self.nets))
        self.assertEqual(result["opens"], [])
        self.assertEqual(result["shorts"], [])
        self.assertEqual(result["indeterminate"], [])

    def test_faults(self):
        """A disconnected contact and cross-net bridge must be detected."""
        result = analyze(self.nets, simulate(self.nets, opens=(2,), bridges=((3, 5),)))
        self.assertTrue(result["opens"])
        self.assertTrue(result["shorts"])
        self.assertEqual(result["floating"], "NOT_ESTABLISHED")

    def test_missing(self):
        """Absent measurement must not become a fictitious open or short."""
        result = analyze(self.nets, [ScanRow(1, 1, 1)])
        self.assertTrue(result["indeterminate"])
        self.assertEqual(result["opens"], [])

    def test_boundaries(self):
        """Bit 63 represents channel 64; invalid channels are rejected."""
        self.assertEqual(bit(64), 1 << 63)
        for invalid in (0, 65, -1, True):
            with self.assertRaises(ValueError):
                bit(invalid)


if __name__ == "__main__":
    unittest.main()
