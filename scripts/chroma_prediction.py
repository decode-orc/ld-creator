# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Predicted chroma changes of the disc impairments through the full readout.

Outliers plan Task 2.4 (P4–P6). The narrow-band estimate of the S11 note
((b + ā)/2 of the readout transfer at the carrier's sidebands) holds only
for a small modulation index; the chroma on the VIRS line and the 12.5T
pulse deviate the carrier by up to several hundred kilohertz at 3.58 MHz.
This script carries the actual lines through the whole disc instead, with
nothing from ld-creator:

1. The truth's line 19 (VIRS) and line 20 (NTC-7 composite), one frame,
   each taken as periodic in its line.
2. The §9.1.7 group-delay pre-distortion and the §9.2.4 pre-emphasis, as
   the inverses of the reference demodulator's equaliser and de-emphasis.
3. FM at §9.2.1–9.2.3 (8.1 MHz at blanking, 1.7 MHz from −40 to 100 IRE),
   the mean frequency rounded to whole cycles per line (at most 7.9 kHz,
   0.65 IRE, the same in every case).
4. The ideal limiter: a pit while cos φ > 0 (S7), its edges at
   φ = (k + ½)π.
5. The cutting exposure (S8 note, "Cutting exposure"): the laser pattern
   blurred by the Gaussian spot along the track's centre line and cut at
   the threshold θ; with the aperture corrector (S8 note, "Aperture
   corrector"), the laser pattern P first becomes
   max(0, P(t) − k·(P(t − τ) + P(t + τ) − 1)), k = 4π·σ_t²·f_c²,
   f_c = 1/(4τ), σ_t the spot's standard deviation in time.
6. The readout: the pit train's exact Fourier series times the transfer of
   the actual readout at the run's track speed, H(f/v) for stripes, pit
   geometry (S9) or an aberrated spot (S11), computed by rf_analysis.py's
   independent quadratures. The spot delivers spatial frequency ν at
   temporal frequency ν·v through H*(ν) (S11 note: the spot at x_s sees the
   pattern through LSF(x − x_s)).
7. The capture's mean is removed (S13); it does not reach the FM band.
   With --capture-filter, S13's DdD anti-alias filter and amplifier
   (fit_ddd_filter.py's netlist at the register's fitted values) follow.
8. The reference demodulator's decode (`reference-demod block`): the
   FM band, divided by the nominal H, the fit of the phase and amplitude,
   the de-emphasis, video low-pass and playback equaliser.
9. The comparator's measurements: C1 (VIRS chroma), B1 (burst on the same
   line), C1b = C1 against B1, and F3d and F3g (12.5T pulse).

Each case is reported against the same chain with the ideal disc, so the
chain's common errors cancel.

    nix develop "git+file://$PWD" --command python3 -E -B scripts/chroma_prediction.py \\
        <truth.cvbs> [--frame N]
"""

from __future__ import annotations

import argparse
import math
import sys
from dataclasses import dataclass, field
from pathlib import Path

import numpy as np
from scipy import special

import cvbs_compare as cc
import fit_ddd_filter as ddd
import laservision_standard as lv
import reference_decoder
import rf_analysis as ra

FSC_HZ = cc.FSC_HZ
LINE_S = cc.LINE_SAMPLES / cc.RATE_HZ
UPSAMPLE = 64  # φ grid: 64 × 4fsc, 916 MHz
DEMOD_POINTS = 4096  # z and the instantaneous frequency per line
FRAME_PERIOD_S = 1001 / 30000
NA = 0.40
RIM = 0.23
# S13's capture filter as the model uses it: register S13.filter_fit, the
# effective components fitted to the DdD board, with the datasheet's
# amplifier pole, 250 MHz / 8.5, fixed in that fit (S13 note, "The fit").
def capture_filter(f):
    """S13's anti-alias filter and amplifier, from fit_ddd_filter.py's netlist."""
    return ddd.response(f)


# US 4,616,356: "a delay line having a period of approximately 33 ns".
CORRECTOR_DELAY_S = 33e-9

# H is tabulated on this many spatial frequencies to the cut-off and
# interpolated (each value is a separate quadrature).
TRANSFER_POINTS = 241


@dataclass
class Case:
    name: str
    speed: float  # m/s
    exposure: tuple | None = None  # (spot FWHM in m, threshold[, corrector delay s])
    pit: tuple | None = None  # (half-depth width m, wall run m)
    aberration: tuple | None = None  # (focus m, radial rad, tangential rad)
    transfer: object = field(default=None, repr=False)


def cav_speed(radius_mm: float) -> float:
    return 2 * math.pi * radius_mm * 1e-3 / FRAME_PERIOD_S


def tabulated_transfer(case: Case):
    """H(ν) for ν ≥ 0 in cycles per metre, complex, from a table."""
    fc = 2 * NA / ra.READOUT_WAVELENGTH_M
    # Denser near the cut-off, where H falls as (fc − ν)^(3/2).
    t = np.linspace(0, 1, TRANSFER_POINTS)
    nu = fc * (1 - (1 - t) ** 2)
    if case.aberration is not None:
        w = ra.pupil_aberration(*case.aberration, numerical_aperture=NA)
        values = np.array([ra.readout_transfer_aberrated(n, w, NA, RIM) for n in nu])
    elif case.pit is not None:
        width, wall = case.pit
        values = np.array([ra.readout_transfer_pit(n, width, wall, math.pi, NA)
                           for n in nu], dtype=complex)
    else:
        values = np.array([ra.readout_transfer_spatial(n, NA, RIM) for n in nu],
                          dtype=complex)

    def transfer(x):
        x = np.abs(np.asarray(x, dtype=float))
        out = np.interp(x, nu, values.real) + 1j * np.interp(x, nu, values.imag)
        return np.where(x < fc, out, 0.0)
    return transfer


def pre_distorted_video(line_ire: np.ndarray) -> np.ndarray:
    """The line at 64 × 4fsc after §9.1.7 and §9.2.4, periodic in the line."""
    n = line_ire.size
    spectrum = np.fft.rfft(line_ire)
    f = np.fft.rfftfreq(n, 1 / cc.RATE_HZ)
    spectrum = spectrum / lv.de_emphasis(f) / lv.playback_equaliser(f)
    m = n * UPSAMPLE
    out = np.zeros(m // 2 + 1, dtype=complex)
    out[:spectrum.size] = spectrum
    # The Nyquist bin of a real sequence carries its cosine at full weight.
    out[spectrum.size - 1] *= 0.5
    return np.fft.irfft(out, m) * UPSAMPLE


def carrier_phase(video: np.ndarray) -> tuple[np.ndarray, float]:
    """φ(t) in cycles on the fine grid (φ(0) = 0), and the cycles per line."""
    m = video.size
    frequency = lv.BLANKING_HZ + lv.HZ_PER_IRE * video
    mean = frequency.mean()
    cycles = round(mean * LINE_S)
    ac = np.fft.rfft(frequency - mean)
    k = np.arange(ac.size)
    integral = np.zeros_like(ac)
    integral[1:] = ac[1:] / (2j * np.pi * k[1:] / LINE_S)
    t = np.arange(m) * LINE_S / m
    phase = cycles / LINE_S * t + np.fft.irfft(integral, m)
    return phase - phase[0], cycles


def limiter_edges(phase_cycles: np.ndarray, cycles: int):
    """S7 edges in seconds over one line: a pit while cos φ > 0.

    φ = (k + ½)π in radians is k/2 + ¼ cycles; even k ends a pit.
    Returns the pit intervals as (start, end) arrays, wrapping the line.
    """
    m = phase_cycles.size
    t = np.arange(m + 1) * LINE_S / m
    phi = np.append(phase_cycles, cycles)  # the grid closed at one line
    targets = np.arange(0, 2 * cycles) / 2 + 0.25
    times = np.interp(targets, phi, t)
    ends = times[0::2]  # cos φ falls through 0: a pit ends
    starts = times[1::2]
    # The pit that ends at ends[0] began at the last start, one line earlier.
    starts = np.concatenate(([starts[-1] - LINE_S], starts[:-1]))
    return starts, ends


def corrector_gain(sigma_t: float, delay_s: float) -> float:
    """k of the aperture corrector: the inverse spot MTF's log-slope at 1/(4τ)."""
    f_c = 1 / (4 * delay_s)
    return 4 * math.pi * sigma_t ** 2 * f_c ** 2


def laser_segments(starts, ends, delay_s, k):
    """The corrected laser pattern on one periodic line: (start, end, level) arrays.

    The pattern P is 1 inside a pit interval. It is piecewise constant with
    breakpoints at the pit edges and at the edges shifted by ±τ.
    """
    edges = np.sort(np.concatenate((starts, ends)) % LINE_S)
    breaks = np.unique(np.concatenate((edges, (edges + delay_s) % LINE_S,
                                       (edges - delay_s) % LINE_S)))
    seg_start = breaks
    seg_end = np.append(breaks[1:], breaks[0] + LINE_S)
    mid = 0.5 * (seg_start + seg_end)
    s_mod, e_mod = np.sort(starts % LINE_S), np.sort(ends % LINE_S)

    def inside(t):
        t = t % LINE_S
        # Starts minus ends at or before t, plus the state at 0.
        n_start = np.searchsorted(s_mod, t, side="right")
        n_end = np.searchsorted(e_mod, t, side="right")
        return n_start - n_end + initial

    # The state at t = 0: inside a pit if the first edge after 0 is an end.
    initial = 1 if e_mod[0] < s_mod[0] else 0
    level = inside(mid) - k * (inside(mid - delay_s) + inside(mid + delay_s) - 1)
    return seg_start, seg_end, np.maximum(level, 0.0)


def expose(starts, ends, speed, spot_fwhm, threshold, delay_s=None):
    """S8 Gaussian-spot exposure: the cut pit intervals (s)."""
    sigma = spot_fwhm / (2 * math.sqrt(2 * math.log(2))) / speed  # in seconds
    m = DEMOD_POINTS * 16
    t = np.arange(m) * LINE_S / m
    exposure = np.zeros(m)
    reach = 8 * sigma
    if delay_s is None:
        seg_start, seg_end, level = starts, ends, np.ones(starts.size)
    else:
        seg_start, seg_end, level = laser_segments(
            starts, ends, delay_s, corrector_gain(sigma, delay_s))
    for a, b, v in zip(seg_start, seg_end, level):
        if v == 0.0:
            continue
        for shift in (-LINE_S, 0.0, LINE_S):
            lo, hi = a + shift - reach, b + shift + reach
            if hi < 0 or lo > LINE_S:
                continue
            i0, i1 = max(0, int(lo / LINE_S * m)), min(m, int(hi / LINE_S * m) + 2)
            u = t[i0:i1]
            exposure[i0:i1] += v * 0.5 * (special.erf((u - a - shift) / (sigma * math.sqrt(2)))
                                          - special.erf((u - b - shift) / (sigma * math.sqrt(2))))
    above = exposure > threshold
    closed = np.append(exposure, exposure[0])
    tt = np.append(t, LINE_S)
    crossings = np.nonzero(np.append(above, above[0])[1:] != above)[0]
    times = []
    rising = []
    for i in crossings:
        x0, x1 = closed[i], closed[i + 1]
        times.append(tt[i] + (threshold - x0) / (x1 - x0) * (tt[i + 1] - tt[i]))
        rising.append(x1 > x0)
    times, rising = np.array(times), np.array(rising)
    new_starts, new_ends = times[rising], times[~rising]
    if new_ends[0] < new_starts[0]:
        new_starts = np.concatenate(([new_starts[-1] - LINE_S], new_starts[:-1]))
    return new_starts, new_ends


def pit_series(starts, ends, top: int) -> np.ndarray:
    """P_n, n = 0 … top: the exact Fourier series of the pit pattern."""
    n = np.arange(1, top + 1)
    w = 2 * np.pi * n / LINE_S
    out = np.zeros(top + 1, dtype=complex)
    out[0] = np.sum(ends - starts) / LINE_S
    for chunk in range(0, starts.size, 256):
        a, b = starts[chunk:chunk + 256, None], ends[chunk:chunk + 256, None]
        out[1:] += np.sum(np.exp(-1j * w * a) - np.exp(-1j * w * b), axis=0) / (1j * w * LINE_S)
    return out


def decode(photocurrent: np.ndarray, speed: float, nominal, capture: bool) -> np.ndarray:
    """The reference demodulator's chain on one periodic line: 910 IRE samples.

    The line's RF, harmonics 1 … top of the photocurrent, is sampled
    DEMOD_POINTS times a line and decoded by `reference-demod block` (the
    fit of θ and a, the pit train's harmonics included), with the nominal H
    divided out where it passes, and the capture filter with it when the RF
    carries one (as the reference demodulator's `--mtf` does).
    """
    top = photocurrent.size - 1
    rate_hz = DEMOD_POINTS / LINE_S
    spectrum = np.zeros(DEMOD_POINTS, dtype=complex)
    spectrum[1:top + 1] = photocurrent[1:]
    rf = np.real(np.fft.ifft(spectrum)) * DEMOD_POINTS

    def gain(f):
        h = nominal(np.abs(f) / speed).real
        g = np.zeros_like(h)
        ok = h >= lv.MIN_TRANSFER
        g[ok] = 1 / h[ok]
        if capture:
            g = g.astype(complex)
            ok &= f != 0  # the capture is AC-coupled
            g[ok] /= lv.capture_response_undone(f[ok])
        return g

    video = reference_decoder.demodulate_block(
        rf, rate_hz, gain(np.fft.rfftfreq(DEMOD_POINTS, 1 / rate_hz)), lv.NTSC, pit_train=True)
    spec = np.fft.fft(video) / DEMOD_POINTS
    k = np.fft.fftfreq(DEMOD_POINTS, 1 / DEMOD_POINTS)
    spec = spec * lv.video_filter(k / LINE_S, True)
    out = np.zeros(cc.LINE_SAMPLES, dtype=complex)
    half = cc.LINE_SAMPLES // 2
    out[:half] = spec[:half]
    out[-half + 1:] = spec[-half + 1:]
    return np.real(np.fft.ifft(out)) * cc.LINE_SAMPLES


def through_disc(line_ire: np.ndarray, case: Case, nominal, capture: bool) -> np.ndarray:
    video = pre_distorted_video(line_ire)
    phase, cycles = carrier_phase(video)
    starts, ends = limiter_edges(phase, cycles)
    if case.exposure is not None:
        starts, ends = expose(starts, ends, case.speed, *case.exposure)
    top = int(math.floor((lv.RF_BAND_HZ[1] + lv.RF_EDGE_HZ) * LINE_S)) + 1
    pits = pit_series(starts, ends, top)
    f = np.arange(top + 1) / LINE_S
    # Temporal frequency f > 0 reads the pattern at ν = f/v through H*(ν).
    photocurrent = -pits * np.conj(case.transfer(f / case.speed))
    photocurrent[0] = 0.0  # the capture's mean is removed
    if capture:
        photocurrent[1:] *= capture_filter(f[1:])
    return decode(photocurrent, case.speed, nominal, capture)


def measure(virs: np.ndarray, composite: np.ndarray) -> dict:
    burst = abs(cc.fsc_phasor(virs, *cc.BURST))
    chroma = abs(cc.fsc_phasor(virs, *cc.VIRS_CHROMA))
    y, c, ty, tc = cc._pulse_12t5(composite)
    return {"burst": burst, "chroma": chroma, "pulse_gain": c / y, "pulse_delay_ns": 1e3 * (tc - ty)}


def cases() -> list[Case]:
    inner, outer = cav_speed(55.0), cav_speed(144.83)
    wall_45 = 103.74e-9  # S9: λ/(4n) depth, 45° walls: run = depth
    return [
        Case("ideal, CAV 55 mm", inner),
        Case("ideal, CAV 145 mm", outer),
        Case("ideal, CLV 10.1 m/s", 10.1),
        Case("exposure 0.6 µm, θ ½ (cav_inner_exposure)", inner, exposure=(0.6e-6, 0.5)),
        *(Case(f"exposure θ {t:g}", inner, exposure=(0.6e-6, t)) for t in (0.4, 0.45, 0.55, 0.6)),
        Case("exposure θ 0.4, CAV 145 mm", outer, exposure=(0.6e-6, 0.4)),
        *(Case(f"cutting spot {w:g} µm", inner, exposure=(w * 1e-6, 0.5)) for w in (0.3, 0.8)),
        # The aperture corrector (US 4,616,356; S8 note): τ = 33 ns. θ must lie
        # between k and 1 − k (k = 0.44 at 55 mm with the 0.6 µm spot).
        Case("corrector, 0.6 µm, θ ½", inner, exposure=(0.6e-6, 0.5, CORRECTOR_DELAY_S)),
        *(Case(f"corrector, θ {t:g}", inner, exposure=(0.6e-6, t, CORRECTOR_DELAY_S))
          for t in (0.45, 0.55)),
        Case("corrector, θ 0.4, CAV 145 mm", outer, exposure=(0.6e-6, 0.4, CORRECTOR_DELAY_S)),
        Case("corrector, cutting spot 0.3 µm", inner, exposure=(0.3e-6, 0.5, CORRECTOR_DELAY_S)),
        Case("pit 0.8 µm, 45° (cav_inner_pit_geometry)", inner, pit=(0.8e-6, wall_45)),
        *(Case(f"pit {w:g} µm, vertical", inner, pit=(w * 1e-6, 0.0)) for w in (0.6, 0.7, 1.0)),
        Case("focus 1.3 µm (cav_inner_focus)", inner, aberration=(1.3e-6, 0.0, 0.0)),
        Case("focus −1.3 µm", inner, aberration=(-1.3e-6, 0.0, 0.0)),
        Case("focus 0.65 µm", inner, aberration=(0.65e-6, 0.0, 0.0)),
        Case("focus 2.49 µm, CAV 145 mm", outer, aberration=(2.49e-6, 0.0, 0.0)),
        Case("focus 1.3 µm, CLV", 10.1, aberration=(1.3e-6, 0.0, 0.0)),
        Case("radial tilt 10 mrad", inner, aberration=(0.0, 10e-3, 0.0)),
        Case("tangential tilt 10 mrad", inner, aberration=(0.0, 0.0, 10e-3)),
        Case("tilt 7.07 + 7.07 mrad (cav_inner_tilt)", inner, aberration=(0.0, 7.07e-3, 7.07e-3)),
    ]


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("truth", type=Path)
    parser.add_argument("--frame", type=int, default=10)
    parser.add_argument("--capture-filter", action="store_true",
                        help="include S13's DdD capture filter (the Phase 8 RFs carry it)")
    args = parser.parse_args(argv)
    frame = cc.read_cvbs(args.truth).frame(args.frame)
    virs, composite = frame[cc.row(19)], frame[cc.row(20)]
    truth = measure(virs, composite)

    nominal = Case("nominal", 1.0)
    nominal.transfer = tabulated_transfer(nominal)
    results = {}
    for case in cases():
        case.transfer = nominal.transfer if (case.pit is None and case.aberration is None) \
            else tabulated_transfer(case)
        results[case.name] = (case, measure(through_disc(virs, case, nominal.transfer, args.capture_filter),
                                            through_disc(composite, case, nominal.transfer,
                                                         args.capture_filter)))

    def ideal_for(case):
        if case.speed == cav_speed(144.83):
            return results["ideal, CAV 145 mm"][1]
        if case.speed == 10.1:
            return results["ideal, CLV 10.1 m/s"][1]
        return results["ideal, CAV 55 mm"][1]

    print(f"Truth frame {args.frame}: burst {truth['burst']:.3f}, VIRS chroma "
          f"{truth['chroma']:.3f}, 12.5T delay {truth['pulse_delay_ns']:+.2f} ns")
    print()
    print("| Case | C1 % | B1 % | C1b % | F3g % | F3d ns |")
    print("|---|---|---|---|---|---|")
    for name, (case, m) in results.items():
        if name.startswith("ideal"):
            print(f"| {name} (against the truth) | {100 * (m['chroma'] / truth['chroma'] - 1):+.2f} | "
                  f"{100 * (m['burst'] / truth['burst'] - 1):+.2f} | "
                  f"{100 * ((m['chroma'] / m['burst']) / (truth['chroma'] / truth['burst']) - 1):+.2f} | "
                  f"{100 * (m['pulse_gain'] / truth['pulse_gain'] - 1):+.2f} | "
                  f"{m['pulse_delay_ns'] - truth['pulse_delay_ns']:+.1f} |")
            continue
        base = ideal_for(case)
        print(f"| {name} | {100 * (m['chroma'] / base['chroma'] - 1):+.2f} | "
              f"{100 * (m['burst'] / base['burst'] - 1):+.2f} | "
              f"{100 * ((m['chroma'] / m['burst']) / (base['chroma'] / base['burst']) - 1):+.2f} | "
              f"{100 * (m['pulse_gain'] / base['pulse_gain'] - 1):+.2f} | "
              f"{m['pulse_delay_ns'] - base['pulse_delay_ns']:+.1f} |")
    return 0


if __name__ == "__main__":
    sys.exit(main())
