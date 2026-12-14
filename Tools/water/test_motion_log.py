"""Run python3 -m unittest discover -s Tools/water -p test_motion_log.py."""
import unittest

from motion_log import read_rows, summarize


def sample(i, mask=0, move=0, override=0, steady=1):
    return (f"LogSailing: Display: SailingRecordLog: frame {i} bench {i+300} gframe {i+301} "
            f"cam {-i*0.25:.4f} 0.00 4.0 rot 0 0 0 waterframe {i+300} ringmask {mask} "
            f"steady {steady} fine 1 patchmove {move} patchoverride {override}")


class MotionLogTest(unittest.TestCase):
    def test_distinguishes_ring_and_patch(self):
        rows = list(read_rows([sample(0, 2), "unrelated", sample(1, 3, 1, 1), sample(2, 0, 1)]))
        totals = summarize(rows)
        self.assertEqual(totals["ring_moves"], 2)
        self.assertEqual(totals["finest_moves"], 1)
        self.assertEqual(totals["patch_only"], 1)
        self.assertEqual(totals["overrides"], 1)
        self.assertEqual(totals["tick_lag_histogram"], {1: 3})
        self.assertEqual(totals["max_camera_step_m"], 0.25)

    def test_bad_samples(self):
        for case in [[sample(1)], [sample(0), sample(2)], [sample(0)] * 2,
                     [sample(0).split(" waterframe")[0]], [sample(0, override=1)],
                     [sample(0, move=1, override=1, steady=0)]]:
            with self.subTest(case=case), self.assertRaises(ValueError):
                list(read_rows(case))
