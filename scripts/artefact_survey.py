# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Player and capture artefacts, start-up and laser rot on real captures.

The capture survey of the signal-loss plan (Task 2.1,
docs-tech/user/signal-loss-and-artefacts-plan.md), with no decoder. Each
mode reads the untracked manifest (`build/captures/manifest.yaml`) and the
catalogue's standards, writes `<mode>.json` and `<mode>.md` under the
output directory, and names captures by label only.

    nix develop "git+file://$PWD" --command python3 -E -B scripts/artefact_survey.py \\
        start [--only TEXT] [--seconds 15] [--output-dir build/captures/artefacts]

Modes:

- `start`: the first seconds of each capture. Per 20 ms block, the RF
  power over the capture's own floor and the disc speed. The speed comes
  from the spectrum: RF read at speed s is the nominal RF stretched in
  time, so its power spectrum is the nominal one scaled in frequency by s.
  s is the shift that best matches the block's spectrum to the locked
  spectrum at the end of the cut, on a logarithmic frequency axis. Where
  the two analogue audio carriers are found at their ratio (IEC 60857 and
  IEC 60856 §8), s is refined from them. From the timeline: the silent
  lead (no RF), the onset, the speed's run-up to nominal, its overshoot
  and settling. Over a silent lead the lines in the spectrum are the
  player's and the capture's own (no disc signal is present), listed with
  their level; each is then measured in the locked RF, relative to the RF
  power.

Imports nothing from ld-creator.
"""

from __future__ import annotations

import argparse
import json
import sys
from dataclasses import dataclass
from pathlib import Path

import numpy as np
from scipy import ndimage, signal

import capture_catalogue as cat
import laservision_standard as lv

RATE_HZ = lv.RF_RATE_HZ                 # the DomesdayDuplicator's 40 MSPS
FH_NTSC = 4.5e6 / 286                   # SMPTE 170M
FH_PAL = 15625.0                        # IEC 60856 §8

# IEC 60857 §8 and IEC 60856 §8: the analogue audio carriers.
AUDIO_CARRIERS_HZ = {"NTSC": (146.25 * FH_NTSC, 178.75 * FH_NTSC),
                     "PAL": (43.75 * FH_PAL, 68.25 * FH_PAL)}
FRAME_RATE = {"NTSC": 30000 / 1001, "PAL": 25.0}

# Start-up timeline.
BLOCK_S = 0.02                          # one block: a field, near enough
BLOCK_SEGMENT = 1 << 16                 # Welch segment, 610 Hz bins
SPEED_BAND_HZ = (5e3, 16e6)             # the RF from standstill to above the carrier
LOG_POINTS = 4096                       # the logarithmic frequency axis
SPEED_RANGE = (0.003, 1.2)              # the speeds searched
REFERENCE_S = 1.0                       # the locked spectrum: the last second of the cut
SILENT_DB = 3.0                         # a block within 3 dB of the floor holds no RF
AUDIO_SEARCH = 0.03                     # each carrier looked for within ±3 % of s·f
AUDIO_RATIO_TOLERANCE = 1e-3            # the two carriers' ratio, as found
AUDIO_LINE_DB = 10.0                    # a carrier's line over its local median
NOMINAL_TOLERANCE = 5e-3                # at speed: within 0.5 % of nominal ...
NOMINAL_HOLD_S = 0.5                    # ... for half a second
SPEED_MARKS = (0.1, 0.25, 0.5, 0.75, 0.9, 0.99)
SPEED_MEDIAN_BLOCKS = 5                 # the summary reads the speed through a 0.1 s median
DISTURBED_SPEED = 0.02                  # a block 2 % off that median ...
DISTURBED_DB = 0.5                      # ... or 0.5 dB below the RF power's: disturbed

# The line period: the demodulated RF repeats line by line (video's own
# correlation and the sync), whatever the picture, so its period gives the
# speed near nominal without the spectrum's dependence on content.
LINE_PERIOD_S = {"NTSC": 1 / FH_NTSC, "PAL": 1 / FH_PAL}
LINE_BAND_HZ = {"NTSC": (5.5e6, 11.5e6), "PAL": (4.5e6, 10.5e6)}   # at nominal speed
LINE_DECIMATE = 20                      # the demodulated RF averaged to 2 MHz
LINE_SEARCH = 0.2                       # the period looked for within ±20 % of H/s
LINE_MIN_SPEED = 0.5
LINE_MIN_CORRELATION = 0.2              # test discs' patterns correlate weakly line to line

# Lines (spurs).
SPUR_SEGMENT = 1 << 20                  # 38 Hz bins
SPUR_FLOOR_BINS = 2001                  # median floor over ±38 kHz
SPUR_DB = 15.0                          # a line 15 dB over the floor
SPUR_MIN_HZ = 50e3
SPUR_MAX_COUNT = 40
SPUR_MATCH_HZ = 200.0                   # a line found again within ±200 Hz
SILENT_MIN_S = 0.25                     # a silent lead long enough to list lines on


# ---------------------------------------------------------------------------
# Spectra
# ---------------------------------------------------------------------------


def welch(x: np.ndarray, segment: int) -> tuple[np.ndarray, np.ndarray]:
    """One-sided power spectrum, Hann, half overlap: (f, power per bin) in
    LSB², the window's power gain taken out so a sinusoid of amplitude A
    gives A²/2 in its bin's neighbourhood summed."""
    x = np.asarray(x, dtype=np.float64)
    if len(x) < segment:
        raise ValueError("block shorter than one segment")
    w = np.hanning(segment)
    acc = np.zeros(segment // 2 + 1)
    n = 0
    for i in range(0, len(x) - segment + 1, segment // 2):
        s = x[i:i + segment]
        acc += np.abs(np.fft.rfft((s - s.mean()) * w)) ** 2
        n += 1
    scale = 2.0 / (np.sum(w) ** 2)
    return np.fft.rfftfreq(segment, 1 / RATE_HZ), acc / n * scale


def log_axis(lo: float, hi: float, points: int = LOG_POINTS) -> np.ndarray:
    return np.exp(np.linspace(np.log(lo), np.log(hi), points))


def log_density(f: np.ndarray, power: np.ndarray, axis: np.ndarray) -> np.ndarray:
    """Power per unit of log-frequency on `axis`, normalised to sum 1: a
    speed change is then a shift along the axis."""
    d = np.interp(axis, f, power) * axis
    d = np.clip(d, 0.0, None)
    total = d.sum()
    return d / total if total > 0 else d


def speed_from_spectrum(f, excess, reference_density, axis) -> float:
    """The speed s that best maps the block's spectrum onto the reference:
    the block holds the reference's density shifted by ln s."""
    step = np.log(axis[1] / axis[0])
    density = log_density(f, excess, axis)
    lags = np.arange(int(np.floor(np.log(SPEED_RANGE[0]) / step)),
                     int(np.ceil(np.log(SPEED_RANGE[1]) / step)) + 1)
    n = len(axis)
    best, best_lag = -1.0, 0
    for lag in lags:
        if lag >= 0:
            v = float(np.dot(density[lag:], reference_density[:n - lag]))
        else:
            v = float(np.dot(density[:n + lag], reference_density[-lag:]))
        if v > best:
            best, best_lag = v, lag
    # parabolic refinement between neighbouring lags
    def score(lag):
        if lag >= 0:
            return float(np.dot(density[lag:], reference_density[:n - lag]))
        return float(np.dot(density[:n + lag], reference_density[-lag:]))
    a, b, c = score(best_lag - 1), best, score(best_lag + 1)
    denom = a - 2 * b + c
    frac = 0.5 * (a - c) / denom if denom < 0 else 0.0
    return float(np.exp((best_lag + frac) * step))


def line_peak(f, power, centre: float, half: float):
    """(frequency, dB over the local median) of the strongest bin within
    centre ± half, or None."""
    m = (f > centre - half) & (f < centre + half)
    if m.sum() < 5:
        return None
    pm, fm = power[m], f[m]
    k = int(np.argmax(pm))
    floor = float(np.median(pm))
    if floor <= 0:
        return None
    frequency = float(fm[k])
    if 0 < k < len(pm) - 1 and min(pm[k - 1], pm[k + 1]) > 0:
        # parabola through the log power of the peak and its neighbours
        a, b, c = np.log(pm[k - 1]), np.log(pm[k]), np.log(pm[k + 1])
        denom = a - 2 * b + c
        if denom < 0:
            frequency += 0.5 * (a - c) / denom * float(fm[1] - fm[0])
    return frequency, float(10 * np.log10(pm[k] / floor))


def speed_from_audio(f, power, s: float, standard: str):
    """s refined from both analogue audio carriers, if found near s·f at
    their ratio; else None."""
    f1, f2 = AUDIO_CARRIERS_HZ[standard]
    p1 = line_peak(f, power, s * f1, AUDIO_SEARCH * s * f1)
    p2 = line_peak(f, power, s * f2, AUDIO_SEARCH * s * f2)
    if not p1 or not p2 or p1[1] < AUDIO_LINE_DB or p2[1] < AUDIO_LINE_DB:
        return None
    if abs((p2[0] / p1[0]) / (f2 / f1) - 1) > AUDIO_RATIO_TOLERANCE:
        return None
    return 0.5 * (p1[0] / f1 + p2[0] / f2)


def speed_from_line_period(b: np.ndarray, s: float, standard: str):
    """(speed, correlation) from the period of the demodulated RF near
    H/s, or None if it does not repeat line by line."""
    lo, hi = LINE_BAND_HZ[standard]
    z = Spectrum(b).analytic(s * lo, s * hi)
    fi = np.diff(np.unwrap(np.angle(z)))
    n = len(fi) // LINE_DECIMATE * LINE_DECIMATE
    d = fi[:n].reshape(-1, LINE_DECIMATE).mean(axis=1)
    d = d - d.mean()
    rate = RATE_HZ / LINE_DECIMATE
    size = 1 << int(np.ceil(np.log2(2 * len(d))))
    spec = np.fft.rfft(d, size)
    ac = np.fft.irfft(spec * np.conj(spec), size)
    lag0 = LINE_PERIOD_S[standard] / s * rate
    lo_lag, hi_lag = int(lag0 * (1 - LINE_SEARCH)), int(np.ceil(lag0 * (1 + LINE_SEARCH)))
    if hi_lag + 1 >= len(d) // 2:
        return None
    k = lo_lag + int(np.argmax(ac[lo_lag:hi_lag + 1]))
    if k in (lo_lag, hi_lag):
        return None                     # no peak inside the window
    q = float(ac[k] / ac[0])
    if q < LINE_MIN_CORRELATION:
        return None
    a, bb, c = ac[k - 1], ac[k], ac[k + 1]
    denom = a - 2 * bb + c
    frac = 0.5 * (a - c) / denom if denom < 0 else 0.0
    period = (k + frac) / rate
    return LINE_PERIOD_S[standard] / period, q


# ---------------------------------------------------------------------------
# Start-up timeline
# ---------------------------------------------------------------------------


@dataclass
class Timeline:
    times_s: np.ndarray                 # block starts
    rms: np.ndarray                     # LSB
    excess_db: np.ndarray               # RF power in the speed band over the floor
    speed: np.ndarray                   # NaN where silent
    audio_locked: np.ndarray            # speed from the audio carriers
    line_q: np.ndarray | None = None    # the line-to-line correlation; NaN where not read


def block_spectra(rf: np.ndarray):
    n = int(BLOCK_S * RATE_HZ)
    for i in range(0, len(rf) - n + 1, n):
        b = np.asarray(rf[i:i + n], dtype=np.float64)
        f, p = welch(b, BLOCK_SEGMENT)
        yield i / RATE_HZ, float(np.std(b)), f, p


def start_timeline(rf: np.ndarray, standard: str) -> Timeline:
    """The block timeline of a capture's first seconds."""
    blocks = list(block_spectra(rf))
    if not blocks:
        raise ValueError("cut shorter than one block")
    f = blocks[0][2]
    powers = np.array([b[3] for b in blocks])
    band = (f >= SPEED_BAND_HZ[0]) & (f <= SPEED_BAND_HZ[1])
    # The floor: per bin, the quietest tenth of the blocks (the silent lead
    # where there is one; else the RF's own floor, which only lowers excess).
    floor = np.quantile(powers, 0.1, axis=0)
    band_floor = floor[band].sum()
    excess_db = np.array([10 * np.log10(max(p[band].sum(), 1e-30) / band_floor) for p in powers])
    # The floor taken from a silent lead is only meaningful if the cut has
    # one; with RF throughout, nothing is silent.
    silent = excess_db < SILENT_DB
    if (~silent).sum() == 0:
        raise ValueError("no RF in the cut")
    n_ref = max(1, int(REFERENCE_S / BLOCK_S))
    axis = log_axis(*SPEED_BAND_HZ)
    excess = np.clip(powers - floor, 0.0, None)
    reference = excess[-n_ref:].mean(axis=0)
    reference_density = log_density(f, reference, axis)
    speeds = np.full(len(blocks), np.nan)
    locked = np.zeros(len(blocks), dtype=bool)
    line_q = np.full(len(blocks), np.nan)
    n_block = int(BLOCK_S * RATE_HZ)
    for k, p in enumerate(excess):
        if silent[k]:
            continue
        s = speed_from_spectrum(f, p, reference_density, axis)
        if s >= LINE_MIN_SPEED:
            line = speed_from_line_period(np.asarray(rf[k * n_block:(k + 1) * n_block], dtype=np.float64),
                                          s, standard)
            if line is not None:
                s, line_q[k] = line
        a = speed_from_audio(f, powers[k], s, standard)
        if a is not None:
            locked[k] = True
            if np.isnan(line_q[k]):
                s = a
        speeds[k] = s
    return Timeline(np.array([b[0] for b in blocks]), np.array([b[1] for b in blocks]),
                    excess_db, speeds, locked, line_q)


def first_run(mask: np.ndarray, length: int) -> int | None:
    """Index of the first run of `length` consecutive True, or None."""
    run = 0
    for i, v in enumerate(mask):
        run = run + 1 if v else 0
        if run >= length:
            return i - length + 1
    return None


def summarise_start(t: Timeline) -> dict:
    """Silent lead, onset, run-up and settling from a timeline, read on the
    speed's running median; and the disturbed blocks after the onset, where
    the block's own speed or RF power leaves that of its neighbours (the
    spectrum of a block whose spot crosses tracks is not the locked one)."""
    silent = np.isnan(t.speed)
    onset = int(np.argmin(silent)) if (~silent).any() else None
    n_ref = int(REFERENCE_S / BLOCK_S)
    out = {"blocks": len(t.times_s), "silent_lead_s": None, "onset_s": None,
           "at_speed_from_start": False, "nominal_s": None, "run_up_s": None,
           "marks_s": {}, "overshoot": None, "settle_s": None, "disturbed_s": [],
           "rms_silent": None, "rms_locked": float(np.median(t.rms[-n_ref:]))}
    if onset is None:
        return out
    out["onset_s"] = float(t.times_s[onset])
    out["silent_lead_s"] = float(t.times_s[onset]) if onset > 0 else 0.0
    if onset > 0:
        out["rms_silent"] = float(np.median(t.rms[:onset]))
    raw = np.nan_to_num(t.speed, nan=0.0)
    speed = ndimage.median_filter(raw, size=SPEED_MEDIAN_BLOCKS, mode="nearest")
    power = ndimage.median_filter(t.excess_db, size=SPEED_MEDIAN_BLOCKS, mode="nearest")
    disturbed = ((np.abs(raw - speed) > DISTURBED_SPEED * np.maximum(speed, 1e-3))
                 | (t.excess_db < power - DISTURBED_DB))
    disturbed[:onset + SPEED_MEDIAN_BLOCKS] = False
    out["disturbed_s"] = [float(v) for v in t.times_s[disturbed]]
    hold = max(1, int(NOMINAL_HOLD_S / BLOCK_S))
    near = np.abs(speed - 1.0) < NOMINAL_TOLERANCE
    start_near = first_run(near[onset:], hold)
    if start_near is None:
        return out
    nominal = onset + start_near
    out["at_speed_from_start"] = start_near == 0 and onset == 0
    out["nominal_s"] = float(t.times_s[nominal])
    out["run_up_s"] = float(t.times_s[nominal] - t.times_s[onset])
    for mark in SPEED_MARKS:
        hit = np.nonzero(speed[onset:] >= mark)[0]
        out["marks_s"][str(mark)] = float(t.times_s[onset + hit[0]]) if len(hit) else None
    first99 = out["marks_s"].get("0.99")
    if first99 is not None:
        k99 = int(np.searchsorted(t.times_s, first99))
        out["overshoot"] = float(np.max(speed[k99:]) - 1.0)
        outside = np.nonzero(~near[k99:])[0]
        last_out = k99 + outside[-1] if len(outside) else k99 - 1
        out["settle_s"] = (float(t.times_s[last_out + 1]) if last_out + 1 < len(t.times_s)
                           else None)
    return out


def timeline_of(entry: dict) -> Timeline:
    """The timeline stored in a start entry."""
    tl = entry["timeline"]
    rms = tl.get("rms") or [entry.get("rms_locked") or 0.0] * len(tl["t"])
    return Timeline(np.array(tl["t"]), np.array(rms, dtype=float),
                    np.array(tl["excess_db"]),
                    np.array([np.nan if v is None else v for v in tl["speed"]]),
                    np.array(tl["audio"]),
                    np.array([np.nan if v is None else v for v in tl.get("line_q", [None] * len(tl["t"]))]))


# ---------------------------------------------------------------------------
# Lines
# ---------------------------------------------------------------------------


HANN_NOISE_BANDWIDTH = 1.5             # bins: a line's power summed over its bins, over this


def find_lines(x: np.ndarray, threshold_db: float = SPUR_DB,
               max_count: int = SPUR_MAX_COUNT) -> list[dict]:
    """Narrow lines over the local median floor: frequency (Hz, at the
    nominal 40 MSPS), dB over the floor, and power (LSB²)."""
    f, p = welch(x, SPUR_SEGMENT)
    floor = ndimage.median_filter(p, size=SPUR_FLOOR_BINS, mode="nearest")
    with np.errstate(divide="ignore", invalid="ignore"):
        ratio = 10 * np.log10(p / floor)
    candidates = np.nonzero((ratio > threshold_db) & (f > SPUR_MIN_HZ))[0]
    peaks = [i for i in candidates if p[i] == p[max(0, i - 5):i + 6].max()]
    peaks.sort(key=lambda i: -ratio[i])
    out = []
    for i in sorted(peaks[:max_count]):
        # Hann spreads a line over ±2 bins; their sum over the window's
        # noise bandwidth is the line's power.
        line_power = float(p[max(0, i - 2):i + 3].sum()) / HANN_NOISE_BANDWIDTH
        out.append({"frequency_hz": float(f[i]), "over_floor_db": float(ratio[i]),
                    "power": line_power})
    return out


def line_power_at(x: np.ndarray, frequency_hz: float) -> tuple[float, float]:
    """(power, dB over the local floor) of the line nearest `frequency_hz`
    within ±SPUR_MATCH_HZ."""
    f, p = welch(x, SPUR_SEGMENT)
    m = np.abs(f - frequency_hz) <= SPUR_MATCH_HZ
    idx = np.nonzero(m)[0]
    k = idx[int(np.argmax(p[idx]))]
    lo, hi = max(0, k - SPUR_FLOOR_BINS // 2), k + SPUR_FLOOR_BINS // 2
    floor = float(np.median(p[lo:hi]))
    power = float(p[max(0, k - 2):k + 3].sum()) / HANN_NOISE_BANDWIDTH
    return power, float(10 * np.log10(p[k] / floor))


# ---------------------------------------------------------------------------
# Second-order products of the subcarriers
# ---------------------------------------------------------------------------

# (n_I, n_II): the product at n_I·f_I + n_II·f_II, phase n_I·θ_I + n_II·θ_II.
PRODUCTS = {"f_II − f_I": (-1, 1), "f_I + f_II": (1, 1), "2f_I": (2, 0), "2f_II": (0, 2),
            "2f_I − f_II": (2, -1), "2f_II − f_I": (-1, 2)}
SUBCARRIER_HALF_HZ = {"NTSC": 150e3, "PAL": 120e3}   # ±100 kHz deviation (§8) and margin
FLOOR_OFFSET_HZ = 37e3                  # the floor: the same detection, off frequency


class Spectrum:
    """One FFT of a real record, from which band-limited analytic signals
    are taken."""

    def __init__(self, x: np.ndarray):
        x = np.asarray(x, dtype=np.float64)
        self.n = len(x)
        self.spectrum = np.fft.fft(x - x.mean())
        self.freqs = np.fft.fftfreq(self.n, 1 / RATE_HZ)

    def analytic(self, lo: float, hi: float) -> np.ndarray:
        gain = ((self.freqs >= lo) & (self.freqs <= hi)).astype(float) * 2.0
        return np.fft.ifft(self.spectrum * gain)


def subcarrier_products(x: np.ndarray, standard: str) -> dict:
    """Each product's amplitude, coherent with the subcarriers' measured
    phases, relative to subcarrier I's mean amplitude (dB), and its floor:
    the same detection against a reference FLOOR_OFFSET_HZ off frequency.

    A product made after the subcarriers were read (the player) or by the
    disc carries the phase n_I·θ_I + n_II·θ_II exactly, whatever the audio
    and its deviation; the video and the EFM do not, and average out."""
    spec = Spectrum(x)
    f1, f2 = AUDIO_CARRIERS_HZ[standard]
    half = SUBCARRIER_HALF_HZ[standard]
    z1 = spec.analytic(f1 - half, f1 + half)
    z2 = spec.analytic(f2 - half, f2 + half)
    a1 = float(np.mean(np.abs(z1)))
    a2 = float(np.mean(np.abs(z2)))
    th1 = np.unwrap(np.angle(z1))
    th2 = np.unwrap(np.angle(z2))
    t = np.arange(spec.n) / RATE_HZ
    trim = slice(spec.n // 50, spec.n - spec.n // 50)   # the FFT's wrap at the ends
    out = {"subcarrier_I": a1, "subcarrier_II_re_I_db": 20 * np.log10(a2 / a1)}
    for name, (n1, n2) in PRODUCTS.items():
        fp = n1 * f1 + n2 * f2
        width = (abs(n1) + abs(n2)) * half
        zp = spec.analytic(fp - width, fp + width)
        ref = n1 * th1 + n2 * th2
        c = np.mean((zp * np.exp(-1j * ref))[trim])
        floor = np.mean((zp * np.exp(-1j * (ref + 2 * np.pi * FLOOR_OFFSET_HZ * t)))[trim])
        out[name] = {"frequency_hz": fp, "re_I_db": float(20 * np.log10(abs(c) / a1)),
                     "floor_re_I_db": float(20 * np.log10(abs(floor) / a1))}
    return out


# ---------------------------------------------------------------------------
# Echo: the beat after each sync edge
# ---------------------------------------------------------------------------

# At the leading sync edge the carrier steps from blanking to sync tip
# (IEC 60857 §9.2: 8.1 → 7.6 MHz; IEC 60856: 7.1 → 6.757 MHz). An echo
# of delay τ and gain g carries the blanking frequency on for τ after the
# edge, under the sync tip's: the envelope beats at their difference with
# relative amplitude g, from the edge to τ, and is steady after it. While
# the echo repeats the front porch (τ under 1.5 µs) the beat's phase is the
# same on every line, since the FM's phase is continuous: it is in the
# envelope's mean over the lines. Beyond, it repeats picture, and its phase
# differs from line to line: it is in the variance (g²/2). Both are taken,
# the variance less its floor at the sync tip's end. Each line is scaled to
# its sync tip's end, which holds the echo's steady part g·cos φ: under one
# beat period (2 µs NTSC, 2.9 µs PAL) that offset cannot be told from the
# beat, and the gain reads up to 6 dB high. It detects and sizes an echo;
# it does not calibrate one. (The ripple of the log
# spectrum, the cepstrum's measure, cannot be used: the FM spectrum's own
# structure reads as an echo of −6 to −10 dB at 0.5–0.9 µs on the model's
# RF, which has none.)
EDGE_BEAT_HZ = {"NTSC": 8.1e6 - 7.6e6, "PAL": 7.1e6 - 6.757e6}
EDGE_WINDOW_S = (-1.0e-6, 4.4e-6)       # about 0H; the sync tip lasts 4.7 µs
EDGE_FLOOR_S = (3.6e-6, 4.3e-6)         # the floor: the sync tip's end
EDGE_SETTLE_S = 0.4e-6                  # the edge's own transient: the readout, the filters
EDGE_STEP_S = 0.05e-6


def edge_beat_profile(x: np.ndarray, edges_s: np.ndarray, standard: str):
    """(times about 0H, gain, edges used, floor): the envelope after each
    leading sync edge, each line's normalised to its sync tip's end. The
    beat's phase differs from line to line, so at each instant its variance
    across the lines is g²/2 while the echo lasts; the variance at the sync
    tip's end is the floor."""
    z = Spectrum(x).analytic(*CARRIER_BAND_HZ[standard])
    env = np.abs(z)
    offsets = np.arange(EDGE_WINDOW_S[0], EDGE_WINDOW_S[1], EDGE_STEP_S)
    floor_mask = (offsets >= EDGE_FLOOR_S[0]) & (offsets <= EDGE_FLOOR_S[1])
    margin = int(2e-6 * RATE_HZ) + len(x) // 50
    rows = []
    for h in edges_s:
        idx = np.round((h + offsets) * RATE_HZ).astype(int)
        if idx[0] < margin or idx[-1] >= len(x) - margin:
            continue
        row = env[idx]
        rows.append(row / np.mean(row[floor_mask]))
    if len(rows) < 2:
        raise ValueError("no sync edges")
    rows = np.array(rows)
    variance = np.var(rows, axis=0)
    floor = float(np.mean(variance[floor_mask]))
    # The coherent part: the mean's ripple about the sync tip's level, and
    # the same a quarter of the beat's period later (its quadrature).
    ripple = rows.mean(axis=0) - 1.0
    quarter = int(round(0.25 / EDGE_BEAT_HZ[standard] / EDGE_STEP_S))
    quadrature = np.concatenate([ripple[quarter:], np.zeros(quarter)])
    power = ripple ** 2 + quadrature ** 2 + 2 * (variance - floor)
    return offsets, np.sqrt(np.clip(power, 0.0, None)), len(rows), floor


def echo_from_profile(offsets, gain) -> dict:
    """The plateau's gain (median from EDGE_SETTLE_S to where it falls
    below half its peak) and that delay."""
    m = (offsets >= EDGE_SETTLE_S) & (offsets < EDGE_FLOOR_S[0])
    g = gain[m]
    t = offsets[m]
    peak = float(g.max())
    below = np.nonzero(g < 0.5 * peak)[0]
    end = int(below[0]) if len(below) else len(g)
    plateau = float(np.median(g[:max(end, 1)]))
    return {"gain_db": float(20 * np.log10(max(plateau, 1e-9))),
            "delay_us": float(t[min(end, len(t) - 1)] * 1e6) if end else None,
            "peak_db": float(20 * np.log10(max(peak, 1e-9)))}


def edge_times(x: np.ndarray, standard: str) -> np.ndarray:
    import line_lock as ll
    times, _, _ = ll.sync_times(x, std=ll.STANDARDS[standard.lower()])
    return times


# ---------------------------------------------------------------------------
# Rot: the carrier and its noise along the disc
# ---------------------------------------------------------------------------

CARRIER_BAND_HZ = {"NTSC": (6.0e6, 11.0e6), "PAL": (5.0e6, 9.5e6)}
# Between the subcarriers' deviation (IEC 60857 §8: 2.30 and 2.81 MHz,
# ±100 kHz) and, on PAL, between the subcarriers' tops (1.07 MHz) and the
# video carrier's lower sidebands: the disc's own noise and little else.
BACKGROUND_BAND_HZ = {"NTSC": (2.45e6, 2.66e6), "PAL": (1.25e6, 1.45e6)}
ENVELOPE_SMOOTH_S = 0.5e-6
LOW_ENVELOPE = 0.5                      # a sample whose envelope is below half the median
AM_BAND_HZ = (10e3, 1.0e6)              # the envelope's fluctuation, below the subcarriers' AM
SWEEP_FRAMES = 2                        # the cut at each position
SWEEP_POSITIONS = 120


def envelope(spec: Spectrum, band) -> np.ndarray:
    z = spec.analytic(*band)
    n = max(1, int(ENVELOPE_SMOOTH_S * RATE_HZ))
    return np.convolve(np.abs(z), np.ones(n) / n, mode="same")


def position_measures(x: np.ndarray, standard: str) -> dict:
    """Carrier level (LSB rms of the carrier band), background re carrier
    (dB in the background band's width), the share of samples with a low
    envelope, and the envelope's fluctuation (rms over mean, 10 kHz–1 MHz)
    over the good samples."""
    spec = Spectrum(x)
    p = np.abs(spec.spectrum) ** 2
    f = np.abs(spec.freqs)
    band = CARRIER_BAND_HZ[standard]
    bg = BACKGROUND_BAND_HZ[standard]
    carrier = p[(f >= band[0]) & (f <= band[1])].sum()
    background = p[(f >= bg[0]) & (f <= bg[1])].sum()
    env = envelope(spec, band)
    trim = env[len(env) // 50: -len(env) // 50]
    median = float(np.median(trim))
    low = float(np.mean(trim < LOW_ENVELOPE * median))
    e = np.fft.rfft(trim - trim.mean())
    fe = np.fft.rfftfreq(len(trim), 1 / RATE_HZ)
    e[(fe < AM_BAND_HZ[0]) | (fe > AM_BAND_HZ[1])] = 0
    am = float(np.std(np.fft.irfft(e, len(trim))) / trim.mean())
    out = {"carrier_rms": float(np.sqrt(carrier * 2) / len(x)),
           "background_re_carrier_db": float(10 * np.log10(background / carrier)),
           "low_share": low, "am": am, "envelope_median": median}
    out.update(blank_line_snr(x, standard))
    return out


def blank_line_snr(x: np.ndarray, standard: str) -> dict:
    """The video SNR of the blank lines (lines 11–15 of each field, which the
    disc leaves at blanking; the outliers plan's measure, from
    audio_efm_levels.py): noise the programme does not carry."""
    import audio_efm_levels as ael
    _, _, _, noise = ael.carrier_amplitude(x, ael.STANDARDS[standard.lower()])
    if not noise:
        return {"video_snr_db": None, "blank_lines": 0}
    std = ael.STANDARDS[standard.lower()]
    return {"video_snr_db": float(20 * np.log10(std.signal / np.sqrt(float(np.mean(noise))))),
            "blank_lines": len(noise)}


def sweep_capture(label: str, source: str, standard: str, frames: int, out_dir: Path,
                  positions: int) -> list[dict]:
    rows = []
    for k in range(positions):
        start = int((k + 0.5) * frames / positions)
        path = out_dir / "sweep" / f"{cat.slug(label)}_{start}.s16"
        if not cat.cut(source, start, SWEEP_FRAMES, path, standard):
            continue
        try:
            x = np.fromfile(path, dtype=np.int16)
            row = {"capture_frame": start}
            row.update(position_measures(x, standard))
            rows.append(row)
        finally:
            path.unlink(missing_ok=True)
    return rows


# ---------------------------------------------------------------------------
# Jumps: the spot crossing tracks
# ---------------------------------------------------------------------------

# As the spot crosses a track the carrier falls to its minimum between the
# tracks (the S11 note's −12 dB at p/2, deeper with the land) and rises
# again: one dip per track. In play the envelope does not fall below 0.4 of
# its median except in a dropout, which is short and does not repeat.
JUMP_RATE_HZ = 1e6                      # the envelope decimated to 1 µs
JUMP_SMOOTH_S = 3e-6                    # its smoothing: dips of tens of µs survive
JUMP_LOW = 0.4                          # a dip: below 0.4 of the median ...
JUMP_HIGH = 0.75                        # ... and back above 0.75 before the next
JUMP_MERGE_S = 1.0e-3                   # dips closer than 1 ms belong to one jump
JUMP_MIN_DIPS = 3                       # a jump crosses at least three tracks
JUMP_CHUNK_S = 0.5


def decimated_envelope(rf, standard: str) -> np.ndarray:
    """The carrier band's envelope at JUMP_RATE_HZ, over the whole cut."""
    step = int(RATE_HZ / JUMP_RATE_HZ)
    chunk = int(JUMP_CHUNK_S * RATE_HZ)
    out = []
    n_smooth = max(1, int(JUMP_SMOOTH_S * RATE_HZ))
    for a in range(0, len(rf) - step, chunk):
        x = np.asarray(rf[a:a + chunk], dtype=np.float64)
        if len(x) < step * 4:
            break
        z = Spectrum(x).analytic(*CARRIER_BAND_HZ[standard])
        e = np.convolve(np.abs(z), np.ones(n_smooth) / n_smooth, mode="same")
        out.append(e[: len(e) // step * step].reshape(-1, step).mean(axis=1))
    return np.concatenate(out) if out else np.zeros(0)


def envelope_dips(env: np.ndarray, reference: float) -> np.ndarray:
    """Indices of the envelope's minima below JUMP_LOW × reference, each
    separated from the next by a rise above JUMP_HIGH × reference."""
    dips, in_dip, best = [], False, 0
    low, high = JUMP_LOW * reference, JUMP_HIGH * reference
    for i, v in enumerate(env):
        if not in_dip and v < low:
            in_dip, best = True, i
        elif in_dip:
            if v < env[best]:
                best = i
            if v > high:
                dips.append(best)
                in_dip = False
    return np.array(dips, dtype=int)


def find_jumps(env: np.ndarray, reference: float, after_s: float = 0.0) -> list[dict]:
    """Track crossings: runs of dips no more than JUMP_MERGE_S apart, with at
    least JUMP_MIN_DIPS. Each with its start (first dip), duration (first to
    last dip), the tracks crossed (dips) and the crossing rate over its
    first, middle and last thirds."""
    dips = envelope_dips(env, reference)
    dips = dips[dips >= int(after_s * JUMP_RATE_HZ)]
    if len(dips) == 0:
        return []
    groups, current = [], [dips[0]]
    merge = JUMP_MERGE_S * JUMP_RATE_HZ
    for d in dips[1:]:
        if d - current[-1] <= merge:
            current.append(d)
        else:
            groups.append(current)
            current = [d]
    groups.append(current)
    out = []
    for g in groups:
        if len(g) < JUMP_MIN_DIPS:
            continue
        g = np.array(g) / JUMP_RATE_HZ
        intervals = np.diff(g)
        thirds = np.array_split(intervals, 3)
        out.append({"start_s": float(g[0]), "duration_s": float(g[-1] - g[0]), "tracks": int(len(g)),
                    "rate_hz": [float(1 / np.median(t)) if len(t) else None for t in thirds]})
    return out


def survey_jumps(label: str, source: str, standard: str, out_dir: Path, seconds: float) -> dict:
    frames = int(np.ceil(seconds * FRAME_RATE[standard]))
    cut_path = out_dir / "starts" / f"{cat.slug(label)}_jumps.s16"
    if not cat.cut(source, 0, frames, cut_path, standard):
        return {"error": "ld-cut gave no samples"}
    try:
        rf = np.memmap(cut_path, dtype=np.int16, mode="r")
        env = decimated_envelope(rf, standard)
        tail = env[-int(REFERENCE_S * JUMP_RATE_HZ):]
        reference = float(np.median(tail))
        # before the RF is up to speed the carrier is outside the band
        on = np.nonzero(env > JUMP_HIGH * reference)[0]
        first = on[0] / JUMP_RATE_HZ if len(on) else 0.0
        return {"standard": standard, "seconds": len(rf) / RATE_HZ, "carrier_from_s": float(first),
                "jumps": find_jumps(env, reference, first)}
    finally:
        cut_path.unlink(missing_ok=True)


# ---------------------------------------------------------------------------
# Mode: start
# ---------------------------------------------------------------------------


def standards(catalogue_dirs) -> dict:
    out = {}
    for d in catalogue_dirs:
        path = Path(d) / "catalogue.json"
        if path.exists():
            for label, entry in json.loads(path.read_text()).items():
                out[label] = entry.get("capture_standard", "NTSC")
    return out


def survey_start(label: str, source: str, standard: str, out_dir: Path,
                 seconds: float, keep: bool) -> dict:
    frames = int(np.ceil(seconds * FRAME_RATE[standard]))
    cut_path = out_dir / "starts" / f"{cat.slug(label)}.s16"
    if not cat.cut(source, 0, frames, cut_path, standard):
        return {"error": "ld-cut gave no samples"}
    try:
        rf = np.memmap(cut_path, dtype=np.int16, mode="r")
        t = start_timeline(rf, standard)
        entry = {"standard": standard, "seconds": len(rf) / RATE_HZ}
        entry.update(summarise_start(t))
        entry["timeline"] = {"t": [round(v, 3) for v in t.times_s.tolist()],
                             "speed": [None if np.isnan(v) else round(float(v), 5) for v in t.speed],
                             "excess_db": [round(float(v), 2) for v in t.excess_db],
                             "audio": [bool(v) for v in t.audio_locked],
                             "rms": [round(float(v), 2) for v in t.rms],
                             "line_q": [None if np.isnan(v) else round(float(v), 3) for v in t.line_q]}
        n_ref = int(REFERENCE_S * RATE_HZ)
        locked = np.asarray(rf[-n_ref:], dtype=np.float64)
        locked_power = float(np.var(locked))
        entry["rf_power"] = locked_power
        lead = entry["silent_lead_s"] or 0.0
        if lead >= SILENT_MIN_S:
            silent = np.asarray(rf[:int((lead - BLOCK_S) * RATE_HZ)], dtype=np.float64)
            lines = find_lines(silent)
            for line in lines:
                power, over = line_power_at(locked, line["frequency_hz"])
                line["re_rf_db"] = float(10 * np.log10(line["power"] / locked_power))
                line["in_rf_re_rf_db"] = float(10 * np.log10(power / locked_power))
                line["in_rf_over_floor_db"] = over
            entry["silent_lines"] = lines
        return entry
    finally:
        if not keep:
            cut_path.unlink(missing_ok=True)


def spans(times, gap: float = 1.5 * BLOCK_S, most: int = 6) -> str:
    """Consecutive disturbed blocks joined into spans: '3.60–3.64, 4.60'."""
    if not times:
        return "—"
    groups = [[times[0], times[0]]]
    for v in times[1:]:
        if v - groups[-1][1] <= gap:
            groups[-1][1] = v
        else:
            groups.append([v, v])
    text = ", ".join(f"{a:.2f}" if a == b else f"{a:.2f}–{b:.2f}" for a, b in groups[:most])
    return text + (f" (+{len(groups) - most})" if len(groups) > most else "")


def fmt(v, spec="{:.2f}", none="—"):
    return none if v is None else spec.format(v)


def write_start_markdown(path: Path, results: dict) -> None:
    rows = ["| Capture | Silent lead (s) | Onset (s) | Speed 0.1 / 0.5 / 0.9 / 0.99 (s) | "
            "Run-up (s) | Overshoot (%) | Settled (s) | Disturbed (s) | Lines in the lead |",
            "|---|---|---|---|---|---|---|---|---|"]
    for label, e in results.items():
        if "error" in e:
            rows.append(f"| {label} | {e['error']} | | | | | | | |")
            continue
        m = e.get("marks_s", {})
        marks = " / ".join(fmt(m.get(k), "{:.2f}") for k in ("0.1", "0.5", "0.9", "0.99"))
        if e.get("at_speed_from_start"):
            marks = "at speed from the start"
        over = None if e.get("overshoot") is None else 100 * e["overshoot"]
        rows.append(f"| {label} | {fmt(e.get('silent_lead_s'))} | {fmt(e.get('onset_s'))} | {marks} | "
                    f"{fmt(e.get('run_up_s'))} | {fmt(over)} | {fmt(e.get('settle_s'))} | "
                    f"{spans(e.get('disturbed_s', []))} | {len(e.get('silent_lines', [])) or '—'} |")
    lines_rows = ["", "## Lines over a silent lead", "",
                  "Frequency at the nominal 40 MSPS. dB re RF: the line's power over the "
                  "locked RF's total power; 'in RF' is the same line measured in the locked RF.",
                  "", "| Capture | Frequency (MHz) | Over floor, lead (dB) | re RF, lead (dB) | "
                  "re RF, in RF (dB) | Over floor, in RF (dB) |", "|---|---|---|---|---|---|"]
    for label, e in results.items():
        for line in e.get("silent_lines", []):
            lines_rows.append(f"| {label} | {line['frequency_hz'] / 1e6:.6f} | "
                              f"{line['over_floor_db']:.1f} | {line['re_rf_db']:.1f} | "
                              f"{line['in_rf_re_rf_db']:.1f} | {line['in_rf_over_floor_db']:.1f} |")
    path.write_text("# Start of capture\n\n" + "\n".join(rows + lines_rows) + "\n")


EXCERPT_POSITIONS = ("start", "middle", "end")


def excerpt_sources(manifest: dict, catalogue_dirs, only: str | None, extra) -> list[tuple]:
    """(label, position, standard, path) of each catalogue excerpt, then of
    each `--rf LABEL=PATH` (ld-creator's RF, NTSC unless the label says PAL)."""
    out = []
    for d in catalogue_dirs:
        path = Path(d) / "catalogue.json"
        if not path.exists():
            continue
        for label, entry in json.loads(path.read_text()).items():
            if label not in manifest or (only and only not in label):
                continue
            standard = entry.get("capture_standard", "NTSC")
            for pos in EXCERPT_POSITIONS:
                f = Path(d) / "excerpts" / f"{cat.slug(label)}_{pos}.s16"
                if f.exists() and pos in entry.get("excerpts", {}):
                    out.append((label, pos, standard, f))
    for item in extra:
        label, path = item.split("=", 1)
        out.append((label, "model", "PAL" if "PAL" in label else "NTSC", Path(path)))
    return out


EXCERPT_MAX_SAMPLES = 1 << 23           # 210 ms: the catalogue's excerpts are 133 ms; longer RF is cut


def measure_excerpt(mode: str, path: Path, standard: str) -> dict:
    x = np.fromfile(path, dtype=np.int16, count=EXCERPT_MAX_SAMPLES).astype(np.float64)
    if mode == "products":
        return subcarrier_products(x, standard)
    offsets, gain, lines, floor = edge_beat_profile(x, edge_times(x, standard), standard)
    out = echo_from_profile(offsets, gain)
    out.update({"edges": lines, "floor_db": float(10 * np.log10(floor)),
                "profile_db": [round(float(20 * np.log10(max(v, 1e-9))), 1)
                               for v in gain[::int(0.25e-6 / EDGE_STEP_S)]]})
    return out


def write_products_markdown(path: Path, results: dict) -> None:
    names = list(PRODUCTS)
    rows = ["# Products of the subcarriers", "",
            "Each product's amplitude coherent with the subcarriers' measured phases, "
            "re subcarrier I's (dB); its floor, the same detection 37 kHz off, in brackets.", "",
            "| Excerpt | II re I (dB) | " + " | ".join(names) + " |",
            "|---|---|" + "---|" * len(names)]
    for key, r in results.items():
        if "error" in r:
            rows.append(f"| {key} | {r['error']} |" + " |" * len(names))
            continue
        cells = [f"{r[n]['re_I_db']:.1f} ({r[n]['floor_re_I_db']:.1f})" for n in names]
        rows.append(f"| {key} | {r['subcarrier_II_re_I_db']:.1f} | " + " | ".join(cells) + " |")
    path.write_text("\n".join(rows) + "\n")


def write_echo_markdown(path: Path, results: dict) -> None:
    rows = ["# Echo: the beat after the sync edge", "",
            "The envelope's variance across the lines after each leading sync edge, less the sync "
            "tip's end: an echo beats there from the edge to its delay. Its plateau from 0.4 µs as an "
            "echo's gain (dB), the delay where it falls to half, and its peak.", "",
            "| Excerpt | Edges | Gain (dB) | Delay (µs) | Peak (dB) |", "|---|---|---|---|---|"]
    for key, r in results.items():
        if "error" in r:
            rows.append(f"| {key} | {r['error']} | | | |")
            continue
        rows.append(f"| {key} | {r['edges']} | {r['gain_db']:.1f} | {fmt(r['delay_us'])} | "
                    f"{r['peak_db']:.1f} |")
    path.write_text("\n".join(rows) + "\n")


def write_rot_markdown(path: Path, results: dict) -> None:
    rows = ["# Carrier and noise along the disc", "",
            "Per capture, over its positions: the carrier level re the capture's median (dB), the "
            "background between the subcarriers re the carrier (dB), the share of samples with "
            "the envelope below half its median, the envelope's fluctuation (10 kHz–1 MHz, "
            "rms over mean), and the blank lines' video SNR. Median and the worst 5 %.", "",
            "| Capture | Positions | Carrier: 5 % (dB) | Background: median / 95 % (dB) | "
            "Low share: median / 95 % | AM: median / 95 % | Video SNR: median / 5 % (dB) |",
            "|---|---|---|---|---|---|---|"]
    for label, r in results.items():
        if isinstance(r, dict) and "error" in r:
            rows.append(f"| {label} | {r['error']} | | | | | |")
            continue
        c = np.array([v["carrier_rms"] for v in r])
        snr = np.array([v["video_snr_db"] for v in r if v.get("video_snr_db") is not None])
        snr_cell = f"{np.median(snr):.1f} / {np.percentile(snr, 5):.1f}" if len(snr) else "—"
        c_db = 20 * np.log10(c / np.median(c))
        b = np.array([v["background_re_carrier_db"] for v in r])
        low = np.array([v["low_share"] for v in r])
        am = np.array([v["am"] for v in r])
        rows.append(f"| {label} | {len(r)} | {np.percentile(c_db, 5):.1f} | "
                    f"{np.median(b):.1f} / {np.percentile(b, 95):.1f} | "
                    f"{np.median(low):.2e} / {np.percentile(low, 95):.2e} | "
                    f"{np.median(am):.3f} / {np.percentile(am, 95):.3f} | {snr_cell} |")
    path.write_text("\n".join(rows) + "\n")




def write_jumps_markdown(path: Path, results: dict) -> None:
    rows = ["# Track crossings in the first seconds", "",
            "Each crossing: its start (s), duration (ms), tracks crossed, and the crossing rate "
            "(kHz) over its first, middle and last thirds.", "",
            "| Capture | Carrier from (s) | Crossings |", "|---|---|---|"]
    for label, r in results.items():
        if "error" in r:
            rows.append(f"| {label} | {r['error']} | |")
            continue
        items = []
        for j in r["jumps"]:
            rates = "/".join("—" if v is None else f"{v / 1e3:.1f}" for v in j["rate_hz"])
            items.append(f"{j['start_s']:.3f}: {j['duration_s'] * 1e3:.2f} ms, {j['tracks']}, {rates}")
        rows.append(f"| {label} | {r['carrier_from_s']:.2f} | {'; '.join(items) or '—'} |")
    path.write_text("\n".join(rows) + "\n")


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("mode", choices=["start", "products", "echo", "rot", "jumps"])
    parser.add_argument("--manifest", type=Path, default=Path("build/captures/manifest.yaml"))
    parser.add_argument("--catalogue", action="append",
                        default=["build/captures/catalogue", "build/captures/catalogue_pal"])
    parser.add_argument("--output-dir", type=Path, default=Path("build/captures/artefacts"))
    parser.add_argument("--only", help="only labels containing this text")
    parser.add_argument("--seconds", type=float, default=15.0, help="start: the cut")
    parser.add_argument("--positions", type=int, default=SWEEP_POSITIONS, help="rot: positions")
    parser.add_argument("--rf", action="append", default=[], metavar="LABEL=FILE.s16",
                        help="products, echo: ld-creator RF measured as an excerpt")
    parser.add_argument("--keep", action="store_true", help="start: keep the cuts")
    parser.add_argument("--redo", action="store_true", help="measure again")
    args = parser.parse_args(argv)

    args.output_dir.mkdir(parents=True, exist_ok=True)
    manifest = cat.read_manifest(args.manifest)
    stds = standards(args.catalogue)
    json_path = args.output_dir / f"{args.mode}.json"
    results = json.loads(json_path.read_text()) if json_path.exists() else {}

    def save():
        json_path.write_text(json.dumps(results, indent=1))

    if args.mode in ("products", "echo"):
        for label, pos, standard, path in excerpt_sources(manifest, args.catalogue, args.only, args.rf):
            key = f"{label} ({pos})"
            if key in results and not args.redo:
                continue
            print(f"{key} ...", flush=True)
            try:
                results[key] = measure_excerpt(args.mode, path, standard)
            except ValueError as exc:
                results[key] = {"error": str(exc)}
            save()
        writer = write_products_markdown if args.mode == "products" else write_echo_markdown
        writer(args.output_dir / f"{args.mode}.md", results)
        return 0

    labels = [k for k in manifest if not args.only or args.only in k]
    catalogue = {}
    for d in args.catalogue:
        path = Path(d) / "catalogue.json"
        if path.exists():
            catalogue.update(json.loads(path.read_text()))
    for label in labels:
        if label in results and not args.redo:
            continue
        print(f"{label} ...", flush=True)
        standard = stds.get(label, "NTSC")
        try:
            if args.mode == "start":
                results[label] = survey_start(label, manifest[label], standard,
                                              args.output_dir, args.seconds, args.keep)
            elif args.mode == "jumps":
                results[label] = survey_jumps(label, manifest[label], standard,
                                              args.output_dir, args.seconds)
            else:
                frames = catalogue.get(label, {}).get("frames")
                if not frames:
                    results[label] = {"error": "not in the catalogue"}
                else:
                    results[label] = sweep_capture(label, manifest[label], standard, frames,
                                                   args.output_dir, args.positions)
        except ValueError as exc:
            results[label] = {"error": str(exc)}
        save()
    if args.mode == "start":
        for e in results.values():
            if "timeline" in e:
                kept = {k: e[k] for k in ("standard", "seconds", "timeline", "rf_power", "silent_lines",
                                          "rms_silent") if k in e}
                summary = summarise_start(timeline_of(e))
                if kept.get("rms_silent") is not None:
                    summary["rms_silent"] = kept["rms_silent"]
                e.clear()
                e.update(summary)
                e.update(kept)
        save()
    ordered = {k: results[k] for k in manifest if k in results}
    writer = {"start": write_start_markdown, "rot": write_rot_markdown,
              "jumps": write_jumps_markdown}[args.mode]
    writer(args.output_dir / f"{args.mode}.md", ordered)
    return 0


if __name__ == "__main__":
    sys.exit(main())
