# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""The baseband replica of the video in raw RF, measured from the RF alone.

The phase-pit readout's mean photocurrent falls with the pit frequency, so
the RF carries, below the carrier, a replica of the instantaneous frequency:
of the pre-emphasised video (ld-decode findings, U8; S11 note). This
measures it the same way on any NTSC RF at 40 MSPS (ld-creator's `.s16`, or
a DomesdayDuplicator excerpt cut with ld-cut), so that the model's RF is the
prediction for a capture:

- **Input x**: the RF's instantaneous frequency in the carrier band
  (4–18.5 MHz, raised-cosine edges 1 MHz wide, as `vits_measure.py rf`
  demodulates), before de-emphasis: the recorded, pre-emphasised video, in
  Hz. It carries both the luma and the chroma bands.
- **Output y**: the RF below 2 MHz, in units of the carrier's amplitude A_c
  (the median envelope of the carrier band).
- **Replica gain**: the H1 transfer x → y (`rf_analysis.h1_transfer_function`)
  per MHz of deviation, |H1|·10⁶ in dB re the carrier, averaged as |H1|²
  over 0.1–0.5, 0.5–1.0 and 1.0–1.5 MHz with H1's noise bias removed
  (E|Ĥ|² = |H|² + S_res/(n_d·S_xx)); the interval follows from the per-bin
  normalised error √(1 − γ²)/(|γ|√(2n_d)) (Bendat & Piersol §9.2.4). Its
  phase (the coherence-weighted mean of H1), which gives the replica's sign,
  and a profile in 100 kHz steps from 20 kHz, whose ratio to the model's
  shows the player's and the capture's low-frequency response.
  Coherence over the same bands, and the coherent output's level re
  A_c²/2.
- **Incoherent floor**: `rf_analysis.residual_spectrum` of y, re A_c²/2 in
  30 kHz, at 25 kHz to 1.5 MHz: the disc's and player's noise below the
  carrier, through the player's and the capture's low-frequency response.
- **Low band** (audio and EFM plan Task 8.3): the density over 400–500 kHz
  times 30 kHz, re A_c²/2.
- **Line-rate structure** (the same task's "lines at the harmonics of the
  line rate"): the mean density within ±600 Hz of each k·fH in 400–500 kHz
  over that within ±2 kHz of each (k + ½)·fH, in dB, at 305 Hz resolution.
  Video that repeats from line to line puts power at k·fH; noise does not.
- **Burst scatter**: the burst amplitude's line-to-line standard deviation
  through the IEC chain (`vits_measure.py rf --playback-equaliser`), which
  the replica raises (U8).

Dropouts (`rf_analysis.detect_dropouts`) are zeroed in x and y, with 2 µs
either side, before the spectra are taken.

    nix develop "git+file://$PWD" --command python3 -E -B scripts/baseband_replica.py \\
        <label>=<file.s16> ... [--frames 20] [--json out.json]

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

RATE_HZ = 40e6
FH_HZ = 4.5e6 / 286
FRAME_S = 1001 / 30000
CARRIER_BAND_HZ = (4.0e6, 18.5e6)       # vits_measure.RF_BAND_HZ
CARRIER_EDGE_HZ = 1.0e6
BASEBAND_HZ = 2.0e6                      # y: the RF below this, raised-cosine edge
BASEBAND_EDGE_HZ = 0.2e6
BLOCK = 1 << 20
PAD = 1 << 14
SEGMENT = 1 << 14                        # 2.44 kHz bins for H1
FINE_SEGMENT = 1 << 17                   # 305 Hz bins for the line-rate structure
BANDS_HZ = ((0.1e6, 0.5e6), (0.5e6, 1.0e6), (1.0e6, 1.5e6))
PROFILE_START_HZ = 0.02e6               # gain profile: 0.02-0.1, then 100 kHz steps
PROFILE_STEP_HZ = 0.1e6
FLOOR_POINTS_HZ = (25e3, 50e3, 100e3, 200e3, 500e3, 1.0e6, 1.5e6)
FLOOR_HALF_HZ = 10e3
RBW_HZ = 30e3                            # Amendment 2 Figure 25
LOW_BAND_HZ = (400e3, 500e3)
HARMONIC_HALF_HZ = 600.0
BETWEEN_HALF_HZ = 2000.0
DROPOUT_MARGIN_S = 2e-6
CONFIDENCE = 0.95


def raised_cosine(f, low, high, edge):
    """1 in [low, high], raised-cosine edges `edge` wide outside it."""
    g = np.ones_like(f)
    a = np.abs(f)
    g[(a < low - edge) | (a > high + edge)] = 0.0
    lo = (a >= low - edge) & (a < low)
    g[lo] = 0.5 * (1 - np.cos(np.pi * (a[lo] - (low - edge)) / edge))
    hi = (a > high) & (a <= high + edge)
    g[hi] = 0.5 * (1 + np.cos(np.pi * (a[hi] - high) / edge))
    return g


def demodulate(x: np.ndarray, rate_hz: float = RATE_HZ):
    """(instantaneous frequency Hz, carrier envelope, baseband RF) of a block."""
    n = x.size
    f = np.fft.fftfreq(n, 1 / rate_hz)
    spectrum = np.fft.fft(x - x.mean())
    z_spec = spectrum * raised_cosine(f, *CARRIER_BAND_HZ, CARRIER_EDGE_HZ) * (f > 0) * 2
    z = np.fft.ifft(z_spec)
    dz = np.fft.ifft(2j * np.pi * f * z_spec)
    inst = np.imag(np.conj(z) * dz) / (2 * np.pi * np.maximum(np.abs(z) ** 2, 1e-300))
    base = np.real(np.fft.ifft(spectrum * raised_cosine(f, 0.0, BASEBAND_HZ, BASEBAND_EDGE_HZ)))
    return inst, np.abs(z), base


def combine(parts):
    """One CrossSpectra from several blocks', weighted by their degrees of freedom."""
    dof = sum(p.dof for p in parts)
    w = [p.dof / dof for p in parts]
    return ra.CrossSpectra(parts[0].f, sum(wi * p.sxx for wi, p in zip(w, parts)),
                           sum(wi * p.syy for wi, p in zip(w, parts)),
                           sum(wi * p.sxy for wi, p in zip(w, parts)), dof)


def band_gain(spectra, band):
    """(gain dB, lower, upper, mean coherence, coherent level dB re A_c²/2 in
    the band) of the H1 replica gain, as the bias-corrected mean of |H1|²."""
    h = ra.h1_transfer_function(spectra, CONFIDENCE)
    res = ra.residual_spectrum(spectra, CONFIDENCE)
    sel = (spectra.f >= band[0]) & (spectra.f <= band[1])
    nd = spectra.n_averages[sel]
    g2 = np.abs(h.h[sel]) ** 2 - res.psd[sel] / (nd * spectra.sxx[sel])
    gamma2 = np.clip(h.coherence[sel], 1e-12, 1.0)
    eps = np.sqrt((1 - gamma2) / (gamma2 * 2 * nd))
    raw = np.abs(h.h[sel]) ** 2
    mean = float(np.mean(g2))
    se = float(np.sqrt(np.sum((2 * eps * raw) ** 2)) / g2.size)
    z = 1.959964
    scale = 1e12                                 # per MHz of deviation, squared
    def db(v):
        return 10 * math.log10(v * scale) if v > 0 else float("-inf")
    coherent = float(np.sum(np.abs(spectra.sxy[sel]) ** 2 / spectra.sxx[sel])
                     * (spectra.f[1] - spectra.f[0]))
    phase = math.degrees(np.angle(np.sum(h.h[sel] * h.coherence[sel])))
    return (db(mean), db(mean - z * se), db(mean + z * se), float(np.mean(h.coherence[sel])),
            10 * math.log10(max(coherent, 1e-300) / 0.5), phase)


def line_structure_db(f, psd, band=LOW_BAND_HZ, fh=FH_HZ):
    """Mean density at the line-rate harmonics over that between them (dB)."""
    on, off = [], []
    for k in range(int(math.ceil(band[0] / fh)), int(band[1] // fh) + 1):
        on.append(np.mean(psd[np.abs(f - k * fh) <= HARMONIC_HALF_HZ]))
        mid = (k + 0.5) * fh
        if mid <= band[1]:
            off.append(np.mean(psd[np.abs(f - mid) <= BETWEEN_HALF_HZ]))
    return 10 * math.log10(np.mean(on) / np.mean(off))


def measure_rf(rf: np.ndarray, rate_hz: float = RATE_HZ) -> dict:
    """The replica measurements of an RF record (any length ≥ one block)."""
    parts, fine, envs, dropped, total = [], [], [], 0, 0
    start = 0
    while start + 2 * PAD < rf.size:
        stop = min(start + BLOCK, rf.size)
        x = np.asarray(rf[start:stop], dtype=np.float64)
        inst, env, base = demodulate(x, rate_hz)
        lo, hi = (PAD if start else 0), (x.size if stop == rf.size else x.size - PAD)
        inst, env, base = inst[lo:hi], env[lo:hi], base[lo:hi]
        drops = ra.detect_dropouts(x[lo:hi], rate_hz)
        good = ra.good_sample_mask(inst.size, drops, DROPOUT_MARGIN_S)
        dropped += int((~good).sum())
        total += good.size
        envs.append(np.median(env[good]) if good.any() else np.nan)
        xi = np.where(good, inst - np.mean(inst[good]), 0.0)
        yi = np.where(good, base, 0.0)
        if xi.size >= SEGMENT:
            parts.append(ra.cross_spectra(xi, yi, rate_hz, segment=SEGMENT))
        if yi.size >= FINE_SEGMENT:
            fine.append(ra.welch_psd(yi, rate_hz, segment=FINE_SEGMENT))
        if stop == rf.size:
            break
        start = stop - 2 * PAD
    a_c = float(np.nanmedian(envs))
    spectra = combine(parts)
    # In units of the carrier's amplitude: y / A_c.
    spectra = ra.CrossSpectra(spectra.f, spectra.sxx, spectra.syy / a_c ** 2,
                              spectra.sxy / a_c, spectra.dof)
    carrier_power = 0.5                          # (A_c / A_c)² / 2
    out = {"carrier_amplitude": a_c, "dropout_fraction": dropped / max(total, 1),
           "n_averages": float(spectra.n_averages[1])}
    for band in BANDS_HZ:
        key = f"{band[0] / 1e6:g}-{band[1] / 1e6:g} MHz"
        g, glo, ghi, coh, level, phase = band_gain(spectra, band)
        out[f"gain {key} (dB re carrier per MHz)"] = [g, glo, ghi]
        out[f"phase {key} (deg)"] = phase
        out[f"coherence {key}"] = coh
        out[f"coherent level {key} (dB re carrier)"] = level
    out["gain profile (MHz: dB, lower, upper)"] = {
        f"{lo / 1e6:.2f}": list(band_gain(spectra, (lo, lo + PROFILE_STEP_HZ))[:3])
        for lo in np.arange(PROFILE_START_HZ, 1.5e6 - 1, PROFILE_STEP_HZ)}
    res = ra.residual_spectrum(spectra, CONFIDENCE)
    floor = {}
    for f0 in FLOOR_POINTS_HZ:
        sel = np.abs(res.f - f0) <= FLOOR_HALF_HZ
        floor[f"{f0 / 1e3:g} kHz"] = 10 * math.log10(np.mean(res.psd[sel]) * RBW_HZ / carrier_power)
    out["incoherent floor (dB re carrier in 30 kHz)"] = floor
    f = fine[0].f
    psd = np.mean([p.psd for p in fine], axis=0) / a_c ** 2
    sel = (f >= LOW_BAND_HZ[0]) & (f <= LOW_BAND_HZ[1])
    out["low band 400-500 kHz (dB re carrier in 30 kHz)"] = \
        10 * math.log10(np.mean(psd[sel]) * RBW_HZ / carrier_power)
    out["line-rate structure 400-500 kHz (dB)"] = line_structure_db(f, psd)
    return out


def burst_scatter(path: Path, frames: int) -> tuple[float, float]:
    """Burst amplitude mean and line-to-line SD (IRE p-p) through the IEC chain."""
    import vits_measure as vm
    res = vm.Results()
    vm.rf_lines(path, frames, vm.RF_BAND_HZ, True, res)
    b = np.array(res.values["Burst (IRE p-p)"])
    return float(b.mean()), float(b.std())


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("sources", nargs="+", help="<label>=<file.s16>")
    parser.add_argument("--frames", type=int, default=20)
    parser.add_argument("--burst-frames", type=int, default=10)
    parser.add_argument("--json", type=Path)
    args = parser.parse_args(argv)
    results = json.loads(args.json.read_text()) if args.json and args.json.exists() else {}
    for item in args.sources:
        label, path = item.split("=", 1)
        if label in results:
            continue
        rf = np.memmap(path, dtype="<i2", mode="r")[:int(args.frames * FRAME_S * RATE_HZ)]
        r = measure_rf(rf)
        r["burst (IRE p-p)"], r["burst SD (IRE)"] = burst_scatter(Path(path), args.burst_frames)
        results[label] = r
        print(label, json.dumps(r), flush=True)
        if args.json:
            args.json.write_text(json.dumps(results, indent=1))
    return 0


if __name__ == "__main__":
    sys.exit(main())
