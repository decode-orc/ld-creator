# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Unit tests for timebase_spectrum.py, on synthetic 0H series."""

from __future__ import annotations

import math
import unittest

import numpy as np

import timebase_spectrum as ts


def series(f_rot=29.97, pp=(4.0, 0.3, 0.05), offset_ppm=30.0, noise_s=0.0, seed=0,
           frames=40, phases=None, walk_s=0.0):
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
        phi = phases[k - 1] if phases else 0.7 * k
        e = e + 0.5 * a * 1e-6 * np.cos(2 * math.pi * k * f_rot * t + phi)
    rng = np.random.default_rng(seed)
    e = e + rng.normal(0, noise_s, t.size)
    if walk_s:
        # A random walk on the line grid: a wander whose power falls as f^−2.
        e = e + np.cumsum(rng.normal(0, walk_s, frames * 525))[n]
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

    def test_harmonic_phases_relative_to_the_fundamental_and_the_frame(self):
        n, t = series(pp=(4.0, 1.0, 0.5), phases=(0.4, 2.0, -1.0), noise_s=0.2e-9)
        s = ts.analyse(n, t, origin_s=0.0)
        self.assertAlmostEqual(s.harmonics_phase_deg[0], 0.0, delta=1e-6)
        self.assertAlmostEqual(s.harmonics_phase_deg[1], math.degrees(2.0 - 0.8), delta=0.1)
        self.assertAlmostEqual(s.harmonics_phase_deg[2],
                               ts._wrap_deg(math.degrees(-1.0 - 1.2)), delta=0.2)
        self.assertAlmostEqual(s.harmonics_frame_phase_deg[1], math.degrees(2.0), delta=0.1)

    def test_relative_phase_does_not_depend_on_the_time_origin(self):
        n, t = series(pp=(4.0, 1.0), phases=(0.4, 2.0))
        a = ts.analyse(n, t)
        b = ts.analyse(n + 1000, t + 1000 * ts.LINE_S)
        self.assertAlmostEqual(a.harmonics_phase_deg[1], b.harmonics_phase_deg[1], delta=1e-3)

    def test_wander_of_a_random_walk_falls_as_the_square(self):
        n, t = series(pp=(1.0,), walk_s=0.2e-9, frames=120, seed=3)
        s = ts.analyse(n, t)
        self.assertAlmostEqual(s.wander_slope, 2.0, delta=0.4)
        self.assertIn("1-2 Hz", s.density_ns_per_rthz)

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


def pal_series(f_rot=25.0, pp=(6.0, 0.4), offset_ppm=-20.0, noise_s=0.3e-9, seed=2, frames=40):
    """0H of PAL's normal-sync lines (6-310 and 319-622 of each frame)."""
    n = np.arange(frames * 625)
    line = n % 625 + 1
    n = n[((line >= 6) & (line <= 310)) | ((line >= 319) & (line <= 622))]
    t = n * ts.PAL_LINE_S
    e = offset_ppm * 1e-6 * t
    for k, a in enumerate(pp, start=1):
        e = e + 0.5 * a * 1e-6 * np.cos(2 * math.pi * k * f_rot * t + 0.3 * k)
    e = e + np.random.default_rng(seed).normal(0, noise_s, t.size)
    return n, t + e


class PalTest(unittest.TestCase):
    def test_recovers_pal_cav_rotation_and_harmonics(self):
        n, t = pal_series()
        s = ts.analyse(n, t, line_s=ts.PAL_LINE_S, bands=ts.PAL_JITTER_BANDS_HZ)
        self.assertAlmostEqual(s.rotation_hz, 25.0, delta=2e-3)
        self.assertAlmostEqual(s.harmonics_us_pp[0], 6.0, delta=2e-3)
        self.assertAlmostEqual(s.harmonics_us_pp[1], 0.4, delta=2e-3)
        self.assertAlmostEqual(s.period_offset_ppm, -20.0, delta=0.05)
        self.assertIn("3000-7812.5 Hz", s.residual_bands_ns_rms)

    def test_pal_limits_are_iec_60856(self):
        # IEC 60856 §4.19.1: CAV 12 µs at 55 mm, 4.6 µs at 145 mm, above 25 Hz.
        self.assertEqual(ts.limit_and_corner(55, "cav", ts.PAL_LIMITS), (12.0, 25.0))
        self.assertEqual(ts.limit_and_corner(145, "cav", ts.PAL_LIMITS), (4.6, 25.0))
        self.assertEqual(ts.limit_and_corner(145, "clv", ts.PAL_LIMITS), (12.0, 9.0))
        s = ts.TimebaseSpectrum(lines=1, span_s=1, rotation_hz=25.0,
                                harmonics_us_pp=[6.0, 0.4, 0.0], period_offset_ppm=0,
                                drift_ppm_per_s=0, residual_ns_rms=0)
        self.assertAlmostEqual(ts.weighted_total(s, 55.0, "cav", ts.PAL_LIMITS), 6.0 + 0.4 / 4)

    def test_pal_eccentricity_at_25_hz(self):
        pp = ts.tbe_pp_us(50.0, 25.0, 55.0)
        self.assertAlmostEqual(pp, 50e-6 / 55e-3 / (math.pi * 25.0) * 1e6, delta=1e-4)
        self.assertAlmostEqual(ts.eccentricity_um(pp, 25.0, 55.0), 50.0, delta=1e-6)


if __name__ == "__main__":
    unittest.main()
