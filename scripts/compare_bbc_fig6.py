# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Compare the readout model's channel attenuation with BBC RD 1986/01 Fig. 6.

Plan Task 10.2. Fig. 6 plots the attenuation at 17 MHz, half the 34 Mbit/s
bit rate, against radius for a digital LaserVision disc mastered at
1500 r.p.m.: one curve read from the metal master on a Philips test player
(from the replayed waveforms, Fig. 5), one from pressed copies on a VLP830
domestic player (from the spectra of Fig. 9), with that player's noise floor
at 58 dB. The points below were read from the figure's scan in the
specification submodule (273 × 314 pixels): the axes calibrated on their
tick marks (3.408 pixels per dB from 0 dB at row 12, 2.5725 pixels per mm
from 50 mm at column 28.5), each curve followed as the darkness-weighted
centroid of its pixels column by column, and by rows where it is steep, with
the "Philips test player" label masked. Reading error about ±0.5 dB.

The model: on a disc turning at 25 rev/s the track speed is 2π·r·25, so
17 MHz is the spatial frequency ν = 17 MHz / v. The attenuation is the
readout's response there against its response at low frequency (1.1 MHz,
the PRBS's longest runs): the linear model's H(ν), or the phase-pit
model's fundamental of a 50 % train (a 1010 bit pattern is exactly such a
train at half the bit rate), both from rf_analysis (written independently
of ld-creator). For the VLP830 the bbc_vlp830 preamplifier response of
fit_vlp830_response.py is added. Each curve is then fitted three ways: as
the IEC 60857 §11 reference optics alone; with a constant offset (anything
electronic in the chain adds the same dB at 17 MHz at every radius); and
with an offset and an effective numerical aperture, which scales the
optical cut-off. VLP830 points within 10 dB of its noise floor are left out
of the fits, because the floor compresses them.

    nix develop "git+file://$PWD" --command python3 -E -B scripts/compare_bbc_fig6.py
"""

from __future__ import annotations

import math

import numpy as np
from scipy import interpolate, optimize

import rf_analysis as ra
from fit_vlp830_response import FIGURE_8, response as vlp830_response

# (radius mm, attenuation dB), read from Fig. 6.
PHILIPS_TEST_PLAYER = [
    (137, 9.9), (135, 10.1), (130, 11.1), (125, 12.3), (120, 14.0), (115, 16.4),
    (112.1, 18.2), (110.5, 19.4), (109.0, 20.5), (107.4, 21.7), (105.6, 22.9),
    (103.6, 24.1), (101.5, 25.2), (100.2, 25.8), (99.0, 26.4),
]
VLP830 = [
    (135, 21.6), (130, 22.2), (125, 24.0), (120, 26.4), (115, 29.2), (110, 32.5),
    (105, 37.0), (100.8, 41.1), (98.6, 43.4), (96.6, 45.8), (94.5, 48.1),
    (92.8, 50.5), (91.3, 51.6),
]
NOISE_FLOOR_DB = 58.0
FLOOR_MARGIN_DB = 10.0

ROTATION_HZ = 1500 / 60  # BBC RD 1986/01 §2.4: mastered at 1500 r.p.m.
TEST_HZ = 17e6  # half the 34 Mbit/s bit rate
LOW_HZ = 1.1e6  # the PRBS's longest runs (15 bits)
PIT_WIDTHS_M = (0.4e-6, 0.6e-6, 0.8e-6)


def speed(radius_mm: float) -> float:
    return 2 * math.pi * radius_mm * 1e-3 * ROTATION_HZ


def preamp_db() -> float:
    """The bbc_vlp830 preamplifier at 17 MHz against 1.1 MHz, from its fit."""
    f = np.array([p[0] for p in FIGURE_8]) * 1e6
    db = np.array([p[1] for p in FIGURE_8])
    fit = optimize.least_squares(
        lambda params: 20 * np.log10(np.abs(vlp830_response(params, f))) - db,
        [14.0, 17.0, 1.1])
    return 20 * math.log10(abs(vlp830_response(fit.x, TEST_HZ)) /
                           abs(vlp830_response(fit.x, LOW_HZ)))


def attenuation_table(width_m):
    """Attenuation (dB) against spatial frequency, as a cubic interpolant."""
    frequencies = np.linspace(500e3, 1260e3, 39)
    low = 60e3  # 1.1 MHz at 17–23 m/s
    if width_m is None:
        values = [-20 * math.log10(max(ra.readout_transfer_spatial(f), 1e-9))
                  for f in frequencies]
    else:
        reference = abs(ra.phase_pit_train(low, width_m)[0][1])
        values = [-20 * math.log10(max(abs(ra.phase_pit_train(f, width_m)[0][1]), 1e-9) /
                                   reference) for f in frequencies]
    return interpolate.interp1d(frequencies, values, kind="cubic", fill_value="extrapolate")


def main() -> int:
    preamp = preamp_db()
    print(f"bbc_vlp830 preamplifier at 17 MHz against 1.1 MHz: {preamp:+.2f} dB")
    print()
    print("| Model | Player | IEC optics: mean, rms (dB) | Offset only: offset, rms, worst | "
          "Offset and NA: NA, offset, rms, worst |")
    print("|---|---|---|---|---|")
    for width in (None,) + PIT_WIDTHS_M:
        table = attenuation_table(width)
        label = "linear, stripes" if width is None else f"phase pits {width * 1e6:.1f} µm"
        for name, data, electronics in (("Philips test player", PHILIPS_TEST_PLAYER, 0.0),
                                        ("VLP830", VLP830, preamp)):
            radius = np.array([p[0] for p in data])
            measured = np.array([p[1] for p in data])
            keep = measured < NOISE_FLOOR_DB - FLOOR_MARGIN_DB

            def model(scale):
                # The cut-off scales with NA: a smaller NA reads ν as ν·0.40/NA.
                return np.array([float(table(TEST_HZ / speed(r) * scale)) for r in radius]) \
                    - electronics

            iec = (model(1.0) - measured)[keep]
            offset = -iec.mean()
            fitted = optimize.least_squares(
                lambda p: (model(p[0]) + p[1] - measured)[keep], [1.0, 0.0],
                bounds=([0.8, -20.0], [1.3, 20.0]))
            residual = (model(fitted.x[0]) + fitted.x[1] - measured)[keep]
            print(f"| {label} | {name} | {iec.mean():+.2f}, {np.sqrt(np.mean(iec ** 2)):.2f} "
                  f"| {offset:+.2f}, {np.sqrt(np.mean((iec + offset) ** 2)):.2f}, "
                  f"{np.abs(iec + offset).max():.2f} "
                  f"| {0.40 / fitted.x[0]:.3f}, {fitted.x[1]:+.2f}, "
                  f"{np.sqrt(np.mean(residual ** 2)):.2f}, {np.abs(residual).max():.2f} |")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
