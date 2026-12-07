# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Unit tests for defect_checks.py: the truth rows rebuilt from crossings,
the projected footprint's edge, the playback time under eccentricity and
time-base error, and the measurement of a synthetic dip."""

from __future__ import annotations

import math
import unittest

import numpy as np

import defect_checks as dc
import rf_analysis as ra


def crossing(start_s, end_s, depth=0.9, loss="reflectivity"):
    return {"start_time_s": start_s, "end_time_s": end_s, "depth": depth, "loss": loss}


class TruthRowsTest(unittest.TestCase):
    def test_samples_inside_the_dropout_on_each_standard(self):
        for name, (rate, per_frame, origin) in dc.D1_CLOCK.items():
            with self.subTest(standard=name):
                start = (1000.25 + origin) / rate
                end = (1010.5 + origin) / rate
                rows = dc.expected_truth([crossing(start, end, 0.874)], name, 40)
                self.assertEqual(rows, [(1, 40, 1001, 10, 87)])

    def test_split_at_the_frame_and_merged_with_the_larger_severity(self):
        rate, per_frame, origin = dc.D1_CLOCK["PAL"]
        t = lambda n: (n + origin) / rate
        rows = dc.expected_truth([crossing(t(2 * per_frame - 5.5), t(2 * per_frame + 3.2), 0.5),
                                  crossing(t(2 * per_frame - 1.0), t(2 * per_frame + 1.0), 0.9,
                                           "modulation")], "PAL", 7)
        self.assertEqual(rows, [(1, 8, per_frame - 5, 5, 100), (1, 9, 0, 4, 100)])

    def test_a_dropout_shorter_than_a_sample_takes_the_nearest(self):
        rate, _, origin = dc.D1_CLOCK["NTSC"]
        rows = dc.expected_truth([crossing((900.1 + origin) / rate, (900.3 + origin) / rate, 0.76)],
                                 "NTSC", 0)
        self.assertEqual(rows, [(1, 0, 900, 1, 76)])


class FootprintTest(unittest.TestCase):
    def test_footprint_and_its_edge(self):
        self.assertAlmostEqual(dc.footprint_radius(1e-3) / 1e-3, 0.271812, places=6)
        # 10–90 % of the projected disc's cumulative profile: 2·u₉₀ = 1.374.
        self.assertAlmostEqual(2 * dc.u90(), 1.374, places=3)
        self.assertAlmostEqual(float(dc.projected_disc_cdf(np.array(dc.u90()))), 0.9, places=12)


class PlaybackTimeTest(unittest.TestCase):
    def test_inverse_of_the_spot_trajectory(self):
        geometry = ra.DiscGeometry("cav", 80e-3, 1.6667e-6, standard=ra.PAL)
        mechanics = {"eccentricity_um": 51.8, "eccentricity_phase_deg": 30.0,
                     "time_base_error_us_pp": 1.0, "time_base_error_hz": 7.0}
        t = np.linspace(0.001, 0.079, 50)
        tau = dc.playback_time(t, geometry, mechanics)
        # Forward: the arc the spot reads at τ, X(d) + r·asin((e/r)·sin 2π(d/T + φ)).
        d = tau + 0.5e-6 * np.sin(2 * math.pi * 7.0 * tau)
        r = geometry.radius(d)
        read = geometry.arc_length(d) + r * np.arcsin(
            51.8e-6 / r * np.sin(2 * math.pi * (d / geometry.revolution_s + 30 / 360)))
        speed = float(geometry.speed(0.0))
        self.assertLess(float(np.max(np.abs(read - geometry.arc_length(t)))) / speed, 1e-10)
        self.assertGreater(float(np.max(np.abs(tau - t))), 1e-6)


class MeasureTest(unittest.TestCase):
    def test_a_synthetic_dip(self):
        rate = dc.RF_RATE_HZ
        ratio = np.ones(4000)
        start, end = 1000.3, 1400.7
        n = np.arange(ratio.size)
        edge = lambda x: 0.5 * (1 + np.tanh(x / 2.0))  # symmetric, 50 % at the edge
        ratio -= 0.8 * (edge(n - start) - edge(n - end))
        c = {"kind": "spot", "loss": "reflectivity", "depth": 0.8,
             "start_arc_m": 0.0, "end_arc_m": (end - start) / rate * 10.0}
        events = dc.measure_events(ratio, [c], np.array([start / rate]), np.array([end / rate]),
                                   np.zeros(1), np.array([10.0]), 0.0)
        self.assertEqual(len(events), 1)
        ev = events[0]
        self.assertLess(abs(ev["start_residual_s"]) * rate, 0.01)
        self.assertLess(abs(ev["end_residual_s"]) * rate, 0.01)
        self.assertAlmostEqual(ev["depth"], 0.8, places=6)
        self.assertLess(dc.spurious(ratio, np.array([start / rate]), np.array([end / rate]),
                                    np.zeros(1), 0.0), 1e-9)


if __name__ == "__main__":
    unittest.main()
