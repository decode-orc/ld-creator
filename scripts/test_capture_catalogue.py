# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Unit tests for capture_catalogue.py: the standard from the RF, and the
PAL subcarrier and EFM indicators, on synthetic RF."""

from __future__ import annotations

import unittest

import numpy as np

import capture_catalogue as cat
import test_line_lock as tll

RATE = cat.RATE_HZ


class StandardTest(unittest.TestCase):
    def test_pal_rf_is_named_pal_by_its_own_chain(self):
        # Three PAL frames with their vertical intervals: 625 lines a frame.
        rf = tll.pal_rf(lambda t: 0.0 * t, lines=3 * 625 + 20, first_line=600, vertical=True)
        self.assertEqual(cat.detect_standard(rf), "PAL")
        times, _, _ = tll.ll.sync_times(rf, std=tll.ll.PAL)
        got = cat.line_standard(times)
        self.assertEqual(got["standard"], "PAL")
        self.assertAlmostEqual(got["sample_rate_mhz"], 40.0, delta=1e-3)

    def test_ntsc_rf_finds_no_pal_line(self):
        rf = tll.synthetic_rf(lambda t: 0.0 * t, lines=80)
        times, _, _ = tll.ll.sync_times(rf, std=tll.ll.PAL)
        self.assertEqual(times.size, 0)


class PalSpectrumTest(unittest.TestCase):
    def rf(self, subcarriers: bool, efm: bool, seed=2):
        rng = np.random.default_rng(seed)
        n = 1 << 21
        t = np.arange(n) / RATE
        x = np.cos(2 * np.pi * 7.1e6 * t) + 1e-3 * rng.normal(0, 1, n)
        if subcarriers:
            for f in cat.PAL_AUDIO_HZ.values():
                x += 0.05 * np.cos(2 * np.pi * f * t)
        if efm:
            # NRZ at 4.3218 Mbit/s with run lengths 3-11: a random walk of
            # level changes, low-passed at 1.75 MHz.
            runs = rng.integers(3, 12, n // 3)
            bits = np.repeat(np.resize([1.0, -1.0], runs.size), runs)[:n]
            idx = (np.arange(n) * 4.3218e6 / RATE).astype(int) % bits.size
            f = np.fft.rfftfreq(n, 1 / RATE)
            x += 0.05 * np.fft.irfft(np.fft.rfft(bits[idx]) * (f < 1.75e6), n)
        return x

    def test_subcarriers_without_efm(self):
        s = cat.spectrum(self.rf(True, False), "PAL")
        self.assertGreater(s["audio_I_db"], cat.AUDIO_PRESENT_DB)
        self.assertGreater(s["audio_II_db"], cat.AUDIO_PRESENT_DB)
        self.assertLess(s["efm_excess_db"], cat.EFM_PRESENT_DB)

    def test_efm_without_subcarriers(self):
        s = cat.spectrum(self.rf(False, True), "PAL")
        self.assertGreater(s["efm_excess_db"], cat.EFM_PRESENT_DB)
        self.assertLess(s["audio_I_db"], cat.AUDIO_PRESENT_DB)


if __name__ == "__main__":
    unittest.main()
