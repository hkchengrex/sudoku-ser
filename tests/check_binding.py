# SPDX-License-Identifier: MIT
"""Fast checks for an installed wheel. Use previously validated puzzles."""
import unittest

import serate

PUZZLE = "000008300040070000000200701007053008900001050000900600026040500000000000108005002"
SOLUTION = "247819356361254798895673124482795631953168247176432985514327869728946513639581472"
LAST = SOLUTION[:-1] + "."


class BindingTests(unittest.TestCase):
    def test_triplet_and_filters(self):
        self.assertEqual(serate.score(PUZZLE), (8.4, 8.4, 2.6))
        self.assertEqual(serate.score(PUZZLE, mode="pearl").rating, 8.4)
        self.assertEqual(serate.score(PUZZLE, mode="diamond"), (20.0, 0.0, 2.6))
        self.assertEqual(serate.score(SOLUTION), (0.0, 0.0, 0.0))

    def test_batch(self):
        numeric = bytes(map(int, SOLUTION))
        self.assertEqual(serate.rate_many([]), [])
        self.assertEqual(serate.rate_many(iter([LAST, numeric])), [1.0, 0.0])
        self.assertEqual(serate.rate_many([numeric, LAST], assume_unique=True), [0.0, 1.0])
        with self.assertRaisesRegex(serate.AmbiguousPuzzle, r"board\[1\]"):
            serate.rate_many([SOLUTION, "." * 81])

    def test_errors(self):
        for board in ("1" * 81, "0" * 80, "x" * 81, bytes([10]) * 81):
            with self.assertRaises(serate.InvalidPuzzle):
                serate.score(board)
        with self.assertRaises(serate.AmbiguousPuzzle):
            serate.score("." * 81)
        with self.assertRaises(ValueError):
            serate.score(LAST, mode="unknown")

    def test_trace(self):
        self.assertEqual(serate.trace(SOLUTION).steps, ())
        one, = serate.trace(LAST).steps
        self.assertEqual((one.rating, one.placement, one.eliminations), (1.0, 722, ()))
        path = serate.trace(PUZZLE)
        self.assertEqual(path.rating, 8.4)
        self.assertEqual(path.steps[0].rating, 2.6)
        self.assertTrue(path.steps[0].eliminations)


if __name__ == "__main__":
    unittest.main()
