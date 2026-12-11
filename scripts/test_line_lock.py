# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Unit tests for line_lock.py, on synthetic FM RF of known line timing."""

from __future__ import annotations

import math
import unittest

import numpy as np

import line_lock as ll
import laservision_standard as lv

RATE = lv.RF_RATE_HZ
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
    ire = -40.0 * sync + 50.0 * gate * np.sin(2 * np.pi * lv.FSC_HZ * u)
    f = lv.BLANKING_HZ + ire * lv.HZ_PER_IRE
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


# PAL (IEC 60856): blanking 7.1 MHz, 800 kHz per 700 mV, sync −300 mV.
PAL_BLANKING_HZ = 7.1e6
PAL_HZ_PER_MV = 800e3 / 700
PAL_PILOT_HZ = 240 * 15625.0


# BT.1700's 625-line vertical intervals, in half lines (frame line + 0.5 for
# a line's second half): field 1's broad pulses start on 0H of line 1,
# field 2's in the middle of line 313; five equalising pulses either side.
PAL_BROAD = {1.0, 1.5, 2.0, 2.5, 3.0, 313.5, 314.0, 314.5, 315.0, 315.5}
PAL_EQUALISING = {623.5, 624.0, 624.5, 625.0, 625.5, 3.5, 4.0, 4.5, 5.0, 5.5,
                  311.0, 311.5, 312.0, 312.5, 313.0, 316.0, 316.5, 317.0, 317.5, 318.0}


def pal_rf(error, lines=LINES, first_line=1, vertical=False, pilot=True, sixth_pulse=False):
    """FM RF of `lines` PAL lines from frame line `first_line`: sync, the
    §9.1.2 pilot burst on the sync tip, and a burst on the continuous PAL
    subcarrier at ±45° about −U, the sign alternating line by line
    (BT.1700), displaced in time by error(t). With `vertical`, the vertical
    intervals' broad and equalising pulses (frame lines 623.5–5.5 and
    311–318) in place of normal sync; with `sixth_pulse`, field 1 has a
    sixth post-equalising pulse on line 6, as the PAL round trip's truth
    has, so its first normal sync is on line 7."""
    t = np.arange(int((lines + 1) * ll.PAL.line_s * RATE)) / RATE
    u = t - error(t)
    k = np.floor(u / ll.PAL.line_s)
    phase_in_line = u - k * ll.PAL.line_s
    frame_line = (first_line - 1 + k) % 625 + 1
    width = np.full(t.size, 4.7e-6)
    start = phase_in_line
    if vertical:
        second = phase_in_line >= 32e-6
        half = frame_line + 0.5 * second
        start = phase_in_line - 32e-6 * second
        equalising = set(PAL_EQUALISING) | ({6.0} if sixth_pulse else set())
        in_vertical = ((frame_line >= 311) & (frame_line <= 318)) | (frame_line >= 623) | \
            (frame_line <= 5) | (sixth_pulse & (frame_line == 6))
        width = np.where(in_vertical | second, 0.0, 4.7e-6)
        width = np.where(np.isin(half, list(equalising)), 2.35e-6, width)
        width = np.where(np.isin(half, list(PAL_BROAD)), 27.3e-6, width)
        # Line 623's first half is a normal line.
        width = np.where((frame_line == 623) & ~second, 4.7e-6, width)
    sync = np.where(width > 0, smooth_step(start / EDGE_S) - smooth_step((start - width) / EDGE_S), 0.0)
    pilot_gate = smooth_step((phase_in_line - 0.75e-6) / EDGE_S) - \
        smooth_step((phase_in_line - 3.68e-6) / EDGE_S)
    gate = smooth_step((phase_in_line - 5.6e-6) / EDGE_S) - smooth_step((phase_in_line - 7.85e-6) / EDGE_S)
    v_sign = np.where(frame_line % 2 == 0, 1.0, -1.0)
    burst_phase = np.pi + v_sign * np.pi / 4          # −U ± V
    # 570 mV before de-emphasis reads about 150 mV after it (|H| = 0.264 at
    # 4.43 MHz, IEC 60856 Figure 12), as a disc's pre-emphasised burst does.
    mv = -300.0 * sync + 570.0 * gate * np.sin(2 * np.pi * ll.PAL_FSC_HZ * u + burst_phase)
    if pilot:
        mv = mv + 300.0 * pilot_gate * np.sin(2 * np.pi * PAL_PILOT_HZ * u)
    f = PAL_BLANKING_HZ + mv * PAL_HZ_PER_MV
    return np.cos(2 * np.pi * np.cumsum(f) / RATE) * 8000.0


class PalLineTimingTest(unittest.TestCase):
    def measure(self, error, **kw):
        rf = pal_rf(error, **kw)
        t, phases, amps = ll.sync_times(rf, std=ll.PAL)
        numbers, kept = ll.number_lines(t, ll.PAL.line_s)
        keep = np.isin(t, kept)
        refined = ll.refine_with_burst(numbers, t[keep], phases[keep], amps[keep], std=ll.PAL)
        return numbers, t[keep], refined, error(refined)

    def test_finds_every_line_below_the_pilot_burst(self):
        numbers, _, _, _ = self.measure(lambda t: 0.0 * t)
        self.assertGreaterEqual(numbers.size, LINES - 2)
        np.testing.assert_array_equal(np.diff(numbers), 1)

    def test_follows_a_sinusoidal_time_base_error_through_the_v_switch(self):
        error = lambda t: 0.4e-6 * np.sin(2 * np.pi * 700.0 * t)
        numbers, _, refined, truth = self.measure(error)
        measured = ll.time_base_error(numbers, refined, ll.PAL.line_s)
        d = (measured - (truth - truth.mean()))[2:-2]
        self.assertLess(np.std(d), 0.3e-9)

    def test_burst_refinement_is_more_precise_than_the_sync_edge(self):
        error = lambda t: 0.25e-6 * np.sin(2 * np.pi * 600.0 * t) + 2e-4 * t
        numbers, sync, refined, truth = self.measure(error)
        truth = truth - truth.mean()
        d_sync = ll.time_base_error(numbers, sync, ll.PAL.line_s) - truth
        d_burst = ll.time_base_error(numbers, refined, ll.PAL.line_s) - truth
        self.assertLess(np.std(d_burst[2:-2]), 0.5 * np.std(d_sync[2:-2]))

    def test_one_offset_for_both_parities_would_not_follow_the_switch(self):
        # Without the per-parity constant, the ±45° swing reads as ±7 ns.
        error = lambda t: 0.0 * t
        rf = pal_rf(error)
        t, phases, amps = ll.sync_times(rf, std=ll.PAL)
        numbers, kept = ll.number_lines(t, ll.PAL.line_s)
        keep = np.isin(t, kept)
        no_switch = ll.LockStandard(**{**ll.PAL.__dict__, "burst_switch": False})
        wrong = ll.refine_with_burst(numbers, t[keep], phases[keep], amps[keep], std=no_switch)
        right = ll.refine_with_burst(numbers, t[keep], phases[keep], amps[keep], std=ll.PAL)
        self.assertGreater(np.std(ll.time_base_error(numbers, wrong, ll.PAL.line_s)), 5e-9)
        self.assertLess(np.std(ll.time_base_error(numbers, right, ll.PAL.line_s)[2:-2]), 0.3e-9)


class PalFrameTest(unittest.TestCase):
    def test_frame_starts_from_the_field_spacing(self):
        # Three frames' normal-sync lines (6-310 and 319-622), frame line 1
        # numbered 101, 726 and 1351. The first frame has no vertical
        # interval before it in the series, so its start is not found.
        frame = np.array([n for n in range(1, 626) if 6 <= n <= 310 or 319 <= n <= 622])
        numbers = np.concatenate([frame + 100, frame + 725, frame + 1350])
        starts = ll.frame_starts(numbers, ll.PAL)
        np.testing.assert_array_equal(starts, [726, 1351])
        np.testing.assert_array_equal(ll.whole_frame_starts(numbers, ll.PAL), [726])

    def test_every_third_sample_is_on_the_cvbs_lattice(self):
        u = ll.frame_grid(0, ll.PAL_SAMPLES_PER_FRAME, ll.PAL, 0, 9)
        lattice = (np.arange(3) + 0.5) * 625 / ll.PAL_FRAME_4FSC
        np.testing.assert_allclose(u[::3], lattice, rtol=0, atol=1e-12)
        self.assertAlmostEqual(u[1] - u[0], 625 / ll.PAL_SAMPLES_PER_FRAME, delta=1e-15)

    def test_frame_locked_video_reads_the_frame_lines_numbered(self):
        # A frame from line 600 of one frame: frame line 1 starts 26 lines in.
        rf = pal_rf(lambda t: 30e-9 * np.sin(2 * np.pi * 400.0 * t), lines=700,
                    first_line=600, vertical=True)
        numbers, times = ll.line_timing(rf, ll.PAL)
        starts = ll.whole_frame_starts(numbers, ll.PAL)
        self.assertEqual(starts.size, 1)
        video, _ = ll.frame_locked_video(rf, numbers, times, starts)
        import cvbs_compare_pal as cp
        frame = video[0]
        # Sync at 0H of every normal-sync line, blanking at the back porch.
        for ln in (6, 100, 319, 622):
            self.assertLess(cp.level(frame, ln, 1.0, 3.5, False) + 300.0, 60.0)
            self.assertLess(abs(cp.level(frame, ln, *cp.BACK_PORCH)), 10.0)
        # The vertical interval's broad pulses, and no pulse in line 318's
        # second half.
        self.assertLess(cp.level(frame, 315, 10.0, 25.0, False) + 300.0, 60.0)
        self.assertLess(abs(cp.level(frame, 318, 40.0, 60.0, False)), 60.0)

    def test_field_one_from_the_broad_pulses_with_a_sixth_equalising_pulse(self):
        # With a sixth post-equalising pulse field 1's first normal sync is
        # on line 7, so the spacing rule takes field 2 for field 1; the
        # broad pulses' phase does not.
        rf = pal_rf(lambda t: 0.0 * t, lines=700, first_line=600, vertical=True,
                    sixth_pulse=True)
        numbers, times = ll.line_timing(rf, ll.PAL)
        # Three vertical intervals: fields 1, 2 and 1.
        x = ll.broad_pulse_lines(rf, numbers, times)
        self.assertEqual(x.size, 3)
        start = ll.whole_frame_starts(numbers, ll.PAL, rf=rf, times=times)
        self.assertEqual(start.size, 1)
        np.testing.assert_allclose(x - start[0], [0.0, 312.5, 625.0], atol=0.05)
        self.assertNotEqual(list(ll.frame_starts(numbers, ll.PAL)), [start[0]])
        video, _ = ll.frame_locked_video(rf, numbers, times, start)
        import cvbs_compare_pal as cp
        self.assertLess(cp.level(video[0], 1, 10.0, 25.0, False) + 300.0, 60.0)
        self.assertLess(cp.level(video[0], 314, 10.0, 25.0, False) + 300.0, 60.0)
        self.assertLess(abs(cp.level(video[0], 313, 10.0, 25.0, False)), 60.0)


class ResamplingTest(unittest.TestCase):
    def test_windowed_sinc_reproduces_a_band_limited_signal(self):
        n = np.arange(4096)
        x = np.cos(2 * np.pi * 0.2 * n) + 0.5 * np.sin(2 * np.pi * 0.37 * n + 1.0)
        p = 100 + np.arange(3000) * 0.93 + 0.1 * np.sin(np.arange(3000) / 50)
        want = np.cos(2 * np.pi * 0.2 * p) + 0.5 * np.sin(2 * np.pi * 0.37 * p + 1.0)
        self.assertLess(np.max(np.abs(ll.windowed_sinc(x, p) - want)), 1e-3)

    def test_frame_locked_rf_undoes_a_delay(self):
        numbers = np.arange(0, 640)
        times = 2e-6 + numbers * ll.PAL.line_s
        rf = np.cos(2 * np.pi * 7.1e6 * np.arange(int(641 * ll.PAL.line_s * RATE)) / RATE)
        spf = 3 * 2000                     # a short frame keeps the test fast
        std = ll.LockStandard(**{**ll.PAL.__dict__, "lines_per_frame": 2})
        out = ll.frame_locked_rf(rf, numbers, times, np.array([10]), spf, std)
        u = ll.frame_grid(10, spf, std)
        want = np.cos(2 * np.pi * 7.1e6 * (2e-6 + u * ll.PAL.line_s))
        self.assertLess(np.max(np.abs(out[0] - want)), 2e-3)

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
