"""The two-sample lock sizer and the hold's transition count, from Python.

The values are the C pins in ``native/tests/detection/test_detection_core.c``
(D9 §12 row 1): the rectangle at 3.37 dB sizes to 126 looks, and a block of
126 decisions at ``Pe = 0.019`` meets the design's ``alpha = 5e-4`` at
``k = 17``, and ``k = 19`` is the choice whose Pe ceiling is ``0.02378``.
A refused operating point comes back as ``avgs == 0``, never a block.
"""

import unittest

from doppler.detection import (
    det_size_onmid,
    det_transition_tail,
    det_transition_threshold,
)

GAP, DATA = 0, 1


class TestOnmidSizer(unittest.TestCase):
    def test_rectangle_at_3_37_db_sizes_to_the_pinned_block(self):
        z = det_size_onmid(0.462, 0.914, 1e-3, 0.99, 1e-6)
        self.assertEqual(z.avgs, 126)
        self.assertAlmostEqual(z.threshold, 0.2636, delta=2e-4)
        self.assertEqual((z.n_up, z.n_down), (2, 3))

    def test_refusal_is_a_zero_block_not_a_guess(self):
        self.assertEqual(det_size_onmid(0.0, 0.914, 1e-3, 0.99, 1e-6).avgs, 0)
        self.assertEqual(det_size_onmid(0.462, 0.914, 1e-3, 0.99, 1.5).avgs, 0)


class TestTransitionHold(unittest.TestCase):
    def test_gap_tail_at_the_pinned_point(self):
        self.assertAlmostEqual(
            det_transition_tail(126, 0.019, 19, GAP), 8.46e-5, delta=2e-7
        )

    def test_data_block_is_almost_never_held(self):
        self.assertLess(det_transition_tail(126, 0.019, 19, DATA), 1e-12)

    def test_threshold_at_the_designs_alpha(self):
        k, _miss = det_transition_threshold(126, 0.019, 5e-4)
        self.assertEqual(k, 17)

    def test_k19_ceiling_is_the_design_pe(self):
        # The largest Pe at which tail(19) still meets alpha: 0.02378.
        self.assertLessEqual(det_transition_tail(126, 0.02377, 19, GAP), 5e-4)
        self.assertGreater(det_transition_tail(126, 0.02379, 19, GAP), 5e-4)

    def test_unreachable_target_raises_rather_than_returning_a_k(self):
        with self.assertRaises(RuntimeError):
            det_transition_threshold(4, 0.4, 1e-12)


if __name__ == "__main__":
    unittest.main()
