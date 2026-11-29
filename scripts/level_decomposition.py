# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Decompose the subcarrier levels' capture-minus-model difference (outliers plan Task 3.2).

Reads the `audio_efm_levels.py --json` files of the GGV1069 excerpts (one per
capture and picture number) and of the model at the same radii, and splits
each difference D = L_capture − L_model (subcarrier I and II re carrier) as

    D(r, p) = C + k·ΔT(r, p) + P_p

- ΔT is the readout term: the capture's readout ratio H(f_a/v)/H(8.1 MHz/v)
  estimated from its own sync tip → blanking envelope ratio, less the
  model's. The estimate maps the capture's ratio to T through the model's
  own pairs (ratio, T) over radius, so it assumes the real transfer has the
  model's shape, scaled in spatial frequency (an effective NA).
- P_p is a per-player term (zero for the reference capture).
- C is the constant: a recorded level, or a flat player response.

C, k and P are fitted by least squares on the fit radii and checked on the
held-out radii. Confidence intervals are ±2 standard errors from the fit's
residual. It also lists the recorded level from the carrier's AM against
the model's (a readout-independent measure of C), and the readout
T = read level − recorded level against the model's.

    nix develop "git+file://$PWD" --command python3 -E -B scripts/level_decomposition.py \\
        <json dir> [--fit 300,6000,12000,18000,24700]

Imports nothing from ld-creator.
"""

from __future__ import annotations

import argparse
import json
import math
import sys
from pathlib import Path

import numpy as np

import rf_analysis as ra

FH_HZ = 4.5e6 / 286
SUBCARRIERS_HZ = {"I": 146.25 * FH_HZ, "II": 178.75 * FH_HZ}  # IEC 60857 §8
CARRIER_HZ = 514.8 * FH_HZ  # §9.2.4 blanking, 8.1 MHz
PICTURES = (300, 3000, 6000, 9000, 12000, 15000, 18000, 21000, 24700)
PLAYERS = ("v4300d_2019", "v4300d_2020", "v4300d_2025", "v4400", "v2800")
REFERENCE_PLAYER = "v4300d_2019"
PITCH_MM = 1.6667e-3
FIRST_PICTURE_MM = 55.0
CAV_REV_S = 30.0  # NTSC CAV: 1800 rpm


def radius_mm(picture: int) -> float:
    return FIRST_PICTURE_MM + (picture - 1) * PITCH_MM


def model_t_db(picture: int, name: str) -> float:
    v = 2 * math.pi * radius_mm(picture) * 1e-3 * CAV_REV_S
    return 20 * math.log10(ra.readout_transfer_spatial(SUBCARRIERS_HZ[name] / v)
                           / ra.readout_transfer_spatial(CARRIER_HZ / v))


def load(path: Path) -> dict | None:
    if not path.exists():
        return None
    (_, value), = json.loads(path.read_text()).items()
    return value


def tip(v: dict) -> float | None:
    return v["envelope_slope"].get("blanking_re_sync_tip_db")


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("json_dir", type=Path)
    parser.add_argument("--fit", default="300,6000,12000,18000,24700")
    args = parser.parse_args(argv)
    fit_pictures = {int(x) for x in args.fit.split(",")}

    model = {n: load(args.json_dir / f"levels_radius_model__ggv_p{n}.json") for n in PICTURES}
    # The mapping sync tip → blanking ratio to T, from the model over radius.
    pairs = sorted((tip(model[n]), {k: model_t_db(n, k) for k in SUBCARRIERS_HZ}) for n in PICTURES)
    ratios = np.array([p[0] for p in pairs])

    def t_from_ratio(ratio: float, name: str) -> float:
        ts = np.array([p[1][name] for p in pairs])
        return float(np.interp(ratio, ratios, ts, left=np.nan, right=np.nan)) \
            if ratios[0] <= ratio <= ratios[-1] else \
            float(np.polyval(np.polyfit(ratios, ts, 1), ratio))  # linear extrapolation

    rows = []
    for p in PLAYERS:
        for n in PICTURES:
            cap = load(args.json_dir / f"phase3__ggv1069_{p}_p{n}.json")
            if cap is None or tip(cap) is None:
                continue
            for name in SUBCARRIERS_HZ:
                d = cap[f"subcarrier_{name}_db"] - model[n][f"subcarrier_{name}_db"]
                dt = t_from_ratio(tip(cap), name) - model_t_db(n, name)
                rows.append(dict(player=p, picture=n, name=name, d=d, dt=dt,
                                 tip=tip(cap), tip_model=tip(model[n]),
                                 am=cap["am_d4_level_db"] - model[n]["am_d4_level_db"],
                                 t_read=cap[f"subcarrier_{name}_db"] - cap["am_d4_level_db"],
                                 t_model=model[n][f"subcarrier_{name}_db"]
                                 - model[n]["am_d4_level_db"]))

    print("| Capture | Picture | Radius | Sync tip → blanking, capture / model | D I / II | ΔT I (from the ratio) | Recorded level from the AM, capture − model | Readout T I = read − recorded, capture / model |")
    print("|---|---|---|---|---|---|---|---|")
    by_key = {(r["player"], r["picture"], r["name"]): r for r in rows}
    for p in PLAYERS:
        for n in PICTURES:
            a, b = by_key.get((p, n, "I")), by_key.get((p, n, "II"))
            if a is None:
                continue
            print(f"| {p} | {n} | {radius_mm(n):.1f} mm | {a['tip']:+.2f} / {a['tip_model']:+.2f} dB | "
                  f"{a['d']:+.2f} / {b['d']:+.2f} dB | {a['dt']:+.2f} dB | {a['am']:+.2f} dB | "
                  f"{a['t_read']:+.2f} / {a['t_model']:+.2f} dB |")

    players = [p for p in PLAYERS if any(r["player"] == p for r in rows)]
    others = [p for p in players if p != REFERENCE_PLAYER]

    def design(rs):
        x = np.zeros((len(rs), 2 + len(others)))
        for i, r in enumerate(rs):
            x[i, 0], x[i, 1] = 1.0, r["dt"]
            if r["player"] in others:
                x[i, 2 + others.index(r["player"])] = 1.0
        return x

    fit = [r for r in rows if r["picture"] in fit_pictures]
    held = [r for r in rows if r["picture"] not in fit_pictures]
    x, y = design(fit), np.array([r["d"] for r in fit])
    coef, *_ = np.linalg.lstsq(x, y, rcond=None)
    resid = y - x @ coef
    dof = max(len(y) - x.shape[1], 1)
    sigma2 = float(resid @ resid) / dof
    cov = sigma2 * np.linalg.inv(x.T @ x)
    names = ["C (constant)", "k (readout term)"] + [f"P {p} − {REFERENCE_PLAYER}" for p in others]
    print()
    print(f"Fit on pictures {sorted(fit_pictures)}: {len(y)} values, rms residual {math.sqrt(sigma2):.2f} dB")
    print()
    print("| Term | Value | ±2σ |")
    print("|---|---|---|")
    for nm, c, v in zip(names, coef, np.diag(cov)):
        print(f"| {nm} | {c:+.2f} | {2 * math.sqrt(v):.2f} |")
    if held:
        yh = np.array([r["d"] for r in held])
        rh = yh - design(held) @ coef
        print()
        print(f"Held out ({len(yh)} values, pictures {sorted({r['picture'] for r in held})}): "
              f"rms residual {math.sqrt(float(np.mean(rh ** 2))):.2f} dB, "
              f"largest {float(np.max(np.abs(rh))):.2f} dB")
    return 0


if __name__ == "__main__":
    sys.exit(main())
