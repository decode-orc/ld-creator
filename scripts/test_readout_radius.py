# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Unit tests for readout_radius.py."""

from __future__ import annotations

import math
import unittest

import readout_radius as rr


class DeviationCurvatureTest(unittest.TestCase):
    def test_separates_deviation_from_curvature_and_tilt(self):
        freqs = [1e6, 2e6, 3e6, rr.FSC_HZ, 4.2e6]
        a, d1, d2 = 0.7, -0.15, 0.04          # dB, dB/MHz, dB/MHz²
        f = [x / 1e6 for x in freqs]
        lower = [a - d1 * x + d2 * x * x for x in f]
        upper = [a + d1 * x + d2 * x * x for x in f]
        got_a, got_c, got_t, resid = rr.deviation_curvature(freqs, lower, upper)
        fsc = rr.FSC_HZ / 1e6
        self.assertAlmostEqual(got_a, a, places=9)
        self.assertAlmostEqual(got_c, d2 * fsc * fsc, places=9)
        self.assertAlmostEqual(got_t, d1 * fsc, places=9)
        self.assertLess(resid, 1e-9)


class ReadoutChangeTest(unittest.TestCase):
    def test_model_readout_changes_nothing(self):
        for item in rr.RESPONSE:
            self.assertAlmostEqual(rr.change_db(item, 75.0, 0.40, None), 0.0, places=12)

    def test_lower_aperture_raises_the_demodulated_chroma_most_at_the_inner_radius(self):
        # The demodulated chroma is the sidebands relative to the carrier: a
        # smaller aperture cuts H(8.1 MHz) more than H(4.5 MHz).
        burst = rr.RESPONSE[0]
        inner = rr.change_db(burst, 55.5, 0.38, None)
        outer = rr.change_db(burst, 96.2, 0.38, None)
        self.assertGreater(inner, outer)
        self.assertGreater(outer, 0.0)

    def test_width_profile_runs_from_inner_to_outer(self):
        self.assertAlmostEqual(rr.profile_width_um(55.0), 0.8, places=9)
        self.assertTrue(0.5 < rr.profile_width_um(96.2) < 0.8)
        self.assertTrue(math.isclose(rr.radius_mm(1), 55.0))


class PalTest(unittest.TestCase):
    def test_model_readout_changes_nothing(self):
        for _, _, kind in rr.PAL_RESPONSE:
            self.assertAlmostEqual(rr.pal_change_db(kind, 75.0, 0.40), 0.0, places=12)

    def test_lower_aperture_raises_the_burst_most_at_the_inner_radius(self):
        inner = rr.pal_change_db("burst", 55.5, 0.38)
        outer = rr.pal_change_db("burst", 94.2, 0.38)
        self.assertGreater(inner, outer)
        self.assertGreater(outer, 0.0)

    def test_player_gain_is_centred_on_the_blanking_carrier(self):
        self.assertAlmostEqual(rr.pal_player_gain(rr.PAL_BLANKING_HZ, 1.5), 1.0, places=12)
        self.assertAlmostEqual(20 * math.log10(rr.pal_player_gain(
            rr.PAL_BLANKING_HZ + rr.PAL_FSC_HZ, 1.5)), 1.5, places=9)

    def test_vlp830_front_end_reads_figure_8(self):
        # Unity at DC, and within the fit's 0.42 dB worst of Fig. 8's points.
        self.assertAlmostEqual(rr.vlp830_gain(0.0), 1.0, places=12)
        for mhz, db in ((8, -0.3), (16, -2.4), (19, -5.4)):
            self.assertAlmostEqual(20 * math.log10(rr.vlp830_gain(mhz * 1e6)), db, delta=0.42)

    def test_read_pal_table_takes_the_mean(self):
        import tempfile
        from pathlib import Path
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "t.md"
            path.write_text("| Element | Mean | a | b | c | d | e | f |\n"
                            "|---|---|---|---|---|---|---|---|\n"
                            "| Burst (mV p-p) | 507.1 mV | 1 | 2 | 3 | 4 | 5 | 6 |\n")
            self.assertEqual(rr.read_pal_table(path), {"Burst (mV p-p)": 507.1})


if __name__ == "__main__":
    unittest.main()
