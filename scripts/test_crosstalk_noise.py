# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Unit tests for crosstalk_noise.py, on synthetic signals of known noise,
crosstalk and lag."""

from __future__ import annotations

import math
import unittest

import numpy as np

import crosstalk_noise as xn

RATE = xn.LOCKED_RATE
N = 4096


def fm_line(n=N, seed=0):
    """A carrier at 8.1 MHz frequency-modulated by a fixed random video."""
    rng = np.random.default_rng(seed)
    video = np.convolve(rng.normal(0, 1, n), np.ones(40) / 40, mode="same")
    f = 8.1e6 + 0.6e6 * video / max(np.max(np.abs(video)), 1e-9)
    return 2 * np.pi * np.cumsum(f) / RATE


class NoiseTest(unittest.TestCase):
    def frames(self, cnr_db, pm_rad=0.0, frames=24, seed=1, am_depth=0.0):
        rng = np.random.default_rng(seed)
        theta = fm_line()
        # The read carrier's envelope varies along a line (the readout's MTF).
        amp = 1.0 + am_depth * np.sin(2 * np.pi * np.arange(N) / 900)
        n0 = (np.mean(amp ** 2) / 2) / (30e3 * 10 ** (cnr_db / 10))
        sigma = math.sqrt(n0 * RATE / 2)
        out = []
        for k in range(frames):
            wander = 0.0
            if pm_rad:
                w = np.convolve(rng.normal(0, 1, N), np.ones(400) / 400, mode="same")
                wander = pm_rad * w / np.std(w)
            x = amp * np.cos(theta + wander + rng.uniform(0, 2 * np.pi)) + rng.normal(0, sigma, N)
            out.append(xn.analytic(x))
        return np.array(out)

    def test_cnr_from_the_in_phase_part_matches_the_added_noise(self):
        res = xn.noise_line(self.frames(60.0), slice(200, N - 200))
        self.assertAlmostEqual(res["cnr_30khz_db"], 60.0, delta=0.6)
        self.assertAlmostEqual(res["pm_over_am_low_db"], 0.0, delta=0.6)
        self.assertAlmostEqual(res["pm_over_am_high_db"], 0.0, delta=0.6)
        self.assertAlmostEqual(res["cnr_30khz_pm_db"], 60.0, delta=0.6)

    def test_slow_phase_wander_shows_as_quadrature_excess_at_low_offsets_only(self):
        res = xn.noise_line(self.frames(60.0, pm_rad=0.05), slice(200, N - 200))
        self.assertAlmostEqual(res["cnr_30khz_db"], 60.0, delta=0.8)
        self.assertGreater(res["pm_over_am_low_db"], 6.0)
        self.assertLess(abs(res["pm_over_am_high_db"]), 1.0)

    def test_additive_noise_does_not_follow_the_envelope(self):
        res = xn.noise_line(self.frames(55.0, frames=40, am_depth=0.4), slice(200, N - 200))
        self.assertGreater(res["envelope_range"], 0.5)
        self.assertLess(abs(res["am_power_vs_envelope_slope"]), 0.15)


class CrosstalkTest(unittest.TestCase):
    LINES, LEN = 24, 1500

    def picture(self, seed):
        return np.array([np.exp(1j * fm_line(self.LEN, seed * 100 + i)) for i in range(self.LINES)])

    def test_recovers_the_neighbour_coefficient_at_a_run_boundary(self):
        rng = np.random.default_rng(5)
        a, b = self.picture(1), self.picture(2)
        eps = 10 ** (-40 / 20)
        def frame(own, outer=None, inner=None):
            z = own * np.exp(1j * rng.uniform(0, 2 * np.pi, (self.LINES, 1)))
            for nb in (outer, inner):
                if nb is not None:
                    z = z + eps * nb * np.exp(1j * rng.uniform(0, 2 * np.pi, (self.LINES, 1)))
            return z + rng.normal(0, 1e-3, z.shape) + 1j * rng.normal(0, 1e-3, z.shape)
        # Runs A A A A | B B B B: a_last's outer neighbour is B, b_first's inner is A.
        z = np.array([frame(a), frame(a), frame(a), frame(a, outer=b),
                      frame(b, inner=a), frame(b), frame(b), frame(b)])
        cols = slice(None)
        eps_o, _ = xn.joint_coefficient(z[3][:, cols], z[2][:, cols], z[4][:, cols])
        eps_n, _ = xn.joint_coefficient(z[1][:, cols], z[0][:, cols], z[5][:, cols])
        self.assertAlmostEqual(20 * math.log10(xn.coherent_epsilon(eps_o)), -40.0, delta=1.0)
        self.assertLess(20 * math.log10(xn.coherent_epsilon(eps_n)), -55.0)

    def test_lag_search_finds_a_delayed_copy(self):
        rng = np.random.default_rng(7)
        n = 400_000
        zh = (rng.normal(0, 1, n) + 1j * rng.normal(0, 1, n))
        period, eps = 150_000.0, 10 ** (-20 / 20)
        lag = 37
        zh[int(period) + lag:] += eps * zh[: n - int(period) - lag].copy()
        segs = [(int(period) + 40_000 + 3000 * k, 1500, 0.0) for k in range(20)]
        lags, e2, count = xn.lag_search(zh, segs, period, -1, 0.0, span=0.001)
        self.assertEqual(count, 20)
        self.assertEqual(int(lags[int(np.argmax(e2))]), -lag)


class FramingTest(unittest.TestCase):
    def test_frame_starts_follow_the_vertical_interval_gaps(self):
        numbers = []
        for frame in range(3):
            base = 525 * frame + 100
            numbers += list(range(base + 9, base + 262))       # field 1: lines 10-262
            numbers += list(range(base + 272, base + 525))     # field 2: lines 273-525
        starts = xn.frame_start_numbers(np.array(numbers))
        # The first frame has no gap before its field 1, so it is not found.
        np.testing.assert_array_equal(starts, [625, 1150])


class PalTest(unittest.TestCase):
    def test_pal_frame_starts_follow_the_313_line_field(self):
        frame = [n for n in range(1, 626) if 6 <= n <= 310 or 319 <= n <= 622]
        numbers = np.array([n + 625 * k + 100 for k in range(3) for n in frame])
        np.testing.assert_array_equal(xn.frame_start_numbers(numbers, xn.PAL), [726, 1351])

    def test_noise_averages_the_four_pal_colour_frames_apart(self):
        # A line part whose phase takes four values in turn (PAL's 8-field
        # sequence): averaging every fourth frame leaves the noise alone;
        # averaging alternate frames, as NTSC does, leaves the sequence in
        # the quadrature part at low offsets.
        import dataclasses
        rng = np.random.default_rng(3)
        rate = xn.PAL.locked_rate
        n = 4096
        theta = 2 * np.pi * 7.1e6 * np.arange(n) / rate
        gate = (np.arange(n) > 1000) & (np.arange(n) < 1600)
        cnr_db = 58.0
        sigma = math.sqrt((0.5 / (30e3 * 10 ** (cnr_db / 10))) * rate / 2)
        frames = []
        for k in range(32):
            step = 0.3 * gate * math.cos(k * math.pi / 2)
            x = np.cos(theta + step + rng.uniform(0, 2 * np.pi)) + rng.normal(0, sigma, n)
            frames.append(xn.analytic(x, rate, xn.PAL.band_hz))
        z = np.array(frames)
        res = xn.noise_line(z, slice(200, n - 200), xn.PAL)
        self.assertAlmostEqual(res["cnr_30khz_db"], cnr_db, delta=0.8)
        self.assertLess(abs(res["pm_over_am_low_db"]), 1.0)
        two = dataclasses.replace(xn.PAL, colour_frames=2)
        wrong = xn.noise_line(z, slice(200, n - 200), two)
        self.assertGreater(wrong["pm_over_am_low_db"], 6.0)

    def test_pal_frame_analytic_gives_whole_lines(self):
        frame = np.cos(2 * np.pi * 7.1e6 * np.arange(xn.PAL.frame_samples) / xn.PAL.locked_rate)
        z = xn.frame_analytic(frame.astype(np.float32), xn.PAL)
        self.assertEqual(z.shape, (625, 3405))
        self.assertAlmostEqual(float(np.median(np.abs(z[300]))), 1.0, delta=0.01)


if __name__ == "__main__":
    unittest.main()
