# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Line timing and line- or frame-locked RF from a capture, with no truth file.

1. Demodulates the RF through the IEC 60857 chain (`laservision_standard.py`,
   as `vits_measure.py rf` does), or for PAL the IEC 60856 chain, and finds
   the 0H of every normal-sync line from the video's own half-amplitude
   sync edge (PAL: below the §9.1.2 pilot burst on the sync tip).
2. Refines each 0H by the colour burst's phase (`refine_with_burst`).
3. Numbers the lines: line n is at n·H from the first one found, so lines
   whose sync was not found (the vertical interval, a dropout) leave gaps.
4. Writes the timing series: one row per line found, its number and its 0H
   in seconds from the start of the file.
5. Optionally resamples the RF by windowed-sinc interpolation at times taken
   from a spline through the 0H series:
   - NTSC, line-locked: a whole number of samples per line (default
     2730 = 12 fsc / fH), from the 0H of the first line found;
   - PAL, frame-locked: PAL 4fsc has no whole number of samples per line
     (1135.0064), only per frame (709 379; CVBS spec, PAL preset). The grid
     is a whole number of samples per frame (default 2 128 137 = 12 fsc /
     25 Hz, three per 4fsc sample), from frame line 1, with 0H of line 1
     1.5 samples before sample 0, so that every third sample falls on the
     CVBS PAL lattice (`cvbs_compare_pal.zero_h`). Frame line 1 is found
     from the vertical intervals: field 1's broad pulses start on 0H of
     line 1, field 2's in mid-line (`frame_starts`).

    nix develop "git+file://$PWD" --command python3 -E -B scripts/line_lock.py \\
        <rf.s16> --timing <timing.csv> [--locked <locked.f32>] \\
        [--samples-per-line 2730] [--frames N] [--standard pal]

The time-base error at each line is its 0H less n·H plus a constant; the
constant (the chain's delay and the file's start) is the analysis's to
remove. `--check-taps D4 D5 D7` compares that error with an ld-creator run's
recording_limiter, disc_cutter and playback_mechanics taps
(docs/reference/diagnostic-taps.md: the D7 time less the D4 time of the
same edge is the time-base error there).

`frame_locked_video` gives a PAL excerpt's video (mV) and carrier envelope on
the CVBS PAL lattice, frame by frame, so the PAL comparator's VBI decoders
and windows (`cvbs_compare_pal.py`) measure a capture as they measure a
decode.

Imports nothing from ld-creator.
"""

from __future__ import annotations

import argparse
import math
import sys
from dataclasses import dataclass
from fractions import Fraction
from pathlib import Path
from typing import Callable

import numpy as np
from scipy import interpolate

import laservision_standard as lv
import rf_analysis as ra
import vits_measure as vm

LINE_S = 1001 / 30000 / 525           # NTSC line period, 63.556 µs
SAMPLES_PER_LINE = 2730               # 12 fsc: 12 × 227.5
SINC_HALF_TAPS = 16                   # input samples each side of the output point
SINC_KAISER_BETA = 8.0
SINC_CUTOFF = 0.95                    # of the input Nyquist; the RF stops below 19 MHz
LINE_TOLERANCE = 0.02                 # a 0H more than 2 % of a line off n·H is rejected
BURST_WINDOW_US = (5.7, 7.4)          # after 0H: the comparator's burst window
BURST_CENTRE_S = 0.5e-6 * sum(BURST_WINDOW_US)
GAP_FIT_LINES = 12                    # lines found either side of a gap, in its fit
GAP_FIT_DEGREE = 4                    # follows 0.3 µs p-p at 210 Hz within 0.13 ns rms
MIN_BURST_IRE = 10.0                  # burst amplitude (peak) taken as present; nominal 20


@dataclass(frozen=True)
class LockStandard:
    """What the line timing needs of a standard.

    `field_lines` is the spacing, in lines, from field 1's first normal-sync
    line after a vertical interval to field 2's (NTSC 263: line 10 to 273;
    PAL 313: line 6 to 319), and `first_line` that line's frame line number.
    `burst_switch` marks PAL's V-switch: the burst is at 135° and 225° on
    alternate lines (BT.1700), so its phase against the continuous
    subcarrier has one constant per line parity.
    """
    name: str
    line_s: float
    lines_per_frame: int
    fsc_hz: float
    burst_window_us: tuple
    min_burst: float
    burst_switch: bool
    field_lines: int
    first_line: int
    demodulate: Callable
    sync_edges: Callable
    band: tuple

    @property
    def frame_s(self) -> float:
        return self.line_s * self.lines_per_frame


NTSC = LockStandard(
    name="NTSC", line_s=LINE_S, lines_per_frame=525, fsc_hz=lv.FSC_HZ,
    burst_window_us=BURST_WINDOW_US, min_burst=MIN_BURST_IRE, burst_switch=False,
    field_lines=263, first_line=10,
    demodulate=lambda x: vm.demodulate_block(x, vm.RF_BAND_HZ, equalise=False),
    sync_edges=vm.sync_edges, band=vm.RF_BAND_HZ)

PAL_FSC_HZ = (1135 / 4 + 1 / 625) * 15625.0    # BT.1700: 4 433 618.75 Hz
PAL_FRAME_4FSC = 709_379                       # CVBS spec, PAL preset
PAL_SAMPLES_PER_FRAME = 3 * PAL_FRAME_4FSC     # 12 fsc, 53.2 MHz: the RF to 16 MHz
PAL = LockStandard(
    name="PAL", line_s=64e-6, lines_per_frame=625, fsc_hz=PAL_FSC_HZ,
    # BT.1700 Table 2: burst from 5.6 µs for 10 cycles; the PAL comparator's
    # window, clear of both edges.
    burst_window_us=(6.0, 7.45),
    # Nominal 150 mV peak (300 mV p-p) before de-emphasis; half of it.
    min_burst=75.0, burst_switch=True, field_lines=313, first_line=6,
    demodulate=lambda x: vm.demodulate_block_pal(x), sync_edges=vm.sync_edges_pal,
    band=vm.PAL_RF_BAND_HZ)

STANDARDS = {"ntsc": NTSC, "pal": PAL}


def burst_phase(video: np.ndarray, h: float, rate_hz: float = lv.RF_RATE_HZ,
                std: LockStandard = NTSC):
    """The burst's phase against sample 0 of the block (rad), and its
    amplitude (IRE; PAL mV), from a least-squares fit at fsc over the burst
    window after the 0H at fractional sample h."""
    a = int(math.ceil(h + std.burst_window_us[0] * 1e-6 * rate_hz))
    b = int(math.floor(h + std.burst_window_us[1] * 1e-6 * rate_hz))
    w = 2 * np.pi * std.fsc_hz * np.arange(a, b) / rate_hz
    design = np.column_stack([np.cos(w), np.sin(w), np.ones_like(w)])
    (c, s, _), *_ = np.linalg.lstsq(design, video[a:b], rcond=None)
    return math.atan2(-s, c), math.hypot(c, s)


def sync_times(rf: np.ndarray, rate_hz: float = lv.RF_RATE_HZ, band=None,
               block: int = vm.BLOCK, pad: int = vm.PAD, std: LockStandard = NTSC):
    """0H of every normal-sync line found, in seconds from sample 0, with
    the burst's phase against sample 0 of the file (rad) and its amplitude
    (IRE; PAL mV).

    The RF is demodulated in overlapping blocks; an edge is kept from the
    block whose unpadded part holds it. `band` replaces NTSC's RF band.
    """
    times, phases, amps = [], [], []
    start = 0
    while start + 2 * pad < rf.size:
        stop = min(start + block, rf.size)
        x = np.asarray(rf[start:stop], dtype=np.float64)
        if band is not None and std is NTSC:
            video, _ = vm.demodulate_block(x, band, equalise=False)
        else:
            video, _ = std.demodulate(x)
        edges = std.sync_edges(video)
        lo, hi = (pad if start else 0), (video.size if stop == rf.size else video.size - pad)
        for h in edges[(edges >= lo) & (edges < hi)]:
            if h + std.burst_window_us[1] * 1e-6 * rate_hz >= video.size:
                continue
            phase, amp = burst_phase(video, h, rate_hz, std)
            times.append((start + h) / rate_hz)
            phases.append(phase - 2 * np.pi * std.fsc_hz * start / rate_hz)
            amps.append(amp)
        if stop == rf.size:
            break
        start = stop - 2 * pad
    return np.array(times), np.array(phases), np.array(amps)


def refine_with_burst(numbers: np.ndarray, times: np.ndarray, phases: np.ndarray,
                      amps: np.ndarray, line_s: float | None = None,
                      min_burst_ire: float | None = None,
                      std: LockStandard = NTSC) -> np.ndarray:
    """0H refined by the burst's phase.

    The subcarrier runs continuously through the lines (227.5 fsc per line
    and per frame, SMPTE 170M), so a line displaced by a time-base error e
    carries its burst displaced by e too: its phase against the file's
    sample 0 falls by 2π fsc e. That gives e modulo one subcarrier period,
    far more precisely than the sync edge, which resolves the period. The
    burst's fixed phase against 0H (SC-H, the chain's delay) is one constant
    for the file, the circular mean of the two estimates' difference.
    Lines whose burst is weaker than `min_burst_ire` keep their sync 0H.

    PAL's subcarrier also runs continuously (fsc = 283.75 fH + 25 Hz), but
    its burst swings ±45° about −U from line to line (the V-switch), so the
    constant is taken for each line parity apart: the line count n·H keeps
    the parity across the vertical intervals, since the switch alternates
    on every line and 625 lines make a whole number of switch periods over
    two frames.
    """
    line_s = std.line_s if line_s is None else line_s
    min_burst_ire = std.min_burst if min_burst_ire is None else min_burst_ire
    period = 1 / std.fsc_hz
    e_sync = times - numbers * line_s
    e_burst = -phases / (2 * np.pi * std.fsc_hz)
    ok = amps >= min_burst_ire
    if not ok.any():
        return times
    offset = np.zeros(times.size)
    groups = (numbers % 2 == 0, numbers % 2 == 1) if std.burst_switch else (np.ones(times.size, bool),)
    for g in groups:
        if not (g & ok).any():
            continue
        turn = np.exp(2j * np.pi * (e_burst[g & ok] - e_sync[g & ok]) / period)
        offset[g] = np.angle(np.mean(turn)) / (2 * np.pi) * period
    d = e_burst - e_sync - offset
    d -= np.round(d / period) * period
    refined = e_sync + d
    # The burst gives the error at the burst, BURST_CENTRE_S after 0H; move
    # it back to 0H along the error's local slope (an eccentric CAV disc at
    # 55 mm: 7.5e-4 s/s, 4.9 ns over the distance).
    # Second order too: e(0H) = e(b) − e'(b)·Δ + e''·Δ²/2.
    centre = 0.5e-6 * sum(std.burst_window_us)
    slope = np.gradient(refined, numbers * line_s)
    curvature = np.gradient(slope, numbers * line_s)
    refined = refined - slope * centre + 0.5 * curvature * centre ** 2
    return np.where(ok, numbers * line_s + refined, times)


def number_lines(times: np.ndarray, line_s: float = LINE_S,
                 tolerance: float = LINE_TOLERANCE):
    """Line numbers, counted from the first 0H, and the 0H kept.

    Each 0H is numbered from its predecessor kept, so a slow drift of the
    line period (a CLV disc, a speed error) does not accumulate. A 0H that
    falls more than `tolerance` of a line from a whole number of lines
    after its predecessor, or repeats a number, is dropped.
    """
    if times.size == 0:
        return np.zeros(0, dtype=np.int64), times
    numbers, kept = [0], [times[0]]
    period = line_s
    for t in times[1:]:
        steps = (t - kept[-1]) / period
        n = round(steps)
        if n < 1 or abs(steps - n) > tolerance:
            continue
        if n == 1:  # follow the measured period through consecutive lines
            period = 0.9 * period + 0.1 * (t - kept[-1])
        numbers.append(numbers[-1] + n)
        kept.append(t)
    return np.array(numbers, dtype=np.int64), np.array(kept)


def time_base_error(numbers: np.ndarray, times: np.ndarray, line_s: float = LINE_S):
    """0H less n·H, with its mean removed (seconds)."""
    e = times - numbers * line_s
    return e - e.mean()


def windowed_sinc(x: np.ndarray, positions: np.ndarray, half_taps: int = SINC_HALF_TAPS,
                  beta: float = SINC_KAISER_BETA, cutoff: float = SINC_CUTOFF,
                  chunk: int = 1 << 16) -> np.ndarray:
    """x interpolated at fractional sample positions (Kaiser-windowed sinc).

    Positions within `half_taps` of either end of x read zeros beyond it.
    """
    out = np.empty(positions.size)
    k = np.arange(-half_taps + 1, half_taps + 1)
    norm = np.i0(beta)
    for a in range(0, positions.size, chunk):
        p = positions[a:a + chunk]
        base = np.floor(p).astype(np.int64)
        idx = base[:, None] + k[None, :]
        d = p[:, None] - idx
        w = np.i0(beta * np.sqrt(np.clip(1 - (d / half_taps) ** 2, 0, None))) / norm
        h = cutoff * np.sinc(cutoff * d) * w
        valid = (idx >= 0) & (idx < x.size)
        taps = np.where(valid, x[np.clip(idx, 0, x.size - 1)], 0.0)
        out[a:a + chunk] = np.sum(taps * h, axis=1)
    return out


def line_time(numbers: np.ndarray, times: np.ndarray, grid: np.ndarray,
              gap_fit_lines: int = GAP_FIT_LINES, gap_fit_degree: int = GAP_FIT_DEGREE,
              line_s: float = LINE_S) -> np.ndarray:
    """The 0H series evaluated at fractional line numbers.

    Between consecutive lines found, a cubic spline through the 0H. Across a
    gap (the vertical interval, a dropout), a polynomial in the time-base
    error fitted to the lines found within `gap_fit_lines` either side, plus
    the straight line that makes it meet the 0H at both ends: a spline would
    carry the slope of the two end lines alone, and their timing noise,
    across the gap.
    """
    out = interpolate.CubicSpline(numbers, times)(grid)
    error = times - numbers * line_s
    for k in np.flatnonzero(np.diff(numbers) > 1):
        a, b = numbers[k], numbers[k + 1]
        near = (numbers >= a - gap_fit_lines) & (numbers <= b + gap_fit_lines)
        fit = np.polyfit(numbers[near] - a, error[near], gap_fit_degree)
        at = (grid > a) & (grid < b)
        x = grid[at] - a
        ends = np.polyval(fit, [0, b - a]) - error[[k, k + 1]]
        out[at] = grid[at] * line_s + np.polyval(fit, x) - (ends[0] + (ends[1] - ends[0]) * x / (b - a))
    return out


def locked_rf(rf: np.ndarray, numbers: np.ndarray, times: np.ndarray,
              samples_per_line: int = SAMPLES_PER_LINE, rate_hz: float = lv.RF_RATE_HZ,
              lines_per_chunk: int = 64) -> np.ndarray:
    """The RF on a line-locked grid: samples_per_line per line, from the
    first line found to the last, at times from `line_time`. float32, built
    a chunk of lines at a time, so memory stays near the output's own size
    (about 0.2 GB per 10 frames)."""
    total = (numbers[-1] - numbers[0]) * samples_per_line
    out = np.empty(total, dtype=np.float32)
    step = lines_per_chunk * samples_per_line
    for a in range(0, total, step):
        k = np.arange(a, min(a + step, total))
        grid = numbers[0] + k / samples_per_line
        t = line_time(numbers, times, grid) * rate_hz
        lo, hi = max(int(t[0]) - SINC_HALF_TAPS - 1, 0), min(int(t[-1]) + SINC_HALF_TAPS + 2, rf.size)
        out[a:a + k.size] = windowed_sinc(np.asarray(rf[lo:hi], dtype=np.float64), t - lo)
    return out


def write_timing(path: Path, numbers: np.ndarray, times: np.ndarray) -> None:
    with path.open("w") as f:
        f.write("# line,time_s (0H from the start of the file; line counted from the first found)\n")
        for n, t in zip(numbers, times):
            f.write(f"{n},{t:.12f}\n")


def read_timing(path: Path):
    data = np.loadtxt(path, delimiter=",", comments="#", ndmin=2)
    return data[:, 0].astype(np.int64), data[:, 1]


def tap_time_base_error(d4_base: Path, d5_base: Path, d7_base: Path):
    """(playback time, time-base error) at each edge read, from an ld-creator
    run's recording_limiter (D4), disc_cutter (D5) and playback_mechanics
    (D7) taps over the same frames.

    D4 and D5 are selected by recording time, so their records are the same
    edges in the same order: together they give each edge's recording time
    against its arc length. D7 is selected by playback time and may start
    and end at other edges, so each D7 edge is matched to its recording time
    by arc length, not by record index.
    """
    d4, d5, d7 = ra.read_tap(d4_base), ra.read_tap(d5_base), ra.read_tap(d7_base)
    if d4.records.size != d5.records.size:
        raise ValueError("the D4 and D5 taps do not cover the same edges")
    arc, recorded = d5.records["arc_length_m"], d4.records["time_s"]
    s = d7.records["arc_length_m"]
    inside = (s >= arc[0]) & (s <= arc[-1])
    tau = d7.records["playback_time_s"][inside]
    return tau, tau - np.interp(s[inside], arc, recorded)


def check_against_taps(numbers, times, d4_base: Path, d5_base: Path, d7_base: Path,
                       line_s: float = LINE_S):
    """rms and largest difference (s) between the measured time-base error
    and the taps', over the lines inside the taps' range, each with its
    mean removed."""
    tau, tbe = tap_time_base_error(d4_base, d5_base, d7_base)
    inside = (times > tau[0]) & (times < tau[-1])
    measured = times[inside] - numbers[inside] * line_s
    truth = np.interp(times[inside], tau, tbe)
    d = (measured - measured.mean()) - (truth - truth.mean())
    return float(np.sqrt(np.mean(d ** 2))), float(np.max(np.abs(d))), int(inside.sum()), \
        float(np.ptp(truth))


def line_timing(rf: np.ndarray, std: LockStandard = NTSC, sync_only: bool = False):
    """(line numbers, 0H in seconds) of an RF record: sync edges, numbering
    and the burst refinement."""
    t_sync, phases, amps = sync_times(rf, std=std)
    numbers, kept = number_lines(t_sync, std.line_s)
    keep = np.isin(t_sync, kept)
    if sync_only:
        return numbers, t_sync[keep]
    return numbers, refine_with_burst(numbers, t_sync[keep], phases[keep], amps[keep], std=std)


BROAD_PULSE_US = 20.0     # PAL broad pulses are 27.3 µs; normal sync 4.7, equalising 2.35
FIELD_PHASE_TOLERANCE = 0.25   # lines: field 1's broad pulses start on 0H, field 2's mid-line


def broad_pulse_lines(rf: np.ndarray, numbers: np.ndarray, times: np.ndarray,
                      std: LockStandard = PAL, rate_hz: float = lv.RF_RATE_HZ) -> np.ndarray:
    """PAL: for each vertical interval inside the series, where its first
    broad pulse starts, in lines of this module's count (fractional),
    extrapolated from the last normal-sync line before it. The pulse is found
    as the sync edges are (`vits_measure.sync_edges_pal`): the video
    low-passed below the pilot burst, sliced at half the sync amplitude, and
    a low run longer than `BROAD_PULSE_US`."""
    if std is not PAL:
        raise ValueError("broad_pulse_lines is PAL's")
    line = std.line_s * rate_hz
    out = []
    for i in np.flatnonzero(np.diff(numbers) > 3):
        a = int(times[i] * rate_hz - line)
        b = int(times[i + 1] * rate_hz + line)
        if a < 0 or b > rf.size:
            continue
        video, _ = std.demodulate(np.asarray(rf[a:b], dtype=np.float64))
        f = np.fft.rfftfreq(video.size, 1 / rate_hz)
        slow = np.fft.irfft(np.fft.rfft(video) * lv.raised_cosine_band(
            f, 0.0, vm.PAL_SYNC_LOW_PASS_HZ, 0.5e6), video.size)
        low = slow < vm.PAL_SYNC_SLICE_MV
        falls = np.flatnonzero(~low[:-1] & low[1:])
        rises = np.flatnonzero(low[:-1] & ~low[1:])
        for k in falls:
            j = np.searchsorted(rises, k)
            if j < rises.size and rises[j] - k > BROAD_PULSE_US * 1e-6 * rate_hz:
                # The slice's crossing between samples k and k + 1.
                u = k + (slow[k] - vm.PAL_SYNC_SLICE_MV) / (slow[k] - slow[k + 1])
                out.append(numbers[i] + ((a + u) / rate_hz - times[i]) / std.line_s)
                break
    return np.array(out)


def frame_starts(numbers: np.ndarray, std: LockStandard = NTSC,
                 rf: np.ndarray | None = None, times: np.ndarray | None = None) -> np.ndarray:
    """Line numbers (this module's count) of frame line 1 in the series.

    PAL with the RF and its 0H times: each vertical interval's first broad
    pulse starts at 0H of line 1 in field 1 and at the middle of line 313
    in field 2 (`broad_pulse_lines`), so frame line 1 is the whole line
    where one starts on 0H.

    Otherwise, from the normal-sync lines alone: each vertical interval
    leaves a gap; the first line after it is field 1's first (NTSC frame
    line 10, PAL line 6) or field 2's (NTSC 273, PAL 319). Field 1's is the
    one followed by the next gap `field_lines` on (NTSC 263, PAL 313),
    field 2's by one line fewer. That holds only if each field has the
    standard's equalising pulses: a PAL field 1 with a sixth post-equalising
    pulse (on line 6) starts its normal sync on line 7 and reads as field 2.
    """
    if std is PAL and rf is not None:
        x = broad_pulse_lines(rf, numbers, times, std)
        r = np.round(x)
        return r[np.abs(x - r) < FIELD_PHASE_TOLERANCE].astype(np.int64)
    after = numbers[1:][np.diff(numbers) > 3]
    starts = [a - (std.first_line - 1) for a, b in zip(after[:-1], after[1:])
              if b - a == std.field_lines]
    return np.array(starts, dtype=np.int64)


def whole_frame_starts(numbers: np.ndarray, std: LockStandard = NTSC,
                       max_frames: int | None = None, rf: np.ndarray | None = None,
                       times: np.ndarray | None = None) -> np.ndarray:
    """`frame_starts` of the frames that lie wholly inside the series."""
    s = frame_starts(numbers, std, rf, times)
    s = s[(s >= numbers[0]) & (s + std.lines_per_frame <= numbers[-1])]
    return s[:max_frames] if max_frames else s


def frame_grid(start: int, samples_per_frame: int = PAL_SAMPLES_PER_FRAME,
               std: LockStandard = PAL, first: int = 0, count: int | None = None) -> np.ndarray:
    """Fractional line numbers of frame-locked samples first .. first+count
    of the frame whose line 1 is `start`: 0H of line 1 lies half a 4fsc
    sample before sample 0 (CVBS spec, PAL preset), and the frame's
    `samples_per_frame` samples span its lines evenly."""
    count = samples_per_frame - first if count is None else count
    half = 0.5 * samples_per_frame / PAL_FRAME_4FSC
    k = np.arange(first, first + count, dtype=np.float64)
    return start + (k + half) * std.lines_per_frame / samples_per_frame


def frame_locked_rf(rf: np.ndarray, numbers: np.ndarray, times: np.ndarray,
                    starts: np.ndarray, samples_per_frame: int = PAL_SAMPLES_PER_FRAME,
                    std: LockStandard = PAL, rate_hz: float = lv.RF_RATE_HZ,
                    chunk: int = 1 << 18) -> np.ndarray:
    """The RF on a frame-locked grid, shape (frames, samples_per_frame),
    float32, one frame per entry of `starts` (`whole_frame_starts`)."""
    out = np.empty((starts.size, samples_per_frame), dtype=np.float32)
    for i, s in enumerate(starts):
        for a in range(0, samples_per_frame, chunk):
            u = frame_grid(int(s), samples_per_frame, std, a, min(chunk, samples_per_frame - a))
            t = line_time(numbers, times, u, line_s=std.line_s) * rate_hz
            lo = max(int(t[0]) - SINC_HALF_TAPS - 1, 0)
            hi = min(int(t[-1]) + SINC_HALF_TAPS + 2, rf.size)
            out[i, a:a + u.size] = windowed_sinc(np.asarray(rf[lo:hi], dtype=np.float64), t - lo)
    return out


def demodulated(rf: np.ndarray, std: LockStandard = PAL, equalise: bool = False):
    """The whole record's video and carrier envelope at the RF rate, float32,
    demodulated in overlapping blocks."""
    video = np.empty(rf.size, dtype=np.float32)
    env = np.empty(rf.size, dtype=np.float32)
    start = 0
    while True:
        stop = min(start + vm.BLOCK, rf.size)
        x = np.asarray(rf[start:stop], dtype=np.float64)
        if std is PAL:
            v, e = vm.demodulate_block_pal(x, equalise=equalise)
        else:
            v, e = vm.demodulate_block(x, vm.RF_BAND_HZ, equalise)
        lo = vm.PAD if start else 0
        video[start + lo:stop] = v[lo:]
        env[start + lo:stop] = e[lo:]
        if stop == rf.size:
            break
        start = stop - 2 * vm.PAD
    return video, env


def frame_locked_video(rf: np.ndarray, numbers: np.ndarray, times: np.ndarray,
                       starts: np.ndarray, equalise: bool = False,
                       rate_hz: float = lv.RF_RATE_HZ):
    """A PAL excerpt's video (mV) and carrier envelope on the CVBS PAL
    lattice: two arrays of shape (frames, 709 379), float64, sample n of a
    frame (n + ½)/4fsc after 0H of its line 1, times from `line_time`."""
    video, env = demodulated(rf, PAL, equalise)
    v_out = np.empty((starts.size, PAL_FRAME_4FSC))
    e_out = np.empty((starts.size, PAL_FRAME_4FSC))
    for i, s in enumerate(starts):
        u = frame_grid(int(s), PAL_FRAME_4FSC, PAL)
        t = line_time(numbers, times, u, line_s=PAL.line_s) * rate_hz
        v_out[i] = windowed_sinc(video, t)
        e_out[i] = windowed_sinc(env, t)
    return v_out, e_out


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("rf", type=Path)
    parser.add_argument("--timing", type=Path, help="write the 0H series (CSV)")
    parser.add_argument("--locked", type=Path,
                        help="write the line-locked (PAL: frame-locked) RF (float32)")
    parser.add_argument("--samples-per-line", type=int, default=SAMPLES_PER_LINE)
    parser.add_argument("--samples-per-frame", type=int, default=PAL_SAMPLES_PER_FRAME,
                        help="PAL: frame-locked samples per frame (default 12 fsc)")
    parser.add_argument("--frames", type=int)
    parser.add_argument("--standard", choices=sorted(STANDARDS), default="ntsc")
    parser.add_argument("--sync-only", action="store_true",
                        help="0H from the sync edge alone, without the burst refinement")
    parser.add_argument("--check-taps", nargs=3, type=Path, metavar=("D4", "D5", "D7"))
    args = parser.parse_args(argv)

    std = STANDARDS[args.standard]
    rf = ra.read_rf_words(args.rf, count=int(args.frames * std.frame_s * lv.RF_RATE_HZ)
                          if args.frames else None)
    numbers, times = line_timing(rf, std, args.sync_only)
    print(f"{times.size} lines found over {numbers[-1] + 1 if numbers.size else 0} numbered")
    if args.timing:
        write_timing(args.timing, numbers, times)
    e = time_base_error(numbers, times, std.line_s)
    print(f"time-base error (mean removed): {np.ptp(e) * 1e9:.1f} ns p-p, "
          f"{np.std(e) * 1e9:.1f} ns rms")
    if args.check_taps:
        rms, worst, n, pp = check_against_taps(numbers, times, *args.check_taps,
                                               line_s=std.line_s)
        print(f"against the taps ({n} lines, tap error {pp * 1e9:.1f} ns p-p): "
              f"{rms * 1e9:.3f} ns rms, {worst * 1e9:.3f} ns largest")
    if args.locked and std is PAL:
        starts = whole_frame_starts(numbers, std, rf=rf, times=times)
        print(f"{starts.size} whole frames, frame-locked at {args.samples_per_frame} samples")
        frame_locked_rf(rf, numbers, times, starts, args.samples_per_frame).astype(
            "<f4", copy=False).tofile(args.locked)
    elif args.locked:
        locked_rf(rf, numbers, times, args.samples_per_line).astype("<f4", copy=False).tofile(args.locked)
    return 0


if __name__ == "__main__":
    sys.exit(main())
