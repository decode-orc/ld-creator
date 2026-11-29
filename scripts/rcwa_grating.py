# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Rigorous coupled-wave bound on the scalar phase-pit readout (validation plan Task 2.5).

An independent rigorous coupled-wave analysis (RCWA, Fourier modal method) of
a 1-D lamellar grating, written from Moharam, Grann, Pommet & Gaylord,
"Formulation for stable and efficient implementation of the rigorous
coupled-wave analysis of binary gratings", JOSA A 12, 1068 (1995): one
grating layer between two half-spaces, solved as one linear system in which
every layer exponential is a decaying one, so it is stable at any depth.
TE uses the 1995 eigenproblem; TM uses the inverse-rule factorisation of
Lalanne & Morris, JOSA A 13, 779 (1996) and Li, JOSA A 13, 1870 (1996)
(``[[1/ε]]⁻¹(Kx[[ε]]⁻¹Kx − I)``), without which a metal grating in TM does not
converge.

Then:

1. **Benchmark.** The metallic lamellar grating that Lalanne & Morris and Li
   used (period 1 µm, depth 1 µm, ridge 0.5 µm, ε = (0.22 + 6.71i)², λ = 1 µm,
   30° in air, TM), whose zeroth reflected order D. Song and Y. Y. Lu, "High
   order finite difference modal method for diffraction gratings" (author's
   version, City University of Hong Kong), Tables 1 and 2, give as 0.848484
   (lossy, "exact ... to the first 6 digits", from Song, Yuan & Lu, JOSA A 28,
   613 (2011)) and 0.89297 (lossless, ε = −6.71²), with their own FMM column
   at each truncation.
2. **Self-tests.** A flat mirror against Fresnel, energy conservation on the
   lossless benchmark, truncation convergence, and the scalar limit of a wide
   grating.
3. **Order amplitudes**, rigorous against the scalar thin mask that the S11
   phase-pit model assumes (unit reflectance, floor e^{±iφ}, φ = 4πnd/λ), for
   the cross-track grating of tracks (period 1.67 µm, pit width w) and the
   along-track grating (periods 1.1–2.0 µm, 50 % duty), read through the
   substrate (n = 1.525) onto aluminium, at 632.8 and 780 nm, TE and TM, at
   normal incidence and at the pupil-edge angle. Rigorous amplitudes are
   referred to the land plane and divided by the flat Al mirror's reflection
   at that plane, so land reads 1 as in S11.
4. **Read signal.** The along-track pit train with aligned neighbours (the
   2-D array of period Λ × 1.67 µm, pits Λ/2 × w) read by the IEC §11 optics
   (NA 0.40, rim 0.23) by the pupil-overlap sum over orders (Braat, Dirksen
   & Janssen §6.2), with normal-incidence orders, the same way for scalar and
   rigorous orders. The 2-D orders are built separably from the two 1-D
   gratings, ``r_mk = δ_m0δ_k0 + (r^a_m − δ_m0)(r^c_k − δ_k0)/c``, which is
   exact for the scalar mask (``c·A_m·Q_k``); the polarisation along the
   track is TM for the along-track grating and TE for the cross-track one,
   and the other way round across. Reported: rigorous/scalar fundamental
   (dB) and the change in the slope of the mean against pit frequency (%),
   per pit width, with the plan's 1 dB and 20 % thresholds flagged.

Geometry: read through the substrate, a pressed pit is a bump of metal
towards the reader (``--profile bump``, default); ``--profile groove`` reads
it as a groove in the metal instead. Aluminium: Rakić, Appl. Opt. 34, 4755
(1995), with McPeak et al., ACS Photonics 2, 326 (2015) as a second film
(both as tabulated in the refractiveindex.info database). numpy and scipy
only; nothing from ld-creator.

    nix develop "git+file://$PWD" --command python3 -E -B scripts/rcwa_grating.py \
        [--profile bump|groove] [--orders M] [--out build/rcwa_grating/report.md]
"""

from __future__ import annotations

import argparse
import cmath
import math
import os
import sys
from pathlib import Path

# The matrices are small (a few hundred rows): threaded BLAS only contends.
for _var in ("OPENBLAS_NUM_THREADS", "OMP_NUM_THREADS", "MKL_NUM_THREADS"):
    os.environ.setdefault(_var, "1")

import numpy as np  # noqa: E402
import scipy.linalg as sla  # noqa: E402

# ---------------------------------------------------------------------------
# Constants

NA = 0.40  # IEC 60857 §11.1.2 reference objective
RIM = 0.23  # §11.1.3 rim-to-centre intensity
BETA = -math.log(RIM)  # pupil amplitude exp(−β ρ²/2)
N_SUB = 1.525  # IEC 60857 §5.1 substrate index (S9.substrate_index)
TRACK_PITCH_UM = 1.67  # cross-track grating period (Bouwhuis Fig. 3.28's Q)
WAVELENGTHS_NM = (632.8, 780.0)  # §11.1.1 reference; laser-diode players
WIDTHS_UM = (0.4, 0.5, 0.6, 0.8)  # S9.pit_width range in the sources
DEPTHS_NM = (103.74, 120.0)  # λ/(4n) at 632.8 nm (S9.pit_depth_optimum); production 0.12 µm
CARRIER_PERIODS_UM = tuple(np.round(np.linspace(1.1, 2.0, 10), 3))
TABLE_PERIODS_UM = (1.1, 1.4, 1.7, 2.0)
REPORT_PERIOD_UM = 1.2  # 833 cycles/mm, near the 802 pits/mm HFMI train
DEFAULT_ORDERS = 100  # harmonics −M..M of the 1-D RCWA
FUNDAMENTAL_LIMIT_DB = 1.0  # plan Task 2.5 acceptance
SLOPE_LIMIT_PCT = 20.0

# Aluminium, (λ µm, n, k), the tabulated points bracketing each wavelength,
# as given by the refractiveindex.info database (CC0) for each source.
AL_TABLES = {
    # A. D. Rakić, "Algorithm for the determination of intrinsic optical
    # constants of metal films: application to aluminum", Appl. Opt. 34,
    # 4755–4767 (1995); evaporated films.
    "Rakić 1995": [(0.61993, 1.3660, 7.4052), (0.65225, 1.5724, 7.7354),
                   (0.77491, 2.6154, 8.4914), (0.79478, 2.7675, 8.3866)],
    # K. M. McPeak et al., "Plasmonic films can easily be better: rules and
    # recipes", ACS Photonics 2, 326–333 (2015); evaporated at 150 Å/s,
    # template stripped.
    "McPeak 2015": [(0.630, 1.136328574, 6.66312559), (0.635, 1.165731637, 6.710806975),
                    (0.775, 2.189915668, 7.610567038), (0.780, 2.231500036, 7.603853787)],
}

# Benchmark: Song & Lu, Tables 1 and 2 (metal grating of Lalanne & Morris
# 1996 and Li 1996). Fig. 1(a): L = 1 µm, D = L, W = L/2, ε(1) = 1.
BENCH_EPS_LOSSY = (0.22 + 6.71j) ** 2
BENCH_EPS_LOSSLESS = -(6.71 ** 2) + 0j
BENCH_R0_LOSSY = 0.848484  # "exact value (up to the first 6 digits)"
BENCH_R0_LOSSLESS = 0.89297  # "5 correct digits (0.89297)"
BENCH_FMM = {120: 0.84759, 168: 0.84783, 240: 0.84804, 312: 0.84816,
             360: 0.84821, 408: 0.84825, 456: 0.84828}  # Table 1, FMM column


def aluminium_index(wavelength_nm: float, source: str = "Rakić 1995") -> complex:
    """Complex index n + ik of Al, linear between the bracketing table points."""
    lam = wavelength_nm / 1e3
    pts = AL_TABLES[source]
    for (l0, n0, k0), (l1, n1, k1) in zip(pts, pts[1:]):
        if l0 <= lam <= l1:
            t = (lam - l0) / (l1 - l0)
            return complex(n0 + t * (n1 - n0), k0 + t * (k1 - k0))
    raise ValueError(f"{wavelength_nm} nm outside the {source} table")


# ---------------------------------------------------------------------------
# RCWA of one lamellar layer


def _kz(eps: complex, kx: np.ndarray) -> np.ndarray:
    """Normalised kz = sqrt(ε − kx²), the outgoing/decaying branch (Im ≥ 0)."""
    kz = np.sqrt(complex(eps) - kx.astype(complex) ** 2)
    flip = (kz.imag < 0) | ((kz.imag == 0) & (kz.real < 0))
    kz[flip] = -kz[flip]
    return kz


def _toeplitz(eps_in: complex, eps_out: complex, fraction: float, m: int) -> np.ndarray:
    """Toeplitz matrix [[f]] of a profile f = eps_in on |x| < fraction·Λ/2, eps_out elsewhere."""
    idx = np.arange(-2 * m, 2 * m + 1)
    coeff = (eps_in - eps_out) * fraction * np.sinc(idx * fraction).astype(complex)
    coeff[2 * m] += eps_out
    n = 2 * m + 1
    i, j = np.meshgrid(np.arange(n), np.arange(n), indexing="ij")
    return coeff[(i - j) + 2 * m]


def rcwa_lamellar(wavelength: float, period: float, depth: float, eps_cover: complex,
                  eps_sub: complex, eps_in: complex, eps_out: complex, width: float,
                  theta: float, pol: str, m: int = DEFAULT_ORDERS) -> dict:
    """Reflected orders of a lamellar layer (0 < z < depth) between cover and substrate.

    The layer holds ``eps_in`` over a width ``width`` centred on x = 0 and
    ``eps_out`` elsewhere. Incidence from the cover at ``theta`` (rad) in the
    plane of the grating vector. Fields ~ exp(i(kx x + kz z − ωt)), z into the
    grating. Returns the orders n = −m..m, the complex amplitudes R_n of E_y
    (TE) or H_y (TM) at z = 0 for a unit incident amplitude, their
    efficiencies, the normalised kx and kz of the cover, and the transmitted
    power into the substrate (zero for a metal substrate, kept for checks).
    """
    orders = np.arange(-m, m + 1)
    n_orders = orders.size
    k0 = 2 * math.pi / wavelength
    n_cover = cmath.sqrt(eps_cover).real
    kx = n_cover * math.sin(theta) + orders * wavelength / period
    kz1 = _kz(eps_cover, kx)
    kz3 = _kz(eps_sub, kx)
    kxm = np.diag(kx.astype(complex))
    eye = np.eye(n_orders, dtype=complex)
    frac = width / period
    e_mat = _toeplitz(eps_in, eps_out, frac, m)
    if pol == "TE":
        a_mat = kxm @ kxm - e_mat
        y1, y3 = np.diag(kz1), np.diag(kz3)
    elif pol == "TM":
        einv = _toeplitz(1 / eps_in, 1 / eps_out, frac, m)
        a_mat = np.linalg.solve(einv, kxm @ np.linalg.solve(e_mat, kxm) - eye)
        y1, y3 = np.diag(kz1 / eps_cover), np.diag(kz3 / eps_sub)
    else:
        raise ValueError(pol)
    q2, w = np.linalg.eig(a_mat)
    q = np.sqrt(q2)  # principal branch: Re q ≥ 0, so exp(−q k0 d) never grows
    v = w * q if pol == "TE" else einv @ (w * q)
    x = np.exp(-q * k0 * depth)
    xm = x[np.newaxis, :]
    delta = (orders == 0).astype(complex)
    top_p = y1 @ w + 1j * v
    top_m = (y1 @ w - 1j * v) * xm
    bot_p = (1j * v - y3 @ w) * xm
    bot_m = -1j * v - y3 @ w
    system = np.block([[top_p, top_m], [bot_p, bot_m]])
    rhs = np.concatenate([2 * (y1 @ delta), np.zeros(n_orders, complex)])
    sol = sla.solve(system, rhs)
    cp, cm = sol[:n_orders], sol[n_orders:]
    refl = w @ (cp + x * cm) - delta
    trans = w @ (x * cp + cm)
    eff = np.abs(refl) ** 2 * kz1.real / kz1[m].real
    if pol == "TE":
        teff = np.abs(trans) ** 2 * kz3.real / kz1[m].real
    else:
        teff = np.abs(trans) ** 2 * (kz3 / eps_sub).real / (kz1[m] / eps_cover).real
    return {"orders": orders, "R": refl, "eff": eff, "kx": kx, "kz1": kz1,
            "trans_power": float(np.sum(teff[np.isfinite(teff)]))}


def fresnel_r(eps1: complex, eps3: complex, kx: float, pol: str) -> complex:
    kz1 = _kz(eps1, np.array([kx]))[0]
    kz3 = _kz(eps3, np.array([kx]))[0]
    if pol == "TE":
        return (kz1 - kz3) / (kz1 + kz3)
    a, b = kz1 / eps1, kz3 / eps3
    return (a - b) / (a + b)


# ---------------------------------------------------------------------------
# Disc gratings


def disc_orders(wavelength_nm: float, period_um: float, width_um: float, depth_nm: float,
                pol: str, profile: str, theta: float = 0.0, al: str = "Rakić 1995",
                m: int = DEFAULT_ORDERS) -> dict:
    """Rigorous and scalar reflected orders of a pit grating read through the substrate.

    Rigorous amplitudes are referred to the land plane and divided by the
    flat Al mirror's reflection there, so land reads 1. The scalar thin mask
    is 1 on land and e^{iψ} on the pit, ψ = −φ for a bump (the pit's metal
    nearer the reader) and +φ for a groove, φ = 4π n d/λ.
    """
    lam = wavelength_nm * 1e-9
    per, w, d = period_um * 1e-6, width_um * 1e-6, depth_nm * 1e-9
    eps_c = N_SUB ** 2 + 0j
    eps_al = aluminium_index(wavelength_nm, al) ** 2
    k0 = 2 * math.pi / lam
    if profile == "bump":  # layer 0..d: metal under the pit, substrate on land; land at z = d
        res = rcwa_lamellar(lam, per, d, eps_c, eps_al, eps_al, eps_c, w, theta, pol, m)
        shift = np.exp(-1j * (res["kz1"] + res["kz1"][m]) * k0 * d)
        sign = -1.0
    elif profile == "groove":  # layer 0..d: substrate in the pit, metal on land; land at z = 0
        res = rcwa_lamellar(lam, per, d, eps_c, eps_al, eps_c, eps_al, w, theta, pol, m)
        shift = np.ones_like(res["kz1"])
        sign = 1.0
    else:
        raise ValueError(profile)
    r_flat = fresnel_r(eps_c, eps_al, res["kx"][m], pol)
    rig = res["R"] * shift / r_flat
    phi = 4 * math.pi * N_SUB * d / lam
    c = cmath.exp(1j * sign * phi) - 1
    orders = res["orders"]
    sca = c * (w / per) * np.sinc(orders * w / per) + (orders == 0)
    return {"orders": orders, "rig": rig, "sca": sca.astype(complex), "c": c,
            "kz1": res["kz1"], "eff": res["eff"], "r_flat": r_flat}


# ---------------------------------------------------------------------------
# Pupil-overlap readout

_GRID = 701
_xs = np.linspace(-1, 1, _GRID)
_PX, _PY = np.meshgrid(_xs, _xs, indexing="ij")
_MASK = (_PX ** 2 + _PY ** 2) <= 1.0


def _pupil(sx: float, sy: float) -> np.ndarray:
    r2 = (_PX - sx) ** 2 + (_PY - sy) ** 2
    return np.where(r2 <= 1.0, np.exp(-BETA * r2 / 2), 0.0) * _MASK


_P0 = _pupil(0.0, 0.0)
_NORM = float(np.sum(_P0 ** 2))


def overlaps(nu_x: float, nu_y: float):
    """Orders (m, k) that reach the pupil and their overlap matrix ∫P_a P_b / ∫P²."""
    orders = [(mm, kk) for mm in range(-3, 4) for kk in range(-3, 4)
              if math.hypot(mm * nu_x, kk * nu_y) < 2.0]
    fields = [_pupil(mm * nu_x, kk * nu_y) for mm, kk in orders]
    flat = np.array([f.ravel() for f in fields])
    return orders, flat @ flat.T / _NORM


def transfer_check(nu: float) -> float:
    """Linear transfer ∫P(ξ)P(ξ−ν)/∫P², for the S11.mtf_at_reference check."""
    return float(np.sum(_P0 * _pupil(nu, 0.0)) / _NORM)


def harmonics(orders, ov, amp: dict) -> tuple[float, complex]:
    """Mean and complex fundamental I₁ of the photocurrent (peak amplitude 2|I₁|)."""
    r = np.array([amp.get(o, 0.0) for o in orders], complex)
    ms = np.array([o[0] for o in orders])
    gram = np.outer(r, r.conj()) * ov
    diff = ms[:, None] - ms[None, :]
    i0 = float(np.sum(gram[diff == 0]).real)
    i1 = complex(np.sum(gram[diff == 1]))
    return i0, i1


def composite(along: dict, cross: dict, c: complex, orders) -> dict:
    """Separable 2-D orders r_mk = δδ + (r^a_m − δ)(r^c_k − δ)/c."""
    out = {}
    for mm, kk in orders:
        ia = int(np.where(along["orders"] == mm)[0][0])
        ic = int(np.where(cross["orders"] == kk)[0][0])
        out[(mm, kk)] = (along["val"][ia] - (mm == 0)) * (cross["val"][ic] - (kk == 0)) / c \
            + (mm == 0 and kk == 0)
    return out


# ---------------------------------------------------------------------------
# Reports


def db(x: float) -> float:
    return 20 * math.log10(abs(x))


def deg(z: complex) -> float:
    return math.degrees(cmath.phase(z))


def benchmark(m_list=(60, 84, 156, 204, 228)) -> list[str]:
    lines = ["## Benchmark", "",
             "Metallic lamellar grating of Lalanne & Morris (1996) and Li (1996): period "
             "1 µm, depth 1 µm, metal ridge 0.5 µm on metal, cover ε = 1, λ = 1 µm, 30°, TM; "
             "zeroth reflected order. Reference: Song & Lu, Tables 1 and 2.", "",
             "| Harmonics | This RCWA, lossy | Song & Lu FMM, nearest N | Lossless | "
             "Lossless energy sum |", "|---|---|---|---|---|"]
    lossy_vals, lossless_vals = {}, {}
    for m in m_list:
        lossy = rcwa_lamellar(1.0, 1.0, 1.0, 1.0 + 0j, BENCH_EPS_LOSSY, BENCH_EPS_LOSSY,
                              1.0 + 0j, 0.5, math.radians(30), "TM", m)
        lossless = rcwa_lamellar(1.0, 1.0, 1.0, 1.0 + 0j, BENCH_EPS_LOSSLESS,
                                 BENCH_EPS_LOSSLESS, 1.0 + 0j, 0.5, math.radians(30), "TM", m)
        n = 2 * m + 1
        lossy_vals[n], lossless_vals[n] = lossy["eff"][m], lossless["eff"][m]
        near = min(BENCH_FMM, key=lambda k: abs(k - n))
        lines.append(f"| {n} | {lossy['eff'][m]:.5f} | {BENCH_FMM[near]:.5f} (N = {near}) "
                     f"| {lossless['eff'][m]:.5f} | {np.sum(lossless['eff']):.6f} |")
    # The lossy TM efficiency converges monotonically, about as 1/N: extrapolate
    # from the two largest truncations.
    n1, n2 = sorted(lossy_vals)[-2:]
    extrap = (lossy_vals[n2] * n2 - lossy_vals[n1] * n1) / (n2 - n1)
    big = [v for n, v in lossless_vals.items() if n >= 300]
    lines += ["", f"Lossy, extrapolated to N → ∞ (linear in 1/N from N = {n1}, {n2}): "
              f"{extrap:.6f} against {BENCH_R0_LOSSY} ({extrap - BENCH_R0_LOSSY:+.1e}). "
              "Lossless: the FMM oscillates with N (as Song & Lu's FMM column does, "
              f"0.8930–0.8932); N ≥ 300 gives {min(big):.4f}–{max(big):.4f} against "
              f"{BENCH_R0_LOSSLESS}, with the reflected energy summing to 1.", ""]
    return lines


def self_tests(profile: str, m: int) -> list[str]:
    lines = ["## Self-tests", ""]
    worst = 0.0
    for lam in WAVELENGTHS_NM:
        for pol in ("TE", "TM"):
            for th in (0.0, math.asin(NA / N_SUB)):
                o = disc_orders(lam, 1.67, 1e-6, 103.74, pol, profile, th, m=m)
                worst = max(worst, abs(o["rig"][m] - 1))
    lines.append(f"- Flat mirror (pit width → 0) against Fresnel at the land plane: "
                 f"|r₀ − 1| ≤ {worst:.1e} (both λ, TE/TM, 0° and pupil edge).")
    conv = 0.0
    for lam in WAVELENGTHS_NM:
        for pol in ("TE", "TM"):
            for per, w in ((1.67, 0.4), (1.67, 0.8), (1.1, 0.55), (2.0, 1.0)):
                a = disc_orders(lam, per, w, 120.0, pol, profile, m=m)["rig"]
                b = disc_orders(lam, per, w, 120.0, pol, profile, m=2 * m)["rig"]
                conv = max(conv, float(np.max(np.abs(a[m - 3:m + 4] - b[2 * m - 3:2 * m + 4]))))
    lines.append(f"- Truncation: orders |n| ≤ 3 with M = {m} against M = {2 * m}: "
                 f"max |Δr| = {conv:.1e}.")
    wide = []
    for pol in ("TE", "TM"):
        o = disc_orders(632.8, 40.0, 20.0, 103.74, pol, profile, m=4 * m)
        wide.append(abs(o["rig"][4 * m] - o["sca"][4 * m]))
    lines.append(f"- Scalar limit, period 40 µm, pit 20 µm: |r₀ rigorous − scalar| = "
                 f"{wide[0]:.3f} (TE), {wide[1]:.3f} (TM), of |r₀ scalar − 1| = 1.")
    nu = 802e3 * 632.8e-9 / NA
    lines.append(f"- Pupil quadrature: H(802 cycles/mm) = {transfer_check(nu):.5f} "
                 f"(S11.mtf_at_reference 0.21317).")
    return lines + [""]


def _polar(z: complex) -> str:
    return f"{abs(z):.3f}∠{deg(z):+.0f}°"


def order_tables(profile: str, m: int) -> list[str]:
    lines = ["## Order amplitudes, rigorous against scalar (normal incidence)", "",
             "Zeroth order: scalar and rigorous amplitude (magnitude∠phase; land = 1). First "
             "order: rigorous/scalar, magnitude in dB and phase difference in degrees. Second "
             "order: scalar and rigorous magnitude (the scalar 50 % grating has none). "
             "ν₁ is the first order's pupil position λ/(Λ·NA); orders up to ν < 2 reach the "
             "detector.", ""]
    for lam in WAVELENGTHS_NM:
        for depth in DEPTHS_NM:
            lines += [f"### {lam} nm, depth {depth} nm", "",
                      "Cross-track grating, period 1.67 µm (ν₁ = "
                      f"{lam * 1e-3 / (TRACK_PITCH_UM * NA):.3f}):", "",
                      "| Width (µm) | Pol | r₀ scalar | r₀ rigorous | r₁ ratio (dB, °) "
                      "| \\|r₂\\| scalar | \\|r₂\\| rigorous |", "|---|---|---|---|---|---|---|"]
            for w in WIDTHS_UM:
                for pol in ("TE", "TM"):
                    o = disc_orders(lam, TRACK_PITCH_UM, w, depth, pol, profile, m=m)
                    r1 = o["rig"][m + 1] / o["sca"][m + 1]
                    lines.append(f"| {w} | {pol} | {_polar(o['sca'][m])} | {_polar(o['rig'][m])} "
                                 f"| {db(r1):+.2f}, {deg(r1):+.1f} | {abs(o['sca'][m + 2]):.3f} "
                                 f"| {abs(o['rig'][m + 2]):.3f} |")
            lines += ["", "Along-track grating, 50 % duty:", "",
                      "| Period (µm) | ν₁ | Pol | r₀ scalar | r₀ rigorous | r₁ ratio (dB, °) "
                      "| \\|r₂\\| rigorous |", "|---|---|---|---|---|---|---|"]
            for per in TABLE_PERIODS_UM:
                for pol in ("TE", "TM"):
                    o = disc_orders(lam, per, per / 2, depth, pol, profile, m=m)
                    r1 = o["rig"][m + 1] / o["sca"][m + 1]
                    lines.append(f"| {per} | {lam * 1e-3 / (per * NA):.3f} | {pol} "
                                 f"| {_polar(o['sca'][m])} | {_polar(o['rig'][m])} "
                                 f"| {db(r1):+.2f}, {deg(r1):+.1f} | {abs(o['rig'][m + 2]):.3f} |")
            lines.append("")
    return lines


def edge_check(profile: str, m: int) -> list[str]:
    """Change of the rigorous/scalar ratio between normal and pupil-edge incidence."""
    th = math.asin(NA / N_SUB)
    lines = ["## Pupil-edge incidence", "",
             f"Incidence at the pupil edge in the substrate (sin θ = NA/n, θ = "
             f"{math.degrees(th):.1f}°), in the plane of the grating vector. Largest change "
             "of the rigorous/scalar ratio of orders ±1 from its value at normal incidence, "
             "and of the rigorous zeroth order (land = 1), over widths, depths and periods:", "",
             "| λ (nm) | Grating | Pol | r±1: max \\|Δ\\| (dB) | r±1: max \\|Δ\\| (°) "
             "| r₀: max \\|Δr\\| |", "|---|---|---|---|---|---|"]
    for lam in WAVELENGTHS_NM:
        for name, cases in (("cross-track", [(TRACK_PITCH_UM, w) for w in WIDTHS_UM]),
                            ("along-track", [(p, p / 2) for p in TABLE_PERIODS_UM])):
            for pol in ("TE", "TM"):
                ddb, ddeg, d0 = 0.0, 0.0, 0.0
                for per, w in cases:
                    for depth in DEPTHS_NM:
                        a = disc_orders(lam, per, w, depth, pol, profile, 0.0, m=m)
                        b = disc_orders(lam, per, w, depth, pol, profile, th, m=m)
                        for n in (-1, 1):
                            ra = a["rig"][m + n] / a["sca"][m + n]
                            rb = b["rig"][m + n] / b["sca"][m + n]
                            ddb = max(ddb, abs(db(rb) - db(ra)))
                            ddeg = max(ddeg, abs(math.degrees(cmath.phase(rb / ra))))
                        d0 = max(d0, abs(b["rig"][m] - a["rig"][m]))
                lines.append(f"| {lam} | {name} | {pol} | {ddb:.2f} | {ddeg:.1f} | {d0:.3f} |")
    return lines + [""]


def readout(profile: str, m: int, al: str = "Rakić 1995") -> dict:
    """Mean and fundamental, scalar and rigorous, per (λ, depth, width, period, pol)."""
    out = {}
    for lam in WAVELENGTHS_NM:
        nu_y = lam * 1e-3 / (TRACK_PITCH_UM * NA)
        for depth in DEPTHS_NM:
            cross = {pol: {w: disc_orders(lam, TRACK_PITCH_UM, w, depth, pol, profile, al=al, m=m)
                           for w in WIDTHS_UM} for pol in ("TE", "TM")}
            for per in CARRIER_PERIODS_UM:
                orders, ov = overlaps(lam * 1e-3 / (per * NA), nu_y)
                along = {pol: disc_orders(lam, per, per / 2, depth, pol, profile, al=al, m=m)
                         for pol in ("TE", "TM")}
                c = along["TE"]["c"]
                for w in WIDTHS_UM + ("stripes",):
                    res = {}
                    for name, pa, pc in (("x", "TM", "TE"), ("y", "TE", "TM")):
                        for kind in ("sca", "rig"):
                            a = {"orders": along[pa]["orders"], "val": along[pa][kind]}
                            if w == "stripes":  # the 1-D along-track grating alone
                                cr = {"orders": cross[pc][WIDTHS_UM[0]]["orders"],
                                      "val": np.where(cross[pc][WIDTHS_UM[0]]["orders"] == 0,
                                                      c + 1, 0).astype(complex)}
                            else:
                                cr = {"orders": cross[pc][w]["orders"], "val": cross[pc][w][kind]}
                            res[(name, kind)] = harmonics(orders, ov, composite(a, cr, c, orders))
                    out[(lam, depth, w, per)] = res
    return out


def slope(freqs, vals) -> float:
    return float(np.polyfit(freqs, vals, 1)[0])


def summarise(data: dict, title: str) -> tuple[list[str], list[str]]:
    lines = [f"## {title}", "",
             "Along-track pit train (50 % duty) with aligned neighbours (track period "
             f"{TRACK_PITCH_UM} µm), IEC §11 optics, periods {CARRIER_PERIODS_UM[0]}–"
             f"{CARRIER_PERIODS_UM[-1]} µm ({1e3 / CARRIER_PERIODS_UM[-1]:.0f}–"
             f"{1e3 / CARRIER_PERIODS_UM[0]:.0f} cycles/mm). Fundamental: rigorous/scalar "
             "in dB, range over the periods, for polarisation along the track (x), across "
             "(y) and their average (circular or unpolarised reading). Mean slope: change of "
             "d(mean)/d(frequency), rigorous against scalar, unpolarised. At "
             f"{REPORT_PERIOD_UM} µm ({1e3 / REPORT_PERIOD_UM:.0f} /mm): the unpolarised "
             "fundamental (peak) and mean, scalar → rigorous (land = 1). 'stripes' is the "
             "1-D along-track grating alone, whose scalar fundamental vanishes at φ = π, so "
             "its fundamental is given absolutely.", "",
             "| λ (nm) | Depth (nm) | Width (µm) | Fund. x (dB) | Fund. y (dB) | Fund. avg (dB) "
             f"| Fund. at {REPORT_PERIOD_UM} µm | Mean at {REPORT_PERIOD_UM} µm "
             "| Scalar mean slope (per 100 /mm) | Rigorous | Slope change (%) | Flag |",
             "|---|---|---|---|---|---|---|---|---|---|---|---|"]
    flags = []
    freqs = 1e3 / np.array(CARRIER_PERIODS_UM)
    for lam in WAVELENGTHS_NM:
        for depth in DEPTHS_NM:
            for w in WIDTHS_UM + ("stripes",):
                fx, fy, fa, ms, mr = [], [], [], [], []
                ref = data[(lam, depth, w, REPORT_PERIOD_UM)]
                f_ref = [abs(ref[("x", k)][1] + ref[("y", k)][1]) for k in ("sca", "rig")]
                m_ref = [(ref[("x", k)][0] + ref[("y", k)][0]) / 2 for k in ("sca", "rig")]
                if w == "stripes":
                    fund_abs = [abs(data[(lam, depth, w, p)][("x", "rig")][1]
                                    + data[(lam, depth, w, p)][("y", "rig")][1])
                                for p in CARRIER_PERIODS_UM]
                for per in CARRIER_PERIODS_UM:
                    r = data[(lam, depth, w, per)]
                    fx.append(db(r[("x", "rig")][1] / r[("x", "sca")][1]))
                    fy.append(db(r[("y", "rig")][1] / r[("y", "sca")][1]))
                    # Circular or unpolarised reading: the photocurrent is the
                    # average of the two linear polarisations' (no
                    # depolarisation in the separable orders).
                    fr = (r[("x", "rig")][1] + r[("y", "rig")][1]) / 2
                    fs = (r[("x", "sca")][1] + r[("y", "sca")][1]) / 2
                    fa.append(db(fr / fs))
                    ms.append((r[("x", "sca")][0] + r[("y", "sca")][0]) / 2)
                    mr.append((r[("x", "rig")][0] + r[("y", "rig")][0]) / 2)
                s_s, s_r = slope(freqs, ms) * 100, slope(freqs, mr) * 100
                change = (s_r / s_s - 1) * 100
                fund_ref = f"{f_ref[0]:.3f} → {f_ref[1]:.3f}"
                mean_ref = f"{m_ref[0]:.3f} → {m_ref[1]:.3f}"
                if w == "stripes":
                    flag = []
                    lines.append(
                        f"| {lam} | {depth} | stripes | — | — | rigorous {min(fund_abs):.3f}–"
                        f"{max(fund_abs):.3f} | {fund_ref} | {mean_ref} | {s_s:+.4f} | {s_r:+.4f} "
                        f"| {change:+.1f} | — |")
                    continue
                worst_f = max(abs(v) for v in fa)
                flag = []
                if worst_f > FUNDAMENTAL_LIMIT_DB:
                    flag.append("fund > 1 dB")
                if abs(change) > SLOPE_LIMIT_PCT:
                    flag.append("slope > 20 %")
                if flag:
                    flags.append(f"{lam} nm, {depth} nm, {w} µm: " + ", ".join(flag))
                lines.append(
                    f"| {lam} | {depth} | {w} | {min(fx):+.2f} to {max(fx):+.2f} "
                    f"| {min(fy):+.2f} to {max(fy):+.2f} | {min(fa):+.2f} to {max(fa):+.2f} "
                    f"| {fund_ref} | {mean_ref} "
                    f"| {s_s:+.4f} | {s_r:+.4f} | {change:+.1f} | {'; '.join(flag) or '—'} |")
    return lines + [""], flags


def main(argv: list[str]) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--profile", choices=("bump", "groove"), default="bump")
    ap.add_argument("--orders", type=int, default=DEFAULT_ORDERS)
    ap.add_argument("--out", default="build/rcwa_grating/report.md")
    args = ap.parse_args(argv)
    m = args.orders
    lines = ["# Rigorous bound on the scalar phase-pit readout", "",
             f"Profile: {args.profile}; substrate n = {N_SUB}; harmonics −{m}..{m}. "
             + "; ".join(f"Al at {lam} nm: Rakić {aluminium_index(lam):.3f}, "
                         f"McPeak {aluminium_index(lam, 'McPeak 2015'):.3f}"
                         for lam in WAVELENGTHS_NM) + ".", ""]
    lines += benchmark()
    lines += self_tests(args.profile, m)
    lines += order_tables(args.profile, m)
    lines += edge_check(args.profile, m)
    main_tab, flags = summarise(readout(args.profile, m), "Read signal bound (Al: Rakić 1995)")
    alt_tab, alt_flags = summarise(readout(args.profile, m, "McPeak 2015"),
                                   "Read signal bound (Al: McPeak 2015)")
    lines += main_tab + alt_tab
    lines += ["## Acceptance", ""]
    if flags or alt_flags:
        lines += ["Thresholds exceeded (plan Task 2.5: put to the user before Phase 3 measures U8):", ""]
        lines += [f"- {f} (Rakić)" for f in flags] + [f"- {f} (McPeak)" for f in alt_flags]
    else:
        lines.append(f"No pit width exceeds {FUNDAMENTAL_LIMIT_DB} dB in the fundamental or "
                     f"{SLOPE_LIMIT_PCT:.0f} % in the mean's slope.")
    text = "\n".join(lines) + "\n"
    out = Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(text, encoding="utf-8")
    print(text)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
