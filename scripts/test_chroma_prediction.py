# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Unit tests for chroma_prediction.py's aperture corrector."""

from __future__ import annotations

import math
import unittest

import numpy as np

import chroma_prediction as cp


def pattern(t, starts, ends):
    """1 inside a pit interval, on one periodic line."""
    t = np.asarray(t) % cp.LINE_S
    out = np.zeros(t.shape)
    for a, b in zip(starts, ends):
        for shift in (-cp.LINE_S, 0.0, cp.LINE_S):
            out[(t >= a + shift) & (t < b + shift)] = 1.0
    return out


class LaserSegmentsTest(unittest.TestCase):
    def test_carrier_at_the_crossover_passes_unchanged(self):
        # A 50 % carrier at f_c = 1/(4τ): the taps at ±τ are a quarter period
        # either side, so P(t − τ) + P(t + τ) = 1 and the pattern is unchanged.
        delay = cp.CORRECTOR_DELAY_S
        period = 4 * delay
        cycles = int(cp.LINE_S // period)
        starts = np.arange(cycles) * period + 0.1 * period
        ends = starts + period / 2
        seg_start, seg_end, level = cp.laser_segments(starts, ends, delay, 0.4)
        mid = 0.5 * (seg_start + seg_end)
        # The line is not a whole number of periods; check away from the wrap.
        # Shifted edges coincide with others here, leaving segments of
        # rounding width whose midpoint sits on an edge; they carry no
        # exposure.
        keep = ((mid > 2 * period) & (mid < cp.LINE_S - 2 * period)
                & (seg_end - seg_start > 1e-15))
        np.testing.assert_allclose(level[keep], pattern(mid[keep], starts, ends))

    def test_levels_match_the_pattern_evaluated_directly(self):
        rng = np.random.default_rng(1)
        widths = rng.uniform(40e-9, 90e-9, size=1200)
        edges = np.cumsum(widths)
        edges = edges[edges < cp.LINE_S - 50e-9]
        if edges.size % 2:
            edges = edges[:-1]
        starts, ends = edges[0::2], edges[1::2]
        delay, k = 33e-9, 0.44
        seg_start, seg_end, level = cp.laser_segments(starts, ends, delay, k)
        probe = rng.uniform(0, cp.LINE_S, size=4000)
        direct = np.maximum(pattern(probe, starts, ends)
                            - k * (pattern(probe - delay, starts, ends)
                                   + pattern(probe + delay, starts, ends) - 1), 0.0)
        index = np.searchsorted(seg_start, probe, side="right") - 1
        # index −1 is the segment that wraps from the last breakpoint.
        got = level[index]
        np.testing.assert_allclose(got, direct)

    def test_gain_is_the_inverse_mtf_slope(self):
        # k = 4π σ² f_c²: 0.44 for the 0.6 µm spot at 55 mm and 33 ns.
        speed = cp.cav_speed(55.0)
        sigma_t = 0.6e-6 / (2 * math.sqrt(2 * math.log(2))) / speed
        self.assertAlmostEqual(cp.corrector_gain(sigma_t, 33e-9), 0.4365, places=3)


if __name__ == "__main__":
    unittest.main()
