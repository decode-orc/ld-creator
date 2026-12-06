# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Unit tests for baseband_replica.py, on synthetic FM RF with a known replica."""

from __future__ import annotations

import math
import unittest

import numpy as np

import baseband_replica as br

RATE = br.RATE_HZ
N = 3 * br.BLOCK // 2


def lowpass(x, cutoff_hz):
    f = np.fft.fftfreq(x.size, 1 / RATE)
    return np.real(np.fft.ifft(np.fft.fft(x) * (np.abs(f) < cutoff_hz)))


def synthetic_rf(replica_per_mhz, noise=0.0, seed=1, video=None, carrier_hz=8.1e6):
    """FM carrier (amplitude 1) whose deviation is band-limited noise, plus
    replica_per_mhz × deviation (MHz) below the carrier, plus white noise."""
    rng = np.random.default_rng(seed)
    if video is None:
        video = lowpass(rng.normal(0, 1, N), 3e6)
        video *= 0.5e6 / video.std()            # 0.5 MHz rms deviation
    f = carrier_hz + video
    phase = 2 * np.pi * (np.cumsum(f) - 0.5 * f) / RATE   # centred: no half-sample delay
    rf = np.cos(phase) + replica_per_mhz * video / 1e6 + rng.normal(0, noise, N)
    return rf * 4000.0


class ReplicaGainTest(unittest.TestCase):
    def test_measures_a_known_replica_within_its_interval(self):
        k = 10 ** (-20 / 20)                    # −20 dB re carrier per MHz
        r = br.measure_rf(synthetic_rf(k, noise=0.05))
        for band in ("0.1-0.5 MHz", "0.5-1 MHz", "1-1.5 MHz"):
            g, lo, hi = r[f"gain {band} (dB re carrier per MHz)"]
            self.assertLess(lo, -20 + 0.15)
            self.assertGreater(hi, -20 - 0.15)
            self.assertAlmostEqual(g, -20, delta=0.3)
            self.assertAlmostEqual(r[f"phase {band} (deg)"], 0.0, delta=5)

    def test_sign_of_the_replica_is_its_phase(self):
        r = br.measure_rf(synthetic_rf(-0.1))
        self.assertAlmostEqual(abs(r["phase 0.1-0.5 MHz (deg)"]), 180.0, delta=5)

    def test_no_replica_reads_far_below_one(self):
        r = br.measure_rf(synthetic_rf(0.0, noise=0.05))
        g, lo, hi = r["gain 0.1-0.5 MHz (dB re carrier per MHz)"]
        self.assertLess(hi, -45)

    def test_incoherent_floor_is_the_added_noise(self):
        sigma = 0.05
        r = br.measure_rf(synthetic_rf(0.0, noise=sigma))
        # White noise of variance σ² has one-sided density 2σ²/fs; in 30 kHz
        # re the carrier's power 1/2.
        want = 10 * math.log10(2 * sigma ** 2 / RATE * br.RBW_HZ / 0.5)
        self.assertAlmostEqual(r["incoherent floor (dB re carrier in 30 kHz)"]["500 kHz"],
                               want, delta=0.5)


class PalTest(unittest.TestCase):
    def test_measures_a_known_replica_on_pal_bands(self):
        k = 10 ** (-20 / 20)
        rng = np.random.default_rng(11)          # not synthetic_rf's noise seed
        # Video to 2 MHz at 0.25 MHz rms: the FM's Carson band, 7.1 MHz ±
        # (3 × 0.25 + 2) MHz, stays above the 2 MHz replica band.
        video = lowpass(rng.normal(0, 1, N), 2.0e6)
        video *= 0.25e6 / video.std()
        r = br.measure_rf(synthetic_rf(k, noise=0.05, video=video, carrier_hz=7.1e6), std=br.PAL)
        for band in ("0.1-0.5 MHz", "0.8-0.95 MHz", "1.2-1.75 MHz"):
            g, lo, hi = r[f"gain {band} (dB re carrier per MHz)"]
            self.assertAlmostEqual(g, -20, delta=0.4)
        self.assertIn("900 kHz", r["incoherent floor (dB re carrier in 30 kHz)"])

    def test_pal_line_structure_uses_the_pal_line_rate(self):
        f = np.arange(0, 1e6, 100.0)
        psd = np.ones_like(f)
        for k in range(20, 40):
            psd[np.abs(f - k * br.PAL.fh_hz) <= 700] = 11.0
        self.assertAlmostEqual(br.line_structure_db(f, psd, fh=br.PAL.fh_hz),
                               10 * math.log10(11.0), delta=0.01)


class LineStructureTest(unittest.TestCase):
    def test_lines_at_the_line_rate_stand_above_the_noise_between(self):
        f = np.arange(0, 1e6, 100.0)
        psd = np.ones_like(f)
        for k in range(20, 40):
            psd[np.abs(f - k * br.FH_HZ) <= 700] = 11.0
        want = 10 * math.log10(11.0)            # every bin within ±600 Hz is a line
        self.assertAlmostEqual(br.line_structure_db(f, psd), want, delta=0.01)


class DropoutTest(unittest.TestCase):
    def test_dropouts_are_counted_and_do_not_mask_the_replica(self):
        k = 0.1
        rf = synthetic_rf(k, noise=0.02)
        for start in (200_000, 900_000, 1_300_000):
            rf[start:start + 200] *= 0.1
        r = br.measure_rf(rf)
        self.assertGreater(r["dropout_fraction"], 0)
        self.assertLess(r["dropout_fraction"], 0.01)
        self.assertAlmostEqual(r["gain 0.1-0.5 MHz (dB re carrier per MHz)"][0], -20, delta=0.5)


if __name__ == "__main__":
    unittest.main()
