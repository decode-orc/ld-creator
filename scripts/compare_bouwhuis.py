# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Check the readout against Bouwhuis et al. (1985), "Principles of Optical Disc Systems".

Validation plan Task 2.4. Reads the figure tables that bouwhuis_tables.py
wrote from the extract (kept outside the repository) and reports, per
figure, the residual against the figure's stated reading error:

A. The book's own analytic results, implemented here independently of
   ld-creator (eqs. 2.14, 2.21, 2.24/2.25, 2.47, 2.48, 2.51–2.53, 2.56,
   2.60, 2.61, 3.20), against the figures they underlie.
B. ld-creator's S11 readout at each figure's stated parameters, through
   scripts/readout_probe.cpp, built here against build/libld_creator_core.a.

Parameters a figure does not state are marked "presumed" in the report.
The report and the per-point residuals go to <data-dir>/comparison/.

    nix develop "git+file://$PWD" --command python3 -E -B scripts/compare_bouwhuis.py \\
        <data-dir>
"""

from __future__ import annotations

import argparse
import csv
import json
import math
import subprocess
import sys
from collections import defaultdict
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parent.parent
PROBE_SOURCE = ROOT / "scripts" / "readout_probe.cpp"
PROBE = ROOT / "build" / "bouwhuis" / "readout_probe"
LIBRARY = ROOT / "build" / "libld_creator_core.a"

BOOK_WAVELENGTH = 633e-9  # λ of the LaserVision figures (Fig. 2.23 caption)
BOOK_INDEX = 1.5  # substrate index the book uses (p. 18, p. 36)
MODEL_INDEX = 1.525  # kSubstrateIndex (register S9.substrate_index)
MODEL_WAVELENGTH = 632.8e-9  # kReadoutWavelengthM


# ---------------------------------------------------------------- data ---

def load(data: Path, name: str) -> dict[str, list[dict]]:
    """Curve name -> points (x, y, flags), gaps and bounds left out."""
    curves = defaultdict(list)
    with open(data / f"{name}.csv", encoding="utf-8") as handle:
        for row in csv.DictReader(handle):
            if row["gap"] == "1" or row["bound"] or row["value"] == "" or row["x"] == "":
                continue
            curves[row["curve"]].append({
                "x": float(row["x"]), "y": float(row["value"]),
                "approx": row["approx"] == "1", "merged": row["merged"] == "1",
                "range": row["lo"] != "", "source": row["source"]})
    return curves


def points(curve, keep_flagged=True):
    pts = [p for p in curve if keep_flagged or not (p["approx"] or p["merged"] or p["range"])]
    return np.array([p["x"] for p in pts]), np.array([p["y"] for p in pts])


class Report:
    def __init__(self):
        self.lines: list[str] = []
        self.rows: list[dict] = []

    def h(self, text):
        self.lines += ["", text, ""]

    def p(self, text=""):
        self.lines.append(text)

    def residual(self, figure, curve, x, book, model, error, label, presumed=""):
        r = np.asarray(model) - np.asarray(book)
        ok = np.isfinite(r)
        r, xs = r[ok], np.asarray(x)[ok]
        if r.size == 0:
            return
        within = np.mean(np.abs(r) <= error)
        row = {"figure": figure, "curve": curve, "comparison": label, "n": int(r.size),
               "mean": float(np.mean(r)), "rms": float(np.sqrt(np.mean(r ** 2))),
               "max": float(np.max(np.abs(r))), "x_at_max": float(xs[np.argmax(np.abs(r))]),
               "reading_error": error, "within_error": float(within),
               "presumed": presumed}
        self.rows.append(row)
        self.p(f"| {figure} | {curve} | {label} | {row['n']} | {row['mean']:+.3g} | "
               f"{row['rms']:.3g} | {row['max']:.3g} @ {row['x_at_max']:g} | ±{error:g} | "
               f"{100 * within:.0f} % | {presumed} |")

    def table_head(self):
        self.p("| Figure | Curve | Comparison | n | Mean | RMS | Max @ x | Reading error | "
               "Within error | Presumed |")
        self.p("|---|---|---|---|---|---|---|---|---|---|")


# ------------------------------------------------------ book's theory ---

def gauss(n):
    x, w = np.polynomial.legendre.leggauss(n)
    return x, w


GX, GW = gauss(48)
TX, TW = gauss(64)


def wavefront(x, y, w40=0.0, w31=0.0, w22=0.0, w20=0.0, phi1=0.0, phi2=0.0):
    """Eq. 2.48 in waves; φ measured from the track direction (x)."""
    r2 = x * x + y * y
    phi = np.arctan2(y, x)
    r = np.sqrt(r2)
    return (w40 * r2 * r2 + w31 * r2 * r * np.cos(phi - phi1)
            + w22 * r2 * np.cos(phi - phi2) ** 2 + w20 * r2)


def pupil(x, y, sigma, ab):
    """Eqs. 2.46–2.47: t(r)·exp(2πiW), t = exp(−σr²/2)."""
    t = np.exp(-sigma * (x * x + y * y) / 2)
    if ab:
        return t * np.exp(2j * np.pi * wavefront(x, y, **ab))
    return t.astype(complex)


def overlap(nu, sigma, ab=None):
    """∫ a(η)·conj(a(η − (ν, 0))) over the overlap of the two pupils (eqs.
    2.41, 2.42 for the CA detector): the fundamental's amplitude for a weak
    structure, unnormalised. ν in units of NA/λ (cut-off 2)."""
    if nu >= 2.0:
        return 0.0
    total = 0.0 + 0.0j
    for a, b in ((nu - 1.0, nu / 2.0), (nu / 2.0, 1.0)):
        if b <= a:
            continue
        theta = np.pi * (GX + 1) / 2
        x = a + (b - a) * (1 - np.cos(theta)) / 2
        wx = GW * (np.pi / 2) * (b - a) / 2 * np.sin(theta)
        h = np.minimum(np.sqrt(np.clip(1 - x * x, 0, None)),
                       np.sqrt(np.clip(1 - (x - nu) ** 2, 0, None)))
        t = TX * np.pi / 2
        X = x[:, None] + 0 * t[None, :]
        Y = h[:, None] * np.sin(t)[None, :]
        W = wx[:, None] * (TW * np.pi / 2)[None, :] * h[:, None] * np.cos(t)[None, :]
        total += np.sum(W * pupil(X, Y, sigma, ab) * np.conj(pupil(X - nu, Y, sigma, ab)))
    return total


def pupil_power(sigma):
    return math.pi * (1 - math.exp(-sigma)) / sigma if sigma > 0 else math.pi


def total_laser_power(sigma):
    return math.pi / sigma


def mtf_incoherent(dx):
    """Eq. 2.14, Δx′ in units of NA/λ; zero beyond 2."""
    dx = np.asarray(dx, dtype=float)
    out = (2 / np.pi) * np.arccos(np.clip(dx / 2, -1, 1)) - (dx / np.pi) * np.sqrt(
        np.clip(1 - dx * dx / 4, 0, None))
    return np.where(dx < 2, out, 0.0)


def spot_amplitude(u, sigma):
    """Fourier transform of t(r) (eq. 2.32 with 2.47): 2π∫ t(r) J0(2πur) r dr."""
    from scipy.special import j0
    r, w = gauss(200)
    r = (r + 1) / 2
    w = w / 2
    t = np.exp(-sigma * r * r / 2)
    return np.array([np.sum(w * t * j0(2 * np.pi * ui * r) * r) for ui in np.atleast_1d(u)]) * 2 * np.pi


def psi10_closed(phi, s):
    """Eq. 2.53 as the extract reads it."""
    with np.errstate(divide="ignore"):
        return np.pi - np.arctan(1 / np.tan(phi / 2) / (1 - 2 * s))


def psi10_orders(phi, beta_p, gamma_q, order=(0, 1)):
    """ψ₁₀ = arg R_{m,n} − arg R_{0,0} from eqs. 2.51, 2.52."""
    c = np.exp(1j * phi) - 1
    s = beta_p * gamma_q
    r00 = 1 + c * s
    m, n = order
    r = c * s * np.sinc(m * beta_p) * np.sinc(n * gamma_q)  # numpy sinc = sin(πx)/(πx)
    return np.mod(np.angle(r) - np.angle(r00), 2 * np.pi)


def zernike_rms(field_fn, n=400):
    """RMS of a wavefront over the uniform pupil after removing piston, tilt
    and defocus by least squares."""
    g = np.linspace(-1, 1, n)
    X, Y = np.meshgrid(g, g)
    m = X ** 2 + Y ** 2 <= 1
    x, y = X[m], Y[m]
    w = field_fn(x, y)
    basis = np.stack([np.ones_like(x), x, y, x * x + y * y], axis=1)
    coef, *_ = np.linalg.lstsq(basis, w, rcond=None)
    return float(np.sqrt(np.mean((w - basis @ coef) ** 2)))


# ------------------------------------------------------------- probe ---

class Probe:
    def __init__(self):
        if not PROBE.exists() or PROBE.stat().st_mtime < max(
                PROBE_SOURCE.stat().st_mtime, LIBRARY.stat().st_mtime):
            PROBE.parent.mkdir(parents=True, exist_ok=True)
            subprocess.run(["g++", "-O3", "-DNDEBUG", "-std=c++20", "-ffp-contract=off",
                            f"-I{ROOT / 'include'}", f"-I{ROOT / 'src'}", str(PROBE_SOURCE),
                            str(LIBRARY), "-o", str(PROBE)], check=True)
        self.process = subprocess.Popen([str(PROBE)], stdin=subprocess.PIPE,
                                        stdout=subprocess.PIPE, text=True)

    def ask(self, line: str) -> list[float]:
        self.process.stdin.write(line + "\n")
        self.process.stdin.flush()
        reply = self.process.stdout.readline().split()
        return [float(v) for v in reply]

    def transfer(self, na, rim, f_per_m, focus=0.0, rtilt=0.0, ttilt=0.0):
        v = self.ask(f"transfer {na} {rim} {focus} {rtilt} {ttilt} " +
                     " ".join(f"{f:.10g}" for f in f_per_m))
        return np.array(v[0::2]) + 1j * np.array(v[1::2])

    def wavefront(self, na, along, across, focus=0.0, rtilt=0.0, ttilt=0.0):
        return self.ask(f"wavefront {na} {focus} {rtilt} {ttilt} {along} {across}")[0]

    def train(self, na, rim, width, run, phase, f_per_m, offsets=(0.0,), duty=0.5,
              focus=0.0, rtilt=0.0, ttilt=0.0):
        v = self.ask(f"train {na} {rim} {width} {run} {phase} {focus} {rtilt} {ttilt} {duty} "
                     f"{len(offsets)} " + " ".join(f"{o:.10g}" for o in offsets) + " " +
                     " ".join(f"{f:.10g}" for f in f_per_m))
        a = np.array(v).reshape(-1, 5)
        return {"mean": a[:, 0], "fund": a[:, 1], "min": a[:, 2], "max": a[:, 3], "second": a[:, 4]}


def db(x):
    return 20 * np.log10(np.maximum(np.abs(x), 1e-12))


def fit_offset(book, model):
    r = np.asarray(book) - np.asarray(model)
    ok = np.isfinite(r)
    return float(np.mean(r[ok]))


# ------------------------------------------------------------ part A ---

def part_a(data: Path, rep: Report):
    rep.h("## A. The book's analytic results against its figures")
    rep.p("Independent implementation of the book's equations (this script), against the "
          "digitised figures. Residual = equation − figure. Flagged points (≈, merged, ranges) "
          "are included; the extract's computed columns are not used.")
    rep.p()
    rep.table_head()

    # Eq. 2.14 against Fig. 2.6 (γ ≥ 1) and Fig. 2.12 (CA); eq. 2.25 against Fig. 2.12 PP.
    c = load(data, "fig-2.6")
    x, y = points(c["γ ≥ 1"])
    rep.residual("2.6", "γ ≥ 1", x, y, mtf_incoherent(x), 0.006, "eq. 2.14")
    c = load(data, "fig-2.12")
    x, y = points(c["CA"])
    rep.residual("2.12", "CA", x, y, mtf_incoherent(2 * x), 0.006, "eq. 2.14")
    x, y = points(c["PP"])
    pp = mtf_incoherent(2 * x) - mtf_incoherent(4 * x)
    rep.residual("2.12", "PP", x, y, pp, 0.006, "eq. 2.25, MTF(ν) − MTF(2ν)")

    # Eq. 2.47 against Fig. 2.16 (spot amplitude), u in λ/NA.
    c = load(data, "fig-2.16")
    for curve, sigma in (("B σ=1.5", 1.5), ("C σ=8", 8.0), ("A σ=0", 0.0)):
        x, y = points(c[curve])
        a = spot_amplitude(x, sigma) / spot_amplitude([0.0], sigma)[0]
        rep.residual("2.16", curve, x, y, a, 0.01, "eqs. 2.32, 2.47")
        xs, ys = points(c[curve], keep_flagged=False)
        scales = np.linspace(0.8, 1.1, 301)
        costs = [np.mean((spot_amplitude(xs * k, sigma) / spot_amplitude([0.0], sigma)[0] - ys) ** 2)
                 for k in scales]
        k = scales[int(np.argmin(costs))]
        a = spot_amplitude(xs * k, sigma) / spot_amplitude([0.0], sigma)[0]
        rep.residual("2.16", curve, xs, ys, a, 0.01,
                     f"eqs. 2.32, 2.47, unflagged points, u scaled ×{k:.3f} (fitted)")

    # Eqs. 2.51–2.53 against Fig. 2.20.
    c = load(data, "fig-2.20")
    for curve, beta_p, gamma_q in (("ψ₁₀ S=1/6", 0.5, 1 / 3), ("ψ₁₀ S=1/3", 1.0, 1 / 3)):
        x, y = points(c[curve])
        phi = x * np.pi
        closed = np.mod(psi10_closed(phi, beta_p * gamma_q), 2 * np.pi) / np.pi
        orders = psi10_orders(phi, beta_p, gamma_q) / np.pi
        rep.residual("2.20", curve, x, y, closed, 0.008, "eq. 2.53 (closed form)")
        rep.residual("2.20", curve, x, y, orders, 0.008, "eqs. 2.51, 2.52 (R₀₁, R₀₀)")

    # Eqs. 2.21/2.42/2.47 (CA transfer, Gaussian pupil) against Figs. 2.22, 2.23.
    unit = BOOK_WAVELENGTH / 0.40 * 1e3  # mm⁻¹ -> ν in NA/λ
    sigmas = {"A": 0.25, "B": 1.0, "C": 2.0}
    c = load(data, "fig-2.22-b")
    book, model, xs, names = [], [], [], []
    for curve, sigma in sigmas.items():
        x, y = points(c[curve])
        ref = abs(overlap(200 * unit, sigma))
        m = db([abs(overlap(f * unit, sigma)) / ref for f in x])
        book.append(y), model.append(m), xs.append(x), names.append(curve)
    offset = fit_offset(np.concatenate(book), np.concatenate(model))
    for curve, x, y, m in zip(names, xs, book, model):
        rep.residual("2.22b", f"{curve} σ={sigmas[curve]}", x, y, m + offset, 0.3,
                     f"eq. 2.42/2.47, own 200 mm⁻¹ (+{offset:.2f} dB common)", "NA 0.40, λ 633 nm")
    c = load(data, "fig-2.22-a")
    book, model, xs, names = [], [], [], []
    for curve, sigma in sigmas.items():
        x, y = points(c[curve])
        m = db([abs(overlap(f * unit, sigma)) / total_laser_power(sigma) for f in x])
        book.append(y), model.append(m), xs.append(x), names.append(curve)
    offset = fit_offset(np.concatenate(book), np.concatenate(model))
    for curve, x, y, m in zip(names, xs, book, model):
        rep.residual("2.22a", f"{curve} σ={sigmas[curve]}", x, y, m + offset, 0.3,
                     f"eq. 2.42/2.47 ÷ total power π/σ ({offset:+.2f} dB common)",
                     "NA 0.40, λ 633 nm")
    fig223(data, rep, theory=True)

    # The extract's curve labels of Fig. 2.23 against every other assignment.
    c = load(data, "fig-2.23")
    cases = {"A": (1.5, 0.40), "B": (0.5, 0.40), "C": (1.5, 0.45), "D": (0.5, 0.45)}
    pts = {k: points(c[k]) for k in cases}
    theo = {(k, q): db([abs(overlap(f * BOOK_WAVELENGTH / cases[q][1] * 1e3, cases[q][0])) /
                        total_laser_power(cases[q][0]) for f in pts[k][0] * 1e6 / 8.6 / 1e3])
            for k in cases for q in cases}
    import itertools
    scores = []
    for perm in itertools.permutations(cases):
        bk = np.concatenate([pts[k][1] for k in cases])
        md = np.concatenate([theo[(k, q)] for k, q in zip(cases, perm)])
        scores.append((float(np.sqrt(np.mean((md + np.mean(bk - md) - bk) ** 2))), "".join(perm)))
    scores.sort()
    rep.p()
    rep.p(f"Fig. 2.23 labels: of the 24 assignments of the four curves, the extract's (ABCD) gives "
          f"{dict((p, r) for r, p in scores)['ABCD']:.2f} dB rms; best {scores[0][1]} "
          f"{scores[0][0]:.2f}, next {scores[1][1]} {scores[1][0]:.2f} dB.")
    rep.p()
    rep.table_head()

    # Aberrations, eq. 2.48, against Figs. 2.24–2.29; 0 dB at A's 200 mm⁻¹, one common offset.
    aberration_figures(data, rep)

    # Eq. 3.20 against Figs. 3.21 (b) → 3.22.
    eq320(data, rep)

    # Scalar numbers: eqs. 2.56, 2.60, 2.61 and the captions' RMS OPD.
    rep.h("### A2. Eqs. 2.56, 2.60, 2.61 and the captions' RMS OPD")
    dz = 2 * 0.25 * BOOK_WAVELENGTH / 0.40 ** 2
    rep.p(f"- Eq. 2.56: Δz at W₂₀ = 0.25 is {dz * 1e6:.3f} µm (text: ≈2 µm).")
    for label, n, lam, na, book_value in (("LaserVision", 1.50, 0.63e-6, 0.40, 0.18),
                                          ("Compact Disc", 1.56, 0.78e-6, 0.45, 0.24),
                                          ("Data Disc", 1.51, 0.78e-6, 0.55, 0.54)):
        w40 = (n * n - 1) / (8 * n ** 3) * 0.1e-3 * na ** 4 / lam
        rep.p(f"- Eq. 2.60, {label} (n {n}, λ {lam * 1e6:.2f} µm, NA {na}, Δd 0.1 mm): "
              f"W₄₀ = {w40:.3f} (book's table {book_value}); RMS at best focus "
              f"{w40 / (6 * math.sqrt(5)):.4f} λ.")
    w31 = (1.5 ** 2 - 1) / (2 * 1.5 ** 3) * 1.2e-3 * 0.40 ** 3 * math.radians(0.5) / BOOK_WAVELENGTH
    rep.p(f"- Eq. 2.61: W₃₁ for 0.5° tilt, d 1.2 mm, n 1.5, NA 0.40: {w31:.3f} (text: 0.2).")
    for label, fn, book_value in (
            ("W₂₀ = 0.25", lambda x, y: 0.25 * (x * x + y * y), None),
            ("W₂₀ = 0.25 (no defocus removed)", None, 0.07),
            ("W₄₀ = 1.0, best focus", lambda x, y: (x * x + y * y) ** 2, 0.07),
            ("W₃₁ = 0.63", lambda x, y: 0.63 * (x * x + y * y) * x, 0.07),
            ("W₂₂ = 0.35, best focus", lambda x, y: 0.35 * x * x, 0.07)):
        if fn is None:
            g = np.linspace(-1, 1, 400)
            X, Y = np.meshgrid(g, g)
            m = X ** 2 + Y ** 2 <= 1
            w = 0.25 * (X[m] ** 2 + Y[m] ** 2)
            rms = float(np.std(w))
        else:
            rms = zernike_rms(fn)
        rep.p(f"- RMS OPD, {label}: {rms:.4f} λ" + (f" (caption {book_value} λ)" if book_value else ""))


def fig223(data, rep, theory=True, probe=None):
    c = load(data, "fig-2.23")
    cases = {"A": (1.5, 0.40), "B": (0.5, 0.40), "C": (1.5, 0.45), "D": (0.5, 0.45)}
    speed = 8.6  # m/s, the extract's reading of the mm⁻¹ scale
    book, model, xs, names = [], [], [], []
    if theory:
        ref = abs(overlap(200 * BOOK_WAVELENGTH / 0.45 * 1e3, 1.5)) / total_laser_power(1.5)
    else:
        ref = abs(probe.transfer(0.45, math.exp(-1.5), [200e3])[0]) * (1 - math.exp(-1.5))
    for curve, (sigma, na) in cases.items():
        x, y = points(c[curve])
        f_mm = x * 1e6 / speed / 1e3
        if theory:
            m = db([abs(overlap(f * BOOK_WAVELENGTH / na * 1e3, sigma)) /
                    total_laser_power(sigma) / ref for f in f_mm])
        else:
            h = probe.transfer(na, math.exp(-sigma), f_mm * 1e3)
            m = db(np.abs(h) * (1 - math.exp(-sigma)) / ref)
        book.append(y), model.append(m), xs.append(x), names.append(curve)
    offset = fit_offset(np.concatenate(book), np.concatenate(model))
    label = "eq. 2.42/2.47 ÷ π/σ" if theory else "model linear H × (1 − e^−σ)"
    for curve, x, y, m in zip(names, xs, book, model):
        sigma, na = cases[curve]
        rep.residual("2.23", f"{curve} σ={sigma} NA {na}", x, y, m + offset, 0.3,
                     f"{label}, re C at 200 mm⁻¹ ({offset:+.2f} dB common)",
                     "x: mm⁻¹ = MHz/8.6 m s⁻¹; end labels")


ABERRATIONS = {
    "fig-2.24": {"A": {}, "B": {"w20": 0.25}, "C": {"w20": 0.50}, "D": {"w20": 0.75}},
    "fig-2.26": {"A": {}, "B": {"w40": 1.0, "w20": -1.0}, "C": {"w40": 2.0, "w20": -2.0}},
    "fig-2.27": {"A": {}, "B": {"w31": 0.63}, "C": {"w31": 1.26, "phi1": math.pi / 2},
                 "D": {"w31": 1.26}},
    # B best focus, C line ⊥ track in focus, D line ∥ track in focus (W₂₂ along the track).
    "fig-2.28": {"A": {}, "B": {"w22": 0.35, "w20": -0.175}, "C": {"w22": 0.35, "w20": -0.35},
                 "D": {"w22": 0.35}},
    # p. 46 budget, orientations and signs presumed: W₄₀ 0.30 + 0.24, W₃₁ 0.20 along the
    # track, W₂₂ 0.05 + 0.15 at 45°, balanced by defocus −W₄₀ − W₂₂/2.
    "fig-2.29": {"A": {}, "B": {"w40": 0.54, "w31": 0.20, "w22": 0.20, "phi2": math.pi / 4,
                                "w20": -0.54 - 0.10},
                 "C": {"w40": 0.54, "w31": 0.20, "w22": 0.20, "phi2": math.pi / 4,
                       "w20": -0.54 - 0.10 + 0.25}},
}
PRESUMED = {"fig-2.24": "σ = 1.5", "fig-2.26": "σ = 1.5", "fig-2.27": "σ = 1.5",
            "fig-2.28": "σ = 1.5; B/C upper/lower by computation",
            "fig-2.29": "σ = 1.5; budget signs and orientations"}


def aberration_figures(data, rep):
    unit = BOOK_WAVELENGTH / 0.40 * 1e3
    for name, cases in ABERRATIONS.items():
        c = load(data, name)
        ref = abs(overlap(200 * unit, 1.5))
        book, model, xs, names = [], [], [], []
        for curve, ab in cases.items():
            key = curve if curve in c else next(k for k in c if k.startswith(curve))
            x, y = points(c[key])
            m = db([abs(overlap(f * unit, 1.5, ab or None)) / ref for f in x])
            book.append(y), model.append(m), xs.append(x), names.append(curve)
        offset = fit_offset(np.concatenate(book), np.concatenate(model))
        for curve, x, y, m in zip(names, xs, book, model):
            rep.residual(name[4:], f"{curve} {json.dumps(cases[curve]) if cases[curve] else '(none)'}",
                         x, y, m + offset, 0.4 if name == "fig-2.24" else 0.3,
                         f"eq. 2.48 ({offset:+.2f} dB common)", PRESUMED[name])


def eq320(data, rep):
    """Eq. 3.20 with Fig. 3.21 (b)'s orders against Fig. 3.22 (W 600, D 130 nm)."""
    orders = load(data, "fig-3.21-b")
    signals = load(data, "fig-3.22")
    shift = 820e-9 / (0.52 * 1600e-9)
    lens = 2 * math.acos(shift / 2) - (shift / 2) * math.sqrt(4 - shift * shift)
    # A radial first order overlaps the zeroth order wholly inside one detector half.
    s2 = lens
    s1 = math.pi / 2 - s2
    plane = 0.36
    rep.h("### A3. Eq. 3.20 with Fig. 3.21 (b)'s orders against Fig. 3.22")
    rep.p(f"Pupil shift of the first orders λ/(NA·Q) = {shift:.4f}; S_II = {s2:.4f}, "
          f"S_I = π/2 − S_II = {s1:.4f} per half (uniform pupil); plane-interface reflection 0.36. "
          "A₀ is not given by Fig. 3.21, so it is solved from Fig. 3.22's CA and the PP "
          "predicted from it; second orders, which the book adds, are left out.")
    rep.p()
    rep.p("| Polarisation | θ | I₁ (%) | ψ (°) | CA (fig) | A₀² solved | PP predicted | PP (fig) |")
    rep.p("|---|---|---|---|---|---|---|---|")
    for pol in ("⊥", "∥"):
        ti, i1 = points(orders[f"I₁{pol}"])
        tp, psi = points(orders[f"ψ{pol}"])
        tc, ca = points(signals[f"CA{pol}"])
        tq, pp = points(signals[f"PP{pol}"])
        for theta in (10, 22, 30, 40, 50):
            if theta < max(ti.min(), tc.min()) or theta > min(ti.max(), tc.max(), tq.max()):
                continue
            a1 = math.sqrt(np.interp(theta, ti, i1) / 100)
            ps = math.radians(np.interp(theta, tp, psi))
            ca_t = np.interp(theta, tc, ca)
            # 2(S_I + S_II)A0² + 4 S_II A1 cosψ A0 + 2 S_II A1² − π·R·CA = 0
            qa, qb, qc = 2 * (s1 + s2), 4 * s2 * a1 * math.cos(ps), 2 * s2 * a1 * a1 - math.pi * plane * ca_t
            disc = qb * qb - 4 * qa * qc
            if disc < 0:
                continue
            a0 = (-qb + math.sqrt(disc)) / (2 * qa)
            pp_pred = 4 * s2 * a0 * a1 * math.sin(ps) / (math.pi * plane)
            rep.p(f"| {pol} | {theta} | {a1 * a1 * 100:.2f} | {math.degrees(ps):.1f} | {ca_t:.3f} | "
                  f"{a0 * a0:.3f} | {pp_pred:.3f} | {np.interp(theta, tq, pp):.3f} |")


# ------------------------------------------------------------ part B ---

def part_b(data: Path, rep: Report):
    probe = Probe()
    rep.h("## B. ld-creator's readout at the figures' parameters")
    # The probe's own quadrature against the model's PhasePitPeriodicResponse.
    pit = (0.6e-6, 103.74e-9, math.pi)
    a = probe.ask(f"check 0.4 0.23 {pit[0]} {pit[1]} {pit[2]} 400e3 802e3")
    b = probe.ask(f"train 0.4 0.23 {pit[0]} {pit[1]} {pit[2]} 0 0 0 0.5 1 0 400e3 802e3")
    rep.p(f"Probe check: the probe's pit-train quadrature against the model's "
          f"PhasePitPeriodicResponse at 50 % duty, max difference "
          f"{max(abs(x - y) for x, y in zip(a, b)):.1e}.")

    # Wavefront terms the model produces for a focus error and a tilt.
    rep.h("### B1. The model's aberration terms against eqs. 2.56 and 2.61")
    na = 0.40
    edge = probe.wavefront(na, 1.0, 0.0, focus=1e-6) - probe.wavefront(na, 0.0, 0.0, focus=1e-6)
    w20_per_um = abs(edge) / BOOK_WAVELENGTH
    rep.p(f"- Model defocus: |W(1)| per µm of focus error (in the substrate, n = {MODEL_INDEX}) = "
          f"{w20_per_um:.4f} λ; eq. 2.56 (no index, so the book's Δz is the equivalent "
          f"displacement in air) gives {0.40 ** 2 / (2 * BOOK_WAVELENGTH) * 1e-6:.4f} λ per µm; "
          f"ratio {0.40 ** 2 / (2 * BOOK_WAVELENGTH) * 1e-6 / w20_per_um:.3f} (≈ n).")
    tilt = math.radians(0.5)
    g = np.linspace(-1, 1, 41)
    samples = [(x, y, probe.wavefront(na, x, y, ttilt=tilt)) for x in g for y in g if x * x + y * y <= 1]
    X = np.array([s[0] for s in samples])
    Y = np.array([s[1] for s in samples])
    W = np.array([s[2] for s in samples]) / BOOK_WAVELENGTH
    r2 = X * X + Y * Y
    basis = np.stack([np.ones_like(X), X, Y, r2, r2 * X, X * X, r2 * r2, r2 * r2 * X], axis=1)
    coef, *_ = np.linalg.lstsq(basis, W, rcond=None)
    coef3, *_ = np.linalg.lstsq(basis[:, :7], W, rcond=None)
    w31_model = coef3[4]
    w31_book = (MODEL_INDEX ** 2 - 1) / (2 * MODEL_INDEX ** 3) * 1.225e-3 * na ** 3 * tilt / BOOK_WAVELENGTH
    rep.p(f"- Model tangential tilt 0.5°: W₃₁ = {w31_model:.4f} λ (fit to r³cos φ); eq. 2.61 with the "
          f"model's n {MODEL_INDEX} and d 1.225 mm gives {w31_book:.4f} λ "
          f"(with the book's n 1.5, d 1.2 mm: 0.196). Other terms: W₂₂ {coef[5]:+.4f}, "
          f"W₂₀ {coef[3]:+.4f}, W₄₀ {coef[6]:+.4f} λ. With a fifth-order coma term r⁵cos φ in the "
          f"fit: W₃₁ {coef[4]:+.4f}, W₅₁ {coef[7]:+.4f} λ.")
    w31_per_rad = w31_model / tilt

    rep.h("### B2. Frequency response (linear model)")
    rep.table_head()
    fig223(data, rep, theory=False, probe=probe)
    unit_na = 0.40
    for name, curves in (("fig-2.22-b", {"A": 0.25, "B": 1.0, "C": 2.0}),):
        c = load(data, name)
        book, model, xs, names = [], [], [], []
        for curve, sigma in curves.items():
            x, y = points(c[curve])
            h = probe.transfer(unit_na, math.exp(-sigma), np.append(x, 200) * 1e3)
            m = db(np.abs(h[:-1]) / abs(h[-1]))
            book.append(y), model.append(m), xs.append(x), names.append(curve)
        offset = fit_offset(np.concatenate(book), np.concatenate(model))
        for curve, x, y, m in zip(names, xs, book, model):
            rep.residual("2.22b", f"{curve} σ={curves[curve]}", x, y, m + offset, 0.3,
                         f"model linear H, own 200 mm⁻¹ ({offset:+.2f} dB common)", "NA 0.40")
    # Defocus and coma, where the model can represent the book's aberration.
    for name, cases, convert in (
            ("fig-2.24", {"A": 0.0, "B": 0.25, "C": 0.50, "D": 0.75}, "focus"),
            ("fig-2.27", {"A": 0.0, "B": 0.63, "C": 1.26, "D": 1.26}, "tilt")):
        c = load(data, name)
        ref = abs(probe.transfer(0.40, math.exp(-1.5), [200e3])[0])
        for variant in (("equal W", "air Δz") if convert == "focus" else ("equal W",)):
            book, model, xs, names = [], [], [], []
            for curve, w in cases.items():
                key = curve if curve in c else next(k for k in c if k.startswith(curve))
                x, y = points(c[key])
                kwargs = {}
                if convert == "focus" and w:
                    dz_air = 2 * w * BOOK_WAVELENGTH / 0.40 ** 2
                    kwargs["focus"] = dz_air * (MODEL_INDEX if variant == "equal W" else 1.0)
                elif convert == "tilt" and w:
                    angle = w / w31_per_rad
                    kwargs["rtilt" if curve == "C" else "ttilt"] = angle
                h = probe.transfer(0.40, math.exp(-1.5), x * 1e3, **kwargs)
                book.append(y), model.append(db(np.abs(h) / ref)), xs.append(x), names.append(curve)
            offset = fit_offset(np.concatenate(book), np.concatenate(model))
            for curve, x, y, m in zip(names, xs, book, model):
                what = (f"focus = 2W₂₀λ/NA² × {'n' if variant == 'equal W' else '1'}"
                        if convert == "focus" else "tilt for the caption's W₃₁")
                rep.residual(name[4:], f"{curve} W={cases[curve]}", x, y, m + offset,
                             0.4 if convert == "focus" else 0.3,
                             f"model, {what} ({offset:+.2f} dB common)", "σ = 1.5")
    rep.p()
    rep.p("Figs. 2.26 (spherical aberration), 2.28 (astigmatism) and 2.29 (mixture) need W₄₀ "
          "and W₂₂, which the model does not carry (it has focus error and disc tilt only); "
          "only their curve A, the unaberrated case, is the model's, and it equals Fig. 2.24 A.")

    # Phase-pit fundamental against frequency, Fig. 2.23 A, presumed pits.
    rep.h("### B3. Phase-pit fundamental against frequency (presumed pits)")
    rep.p("The unaberrated curve of Figs. 2.22 (b) and 2.24 against the linear model and the "
          "phase-pit model's fundamental of a 50 % train, λ/(4n) deep, 45° walls; each "
          "normalised to its own 200 mm⁻¹ with one fitted offset.")
    rep.p()
    rep.table_head()
    for name, curve, sigma in (("fig-2.24", "A", 1.5), ("fig-2.22-b", "B", 1.0)):
        c = load(data, name)
        x, y = points(c[curve])
        h = probe.transfer(0.40, math.exp(-sigma), np.append(x, 200) * 1e3)
        m = db(np.abs(h[:-1]) / abs(h[-1]))
        rep.residual(name[4:], f"{curve} σ={sigma}, linear", x, y, m + fit_offset(y, m), 0.3,
                     "model linear H (own offset)", "")
        for width in (0.3e-6, 0.4e-6, 0.5e-6, 0.6e-6, 0.8e-6):
            t = probe.train(0.40, math.exp(-sigma), width, 103.74e-9, math.pi, np.append(x, 200) * 1e3)
            m = db(t["fund"][:-1] / t["fund"][-1])
            rep.residual(name[4:], f"{curve} σ={sigma}, phase pits {width * 1e6:.1f} µm", x, y,
                         m + fit_offset(y, m), 0.3, "model phase-pit fundamental (own offset)",
                         "pit geometry")
    rep.p()
    rep.table_head()
    c = load(data, "fig-2.23")
    x, y = points(c["A"])
    f_m = x * 1e6 / 8.6
    for width in (0.4e-6, 0.6e-6, 0.8e-6):
        t = probe.train(0.40, math.exp(-1.5), width, 103.74e-9, math.pi, np.append(f_m, 200e3))
        ref = abs(probe.transfer(0.45, math.exp(-1.5), [200e3])[0]) * (1 - math.exp(-1.5))
        h_a = probe.transfer(0.40, math.exp(-1.5), [200e3])[0]
        m = db(t["fund"][:-1] / t["fund"][-1] * abs(h_a) * (1 - math.exp(-1.5)) / ref)
        offset = fit_offset(y, m)
        rep.residual("2.23", f"A, phase pits {width * 1e6:.1f} µm", x, y, m + offset, 0.3,
                     f"model phase-pit fundamental ({offset:+.2f} dB own)",
                     "pits: λ/(4n), 45° walls, 50 % duty")

    crosstalk(data, rep, probe, w31_per_rad)
    dc_tracking(data, rep, probe)
    fig328(data, rep, probe)


def crosstalk(data, rep, probe, w31_per_rad):
    rep.h("### B4. Cross-talk (Figs. 2.32 (a), 2.34), presumed pits")
    rep.p("Each track read alone at its offset (the bilinear term between tracks of different "
          "frequency is left out). Pits presumed 0.6 µm, λ/(4n), 45° walls, 50 % duty. The "
          "book's spot carries Fig. 2.29's aberrations, of which the model has only the coma "
          "(W₃₁ = 0.2, as a radial tilt) and the defocus (W₂₀ = 1/8).")
    rep.p()
    pitch = 1.67e-6
    f1, f2 = 800e3, 920e3
    focus = 2 * 0.125 * BOOK_WAVELENGTH / 0.40 ** 2 * MODEL_INDEX
    c = load(data, "fig-2.32")
    xa, ya = points(c["(a) ν₁"])
    xb, yb = points(c["(a) ν₂"])
    rep.p("| Radial tilt for W₃₁ = 0.2 | ν₁ peak (dB) | Cross-talk at v₀ = 0.2 µm (dB) | Book (a) |")
    rep.p("|---|---|---|---|")
    results = {}
    for sign, label in ((0, "none"), (1, "positive"), (-1, "negative")):
        rtilt = sign * 0.2 / abs(w31_per_rad)
        v0 = np.linspace(-0.8, 1.9, 55) * 1e-6
        s1 = [probe.train(0.40, math.exp(-1.5), 0.6e-6, 103.74e-9, math.pi, [f1], offsets=(-v,),
                          focus=focus, rtilt=rtilt)["fund"][0] for v in v0]
        s2 = [probe.train(0.40, math.exp(-1.5), 0.6e-6, 103.74e-9, math.pi, [f2], offsets=(pitch - v,),
                          focus=focus, rtilt=rtilt)["fund"][0] for v in v0]
        s1, s2 = db(np.array(s1)), db(np.array(s2))
        x02 = 0.2e-6
        ct = np.interp(x02, v0, s2) - np.interp(x02, v0, s1)
        results[label] = (v0, s1, s2)
        rep.p(f"| {label} | {s1.max():.1f} | {ct:.1f} | ≈ −29 (±1) |")
    rep.p()
    rep.table_head()
    worst = max(("positive", "negative"),
                key=lambda k: np.interp(0.2e-6, results[k][0], results[k][2] - results[k][1]))
    v0, s1, s2 = results[worst]
    off1 = np.max(ya) - np.max(s1)
    rep.residual("2.32a", "ν₁ (shape, own peak)", xa, ya, np.interp(xa * 1e-6, v0, s1) + off1, 0.5,
                 f"model, {worst} tilt (the worse side)", "pits, five tracks")
    keep = yb > -30
    rep.residual("2.32a", "ν₂ main lobe (same offset as ν₁)", xb[keep], yb[keep],
                 np.interp(xb[keep] * 1e-6, v0, s2) + off1, 0.5,
                 f"model, {worst} tilt (the worse side)", "pits, five tracks")

    c = load(data, "fig-2.34")
    rep.p()
    rep.p("Fig. 2.34: 1° radial disc tilt of either sign, and none (presumed), "
          "ν₁ 6.9 and ν₂ 7.9 MHz at each speed (presumed from p. 49), v₀ = 0.2 µm (presumed).")
    rep.p()
    rep.table_head()
    for curve, speed in (("8.6 m/s", 8.6), ("9.5 m/s", 9.5)):
        x, y = points(c[curve])
        ff1, ff2 = 6.9e6 / speed, 7.9e6 / speed
        for sign in (1.0, -1.0, 0.0):
            m = []
            for q in x * 1e-6:
                a = probe.train(0.40, math.exp(-1.5), 0.6e-6, 103.74e-9, math.pi, [ff1],
                                offsets=(-0.2e-6,), rtilt=sign * math.radians(1.0))["fund"][0]
                b = probe.train(0.40, math.exp(-1.5), 0.6e-6, 103.74e-9, math.pi, [ff2],
                                offsets=(q - 0.2e-6,), rtilt=sign * math.radians(1.0))["fund"][0]
                m.append(db(b) - db(a))
            rep.residual("2.34", curve, x, y, np.array(m), 0.4,
                         f"model cross-talk ν₂/ν₁, radial tilt {sign:+.0f}°",
                         "pits, ν₁/ν₂, v₀, tilt direction")


def dc_tracking(data, rep, probe):
    rep.h("### B5. DC variation across the tracks (Fig. 2.30), presumed pits")
    c = load(data, "fig-2.30")
    x, y = points(c["ΔDC"])
    rep.table_head()
    for width, duty, freq in ((0.6e-6, 0.5, 800e3), (0.6e-6, 0.5, 400e3), (0.4e-6, 0.5, 800e3)):
        m = []
        for q in x * 1e-6:
            offs = [k * q for k in range(-3, 4)]
            on = probe.train(0.40, math.exp(-1.5), width, 103.74e-9, math.pi, [freq], offsets=offs,
                             duty=duty)["mean"][0]
            off = probe.train(0.40, math.exp(-1.5), width, 103.74e-9, math.pi, [freq],
                              offsets=[o + q / 2 for o in offs], duty=duty)["mean"][0]
            m.append(abs(off - on))
        rep.residual("2.30", f"ΔDC, {width * 1e6:.1f} µm pits at {freq / 1e3:.0f} mm⁻¹", x, y,
                     np.array(m), 0.004, "model mean, on track − between tracks",
                     "pit geometry and frequency")


DEPTHS_NM = np.arange(100.0, 140.01, 2.5)


def fig328(data, rep, probe):
    rep.h("### B6. LaserVision pit modulation against depth (Fig. 3.28, vector theory)")
    rep.p("The model is scalar, so its one curve per pit is compared with both polarisations; "
          "the difference is the vector effect the scalar model leaves out (plan Task 2.5). "
          "NA 0.45, n 1.5, λ 633 nm, Q 1.67 µm (seven tracks in phase), 45° walls, DC 60 %, "
          "pupil filling presumed uniform (the book's groove case) and, as a variant, rim 0.23. "
          "The model's pit is a rectangle with walls (separable), so the book's semicircular "
          "ends are represented by a pit length; and where W is measured is not stated. "
          "Variants: W at half depth, length L + W; W at the top (half-depth width W − D), "
          "length L + W − D; W at half depth, area-equivalent length L + πW/4.")
    rep.p()
    rep.table_head()
    panels = {"top-left": ("E ∥", 525), "top-right": ("H ⊥", 525),
              "bottom-left": ("E ∥", 625), "bottom-right": ("H ⊥", 625)}
    tracks = [k * 1.67e-6 for k in range(-3, 4)]
    cache = {}
    for panel, (pol, w_nm) in panels.items():
        c = load(data, f"fig-3.28-{panel}")
        for length in (610, 410, 210, 10):
            x, y = points(c[f"L={length}"])
            period = (length + w_nm) / 0.6 * 1e-9
            for variant in ("half-depth W, L+W", "top W", "area-equivalent"):
                for rim in (1.0, 0.23):
                    key = (w_nm, length, variant, rim)
                    if key not in cache:
                        values = []
                        for d_nm in DEPTHS_NM:
                            d = d_nm * 1e-9
                            if variant == "half-depth W, L+W":
                                width, run_len = w_nm * 1e-9, (length + w_nm) * 1e-9
                            elif variant == "top W":
                                width, run_len = (w_nm - d_nm) * 1e-9, (length + w_nm - d_nm) * 1e-9
                            else:
                                width, run_len = w_nm * 1e-9, (length + math.pi * w_nm / 4) * 1e-9
                            phase = 4 * math.pi * 1.5 * d / BOOK_WAVELENGTH
                            t = probe.train(0.45, rim, width, d * 1.0, phase, [1 / period],
                                            offsets=tracks, duty=run_len / period)
                            values.append((t["max"][0] - t["min"][0]) / (t["max"][0] + t["min"][0]))
                        cache[key] = np.array(values)
                    if rim == 0.23 and variant != "half-depth W, L+W":
                        continue
                    rep.residual("3.28", f"{pol} W {w_nm} L {length}", x, y,
                                 np.interp(x, DEPTHS_NM, cache[key]), 0.006,
                                 f"model scalar, {variant}, rim {rim:g}",
                                 "pit ends, where W is measured, pupil filling")


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("data", type=Path, help="directory written by bouwhuis_tables.py")
    parser.add_argument("--part", choices=("a", "b", "both"), default="both")
    args = parser.parse_args(argv)
    rep = Report()
    rep.p("# Readout against Bouwhuis et al. (1985)")
    rep.p()
    rep.p("Residual = computed − figure, in the figure's units (dB, λ, π rad, …). "
          "\"Within error\" = fraction of points within the figure's reading error.")
    if args.part in ("a", "both"):
        part_a(args.data, rep)
    if args.part in ("b", "both"):
        part_b(args.data, rep)
    out = args.data / "comparison"
    out.mkdir(exist_ok=True)
    (out / f"report-{args.part}.md").write_text("\n".join(rep.lines) + "\n", encoding="utf-8")
    with open(out / f"residuals-{args.part}.csv", "w", newline="", encoding="utf-8") as handle:
        writer = csv.DictWriter(handle, fieldnames=list(rep.rows[0]))
        writer.writeheader()
        writer.writerows(rep.rows)
    print("\n".join(rep.lines))
    return 0


if __name__ == "__main__":
    sys.exit(main())
