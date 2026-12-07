# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Self-tests of the PAL round-trip comparator on synthetic PAL frames.

    python3 -E -m unittest discover -s scripts -p 'test_*.py'
"""

import math
import unittest
from fractions import Fraction

import numpy as np

import cvbs_compare as cc
import cvbs_compare_pal as cp

FSC = float(cp.FSC_HZ)
RATE = float(cp.RATE_HZ)


def frame_times():
    """Every sample's (line, µs from that line's 0H), on the PAL lattice."""
    n = np.arange(cp.FRAME_SAMPLES)
    x = (n + 0.5) * 625 / 709_379  # lines since 0H of line 1
    line = np.floor(x).astype(int) + 1
    return line, (x - (line - 1)) * 64.0


def synthetic_frame(u_phase_deg=0.0):
    """Sync, burst on lines 7-309 and 320-621, blanking elsewhere, in mV.

    The burst is −U ± V at 135°/225° (BT.1700), the V sign alternating by
    line, around a +U axis at `u_phase_deg` at 0H of line 1.
    """
    line, t = frame_times()
    x = np.where(t < 4.7, -300.0, 0.0)
    burst = (t >= 5.6) & (t < 7.85) & (((line >= 7) & (line <= 309))
                                         | ((line >= 320) & (line <= 621)))
    n = np.arange(cp.FRAME_SAMPLES)
    # Subcarrier at sample n: +U phase at n = −½ is u_phase_deg.
    phase = np.radians(u_phase_deg) + np.pi / 2 * (n + 0.5)
    v_sign = np.where(line % 2 == 0, 1.0, -1.0)
    x = x + burst * 150 * np.cos(phase + np.radians(180.0 + v_sign * -45.0))
    return x


def put_biphase(frame, line, code):
    """IEC 60856 Figure 14: 2 µs cells from 10.5 µs, rise at the centre for 1."""
    lines, t = frame_times()
    on = lines == line
    for k in range(24):
        bit = (code >> (23 - k)) & 1
        start = 10.5 + 2 * k
        first = on & (t >= start) & (t < start + 1)
        second = on & (t >= start + 1) & (t < start + 2)
        frame[first] = 0.0 if bit else 700.0
        frame[second] = 700.0 if bit else 0.0


class FrameTest(unittest.TestCase):
    def test_lines_hold_1135_samples_but_four(self):
        # Metrics document: lines 79, 235, 391 and 547 hold 1136 samples.
        starts = [math.ceil(cp.zero_h(line)) for line in range(1, 627)]
        lengths = np.diff(starts)
        self.assertEqual(int(lengths.sum()), cp.FRAME_SAMPLES)
        self.assertEqual(sorted(np.flatnonzero(lengths == 1136) + 1), [79, 235, 391, 547])

    def test_zero_h_of_line_one_is_half_a_sample_before_sample_zero(self):
        self.assertEqual(cp.zero_h(1), Fraction(-1, 2))
        self.assertEqual(cp.zero_h(626), cp.FRAME_SAMPLES - Fraction(1, 2))

    def test_windows_are_whole_cycles(self):
        for line in (6, 79, 333):
            self.assertEqual(cp.window(line, 8.6, 10.1).size % 4, 0)
            t = cp.times_us(line, cp.window(line, 8.6, 10.1, False))
            self.assertGreaterEqual(t[0], 8.6)
            self.assertLessEqual(t[-1], 10.1)


class ChromaTest(unittest.TestCase):
    def test_phasor_reads_a_subcarrier_on_any_line(self):
        n = np.arange(cp.FRAME_SAMPLES)
        frame = 210 * np.cos(np.pi / 2 * n + 0.7)
        for line in (20, 79, 333):
            p = cp.fsc_phasor(frame, line, 35.4, 58.0)
            self.assertAlmostEqual(abs(p), 210, places=6)
            self.assertAlmostEqual(np.angle(p), 0.7, places=6)

    def test_u_phase_and_sequence_follow_the_frame(self):
        # 709 379 ≡ 3 (mod 4): the next frame's +U phase is 270° on.
        for phase in (0.0, 270.0, 180.0, 90.0):
            got = cp.u_phase_at_line_1(synthetic_frame(phase))
            self.assertAlmostEqual(cc.wrap_degrees(got - phase), 0.0, places=6)
        positions = [cp.sequence_position(cp.u_phase_at_line_1(synthetic_frame(p)))
                     for p in (0.0, 270.0, 180.0, 90.0)]
        self.assertEqual(positions, [(positions[0] + k) % 4 for k in range(4)])


class VbiTest(unittest.TestCase):
    def test_biphase_codes_decode(self):
        for code in (0x88FFFF, 0xF00001, 0x8BA027, 0xF12345):
            frame = synthetic_frame()
            put_biphase(frame, 17, code)
            self.assertEqual(cp.decode_biphase(frame, 17), code)

    def test_picture_number_from_field_one_lines(self):
        frame = synthetic_frame()
        for line in (17, 18):
            put_biphase(frame, line, 0xF00042)
        vbi = cp.read_vbi(frame)
        self.assertEqual((vbi.picture, vbi.first_field), (42, 1))

    def test_blank_line_has_no_code(self):
        self.assertIsNone(cp.decode_biphase(synthetic_frame(), 17))


class LevelTest(unittest.TestCase):
    def test_offset_moves_every_level_metric(self):
        truth = synthetic_frame()
        metrics = cp.metric_table()
        cp.measure_pair("p", truth, truth + 14.0, metrics, False)
        self.assertEqual(metrics["V3"].summary()["verdict"], "confirmed")
        # The back porch of every normal-sync line moves by the offset.
        line = 100
        moved = cp.level(truth + 14.0, line, *cp.BACK_PORCH) - cp.level(truth, line,
                                                                         *cp.BACK_PORCH)
        self.assertAlmostEqual(moved, 14.0, places=9)

    def test_a_decode_flat_across_the_burst_is_no_phase(self):
        line, t = frame_times()
        n = np.arange(cp.FRAME_SAMPLES)
        truth = synthetic_frame() + np.where(t > 12.0, 350.0 + 150 * np.cos(
            np.pi / 2 * (n + 0.5)), 0.0)
        decoded = truth.copy()
        decoded[line == cp.LINE_333] = 0.0
        metrics = cp.metric_table()
        cp.measure_pair("p", truth, decoded, metrics, True)
        self.assertTrue(math.isnan(metrics["C2e"].values[0][1]))
        self.assertTrue(math.isnan(metrics["C1b"].values[0][1]))


class StandardBurstTest(unittest.TestCase):
    def test_pal_burst_keeps_amplitude_and_phase(self):
        import standard_burst as sb
        frame = synthetic_frame(30.0)
        out, replaced = sb.standard_burst_pal(frame)
        self.assertEqual(replaced, 303 + 302)  # lines 7-309 and 320-621
        for line in (7, 8, 333):
            a, b = cp.fsc_phasor(frame, line, *cp.BURST), cp.fsc_phasor(out, line, *cp.BURST)
            self.assertAlmostEqual(abs(b) / abs(a), 1.0, delta=0.01)
            self.assertAlmostEqual(cc.wrap_degrees(math.degrees(np.angle(b / a))), 0.0,
                                   delta=0.5)
        lines, t = frame_times()
        outside = (t < sb.PAL_REGION_US[0]) | (t > sb.PAL_REGION_US[1])
        np.testing.assert_array_equal(out[outside], frame[outside])

    def test_pal_burst_is_ten_cycles_from_5_6_us(self):
        import standard_burst as sb
        t = np.linspace(5.0, 8.5, 35001)
        env = sb.pal_envelope(t)
        half = t[env >= 0.5]
        self.assertAlmostEqual(half[0], sb.PAL_BURST_START_US, delta=1e-3)
        self.assertAlmostEqual((half[-1] - half[0]) * FSC * 1e-6, 10.0, delta=0.01)


if __name__ == "__main__":
    unittest.main()
