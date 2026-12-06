# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Readout response against radius on real captures, against the model.

Reads `vits_measure.py rf --playback-equaliser --sidebands` tables of the
model's RF at the excerpts' radii (`model_p<picture>.md`) and of each capture
(`<player>_p<picture>.md`), and reports:

1. **The response**: burst, VIRS chroma, multiburst 2, 3.58 and 4.2 MHz re
   1 MHz, and the carrier envelope ratio (blanking over sync tip), capture
   minus model, per player and radius.
2. **Deviation against curvature** (findings, "Through the IEC chain"). For
   each multiburst packet at f (1, 2, 3, 3.58 and 4.2 MHz on 50 IRE) let
   ΔL1, ΔU1 be the capture-minus-model differences (dB) of its coherent
   first sidebands relative to the carrier. A deviation larger by a dB
   raises both by a at every f; a readout differing from the model's by
   D(Δf) = d₁·Δf + d₂·Δf² relative to the carrier adds ∓d₁f + d₂f². So the
   symmetric part (ΔL1 + ΔU1)/2 = a + d₂f² across the packets gives a and
   d₂, and the antisymmetric part the tilt d₁. (The second sidebands would
   give the same split from one packet, J₂ ∝ β², but on the captures the
   coherent second lower sideband is 3–14 dB below the model's, which a
   recorder's J₂ compensation or a player roll-off below 2 MHz would do: it
   is listed, not used.)
3. **A fit of the readout**: effective NA and pit width (S9 "Pit geometry",
   `rf_analysis.readout_transfer_pit`, linear readout) per player, on the
   fit radii, checked on the held-out radii; and NA with a player RF
   response quadratic in dB about 8.1 MHz, the same at every radius (G3). Each quantity is predicted as
   the model's value plus the change the fitted readout makes against the
   model's (stripes, NA 0.40): for a packet at f on fc, the demodulated
   amplitude goes as [H(fc + f) + H(fc − f)]/(2H(fc)) (narrow-band FM through
   a real transfer), and the envelope ratio as H(8.1 MHz)/H(7.6 MHz), with
   H(f) = H_spatial(f/v). Pit width falling with radius (US 4,230,915,
   0.8 µm inner to 0.5 µm outer) is tried as a profile with NA alone fitted.
4. `S11.vlp830_equivalent_optics` (NA_eff 0.386, 0.4 µm pits) against the
   same data, which its fit did not use.

    nix develop "git+file://$PWD" --command python3 -E -B scripts/readout_radius.py \\
        build/readout_radius [--fit 300,6000,12000,18000,24700]
    nix develop "git+file://$PWD" --command python3 -E -B scripts/readout_radius.py \\
        --pairs build/readout_radius/testdiscs/pairs.json      # other discs

PAL (PAL plan Task 9.3): `--pal SPEC.json`, a JSON list of {"capture",
"label", "excerpt", "model", "radius_mm"} with `vits_measure.py rf
--standard pal --playback-equaliser` tables of each capture excerpt and of
the model at its radius. GGV1011 carries no multiburst in its VITS, so
the response is four quantities of lines 19 and 332 and the sync and
blanking (IEC 60856 Figures 7 and 9): the burst (on the 7.1 MHz blanking
carrier), the D2 subcarrier on the staircase (carriers 7.1 to 7.9 MHz,
the six treads' mean), the envelope from sync tip to blanking (6.757 to
7.1 MHz) and from blanking to line 19's white bar (7.1 to 7.9 MHz). The
same fits follow: NA_eff (stripes) and a player gain quadratic in dB about
the PAL blanking carrier, 10^(c·((f − 7.1 MHz)/4.43 MHz)²/20), fitted on
some radii and held out on the rest; and each NTSC player's
`S11.player_readout_fit` values held fixed (`--apply` with several
`NA,CURVATURE` pairs), the held-out check of that row on PAL.

    nix develop "git+file://$PWD" --command python3 -E -B scripts/readout_radius.py \\
        --pal build/readout_radius_pal/spec.json [--fit 55.5,65,75,85,94] \\
        [--apply 0.445,1.52 0.430,1.25 0.437,0.59]

Imports nothing from ld-creator.
"""

from __future__ import annotations

import argparse
import functools
import json
import math
import sys
from pathlib import Path

import numpy as np
from scipy import optimize

import rf_analysis as ra

FH_HZ = 4.5e6 / 286
FSC_HZ = 315e6 / 88
PICTURES = (300, 3000, 6000, 9000, 12000, 15000, 18000, 21000, 24700)
PLAYERS = ("v4300d_2019", "v4300d_2020", "v4300d_2025", "v4400", "v2800")
PITCH_MM = 1.6667e-3
FIRST_PICTURE_MM = 55.0
CAV_REV_HZ = 30000 / 1001
SYNC_TIP_HZ, BLANKING_HZ = 7.6e6, 8.1e6
MULTIBURST_CARRIER_HZ = 8.1e6 + 50 * 1.7e6 / 140    # the packets sit on 50 IRE
VIRS_CARRIER_HZ = MULTIBURST_CARRIER_HZ              # VIRS chroma on its 50 IRE reference
PIT_PROFILE_MM = (55.0, 145.0)                       # US 4,230,915: 0.8 µm inner, 0.5 µm outer
PIT_PROFILE_UM = (0.8, 0.5)

RESPONSE = (  # (label, key, kind, carrier, packet frequency, reference packet)
    ("Burst (dB)", "Burst (IRE p-p)", "level", BLANKING_HZ, FSC_HZ, None),
    ("VIRS chroma (dB)", "VIRS chroma (IRE p-p)", "level", VIRS_CARRIER_HZ, FSC_HZ, None),
    ("Multiburst 2 MHz re 1 MHz (dB)", "Multiburst 2 MHz re 1 MHz (dB)", "db",
     MULTIBURST_CARRIER_HZ, 2.0e6, 1.0e6),
    ("Multiburst 3.58 MHz re 1 MHz (dB)", "Multiburst 3.58 MHz re 1 MHz (dB)", "db",
     MULTIBURST_CARRIER_HZ, FSC_HZ, 1.0e6),
    ("Multiburst 4.2 MHz re 1 MHz (dB)", "Multiburst 4.2 MHz re 1 MHz (dB)", "db",
     MULTIBURST_CARRIER_HZ, 4.2e6, 1.0e6),
    ("Envelope, blanking / sync tip (dB)", "Envelope, blanking / sync tip", "ratio",
     None, None, None),
)
SECOND_SIDEBAND = ("Burst", "Multiburst 3.58 MHz")
MULTIBURST_PACKETS = (("1", 1.0e6), ("2", 2.0e6), ("3", 3.0e6), ("3.58", FSC_HZ), ("4.2", 4.2e6))
# A packet more than this far from the model's level is another test signal
# (picture 18000 of GGV1069 carries a 26 IRE multiburst against 50 IRE).
SAME_SIGNAL_DB = 3.0


def radius_mm(picture: int) -> float:
    return FIRST_PICTURE_MM + (picture - 1) * PITCH_MM


def speed_m_s(radius: float) -> float:
    """CAV track speed at a radius in mm."""
    return 2 * math.pi * radius * 1e-3 * CAV_REV_HZ


def read_table(path: Path) -> dict:
    values = {}
    for line in path.read_text().splitlines():
        cells = [c.strip() for c in line.strip().strip("|").split("|")]
        if len(cells) == 4:
            try:
                values[cells[0]] = float(cells[1])
            except ValueError:
                pass
    return values


def as_db(kind: str, value: float) -> float:
    return 20 * math.log10(value) if kind in ("level", "ratio") else value


# ---------------------------------------------------------------------------
# Readout predictions
# ---------------------------------------------------------------------------


WIDTH_GRID_UM = (0.4, 0.5, 0.6, 0.7, 0.8)


@functools.lru_cache(maxsize=None)
def _transfer(cycles_per_m: float, na: float, width_um: float | None) -> float:
    if width_um is None:
        return ra.readout_transfer_spatial(cycles_per_m, na)
    return ra.readout_transfer_pit(cycles_per_m, width_um * 1e-6, numerical_aperture=na)


def transfer(cycles_per_m: float, na: float, width_um: float | None) -> float:
    # Rounded so that repeated evaluations hit the cache.
    return _transfer(round(cycles_per_m, -3), round(na, 5),
                     None if width_um is None else round(width_um, 4))


def player_gain(f_hz: float, curvature_db: float) -> float:
    """A player's RF response that is quadratic in dB about blanking,
    curvature_db at ±3.58 MHz (G3: real players' equalisers, not modelled)."""
    return 10 ** (curvature_db * ((f_hz - BLANKING_HZ) / FSC_HZ) ** 2 / 20)


def packet_db(fc: float, f: float, v: float, na: float, width_um, curvature_db=0.0) -> float:
    h = lambda x: transfer(x / v, na, width_um) * player_gain(x, curvature_db)
    return 20 * math.log10((h(fc + f) + h(fc - f)) / (2 * h(fc)))


def predicted_db(item, radius: float, na: float, width_um, curvature_db=0.0) -> float:
    """The quantity (dB) for a readout at a CAV radius (mm), up to a constant
    common to all readouts."""
    _, _, kind, fc, f, ref = item
    v = speed_m_s(radius)
    if kind == "ratio":
        return 20 * math.log10(
            transfer(BLANKING_HZ / v, na, width_um) * player_gain(BLANKING_HZ, curvature_db)
            / (transfer(SYNC_TIP_HZ / v, na, width_um) * player_gain(SYNC_TIP_HZ, curvature_db)))
    out = packet_db(fc, f, v, na, width_um, curvature_db)
    if ref is not None:
        out -= packet_db(fc, ref, v, na, width_um, curvature_db)
    return out


def change_db(item, radius: float, na: float, width_um, curvature_db=0.0) -> float:
    """The change against the model's readout (stripes at NA 0.40, flat player)."""
    return predicted_db(item, radius, na, width_um, curvature_db) \
        - predicted_db(item, radius, 0.40, None)


def profile_width_um(radius: float) -> float:
    (r0, r1), (w0, w1) = PIT_PROFILE_MM, PIT_PROFILE_UM
    return w0 + (w1 - w0) * (radius - r0) / (r1 - r0)


# ---------------------------------------------------------------------------
# Deviation against curvature
# ---------------------------------------------------------------------------


def deviation_curvature(freqs_hz, d_lower, d_upper):
    """(a, d₂·(3.58 MHz)², d₁·3.58 MHz, rms residual) in dB from the packets'
    first-sideband differences: (ΔL1 + ΔU1)/2 = a + d₂f², (ΔU1 − ΔL1)/2 = d₁f."""
    f = np.asarray(freqs_hz) / 1e6
    sym = 0.5 * (np.asarray(d_lower) + np.asarray(d_upper))
    anti = 0.5 * (np.asarray(d_upper) - np.asarray(d_lower))
    design = np.column_stack([np.ones_like(f), f * f])
    (a, d2), *_ = np.linalg.lstsq(design, sym, rcond=None)
    d1 = float(np.sum(anti * f) / np.sum(f * f))
    resid = sym - design @ [a, d2]
    fsc = FSC_HZ / 1e6
    return float(a), float(d2 * fsc * fsc), d1 * fsc, float(np.sqrt(np.mean(resid ** 2)))


def same_signal(capture: dict, model: dict) -> bool:
    key = "Multiburst 1 MHz (IRE p-p)"
    return key in capture and key in model and \
        abs(20 * math.log10(capture[key] / model[key])) < SAME_SIGNAL_DB


def pairs_main(spec_path: Path, apply: tuple[float, float] | None = None) -> int:
    """Other discs: a JSON list of {"disc", "label", "capture", "model",
    "radius_mm"} (table paths relative to the spec), each capture against
    the model at its radius. Prints the response and the deviation split,
    and per disc the NA (stripes) with a player curvature fitted on all its
    radii. With `apply` (NA, curvature in dB), also each disc's residual
    with those values held fixed: a held-out check of a fit made elsewhere."""
    spec = json.loads(spec_path.read_text())
    rows = []
    for e in spec:
        c = read_table(spec_path.parent / e["capture"])
        m = read_table(spec_path.parent / e["model"])
        rows.append((e, c, m))
    print("| Disc | Excerpt | Radius (mm) | " + " | ".join(r[0] for r in RESPONSE)
          + " | a | d₂f² | d₁f |")
    print("|---|---|---|" + "---|" * (len(RESPONSE) + 3))
    diffs = {}
    for e, c, m in rows:
        cells = []
        for item in RESPONSE:
            label, key, kind = item[:3]
            ok = key in c and key in m and (not key.startswith("Multiburst") or same_signal(c, m))
            if ok:
                diffs[e["label"], label] = as_db(kind, c[key]) - as_db(kind, m[key])
            cells.append(f"{diffs[e['label'], label]:+.2f}" if ok else "—")
        split = ["—"] * 3
        if same_signal(c, m):
            fs, dl, du = [], [], []
            for name, f in MULTIBURST_PACKETS:
                kl = f"Multiburst {name} MHz: coherent lower sideband re carrier (dB)"
                ku = f"Multiburst {name} MHz: coherent upper sideband re carrier (dB)"
                if all(k in c and k in m for k in (kl, ku)):
                    fs.append(f)
                    dl.append(c[kl] - m[kl])
                    du.append(c[ku] - m[ku])
            if len(fs) >= 3:
                a, c2, t1, _ = deviation_curvature(fs, dl, du)
                split = [f"{a:+.2f}", f"{c2:+.2f}", f"{t1:+.2f}"]
        print(f"| {e['disc']} | {e['label']} | {e['radius_mm']:.1f} | " + " | ".join(cells)
              + " | " + " | ".join(split) + " |")
    fitted = [item for item in RESPONSE if item[0] != "VIRS chroma (dB)"]
    print("\n| Disc | NA_eff (stripes) | Player curvature (dB at ±3.58 MHz) | rms (dB) | worst (dB) |")
    print("|---|---|---|---|---|")
    for disc in dict.fromkeys(e["disc"] for e, _, _ in rows):
        pts = [(e["label"], e["radius_mm"]) for e, _, _ in rows if e["disc"] == disc]
        def res(x):
            return np.array([diffs[l, item[0]] - change_db(item, r, x[0], None, x[1])
                             for l, r in pts for item in fitted if (l, item[0]) in diffs])
        if res([0.40, 0.0]).size < 3:
            continue
        r = optimize.least_squares(res, [0.40, 0.0], bounds=([0.30, -6.0], [0.50, 6.0]),
                                   diff_step=1e-3)
        print(f"| {disc} | {r.x[0]:.3f} | {r.x[1]:+.2f} | {math.sqrt(np.mean(r.fun ** 2)):.2f} | "
              f"{np.max(np.abs(r.fun)):.2f} |")
    if apply is not None:
        print(f"\n| Disc | Held out: NA_eff {apply[0]:.3f}, curvature {apply[1]:+.2f} dB, rms (dB) | worst (dB) |")
        print("|---|---|---|")
        for disc in dict.fromkeys(e["disc"] for e, _, _ in rows):
            d = np.array([diffs[e["label"], item[0]] - change_db(item, e["radius_mm"], apply[0], None, apply[1])
                          for e, _, _ in rows if e["disc"] == disc for item in fitted
                          if (e["label"], item[0]) in diffs])
            if d.size:
                print(f"| {disc} | {math.sqrt(np.mean(d ** 2)):.2f} | {np.max(np.abs(d)):.2f} |")
    return 0


# ---------------------------------------------------------------------------
# PAL (IEC 60856)
# ---------------------------------------------------------------------------

PAL_FSC_HZ = (1135 / 4 + 1 / 625) * 15625.0
PAL_CAV_REV_HZ = 25.0                       # IEC 60856 §4.7
PAL_BLANKING_HZ = 7.1e6                     # §9.2.2
PAL_HZ_PER_MV = 800e3 / 700                 # §9.2.3
PAL_SYNC_TIP_HZ = PAL_BLANKING_HZ - 300 * PAL_HZ_PER_MV
PAL_WHITE_HZ = PAL_BLANKING_HZ + 700 * PAL_HZ_PER_MV
PAL_D2_LEVELS_MV = (0.0, 140.0, 280.0, 420.0, 560.0, 700.0)   # Figure 9's treads
# (label, table element, kind): "burst" and "d2" are subcarrier levels,
# the others envelope ratios (low carrier, high carrier).
PAL_RESPONSE = (
    ("Burst (dB)", "Burst (mV p-p)", "burst"),
    ("D2 subcarrier, line 332 (dB)", "D2 subcarrier, line 332", "d2"),
    ("Envelope, blanking / sync tip (dB)", "Envelope, blanking / sync tip",
     (PAL_SYNC_TIP_HZ, PAL_BLANKING_HZ)),
    ("Envelope, white / blanking (dB)", "Envelope, white / blanking, line 19",
     (PAL_BLANKING_HZ, PAL_WHITE_HZ)),
)


def read_pal_table(path: Path) -> dict:
    """{element: mean} from a PAL `vits_measure.py` table (the mean's cell
    carries its unit)."""
    values = {}
    for line in path.read_text().splitlines():
        cells = [c.strip() for c in line.strip().strip("|").split("|")]
        if len(cells) == 8:
            try:
                values[cells[0]] = float(cells[1].split()[0])
            except (ValueError, IndexError):
                pass
    return values


def pal_speed_m_s(radius: float) -> float:
    return 2 * math.pi * radius * 1e-3 * PAL_CAV_REV_HZ


def pal_player_gain(f_hz: float, curvature_db: float) -> float:
    """The PAL player gain: quadratic in dB about 7.1 MHz, curvature_db at
    ±4.43 MHz (the NTSC row's form, centred on PAL's blanking carrier)."""
    return 10 ** (curvature_db * ((f_hz - PAL_BLANKING_HZ) / PAL_FSC_HZ) ** 2 / 20)


VLP830_PARAMS = (13.17, 16.63, 1.139)       # S12.vlp830_fit: real pole, pole pair (MHz), Q


def vlp830_gain(f_hz: float) -> float:
    """|P(f)| of `S12.vlp830_fit` (scripts/fit_vlp830_response.py)."""
    real, pair, q = VLP830_PARAMS
    s = f_hz / 1e6
    return abs(1 / ((1 + 1j * s / real) * (1 - (s / pair) ** 2 + 1j * s / (pair * q))))


def pal_predicted_db(kind, radius: float, na: float, curvature_db: float = 0.0,
                     front_end: bool = False) -> float:
    """A PAL quantity (dB) for a readout at a CAV radius, up to a constant;
    with front_end, through the `S12.vlp830_fit` response as well."""
    v = pal_speed_m_s(radius)
    h = lambda x: (transfer(x / v, na, None) * pal_player_gain(x, curvature_db)
                   * (vlp830_gain(x) if front_end else 1.0))

    def packet(fc):
        return (h(fc + PAL_FSC_HZ) + h(fc - PAL_FSC_HZ)) / (2 * h(fc))
    if kind == "burst":
        return 20 * math.log10(packet(PAL_BLANKING_HZ))
    if kind == "d2":
        return 20 * math.log10(np.mean([packet(PAL_BLANKING_HZ + m * PAL_HZ_PER_MV)
                                        for m in PAL_D2_LEVELS_MV]))
    low, high = kind
    return 20 * math.log10(h(high) / h(low))


def pal_change_db(kind, radius: float, na: float, curvature_db: float = 0.0,
                  front_end: bool = False) -> float:
    """The change against the model's readout (stripes at NA 0.40, flat player)."""
    return (pal_predicted_db(kind, radius, na, curvature_db, front_end)
            - pal_predicted_db(kind, radius, 0.40))


def pal_main(spec_path: Path, fit_radii: set, apply: list) -> int:
    spec = json.loads(spec_path.read_text())
    diffs = {}
    print("## PAL response, capture minus model (dB)\n")
    print("| Capture | Excerpt | Radius (mm) | " + " | ".join(r[0] for r in PAL_RESPONSE) + " |")
    print("|---|---|---|" + "---|" * len(PAL_RESPONSE))
    for e in spec:
        c = read_pal_table(spec_path.parent / e["excerpt"])
        m = read_pal_table(spec_path.parent / e["model"])
        cells = []
        for label, key, _ in PAL_RESPONSE:
            if key in c and key in m and c[key] > 0 and m[key] > 0:
                d = 20 * math.log10(c[key] / m[key])
                diffs[e["capture"], e["radius_mm"], label] = d
                cells.append(f"{d:+.2f}")
            else:
                cells.append("—")
        print(f"| {e['capture']} | {e['label']} | {e['radius_mm']:.1f} | " + " | ".join(cells) + " |")

    def residuals(capture, radii, na, curvature, front_end=False):
        return np.array([diffs[capture, r, label] - pal_change_db(kind, r, na, curvature, front_end)
                         for r in radii for label, _, kind in PAL_RESPONSE
                         if (capture, r, label) in diffs])

    def split(capture):
        radii = sorted({e["radius_mm"] for e in spec if e["capture"] == capture})
        fit = [r for r in radii if any(abs(r - f) < 0.5 for f in fit_radii)] or radii
        return radii, fit, [r for r in radii if r not in fit]

    def fit_gain(capture, fit):
        return optimize.least_squares(lambda x: residuals(capture, fit, x[0], x[1]), [0.40, 0.0],
                                      bounds=([0.30, -10.0], [0.55, 10.0]), diff_step=1e-3).x

    print("\n## PAL readout fit: NA_eff (stripes) and the player gain about 7.1 MHz\n")
    print("| Capture | Readout | NA_eff | c (dB at ±4.43 MHz) | Fit rms (dB) | Held-out rms (dB) | "
          "Held-out worst (dB) |")
    print("|---|---|---|---|---|---|---|")
    for capture in dict.fromkeys(e["capture"] for e in spec):
        radii, fit, held = split(capture)
        na1 = optimize.least_squares(lambda x: residuals(capture, fit, x[0], 0.0), [0.40],
                                     bounds=([0.30], [0.55]), diff_step=1e-3).x[0]
        na2, c2 = fit_gain(capture, fit)
        na3 = optimize.least_squares(lambda x: residuals(capture, fit, x[0], 0.0, True), [0.40],
                                     bounds=([0.30], [0.55]), diff_step=1e-3).x[0]
        rows = [("NA, stripes", na1, 0.0, False), ("NA, stripes, player gain", na2, c2, False)]
        rows += [(f"NTSC S11.player_readout_fit {na:.3f}, {c:+.2f} dB, held fixed", na, c, False)
                 for na, c in apply]
        rows += [("S12.vlp830_fit front end, NA 0.40", 0.40, 0.0, True),
                 ("S12.vlp830_fit front end, NA fitted", na3, 0.0, True),
                 ("Model (NA 0.40, flat)", 0.40, 0.0, False)]
        for name, na, c, front_end in rows:
            rf = residuals(capture, fit, na, c, front_end)
            rh = residuals(capture, held or fit, na, c, front_end)
            print(f"| {capture} | {name} | {na:.3f} | {c:+.2f} | {math.sqrt(np.mean(rf ** 2)):.2f} | "
                  f"{math.sqrt(np.mean(rh ** 2)):.2f} | {np.max(np.abs(rh)):.2f} |")
    print("\nEach quantity's residual after the PAL fit (NA, stripes, player gain), by radius:\n")
    print("| Capture | Radius (mm) | " + " | ".join(r[0] for r in PAL_RESPONSE) + " |")
    print("|---|---|" + "---|" * len(PAL_RESPONSE))
    for capture in dict.fromkeys(e["capture"] for e in spec):
        radii, fit, _ = split(capture)
        x = fit_gain(capture, fit)
        for r in radii:
            cells = [f"{diffs[capture, r, label] - pal_change_db(kind, r, *x):+.2f}"
                     if (capture, r, label) in diffs else "—" for label, _, kind in PAL_RESPONSE]
            print(f"| {capture} | {r:.1f}{'' if r in fit else ' (held out)'} | "
                  + " | ".join(cells) + " |")
    return 0


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("table_dir", type=Path, nargs="?")
    parser.add_argument("--fit", default=None,
                        help="pictures (default 300,6000,12000,18000,24700), or with --pal radii "
                             "in mm, to fit on; the rest are held out")
    parser.add_argument("--pairs", type=Path, help="other discs: JSON list of capture/model pairs")
    parser.add_argument("--pal", type=Path, help="PAL: JSON list of capture excerpts and models")
    parser.add_argument("--apply", metavar="NA,CURVATURE_DB", nargs="+",
                        help="with --pairs: score these fixed values on every disc; with --pal, "
                             "each pair is held fixed")
    args = parser.parse_args(argv)
    if args.pal:
        fit = {float(x) for x in args.fit.split(",")} if args.fit else set()
        apply = [tuple(float(x) for x in a.split(",")) for a in (args.apply or [])]
        return pal_main(args.pal, fit, apply)
    args.fit = args.fit or "300,6000,12000,18000,24700"
    args.apply = args.apply[0] if args.apply else None
    if args.pairs:
        apply = tuple(float(x) for x in args.apply.split(",")) if args.apply else None
        return pairs_main(args.pairs, apply)
    fit_pictures = {int(x) for x in args.fit.split(",")}

    model = {n: read_table(args.table_dir / f"model_p{n}.md") for n in PICTURES}
    capture = {}
    for p in PLAYERS:
        for n in PICTURES:
            path = args.table_dir / f"{p}_p{n}.md"
            if path.exists() and path.stat().st_size:
                capture[p, n] = read_table(path)

    # 1. Response, capture minus model.
    print("## Response, capture minus model (dB)\n")
    print("| Capture | Picture | Radius (mm) | " + " | ".join(r[0] for r in RESPONSE) + " |")
    print("|---|---|---|" + "---|" * len(RESPONSE))
    diffs = {}
    for (p, n), c in sorted(capture.items(), key=lambda kv: (PLAYERS.index(kv[0][0]), kv[0][1])):
        cells = []
        for item in RESPONSE:
            label, key, kind = item[:3]
            if key.startswith("Multiburst") and not same_signal(c, model[n]):
                cells.append("other signal")
                continue
            if key in c and key in model[n]:
                d = as_db(kind, c[key]) - as_db(kind, model[n][key])
                diffs[p, n, label] = d
                cells.append(f"{d:+.2f}")
            else:
                cells.append("—")
        print(f"| {p} | {n} | {radius_mm(n):.1f} | " + " | ".join(cells) + " |")

    # 2. Deviation against curvature, and the second lower sidebands.
    print("\n## Deviation against curvature, from the multiburst's first sidebands (dB)\n")
    print("a: deviation; d₂f², d₁f: the readout's curvature and tilt against the model's at 3.58 MHz. "
          "Second lower sideband: capture minus model, coherent.\n")
    print("| Capture | Picture | a | d₂f² | d₁f | Fit residual | Burst second lower | "
          "3.58 MHz second lower |")
    print("|---|---|---|---|---|---|---|---|")
    for (p, n), c in sorted(capture.items(), key=lambda kv: (PLAYERS.index(kv[0][0]), kv[0][1])):
        second = []
        for name in SECOND_SIDEBAND:
            k = f"{name}: coherent second lower sideband re carrier (dB)"
            ok = k in c and k in model[n] and (name == "Burst" or same_signal(c, model[n]))
            second.append(f"{c[k] - model[n][k]:+.1f}" if ok else "—")
        if not same_signal(c, model[n]):
            print(f"| {p} | {n} | other signal | | | | {second[0]} | {second[1]} |")
            continue
        fs, dl, du = [], [], []
        for name, f in MULTIBURST_PACKETS:
            kl = f"Multiburst {name} MHz: coherent lower sideband re carrier (dB)"
            ku = f"Multiburst {name} MHz: coherent upper sideband re carrier (dB)"
            if all(k in c and k in model[n] for k in (kl, ku)):
                fs.append(f)
                dl.append(c[kl] - model[n][kl])
                du.append(c[ku] - model[n][ku])
        a, c2, t1, r = deviation_curvature(fs, dl, du)
        print(f"| {p} | {n} | {a:+.2f} | {c2:+.2f} | {t1:+.2f} | {r:.2f} | {second[0]} | {second[1]} |")

    # 3. Readout fits per player.
    fitted = [item for item in RESPONSE if item[0] != "VIRS chroma (dB)"]
    print("\n## Readout fit per player: NA_eff and pit width\n")
    print("Fitted on pictures " + ", ".join(str(n) for n in sorted(fit_pictures))
          + "; quantities: " + ", ".join(i[0] for i in fitted) + ".\n")
    print("| Capture | Readout | NA_eff | Width (µm) | Fit rms (dB) | Held-out rms (dB) | Held-out worst (dB) |")
    print("|---|---|---|---|---|---|---|")

    def residuals(p, pictures, na, width_fn):
        out = []
        for n in pictures:
            for item in fitted:
                d = diffs.get((p, n, item[0]))
                if d is not None:
                    out.append(d - change_db(item, radius_mm(n), na, width_fn(radius_mm(n))))
        return np.array(out)

    for p in PLAYERS:
        pics = [n for n in PICTURES if (p, n) in capture]
        fit_n = [n for n in pics if n in fit_pictures]
        held = [n for n in pics if n not in fit_pictures]
        if len(fit_n) < 3:
            continue
        candidates = []
        # NA for each constant width on a grid (each transfer is an integral).
        best = None
        for w in WIDTH_GRID_UM:
            r = optimize.least_squares(lambda x, w=w: residuals(p, fit_n, x[0], lambda n: w),
                                       [0.40], bounds=([0.30], [0.50]), diff_step=1e-3)
            if best is None or r.cost < best[0]:
                best = (r.cost, r.x[0], w)
        candidates.append(("NA, constant width", best[1], f"{best[2]:.1f}",
                           lambda n, x=best: (x[1], x[2])))
        # NA with the US 4,230,915 width profile.
        r = optimize.least_squares(lambda x: residuals(p, fit_n, x[0], profile_width_um),
                                   [0.40], bounds=([0.30], [0.50]), diff_step=1e-3)
        candidates.append(("NA, width 0.8 → 0.5 µm (US 4,230,915)", r.x[0], "profile",
                           lambda n, x=r.x: (x[0], profile_width_um(radius_mm(n)))))
        # NA alone, stripes (the model's representation).
        r = optimize.least_squares(lambda x: residuals(p, fit_n, x[0], lambda n: None),
                                   [0.40], bounds=([0.30], [0.50]), diff_step=1e-3)
        candidates.append(("NA, stripes", r.x[0], "stripes", lambda n, x=r.x: (x[0], None)))
        # NA (stripes) and a player RF curvature, radius-independent.
        r = optimize.least_squares(
            lambda x: np.array([diffs[p, n, item[0]] - change_db(item, radius_mm(n), x[0], None, x[1])
                                for n in fit_n for item in fitted if (p, n, item[0]) in diffs]),
            [0.40, 0.0], bounds=([0.30, -6.0], [0.50, 6.0]), diff_step=1e-3)
        candidates.append((f"NA, stripes, player curvature {r.x[1]:+.2f} dB at ±3.58 MHz",
                           r.x[0], "stripes", lambda n, x=r.x: (x[0], None, x[1])))
        # The register's VLP830 equivalent optics, not fitted here.
        candidates.append(("S11.vlp830_equivalent_optics (0.386, 0.4 µm)", 0.386, "0.4",
                           lambda n: (0.386, 0.4)))
        for name, na, width, params in candidates:
            def res(pictures):
                out = []
                for n in pictures:
                    na_n, w_n, *curv = params(n)
                    for item in fitted:
                        d = diffs.get((p, n, item[0]))
                        if d is not None:
                            out.append(d - change_db(item, radius_mm(n), na_n, w_n, *curv))
                return np.array(out)
            rf, rh = res(fit_n), res(held)
            print(f"| {p} | {name} | {na:.3f} | {width} | {math.sqrt(np.mean(rf ** 2)):.2f} | "
                  f"{math.sqrt(np.mean(rh ** 2)):.2f} | {np.max(np.abs(rh)):.2f} |")
    return 0


if __name__ == "__main__":
    sys.exit(main())
