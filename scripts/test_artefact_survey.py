# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Unit tests for artefact_survey.py on synthetic RF of known speed, lines,
products, echo and dropouts."""

from __future__ import annotations

import unittest

import numpy as np
from scipy import signal

import artefact_survey as asv

RATE = asv.RATE_HZ


def fm_rf(n: int, speed: float = 1.0, seed: int = 1, audio_level: float = 0.1,
          standard: str = "NTSC") -> np.ndarray:
    """A carrier frequency-modulated by noise about 8.5 MHz and the two
    analogue audio carriers, all read at `speed` (every frequency scaled)."""
    rng = np.random.default_rng(seed)
    t = np.arange(n) / RATE
    mod = np.convolve(rng.normal(0, 1, n), np.ones(400) / 400, mode="same")
    mod = mod / np.std(mod) * 0.5e6
    phase = 2 * np.pi * np.cumsum(speed * (8.5e6 + mod)) / RATE
    x = np.cos(phase)
    for f in asv.AUDIO_CARRIERS_HZ[standard]:
        x += audio_level * np.cos(2 * np.pi * speed * f * t + rng.uniform(0, 2 * np.pi))
    return x


class SpeedTest(unittest.TestCase):
    def test_spectrum_shift_recovers_the_speed(self):
        n = int(asv.BLOCK_S * RATE)
        axis = asv.log_axis(*asv.SPEED_BAND_HZ)
        f, ref = asv.welch(fm_rf(n), asv.BLOCK_SEGMENT)
        ref_density = asv.log_density(f, ref, axis)
        for speed in (0.05, 0.3, 0.62, 0.95, 1.01):
            _, p = asv.welch(fm_rf(n, speed, seed=2), asv.BLOCK_SEGMENT)
            s = asv.speed_from_spectrum(f, p, ref_density, axis)
            self.assertAlmostEqual(s / speed, 1.0, delta=0.02, msg=f"speed {speed}")

    def test_audio_carriers_refine_the_speed(self):
        n = int(asv.BLOCK_S * RATE)
        f, p = asv.welch(fm_rf(n, 0.8123), asv.BLOCK_SEGMENT)
        s = asv.speed_from_audio(f, p, 0.80, "NTSC")
        self.assertIsNotNone(s)
        self.assertAlmostEqual(s, 0.8123, delta=3e-4)

    def test_no_audio_carriers_gives_no_refinement(self):
        n = int(asv.BLOCK_S * RATE)
        f, p = asv.welch(fm_rf(n, 0.8, audio_level=0.0), asv.BLOCK_SEGMENT)
        self.assertIsNone(asv.speed_from_audio(f, p, 0.8, "NTSC"))

    def test_timeline_finds_silent_lead_and_run_up(self):
        block = int(asv.BLOCK_S * RATE)
        rng = np.random.default_rng(3)
        parts = [rng.normal(0, 0.01, 10 * block)]                     # 0.2 s silent
        for k in range(40):                                            # run-up over 0.8 s
            parts.append(fm_rf(block, 0.2 + 0.8 * k / 39, seed=10 + k) + rng.normal(0, 0.01, block))
        for k in range(60):                                            # 1.2 s at speed
            parts.append(fm_rf(block, 1.0, seed=100 + k) + rng.normal(0, 0.01, block))
        t = asv.start_timeline(np.concatenate(parts), "NTSC")
        out = asv.summarise_start(t)
        self.assertAlmostEqual(out["silent_lead_s"], 0.2, delta=1e-9)
        self.assertAlmostEqual(out["marks_s"]["0.5"], 0.2 + 0.02 * np.ceil(39 * 0.3 / 0.8), delta=0.03)
        self.assertAlmostEqual(out["nominal_s"], 0.98, delta=0.05)
        self.assertLess(abs(out["overshoot"]), 0.005)


class LinesTest(unittest.TestCase):
    def test_a_line_is_found_with_its_power(self):
        n = 1 << 22
        rng = np.random.default_rng(4)
        t = np.arange(n) / RATE
        x = rng.normal(0, 1, n) + 0.05 * np.cos(2 * np.pi * 8.4672e6 * t)
        lines = asv.find_lines(x)
        hit = [line for line in lines if abs(line["frequency_hz"] - 8.4672e6) < 60]
        self.assertEqual(len(hit), 1)
        self.assertAlmostEqual(10 * np.log10(hit[0]["power"] / (0.05 ** 2 / 2)), 0.0, delta=0.5)
        self.assertLessEqual(len(lines), 2)

    def test_line_power_at_measures_the_line(self):
        n = 1 << 22
        rng = np.random.default_rng(5)
        t = np.arange(n) / RATE
        x = rng.normal(0, 1, n) + 0.1 * np.cos(2 * np.pi * 2.2562e6 * t)
        power, over = asv.line_power_at(x, 2.2562e6 + 30)
        self.assertAlmostEqual(10 * np.log10(power / (0.1 ** 2 / 2)), 0.0, delta=0.5)
        self.assertGreater(over, 20)


class ProductsTest(unittest.TestCase):
    def test_a_square_law_gives_its_products(self):
        n = 1 << 21
        rng = np.random.default_rng(6)
        t = np.arange(n) / RATE
        f1, f2 = asv.AUDIO_CARRIERS_HZ["NTSC"]
        dev = np.convolve(rng.normal(0, 1, n), np.ones(2000) / 2000, mode="same")
        dev = dev / np.std(dev) * 30e3
        th1 = 2 * np.pi * np.cumsum(f1 + dev) / RATE
        th2 = 2 * np.pi * np.cumsum(f2 - dev) / RATE
        a = 0.1
        x = a * np.cos(th1) + a * np.cos(th2) + rng.normal(0, 0.05, n)
        k = 0.5
        y = x + k * x ** 2
        r = asv.subcarrier_products(y, "NTSC")
        # k·x² holds k·a² cos(θ2 − θ1) at f_II − f_I: a·k re carrier I's amplitude a.
        self.assertAlmostEqual(r["f_II − f_I"]["re_I_db"], 20 * np.log10(k * a), delta=0.3)
        self.assertAlmostEqual(r["2f_I"]["re_I_db"], 20 * np.log10(k * a / 2), delta=0.3)
        self.assertLess(r["f_II − f_I"]["floor_re_I_db"], 20 * np.log10(k * a) - 25)
        # nothing of third order
        self.assertLess(r["2f_I − f_II"]["re_I_db"], 20 * np.log10(k * a) - 25)

    def test_linear_rf_has_no_products(self):
        n = 1 << 21
        x = fm_rf(n, 1.0, seed=7) + np.random.default_rng(8).normal(0, 0.05, n)
        r = asv.subcarrier_products(x, "NTSC")
        for name in asv.PRODUCTS:
            self.assertLess(r[name]["re_I_db"], -45, msg=name)


class EchoTest(unittest.TestCase):
    @staticmethod
    def synced_fm(n: int, seed: int = 9):
        """A carrier at blanking with a sync tip of 4.7 µs every line, and
        noise-modulated video between: (rf, the leading edges)."""
        rng = np.random.default_rng(seed)
        t = np.arange(n) / RATE
        line = 63.556e-6
        within = np.mod(t, line)
        f = np.where(within < 4.7e-6, 7.6e6, 8.1e6)
        video = (within > 10e-6) & (within < 62e-6)
        noise = np.convolve(rng.normal(0, 1, n), np.ones(200) / 200, mode="same")
        f = f + video * (0.5e6 + 0.4e6 * noise / np.std(noise))
        x = np.cos(2 * np.pi * np.cumsum(f) / RATE)
        edges = np.arange(line, n / RATE - line, line)
        return x + rng.normal(0, 0.01, n), edges

    def test_an_echo_is_found_with_its_delay_and_gain(self):
        x, edges = self.synced_fm(1 << 21)
        delay, g = 1.2e-6, 0.03
        k = int(round(delay * RATE))
        y = x.copy()
        y[k:] += g * x[:-k]
        offsets, gain, lines, _ = asv.edge_beat_profile(y, edges, "NTSC")
        r = asv.echo_from_profile(offsets, gain)
        self.assertGreater(lines, 400)
        # under one beat period the gain reads up to 6 dB high (module notes)
        self.assertGreater(r["gain_db"], 20 * np.log10(g) - 2.0)
        self.assertLess(r["gain_db"], 20 * np.log10(g) + 6.5)
        # to within a quarter of the beat period (0.5 µs NTSC)
        self.assertAlmostEqual(r["delay_us"], delay * 1e6, delta=0.5)

    def test_no_echo_reads_below_minus_40_db(self):
        x, edges = self.synced_fm(1 << 21)
        offsets, gain, _, _ = asv.edge_beat_profile(x, edges, "NTSC")
        self.assertLess(asv.echo_from_profile(offsets, gain)["gain_db"], -40)


class JumpsTest(unittest.TestCase):
    def test_a_crossing_is_counted_and_timed(self):
        rate = asv.JUMP_RATE_HZ
        env = np.ones(int(0.05 * rate))
        # 30 tracks crossed from 10 ms, the rate rising to 20 kHz and falling
        tracks = 30
        t_start, duration = 0.010, 0.0022
        u = np.linspace(0, 1, int(duration * rate))
        position = tracks * (u - np.sin(2 * np.pi * u) / (2 * np.pi))   # accelerate, decelerate
        a = int(t_start * rate)
        env[a:a + len(u)] = 0.55 + 0.45 * np.cos(2 * np.pi * position)
        env[int(0.03 * rate):int(0.03 * rate) + 5] = 0.1                # a dropout, not a jump
        jumps = asv.find_jumps(env, 1.0)
        self.assertEqual(len(jumps), 1)
        self.assertEqual(jumps[0]["tracks"], tracks)
        # timed from the first dip to the last: half a track in from each end,
        # where the spot moves slowly
        self.assertAlmostEqual(jumps[0]["start_s"], t_start, delta=0.5e-3)
        self.assertAlmostEqual(jumps[0]["duration_s"], duration, delta=0.7e-3)
        self.assertLess(jumps[0]["duration_s"], duration)
        first, middle, last = jumps[0]["rate_hz"]
        self.assertGreater(middle, first)
        self.assertGreater(middle, last)


class RotTest(unittest.TestCase):
    def test_low_share_counts_the_lost_samples(self):
        n = 1 << 21
        x = fm_rf(n, 1.0, seed=11, audio_level=0.0)
        lost = np.zeros(n, dtype=bool)
        for start in range(100_000, n - 100_000, 200_000):
            lost[start:start + 400] = True                  # 10 µs losses
        y = np.where(lost, 0.05, 1.0) * x
        m = asv.position_measures(y, "NTSC")
        self.assertAlmostEqual(m["low_share"], lost.mean(), delta=0.3 * lost.mean())
        clean = asv.position_measures(x, "NTSC")
        self.assertLess(clean["low_share"], 1e-4)
        self.assertGreater(m["am"], clean["am"])

    def test_added_noise_raises_the_background(self):
        n = 1 << 21
        x = np.cos(2 * np.pi * 8.5e6 * np.arange(n) / RATE)
        quiet = asv.position_measures(x + np.random.default_rng(13).normal(0, 0.01, n), "NTSC")
        noisy = asv.position_measures(x + np.random.default_rng(13).normal(0, 0.1, n), "NTSC")
        self.assertAlmostEqual(noisy["background_re_carrier_db"] - quiet["background_re_carrier_db"],
                               20.0, delta=0.3)


if __name__ == "__main__":
    unittest.main()
