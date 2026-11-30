# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Unit tests for timebase_spectrum.py, on synthetic 0H series."""

from __future__ import annotations

import math
import unittest

import numpy as np

import timebase_spectrum as ts


def series(f_rot=29.97, pp=(4.0, 0.3, 0.05), offset_ppm=30.0, noise_s=0.0, seed=0,
           frames=40):
    """0H of every normal-sync line over `frames` frames, the vertical
    interval of each field missing, with harmonics of f_rot (µs p-p), a
    period offset and white jitter."""
    n = np.arange(frames * 525)
    in_field = n % 525
    keep = ~((in_field < 9) | ((in_field >= 262) & (in_field < 272)))
    n = n[keep]
    t = n * ts.LINE_S
    e = offset_ppm * 1e-6 * t
    for k, a in enumerate(pp, start=1):
        e = e + 0.5 * a * 1e-6 * np.cos(2 * math.pi * k * f_rot * t + 0.7 * k)
    e = e + np.random.default_rng(seed).normal(0, noise_s, t.size)
    return n, t + e


class AnalyseTest(unittest.TestCase):
    def test_recovers_rotation_harmonics_and_period_offset(self):
        n, t = series(noise_s=0.3e-9)
        s = ts.analyse(n, t)
        self.assertAlmostEqual(s.rotation_hz, 29.97, delta=2e-3)
        for got, want in zip(s.harmonics_us_pp, (4.0, 0.3, 0.05, 0.0, 0.0)):
            self.assertAlmostEqual(got, want, delta=2e-3)
        self.assertAlmostEqual(s.period_offset_ppm, 30.0, delta=0.05)
        self.assertAlmostEqual(s.residual_ns_rms, 0.3, delta=0.02)

    def test_finds_a_clv_rotation_rate(self):
        n, t = series(f_rot=13.62, pp=(2.0,), noise_s=0.2e-9)
        s = ts.analyse(n, t)
        self.assertAlmostEqual(s.rotation_hz, 13.62, delta=2e-3)
        self.assertAlmostEqual(s.harmonics_us_pp[0], 2.0, delta=2e-3)

    def test_residual_bands_hold_the_jitter_variance(self):
        n, t = series(pp=(1.0,), noise_s=1e-9, seed=4)
        s = ts.analyse(n, t)
        total = math.sqrt(sum(v ** 2 for v in s.residual_bands_ns_rms.values()))
        self.assertAlmostEqual(total, s.residual_ns_rms, delta=0.1 * s.residual_ns_rms)


class LimitTest(unittest.TestCase):
    def test_limit_and_corner_interpolate_and_hold(self):
        self.assertEqual(ts.limit_and_corner(55, "cav"), (10.0, 30.0))
        self.assertEqual(ts.limit_and_corner(100, "cav"), (7.0, 30.0))
        self.assertEqual(ts.limit_and_corner(160, "cav"), (4.0, 30.0))
        self.assertEqual(ts.limit_and_corner(100, "clv"), (10.0, 20.0))

    def test_harmonics_above_the_corner_fall_as_the_square(self):
        s = ts.TimebaseSpectrum(lines=1, span_s=1, rotation_hz=30.0,
                                harmonics_us_pp=[4.0, 0.4, 0.0, 0.0, 0.0],
                                period_offset_ppm=0, drift_ppm_per_s=0, residual_ns_rms=0)
        self.assertAlmostEqual(ts.weighted_total(s, 55.0), 4.0 + 0.4 / 4)

    def test_eccentricity_inverts_the_time_base_error(self):
        # playback-mechanics.md: 9.65 µs p-p for 50 µm at 55 mm, CAV.
        pp = ts.tbe_pp_us(50.0, 30000 / 1001, 55.0)
        self.assertAlmostEqual(pp, 9.65, delta=0.01)
        self.assertAlmostEqual(ts.eccentricity_um(pp, 30000 / 1001, 55.0), 50.0, delta=1e-6)


if __name__ == "__main__":
    unittest.main()
