# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Self-tests of rf_analysis.py on synthetic signals (plan Task 6.1).

Acceptance: a synthetic tone is recovered to < 1 kHz and synthetic edges to
< 0.1 ns. Run:

    nix develop "git+file://$PWD" --command python3 -E -m unittest discover -s scripts -p 'test_*.py'
"""

from __future__ import annotations

import math
import sqlite3
import tempfile
import unittest
from fractions import Fraction
from pathlib import Path

import numpy as np
from scipy import signal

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

    def test_recovers_quantised_pal_carriers_at_40_mhz(self):
        # PAL sync tip, blanking, white, and the pre-emphasised peak (S2 note).
        t = np.arange(40_000) / RATE_40
        for f in (ra.PAL.sync_tip_hz, 7.1e6, 7.9e6, 12.36e6):
            u = quantise_10bit(0.375 * np.cos(2 * np.pi * f * t + 0.3))
            measured = ra.window_frequency(u, RATE_40, 0.0, 100e-6, 900e-6, (3e6, 16e6))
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


class StandardTest(unittest.TestCase):
    def test_pal_values_are_line_locked(self):
        pal = ra.PAL
        fh = 15625
        self.assertEqual(pal.fsc_hz, 4_433_618.75)  # IEC 60856, CCIR Report 624
        self.assertEqual(pal.line_period_s * fh, 1.0)
        self.assertEqual(pal.audio_subcarriers_hz, (683_593.75, 1_066_406.25))
        self.assertAlmostEqual(pal.sync_tip_hz, 6_757_142.857, places=2)
        self.assertAlmostEqual(pal.white_hz, 7.9e6, places=6)
        self.assertAlmostEqual(pal.video_snr_signal_hz, 800e3, places=6)
        self.assertEqual(pal.audio_samples_per_frame, 1920)
        self.assertEqual(pal.efm_frames_per_frame, 294)
        self.assertEqual(pal.efm_bits_per_frame, 172_872)
        # Amendment 2 §13.2: Fs = 1764/625 fH, 588 channel bits per EFM frame.
        self.assertEqual(pal.efm_frames_per_frame / pal.frame_period_s,
                         Fraction(1764, 625) * fh / 6)

    def test_ntsc_values_are_the_stage_notes(self):
        ntsc = ra.NTSC
        self.assertAlmostEqual(ntsc.sync_tip_hz, 8.1e6 - 1.7e6 * 40 / 140, places=6)
        self.assertAlmostEqual(ntsc.white_hz, 8.1e6 + 1.7e6 * 100 / 140, places=6)
        self.assertEqual(ntsc.audio_samples_per_frame, Fraction(8008, 5))
        self.assertEqual(ntsc.efm_frames_per_frame, Fraction(245_245, 1000))
        self.assertEqual(ra.NTSC_FRAME_PERIOD_S, 1001 / 30000)
        self.assertEqual(ra.NTSC_CARRIER_BAND_HZ, (4.5e6, 11.5e6))

    def test_the_pal_carrier_band_avoids_the_efm_and_audio(self):
        lo, hi = ra.PAL.carrier_band_hz
        taper = 0.1 * (hi - lo)
        self.assertGreater(lo - taper, 1.75e6)  # EFM (Amendment 2 Figure 24)
        self.assertLess(hi + taper, 2 * ra.PAL.sync_tip_hz - 1.75e6)
        self.assertLess(lo, ra.PAL.sync_tip_hz - 3e6)

    def test_standard_comes_from_the_cvbs_meta(self):
        with tempfile.TemporaryDirectory() as tmp:
            for preset in ("NTSC", "PAL"):
                cvbs = Path(tmp) / f"{preset}.cvbs"
                db = sqlite3.connect(cvbs.with_suffix(".meta"))
                db.execute("CREATE TABLE cvbs_file (preset TEXT)")
                db.execute("INSERT INTO cvbs_file VALUES (?)", (preset,))
                db.commit()
                db.close()
                self.assertIs(ra.standard_of_cvbs(cvbs), ra.standard_named(preset))
        self.assertIs(ra.standard_named("pal"), ra.PAL)
        with self.assertRaises(ValueError):
            ra.standard_named("SECAM")

    def test_pal_cav_spiral_turns_once_per_frame(self):
        disc = ra.DiscGeometry("cav", 55e-3, 1.6667e-6, standard=ra.PAL)
        for n in (1, 100, 54_000):
            self.assertAlmostEqual(float(disc.radius(n / 25)), 55e-3 + n * 1.6667e-6, places=15)
        # S11 note, PAL section: 8.639 m/s at 55 mm; 821.8 cycles/mm at 7.1 MHz.
        self.assertAlmostEqual(float(disc.speed(0.0)), 2 * math.pi * 0.055 * 25, places=12)
        self.assertAlmostEqual(7.1e6 / float(disc.speed(0.0)) / 1e3, 821.8, places=1)
        # One revolution's arc is 2π times its mean radius.
        arc = float(disc.arc_length(1 / 25))
        self.assertAlmostEqual(arc, 2 * math.pi * (55e-3 + 1.6667e-6 / 2), places=14)
        ntsc = ra.DiscGeometry("cav", 55e-3, 1.6667e-6)
        self.assertAlmostEqual(float(ntsc.radius(1001 / 30000)), 55e-3 + 1.6667e-6, places=15)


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

    def test_pal_white_noise_video_snr_has_the_textbook_form(self):
        # PAL: 5.5 MHz band, 800 kHz (blanking to white) signal.
        n0, amplitude = 1e-14, 0.1
        snr = ra.predicted_video_snr_db(7.1e6, amplitude, lambda f: np.full_like(f, n0),
                                        t1_s=100e-9, t2_s=100e-9, standard=ra.PAL)
        sigma = math.sqrt(2 * n0 * 5.5e6 ** 3 / (3 * amplitude ** 2))
        self.assertAlmostEqual(snr, 20 * math.log10(800e3 / sigma), places=6)

    def test_pal_video_snr_matches_the_s9_table(self):
        # S9 note, PAL section: predicted video SNR on the ideal disc at
        # noise_cnr_db = 60, IEC 60856 values.
        table = ra.RoughnessTable()
        for disc, expected in ((ra.DiscGeometry("cav", 55e-3, 1.6667e-6, standard=ra.PAL), 27.4),
                               (ra.DiscGeometry("cav", 145e-3, 1.6667e-6, standard=ra.PAL), 39.7),
                               (ra.DiscGeometry("clv", 55e-3, 1.6667e-6, 8.4, ra.PAL), 26.5),
                               (ra.DiscGeometry("clv", 55e-3, 1.6667e-6, 9.5, ra.PAL), 30.0)):
            v = float(disc.speed(0.0))
            amplitude = 2 / math.pi * ra.readout_transfer_spatial(7.1e6 / v)
            snr = ra.predicted_video_snr_db(
                7.1e6, amplitude, lambda f: ra.surface_noise_density(f, v, 60.0, table),
                standard=ra.PAL)
            self.assertAlmostEqual(snr, expected, delta=0.05, msg=disc)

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


# Monte Carlo of the spectral intervals (real-disc validation plan Task 1.4):
# CONFIDENCE_TRIALS records per estimate, each scored at bins 12 apart
# (Hann bins 3 or more apart are uncorrelated, so independent for Gaussian
# data). The empirical coverage must be within COVERAGE_SIGMAS binomial
# standard deviations of the nominal level.
CONFIDENCE_TRIALS = 400
COVERAGE_SIGMAS = 3.0
MC_SEGMENT = 256
MC_SAMPLES = MC_SEGMENT * 17  # 33 half-overlapped segments, n_d ≈ 31
MC_BINS = np.arange(6, 120, 12)
MC_FIR = np.array([0.8, 0.5, -0.2, 0.1])  # y = h∗x + n
MC_NOISE_RMS = 0.7  # gives γ² from 0.74 down to 0.25 over MC_BINS


def coverage_tolerance(confidence: float, count: int) -> float:
    return COVERAGE_SIGMAS * math.sqrt(confidence * (1 - confidence) / count)


def known_system(rng):
    """White x (unit variance) and y = h∗x + white noise, at unit sample rate."""
    x = rng.standard_normal(MC_SAMPLES + MC_FIR.size)
    y = signal.lfilter(MC_FIR, 1.0, x)[MC_FIR.size:]
    y = y + MC_NOISE_RMS * rng.standard_normal(MC_SAMPLES)
    return x[MC_FIR.size:], y


def known_response(f):
    _, h = signal.freqz(MC_FIR, worN=2 * np.pi * f)
    return h


class WelchIntervalTest(unittest.TestCase):
    def assert_coverage(self, hits, count, confidence):
        coverage = hits / count
        self.assertLess(abs(coverage - confidence),
                        coverage_tolerance(confidence, count), coverage)

    def test_welch_dof_of_unoverlapped_segments_is_twice_their_count(self):
        w = signal.get_window("hann", 64)
        self.assertAlmostEqual(ra.welch_degrees_of_freedom(w, 64, 10), 20.0)

    def test_welch_dof_of_half_overlapped_hann_matches_welch(self):
        # Welch 1967: ρ(1) = 1/36 for Hann at 50 %, ν → 2K/(1 + 2ρ(1)) for large K.
        w = signal.get_window("hann", 256)
        k = 1000
        expected = 2 * k / (1 + 2 * (1 - 1 / k) / 36)
        self.assertAlmostEqual(ra.welch_degrees_of_freedom(w, 128, k), expected, places=6)

    def test_psd_interval_covers_white_and_coloured_noise(self):
        rng = np.random.default_rng(14)
        for confidence in (0.95, 0.90):
            white_hits = coloured_hits = 0
            for _ in range(CONFIDENCE_TRIALS):
                e = ra.welch_psd(rng.standard_normal(MC_SAMPLES), 1.0, MC_SEGMENT,
                                 confidence=confidence)
                truth = 2.0  # one-sided density of unit-variance noise at fs = 1
                white_hits += np.sum((e.lower[MC_BINS] <= truth) & (truth <= e.upper[MC_BINS]))
                ar = signal.lfilter([1.0], [1.0, -0.5], rng.standard_normal(MC_SAMPLES + 64))[64:]
                e = ra.welch_psd(ar, 1.0, MC_SEGMENT, confidence=confidence)
                truth = 2.0 / np.abs(1 - 0.5 * np.exp(-2j * np.pi * e.f[MC_BINS])) ** 2
                coloured_hits += np.sum((e.lower[MC_BINS] <= truth) & (truth <= e.upper[MC_BINS]))
            count = CONFIDENCE_TRIALS * MC_BINS.size
            self.assert_coverage(white_hits, count, confidence)
            self.assert_coverage(coloured_hits, count, confidence)

    def test_psd_measures_noise_density_and_sinusoid_power(self):
        rng = np.random.default_rng(3)
        n = 1 << 18
        t = np.arange(n) / RATE_40
        density = 1e-12  # V²/Hz, one-sided
        noise = math.sqrt(density * RATE_40 / 2) * rng.standard_normal(n)
        amplitude = 0.01
        x = amplitude * np.cos(2 * np.pi * 8.1e6 * t) + noise
        e = ra.welch_psd(x, RATE_40, 1 << 12)
        df = e.f[1] - e.f[0]
        line = np.abs(e.f - 8.1e6) <= 4 * df
        floor = (e.f > 1e6) & (np.abs(e.f - 8.1e6) > 0.5e6) & (e.f < 19e6)
        self.assertAlmostEqual(np.mean(e.psd[floor]) / density, 1.0, delta=0.02)
        tone_power = np.sum(e.psd[line] - density) * df
        self.assertAlmostEqual(tone_power / (amplitude ** 2 / 2), 1.0, delta=0.01)
        self.assertTrue(np.all(e.lower[floor] < e.psd[floor]))
        self.assertTrue(np.all(e.psd[floor] < e.upper[floor]))

    def test_cross_spectral_intervals_cover_known_system(self):
        rng = np.random.default_rng(15)
        hits = dict.fromkeys(("coherence", "gain", "phase", "joint", "residual"), 0)
        for _ in range(CONFIDENCE_TRIALS):
            spectra = ra.cross_spectra(*known_system(rng), 1.0, MC_SEGMENT)
            f = spectra.f[MC_BINS]
            h_true = known_response(f)
            gamma2 = np.abs(h_true) ** 2 / (np.abs(h_true) ** 2 + MC_NOISE_RMS ** 2)
            c = ra.coherence_estimate(spectra)
            hits["coherence"] += np.sum((c.lower[MC_BINS] <= gamma2) & (gamma2 <= c.upper[MC_BINS]))
            h = ra.h1_transfer_function(spectra)
            gain = np.abs(h_true)
            hits["gain"] += np.sum((h.gain_lower[MC_BINS] <= gain) & (gain <= h.gain_upper[MC_BINS]))
            phase_error = np.angle(h_true * np.conj(h.h[MC_BINS]))
            half = (h.phase_upper - h.phase_lower)[MC_BINS] / 2
            hits["phase"] += np.sum(np.abs(phase_error) <= half)
            hits["joint"] += np.sum(np.abs(h_true - h.h[MC_BINS]) <= h.radius[MC_BINS])
            r = ra.residual_spectrum(spectra)
            truth = 2 * MC_NOISE_RMS ** 2
            hits["residual"] += np.sum((r.lower[MC_BINS] <= truth) & (truth <= r.upper[MC_BINS]))
        count = CONFIDENCE_TRIALS * MC_BINS.size
        for name, value in hits.items():
            with self.subTest(name):
                self.assert_coverage(value, count, ra.DEFAULT_CONFIDENCE)

    def test_long_record_recovers_coherence_transfer_and_residual(self):
        rng = np.random.default_rng(5)
        samples = MC_SEGMENT * 2000
        x = rng.standard_normal(samples + 8)
        y = signal.lfilter(MC_FIR, 1.0, x)[8:] + MC_NOISE_RMS * rng.standard_normal(samples)
        spectra = ra.cross_spectra(x[8:], y, 1.0, MC_SEGMENT)
        sel = slice(2, -2)
        h_true = known_response(spectra.f[sel])
        gamma2 = np.abs(h_true) ** 2 / (np.abs(h_true) ** 2 + MC_NOISE_RMS ** 2)
        c = ra.coherence_estimate(spectra)
        self.assertLess(np.max(np.abs(c.unbiased[sel] - gamma2)), 0.03)
        h = ra.h1_transfer_function(spectra)
        self.assertLess(np.max(np.abs(h.h[sel] - h_true)), 0.03)
        r = ra.residual_spectrum(spectra)
        self.assertAlmostEqual(np.mean(r.psd[sel]) / (2 * MC_NOISE_RMS ** 2), 1.0, delta=0.01)


# A synthetic FM carrier for the dropout detector: NTSC by default (IEC 60857
# 9.2.4: 7.6 MHz sync tip, 9.3 MHz peak white), or PAL (IEC 60856 §9.2.2–
# §9.2.3: 6.757 MHz sync tip, 7.9 MHz white).
LINE_S = 286 / 4.5e6
SYNC_HZ, WHITE_HZ = 7.6e6, 9.3e6
PAL_LINE_S = 64e-6
PAL_SYNC_HZ, PAL_WHITE_HZ = 7.1e6 - 300 * 800e3 / 700, 7.9e6


def synthetic_fm_lines(n_lines, rng, amplitude=0.3, noise_rms=0.005, line_s=LINE_S,
                       sync_hz=SYNC_HZ, white_hz=WHITE_HZ):
    per_line = int(round(line_s * RATE_40))
    t = np.arange(n_lines * per_line) / RATE_40
    within = t % line_s
    level = rng.uniform(0.2, 1.0, n_lines)[(t // line_s).astype(int)]
    video = np.where(within < 4.7e-6, 0.0, level * (0.7 + 0.3 * np.sin(2 * np.pi * 1e6 * t)))
    video = np.convolve(video, np.ones(8) / 8, mode="same")  # 0.2 µs edges
    phase = 2 * np.pi * np.cumsum(sync_hz + (white_hz - sync_hz) * video) / RATE_40
    rf = amplitude * np.cos(phase) + noise_rms * rng.standard_normal(t.size)
    return rf, np.arange(n_lines) * line_s


def synthetic_pal_lines(n_lines, rng, **kwargs):
    return synthetic_fm_lines(n_lines, rng, line_s=PAL_LINE_S, sync_hz=PAL_SYNC_HZ,
                              white_hz=PAL_WHITE_HZ, **kwargs)


class CarrierPowerAndDropoutTest(unittest.TestCase):
    def test_line_power_is_half_the_squared_amplitude(self):
        rng = np.random.default_rng(6)
        rf, starts = synthetic_fm_lines(12, rng, noise_rms=0.0)
        amplitudes = np.linspace(0.1, 0.4, 12)
        line = np.minimum((np.arange(rf.size) / RATE_40 // LINE_S).astype(int), 11)
        rf = rf / 0.3 * amplitudes[line]
        power = ra.line_carrier_power(rf, RATE_40, starts)
        # Lines away from the record ends, where the FFT's wrap-round leaks.
        np.testing.assert_allclose(power[1:-1], amplitudes[1:-1] ** 2 / 2, rtol=0.02)
        in_samples = ra.line_carrier_power(rf, RATE_40, starts * RATE_40, in_samples=True)
        np.testing.assert_allclose(in_samples, power)

    def test_finds_inserted_dropouts_and_flags_their_lines(self):
        rng = np.random.default_rng(7)
        rf, starts = synthetic_fm_lines(20, rng)
        clean = ra.detect_dropouts(rf, RATE_40, line_starts=starts)
        self.assertEqual(clean.intervals.shape, (0, 2))
        self.assertEqual(clean.flagged_lines.size, 0)
        # (start, duration, depth): inside line 3, inside line 8, and across
        # the boundary of lines 14 and 15.
        inserted = [(3 * LINE_S + 20e-6, 2e-6, 0.15), (8 * LINE_S + 40e-6, 5e-6, 0.10),
                    (15 * LINE_S - 2e-6, 4e-6, 0.20)]
        damaged = rf.copy()
        for begin, duration, depth in inserted:
            a = int(round(begin * RATE_40))
            damaged[a:a + int(round(duration * RATE_40))] *= depth
        found = ra.detect_dropouts(damaged, RATE_40, line_starts=starts)
        self.assertEqual(found.intervals.shape[0], len(inserted))
        for (begin, duration, depth), (a, b), measured in zip(inserted, found.times_s,
                                                             found.depth):
            self.assertLess(abs(a - begin), 0.5e-6)
            self.assertLess(abs(b - (begin + duration)), 0.5e-6)
            self.assertLess(measured, depth + 0.1)
        np.testing.assert_array_equal(found.flagged_lines, [3, 8, 14, 15])

    def test_ignores_dips_shorter_than_the_minimum(self):
        rng = np.random.default_rng(8)
        rf, _ = synthetic_fm_lines(6, rng)
        a = int(round(2.5 * LINE_S * RATE_40))
        rf[a:a + 12] *= 0.1  # 0.3 µs
        self.assertEqual(ra.detect_dropouts(rf, RATE_40).intervals.shape[0], 0)

    def test_pal_line_power_and_dropouts_in_the_pal_band(self):
        rng = np.random.default_rng(9)
        rf, starts = synthetic_pal_lines(12, rng, noise_rms=0.0)
        power = ra.line_carrier_power(rf, RATE_40, starts, band_hz=ra.PAL.carrier_band_hz,
                                      standard=ra.PAL)
        np.testing.assert_allclose(power[1:-1], 0.3 ** 2 / 2, rtol=0.02)
        # A single line start spans one PAL line.
        one = ra.line_carrier_power(rf, RATE_40, starts[3:4], band_hz=ra.PAL.carrier_band_hz,
                                    standard=ra.PAL)
        self.assertAlmostEqual(one[0], power[3], delta=1e-12)

        rf, starts = synthetic_pal_lines(20, rng)
        clean = ra.detect_dropouts(rf, RATE_40, band_hz=ra.PAL.carrier_band_hz,
                                   line_starts=starts, standard=ra.PAL)
        self.assertEqual(clean.intervals.shape, (0, 2))
        inserted = [(4 * PAL_LINE_S + 20e-6, 2e-6, 0.15), (11 * PAL_LINE_S - 1e-6, 3e-6, 0.1)]
        for begin, duration, depth in inserted:
            a = int(round(begin * RATE_40))
            rf[a:a + int(round(duration * RATE_40))] *= depth
        found = ra.detect_dropouts(rf, RATE_40, band_hz=ra.PAL.carrier_band_hz,
                                   line_starts=starts, standard=ra.PAL)
        for (begin, duration, _), (a, b) in zip(inserted, found.times_s):
            self.assertLess(abs(a - begin), 0.5e-6)
            self.assertLess(abs(b - (begin + duration)), 0.5e-6)
        np.testing.assert_array_equal(found.flagged_lines, [4, 10, 11])
        last = ra.lines_with_dropouts(found, starts[10:11], rf.size, standard=ra.PAL)
        np.testing.assert_array_equal(last, [0])

    def test_masks_exclude_dropouts_and_flagged_lines(self):
        dropouts = ra.Dropouts(np.array([[10, 20], [50, 51]]), np.array([0.1, 0.1]), 1e6)
        mask = ra.good_sample_mask(60, dropouts, margin_s=2e-6)
        expected = np.ones(60, dtype=bool)
        expected[8:22] = False
        expected[48:53] = False
        np.testing.assert_array_equal(mask, expected)
        flagged = ra.lines_with_dropouts(dropouts, [0, 15, 30, 45], 60, in_samples=True)
        np.testing.assert_array_equal(flagged, [0, 1, 3])
        np.testing.assert_array_equal(ra.good_line_mask(4, flagged), [False, False, True, False])



class RfFiles(unittest.TestCase):
    """read_rf_words reads .ddd.flac and .s16 alike."""

    def test_flac_and_s16_give_the_same_words(self):
        import soundfile

        words = ((np.arange(10_000) * 37 % 1024) - 512).astype("<i2") * 64
        with tempfile.TemporaryDirectory() as directory:
            s16 = Path(directory) / "rf.s16"
            flac = Path(directory) / "rf.ddd.flac"
            words.tofile(s16)
            soundfile.write(str(flac), words, 40_000, subtype="PCM_16", format="FLAC")
            for path in (s16, flac):
                self.assertEqual(ra.rf_word_count(path), words.size)
                np.testing.assert_array_equal(ra.read_rf_words(path), words)
                np.testing.assert_array_equal(ra.read_rf_words(path, 1234, 100),
                                              words[1234:1334])
            np.testing.assert_array_equal(ra.read_rf(flac), words / 64 / 512)

if __name__ == "__main__":
    unittest.main()
