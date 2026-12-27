# SPDX-License-Identifier: MPL-2.0
"""Independent, hand-counted examples for the three policies and the size model."""
import unittest

from study import counts, demand, index, checked, reserve


class Corpus(unittest.TestCase):
    def test_boundary_and_growth(self):
        # Public rows, H total (including the answer), D total, S total.
        for n, h in [(16, 65), (17, 73), (32, 257), (33, 273),
                     (200, 10001), (1000, 250001), (2000, 1000001)]:
            self.assertEqual(counts(n), (1, h, 1, 5))

    def test_variants(self):
        self.assertEqual(counts(8, "equal"), (0, 0, 0, 4))
        self.assertEqual(counts(8, "swap"), (0, 16, 0, 4))
        self.assertEqual(counts(8, "absent"), (0, 12, 0, 2))
        self.assertEqual(counts(8, "separate"), (0, 12, 0, 2))
        self.assertEqual(counts(8, "demote"), (0, 15, 0, 4))
        self.assertEqual(counts(8, "multi"), (1, 21, 1, 7))
        for variant in ("duplicate", "reverse"):
            self.assertEqual(counts(8, variant), (1, 17, 1, 5))

    def test_interning(self):
        # Raw facts, dictionary symbols, dictionary bytes, input buffer text.
        self.assertEqual(demand(1000, 32), (1003, 1000, 33000, 33023))
        self.assertEqual(demand(200, 12), (203, 200, 2600, 2623))
        self.assertEqual(demand(16, 0), (19, 0, 0, 23))


class Storage(unittest.TestCase):
    def test_pending_range(self):
        for e, bound, width in [(4914, 65531, 2), (4915, 65536, 4), (8192, 81921, 4)]:
            self.assertEqual(index(e, 40960)[:2], (bound, width))
        self.assertEqual(index(2048, 41984), (52225, 2, 32768, 118784))
        self.assertEqual(index(2048, 75776), (86017, 4, 32768, 204800))

    def test_text_and_threshold(self):
        self.assertEqual(index(4, 30)[2:], (0, 0))
        self.assertEqual(index(4, 31)[2:], (32, 128))
        self.assertEqual(index(2048, 55294)[1], 2)
        self.assertEqual(index(2048, 55295)[1], 4)

    def test_overflow(self):
        for bits in (32, 64):
            size_max = (1 << bits) - 1
            self.assertEqual(checked(size_max, bits), size_max)
            for e, t in [(size_max, 0), (1, size_max), (size_max // 10, size_max // 3)]:
                with self.assertRaises(OverflowError):
                    index(e, t, bits)
            with self.assertRaises(OverflowError):
                reserve(1, size_max // 80 + 1, 80, 0, 0, bits)
            with self.assertRaises(OverflowError):
                reserve(1, 1, 80, size_max - 81, 1, bits)


if __name__ == "__main__":
    unittest.main()
