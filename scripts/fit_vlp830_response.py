# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Fit the bbc_vlp830 player profile to BBC RD 1986/01 Fig. 8.

Fig. 8 is the measured response of a domestic player's photodiodes and
preamplifier (S12 note, "Player profiles"). The points below were read from
the figure's scan in the specification submodule (292 × 152 pixels): the
curve's centre in each pixel column as the darkness-weighted centroid of
its pixels, with the axes calibrated on the tick marks (4.71 pixels per dB,
74 pixels per decade), averaged over ±1 column and given relative to the
mean level from 0.2 to 5 MHz. Reading error: about ±0.2 dB on the flat part
and ±0.7 dB on the roll-off, where one column is 3 % in frequency.

The fit is a minimum-phase all-pole response, a real pole and a pole pair,
normalised to unity at DC:

    P(f) = 1 / ((1 + jf/f_r)·(1 + jf/(f₀·Q) − (f/f₀)²)),

by least squares in dB over 1–24 MHz. A single pair leaves 0.55 dB rms; the
real pole and pair reach the reading error; more poles do not improve it.

    nix develop "git+file://$PWD" --command python3 -E -B scripts/fit_vlp830_response.py
"""

from __future__ import annotations

import math

import numpy as np
from scipy import optimize

# (MHz, dB re mid-band), read from Fig. 8.
FIGURE_8 = [
    (1, 0.0), (2, -0.1), (3, -0.1), (4, -0.1), (5, -0.1), (6, -0.2), (7, -0.2),
    (8, -0.3), (9, -0.3), (10, -0.3), (11, -0.5), (12, -0.6), (13, -0.9),
    (14, -1.2), (15, -1.8), (16, -2.4), (17, -3.4), (18, -4.1), (19, -5.4),
    (20, -6.8), (21, -7.4), (22, -8.7), (23, -9.4), (24, -10.8),
]


def response(params, f_hz):
    real, pair, q = params
    s = f_hz / 1e6
    return 1 / ((1 + 1j * s / real) * (1 - (s / pair) ** 2 + 1j * s / (pair * q)))


def main() -> int:
    f = np.array([p[0] for p in FIGURE_8]) * 1e6
    db = np.array([p[1] for p in FIGURE_8])

    def residual(params):
        return 20 * np.log10(np.abs(response(params, f))) - db

    fit = optimize.least_squares(residual, [14.0, 17.0, 1.1])
    real, pair, q = fit.x
    error = residual(fit.x)
    print(f"real pole {real:.4g} MHz, pole pair {pair:.4g} MHz, Q {q:.4g}")
    print(f"residual: {math.sqrt(np.mean(error ** 2)):.3f} dB rms, "
          f"{np.max(np.abs(error)):.3f} dB worst")
    print("| f (MHz) | Fig. 8 (dB) | Fit (dB) |")
    print("|---|---|---|")
    for (mhz, value), e in zip(FIGURE_8, error):
        print(f"| {mhz} | {value:+.1f} | {value + e:+.2f} |")
    for mhz in (3.58, 8.1, 9.3, 12.0):
        h = response(fit.x, mhz * 1e6)
        dh = response(fit.x, mhz * 1e6 * (1 + 1e-6))
        delay = -(np.angle(dh) - np.angle(h)) / (2 * math.pi * mhz * 1e6 * 1e-6)
        print(f"{mhz} MHz: {20 * math.log10(abs(h)):+.2f} dB, group delay {delay * 1e9:.1f} ns")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
