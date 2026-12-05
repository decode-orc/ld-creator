# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Self-tests of efm_measure.py's truth placement (E1 timing contract).

    python3 -E -B -m unittest discover -s scripts -p 'test_*.py'
"""

import sqlite3
import tempfile
import unittest
from pathlib import Path

import numpy as np

import efm_measure as em


class ClockTest(unittest.TestCase):
    def test_ntsc_sample_sequence(self):
        # SMPTE 272M Table 1: 147 147 samples per 100 NTSC frames at 44.1 kHz.
        self.assertEqual(em.samples_before(100), 147_147)
        self.assertEqual(em.samples_before(1), 1472)
        self.assertEqual(em.samples_before(200), 2 * 147_147)

    def test_span_start_of_frame_one(self):
        # E1 note, rule 3: 588·A_1 = 588·245 = 144 060.
        self.assertEqual(em.span_start_bit(1), 144_060)
        # 49 049 EFM frames every 200 video frames.
        self.assertEqual(em.span_start_bit(200), 588 * 49_049)

    def test_pal_spans_are_294_frames_each(self):
        # E1 PAL rule 2: S_k = 1764·k, A_k = 294·k, 172 872 bits a frame.
        self.assertEqual(em.samples_before(7, em.PAL), 7 * 1764)
        self.assertEqual(em.span_start_bit(1, em.PAL), 172_872)
        self.assertEqual(em.span_start_bit(184, em.PAL), 31_808_448)
        # A frame is 172 872 bits exactly, so bit 172 872·F is the datum of frame F.
        for frame in (0, 1, 105):
            self.assertAlmostEqual(
                em.bit_time(172_872 * frame, frame, em.PAL), em.PAL.datum_s, delta=1e-15)

    def test_pal_datum_is_half_a_4fsc_period(self):
        # E1 PAL rule 1: 28.19 ns, 3 samples at Fm = 24·4fsc.
        self.assertAlmostEqual(em.PAL.datum_s * 1e9, 28.194, places=3)
        self.assertAlmostEqual(em.bit_of(em.bit_time(12_345, 3, em.PAL), 3, em.PAL), 12_345,
                               delta=1e-6)


class TruthTest(unittest.TestCase):
    def test_levels_alternate_from_plus_one_and_are_zero_outside(self):
        stretch = em.Stretch(10, np.array([3, 4, 5]))
        levels = em.truth_levels([stretch], 8, 16)
        expected = [0, 0] + [1] * 3 + [-1] * 4 + [1] * 5 + [0, 0]
        self.assertEqual(levels.tolist(), expected)

    def test_runs_drop_the_partial_ends(self):
        levels = np.array([1, 1, -1, -1, -1, 1, 1, 1, 1, -1])
        self.assertEqual(em.runs_of(levels).tolist(), [3, 4])

    def test_a_gap_restarts_at_the_next_span(self):
        with tempfile.TemporaryDirectory() as tmp:
            efm = Path(tmp) / "t.efm"
            values = [11, 11, 3, 5, 4, 7]
            np.array(values, dtype=np.uint8).tofile(efm)
            with sqlite3.connect(str(efm) + ".meta") as db:
                db.execute("CREATE TABLE efm_frame (cvbs_file_id INTEGER, frame_id INTEGER, "
                           "t_value_offset INTEGER, t_value_count INTEGER)")
                db.executemany("INSERT INTO efm_frame VALUES (1, ?, ?, ?)",
                               [(0, 0, 3), (1, 3, 0), (2, 3, 3)])
            stretches = em.read_truth(efm)
        self.assertEqual([s.start_bit for s in stretches], [0, em.span_start_bit(2)])
        self.assertEqual(stretches[1].t_values.tolist(), [5, 4, 7])


if __name__ == "__main__":
    unittest.main()
