# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Self-tests of rf_analysis.py on synthetic signals (plan Task 6.1).

Acceptance: a synthetic tone is recovered to < 1 kHz and synthetic edges to
< 0.1 ns. Run:

    nix develop "git+file://$PWD" --command python3 -E -m unittest discover -s scripts -p 'test_*.py'
"""

from __future__ import annotations

import math
import tempfile
import unittest
from pathlib import Path

import numpy as np

import rf_analysis as ra

RATE_40 = 40e6
RATE_80 = 80e6
FM_RATE = 24 * 315e6 / 88  # 24 fsc, the S2 modelling rate

TONE_TOLERANCE_HZ = 1e3  # plan Task 6.1
EDGE_TOLERANCE_S = 0.1e-9  # plan Task 6.1


def quantise_10bit(u: np.ndarray) -> np.ndarray:
    """The Domesday Duplicator converter: round(512 + 512·u), clamped."""
    codes = np.clip(np.round(512 + 512 * u), 0, 1023)
    return (codes - 512) / 512


class ToneTest(unittest.TestCase):
    def test_recovers_quantised_carriers_at_40_mhz(self):
        t = np.arange(40_000) / RATE_40  # 1 ms
        for f in (7_614_286.0, 8_101_234.5, 9_314_286.0, 12_150_000.0):
            u = quantise_10bit(0.375 * np.cos(2 * np.pi * f * t + 0.3))
            measured = ra.window_frequency(u, RATE_40, 0.0, 100e-6, 900e-6,
                                           (3e6, 16e6))
            self.assertLess(abs(measured - f), TONE_TOLERANCE_HZ, f)

    def test_recovers_carrier_from_short_window(self):
        # 12 µs, the shortest window the stage checks use.
        t = np.arange(4000) / RATE_80
        f = 9_314_286.0
        x = np.cos(2 * np.pi * f * t)
        measured = ra.window_frequency(x, RATE_80, 0.0, 10e-6, 22e-6, (3e6, 16e6))
        self.assertLess(abs(measured - f), TONE_TOLERANCE_HZ)

    def test_follows_sinusoidal_fm(self):
        t = np.arange(80_000) / RATE_80
        fc, dev, fm = 8.1e6, 1.0e6, 1.0e6
        x = np.cos(2 * np.pi * fc * t + dev / fm * np.sin(2 * np.pi * fm * t))
        f = ra.instantaneous_frequency(x, RATE_80, (1e6, 20e6))
        mid = t[:-1] + 0.5 / RATE_80
        expected = fc + dev * np.cos(2 * np.pi * fm * mid)
        core = slice(2000, -2000)
        self.assertLess(np.max(np.abs(f[core] - expected[core])), TONE_TOLERANCE_HZ)

    def test_fits_sinusoid_amplitude(self):
        t = np.arange(10_000) / RATE_80
        x = 0.2 + 0.137 * np.cos(2 * np.pi * 3.58e6 * t + 1.0)
        amplitude, _, offset = ra.fit_sinusoid(t, x, 3.58e6)
        self.assertAlmostEqual(amplitude, 0.137, places=12)
        self.assertAlmostEqual(offset, 0.2, places=12)


class EdgeTest(unittest.TestCase):
    def test_recovers_zero_crossings_of_sampled_carrier(self):
        f, theta = 8.1e6, 0.4
        t = np.arange(4000) / RATE_40
        for x in (np.cos(2 * np.pi * f * t + theta),
                  quantise_10bit(0.375 * np.cos(2 * np.pi * f * t + theta))):
            times, directions = ra.level_crossings(x, RATE_40)
            k = np.round((2 * np.pi * f * times + theta) / np.pi - 0.5)
            exact = ((k + 0.5) * np.pi - theta) / (2 * np.pi * f)
            self.assertLess(np.max(np.abs(times - exact)), EDGE_TOLERANCE_S)
            # cos falls through zero at φ = π/2 + 2πn.
            self.assertTrue(np.all(directions[(k % 2) == 0] == -1))

    def test_recovers_phase_crossings_of_fm_carrier(self):
        # φ(t) = 2π·fc·t + (Δf/fm)·sin(2π·fm·t), sampled at Fm.
        fc, dev, fm = 9.0e6, 2.0e6, 1.0e6
        n = np.arange(20_000)
        t = n / FM_RATE
        phase = 2 * np.pi * fc * t + dev / fm * np.sin(2 * np.pi * fm * t)
        k = np.arange(40, 3000)
        targets = (k + 0.5) * np.pi
        found = ra.phase_crossings(phase, FM_RATE, 0.0, targets)
        # Exact roots by Newton on the analytic phase.
        exact = targets / (2 * np.pi * fc)
        for _ in range(30):
            value = 2 * np.pi * fc * exact + dev / fm * np.sin(2 * np.pi * fm * exact) - targets
            slope = 2 * np.pi * (fc + dev * np.cos(2 * np.pi * fm * exact))
            exact -= value / slope
        # Far tighter than Task 6.1 requires: the S7 check compares against
        # a 4 ps budget.
        self.assertLess(np.max(np.abs(found - exact)), 0.1e-12)


class TapReaderTest(unittest.TestCase):
    def test_reads_sampled_and_edge_taps(self):
        with tempfile.TemporaryDirectory() as directory:
            base = Path(directory) / "phase"
            np.arange(5, dtype="<f8").tofile(str(base) + ".f64")
            (Path(directory) / "phase.tap.yaml").write_text(
                "format: ld-creator-tap\nformat_version: 1\nstage: fm_phase_modulator\n"
                "representation: D3\nkind: sampled\ndata_file: \"phase.f64\"\n"
                "unit: \"rad\"\nfirst_frame: 0\nframe_count: 1\n"
                "sample_type: float64_le\nrate_hz: 80000000\nfirst_sample: 0\n"
                "time_of_first_sample_s: 1e-08\nsample_count: 5\n")
            tap = ra.read_tap(base)
            self.assertEqual(tap.samples.tolist(), [0, 1, 2, 3, 4])
            self.assertAlmostEqual(tap.times()[2], 1e-8 + 2 / 80e6)

            edges = Path(directory) / "edges"
            records = np.zeros(2, dtype=ra.EDGE_DTYPES["D4"])
            records["time_s"] = [1e-7, 2e-7]
            records["polarity"] = [-1, 1]
            records.tofile(str(edges) + ".edges")
            (Path(directory) / "edges.tap.yaml").write_text(
                "format: ld-creator-tap\nformat_version: 1\nstage: recording_limiter\n"
                "representation: D4\nkind: edges\ndata_file: \"edges.edges\"\n"
                "unit: \"s\"\nfirst_frame: 0\nframe_count: 1\nrecord_bytes: 9\n"
                "fields:\n  - {name: time_s, type: float64_le}\n"
                "  - {name: polarity, type: int8}\nrange_begin: 0\n"
                "range_end: 1\nrecord_count: 2\n")
            tap = ra.read_tap(edges)
            self.assertEqual(tap.records["polarity"].tolist(), [-1, 1])

    def test_rejects_unknown_format(self):
        with self.assertRaises(ValueError):
            ra.parse_tap_descriptor("format: other\nformat_version: 1\n")


class ReadoutTransferTest(unittest.TestCase):
    def test_uniform_pupil_matches_closed_form(self):
        for nu in (0.0, 0.3, 1.0, 1.7):
            half = nu / 2
            closed = 2 / math.pi * (math.acos(half) - half * math.sqrt(1 - half * half))
            self.assertAlmostEqual(ra.readout_transfer(nu, 1.0), closed, places=10)

    def test_reference_optics_value_at_hfmi_frequency(self):
        # S11 note: H(802 pits/mm) = 0.21317 at NA 0.40, rim intensity 0.23.
        self.assertAlmostEqual(ra.readout_transfer_spatial(802e3), 0.21317, places=5)
        self.assertAlmostEqual(ra.readout_transfer(0.0), 1.0, places=12)
        self.assertEqual(ra.readout_transfer(2.0), 0.0)


class AberratedTransferTest(unittest.TestCase):
    def test_without_aberration_it_is_the_readout_transfer(self):
        none = ra.pupil_aberration(0.0, 0.0, 0.0)
        for cycles in (100e3, 802e3, 1.2e6):
            self.assertAlmostEqual(ra.readout_transfer_aberrated(cycles, none).real,
                                   ra.readout_transfer_spatial(cycles), places=8)

    def test_defocus_lowers_and_tangential_tilt_rotates_the_transfer(self):
        focus = ra.pupil_aberration(1.3e-6, 0.0, 0.0)
        tilt = ra.pupil_aberration(0.0, 0.0, 10e-3)
        h = ra.readout_transfer_spatial(802e3)
        self.assertLess(abs(ra.readout_transfer_aberrated(802e3, focus)), h)
        self.assertAlmostEqual(ra.readout_transfer_aberrated(802e3, focus).imag, 0.0, places=10)
        self.assertGreater(abs(ra.readout_transfer_aberrated(802e3, tilt).imag), 1e-3)

    def test_tilt_is_third_order_coma(self):
        # W31 = (d/2)·((n² − 1)/n³)·t·NA³ (S11 note, "Aberrations").
        n, d, t, na = ra.SUBSTRATE_INDEX, ra.SUBSTRATE_THICKNESS_M, 1e-3, 0.40
        w31 = 0.5 * d * (n * n - 1) / n ** 3 * t * na ** 3
        w = ra.pupil_aberration(0.0, 0.0, t)
        r = 0.05
        odd = 0.5 * (w(r, 0.0) - w(-r, 0.0)) / r ** 3
        self.assertAlmostEqual(odd / -w31, 1.0, places=2)


class SpectrumTest(unittest.TestCase):
    def test_transfer_function_of_known_filter(self):
        rng = np.random.default_rng(1)
        x = rng.standard_normal(1 << 18)
        delay = 7
        taps = np.array([0.25, 0.5, 0.25])
        y = np.convolve(np.roll(x, delay), taps, mode="same")
        f, h, pxx = ra.transfer_function(x, y, RATE_80, segment=1 << 13)
        # 'same' centres the 3 taps, so the total delay is `delay` samples.
        expected = 0.5 + 0.5 * np.cos(2 * np.pi * f / RATE_80)
        sel = f < 0.3 * RATE_80
        self.assertLess(np.max(np.abs(np.abs(h[sel]) - expected[sel])), 2e-3)
        tau = ra.group_delay_at(f, h, pxx, 5e6, 0.5e6)
        self.assertAlmostEqual(tau * RATE_80, delay, places=2)

    def test_occupied_band_of_flat_spectrum(self):
        f = np.linspace(0, 10e6, 10_001)
        psd = np.where((f >= 2e6) & (f <= 6e6), 1.0, 0.0)
        lo, hi = ra.occupied_band(f, psd, 0.99)
        self.assertAlmostEqual(lo, 2.02e6, delta=2e3)
        self.assertAlmostEqual(hi, 5.98e6, delta=2e3)


class NoiseTest(unittest.TestCase):
    def test_white_noise_video_snr_has_the_textbook_form(self):
        # No de-emphasis (t₁ = t₂): σ_f² = 2·N₀·B³/(3·A²) for white N₀.
        n0, amplitude = 1e-14, 0.1
        snr = ra.predicted_video_snr_db(8.1e6, amplitude, lambda f: np.full_like(f, n0),
                                        t1_s=100e-9, t2_s=100e-9)
        sigma = math.sqrt(2 * n0 * ra.VIDEO_BAND_HZ ** 3 / (3 * amplitude ** 2))
        self.assertAlmostEqual(snr, 20 * math.log10(1.7e6 * 100 / 140 / sigma), places=6)

    def test_white_noise_audio_noise_has_the_textbook_form(self):
        # Without de-emphasis: σ_f² = 2·N₀·(f₂³ − f₁³)/(3·A²) for white N₀.
        n0, amplitude = 1e-14, 0.01
        db = ra.predicted_audio_noise_db(2.3e6, amplitude, lambda f: np.full_like(f, n0),
                                         t1_s=0.0)
        f1, f2 = ra.AUDIO_BAND_HZ
        sigma = math.sqrt(2 * n0 * (f2 ** 3 - f1 ** 3) / (3 * amplitude ** 2))
        self.assertAlmostEqual(db, 20 * math.log10(sigma / (100e3 / math.sqrt(2))), places=6)

    def test_roughness_density_gives_the_cnr(self):
        table = ra.RoughnessTable(points=61)
        rho = ra.roughness_density(60.0, table)
        density = 2 * rho * table(ra.HFMI_REFERENCE_PER_M) / ra.NOISE_REFERENCE_SPEED_M_S
        carrier = 0.5 * ra.reference_carrier_amplitude() ** 2
        self.assertAlmostEqual(10 * math.log10(carrier / (density * 30e3)), 60.0, places=9)

    def test_offset_transfer_is_even_and_falls_off_track(self):
        on = ra.readout_transfer_pit(700e3, 0.8e-6)
        self.assertEqual(ra.readout_transfer_pit(700e3, 0.8e-6, offset_m=0.0), on)
        a = ra.readout_transfer_pit(700e3, 0.8e-6, offset_m=0.1e-6)
        b = ra.readout_transfer_pit(700e3, 0.8e-6, offset_m=-0.1e-6)
        self.assertAlmostEqual(a, b, places=14)
        self.assertLess(a, on)
        self.assertLess(abs(ra.readout_transfer_pit(700e3, 0.8e-6, offset_m=1.6667e-6)),
                        0.01 * on)

    def test_vlp830_fit_follows_the_digitised_figure(self):
        # S12 note, "Player profiles": BBC Fig. 8, dB re mid-band.
        points = {1: 0.0, 5: -0.1, 10: -0.3, 13: -0.9, 15: -1.8, 17: -3.4, 20: -6.8,
                  24: -10.8}
        for mhz, db in points.items():
            fitted = 20 * math.log10(abs(ra.vlp830_response(mhz * 1e6)))
            self.assertLess(abs(fitted - db), 0.45, mhz)



class PulseTrainTest(unittest.TestCase):
    """The exact pulse-train transforms behind the S6 and EFM checks."""

    F0 = 1e6

    def square(self, duty, periods=200, offset=0.123e-6):
        starts = offset + np.arange(periods) / self.F0
        times = np.sort(np.concatenate([starts, starts + duty / self.F0]))
        polarity = np.tile([1, -1], periods).astype(np.int8)
        return times, polarity

    def test_square_wave_lines_are_its_fourier_series(self):
        times, polarity = self.square(0.5)
        t0, t1 = 1e-6, 1e-6 + 150 / self.F0
        for n, expected in ((1, 4 / math.pi), (2, 0.0), (3, 4 / (3 * math.pi))):
            for window in ("rect", "hann"):
                a = abs(ra.pulse_spectrum_line(times, polarity, n * self.F0, t0, t1, window))
                self.assertAlmostEqual(a, expected, delta=1e-9 if window == "rect" else 1e-6)

    def test_duty_cycle_line_follows_the_s6_series(self):
        duty = 0.3  # c_1 = (4/π)·sin(π·duty), the mean 2·duty − 1
        times, polarity = self.square(duty)
        t0, t1 = 1e-6, 1e-6 + 150 / self.F0
        a = abs(ra.pulse_spectrum_line(times, polarity, self.F0, t0, t1, "rect"))
        self.assertAlmostEqual(a, 4 / math.pi * math.sin(math.pi * duty), delta=1e-9)

    def test_hann_line_between_bins_reads_its_amplitude(self):
        times, polarity = self.square(0.5)
        a = abs(ra.pulse_spectrum_line(times, polarity, self.F0, 1e-6, 1e-6 + 150.37 / self.F0))
        self.assertAlmostEqual(a, 4 / math.pi, delta=1e-4)

    def test_cell_averages_match_brute_force_sampling(self):
        times, polarity = self.square(0.37, periods=20)
        rate, count, t0 = 13.7e6, 200, 0.4e-6
        cells = ra.pulse_cell_averages(times, polarity, t0, rate, count)
        fine = 4000
        t = t0 + (np.arange(count * fine) + 0.5) / (rate * fine)
        k = np.searchsorted(times, t, side="right")
        b = np.where((k % 2) == 1, 1.0, -1.0)  # odd count of edges passed: in a pit
        np.testing.assert_allclose(cells, b.reshape(count, fine).mean(axis=1), atol=1e-3)


if __name__ == "__main__":
    unittest.main()
