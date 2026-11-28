# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Sensitivity of the phase-pit readout to the unsourced pit geometry.

The pressed pit's width, wall angle and depth are not separately sourced
(S9 note, open items; parameter register S9.pit_width, S9.wall_angle,
S9.depth_transfer). The one replica measurement is an apparent top width of
0.53 ± 0.05 µm (Legierse & Pasman 1989, Fig. 3). This script reads 50 %-duty
and 45 %-duty pit trains through ld-creator's phase-pit model on the IEC
60857 §11 reference optics, over that top width, wall angles of 0–65° and
depths from λ/(4n) to 0.12 µm, and reports how far each changes the carrier
level, the HFMI and the second harmonic, to rank the unknowns. The second
harmonic is reported at 145 mm only: at 55 mm twice the carrier lies above
the optical cut-off 2NA/λ and is not read.

S9 gives the width at half depth, so a top width T with walls at angle α
from the normal and depth d gives w = T − d·tan α. Geometries whose floor
would be narrower than zero (w < d·tan α) are skipped.

    nix develop "git+file://$PWD" --command python3 -E -B scripts/pit_sensitivity.py [out.md]
"""

from __future__ import annotations

import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from compare_bouwhuis import MODEL_INDEX, MODEL_WAVELENGTH, Probe  # noqa: E402

NA = 0.40  # IEC 60857 §11 reference objective (iec60857::kReadoutNumericalAperture)
RIM = 0.23  # §11 rim intensity (iec60857::kReadoutRimIntensity)

TOP_WIDTHS_UM = (0.48, 0.53, 0.58)  # Legierse & Pasman Fig. 3, ± its reading error
WALL_ANGLES_DEG = (0.0, 30.0, 45.0, 50.0, 65.0)  # vertical, then US 4,230,915's range
DEPTHS_NM = (MODEL_WAVELENGTH / (4 * MODEL_INDEX) * 1e9, 120.0)  # λ/(4n); production
NOMINAL = (0.53, 45.0, 120.0)

# Spatial frequencies, cycles/mm: the 8.1 MHz carrier at the CAV outer
# (145 mm) and inner (55 mm) radius, the Figure 18 HFMI train, and the
# 9.3 MHz white carrier at 55 mm. CAV: 29.97 rev/s.
CAV_REV_PER_S = 30000 / 1001
FREQUENCIES = {
    "8.1 MHz at 145 mm": 8.1e6 / (2 * math.pi * 0.145 * CAV_REV_PER_S) / 1e3,
    "8.1 MHz at 55 mm": 8.1e6 / (2 * math.pi * 0.055 * CAV_REV_PER_S) / 1e3,
    "HFMI, 802 /mm": 802.0,
    "9.3 MHz at 55 mm": 9.3e6 / (2 * math.pi * 0.055 * CAV_REV_PER_S) / 1e3,
}
DUTY_OFF_NOMINAL = 0.45  # Isailović §2.3.1.6: 40–60 % acceptance


def db(x: float) -> float:
    return 20 * math.log10(x) if x > 0 else float("-inf")


def read(probe: Probe, top_um: float, angle_deg: float, depth_nm: float):
    depth = depth_nm * 1e-9
    run = depth * math.tan(math.radians(angle_deg))
    width = top_um * 1e-6 - run
    if width < run:
        return None
    phase = 4 * math.pi * MODEL_INDEX * depth / MODEL_WAVELENGTH
    freqs = [f * 1e3 for f in FREQUENCIES.values()]
    half = probe.train(NA, RIM, width, run, phase, freqs, duty=0.5)
    off = probe.train(NA, RIM, width, run, phase, freqs, duty=DUTY_OFF_NOMINAL)
    hfmi_index = list(FREQUENCIES).index("HFMI, 802 /mm")
    return {
        "width_um": width * 1e6,
        "fund": list(half["fund"]),
        "mean": list(half["mean"]),
        "hfmi": half["max"][hfmi_index] - half["min"][hfmi_index],
        "h2_half": [s / f for s, f in zip(half["second"], half["fund"])],
        "h2_off": [s / f for s, f in zip(off["second"], off["fund"])],
    }


def main(argv: list[str]) -> int:
    probe = Probe()
    results = {}
    for depth in DEPTHS_NM:
        for angle in WALL_ANGLES_DEG:
            for top in TOP_WIDTHS_UM:
                results[(top, angle, depth)] = read(probe, top, angle, depth)
    nominal = results[NOMINAL]
    names = list(FREQUENCIES)
    lines = [
        "# Pit geometry sensitivity of the phase-pit readout",
        "",
        f"IEC §11 optics (NA {NA}, rim {RIM}), λ = {MODEL_WAVELENGTH * 1e9:.1f} nm, "
        f"n = {MODEL_INDEX}, one track. Nominal: top width {NOMINAL[0]} µm, "
        f"{NOMINAL[1]:.0f}° walls, {NOMINAL[2]:.0f} nm deep. Carrier levels are "
        "relative to the nominal pit at the same frequency; H2 is the second "
        "harmonic against the fundamental.",
        "",
        "| Depth (nm) | Wall (°) | Top (µm) | Half-depth (µm) | "
        + " | ".join(f"Carrier, {n} (dB)" for n in names)
        + " | HFMI | Mean at 55 mm | H2 at 50 % duty, 145 mm (dB) "
        f"| H2 at {DUTY_OFF_NOMINAL:.0%} duty, 145 mm (dB) |",
        "|" + "---|" * (8 + len(names)),
    ]
    inner = names.index("8.1 MHz at 55 mm")
    # At 55 mm twice the carrier is above the optical cut-off 2NA/λ, so its
    # second harmonic is not read at all; at 145 mm it is.
    outer = names.index("8.1 MHz at 145 mm")
    for (top, angle, depth), r in results.items():
        if r is None:
            lines.append(f"| {depth:.1f} | {angle:.0f} | {top:.2f} | (no floor) |"
                         + " |" * (len(names) + 4))
            continue
        cells = [f"{db(r['fund'][i] / nominal['fund'][i]):+.2f}" for i in range(len(names))]
        lines.append(
            f"| {depth:.1f} | {angle:.0f} | {top:.2f} | {r['width_um']:.3f} | "
            + " | ".join(cells)
            + f" | {r['hfmi']:.3f} | {r['mean'][inner]:.3f} | {db(r['h2_half'][outer]):.1f} "
            f"| {db(r['h2_off'][outer]):.1f} |")

    def spread(key_fn, index):
        """Largest carrier change (dB) over one unknown, others nominal."""
        vals = [db(r["fund"][index] / nominal["fund"][index])
                for k, r in results.items() if r is not None and key_fn(k)]
        return min(vals), max(vals)

    lines += ["", "## One unknown at a time (others nominal)", "",
              "| Unknown | Range | " + " | ".join(f"Carrier, {n} (dB)" for n in names)
              + " | HFMI |", "|" + "---|" * (3 + len(names))]
    axes = [
        ("Top width", "0.48–0.58 µm", lambda k: k[1] == NOMINAL[1] and k[2] == NOMINAL[2]),
        ("Wall angle", "0–65°", lambda k: k[0] == NOMINAL[0] and k[2] == NOMINAL[2]),
        ("Depth", f"{DEPTHS_NM[0]:.1f}–{DEPTHS_NM[1]:.0f} nm",
         lambda k: k[0] == NOMINAL[0] and k[1] == NOMINAL[1]),
    ]
    for name, rng, fn in axes:
        cells = []
        for i in range(len(names)):
            lo, hi = spread(fn, i)
            cells.append(f"{lo:+.2f} to {hi:+.2f}")
        hf = [r["hfmi"] for k, r in results.items() if r is not None and fn(k)]
        lines.append(f"| {name} | {rng} | " + " | ".join(cells)
                     + f" | {min(hf):.3f}–{max(hf):.3f} |")
    text = "\n".join(lines) + "\n"
    if len(argv) > 1:
        Path(argv[1]).write_text(text, encoding="utf-8")
    print(text)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
