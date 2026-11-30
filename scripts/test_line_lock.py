# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Unit tests for line_lock.py, on synthetic FM RF of known line timing."""

from __future__ import annotations

import math
import unittest

import numpy as np

import line_lock as ll
import reference_demod as rd

RATE = rd.RF_RATE_HZ
LINES = 40
EDGE_S = 140e-9            # sync and burst rise time


def smooth_step(x):
    return np.clip(0.5 - 0.5 * np.cos(np.pi * np.clip(x, 0, 1)), 0, 1)


def synthetic_rf(error, lines=LINES):
    """FM RF of `lines` NTSC lines with sync, blanking and a burst whose
    subcarrier runs continuously, displaced in time by error(t) seconds."""
    t = np.arange(int((lines + 1) * ll.LINE_S * RATE)) / RATE
    u = t - error(t)                       # recorded time read at playback time t
    phase_in_line = np.mod(u, ll.LINE_S)
    sync = smooth_step(phase_in_line / EDGE_S) - smooth_step((phase_in_line - 4.7e-6) / EDGE_S)
    gate = smooth_step((phase_in_line - 5.3e-6) / EDGE_S) - smooth_step((phase_in_line - 7.8e-6) / EDGE_S)
    # 50 IRE before de-emphasis reads about 20 IRE after it, as a disc's burst does.
    ire = -40.0 * sync + 50.0 * gate * np.sin(2 * np.pi * rd.FSC_HZ * u)
    f = rd.BLANKING_HZ + ire * rd.HZ_PER_IRE
    return np.cos(2 * np.pi * np.cumsum(f) / RATE) * 8000.0


class LineTimingTest(unittest.TestCase):
    def measure(self, error):
        rf = synthetic_rf(error)
        t, phases, amps = ll.sync_times(rf)
        numbers, kept = ll.number_lines(t)
        keep = np.isin(t, kept)
        refined = ll.refine_with_burst(numbers, t[keep], phases[keep], amps[keep])
        truth = error(refined)
        return numbers, t[keep], refined, truth

    def test_follows_a_sinusoidal_time_base_error(self):
        error = lambda t: 0.4e-6 * np.sin(2 * np.pi * 900.0 * t)
        numbers, _, refined, truth = self.measure(error)
        self.assertGreater(numbers.size, LINES - 3)
        measured = ll.time_base_error(numbers, refined)
        d = (measured - (truth - truth.mean()))[2:-2]   # the end lines' slope is one-sided
        self.assertLess(np.std(d), 0.3e-9)

    def test_burst_refinement_is_more_precise_than_the_sync_edge(self):
        error = lambda t: 0.25e-6 * np.sin(2 * np.pi * 600.0 * t) + 2e-4 * t
        numbers, sync, refined, truth = self.measure(error)
        truth = truth - truth.mean()
        d_sync = ll.time_base_error(numbers, sync) - truth
        d_burst = ll.time_base_error(numbers, refined) - truth
        self.assertLess(np.std(d_burst[2:-2]), 0.5 * np.std(d_sync[2:-2]))

    def test_numbering_leaves_gaps_for_missing_lines(self):
        times = np.array([0, 1, 2, 5, 6, 6.5, 7]) * ll.LINE_S + 1e-6
        numbers, kept = ll.number_lines(times)
        np.testing.assert_array_equal(numbers, [0, 1, 2, 5, 6, 7])
        self.assertEqual(kept.size, 6)

    def test_line_time_fills_a_gap_on_a_smooth_error(self):
        numbers = np.concatenate([np.arange(0, 30), np.arange(40, 70)])
        error = lambda n: 1e-7 * (n / 70.0) ** 3
        times = numbers * ll.LINE_S + error(numbers)
        grid = np.arange(0, 69, 0.25)
        got = ll.line_time(numbers, times, grid) - grid * ll.LINE_S
        self.assertLess(np.max(np.abs(got - error(grid))), 1e-12)


class ResamplingTest(unittest.TestCase):
    def test_windowed_sinc_reproduces_a_band_limited_signal(self):
        n = np.arange(4096)
        x = np.cos(2 * np.pi * 0.2 * n) + 0.5 * np.sin(2 * np.pi * 0.37 * n + 1.0)
        p = 100 + np.arange(3000) * 0.93 + 0.1 * np.sin(np.arange(3000) / 50)
        want = np.cos(2 * np.pi * 0.2 * p) + 0.5 * np.sin(2 * np.pi * 0.37 * p + 1.0)
        self.assertLess(np.max(np.abs(ll.windowed_sinc(x, p) - want)), 1e-3)

    def test_locked_rf_has_whole_lines_and_undoes_a_delay(self):
        numbers = np.arange(0, 6)
        times = 2e-6 + numbers * ll.LINE_S
        rf = np.cos(2 * np.pi * 8.1e6 * np.arange(int(7 * ll.LINE_S * RATE)) / RATE)
        locked = ll.locked_rf(rf, numbers, times)
        self.assertEqual(locked.size, 5 * ll.SAMPLES_PER_LINE)
        k = np.arange(locked.size)
        want = np.cos(2 * np.pi * 8.1e6 * (2e-6 + k * ll.LINE_S / ll.SAMPLES_PER_LINE))
        self.assertLess(np.max(np.abs(locked - want)), 2e-3)


if __name__ == "__main__":
    unittest.main()
