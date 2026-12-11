# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Round-trip comparator, PAL: decoded PAL CVBS against the videosynth truth.

Implements docs-tech/user/pal-round-trip-metrics.md (PAL plan Task 7.2):
the alignment of the non-orthogonal 709 379-sample frame, the level,
chroma, response, pulse, timing and VBI measurements, their thresholds, and
the check of the truth against IEC 60856 Figures 7-10 (truth conformance).
scripts/cvbs_compare.py hands PAL files here; the report, the frame
pairing and the Metric bookkeeping are shared with it.

Both files are read through their CVBS metadata, and the VBI is decoded
here from IEC 60856 §10. Nothing is taken from ld-decode except its output
files, and nothing from ld-creator.

Levels are in mV: blanking 0, white 700. A 10-bit code c is
(c − 256)·25/21 mV (EBU Tech 3280-E levels of the CVBS PAL preset).
"""

from __future__ import annotations

import math
from dataclasses import dataclass
from fractions import Fraction
from functools import lru_cache
from pathlib import Path

import numpy as np
from scipy import optimize

import cvbs_compare as cc

# ---------------------------------------------------------------------------
# The PAL frame (metrics document, "The PAL frame")
# ---------------------------------------------------------------------------

FH_HZ = 15_625
FSC_HZ = (Fraction(1135, 4) + Fraction(1, 625)) * FH_HZ  # 4 433 618.75 Hz (BT.1700)
RATE_HZ = 4 * FSC_HZ  # 17 734 475 Hz
FRAME_SAMPLES = 709_379  # 625 · 1135 + 4 (CVBS spec, PAL preset)
FRAME_LINES = 625
RATE_PER_US = float(RATE_HZ) / 1e6

BLANKING_10BIT = 256
WHITE_10BIT = 844
MV_PER_CODE = 700.0 / (WHITE_10BIT - BLANKING_10BIT)  # 25/21 mV

WHITE_MV = 700.0
LEVEL_MV = 7.0  # the level threshold: 1 % of 700 mV (decision 5, as NTSC's ±1 IRE)

# Normal-sync lines (BT.1700 Figures 3 and 4) and the active lines P1
# scores, clear of the VITS and the half lines.
NORMAL_SYNC_LINES = tuple(range(6, 311)) + tuple(range(319, 623))
ACTIVE_LINES = tuple(range(24, 311)) + tuple(range(336, 623))


def zero_h(line: int) -> Fraction:
    """Sample position of 0H of frame line `line` (1-based), exactly.

    The CVBS PAL preset puts 0H of line 1 midway between EBU 3280-E samples
    957 and 958, so sample n of a frame is at (n + ½)/4fsc after it, and
    each line is 709 379/625 samples long.
    """
    return Fraction(709_379, 625) * (line - 1) - Fraction(1, 2)


@lru_cache(maxsize=None)
def window(line: int, t_begin_us: float, t_end_us: float, whole_cycles: bool = True) -> np.ndarray:
    """Sample indices of a frame whose times from line's 0H lie in [t_begin, t_end].

    `ceil(x_L + t_b·4fsc)` to `floor(x_L + t_e·4fsc)`, in exact arithmetic.
    With `whole_cycles`, cut to a whole number of subcarrier cycles (4
    samples), so the window's mean holds no chroma.
    """
    x = zero_h(line)
    first = math.ceil(x + Fraction(t_begin_us) * RATE_HZ / 1_000_000)
    last = math.floor(x + Fraction(t_end_us) * RATE_HZ / 1_000_000)
    count = last - first + 1
    if whole_cycles:
        count -= count % 4
    return np.arange(first, first + count)


def times_us(line: int, n: np.ndarray) -> np.ndarray:
    """Times from line's 0H of samples n, in µs."""
    return (n - float(zero_h(line))) / RATE_PER_US


@dataclass
class PalCvbsFile:
    """A composite PAL CVBS file as frames of mV."""

    path: Path
    encoding: str
    frame_count: int
    _words: np.ndarray
    standard: str = "PAL"

    def frame(self, index: int) -> np.ndarray:
        """Frame `index` as 709 379 samples of mV."""
        w = self._words[index].astype(np.float64)
        if self.encoding == "CVBS_S16_4FSC":
            codes = w / 32.0 + BLANKING_10BIT
        elif self.encoding == "CVBS_U16_4FSC":
            codes = w / 64.0
        else:  # CVBS_U10_4FSC
            codes = w
        return (codes - BLANKING_10BIT) * MV_PER_CODE


def open_pal(path: Path, encoding: str) -> PalCvbsFile:
    dtypes = {"CVBS_S16_4FSC": "<i2", "CVBS_U16_4FSC": "<u2", "CVBS_U10_4FSC": "<u2"}
    if encoding not in dtypes:
        raise ValueError(f"{path}: sample encoding {encoding} is not supported")
    # A decode that found no frames writes an empty file, which cannot
    # be mapped: it reads as no frames, and its metrics as no data.
    raw = (np.memmap(path, dtype=dtypes[encoding], mode="r") if path.stat().st_size
           else np.zeros(0, dtype=dtypes[encoding]))
    count = raw.size // FRAME_SAMPLES
    return PalCvbsFile(path, encoding, count,
                       raw[: count * FRAME_SAMPLES].reshape(count, FRAME_SAMPLES))


def level(frame, line, t_begin_us, t_end_us, whole_cycles=True) -> float:
    return float(frame[window(line, t_begin_us, t_end_us, whole_cycles)].mean())


def fsc_phasor(frame, line, t_begin_us, t_end_us) -> complex:
    """Complex amplitude of the subcarrier over a window.

    4fsc sampling fixes the subcarrier to the lattice, so x[n] ≈
    |A|·cos(π·n/2 + arg A) with n the frame's sample index, and phasors from
    every window of the frame share one phase reference. Exact over a whole
    number of cycles.
    """
    n = window(line, t_begin_us, t_end_us)
    x = frame[n] - frame[n].mean()
    return complex(2.0 / x.size * np.sum(x * np.exp(-0.5j * np.pi * n)))


def tone_amplitude(frame, line, t_begin_us, t_end_us, frequency_hz) -> float:
    """Least-squares amplitude of c + a·cos(ωt) + b·sin(ωt) over a window."""
    n = window(line, t_begin_us, t_end_us, False)
    w = 2 * np.pi * frequency_hz * times_us(line, n) * 1e-6
    design = np.column_stack([np.ones_like(w), np.cos(w), np.sin(w)])
    (_, a, b), *_ = np.linalg.lstsq(design, frame[n], rcond=None)
    return math.hypot(a, b)


# ---------------------------------------------------------------------------
# VBI (IEC 60856 §10): 24-bit biphase codes, 2 µs cells (Figure 14)
# ---------------------------------------------------------------------------

DECISION_MV = 350.0  # midway between the 0 and 700 mV digital levels
LINE_US = 64.0
BIPHASE_LINES = (16, 17, 18, 329, 330, 331)
LEAD_IN_CODE = 0x88FFFF


def decode_biphase(frame, line) -> int | None:
    """The 24-bit biphase code of a line (§10, Figure 14), or None.

    A rise at a cell's centre is a 1 and a fall a 0. The first bit is 1, so
    the first rise through 350 mV after the burst is the centre of bit 1,
    and every later centre follows at 2 µs.
    """
    n = window(line, 8.0, LINE_US, False)
    x = frame[n]
    above = x >= DECISION_MV
    rises = np.flatnonzero(~above[:-1] & above[1:])
    if rises.size == 0:
        return None
    k = int(rises[0])
    centre = float(times_us(line, n[k:k + 1])[0]) + (DECISION_MV - x[k]) / (x[k + 1] - x[k]) \
        / RATE_PER_US
    value = 0
    for b in range(24):
        c = centre + 2.0 * b
        if c + 0.8 > LINE_US:
            return None
        before = level(frame, line, c - 0.8, c - 0.2, False)
        after = level(frame, line, c + 0.2, c + 0.8, False)
        if abs(after - before) < DECISION_MV:
            return None
        value = (value << 1) | int(after > before)
    return value if value >> 23 else None


def read_vbi(frame) -> cc.FrameVbi:
    """Picture number from lines 17/18 or 330/331 (§10.1.3), as cvbs_compare's."""
    vbi = cc.FrameVbi(biphase={ln: decode_biphase(frame, ln) for ln in BIPHASE_LINES},
                      fm={}, flags={})
    for first_field, lines in ((1, (17, 18)), (2, (330, 331))):
        numbers = {cc.bcd_picture_number(vbi.biphase[ln]) for ln in lines
                   if vbi.biphase[ln] is not None}
        numbers.discard(None)
        if len(numbers) == 1:
            vbi.picture = numbers.pop()
            vbi.first_field = first_field
            break
    vbi.lead_in = all(vbi.biphase[ln] == LEAD_IN_CODE for ln in (17, 18, 330, 331))
    return vbi


# ---------------------------------------------------------------------------
# Window table (metrics document, open item 2). Positions are the pinned
# videosynth's (a7c0467, src/vits_definition_provider.cpp), as measured on
# its truth, each kept 0.4 µs plus the transition clear of a transition.
# ---------------------------------------------------------------------------

# BT.1700 Table 2: sync 0-4.7 µs, burst from 5.6 µs for 10 cycles (2.25 µs),
# active line from 10.5 µs.
BACK_PORCH = (8.6, 10.1)
BURST = (6.0, 7.45)
# The §9.1.2 pilot burst rides on the sync tip from p = 0.5 µs for 13.5
# cycles of 240 fH (3.6 µs): eleven whole cycles inside it.
PILOT_HZ = 240 * FH_HZ
PILOT = (0.75, 0.75 + 11 / PILOT_HZ * 1e6)
PILOT_CLAMP_MV = -290.0  # ld-decode writes nothing below code 4, −300 mV

# Line 19, vits17 (IEC 60856 Figure 7): B2 12-22 µs, 2T at 26 µs, 20T
# composite pulse F 30-34 µs, staircase D1 risers at 40, 44, 48, 52, 56 µs.
LINE_19, LINE_332 = 19, 332
WHITE_BAR = (12.6, 21.4)
PULSE_2T_CENTRE, PULSE_2T_HAD = 26.0, 0.2
PULSE_2T_FIT = (25.2, 26.8)
PULSE_20T_CENTRE, PULSE_20T_HAD = 32.0, 2.0
PULSE_20T = (29.6, 34.4)
D1_TREADS = ((34.65, 39.35), (40.65, 43.35), (44.65, 47.35), (48.65, 51.35),
             (52.65, 55.35), (56.65, 61.35))
D1_LEVELS_MV = (0.0, 140.0, 280.0, 420.0, 560.0, 700.0)
# Line 332, itu-composite (Figure 9): B2 and 2T as line 19; D2, the
# staircase with a 280 mV p-p subcarrier from 30 µs (1 µs envelope, flat
# from 31.5 µs) to its fall at 58.5-59.5 µs.
D2_TREADS = ((31.9, 39.35), (40.65, 43.35), (44.65, 47.35), (48.65, 51.35),
             (52.65, 55.35), (56.65, 58.0))
D2_PP_MV = 280.0
# Line 20, laserdisc-multiburst (Figure 8): C1 560 mV 12-16 µs, C2 140 mV
# 16-20 µs, packets of 420 mV p-p on a 350 mV pedestal.
LINE_20 = 20
BAR_C1, BAR_C2 = (12.6, 15.4), (16.6, 19.4)
PACKET_MARGIN_US = 1.0  # as verify_stages.py: the 0.2 µs envelope, 0.4 µs and more
MULTIBURST = ((0.5e6, (24.0, 28.0)), (1.3e6, (30.0, 35.0)), (2.3e6, (36.0, 41.0)),
              (4.2e6, (42.0, 47.0)), (4.8e6, (48.0, 53.0)), (5.8e6, (54.0, 54.0 + 34.5 / 5.8)))
F1_DB = 0.14  # Figure 8c: 420 mV p-p ± 7 mV is +0.144 / −0.146 dB
F1_JUDGED_HZ = 4.8e6  # 5.8 MHz lies beyond the PAL video band, 5.5 MHz (F1h)
# Line 333, itu-combination (Figure 10): 350 mV grey; G1 at 20, 60 and
# 100 % (140, 420, 700 mV p-p) from 14 µs, crossfading at 17.5-18.5 and
# 21.5-22.5 µs and falling at 26.5-27.5 µs; E (420 mV p-p) 34-59.5 µs,
# flat 35-58.5 µs.
LINE_333 = 333
GREY = (28.4, 33.6)
G1 = (("20 %", (15.4, 17.0), 140.0, 5.0), ("60 %", (18.9, 21.0), 420.0, 1.67),
      ("100 %", (22.9, 26.0), 700.0, 1.0))
REFERENCE_E = (35.4, 58.0)
E_PP_MV = 420.0
# Blank lines (§9.1.3) for N1, its window and band (decision 3).
NOISE_LINES = (22, 335)
NOISE_WINDOW = (12.0, 61.0)
VIDEO_BAND_HZ = 5.5e6
SNR_FLAG_DB = 30.0  # §12.2.2
ACTIVE = (11.0, 62.0)

# Thresholds of the metrics document.
C1_PCT = 1.67  # Figure 10b: ±7 mV on 420 mV
C2_DEG = 5.0  # Figure 9: 60 ± 5°
DG_PCT, DP_DEG = 0.5, 0.2  # Figure 9
C3M_PCT = 5.0  # Figure 9: 280 mV p-p ± 5 %
F2K_PCT = 0.25  # Figure 7b: K ≤ 0.25 %
F2D_NS = 6.0  # Figure 7b: 200 ± 6 ns
F3G_PCT = 2.0  # Figure 7c: F within ±1 % of B2, half of it chroma
F3D_NS = 20.0  # §9.1.6: −135 ± 20 ns at 4.43 MHz
PILOT_FLAG_PCT = 10.0  # §9.1.2: ±10 %


class Metric(cc.Metric):
    """cvbs_compare's Metric with a flag range for a reported measurement."""

    def __init__(self, key, description, unit, threshold, flag=None):
        super().__init__(key, description, unit, threshold)
        self.flag = flag  # (low, high): values outside are flagged

    def summary(self) -> dict:
        out = super().summary()
        if self.flag is not None and self.values:
            low, high = self.flag
            flagged = {lab for lab, x in self.values if not low <= x <= high}
            out["flagged"] = len(flagged)
            if flagged:
                out["verdict"] = f"reported, {len(flagged)} frames flagged"
        return out


def metric_table() -> dict:
    m = [
        Metric("L1", "Blanking level (back porch), all normal-sync lines", "mV", LEVEL_MV),
        Metric("L2", "Sync tip level, from the pilot fit, all normal-sync lines", "mV", None),
        Metric("PB1", "Pilot burst, decoded/truth − 1 (upper half; flagged outside ±10 %)", "%",
               None, (-PILOT_FLAG_PCT, PILOT_FLAG_PCT)),
        Metric("L3", "White bar B2, lines 19/332", "mV", LEVEL_MV),
        Metric("L4", "Staircase D1 treads, line 19", "mV", LEVEL_MV),
        Metric("L4i", "Staircase D1 step inequality, decoded − truth", "%", None),
        Metric("L5", "Bars C1 and C2, line 20", "mV", LEVEL_MV),
        Metric("L6", "Grey level, line 333", "mV", LEVEL_MV),
        Metric("L7", "DC content under G1, line 333", "mV", LEVEL_MV),
        Metric("L8", "Staircase D2 luminance treads, line 332", "mV", LEVEL_MV),
        Metric("C1", "Chrominance reference E amplitude, line 333, decoded/truth − 1", "%",
               C1_PCT),
        Metric("C1b", "E relative to the line's burst, decoded/truth − 1", "%", None),
        Metric("C2", "D2 subcarrier phase relative to burst, line 332", "deg", C2_DEG),
        Metric("C2e", "E phase relative to burst, line 333", "deg", None),
        Metric("C3a", "Differential gain: spread of D2's per-tread ratio", "%", DG_PCT),
        Metric("C3p", "Differential phase: spread of D2's per-tread phase", "deg", DP_DEG),
        Metric("C3m", "D2 subcarrier amplitude, decoded/truth − 1", "%", C3M_PCT),
    ]
    m += [Metric(f"C4 {name}", f"G1 {name} amplitude, line 333, decoded/truth − 1", "%", limit)
          for name, _, _, limit in G1]
    m += [
        Metric("C4n", "G1 20 % and 100 % ratios over its 60 % ratio, − 1", "%", None),
        Metric("B1", "Burst amplitude, all burst lines, decoded/truth − 1", "%", None),
    ]
    for f, _ in MULTIBURST:
        judged = f <= F1_JUDGED_HZ
        key = f"F1 {f / 1e6:g}" if judged else f"F1h {f / 1e6:g}"
        m.append(Metric(key, f"Multiburst {f / 1e6:g} MHz, line 20", "dB",
                        F1_DB if judged else None))
    m += [
        Metric("F2k", "2T pulse K-factor, decoded − truth, lines 19/332", "%", F2K_PCT),
        Metric("F2d", "2T pulse half-amplitude duration difference", "ns", F2D_NS),
        Metric("F3g", "20T pulse chroma-to-luma gain, decoded/truth − 1", "%", F3G_PCT),
        Metric("F3d", "20T pulse chroma-to-luma delay difference", "ns", F3D_NS),
        Metric("T1", "0H position difference, all normal-sync lines", "ns", None),
        Metric("T1s", "Slope of T1 against line number", "ns/line", None),
        Metric("T2", "+U phase at 0H of line 1 (SC/H) difference", "deg", None),
        Metric("V3", "Biphase codes, lines 16-18/329-331: lines wrong", "lines", 0.0),
        Metric("N1", "Video SNR, lines 22/335, 5.5 MHz (flagged below 30 dB)", "dB", None,
               (SNR_FLAG_DB, math.inf)),
        Metric("P1", "Active picture RMS difference", "mV", None),
    ]
    return {x.key: x for x in m}


# ---------------------------------------------------------------------------
# Measurements
# ---------------------------------------------------------------------------


def pilot_fit(truth, decoded, line) -> tuple[float, float, float]:
    """The truth's tip, the decode's tip and its pilot scale (metrics, L2/PB1).

    The truth's pilot over whole cycles, less its mean, is the regressor;
    the decode is fitted as c + k·p over the samples above −290 mV in both
    files, which leaves out the half ld-decode clamps at −300 mV.
    """
    n = window(line, *PILOT, False)
    t = truth[n]
    tip = float(t.mean())
    p = t - tip
    d = decoded[n]
    keep = (t > PILOT_CLAMP_MV) & (d > PILOT_CLAMP_MV)
    if keep.sum() < 4:
        return tip, math.nan, math.nan
    design = np.column_stack([np.ones(int(keep.sum())), p[keep]])
    (c, k), *_ = np.linalg.lstsq(design, d[keep], rcond=None)
    return tip, float(c), float(k)


def zero_h_offset(frame, line, tip, blank) -> float:
    """0H of a line in samples from its exact position x_L (metrics, T1).

    The 50 % point of the leading sync edge between the line's tip and
    blanking levels, linearly interpolated.
    """
    x = float(zero_h(line))
    base = math.floor(x)
    seg = frame[base - 5: base + 7]
    half = 0.5 * (tip + blank)
    k = np.flatnonzero((seg[:-1] > half) & (seg[1:] <= half))
    if k.size == 0:
        return math.nan
    k = int(k[-1])
    return base - 5 + k + (seg[k] - half) / (seg[k] - seg[k + 1]) - x


def _sin_squared(t, centre, had):
    x = (t - centre) / (2 * had)
    return np.where(np.abs(x) < 0.5, np.cos(np.pi * x) ** 2, 0.0)


def pulse_2t(frame, line) -> tuple[float, float]:
    """Amplitude P and HAD (ns) of the 2T pulse, from a fitted sin² (HAD free)."""
    n = window(line, *PULSE_2T_FIT, False)
    t, x = times_us(line, n), frame[n]

    def residual(p):
        c, a, t0, h = p
        return c + a * _sin_squared(t, t0, h) - x

    fit = optimize.least_squares(residual, [0.0, x.max(), PULSE_2T_CENTRE, PULSE_2T_HAD],
                                 x_scale="jac")
    return float(fit.x[1]), float(fit.x[3]) * 1e3


def pulse_20t(frame, line) -> tuple[float, float, float, float]:
    """Luma and chroma amplitudes and centres (µs) of the 20T pulse F.

    The NTSC 12.5T model (cvbs_compare._pulse_12t5) with HAD 2 µs at fsc:
    c + a_y·S(t − t_y; h_y) + a_c·S(t − t_c; h_c)·cos(ω_sc·t + φ).
    """
    n = window(line, *PULSE_20T, False)
    t, x = times_us(line, n), frame[n]
    w = 2 * np.pi * float(FSC_HZ) * 1e-6

    def model(p):
        c, ay, ty, hy, ac, tc, hc, phi = p
        return (c + ay * _sin_squared(t, ty, hy)
                + ac * _sin_squared(t, tc, hc) * np.cos(w * t + phi))

    phi0 = float(np.angle(np.sum(x * np.exp(-1j * w * t))))
    best = None
    for phi in (phi0, phi0 + np.pi):
        p0 = [0.0, x.max() / 2, PULSE_20T_CENTRE, PULSE_20T_HAD,
              x.max() / 2, PULSE_20T_CENTRE, PULSE_20T_HAD, phi]
        fit = optimize.least_squares(lambda p: model(p) - x, p0, x_scale="jac")
        if best is None or fit.cost < best.cost:
            best = fit
    _, ay, ty, _, ac, tc, _, _ = best.x
    return float(ay), float(abs(ac)), float(ty), float(tc)


def video_snr_db(frame, line) -> float:
    """700 mV over the rms of the line's window, band-limited to 5.5 MHz."""
    n = window(line, *NOISE_WINDOW, False)
    x = frame[n] - frame[n].mean()
    f = np.fft.rfftfreq(x.size, 1 / float(RATE_HZ))
    y = np.fft.irfft(np.fft.rfft(x) * (f <= VIDEO_BAND_HZ), x.size)
    rms = float(np.sqrt(np.mean(y ** 2)))
    return 20 * math.log10(WHITE_MV / rms) if rms > 0 else math.inf


def u_phase_at_line_1(frame) -> float | None:
    """The +U phase (degrees) at 0H of line 1 (metrics, "Frames", step 3).

    The mean of adjacent lines' burst phasors cancels the V switch (BT.1700
    Figure 2: 135° and 225°) and leaves the −U axis. 4fsc sampling holds the
    subcarrier fixed against the lattice, so one phasor serves the frame,
    and the phase at sample position x_1 = −½ is arg + 90°·x_1.
    """
    total = 0j
    for line in range(24, 310):
        a, b = fsc_phasor(frame, line, *BURST), fsc_phasor(frame, line + 1, *BURST)
        if min(abs(a), abs(b)) < 50.0:  # no burst (BT.1700 burst blanking)
            continue
        total += a / abs(a) + b / abs(b)
    if total == 0:
        return None
    minus_u = math.degrees(np.angle(total))
    return cc.wrap_degrees(minus_u + 180.0 + 90.0 * float(zero_h(1)))


def sequence_position(phase: float | None) -> int | None:
    """The frame's place in the 4-frame sequence, from its +U phase at 0H.

    709 379 ≡ 3 (mod 4), so the phase moves 270° a frame; frame 1 is the one
    whose phase lies in [−45°, 45°) here (the nearest quadrant), counted on.
    """
    if phase is None:
        return None
    return (round(phase / 90.0) * 3) % 4


def measure_pair(label, truth, decoded, metrics, score_signal: bool, lines=None):
    """Adds one frame pair's measurements to `metrics`.

    `lines`, a set of frame lines, restricts every measurement to them: one
    field's lines (FIELD_LINES) score that field alone (NTSC metrics
    document, "Playback events", J2 and J4).
    """
    def kept(of):
        return [ln for ln in of if lines is None or ln in lines]

    codes = kept(BIPHASE_LINES)
    tv_codes = {ln: decode_biphase(truth, ln) for ln in codes}
    dv_codes = {ln: decode_biphase(decoded, ln) for ln in codes}
    if codes:
        metrics["V3"].add(label, sum(tv_codes[ln] != dv_codes[ln] for ln in codes))
    if not score_signal:
        return

    def each(key, values):
        for v in np.atleast_1d(values):
            metrics[key].add(label, v)

    # L1, L2, PB1, T1 over the normal-sync lines.
    porch_d, porch_t, tips, zero_d, zero_t, scales = [], [], [], [], [], []
    sync_lines = kept(NORMAL_SYNC_LINES)
    field_one, field_two = bool(kept([LINE_19])), bool(kept([LINE_332]))
    for ln in sync_lines:
        bt, bd = level(truth, ln, *BACK_PORCH), level(decoded, ln, *BACK_PORCH)
        porch_t.append(bt)
        porch_d.append(bd)
        tip_t, tip_d, k = pilot_fit(truth, decoded, ln)
        tips.append(tip_d - tip_t)
        scales.append(100 * (k - 1))
        zero_t.append(zero_h_offset(truth, ln, tip_t, bt))
        zero_d.append(zero_h_offset(decoded, ln, tip_d, bd))
    each("L1", np.array(porch_d) - np.array(porch_t))
    each("L2", tips)
    each("PB1", [s for s in scales if not math.isnan(s)])
    dt = (np.array(zero_d) - np.array(zero_t)) / float(RATE_HZ) * 1e9
    ok = ~np.isnan(dt)
    each("T1", dt[ok])
    if ok.sum() > 2:
        each("T1s", np.polyfit(np.array(sync_lines)[ok], dt[ok], 1)[0])

    # Levels.
    for ln in kept((LINE_19, LINE_332)):
        each("L3", level(decoded, ln, *WHITE_BAR) - level(truth, ln, *WHITE_BAR))

    def inequality(levels):
        h = np.diff(levels)
        return 100 * (h.max() - h.min()) / h.mean()

    if field_one:
        steps = {}
        for name, frame in (("t", truth), ("d", decoded)):
            steps[name] = [level(frame, LINE_19, *w) for w in D1_TREADS]
        each("L4", np.array(steps["d"]) - np.array(steps["t"]))
        each("L4i", inequality(steps["d"]) - inequality(steps["t"]))
        for w in (BAR_C1, BAR_C2):
            each("L5", level(decoded, LINE_20, *w) - level(truth, LINE_20, *w))
    if field_two:
        grey_t, grey_d = level(truth, LINE_333, *GREY), level(decoded, LINE_333, *GREY)
        each("L6", grey_d - grey_t)
        for _, w, _, _ in G1:
            each("L7", (level(decoded, LINE_333, *w) - grey_d)
                 - (level(truth, LINE_333, *w) - grey_t))
        for w in D2_TREADS:
            each("L8", level(decoded, LINE_332, *w) - level(truth, LINE_332, *w))

    # Chroma, each against its own line's burst.
    def chroma(frame, line, w):
        c, b = fsc_phasor(frame, line, *w), fsc_phasor(frame, line, *BURST)
        # A decode clipped flat across the burst (a defect on the line) has
        # no burst to refer the phase to.
        return abs(c), (math.degrees(np.angle(c / b)) if b else math.nan), abs(b)

    if field_two:
        (te, tp, tb), (de, dp, db) = chroma(truth, LINE_333, REFERENCE_E), \
            chroma(decoded, LINE_333, REFERENCE_E)
        each("C1", 100 * (de / te - 1))
        each("C1b", 100 * ((de / db) / (te / tb) - 1) if db else math.nan)
        each("C2e", cc.wrap_degrees(dp - tp))
        ratios, phases = [], []
        for w in D2_TREADS:
            (ta, tph, _), (da, dph, _) = chroma(truth, LINE_332, w), chroma(decoded, LINE_332, w)
            ratios.append(100 * (da / ta - 1))
            phases.append(cc.wrap_degrees(dph - tph))
        each("C2", float(np.mean(phases)))
        each("C3a", max(ratios) - min(ratios))
        each("C3p", max(phases) - min(phases))
        each("C3m", float(np.mean(ratios)))
        g1 = {}
        for name, w, _, _ in G1:
            ta = abs(fsc_phasor(truth, LINE_333, *w))
            da = abs(fsc_phasor(decoded, LINE_333, *w))
            g1[name] = da / ta
            each(f"C4 {name}", 100 * (da / ta - 1))
        ref = g1["60 %"]
        each("C4n", [100 * (g1["20 %"] / ref - 1) if ref else math.nan,
                     100 * (g1["100 %"] / ref - 1) if ref else math.nan])
    bursts = []
    for ln in sync_lines:
        tb, db = abs(fsc_phasor(truth, ln, *BURST)), abs(fsc_phasor(decoded, ln, *BURST))
        if tb > 50.0:  # lines with a burst (BT.1700 burst blanking)
            bursts.append(100 * (db / tb - 1))
    each("B1", bursts)

    # Response.
    for f, (b0, b1) in MULTIBURST if field_one else ():
        key = f"F1 {f / 1e6:g}" if f <= F1_JUDGED_HZ else f"F1h {f / 1e6:g}"
        w = (b0 + PACKET_MARGIN_US, b1 - PACKET_MARGIN_US)
        each(key, 20 * math.log10(tone_amplitude(decoded, LINE_20, *w, f)
                                  / tone_amplitude(truth, LINE_20, *w, f)))
    for ln in kept((LINE_19, LINE_332)):
        k_factor = {}
        had = {}
        for name, frame in (("t", truth), ("d", decoded)):
            bar = level(frame, ln, *WHITE_BAR) - level(frame, ln, *BACK_PORCH)
            p, h = pulse_2t(frame, ln)
            k_factor[name] = 25 * abs(bar / p - 1)  # ¼|B/P − 1| in %
            had[name] = h
        each("F2k", k_factor["d"] - k_factor["t"])
        each("F2d", had["d"] - had["t"])
    if field_one:
        ty, tc, tty, ttc = pulse_20t(truth, LINE_19)
        dy, dc, dty, dtc = pulse_20t(decoded, LINE_19)
        each("F3g", 100 * ((dc / dy) / (tc / ty) - 1))
        each("F3d", 1e3 * ((dtc - dty) - (ttc - tty)))

    # SC/H (from field 1's bursts), noise, picture.
    ut, ud = (u_phase_at_line_1(truth), u_phase_at_line_1(decoded)) if field_one \
        else (None, None)
    if ut is not None and ud is not None:
        each("T2", cc.wrap_degrees(ud - ut))
    for ln in kept(NOISE_LINES):
        each("N1", min(video_snr_db(decoded, ln), 120.0))
    sq = []
    for ln in kept(ACTIVE_LINES):
        n = window(ln, *ACTIVE, False)
        sq.append(np.mean((decoded[n] - truth[n]) ** 2))
    each("P1", math.sqrt(float(np.mean(sq))))


# ---------------------------------------------------------------------------
# Truth conformance (metrics document, "Truth conformance")
# ---------------------------------------------------------------------------


def truth_conformance(frame) -> list:
    """Each IEC 60856 Figure 7-10 element of a truth frame, in or out.

    The Figures' tolerances are on the inserted signal, so they are checked
    here, on videosynth's truth, and are not decoder thresholds.
    """
    rows = []

    def add(element, value, nominal, tolerance, unit, source):
        value = float(value)
        rows.append({"element": element, "value": value, "nominal": nominal,
                     "tolerance": tolerance, "unit": unit, "source": source,
                     "in": bool(abs(value - nominal) <= tolerance)})

    for ln in (LINE_19, LINE_332):
        add(f"B2 white bar, line {ln}", level(frame, ln, *WHITE_BAR), WHITE_MV,
            0.005 * WHITE_MV, "mV", "Figure 7a: 700 mV ± 0.5 %")
        p, h = pulse_2t(frame, ln)
        bar = level(frame, ln, *WHITE_BAR) - level(frame, ln, *BACK_PORCH)
        add(f"B1 2T half-amplitude duration, line {ln}", h, 200.0, 6.0, "ns",
            "Figure 7b: 200 ± 6 ns")
        add(f"B1 2T K-factor, line {ln}", 25 * abs(bar / p - 1), 0.0, 0.25, "%",
            "Figure 7b: K ≤ 0.25 %")
    for (w, nominal) in zip(D1_TREADS, D1_LEVELS_MV):
        add(f"D1 tread {nominal:g} mV, line 19", level(frame, LINE_19, *w), nominal, 7.0, "mV",
            "Figure 7d: ±1 % of B2")
    steps = np.diff([level(frame, LINE_19, *w) for w in D1_TREADS])
    add("D1 step inequality, line 19", 100 * (steps.max() - steps.min()) / steps.mean(), 0.0,
        0.5, "%", "Figure 7d: < 0.5 % (open item 3)")
    ay, ac, ty, tc = pulse_20t(frame, LINE_19)
    add("F 20T peak, line 19", ay + ac, WHITE_MV, 7.0, "mV", "Figure 7c: ±1 % of B2")
    add("F 20T chroma-luma delay, line 19", 1e3 * (tc - ty), 0.0, 20.0, "ns",
        "Figure 7c (§9.1.6 for the playback residual)")
    add("C1 bar, line 20", level(frame, LINE_20, *BAR_C1), 560.0, 7.0, "mV", "Figure 8a: ±1 %")
    add("C2 bar, line 20", level(frame, LINE_20, *BAR_C2), 140.0, 7.0, "mV", "Figure 8b: ±1 %")
    for f, (b0, b1) in MULTIBURST:
        a = tone_amplitude(frame, LINE_20, b0 + PACKET_MARGIN_US, b1 - PACKET_MARGIN_US, f)
        add(f"C3 multiburst {f / 1e6:g} MHz, line 20", 2 * a, 420.0, 7.0, "mV p-p",
            "Figure 8c: 420 mV p-p ± 1 % of B2")
    amps, phases = [], []
    for w in D2_TREADS:
        c, b = fsc_phasor(frame, LINE_332, *w), fsc_phasor(frame, LINE_332, *BURST)
        amps.append(2 * abs(c))
        phases.append(math.degrees(np.angle(c / b)))
    add("D2 subcarrier, line 332", float(np.mean(amps)), D2_PP_MV, 0.05 * D2_PP_MV, "mV p-p",
        "Figure 9: 280 mV p-p ± 5 %")
    add("D2 differential gain, line 332", 100 * (max(amps) - min(amps)) / np.mean(amps), 0.0,
        DG_PCT, "%", "Figure 9: DG ≤ 0.5 %")
    add("D2 differential phase, line 332", max(phases) - min(phases), 0.0, DP_DEG, "deg",
        "Figure 9: DP ≤ 0.2°")
    u = u_phase_at_line_1(frame)
    if u is not None:
        # Phase of D2 against +U: the phasor's lattice phase less +U's.
        d2 = fsc_phasor(frame, LINE_332, *D2_TREADS[2])
        u_lattice = u - 90.0 * float(zero_h(1))
        add("D2 phase to +U, line 332",
            abs(cc.wrap_degrees(math.degrees(np.angle(d2)) - u_lattice)), 60.0, C2_DEG, "deg",
            "Figure 9: 60 ± 5° (V-switch sign removed)")
    grey = level(frame, LINE_333, *GREY)
    add("Grey, line 333", grey, 350.0, 7.0, "mV", "Figure 10a, b: 50 % ± 1 %")
    for name, w, pp, _ in G1:
        add(f"G1 {name}, line 333", 2 * abs(fsc_phasor(frame, LINE_333, *w)), pp, 7.0, "mV p-p",
            "Figure 10a: ±1 % of B2")
        add(f"G1 {name} DC content, line 333", level(frame, LINE_333, *w) - grey, 0.0,
            0.005 * WHITE_MV, "mV", "Figure 10a: ≤ 0.5 %")
    add("E, line 333", 2 * abs(fsc_phasor(frame, LINE_333, *REFERENCE_E)), E_PP_MV, 7.0,
        "mV p-p", "Figure 10b: 60 % ± 1 % of B2")
    pp = []
    for ln in NORMAL_SYNC_LINES[:50]:
        n = window(ln, *PILOT, False)
        pp.append(float(frame[n].max() - frame[n].min()))
    add("Pilot burst (largest sample p-p), lines 6-55", float(np.mean(pp)), 600.0, 60.0,
        "mV p-p", "§9.1.2: 6/7 of 700 mV ± 10 %")
    return rows


def conformance_markdown(rows: list) -> str:
    out = ["| Element | Truth | Nominal | Tolerance | Source | In |",
           "|---|---|---|---|---|---|"]
    for r in rows:
        out.append(f"| {r['element']} | {r['value']:.3f} {r['unit']} | {r['nominal']:g} | "
                   f"±{r['tolerance']:g} | {r['source']} | {'yes' if r['in'] else '**no**'} |")
    return "\n".join(out)


# ---------------------------------------------------------------------------
# The comparator's floor
# ---------------------------------------------------------------------------

# An ideal decode written as whole 10-bit codes, as ld-decode writes them:
# the truth with a 0.1 % gain and a fraction of a code of offset, requantised.
QUANTISATION_CASES = ((1.001, 0.3), (0.999, -0.4))
# The measurements a gain or offset leaves unchanged, so that what they read
# here is the quantisation alone.
FLOOR_METRICS = ("C3a", "C3p", "L4i", "C4n", "F2k", "F2d", "F3g", "F3d")


def quantisation_floor(truth: PalCvbsFile, frames) -> dict:
    """Each FLOOR_METRICS measurement's largest |value| over the cases.

    The truth is itself whole 10-bit codes (1.19 mV), and a subcarrier
    locked to the 4fsc lattice repeats its rounding every cycle, so no
    window averages it away. A decoder's result inside this floor is not
    resolved by the comparator.
    """
    metrics = metric_table()
    for gain, offset in QUANTISATION_CASES:
        for i in frames:
            f = truth.frame(i)
            q = np.round(f / MV_PER_CODE * gain + offset) * MV_PER_CODE
            measure_pair(f"{gain:g}/{offset:g}/{i}", f, q, metrics, True)
    return {k: max(abs(x) for _, x in metrics[k].values) for k in FLOOR_METRICS}


# ---------------------------------------------------------------------------
# Alignment and the comparison
# ---------------------------------------------------------------------------


def compare(truth: PalCvbsFile, decoded: PalCvbsFile, offset_mv: float = 0.0) -> cc.Comparison:
    """Aligns and measures. `offset_mv` is added to every decoded sample (the
    comparator's own check, plan Task 7.2)."""
    t_frames = [truth.frame(i) for i in range(truth.frame_count)]
    t_vbi = [read_vbi(f) for f in t_frames]
    d_vbi = [read_vbi(decoded.frame(i) + offset_mv) for i in range(decoded.frame_count)]
    pairs, notes = cc._pair_frames(t_vbi, d_vbi)
    # Frames, step 3: each frame's place in the 4-frame sequence, which
    # paired frames must share; a break in the truth's own sequence is noted.
    t_seq = [sequence_position(u_phase_at_line_1(f)) for f in t_frames]
    for i in range(1, len(t_seq)):
        if None not in (t_seq[i - 1], t_seq[i]) and t_seq[i] != (t_seq[i - 1] + 1) % 4:
            notes.append(f"truth frame {i}: 4-frame sequence position {t_seq[i]} after "
                         f"{t_seq[i - 1]} (the truth's own sequence restarts)")
    metrics = metric_table()

    def frame_of(t, d, label):
        frame = decoded.frame(d) + offset_mv
        d_seq = sequence_position(u_phase_at_line_1(frame))
        if d_seq != t_seq[t]:
            notes.append(f"{label}: sequence position {d_seq} decoded, {t_seq[t]} in the truth")
        return t_frames[t], frame

    unmeasured = cc.measure_frames(measure_pair, pairs, frame_of, metrics, notes)
    result = cc.Comparison(metrics, [(t, d, lab) for t, d, lab, _ in pairs], notes,
                           truth.frame_count, decoded.frame_count, offset_mv,
                           unmeasured=unmeasured)
    first = next((t for t, _, _, programme in pairs if programme), None)
    result.conformance = truth_conformance(t_frames[first]) if first is not None else []
    return result
