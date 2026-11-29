# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""The CX compressor's static curve, from the A2 note's equations alone.

An independent model of A2 (docs-tech/user/disc-model/a02-audio-compressor.md)
for the steady state of a tone: the control path of IEC 60857 Appendix B
(Figure B2) with the points US 4 376 916 settles, stepped as the note's
"Discretisation" describes. It imports nothing from ld-creator, and draws
the CX figure of the published site (`doc_diagrams.py`).

In steady state the common capacitor C changes only on the 2 s integrator,
so the model holds C, lets the fast states settle into their periodic
state, and solves for the C whose mean rate of change over a cycle is zero.
The output level is then the fitted tone of y = x/V_c.

    nix develop "git+file://$PWD" --command python3 -E -B scripts/cx_model.py
        prints the 1 kHz curve at the A2 note's points
    ... scripts/cx_model.py knee
        Figure B1's threshold under each reading Appendix B leaves open
        (the A2 note, "Figure B1 at the knee")
"""

from __future__ import annotations

import math
import sys

import numpy as np
from scipy import optimize

RATE_HZ = 48_000
SUB_STEPS = 8  # A2 note: M = 8 steps per 48 kHz sample
# IEC 60857 Appendix B, B2, in units of the steady control voltage of a 1 kHz
# tone at 100 % (Figure B1's 0 dB).
TAU_H = 1 / (2 * math.pi * 500)  # B2 1): high-pass, 500 Hz
V_K = 0.08  # Figure B1: the knee, the rectifier's floor
TAU_FA, TAU_FR = 1e-3, 10e-3  # B2 3)
TAU_SA, TAU_SR, TAU_I = 30e-3, 200e-3, 2.0  # B2 4)
V_CR = 0.4  # B2 5)
THETA_S = 0.26 * V_CR  # B2 5)
TAU_AC, THETA_A = 30e-3, 0.52 * V_CR  # B2 6)

SETTLE_S = 0.3  # the fast states' settling, as A2's calibration

# Readings of Appendix B at the knee. "rectifier" is A2's: the knee is a
# floor on the rectified signal (US 4 376 916, line A) and θ_a acts on the
# high-passed F. The others are the alternatives B2 2) and B2 6) allow.
READINGS = {
    "rectifier": "knee a floor on k·|h| (A2, US 4 376 916)",
    "fast": "knee a floor on F, after the fast block",
    "control": "knee a floor on V_c",
    "absolute": "θ_a on F itself, k recalibrated for 0 dB",
}


def _steady_cycle(amplitude: float, frequency_hz: float, c: float, k: float,
                  periods: int = 1, reading: str = "rectifier"):
    """Fast states with C held: (mean of C′, y over the last `periods`)."""
    floor = V_K if reading in ("rectifier", "absolute") else 0.0
    dt = 1 / (RATE_HZ * SUB_STEPS)
    n_settle = int(round(SETTLE_S / dt))
    n_cycle = int(round(periods / frequency_hz / dt))
    t = np.arange(n_settle + n_cycle) * dt
    x = amplitude * np.sin(2 * np.pi * frequency_hz * t)
    e_h = math.exp(-dt / TAU_H)
    e_fa, e_fr = math.exp(-dt / TAU_FA), math.exp(-dt / TAU_FR)
    e_ac = math.exp(-dt / TAU_AC)
    p, f, lag = 0.0, c, c  # the high-pass, the fast block, the compensator's L
    rate = 0.0
    ys = []
    for i in range(t.size):
        f_out = max(f, V_K) if reading == "fast" else f
        a = f_out - THETA_A if reading == "absolute" else f_out - lag - THETA_A
        v_c = c + (a if a > 0 else 0.0)
        if reading == "control":
            v_c = max(v_c, V_K)
        y = x[i] / v_c
        h = y - p
        p = y + (p - y) * e_h
        r = abs(h) * k
        if r < floor:
            r = floor
        if i >= n_settle:
            d = f_out - c
            dc = d / TAU_I
            if d > THETA_S:
                dc += (d - THETA_S) / TAU_SA
            elif -d > THETA_S:
                dc -= (-d - THETA_S) / TAU_SR
            rate += dc
            ys.append(y)
        # Each state's input held at its value at the step's start.
        lag = f_out + (lag - f_out) * e_ac
        f = r + (f - r) * (e_fa if r > f else e_fr)
    return rate / n_cycle, np.array(ys), t[n_settle:]


def rectifier_scale() -> float:
    """k: 1/mean(F) of a full-scale 1 kHz tone at unity gain (A2 note)."""
    dt = 1 / (RATE_HZ * SUB_STEPS)
    n_settle = int(round(SETTLE_S / dt))
    n_cycle = int(round(1e-3 / dt))
    t = np.arange(n_settle + n_cycle) * dt
    y = np.sin(2 * np.pi * 1e3 * t)
    e_h = math.exp(-dt / TAU_H)
    e_fa, e_fr = math.exp(-dt / TAU_FA), math.exp(-dt / TAU_FR)
    p = f = 0.0
    total = 0.0
    for i in range(t.size):
        h = y[i] - p
        p = y[i] + (p - y[i]) * e_h
        r = abs(h)
        if i >= n_settle:
            total += f
        f = r + (f - r) * (e_fa if r > f else e_fr)
    return n_cycle / total


def steady_output_db(level_db: float, frequency_hz: float = 1e3, k: float | None = None,
                     reading: str = "rectifier") -> float:
    """The compressed tone's level (dB re full scale) for a tone at `level_db`."""
    k = rectifier_scale() if k is None else k
    amplitude = 10 ** (level_db / 20)

    def rate(c):
        return _steady_cycle(amplitude, frequency_hz, c, k, reading=reading)[0]

    # C′ is positive while C is below its steady value; Brent's method on
    # a bracket from below the knee (or from near zero, where the knee is
    # not on the rectifier and C may settle below it) to twice the 2:1
    # law's value.
    low = 0.5 * V_K if reading in ("rectifier", "absolute") else 1e-4
    c = optimize.brentq(rate, low, max(2.0 * math.sqrt(amplitude), 2 * V_K),
                        xtol=1e-10, rtol=1e-12)
    periods = max(1, int(round(frequency_hz / 100)))
    _, y, t = _steady_cycle(amplitude, frequency_hz, c, k, periods, reading)
    w = 2 * np.pi * frequency_hz * t
    fit = np.linalg.lstsq(np.column_stack([np.sin(w), np.cos(w)]), y, rcond=None)[0]
    return 20 * math.log10(math.hypot(*fit))


def knee_readings() -> None:
    """Figure B1's threshold, and the curve each side, under each reading."""
    knee_db = 20 * math.log10(V_K)
    levels = (0.0, -20.0, -40.0, 2 * knee_db, -50.0)
    k0 = rectifier_scale()
    print(f"threshold: {2 * knee_db:.2f} dB in, {knee_db:.2f} dB out (Figure B1)")
    for reading, label in READINGS.items():
        k = k0
        if reading == "absolute":
            k = optimize.brentq(lambda kk: steady_output_db(0.0, 1e3, kk, reading),
                                0.5 * k0, 3 * k0, xtol=1e-6)
        outs = [steady_output_db(level, 1e3, k, reading) for level in levels]
        cells = "  ".join(f"{lv:+.2f}:{o:+.3f}" for lv, o in zip(levels, outs))
        print(f"{reading:9s} k=1/{1 / k:.4f}  {cells}  knee {outs[3] - knee_db:+.3f} dB  ({label})")


def main() -> int:
    if sys.argv[1:] == ["knee"]:
        knee_readings()
        return 0
    k = rectifier_scale()
    print(f"k = 1/{1 / k:.6f}")
    for level in (0, -10, -20, -30, -40, -43.88, -50, -60):
        print(f"{level:7.2f} dB in: {steady_output_db(level, 1e3, k):+8.3f} dB out")
    print(f"100 Hz, -20 dB in: {steady_output_db(-20, 100, k):+.3f} dB out")
    return 0


if __name__ == "__main__":
    sys.exit(main())
