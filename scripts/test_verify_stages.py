# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Self-tests of the stage checks' scoring of the reference demodulator over
the FM carrier's phase.

    python3 -E -B -m unittest discover -s scripts -p 'test_*.py'
"""

import math
import unittest

import verify_stages as vs


def _row(name, value, limit, unit):
    return {"measurement": name, "value": value, "limit": limit, "unit": unit, "pass": True}


class ReferencePhasesTest(unittest.TestCase):
    def test_phases_cover_half_a_turn_evenly(self):
        phases = vs.REFERENCE_PHASES_RAD
        self.assertEqual(phases[0], 0.0)
        steps = [b - a for a, b in zip(phases, phases[1:])]
        for step in steps:
            self.assertAlmostEqual(step, math.pi / len(phases))


class MeanRowsTest(unittest.TestCase):
    def test_judges_the_mean_not_each_phase(self):
        # C4 G1 100 % as the carrier diagnostic measured it: two phases fail
        # alone, the mean passes.
        per_phase = [[_row("C4 G1 100 %", v, 0.01, "ratio")]
                     for v in (-0.0112, -0.0115, -0.0080, -0.0060)]
        (row,) = vs.mean_rows(per_phase)
        self.assertAlmostEqual(row["value"], -0.009175)
        self.assertTrue(row["pass"])
        self.assertEqual(row["range"], (-0.0115, -0.0060))

    def test_fails_when_the_mean_is_outside_the_limit(self):
        per_phase = [[_row("C4 G1 100 %", v, 0.01, "ratio")] for v in (-0.012, -0.011)]
        (row,) = vs.mean_rows(per_phase)
        self.assertFalse(row["pass"])

    def test_levels_have_no_range_and_reported_rows_pass(self):
        per_phase = [[_row("L1 blanking, worst line", v, 7.0, "mV"),
                      _row("F1 multiburst 5.8 MHz", 9.0, None, "dB")] for v in (-0.5, -0.7)]
        level, reported = vs.mean_rows(per_phase)
        self.assertAlmostEqual(level["value"], -0.6)
        self.assertNotIn("range", level)
        self.assertTrue(reported["pass"])


if __name__ == "__main__":
    unittest.main()
