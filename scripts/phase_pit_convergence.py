# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Convergence of the phase-pit readout's discretisations (validation plan Task 2.3).

Refines each discretisation of the S11 phase-pit model in turn by factors of
two (twice the points, half the floor, half the table interval, twice the
window) and estimates the default's error in rendered pit trains: the mean
and the first two harmonics' peak amplitudes, in units of land, at 350, 600
and 802 pits/mm for 0.4, 0.6 and 0.8 µm pits with 45° walls and a 1.0 µm pit
with focus error and tangential tilt; and, with both neighbouring tracks
carrying the same pattern, the change they make to the fundamental and to
the mean. PhasePitPeriodicResponse's own quadrature, the reference of the
unit tests, is refined too.

The renders come from scripts/phase_pit_convergence.cpp, built here against
build/libld_creator_core.a. With three or more levels the error is
Richardson's: the ratio r of the last two differences gives the order
p = log2 r and the limit v_n + d_n/(r − 1). Where the differences do not
shrink steadily (r < 1.5, or only two levels) the estimate is the largest
difference to the default, and the table says so. Harmonics are compared as
complex amplitudes, so a phase change counts too.

The mode floor converges too slowly for that (each halving adds a few more
modes, whose kernels are wider, so the window starts to matter too), so its
error is the default's difference to a converged run: every mode of B's
factor (floor 1e-12), grid 80 and window ×4 on one track; floor 1e-6 and
window ×2 with the neighbours. That run's own difference to
PhasePitPeriodicResponse is reported too.

Writes build/phase_pit_convergence/report.md (all rows) and results.json,
caching each render in cache.json:

    nix develop "git+file://$PWD" --command python3 -E -B scripts/phase_pit_convergence.py
"""

from __future__ import annotations

import argparse
import json
import math
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PROBE_SOURCE = ROOT / "scripts" / "phase_pit_convergence.cpp"
OUT = ROOT / "build" / "phase_pit_convergence"
PROBE = OUT / "probe"
LIBRARY = ROOT / "build" / "libld_creator_core.a"
CACHE = OUT / "cache.json"

SINGLE = ["w04", "w06", "w08", "focus"]
CASES = SINGLE + ["neighbours"]
CASE_NAMES = {
    "w04": "0.4 µm",
    "w06": "0.6 µm",
    "w08": "0.8 µm",
    "focus": "1.0 µm, focus 1 µm, tilt 7 mrad",
    "neighbours": "0.6 µm, both neighbours",
}

# Tolerances of the S11 note and tests/unit/test_phase_pit_readout.cpp.
TOL_HARMONIC = 1e-4
TOL_MEAN = 2e-4
TOL_CROSSTALK = 0.013  # relative to the predicted change of the fundamental
TOL_MEAN_CHANGE = 3e-4
# Differences below this are rounding.
ROUNDING = 1e-12

GRID = 40
IPP = 8192
WINDOW = 648


def levels(values, key):
    return [{key: v} for v in values]


# Each discretisation: its name, what is refined, and the settings per level
# (level 0 is the model's default).
DISCRETISATIONS = [
    ("theta", "spectra pupil: points per panel in θ (6)", levels([6, 12, 24], "theta")),
    ("across", "spectra pupil: points across (24)", levels([24, 48, 96], "across")),
    ("panels", "spectra pupil: panels (80)", levels([1, 2, 4], "splits")),
    ("chord", "G_k chord: Gauss–Legendre points (32)", levels([32, 64, 128], "chord")),
    ("qtable", "Q table: nodes per NA/λ (512)", levels([512, 1024, 2048], "qtable")),
    ("grid", "frequency grid: points per NA/λ (40), table spacing kept",
     [{"grid": GRID * 2**n, "ipp": IPP * 2**n} for n in range(3)]),
    ("modes", "mode floor (1e-4)",
     levels([1e-4 / 2**n for n in range(4)], "modefloor")),
    ("trackpart", "track-part floor (1e-10)",
     levels([1e-10 / 2**n for n in range(3)], "trackfloor")),
    ("table", "kernel table interval (Per/8192), window kept",
     [{"ipp": IPP * 2**n, "core": WINDOW * 2**n, "taper": WINDOW * 2**n}
      for n in range(3)]),
    ("window", "window (648 + 648 intervals)",
     [{"core": WINDOW * 2**n, "taper": WINDOW * 2**n} for n in range(2)]),
    ("window80", "window (648 + 648) at grid 80, table spacing kept",
     [{"grid": 2 * GRID, "ipp": 2 * IPP, "core": WINDOW * 2**n,
       "taper": WINDOW * 2**n} for n in range(3)]),
    ("train_theta", "reference PhasePitPeriodicResponse: points in θ (16)",
     levels([16, 32, 64], "train_theta")),
    ("train_across", "reference PhasePitPeriodicResponse: points across (64)",
     levels([64, 128, 256], "train_across")),
]


# The converged runs the mode floor is measured against.
CONVERGED = {
    "single": {"modefloor": 1e-12, "grid": 2 * GRID, "ipp": 2 * IPP,
               "core": 4 * WINDOW, "taper": 4 * WINDOW},
    "neighbours": {"modefloor": 1e-6, "core": 2 * WINDOW, "taper": 2 * WINDOW},
}


def converged_settings(case):
    return CONVERGED["neighbours" if case == "neighbours" else "single"]


def build_probe():
    if not PROBE.exists() or PROBE.stat().st_mtime < max(
            PROBE_SOURCE.stat().st_mtime, LIBRARY.stat().st_mtime):
        OUT.mkdir(parents=True, exist_ok=True)
        subprocess.run(["g++", "-O3", "-DNDEBUG", "-std=c++20", "-ffp-contract=off",
                        f"-I{ROOT / 'include'}", f"-I{ROOT / 'src'}",
                        f"-I{ROOT / 'tests' / 'support'}", str(PROBE_SOURCE),
                        str(LIBRARY), "-o", str(PROBE), "-lpthread"], check=True)
        if CACHE.exists():
            CACHE.unlink()


def run(cache, case, settings):
    args = [case] + [f"{k}={v!r}" if isinstance(v, float) else f"{k}={v}"
                     for k, v in sorted(settings.items())]
    key = " ".join(args)
    if key not in cache:
        print("  " + key, file=sys.stderr, flush=True)
        reply = subprocess.run([str(PROBE)] + args, check=True, capture_output=True,
                               text=True).stdout
        cache[key] = json.loads(reply)
        CACHE.write_text(json.dumps(cache, indent=1))
    return cache[key]


def norm(v):
    return math.sqrt(sum(x * x for x in v))


def sub(a, b):
    return [x - y for x, y in zip(a, b)]


def estimate(values):
    """The default's error from values at levels 0 … n: (error, method)."""
    worst = max(norm(sub(v, values[0])) for v in values[1:])
    diffs = [sub(values[i + 1], values[i]) for i in range(len(values) - 1)]
    if worst < ROUNDING:
        return worst, "rounding"
    if len(values) < 3:
        return worst, "difference to finest"
    a, b = norm(diffs[-2]), norm(diffs[-1])
    r = a / b if b > 0 else math.inf
    if b < ROUNDING:
        return norm(sub(values[-1], values[0])), "converged at finest"
    if r < 1.5:
        return worst, f"difference to finest (r = {r:.2f})"
    limit = [x + d / (r - 1) for x, d in zip(values[-1], diffs[-1])]
    return norm(sub(limit, values[0])), f"Richardson, p = {math.log2(r):.1f}"


def quantities(case, result):
    """(quantity, value as a vector, tolerance, reference value) per row."""
    rows = []
    if case == "neighbours":
        ref = norm(result["ref_crosstalk"])
        rows.append(("crosstalk fundamental", result["crosstalk"],
                     TOL_CROSSTALK * ref, ref, result["ref_crosstalk"]))
        rows.append(("mean change", [result["mean_change"]], TOL_MEAN_CHANGE,
                     result["ref_mean_change"], [result["ref_mean_change"]]))
        return rows
    for train in result["trains"]:
        f = train["pits_per_mm"]
        rows.append((f"{f:.0f}/mm mean", [train["mean"]], TOL_MEAN, train["ref_mean"],
                     [train["ref_mean"]]))
        rows.append((f"{f:.0f}/mm 1st", train["first"], TOL_HARMONIC,
                     norm(train["ref_first"]), train["ref_first"]))
        rows.append((f"{f:.0f}/mm 2nd", train["second"], TOL_HARMONIC,
                     norm(train["ref_second"]), train["ref_second"]))
    return rows


def size(vector):
    return vector[0] if len(vector) == 1 else norm(vector)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--cases", nargs="*", default=CASES)
    parser.add_argument("--only", nargs="*", help="discretisations to run")
    options = parser.parse_args()
    build_probe()
    cache = json.loads(CACHE.read_text()) if CACHE.exists() else {}

    rows = []
    for name, label, settings in DISCRETISATIONS:
        if options.only and name not in options.only:
            continue
        for case in options.cases:
            results = [run(cache, case, s) for s in settings]
            reference = name.startswith("train_")
            per_level = [quantities(case, r) for r in results]
            for i, (quantity, _, tolerance, ref_size, _) in enumerate(per_level[0]):
                # For the reference's own quadrature, its values are measured.
                values = [lv[i][4] if reference else lv[i][1] for lv in per_level]
                error, method = estimate(values)
                shown = [size(v) for v in values]
                if name == "modes":
                    limit = quantities(case, run(cache, case, converged_settings(case)))[i][1]
                    error = norm(sub(limit, values[0]))
                    method = "against converged run (last value)"
                    shown.append(size(limit))
                rows.append({
                    "discretisation": name, "label": label, "case": case,
                    "quantity": quantity, "default": shown[0], "refined": shown[1:],
                    "error": error, "method": method, "tolerance": tolerance,
                    "pass": error <= tolerance,
                    "modes": [r.get("modes") for r in results],
                    "relative": quantity.startswith("crosstalk"), "ref": ref_size,
                })

    # The default's residual against the reference (what the unit tests check).
    residuals = []
    for case in options.cases:
        result = run(cache, case, {})
        for quantity, value, tolerance, ref_size, _ in quantities(case, result):
            residuals.append({"case": case, "quantity": quantity,
                              "rendered": size(value), "reference": ref_size,
                              "residual": size(value) - ref_size,
                              "tolerance": tolerance})

    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / "results.json").write_text(json.dumps({"rows": rows, "residuals": residuals},
                                                 indent=1))
    lines = ["# Phase-pit convergence", "",
             "Error estimates of the default model, land = 1. Crosstalk errors are "
             "also given relative to the predicted change.", "",
             "## All rows", "",
             "| Discretisation | Case | Quantity | Default | Refined | Est. error | "
             "Method | Tolerance | Pass |", "|---|---|---|---|---|---|---|---|---|"]
    for row in rows:
        error = f"{row['error']:.2e}"
        tol = f"{row['tolerance']:.1e}"
        if row["relative"]:
            error += f" ({100 * row['error'] / row['ref']:.2f} %)"
            tol += " (1.3 %)"
        lines.append(
            f"| {row['discretisation']} | {CASE_NAMES[row['case']]} | {row['quantity']} | "
            f"{row['default']:.6f} | {', '.join(f'{v:.6f}' for v in row['refined'])} | "
            f"{error} | {row['method']} | {tol} | {'yes' if row['pass'] else '**no**'} |")
    lines += ["", "## Worst per discretisation and case", "",
              "| Discretisation | Case | Mean | 1st | 2nd | Pass |", "|---|---|---|---|---|---|"]
    for name, label, _ in DISCRETISATIONS:
        for case in options.cases:
            sel = [r for r in rows if r["discretisation"] == name and r["case"] == case]
            if not sel:
                continue
            if case == "neighbours":
                xt = [r for r in sel if r["relative"]][0]
                mc = [r for r in sel if not r["relative"]][0]
                lines.append(f"| {name} | {CASE_NAMES[case]} | change {mc['error']:.1e} | "
                             f"change {100 * xt['error'] / xt['ref']:.2f} % | — | "
                             f"{'yes' if xt['pass'] and mc['pass'] else '**no**'} |")
                continue
            cols = []
            for kind in ("mean", "1st", "2nd"):
                cols.append(max(r["error"] for r in sel if r["quantity"].endswith(kind)))
            lines.append(f"| {name} | {CASE_NAMES[case]} | " +
                         " | ".join(f"{c:.1e}" for c in cols) +
                         f" | {'yes' if all(r['pass'] for r in sel) else '**no**'} |")
    lines += ["", "## Converged run against PhasePitPeriodicResponse", "",
              "| Case | Settings | Quantity | Converged | Reference | Difference |",
              "|---|---|---|---|---|---|"]
    for case in options.cases:
        settings = converged_settings(case)
        result = run(cache, case, settings)
        label = ", ".join(f"{k} {v:g}" for k, v in sorted(settings.items()))
        for quantity, value, _, ref_size, _ in quantities(case, result):
            lines.append(f"| {CASE_NAMES[case]} | {label} | {quantity} | {size(value):.6f} | "
                         f"{ref_size:.6f} | {size(value) - ref_size:+.2e} |")
    lines += ["", "## Default against PhasePitPeriodicResponse", "",
              "| Case | Quantity | Rendered | Reference | Difference | Tolerance |",
              "|---|---|---|---|---|---|"]
    for r in residuals:
        lines.append(f"| {CASE_NAMES[r['case']]} | {r['quantity']} | {r['rendered']:.6f} | "
                     f"{r['reference']:.6f} | {r['residual']:+.2e} | {r['tolerance']:.1e} |")
    (OUT / "report.md").write_text("\n".join(lines) + "\n")
    print("\n".join(lines))
    failures = [r for r in rows if not r["pass"]]
    print(f"\n{len(rows) - len(failures)} of {len(rows)} rows within tolerance",
          file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
