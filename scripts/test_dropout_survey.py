# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Unit tests for dropout_survey.py on synthetic carriers with known
dropouts: detection, length and depth, edges, the chroma-ripple rejection,
the baseband split, linking on consecutive revolutions, the defect classes,
the density and the size-law fits."""

from __future__ import annotations

import math
import unittest

import numpy as np
from scipy import optimize

import dropout_survey as ds

RATE = ds.RATE_HZ
NTSC = ds.STANDARDS["NTSC"]
PAL = ds.STANDARDS["PAL"]
N = 1 << 20                              # 26 ms


def carrier(gain: np.ndarray, standard=NTSC, noise=1e-3, seed=1, baseband=None) -> np.ndarray:
    """A carrier at the blanking frequency, slowly frequency-modulated, with
    the amplitude `gain(t)`, white noise and an optional added baseband."""
    rng = np.random.default_rng(seed)
    t = np.arange(gain.size) / RATE
    f0 = standard.video.blanking_hz
    phase = 2 * np.pi * (f0 * t + 0.3e6 / (2 * np.pi * 15e3) * np.sin(2 * np.pi * 15e3 * t))
    x = gain * np.cos(phase) + noise * rng.normal(0, 1, gain.size)
    if baseband is not None:
        x = x + baseband
    return x


def gate(start_s: float, length_s: float, depth: float = 1.0, n: int = N, ramp_s: float = 0.0) -> np.ndarray:
    """1 − depth over [start, start + length), with raised-cosine ramps of
    `ramp_s` inside it."""
    t = np.arange(n) / RATE
    inside = (t - start_s) / max(length_s, 1e-12)
    g = np.zeros(n)
    g[(inside >= 0) & (inside < 1)] = 1.0
    if ramp_s > 0:
        u = (t - start_s) / ramp_s
        v = (start_s + length_s - t) / ramp_s
        w = np.clip(np.minimum(u, v), 0, 1)
        g = 0.5 * (1 - np.cos(np.pi * w))
    return 1 - depth * g


_RESPONSES: dict = {}


def response(standard=NTSC) -> ds.EnvelopeResponse:
    """The calibration, built once per standard (it takes a few seconds)."""
    if standard.name not in _RESPONSES:
        _RESPONSES[standard.name] = ds.EnvelopeResponse(standard)
    return _RESPONSES[standard.name]


def detect(x: np.ndarray, standard=NTSC):
    r, reference = ds.envelope_ratio(x, standard)
    return ds.find_events(r), r, reference


class EnvelopeResponseTest(unittest.TestCase):
    def test_inversion_returns_the_length_and_depth_of_a_rectangular_loss(self):
        # The docstring's accuracy: about ±20 % in L and ±0.1 in δ below
        # 0.5 µs, a few per cent above 2 µs.
        for length, depth, tolerance, depth_tolerance in ((0.3e-6, 1.0, 0.2, 0.1), (3e-6, 0.85, 0.05, 0.05),
                                                          (20e-6, 0.9, 0.05, 0.05)):
            found, _, _ = detect(carrier(gate(10e-3, length, depth)))
            self.assertEqual(len(found.events), 1, (length, depth))
            e = found.events[0]
            got_l, got_d = response().invert(e.area_s, 1 - e.minimum)
            self.assertAlmostEqual(got_l / length, 1.0, delta=tolerance, msg=(length, depth, got_l, got_d))
            self.assertAlmostEqual(got_d, depth, delta=depth_tolerance)

    def test_pal_detects_shorter_losses_than_its_carrier_band_resolves_as_edges(self):
        self.assertLess(response(PAL).shortest_detected_s, 0.2e-6)
        self.assertLess(response(PAL).edge_floor_s, 0.3e-6)


class DetectionTest(unittest.TestCase):
    def test_finds_each_dropout_at_its_position(self):
        starts = [2e-3, 5e-3, 9e-3, 14e-3, 21e-3]
        lengths = [0.2e-6, 1e-6, 5e-6, 40e-6, 0.5e-6]
        g = np.ones(N)
        for s, length in zip(starts, lengths):
            g *= gate(s, length)
        found, _, _ = detect(carrier(g))
        self.assertEqual(len(found.events), len(starts))
        for e, s, length in zip(found.events, starts, lengths):
            centre = 0.5 * (e.start + e.end) / RATE
            self.assertAlmostEqual(centre, s + length / 2, delta=0.2e-6)
        self.assertGreater(found.quiet_fraction, 0.99)

    def test_finds_nothing_on_a_clean_carrier(self):
        found, _, _ = detect(carrier(np.ones(N), noise=0.05))
        self.assertEqual(found.events, [])

    def test_rejects_a_train_of_chroma_rate_dips(self):
        # Dips to 0.15 at the subcarrier's period over 30 µs: as deep as a
        # dropout, as short, but periodic.
        t = np.arange(N) / RATE
        ripple = np.ones(N)
        region = (t > 8e-3) & (t < 8.03e-3)
        ripple[region] = 1 - 0.85 * ((1 + np.cos(2 * np.pi * 3.579545e6 * t[region])) / 2) ** 8
        found, _, _ = detect(carrier(ripple))
        self.assertEqual(found.events, [])
        self.assertLess(found.quiet_fraction, 1.0)

    def test_measures_soft_and_sharp_edges(self):
        found, _, _ = detect(carrier(gate(5e-3, 30e-6, 0.95, ramp_s=8e-6) * gate(15e-3, 30e-6)))
        soft, sharp = found.events
        self.assertGreater(soft.edge_s, ds.SOFT_EDGE_S)
        self.assertGreater(soft.edge_s, 4e-6)
        self.assertLess(sharp.edge_s, 0.3e-6)

    def test_pal_carrier_band_finds_a_short_dropout(self):
        found, _, _ = detect(carrier(gate(7e-3, 0.3e-6), PAL), PAL)
        self.assertEqual(len(found.events), 1)


class SplitTest(unittest.TestCase):
    def test_baseband_step_per_unit_carrier_loss_is_its_ratio(self):
        # A reflectivity-like loss: the baseband falls by 3 carrier
        # amplitudes per unit of carrier loss over the same interval. The
        # step is kept below the carrier band (2 MHz), as the split assumes.
        g = gate(9e-3, 0.6e-6, 0.9)
        f = np.fft.rfftfreq(N, 1 / RATE)
        step = np.fft.irfft(np.fft.rfft(-3.0 * (1 - g)) * (f < 2e6), N)
        x = carrier(g, baseband=step)
        found, r, reference = detect(x)
        self.assertEqual(len(found.events), 1)
        e = found.events[0]
        length, depth = response().invert(e.area_s, 1 - e.minimum)
        k = ds.baseband_split(x, e, float(reference[e.start]), length * depth, NTSC)
        self.assertAlmostEqual(k, -3.0, delta=0.15)

    def test_no_baseband_step_gives_zero(self):
        g = gate(9e-3, 0.6e-6)
        x = carrier(g)
        found, r, reference = detect(x)
        e = found.events[0]
        length, depth = response().invert(e.area_s, 1 - e.minimum)
        k = ds.baseband_split(x, e, float(reference[e.start]), length * depth, NTSC)
        self.assertAlmostEqual(k, 0.0, delta=0.1)


class LinkTest(unittest.TestCase):
    PERIOD = 525.0
    LINE_S = 1001 / 30000 / 525

    def test_links_a_spot_on_consecutive_revolutions_and_leaves_others_alone(self):
        spot = [100.0, 625.0003, 1150.0001]
        others = [300.0, 2000.0, 1700.0]
        pos = np.array(spot + others)
        lens = np.full(pos.size, 0.3e-6 / self.LINE_S)
        defects = ds.link_revolutions(pos, lens, self.PERIOD, 0.5e-6 / self.LINE_S, 0.0, 5 * self.PERIOD)
        sizes = sorted(d.revolutions for d in defects)
        self.assertEqual(sizes, [1, 1, 1, 3])
        chain = next(d for d in defects if d.revolutions == 3)
        self.assertEqual(sorted(chain.members), [0, 1, 2])
        self.assertTrue(chain.open)       # it starts on the record's first revolution

    def test_a_drifting_chain_is_a_scratch_with_its_angle(self):
        speed = 11.0
        drift_s = 1.0e-6                  # along the track per revolution
        pos = np.array([1000.0 + k * (self.PERIOD + drift_s / self.LINE_S) for k in range(5)])
        lens = np.full(pos.size, 1.5e-6 / self.LINE_S)
        (defect,) = ds.link_revolutions(pos, lens, self.PERIOD, 0.5e-6 / self.LINE_S, 0.0, 20 * self.PERIOD)
        defect.drift_s *= self.LINE_S
        lengths_m = np.full(pos.size, 1.5e-6 * speed)
        edges = np.full(pos.size, 0.15e-6)
        self.assertEqual(ds.classify(defect, lengths_m, edges, ds.PITCH_M, speed), "scratch")
        geom = ds.scratch_geometry(defect, lengths_m, ds.PITCH_M, speed)
        self.assertAlmostEqual(geom["angle_deg"], math.degrees(math.atan2(ds.PITCH_M, drift_s * speed)), delta=0.1)

    def test_soft_edges_make_a_defocused_defect(self):
        defect = ds.Defect(members=[0], revolutions=1, open=False, drift_s=0.0)
        self.assertEqual(ds.classify(defect, np.array([200e-6]), np.array([5e-6]), ds.PITCH_M, 11.0), "defocused")
        self.assertEqual(ds.classify(defect, np.array([2e-6]), np.array([0.15e-6]), ds.PITCH_M, 11.0), "spot")

    def test_defocus_distance_of_dirt_on_the_surface(self):
        # Dirt 1.225 mm from the layer: its edge is 1.37 footprint radii of
        # 1.225·tan(asin(0.40/1.525)) mm, read at 11 m/s.
        radius = 1.225e-3 * math.tan(math.asin(0.40 / 1.525))
        edge_s = 1.374 * radius / 11.0
        self.assertAlmostEqual(ds.defocus_distance_m(edge_s, 11.0), 1.225e-3, delta=1e-6)

    def test_density_is_the_count_over_the_quiet_area(self):
        # 10 defects on 100 m of track at 1.6667 µm pitch, 80 % quiet.
        got = ds.density_per_cm2(10, 0.8, 100.0, ds.PITCH_M)
        self.assertAlmostEqual(got, 10 / (0.8 * 100.0 * ds.PITCH_M * 1e4), places=9)


class SizeLawTest(unittest.TestCase):
    def setUp(self):
        self.rng = np.random.default_rng(7)
        self.x_min = self.rng.choice([1.5, 2.5, 3.6], 3000)

    def test_exponential_samples_choose_the_exponential_law(self):
        x = self.x_min + self.rng.exponential(1 / 0.8, self.x_min.size)
        fit = ds.fit_size_laws(x, self.x_min)
        self.assertEqual(fit["best"], "exponential")
        self.assertAlmostEqual(fit["exponential"]["b"], 0.8, delta=0.05)
        self.assertLess(fit["exponential"]["ks"], 0.03)

    def test_inverse_square_samples_choose_the_inverse_square_law(self):
        x = self.x_min / (1 - self.rng.uniform(0, 1, self.x_min.size))
        fit = ds.fit_size_laws(x, self.x_min)
        self.assertEqual(fit["best"], "inverse_square")

    def test_exp_sqrt_samples_choose_their_law_and_parameter(self):
        b = 2.0
        u = self.rng.uniform(0, 1, self.x_min.size)
        x = np.array([optimize.brentq(
            lambda v: ds._exp_sqrt_log_tail(b, v) - ds._exp_sqrt_log_tail(b, m) - math.log(1 - ui),
            m, 1e4) for m, ui in zip(self.x_min, u)])
        fit = ds.fit_size_laws(x, self.x_min)
        self.assertEqual(fit["best"], "exp_sqrt")
        self.assertAlmostEqual(fit["exp_sqrt"]["b"], b, delta=0.15)


if __name__ == "__main__":
    unittest.main()
