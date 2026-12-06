# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Predicted effect of each disc impairment of the round trip, before the runs.

PAL plan Task 8.1. For each A/B effect of scripts/round_trip.py, what the RF
carries and what a decoder that corrects nothing would read, from the stage
notes' models through scripts/rf_analysis.py's independent quadratures,
with nothing from ld-creator:

- Eccentricity and time-base error (S10): every frequency is scaled by
  1 + δ, δ = e/r (eccentricity) or π·f·A (a sine of A p-p at f). A decoder
  that converts frequency to level with fixed constants reads δ·f_b/k at
  blanking (k the deviation per unit); one that clamps each line reads δ·L
  at level L; one that aligns each line at its sync alone lets chroma drift
  by 360°·fsc·δ·T_line along the line.
- Readout (S9, S11, S12): the narrow-band estimate of the S11 note. A small
  video component at f_m on a carrier at f_c is read as
  G(f_m) = (T(f_c + f_m)/T(f_c) + [T(f_c − f_m)/T(f_c)]*) / 2, T the temporal
  transfer at the run's track speed: H(f/v) for stripes, the pit-geometry
  transfer, an aberrated spot, the phase-pit train's fundamental
  (2|I₁|·π/2, the stripes' (2/π)·H scaled to H), or H(f/v)·P(f) through a
  player's response P. A sideband beyond the optical cut-off reads 0, so at
  the PAL inner radii chroma is read on its lower sideband (S11 note, PAL).
  The change is against the ideal disc; the chroma–luma delay is the group
  delay of G at fsc less that at 0.1 MHz.
- Noise (S9, S12): rf_analysis.predicted_video_snr_db with the carrier
  amplitude (2/π)·|T(f_c)| and the surface and detector noise densities.
- Crosstalk (S11): |H_pit(ν; offset p)/H_pit(ν; 0)| at the blanking carrier.

The estimate is for small modulation index; with one sideband it is an
estimate only (S11 note, PAL, assumptions).

    nix develop "git+file://$PWD" --command python3 -E -B scripts/impairment_predictions.py \\
        [--standard pal]
"""

from __future__ import annotations

import argparse
import math
import sys

import rf_analysis as ra

DEPTH_M = ra.READOUT_WAVELENGTH_M / (4 * ra.SUBSTRATE_INDEX)  # optimum depth, λ/(4n) (S9)
WALL_RUN_M = DEPTH_M * math.tan(math.radians(45.0))  # 45° walls (US 4,230,915)
PITCH_M = 1.6667e-6
CHROMA_DELAY_REFERENCE_HZ = 0.1e6
DELAY_STEP_HZ = 1e3


def cav_speed(standard, radius_mm: float) -> float:
    return 2 * math.pi * radius_mm / 1000 / standard.frame_period_s


def stripes(v: float):
    return lambda f: complex(ra.readout_transfer_spatial(abs(f) / v))


def pits(v: float, width_m: float, offset_m: float = 0.0):
    return lambda f: complex(ra.readout_transfer_pit(abs(f) / v, width_m, WALL_RUN_M,
                                                     offset_m=offset_m))


def aberrated(v: float, focus_um=0.0, radial_mrad=0.0, tangential_mrad=0.0):
    # The spot delivers spatial frequency ν at temporal frequency ν·v through
    # H*(ν) (S11 note: the spot at x_s sees the pattern through LSF(x − x_s)).
    w = ra.pupil_aberration(focus_um * 1e-6, radial_mrad * 1e-3, tangential_mrad * 1e-3)
    return lambda f: ra.readout_transfer_aberrated(f / v, w).conjugate()


def phase_pit(v: float, width_m: float):
    def t(f):
        harmonics, _, _, _ = ra.phase_pit_train(abs(f) / v, width_m, WALL_RUN_M)
        return complex(2 * abs(harmonics[1]) * math.pi / 2) if len(harmonics) > 1 else 0j
    return t


def through_player(transfer):
    return lambda f: transfer(f) * complex(ra.vlp830_response(abs(f)))


def gain(transfer, carrier_hz: float, video_hz: float) -> complex:
    # Each sideband against the carrier, the lower one conjugated: a pure
    # delay T(f) = e^{−j2πfτ} then gives G = e^{−j2πf_mτ}, gain 1.
    centre = transfer(carrier_hz)
    return 0.5 * (transfer(carrier_hz + video_hz) / centre +
                  (transfer(carrier_hz - video_hz) / centre).conjugate())


def delay_s(transfer, carrier_hz: float, video_hz: float) -> float:
    def phase(f):
        return math.atan2(gain(transfer, carrier_hz, f).imag, gain(transfer, carrier_hz, f).real)
    return -(phase(video_hz + DELAY_STEP_HZ) - phase(video_hz - DELAY_STEP_HZ)) / (
        2 * math.pi * 2 * DELAY_STEP_HZ)


def db(x: float) -> float:
    return 20 * math.log10(abs(x))


def readout_row(name, setting, case, ideal, standard, video_points):
    fc, fsc = standard.blanking_hz, standard.fsc_hz
    rf = db(case(fc) / ideal(fc))
    chroma = db(gain(case, fc, fsc)) - db(gain(ideal, fc, fsc))
    response = [db(gain(case, fc, f)) - db(gain(ideal, fc, f)) for f in video_points]
    lag = (delay_s(case, fc, fsc) - delay_s(case, fc, CHROMA_DELAY_REFERENCE_HZ)) - (
        delay_s(ideal, fc, fsc) - delay_s(ideal, fc, CHROMA_DELAY_REFERENCE_HZ))
    return (f"| {name} | {setting} | {rf:+.2f} dB | {chroma:+.2f} dB "
            f"({100 * (10 ** (chroma / 20) - 1):+.1f} %) | "
            + ", ".join(f"{x:+.2f}" for x in response) + f" | {lag * 1e9:+.1f} ns |")


def time_base_row(name, setting, delta, standard, unit_scale=1.0):
    k = standard.hz_per_unit
    blanking = delta * standard.blanking_hz / k
    white = delta * standard.white_level
    drift = 360 * standard.fsc_hz * delta * standard.line_period_s
    return (f"| {name} | {setting} | δ = {delta:.3e} (±{delta * standard.blanking_hz / 1e3:.2f} "
            f"kHz at blanking) | fixed constants ±{blanking:.2f} {standard.level_unit} at "
            f"blanking; clamped per line ±{white:.2f} {standard.level_unit} at white; "
            f"sync-aligned lines: chroma drifts {drift:.0f}° along a line |")


def snr_row(name, setting, v, carrier_transfer, surface_db=None, detector_db=None,
            standard=ra.PAL, roughness=None):
    fc = standard.blanking_hz
    amplitude = 2 / math.pi * abs(carrier_transfer(fc))

    def density(f):
        total = 0.0
        if surface_db is not None:
            total = total + ra.surface_noise_density(f, v, surface_db, roughness)
        if detector_db is not None:
            total = total + ra.detector_noise_density(detector_db)
        return total
    snr = ra.predicted_video_snr_db(fc, amplitude, density, standard=standard)
    return f"| {name} | {setting} | video SNR at blanking {snr:.1f} dB (§12.2.2: ≥ 30 dB) |"


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--standard", default="pal", choices=("ntsc", "pal"))
    args = parser.parse_args(argv)
    s = ra.standard_named(args.standard)
    if s is not ra.PAL:
        print("Only the PAL values are tabulated here; NTSC's are in the stage notes.",
              file=sys.stderr)
        return 2
    v55, v145, v_clv = cav_speed(s, 55.0), cav_speed(s, 144.8333), 8.4
    points = (1.3e6, 2.3e6, 4.2e6, 4.8e6)  # IEC 60856 Figure 8 multiburst
    ideal55, ideal145, ideal_clv = stripes(v55), stripes(v145), stripes(v_clv)
    out = [f"Readout at the blanking carrier ({s.blanking_hz / 1e6:g} MHz), against the ideal "
           "disc at the same speed. F1 at 1.3, 2.3, 4.2 and 4.8 MHz (Figure 8 multiburst).", "",
           "| Effect | Setting | RF level at the carrier | Chroma (fsc) | F1 1.3, 2.3, 4.2, "
           "4.8 MHz (dB) | Chroma–luma delay |", "|---|---|---|---|---|---|"]
    out.append(readout_row("Pit geometry", "0.8 µm, 45°, CAV 55 mm", pits(v55, 0.8e-6), ideal55,
                           s, points))
    for w in (0.6, 0.7, 1.0):
        out.append(readout_row("Pit geometry", f"{w:g} µm, vertical walls, CAV 55 mm",
                               lambda f, w=w: complex(ra.readout_transfer_pit(
                                   abs(f) / v55, w * 1e-6)), ideal55, s, points))
    out.append(readout_row("Focus", "1.3 µm, CAV 55 mm", aberrated(v55, focus_um=1.3), ideal55,
                           s, points))
    out.append(readout_row("Focus", "0.65 µm, CAV 55 mm", aberrated(v55, focus_um=0.65),
                           ideal55, s, points))
    out.append(readout_row("Focus", "2.49 µm, CAV 145 mm", aberrated(v145, focus_um=2.49),
                           ideal145, s, points))
    out.append(readout_row("Focus", "1.3 µm, CLV 8.4 m/s", aberrated(v_clv, focus_um=1.3),
                           ideal_clv, s, points))
    out.append(readout_row("Tilt", "7.07 + 7.07 mrad, CAV 55 mm",
                           aberrated(v55, radial_mrad=7.07, tangential_mrad=7.07), ideal55,
                           s, points))
    out.append(readout_row("Tilt", "10 mrad tangential, CAV 55 mm",
                           aberrated(v55, tangential_mrad=10), ideal55, s, points))
    out.append(readout_row("Tilt", "10 mrad radial, CAV 55 mm", aberrated(v55, radial_mrad=10),
                           ideal55, s, points))
    out.append(readout_row("Player `bbc_vlp830`", "CAV 55 mm", through_player(ideal55), ideal55,
                           s, points))
    out.append(readout_row("Phase-pit readout", "0.8 µm, 45°, CAV 55 mm, against linear 0.8 µm",
                           phase_pit(v55, 0.8e-6), pits(v55, 0.8e-6), s, points))
    out.append(readout_row("Phase-pit readout", "0.4 µm, 45°, CAV 55 mm", phase_pit(v55, 0.4e-6),
                           ideal55, s, points))
    out.append(readout_row("Phase-pit readout", "0.4 µm, 45°, CAV 145 mm",
                           phase_pit(v145, 0.4e-6), ideal145, s, points))
    out.append(readout_row("Phase-pit readout", "0.4 µm, 45°, CLV 8.4 m/s",
                           phase_pit(v_clv, 0.4e-6), ideal_clv, s, points))

    out += ["", "Time base (S10):", "", "| Effect | Setting | In the RF | A decoder with no "
            "time-base correction |", "|---|---|---|---|"]
    for e, radius in ((51.8, 55.0), (52.3, 144.8333), (80, 55.0), (80, 144.8333)):
        r = radius / 1000
        tbe = 2 * r * math.asin(e * 1e-6 / r) / cav_speed(s, radius) * 1e6
        out.append(time_base_row("Eccentricity", f"{e:g} µm, CAV {radius:g} mm "
                                 f"({tbe:.2f} µs p-p)", e * 1e-6 / r, s))
    for a, f in ((11.9, 25), (0.74, 100), (4.5, 25)):
        out.append(time_base_row("Time-base error", f"{a:g} µs p-p at {f:g} Hz",
                                 math.pi * f * a * 1e-6, s))

    roughness = ra.RoughnessTable()
    out += ["", "Noise (S9, S12), at the run's slower end:", "",
            "| Effect | Setting | Predicted |", "|---|---|---|"]
    for c in (70, 65, 63, 62.6):
        out.append(snr_row("Surface noise", f"{c:g} dB, CAV 55 mm", v55, ideal55, surface_db=c,
                           roughness=roughness))
    out.append(snr_row("Surface noise", "50.3 dB, CAV 145 mm", v145, ideal145, surface_db=50.3,
                       roughness=roughness))
    out.append(snr_row("Surface noise", "63.5 dB, CLV 8.4 m/s", v_clv, ideal_clv,
                       surface_db=63.5, roughness=roughness))
    for c in (70, 60):
        out.append(snr_row("Detector noise", f"{c:g} dB, CAV 55 mm", v55, ideal55,
                           detector_db=c))
    out.append(snr_row("Noise together", "0.8 µm pits, surface 66 dB, detector 70 dB, "
                       "`bbc_vlp830`, CAV 55 mm", v55, through_player(pits(v55, 0.8e-6)),
                       surface_db=66, detector_db=70, roughness=roughness))

    out += ["", "Crosstalk (S11), 0.8 µm pits, 45° walls, each neighbour at the blanking "
            "carrier:", "", "| Disc | 1.4 µm | 1.6667 µm | 2.0 µm |", "|---|---|---|---|"]
    for label, v in (("CAV 55 mm", v55), ("CAV 145 mm", v145), ("CLV 8.4 m/s", v_clv)):
        on = pits(v, 0.8e-6)(s.blanking_hz)
        cells = [db(pits(v, 0.8e-6, offset_m=p * 1e-6)(s.blanking_hz) / on)
                 for p in (1.4, 1.6667, 2.0)]
        out.append(f"| {label} | " + " | ".join(f"{x:.1f} dB" for x in cells) + " |")
    print("\n".join(out))
    return 0


if __name__ == "__main__":
    sys.exit(main())
