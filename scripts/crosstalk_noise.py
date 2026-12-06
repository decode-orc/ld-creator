# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Crosstalk and surface noise measured on real captures, NTSC or PAL.

Real-disc validation plan Tasks 3.3 and 3.4 (outliers plan Task 4.3; PAL
plan Task 9.2). Works on the RF line-locked by `line_lock.py` (2730 samples
per line, 12 fsc), as the analytic signal of the carrier band (4.5–12 MHz:
above the audio carriers and the EFM, below the carrier's second-harmonic
products). With `--standard pal` the RF is frame-locked instead (12 fsc,
2 128 137 samples per frame, so 3405.0192 per line), the carrier band is
IEC 60856's (3.5–10.5 MHz, `rf_analysis.PAL`), the flat lines are blank
lines of PAL's vertical interval, and a colour frame is four frames (PAL's
subcarrier repeats every 8 fields), not two.

Crosstalk (S11 note, "Adjacent tracks"). The readout is linear, so a
neighbour adds `ε·z_n` to the followed track's `z`, with `z_n` the
neighbour's own carrier-band signal. Where `z_n` is known, `ε` is the
coefficient of a least-squares fit:

- ``stills``: CAV, one frame per revolution, so the neighbour beside a line
  is the same line of the previous (inner) or next (outer) frame. In a run
  of identical frames the neighbours carry the followed picture. At a run's
  last frame the outer neighbour is the next run's first frame, and at its
  first frame the inner neighbour is the previous run's last: fitting the
  boundary frame on [its run-mate, the other run's frame] gives ε, and the
  same fit on an interior frame, with a frame of another run that is not
  its neighbour, gives the null.
- ``clv``: the neighbour is the signal read one revolution earlier or
  later. On the flat blanking lines 11–15 of each field the followed track
  is a single tone; the residual of a per-line tone fit is fitted on the
  signal read a lag T earlier and later, T searched within ±0.5 % of the
  revolution period found from the line timing (`capture_survey.rotation_hz`).
  Lags within 8 lines of a whole number of fields are masked: there the
  shifted flat line lands on another vertical interval, whose residual
  repeats every field and correlates whatever the crosstalk. Near 58 mm a
  CLV revolution is two fields, so every lag is masked and the radius
  cannot be measured this way.

Noise (S9 note, "Surface noise"; S12, "Detector noise"):

- ``noise``: lines that repeat in every frame (the VITS and VBI lines) are
  averaged coherently over the frames, each frame's line referred to the
  average by one complex factor (the FM phase differs from frame to frame).
  The two colour-frame parities are averaged apart (the subcarrier inverts
  every frame). The residual is noise plus crosstalk, split into its
  in-phase (AM) and quadrature (PM) parts against each frame's copy of the
  average. Additive noise has equal AM and PM densities at every offset
  from the carrier; recorded source noise and the player's jitter are PM
  only, concentrated at low offsets; pit-edge jitter would be PM extending
  to high offsets. The AM part gives the additive noise's CNR in 30 kHz, and
  its local power is regressed on the local |z|² along the line (additive
  noise does not follow it).

    nix develop "git+file://$PWD" --command python3 -E -B scripts/crosstalk_noise.py \\
        stills <excerpt.s16> [--json out.json]
    ... clv <excerpt.s16> --rotation-hz F --radius-mm R [--json out.json]
    ... noise <excerpt.s16> [--json out.json]
    ... scan "<catalogue label>" --scan FIRST LAST STEP --json out.json
    (each with [--standard pal])

``scan`` finds the still runs: at each capture frame it cuts three frames
and reads the first two whole frames' CAV picture numbers and the rms of
their luma difference. Identical content with advancing picture numbers is
a recorded run; a repeated picture number is the player holding a still.

Imports nothing from ld-creator.
"""

from __future__ import annotations

import argparse
import json
import math
import sys
from pathlib import Path

import numpy as np
from scipy import fft as sfft

from dataclasses import dataclass

import line_lock as ll
import reference_demod as rd
import rf_analysis as ra

RF_RATE_HZ = rd.RF_RATE_HZ

LINES = 525
SPL = ll.SAMPLES_PER_LINE                      # 2730
FH = 1 / ll.LINE_S
LOCKED_RATE = SPL * FH                         # 42.95 MHz
BAND_HZ = (4.5e6, 12.0e6)
BAND_EDGE_HZ = 0.3e6
ACTIVE_US = (11.0, 61.0)                       # picture part of a line, after the burst
FLAT_LINES = (11, 12, 13, 14, 15, 274, 275, 276, 277, 278)  # blanking in both fields
# Lines the same in every frame: blanking, VITS and VIRS; not the VBI code lines 10, 16-18
# (and 273, 279-281), whose picture numbers change.
NOISE_LINES = (11, 12, 13, 14, 15, 19, 20, 21, 274, 275, 276, 277, 278, 282, 283, 284)
STILL_RATIO = 4.0      # consecutive frames whose difference is under 4× the run's floor are identical


@dataclass(frozen=True)
class Geometry:
    """A standard's frame geometry for the locked RF.

    `colour_frames` is the distance between frames whose subcarrier has the
    same phase on the locked grid: NTSC 2 (227.5 cycles a line inverts it
    every frame), PAL 4 (fsc = 283.75 fH + 25 Hz: 0.75 cycle a frame
    against a frame-locked grid). `field_lines` is the half-frame used to
    mask CLV lags.
    """
    name: str
    lock: ll.LockStandard
    lines: int
    samples_per_line: float
    locked_rate: float
    band_hz: tuple
    flat_lines: tuple
    noise_lines: tuple
    colour_frames: int
    blanking_hz: float
    clean_offsets_hz: tuple
    am_spectrum_top_hz: float
    vbi_lines: tuple
    scan_lines: range

    @property
    def frame_samples(self) -> int:
        return int(round(self.samples_per_line * self.lines))


NTSC = Geometry(
    name="NTSC", lock=ll.NTSC, lines=LINES, samples_per_line=SPL, locked_rate=LOCKED_RATE,
    band_hz=BAND_HZ, flat_lines=FLAT_LINES, noise_lines=NOISE_LINES, colour_frames=2,
    blanking_hz=8.1e6, clean_offsets_hz=((1.3e6, 2.0e6), (3.0e6, 3.7e6)),
    am_spectrum_top_hz=3.75e6, vbi_lines=(17, 18, 280, 281), scan_lines=range(40, 250))

PAL = Geometry(
    name="PAL", lock=ll.PAL, lines=625,
    samples_per_line=ll.PAL_SAMPLES_PER_FRAME / 625,          # 3405.0192
    locked_rate=ll.PAL_SAMPLES_PER_FRAME * 25.0,              # 12 fsc, 53.2 MHz
    band_hz=ra.PAL.carrier_band_hz,                           # 3.5-10.5 MHz
    # Blank in both fields of the IEC 60856 vertical interval, clear of the
    # §10 code lines 16-18 and 329-331 and the §9.1.3 test lines 19, 20,
    # 332 and 333 (and of lines 13 and 326, which carry a signal on GGV1011).
    flat_lines=(8, 9, 10, 11, 12, 320, 321, 322, 323, 324, 325),
    noise_lines=(8, 9, 10, 11, 12, 14, 15, 19, 21, 22, 320, 321, 322, 323, 324, 325,
                 327, 328, 332, 334, 335),
    colour_frames=4, blanking_hz=7.1e6,
    # Offsets clear of the subcarriers' products in the carrier's AM
    # (f_II − f_I = 0.38 MHz, f_I = 0.68, f_II = 1.07, f_I + f_II = 1.75 and
    # 2 f_II = 2.13 MHz) and of the EFM below 1.75 MHz, inside the band.
    clean_offsets_hz=((2.25e6, 2.75e6), (2.9e6, 3.3e6)),
    am_spectrum_top_hz=3.35e6, vbi_lines=(17, 18, 330, 331), scan_lines=range(40, 300))

GEOMETRIES = {"ntsc": NTSC, "pal": PAL}


# ---------------------------------------------------------------------------
# Line-locked frames and the analytic carrier band
# ---------------------------------------------------------------------------


def frame_start_numbers(numbers: np.ndarray, geo: Geometry = NTSC, rf=None,
                        times=None) -> np.ndarray:
    """Line numbers (line_lock's count) of frame line 1 in the series
    (`line_lock.frame_starts`): NTSC field 1 starts after its vertical
    interval at frame line 10, followed by the next gap 263 lines on; PAL,
    given the RF and its 0H times, where a broad pulse starts on 0H."""
    return ll.frame_starts(numbers, geo.lock, rf, times)


def _timing(rf: np.ndarray, geo: Geometry):
    numbers, times = ll.line_timing(rf, geo.lock)
    starts = frame_start_numbers(numbers, geo, rf, times)
    starts = starts[(starts >= numbers[0]) & (starts + geo.lines <= numbers[-1])]
    return numbers, times, starts


def locked_frames(rf: np.ndarray, max_frames: int | None = None, geo: Geometry = NTSC):
    """Whole frames of line-locked RF, shape (frames, 525, 2730), float32,
    with the frame-line-1 numbers used. PAL: frame-locked, shape (frames,
    2 128 137), line l starting at (l − 1)·3405.0192 (not reshaped, since a
    line is not a whole number of samples)."""
    numbers, times, starts = _timing(rf, geo)
    if max_frames:
        starts = starts[:max_frames]
    if geo is PAL:
        return ll.frame_locked_rf(rf, numbers, times, starts), starts
    if starts.size == 0:
        return np.zeros((0, LINES, SPL), np.float32), starts
    x = np.asarray(rf, dtype=np.float64)
    out = np.empty((starts.size, LINES, SPL), np.float32)
    for i, s in enumerate(starts):
        grid = s + np.arange(LINES * SPL) / SPL
        out[i] = ll.windowed_sinc(x, ll.line_time(numbers, times, grid) * RF_RATE_HZ
                                  ).reshape(LINES, SPL)
    return out, starts


def line_samples(geo: Geometry) -> int:
    """Samples kept per line: the whole samples of one line period."""
    return int(geo.samples_per_line)


def locked_lines(rf: np.ndarray, frame_lines, max_frames: int | None = None,
                 geo: Geometry = NTSC):
    """Selected frame lines (1-based) of every whole frame, line-locked:
    shape (frames, len(frame_lines), 2730), float64. PAL: each line from
    its own 0H on the frame-locked grid's rate, 3405 samples."""
    numbers, times, starts = _timing(rf, geo)
    if max_frames:
        starts = starts[:max_frames]
    x = np.asarray(rf, dtype=np.float64)
    pad = 300                      # samples either side, for the band filter's edges
    n = line_samples(geo)
    out = np.empty((starts.size, len(frame_lines), n + 2 * pad))
    for i, s0 in enumerate(starts):
        for j, ln in enumerate(frame_lines):
            grid = s0 + ln - 1 + (np.arange(n + 2 * pad) - pad) / geo.samples_per_line
            out[i, j] = ll.windowed_sinc(x, ll.line_time(numbers, times, grid,
                                                         line_s=geo.lock.line_s) * RF_RATE_HZ)
    return out, starts, pad


def band_mask(n: int, rate: float, band=BAND_HZ, edge=BAND_EDGE_HZ) -> np.ndarray:
    """One-sided raised-cosine band for an analytic signal (×2 on positive f)."""
    f = np.fft.fftfreq(n, 1 / rate)
    lo, hi = band
    m = np.zeros(n)
    inside = (f >= lo) & (f <= hi)
    m[inside] = 1.0
    for a, b, rising in ((lo - edge, lo, True), (hi, hi + edge, False)):
        sel = (f > a) & (f < b)
        x = (f[sel] - a) / (b - a)
        m[sel] = 0.5 - 0.5 * np.cos(np.pi * (x if rising else 1 - x))
    return 2 * m


def analytic(x: np.ndarray, rate: float = LOCKED_RATE, band=BAND_HZ) -> np.ndarray:
    """Analytic signal of a real 1-D record restricted to the band."""
    return np.fft.ifft(np.fft.fft(x) * band_mask(x.size, rate, band))


def frame_analytic(frame: np.ndarray, geo: Geometry = NTSC) -> np.ndarray:
    """Analytic carrier band of a (525, 2730) frame, same shape. PAL: of a
    frame-locked frame, returned as (625, 3405), each line from its own
    start (rounded to the nearest sample)."""
    if geo is NTSC:
        return analytic(frame.astype(np.float64).ravel()).reshape(frame.shape)
    # 2 128 137 = 3·11·64 489: zero-padded to a fast length, or the FFT
    # falls back to Bluestein's algorithm and its buffers. The padding only
    # moves the circular wrap, which lands in the vertical interval.
    size = frame.size
    x = np.zeros(sfft.next_fast_len(size), dtype=np.float64)
    x[:size] = frame.ravel()
    z = sfft.ifft(sfft.fft(x) * band_mask(x.size, geo.locked_rate, geo.band_hz))[:size]
    n = line_samples(geo)
    first = np.rint(np.arange(geo.lines) * geo.samples_per_line).astype(np.int64)
    return np.stack([z[a:a + n] for a in first])


def active_slice(geo: Geometry = NTSC) -> slice:
    a = int(ACTIVE_US[0] * 1e-6 * geo.locked_rate)
    b = int(ACTIVE_US[1] * 1e-6 * geo.locked_rate)
    return slice(a, b)


# ---------------------------------------------------------------------------
# Least-squares fits per line
# ---------------------------------------------------------------------------


def fit_lines(y: np.ndarray, regressors: list) -> tuple[np.ndarray, np.ndarray]:
    """Per-line complex least squares of y (lines, n) on regressors (each
    (lines, n)): coefficients (lines, k) and the residual (lines, n)."""
    k = len(regressors)
    coef = np.zeros((y.shape[0], k), complex)
    resid = np.empty_like(y)
    for i in range(y.shape[0]):
        a = np.column_stack([r[i] for r in regressors])
        c, *_ = np.linalg.lstsq(a, y[i], rcond=None)
        coef[i] = c
        resid[i] = y[i] - a @ c
    return coef, resid


OWN_SEGMENTS = 24    # the run-mate's factor is free per 2 µs: it follows the time-base wander


def segmented(x: np.ndarray, segments: int) -> list:
    """x (lines, n) split into `segments` regressors, each zero outside its
    stretch of the line: a complex factor per stretch follows the time-base
    wander between two reads of a track (17–20 ns rms at 0.3–1 kHz on the
    captures, about 1 rad at 8 MHz over a line), which one factor per line
    cannot."""
    edges = np.linspace(0, x.shape[1], segments + 1).astype(int)
    out = []
    for a, b in zip(edges[:-1], edges[1:]):
        r = np.zeros_like(x)
        r[:, a:b] = x[:, a:b]
        out.append(r)
    return out


def joint_coefficient(y: np.ndarray, own: np.ndarray, other: np.ndarray,
                      segments: int = OWN_SEGMENTS):
    """ε of y ≈ Σ c_l,k·own_k + ε_l·other per line (own split into segments,
    see `segmented`), with each line's phase of ε free: returns the per-line
    complex ε and the residual power fraction."""
    coef, resid = fit_lines(y, segmented(own, segments) + [other])
    return coef[:, -1], float(np.sum(np.abs(resid) ** 2) / np.sum(np.abs(y) ** 2))


def difference_power(za: np.ndarray, zb: np.ndarray, cols=None,
                     segments: int = OWN_SEGMENTS) -> float:
    """Power of za − Σ c_k·zb_k (complex per line and segment), relative to
    za's power."""
    cols = cols or slice(None)
    a, b = za[:, cols], zb[:, cols]
    _, resid = fit_lines(a, segmented(b, segments))
    return float(np.sum(np.abs(resid) ** 2) / np.sum(np.abs(a) ** 2))


def coherent_epsilon(eps_lines: np.ndarray, weights: np.ndarray | None = None):
    """Magnitude of ε from per-line estimates whose phase varies line to
    line (the neighbour's FM phase): the rms of |ε_l| less the null's bias
    is the caller's; here the weighted rms."""
    w = np.ones(eps_lines.size) if weights is None else weights
    return float(math.sqrt(np.sum(w * np.abs(eps_lines) ** 2) / np.sum(w)))


# ---------------------------------------------------------------------------
# Still runs (CAV)
# ---------------------------------------------------------------------------


def still_runs(z: np.ndarray, ratio: float = STILL_RATIO, geo: Geometry = NTSC):
    """Difference powers of frames a colour frame apart (NTSC two, PAL four)
    and the runs of identical frames.

    Returns (d, runs): d[k] the active-picture difference power of frames k
    and k+c relative to frame k (c the colour frame); runs a list of (first,
    last) frame indices over which every such difference stays under
    `ratio` × the smallest.
    """
    c = geo.colour_frames
    cols = active_slice(geo)
    d = np.array([difference_power(z[k], z[k + c], cols) for k in range(z.shape[0] - c)])
    floor = float(np.min(d)) if d.size else 0.0
    same = d < ratio * floor
    runs, k, n = [], 0, z.shape[0]
    while k < n:
        if k + c < n and same[k]:
            j = k + c
            while j + 1 < n and same[j + 1 - c]:     # frame j + 1 matches frame j + 1 − c
                j += 1
            runs.append((k, j))
            k = j + 1
        else:
            runs.append((k, k))
            k += 1
    return d, runs


def stills_crosstalk(z: np.ndarray, runs, geo: Geometry = NTSC):
    """ε at each run boundary, and the null from interior frames.

    NTSC's chroma inverts from frame to frame, so a frame's copy in its run
    is the frame two away (the same colour frame; PAL's four away). For a
    boundary between runs A (…, a_last − c, a_last) and B (b_first,
    b_first + c, …): the outer neighbour of a_last is b_first, so a_last ≈
    k·(a_last − c) + ε·b_first; the inner neighbour of b_first is a_last,
    so b_first ≈ k·(b_first + c) + ε·a_last. The null fits an interior frame
    of A on its copy c away and on B's frame b_first + 1 (not a neighbour
    of it). Every fit uses the active picture only; runs need c + 1 frames
    or more.
    """
    c = geo.colour_frames
    cols = active_slice(geo)
    out = []
    for (a0, a1), (b0, b1) in zip(runs[:-1], runs[1:]):
        if a1 - a0 < c or b1 - b0 < c:
            continue
        rec = {"boundary": [a1, b0]}
        eps_o, _ = joint_coefficient(z[a1][:, cols], z[a1 - c][:, cols], z[b0][:, cols])
        eps_i, _ = joint_coefficient(z[b0][:, cols], z[b0 + c][:, cols], z[a1][:, cols])
        mid = a0 + (a1 - a0) // 2
        mate = mid + c if mid + c <= a1 else mid - c
        eps_n, _ = joint_coefficient(z[mid][:, cols], z[mate][:, cols], z[b0 + 1][:, cols])
        rec["outer_db"] = 20 * math.log10(coherent_epsilon(eps_o))
        rec["inner_db"] = 20 * math.log10(coherent_epsilon(eps_i))
        rec["null_db"] = 20 * math.log10(coherent_epsilon(eps_n))
        rec["eps_outer_lines"] = eps_o
        rec["eps_inner_lines"] = eps_i
        rec["eps_null_lines"] = eps_n
        out.append(rec)
    return out


def excess_over_null_db(eps: np.ndarray, null: np.ndarray):
    """ε² less the null's mean |ε|² (the noise's contribution to each line's
    estimate), in dB, with a ±2σ interval from the lines' scatter."""
    p, q = np.abs(eps) ** 2, np.abs(null) ** 2
    m = p.mean() - q.mean()
    se = math.sqrt(p.var() / p.size + q.var() / q.size)
    to_db = lambda v: 10 * math.log10(v) if v > 0 else float("-inf")
    return to_db(m), to_db(m - 2 * se), to_db(m + 2 * se)


# ---------------------------------------------------------------------------
# CLV: the neighbour is the signal read one revolution earlier or later
# ---------------------------------------------------------------------------

OWN_HALF_HZ = 150e3            # the followed flat line's carrier and its slow wander
FLAT_SPAN_US = (12.0, 60.0)
CLV_LAG_SPAN = 0.005           # search ±0.5 % of the revolution period (f_rot to about 0.07 %)
FIELD_GUARD_LINES = 8          # lags within this of a whole number of fields are masked
GROUP_S = 5 * 63.6e-6          # consecutive flat lines of one field, summed coherently


def high_passed_band(rf: np.ndarray, rate: float = RF_RATE_HZ, centre: float = 8.1e6,
                     half: float = OWN_HALF_HZ, chunk: int = 1 << 22,
                     band: tuple = BAND_HZ) -> np.ndarray:
    """Analytic carrier band less its part within ±half of the blanking
    carrier: on a flat line the followed track's own signal is removed and
    the neighbour's beat against it is kept.

    One FFT over the whole excerpt (the ±half notch is a brick wall, whose
    response is too long to filter in blocks), in single precision and with
    the mask built in chunks: a 100-frame excerpt peaks at about 2.2 GB, not
    the 9 GB a float64 full-spectrum chain needs. The float32 rounding is
    near −110 dB, far below the crosstalk measured.
    Returns complex64 of the excerpt's length.
    """
    # Zero-padded to a fast length: an excerpt's own length can have a large
    # prime factor, which sends the FFT to Bluestein's algorithm and its
    # buffers (13 GB for 100 frames). The padding only changes the circular
    # wrap at the excerpt's two ends.
    size = rf.size
    n = sfft.next_fast_len(size, real=True)
    x = np.zeros(n, dtype=np.float32)
    x[:size] = rf
    x[:size] -= np.float32(np.mean(x[:size], dtype=np.float64))
    spec = sfft.rfft(x, workers=-1)
    del x
    lo, hi = band
    for a in range(0, spec.size, chunk):
        f = np.arange(a, min(a + chunk, spec.size)) * (rate / n)
        m = np.zeros(f.size)
        m[(f >= lo) & (f <= hi)] = 1.0
        for e0, e1, rising in ((lo - BAND_EDGE_HZ, lo, True), (hi, hi + BAND_EDGE_HZ, False)):
            sel = (f > e0) & (f < e1)
            u = (f[sel] - e0) / (e1 - e0)
            m[sel] = 0.5 - 0.5 * np.cos(np.pi * (u if rising else 1 - u))
        m[np.abs(f - centre) <= half] = 0.0
        spec[a:a + f.size] *= (2 * m).astype(np.float32)
    full = np.zeros(n, dtype=np.complex64)
    full[:spec.size] = spec
    del spec
    return sfft.ifft(full, overwrite_x=True, workers=-1)[:size]


def flat_segments(times: np.ndarray, numbers: np.ndarray, starts: np.ndarray,
                  rate: float = RF_RATE_HZ, flat_lines: tuple = FLAT_LINES):
    """(first sample, length, time) of the flat part of each flat blanking line."""
    a = int(FLAT_SPAN_US[0] * 1e-6 * rate)
    n = int((FLAT_SPAN_US[1] - FLAT_SPAN_US[0]) * 1e-6 * rate)
    lookup = dict(zip(numbers.tolist(), times.tolist()))
    out = []
    for s in starts:
        for ln in flat_lines:
            t = lookup.get(int(s + ln - 1))
            if t is not None:
                out.append((int(round(t * rate)) + a, n, t))
    return out


def lag_search(zh: np.ndarray, segments, period_samples: float, sign: int, drift: float,
               span: float = CLV_LAG_SPAN, group_s: float = GROUP_S):
    """Mean |ε(τ)|² against the lag τ (samples) of the neighbour, `sign` −1
    for the inner (read earlier) and +1 for the outer.

    Each segment's lag is moved by the drift of the revolution period
    (dT/dt = p/r) from the first segment's. The segments of one field (within
    `group_s`, where the drift is under a nanosecond) are summed coherently,
    since ε is one real factor; the fields' |ε|² are then averaged. Returns
    (lags, mean |ε|², number of segments used).
    """
    w = int(span * period_samples)
    lags = np.arange(-w, w + 1)
    acc = np.zeros(lags.size)
    groups = 0
    used = 0
    t0 = segments[0][2]
    c_sum = e_sum = None
    last_t = None

    def close():
        nonlocal acc, groups, c_sum, e_sum
        if c_sum is not None:
            acc += np.abs(c_sum) ** 2 / np.maximum(e_sum, 1e-30) ** 2
            groups += 1
        c_sum = e_sum = None

    for first, n, t in segments:
        centre = int(round(sign * (period_samples + drift * (t - t0) * RF_RATE_HZ)))
        lo, hi = first + centre - w, first + centre + w + n
        if lo < 0 or hi > zh.size:
            continue
        if last_t is not None and t - last_t > group_s:
            close()
        last_t = t
        y = zh[first:first + n]
        seg = zh[lo:hi]
        size = 1 << int(math.ceil(math.log2(seg.size + n)))
        c = np.fft.ifft(np.fft.fft(seg, size) * np.conj(np.fft.fft(y, size)))[: 2 * w + 1]
        energy = np.convolve(np.abs(seg) ** 2, np.ones(n), mode="valid")[: 2 * w + 1]
        c_sum = c if c_sum is None else c_sum + c
        e_sum = energy if e_sum is None else e_sum + energy
        used += 1
    close()
    return lags, acc / max(groups, 1), used


def clv_crosstalk(rf: np.ndarray, rotation_hz: float, radius_mm: float,
                  pitch_m: float = 1.6667e-6, geo: Geometry = NTSC):
    """ε (dB) of the inner and outer neighbours on a CLV excerpt, with the
    lag found (µs from one revolution) and the null (the median over lags)."""
    numbers, times = ll.line_timing(rf, geo.lock)
    starts = frame_start_numbers(numbers, geo, rf, times)
    segs = flat_segments(times, numbers, starts, flat_lines=geo.flat_lines)
    zh = high_passed_band(rf, centre=geo.blanking_hz, band=geo.band_hz)
    period = RF_RATE_HZ / rotation_hz
    drift = pitch_m / (radius_mm * 1e-3)
    # A lag of a whole number of fields puts the shifted flat line on
    # another vertical interval, whose residual repeats every field: such
    # lags correlate whatever the crosstalk, and are masked.
    line_s = geo.lock.line_s
    field = 0.5 * geo.lines * line_s * RF_RATE_HZ
    guard = FIELD_GUARD_LINES * line_s * RF_RATE_HZ
    out = {"period_fields": period / field}
    for name, sign in (("inner", -1), ("outer", +1)):
        lags, e2, count = lag_search(zh, segs, period, sign, drift)
        total = period + sign * lags   # |the shift| in samples: |sign·period + lag|
        free = np.abs(total / field - np.round(total / field)) * field > guard
        out[name] = {"lines": count, "masked_fraction": float(1 - free.mean())}
        if free.sum() < 10:
            out[name]["error"] = "every lag in the window is within the field guard"
            continue
        e2, lags = e2[free], lags[free]
        k = int(np.argmax(e2))
        null = float(np.median(e2))
        spread = float(np.std(e2))
        out[name].update({"lines": count, "peak_db": 10 * math.log10(e2[k]),
                     "null_db": 10 * math.log10(null),
                     "excess_db": 10 * math.log10(max(e2[k] - null, 1e-30)),
                     "peak_over_null_sigma": (e2[k] - null) / spread if spread > 0 else None,
                     "lag_us": float(lags[k] / RF_RATE_HZ * 1e6),
                     "lag_frac": float(lags[k] / period)})
    return out


# ---------------------------------------------------------------------------
# Coherent average of repeated lines, and the residual's dependence
# ---------------------------------------------------------------------------


def coherent_average(lines: np.ndarray, iterations: int = 3):
    """Average of the same line over frames, shape (frames, n) → (n,), each
    frame referred to the average by one complex factor; with the residuals."""
    avg = lines.mean(axis=0)
    ref = lines[0]
    for _ in range(iterations):
        c = (np.conj(ref)[None, :] * lines).sum(axis=1) / np.sum(np.abs(ref) ** 2)
        aligned = lines / c[:, None]
        avg = aligned.mean(axis=0)
        ref = avg
    c = (np.conj(avg)[None, :] * lines).sum(axis=1) / np.sum(np.abs(avg) ** 2)
    resid = lines - c[:, None] * avg[None, :]
    # The average holds 1/F of each frame's noise: scale the residual to the
    # noise of one frame.
    f = lines.shape[0]
    return avg, resid * math.sqrt(f / (f - 1)), c


# ---------------------------------------------------------------------------
# Noise: in-phase (AM) and quadrature (PM) parts of the residual
# ---------------------------------------------------------------------------

LOW_OFFSET_HZ = (50e3, 400e3)      # PM from the recorded video's noise and the player's jitter
# Offsets clear of the audio carriers' products in the carrier's AM (f_II − f_I
# = 0.51 MHz, f_I = 2.30 MHz, f_II = 2.81 MHz) and of the EFM's (below about
# 1.2 MHz), and above the slow wander: what remains there is noise.
CLEAN_OFFSETS_HZ = ((1.3e6, 2.0e6), (3.0e6, 3.7e6))


def am_pm(resid: np.ndarray, avg: np.ndarray, c: np.ndarray):
    """In-phase and quadrature parts of each frame's residual against that
    frame's own copy of the average, c·avg, as real records (frames, n) in
    the average's amplitude units."""
    ref = c[:, None] * avg[None, :]
    q = resid * np.conj(ref) / np.maximum(np.abs(ref), 1e-30)
    return q.real, q.imag


def one_sided_density(x: np.ndarray, rate: float = LOCKED_RATE):
    """Mean periodogram of real records (frames, n), one-sided, per Hz."""
    n = x.shape[1]
    w = np.hanning(n)
    spec = np.abs(np.fft.rfft(x * w[None, :], axis=1)) ** 2
    spec = 2 * spec.mean(axis=0) / (rate * np.sum(w ** 2))
    return np.fft.rfftfreq(n, 1 / rate), spec


def band_mean(f, s, band):
    """Mean of s over a band (lo, hi) or over several such bands."""
    bands = band if isinstance(band[0], tuple) else (band,)
    sel = np.zeros(f.size, bool)
    for lo, hi in bands:
        sel |= (f >= lo) & (f <= hi)
    return float(np.mean(s[sel]))


def noise_line(z_frames: np.ndarray, cols: slice | None = None, geo: Geometry = NTSC):
    """Noise of one repeated line over frames (frames, n): the two colour-
    frame parities averaged separately (the subcarrier inverts every frame;
    PAL: the four frames of its colour sequence).

    Returns the carrier power (mean |avg|²/2), the densities of the AM and PM
    parts at low offsets (50–400 kHz) and at the clean offsets, the CNR in
    30 kHz from each, the AM-over-PM spectrum in 0.1 MHz steps, and the
    regression of the AM part's local power on the local |avg|².

    For additive noise of one-sided density N₀ the in-phase part of the
    analytic residual has one-sided density 2·N₀ near zero offset (the band
    folds about the carrier), as the quadrature part does:
    CNR(30 kHz) = (|z|²/2)/(N₀·30 kHz) with N₀ half the in-phase density.
    """
    cols = cols or slice(None)
    ams, pms, avgs = [], [], []
    for parity in range(geo.colour_frames):
        sub = z_frames[parity::geo.colour_frames][:, cols]
        if sub.shape[0] < 3:
            continue
        avg, resid, c = coherent_average(sub)
        am, pm = am_pm(resid, avg, c)
        ams.append(am)
        pms.append(pm)
        avgs.append(avg)
    am, pm = np.concatenate(ams), np.concatenate(pms)
    env2 = np.concatenate([np.repeat(np.abs(a)[None, :] ** 2, x.shape[0], 0) for a, x in zip(avgs, ams)])
    f, s_am = one_sided_density(am, geo.locked_rate)
    _, s_pm = one_sided_density(pm, geo.locked_rate)
    carrier = float(np.mean(env2)) / 2
    clean = geo.clean_offsets_hz
    out = {"carrier_power": carrier,
           "am_low": band_mean(f, s_am, LOW_OFFSET_HZ), "pm_low": band_mean(f, s_pm, LOW_OFFSET_HZ),
           "am_high": band_mean(f, s_am, clean), "pm_high": band_mean(f, s_pm, clean)}
    cnr = lambda density: 10 * math.log10(carrier / (0.5 * density * 30e3))
    out["cnr_30khz_db"] = cnr(out["am_high"])          # the AM part, clear of the products
    out["cnr_30khz_pm_db"] = cnr(out["pm_high"])
    out["cnr_30khz_am_low_db"] = cnr(out["am_low"])
    out["pm_over_am_low_db"] = 10 * math.log10(out["pm_low"] / out["am_low"])
    out["pm_over_am_high_db"] = 10 * math.log10(out["pm_high"] / out["am_high"])
    out["am_spectrum_db"] = {f"{lo / 1e6:.1f}": 10 * math.log10(band_mean(f, s_am, (lo, lo + 1e5)) / band_mean(f, s_pm, (lo, lo + 1e5)))
                             for lo in np.arange(0.1e6, geo.am_spectrum_top_hz, 0.1e6)}
    # Additive: the AM part's absolute power does not follow the envelope.
    kernel = np.ones(64) / 64
    p = np.convolve(np.mean(am ** 2, axis=0), kernel, mode="same")[64:-64]
    e = np.convolve(np.mean(env2, axis=0), kernel, mode="same")[64:-64]
    if np.std(e) > 0:
        slope, icpt = np.polyfit(e / e.mean(), p / p.mean(), 1)
        half = am.shape[0] // 2
        sl = []
        for part in (am[:half], am[half:]):
            pp = np.convolve(np.mean(part ** 2, axis=0), kernel, mode="same")[64:-64]
            sl.append(np.polyfit(e / e.mean(), pp / pp.mean(), 1)[0])
        out["am_power_vs_envelope_slope"] = float(slope)
        out["am_power_vs_envelope_slope_spread"] = float(abs(sl[0] - sl[1]))
        out["envelope_range"] = float(np.ptp(e) / e.mean())
    return out


# ---------------------------------------------------------------------------
# Scan for still runs (CAV)
# ---------------------------------------------------------------------------

SCAN_LINES = range(40, 250)        # frame lines sampled (field 1 picture)
SCAN_US = np.arange(15.0, 55.0, 0.5)


def pal_frame_pictures_and_luma(rf: np.ndarray):
    """`frame_pictures_and_luma` for PAL: the frame-locked video (mV) on the
    CVBS lattice, the picture number by the PAL comparator's §10 decoder,
    and the luma of frame lines 40–299 at 15–55 µs every 0.5 µs."""
    import cvbs_compare_pal as cp
    numbers, times = ll.line_timing(rf, ll.PAL)
    starts = ll.whole_frame_starts(numbers, ll.PAL, rf=rf, times=times)
    video, _ = ll.frame_locked_video(rf, numbers, times, starts)
    # Luma only: four 4fsc samples are one subcarrier period.
    out = []
    for v in video:
        luma = np.convolve(v, np.ones(4) / 4, mode="same")
        picture = cp.read_vbi(v).picture
        grid = np.array([[float(cp.zero_h(ln)) + u * cp.RATE_PER_US for u in SCAN_US]
                         for ln in PAL.scan_lines])
        out.append((picture, np.interp(grid, np.arange(luma.size), luma)))
    return out


def frame_pictures_and_luma(rf: np.ndarray, geo: Geometry = NTSC):
    """Per whole frame of a short excerpt: its CAV picture number (lines
    17/18, or 280/281) and its luma on a coarse grid (IRE, frame lines
    40–249 at 15–55 µs every 0.5 µs), from the IEC chain's video."""
    if geo is PAL:
        return pal_frame_pictures_and_luma(rf)
    import capture_catalogue as cat
    import cvbs_compare as cc
    import vits_measure as vm
    from scipy import interpolate
    video, _ = vm.demodulate_block(np.asarray(rf, dtype=np.float64), vm.RF_BAND_HZ, False)
    # Luma only: a boxcar of one subcarrier period removes the chroma, which
    # inverts from frame to frame.
    width = int(round(RF_RATE_HZ / rd.FSC_HZ))
    video = np.convolve(video, np.ones(width) / width, mode="same")
    t, ph, amp = ll.sync_times(rf)
    numbers, kept = ll.number_lines(t)
    keep = np.isin(t, kept)
    times = ll.refine_with_burst(numbers, t[keep], ph[keep], amp[keep])
    starts = frame_start_numbers(numbers)
    starts = starts[(starts >= numbers[0]) & (starts + LINES <= numbers[-1])]
    spline = interpolate.CubicSpline(np.arange(video.size), video)
    n_out = np.arange(cc.LINE_SAMPLES) + cc.ORIGIN_SAMPLES
    out = []
    vbi = (17, 18, 280, 281)
    wanted = list(vbi) + list(SCAN_LINES)
    for s0 in starts:
        # Every line's 0H in one evaluation of the timing series.
        zero = dict(zip(wanted, ll.line_time(numbers, times, np.array(
            [float(s0 + ln - 1) for ln in wanted])) * RF_RATE_HZ))
        h = zero.__getitem__
        picture = None
        for ln in vbi:
            code = cc.decode_biphase(spline(h(ln) + n_out * vm.RF_PER_OUT))
            kind = cat.classify_code(code) if code is not None else None
            if kind and kind[0] == "cav_picture":
                picture = kind[1]
                break
        grid = np.array([[h(ln) + u * 1e-6 * RF_RATE_HZ for u in SCAN_US] for ln in SCAN_LINES])
        out.append((picture, spline(grid)))
    return out


def scan_capture(source: str, capture_frames, scratch: Path, progress=None,
                 geo: Geometry = NTSC):
    """For each capture frame: the first three whole frames' picture numbers
    and the rms luma difference (IRE; PAL mV) of frames 0 and 1 and of 0
    and 2."""
    import capture_catalogue as cat
    rows = []
    for f in capture_frames:
        path = scratch / f"scan_{f}.s16"
        if not cat.cut(source, f, 4, path, geo.name):
            rows.append({"capture_frame": f, "error": "no samples"})
            continue
        rf = np.fromfile(path, dtype="<i2")
        path.unlink()
        frames = frame_pictures_and_luma(rf, geo)
        if len(frames) < 3:
            rows.append({"capture_frame": f, "error": "under three whole frames"})
            continue
        (p0, a), (p1, b), (p2, c) = frames[:3]
        np.save(scratch / f"luma_{f}.npy", a.astype(np.float32))   # for comparing positions
        rms = lambda u, v: float(np.sqrt(np.mean((u - v) ** 2)))
        rows.append({"capture_frame": f, "pictures": [p0, p1, p2],
                     "luma_difference_ire": [rms(a, b), rms(a, c)]})
        if progress:
            progress(rows[-1])
    return rows


# ---------------------------------------------------------------------------
# Command line
# ---------------------------------------------------------------------------


def _json_default(o):
    if isinstance(o, np.ndarray):
        return None
    if isinstance(o, (np.floating, np.integer)):
        return o.item()
    raise TypeError


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("mode", choices=("stills", "clv", "noise", "scan"))
    parser.add_argument("rf", type=Path)
    parser.add_argument("--frames", type=int, default=40)
    parser.add_argument("--rotation-hz", type=float, help="clv: the disc's rotation rate")
    parser.add_argument("--radius-mm", type=float, help="clv: the excerpt's radius")
    parser.add_argument("--json", type=Path)
    parser.add_argument("--scan", type=int, nargs=3, metavar=("FIRST", "LAST", "STEP"),
                        help="scan: capture frames to probe; rf is then a manifest label")
    parser.add_argument("--standard", choices=sorted(GEOMETRIES), default="ntsc")
    args = parser.parse_args(argv)
    geo = GEOMETRIES[args.standard]
    out: dict = {}
    if args.mode == "scan":
        import capture_catalogue as cat
        manifest = cat.read_manifest(Path("build/captures/manifest.yaml"))
        label = [k for k in manifest if str(args.rf) in k]
        if len(label) != 1:
            parser.error("the label must match one catalogue entry")
        scratch = (args.json or Path("scan.json")).parent
        log = (args.json or Path("scan.json")).with_suffix(".rows")
        log.write_text("")

        def progress(row):
            with log.open("a") as f:
                f.write(json.dumps(row) + "\n")
        out = {"label": label[0], "rows": scan_capture(manifest[label[0]],
                                                        range(*args.scan), scratch, progress, geo)}
        text = json.dumps(out, indent=1)
        if args.json:
            args.json.write_text(text)
        print(text)
        return 0
    rf = np.memmap(args.rf, dtype="<i2", mode="r")
    if args.mode == "stills":
        frames, starts = locked_frames(rf, args.frames, geo)
        z = np.stack([frame_analytic(f, geo) for f in frames])
        del frames
        out["frames"] = int(z.shape[0])
        d, runs = still_runs(z, geo=geo)
        out["difference_db"] = [10 * math.log10(x) for x in d]
        out["runs"] = runs
        recs = stills_crosstalk(z, runs, geo)
        for r in recs:
            r["outer_excess_db"] = excess_over_null_db(r["eps_outer_lines"], r["eps_null_lines"])
            r["inner_excess_db"] = excess_over_null_db(r["eps_inner_lines"], r["eps_null_lines"])
        out["boundaries"] = recs
    elif args.mode == "clv":
        out.update(clv_crosstalk(rf, args.rotation_hz, args.radius_mm, geo=geo))
    else:
        lines, starts, pad = locked_lines(rf, geo.noise_lines, args.frames, geo)
        out["frames"] = int(lines.shape[0])
        res = {}
        for j, line in enumerate(geo.noise_lines):
            z = np.array([analytic(x, geo.locked_rate, geo.band_hz)
                          for x in lines[:, j]])[:, pad:-pad]
            res[line] = noise_line(z, active_slice(geo), geo)
        out["lines"] = res
    text = json.dumps(out, indent=1, default=_json_default)
    if args.json:
        args.json.write_text(text)
    print(text)
    return 0


if __name__ == "__main__":
    sys.exit(main())
