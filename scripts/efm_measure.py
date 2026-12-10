# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""EFM recovered from the recorded pit pattern (or the RF), against the truth.

Audio and EFM plan Task 5.4. Written from the E1, E2 and S6 notes and IEC
60857 Amendment 2 alone; imports nothing from ld-creator.

    python3 -E -B scripts/efm_measure.py <run>/rf.resolved.yaml <d4 tap base>
        [--begin S] [--end S] [--level] [--rf <rf.ddd.flac>]

- **Truth.** The `.efm` the resolved project names and its `.efm.meta`,
  placed by the E1 timing contract: frame spans A_k from the 44.1 kHz
  sequence (NTSC's 1471/1472 pattern, or 294·k on PAL), a stretch from
  588·A_r for each run of rows with t-values, runs alternating from +1,
  bit b at datum + b/f_bit − F·(frame period), the datum (57/90)/4fsc on
  NTSC and (1/2)/4fsc on PAL. The standard is the one the run's CVBS
  `.meta` names.
- **The EFM out of D4.** The baseband of the pit pattern b(t) is exactly
  −(2/π)·arcsin s(t) (S6, "The recorded waveform"), so b is averaged
  exactly over cells of 1/(32 f_bit), low-passed to 3.5 MHz (above the
  subcarriers, below the carrier's sidebands), and inverted:
  −s = sin(π·β/2) = a_A·(cos θ_I + cos θ_II) + a_E·e. A low-pass at 2 MHz
  leaves a_E·e, and dividing out the Figure 24 shelf (1 + jωt₃)/(1 + jωt₂)
  leaves the NRZ through the Figure 23 low-pass and the 75 µs high-pass.
- **An ideal clock.** That signal is sampled at the truth's bit centres
  plus the delay that best aligns it with the truth NRZ (found by
  cross-correlation, and reported beside the netlist's group delay), and
  sliced at zero. The NRZ levels give the runs, and the runs the t-values,
  which are compared with the truth one for one. The eye is the smallest
  sample, signed by the truth level, over the mean |sample|.
- **The level (Figure 25).** With `--level`: the one-sided power spectrum
  of b (Welch, Hann, 2^20 cells, the cell's sinc divided out) in a 30 kHz
  Gaussian resolution bandwidth with an rms detector, peak over
  400–500 kHz, against the carrier line's power A_c²/2, A_c integrated
  exactly from the edges. The run's video must be the unmodulated carrier
  (the S6 note's measurement), and its EFM digital silence.
- **The spectrum (E2 note).** The same spectrum's shape over
  50 kHz–1.5 MHz against |H_E|² times the truth NRZ's spectrum, H_E from
  `audio_efm_derivations.efm_shaper` (an independent nodal analysis of the
  Figure 23 netlist with Figure 24).
- **From the RF** (`--rf`, Task 5.5): the same recovery on the captured
  RF, low-passed to 2 MHz with no arcsin inversion (the readout is linear
  in b), to show that the player and capture chain leave the EFM band
  decodable.
"""

from __future__ import annotations

import argparse
import json
import math
import re
import sqlite3
import sys
from dataclasses import dataclass
from pathlib import Path

import numpy as np

import audio_efm_derivations as derivations
import rf_analysis as ra

# --- Clocks (E1 note, "Clocks"; IEC 60857 and IEC 60856 Amendment 2 §13.2) ----
F_BIT_HZ = 4_321_800.0  # 98 Fs, Fs = 44.1 kHz exactly on both standards
BITS_PER_F1_FRAME = 588


@dataclass(frozen=True)
class EfmClock:
    """The E1 timing contract of one standard."""
    name: str
    datum_s: float  # WAV sample 0 / channel bit 0 after 0H of frame 0
    frame_s: float
    carrier_hz: float  # the unmodulated (blanking) carrier, for the Figure 25 reference

    def samples_before(self, frame: int) -> int:
        """S_k: 44.1 kHz samples before video frame k (E1 rule 2)."""
        if self.name == "PAL":
            return 1764 * frame  # 44 100/25 exactly
        full, rest = divmod(frame, 100)
        total = full * 147_147  # SMPTE 272M Table 1
        for k in range(rest):
            j = k + 1
            total += 1471 if (j % 2 == 0 or j in (23, 47, 71)) else 1472
        return total


NTSC = EfmClock("NTSC", (57.0 / 90.0) / (4.0 * (315e6 / 88)), 1001.0 / 30000.0,
                ra.NTSC.blanking_hz)
# E1 PAL rule 1: ½ of a 4fsc period (fsc = 283.75 fH + 25 Hz).
PAL = EfmClock("PAL", 0.5 / (4.0 * ra.PAL.fsc_hz), 1.0 / 25.0, ra.PAL.blanking_hz)
CLOCKS = {"NTSC": NTSC, "PAL": PAL}
T1_S, T2_S, T3_S = derivations.T1_HP, derivations.T2_PE, derivations.T3_PE  # Figure 24

# --- Recovery settings ------------------------------------------------------------
CELLS_PER_BIT = 32  # cell rate 138.3 MHz: aliasing of carrier harmonics negligible
CHUNK_CELLS = 1 << 22  # 30 ms per FFT block
OVERLAP_CELLS = 1 << 16  # 474 us each side: every filter here settles in < 10 us
BASEBAND_PASS_HZ, BASEBAND_STOP_HZ = 3.5e6, 4.0e6  # keeps 2f_II - f_I = 3.32 MHz
EFM_PASS_HZ, EFM_STOP_HZ = 1.95e6, 2.10e6  # Figure 23 stop band; I starts at 2.15 MHz
# The Figure 23 ladder and its all-pass equaliser delay the EFM by about
# 3.5 us; the search covers that with margin.
DELAY_SEARCH_S = 10e-6

# --- Figure 25 -----------------------------------------------------------------------
RBW_HZ = 30e3
LEVEL_BAND_HZ = (400e3, 500e3)
LEVEL_SEGMENT_CELLS = 1 << 20
SHAPE_BAND_HZ = (50e3, 1.5e6)


def raised_cosine_lowpass(f, pass_hz, stop_hz):
    f = np.abs(f)
    x = np.clip((f - pass_hz) / (stop_hz - pass_hz), 0.0, 1.0)
    return 0.5 * (1.0 + np.cos(np.pi * x))


def inverse_shelf(f):
    jw = 2j * np.pi * f
    return (1.0 + jw * T2_S) / (1.0 + jw * T3_S)


# --- Truth (E1 timing contract) ----------------------------------------------------


def samples_before(frame: int, clock: EfmClock = NTSC) -> int:
    return clock.samples_before(frame)


def span_start_bit(frame: int, clock: EfmClock = NTSC) -> int:
    return BITS_PER_F1_FRAME * (clock.samples_before(frame) // 6)


@dataclass
class Stretch:
    start_bit: int
    t_values: np.ndarray

    @property
    def end_bit(self) -> int:
        return self.start_bit + int(self.t_values.sum())

    def run_starts(self) -> np.ndarray:
        return self.start_bit + np.concatenate([[0], np.cumsum(self.t_values[:-1])])


def read_truth(efm_path: Path, clock: EfmClock = NTSC) -> list[Stretch]:
    """The stream's stretches, each placed from its span start (E1 rules 2-4)."""
    data = np.fromfile(efm_path, dtype=np.uint8)
    t_values = (data & 0x0F).astype(np.int64)
    if np.any(data & 0xF0):
        raise ValueError("the truth has doubted t-values")
    meta = Path(str(efm_path) + ".meta")
    with sqlite3.connect(f"file:{meta}?mode=ro", uri=True) as db:
        rows = db.execute("SELECT frame_id, t_value_offset, t_value_count FROM efm_frame "
                          "ORDER BY frame_id").fetchall()
    stretches, current = [], None
    for frame, offset, count in rows:
        if count == 0:
            current = None
            continue
        values = t_values[offset:offset + count]
        if current is None:
            current = [span_start_bit(frame, clock), [values]]
            stretches.append(current)
        else:
            current[1].append(values)
    return [Stretch(start, np.concatenate(parts)) for start, parts in stretches]


def bit_time(bit, first_frame: int, clock: EfmClock = NTSC):
    return clock.datum_s + np.asarray(bit, dtype=float) / F_BIT_HZ - first_frame * clock.frame_s


def bit_of(t, first_frame: int, clock: EfmClock = NTSC):
    """The (fractional) bit index at time t: the inverse of bit_time."""
    return (np.asarray(t, dtype=float) - clock.datum_s + first_frame * clock.frame_s) * F_BIT_HZ


def truth_levels(stretches, first_bit: int, count: int) -> np.ndarray:
    """The NRZ level of bits first_bit … first_bit + count − 1: ±1, 0 in gaps."""
    levels = np.zeros(count, dtype=np.int8)
    for s in stretches:
        lo, hi = max(s.start_bit, first_bit), min(s.end_bit, first_bit + count)
        if lo >= hi:
            continue
        starts = s.run_starts()
        run = np.searchsorted(starts, np.arange(lo, hi), side="right") - 1
        levels[lo - first_bit:hi - first_bit] = np.where(run % 2 == 0, 1, -1)
    return levels


def runs_of(levels: np.ndarray):
    """Run lengths of a ±1 sequence, without its first and last (partial) runs."""
    change = np.flatnonzero(np.diff(levels) != 0) + 1
    return np.diff(change)


# --- Resolved project ----------------------------------------------------------------


@dataclass
class Run:
    first_frame: int
    efm_path: Path
    profile: str
    clock: EfmClock = NTSC


def read_resolved(path: Path) -> Run:
    text = path.read_text()

    def key(block, name):
        m = re.search(rf"^{block}:\n(?:  .*\n)*?  {name}: (.*)$", text, re.M)
        return m.group(1).strip().strip('"') if m else None

    video = key("input", "video_path")
    standard = ra.standard_of_cvbs(Path(video)) if video else ra.NTSC
    return Run(int(key("input", "first_frame")), Path(key("input", "efm_path")),
               key("rf_capture", "profile"), CLOCKS[standard.name])


# --- The EFM out of the pulse train -----------------------------------------------------


def efm_from_cells(cells: np.ndarray, rate_hz: float, invert_arcsin: bool = True,
                   equaliser=None) -> np.ndarray:
    """a_E·HP(LP(NRZ)) from a block of cell averages of b (or of RF samples).

    `equaliser(f)`, if given, multiplies the spectrum as well: the stable
    part of an inverse the caller needs (the DdD shelf for RF).
    """
    n = cells.size
    f = np.fft.rfftfreq(n, 1.0 / rate_hz)
    spectrum = np.fft.rfft(cells)
    if invert_arcsin:
        box = np.sinc(f / rate_hz)
        beta = np.fft.irfft(spectrum * raised_cosine_lowpass(f, BASEBAND_PASS_HZ,
                                                             BASEBAND_STOP_HZ) / box, n)
        spectrum = np.fft.rfft(np.sin(0.5 * np.pi * beta))
    efm = spectrum * raised_cosine_lowpass(f, EFM_PASS_HZ, EFM_STOP_HZ) * inverse_shelf(f)
    if equaliser is not None:
        efm = efm * equaliser(f)
    return np.fft.irfft(efm, n)


def undo_high_passes(values, rate_hz, carried, time_constants):
    """Undo first-order high-passes sτ/(1 + sτ), one after another.

    The inverse is x = y + (1/τ)·∫y, an integrator, so it is applied in the
    time domain over each stretch that carries EFM (a gap restarts it), and
    the unknown constant of integration is taken as the one that leaves the
    stretch's NRZ mean at zero: EFM is DC-free to within its bounded
    digital sum value.
    """
    out = values.copy()
    edges = np.flatnonzero(np.diff(carried.astype(np.int8)) != 0) + 1
    for idx in np.split(np.arange(values.size), edges):
        if idx.size == 0 or not carried[idx[0]]:
            continue
        seg = out[idx]
        for tau in time_constants:
            seg = seg + np.cumsum(seg) / (rate_hz * tau)
            seg = seg - seg.mean()
        out[idx] = seg
    return out


def recovered_blocks(source, t_begin: float, t_end: float, rate_hz: float, invert_arcsin,
                     equaliser=None):
    """(times, signal) blocks over [t_begin, t_end), overlap-save.

    `source(t0, count)` returns `count` samples from t0 at `rate_hz`.
    """
    step = CHUNK_CELLS - 2 * OVERLAP_CELLS
    total = int(math.floor((t_end - t_begin) * rate_hz))
    for first in range(0, total, step):
        count = min(step, total - first)
        t0 = t_begin + (first - OVERLAP_CELLS) / rate_hz
        block = source(t0, count + 2 * OVERLAP_CELLS)
        r = efm_from_cells(block, rate_hz, invert_arcsin,
                           equaliser)[OVERLAP_CELLS:OVERLAP_CELLS + count]
        yield t_begin + (first + 0.5 + np.arange(count)) / rate_hz, r


def recover(source, rate_hz: float, stretches, first_frame: int, t_begin: float,
            t_end: float, invert_arcsin: bool = True, equaliser=None,
            high_passes_s=(T1_S,), clock: EfmClock = NTSC) -> dict:
    """The t-values recovered with an ideal clock, against the truth.

    `high_passes_s` are the first-order high-passes to undo after the
    Figure 24 shelf: the 75 µs of Figure 24 itself, and for RF the DdD's
    AC coupling as well. An empty tuple leaves the signal AC-coupled, as a
    slicer without DC restoration sees it.
    """
    times, values = zip(*recovered_blocks(source, t_begin, t_end, rate_hz, invert_arcsin,
                                          equaliser))
    times, values = np.concatenate(times), np.concatenate(values)
    sample_bits = np.floor(bit_of(times, first_frame, clock)).astype(np.int64)
    carried_samples = truth_levels(stretches, int(sample_bits[0]),
                                   int(sample_bits[-1] - sample_bits[0]) + 1)[
        sample_bits - sample_bits[0]] != 0
    values = undo_high_passes(values, rate_hz, carried_samples, high_passes_s)
    # Bits whose centres lie inside the record, with margin for the delay.
    margin = DELAY_SEARCH_S + 1e-6
    b_lo = math.ceil(bit_of(t_begin + margin, first_frame, clock))
    b_hi = math.floor(bit_of(t_end - margin, first_frame, clock))
    bits = np.arange(b_lo, b_hi)
    truth = truth_levels(stretches, b_lo, bits.size)
    centres = bit_time(bits, first_frame, clock) + 0.5 / F_BIT_HZ

    # Delay: the lag of the best correlation with the truth NRZ, coarse by an
    # FFT cross-correlation on the cells, then refined on the bit centres.
    def correlation(delay):
        return float(np.dot(np.interp(centres + delay, times, values), truth))

    n = min(values.size, 1 << 22)
    cell_bits = np.floor(bit_of(times[:n], first_frame, clock)).astype(np.int64)
    cell_truth = truth_levels(stretches, int(cell_bits[0]),
                              int(cell_bits[-1] - cell_bits[0]) + 1)[cell_bits - cell_bits[0]]
    xc = np.fft.irfft(np.fft.rfft(values[:n]) * np.conj(np.fft.rfft(cell_truth.astype(float))), n)
    limit = int(DELAY_SEARCH_S * rate_hz)
    lags = np.concatenate([np.arange(0, limit), np.arange(-limit, 0)])
    coarse = lags[int(np.argmax(np.abs(xc[lags])))] / rate_hz
    lo, hi = coarse - 2.0 / rate_hz, coarse + 2.0 / rate_hz
    for _ in range(40):  # golden-section refinement of the peak
        a, b = lo + 0.382 * (hi - lo), lo + 0.618 * (hi - lo)
        if abs(correlation(a)) > abs(correlation(b)):
            hi = b
        else:
            lo = a
    delay = 0.5 * (lo + hi)
    sample = np.interp(centres + delay, times, values)
    polarity = 1 if correlation(delay) > 0 else -1
    level = np.where(sample * polarity >= 0, 1, -1).astype(np.int8)
    carried = truth != 0
    bit_errors = int(np.count_nonzero(level[carried] != truth[carried]))
    eye = sample[carried] * polarity * truth[carried]
    # t-values stretch by stretch, without each one's partial first and last run.
    edges = np.flatnonzero(np.diff(carried.astype(np.int8)) != 0) + 1
    bounds = np.split(np.arange(bits.size), edges)
    compared = errors = 0
    for idx in bounds:
        if not carried[idx[0]] or idx.size < 64:
            continue
        got, want = runs_of(level[idx]), runs_of(truth[idx])
        compared += want.size
        if got.size != want.size:
            errors += abs(got.size - want.size) + int(np.count_nonzero(
                got[:min(got.size, want.size)] != want[:min(got.size, want.size)]))
        else:
            errors += int(np.count_nonzero(got != want))
    return {
        "bits": int(np.count_nonzero(carried)),
        "bit_errors": bit_errors,
        "t_values": compared,
        "t_value_errors": errors,
        "delay_ns": delay * 1e9,
        "polarity": polarity,
        "eye": float(eye.min() / np.abs(sample[carried]).mean()) if carried.any() else math.nan,
        "gap_bits": int(np.count_nonzero(~carried)),
    }


def edge_source(times, polarity):
    def source(t0, count):
        return ra.pulse_cell_averages(times, polarity, t0, CELLS_PER_BIT * F_BIT_HZ, count)
    return source


# S13: the DdD's AC coupling (C401 into 500 ohm, tau = 50 us) and its OPA690
# shelf (zero 936 Hz, pole 7.96 kHz, unity at high frequency).
DDD_COUPLING_S = 500.0 * 100e-9
DDD_SHELF_ZERO_HZ, DDD_SHELF_POLE_HZ = 936.0, 7960.0


def ddd_shelf_inverse(f):
    jf = 1j * np.asarray(f)
    return (jf + DDD_SHELF_POLE_HZ) / (jf + DDD_SHELF_ZERO_HZ)


def rf_source(rf: np.ndarray, rf_rate_hz: float = 40e6):
    """RF samples, sample n at n/rate (time origin of docs/reference/rf-output.md),
    less the record's mean: one constant, which the inverse high-passes would
    otherwise integrate into a ramp."""
    mean = float(np.mean(rf))

    def source(t0, count):
        first = int(round(t0 * rf_rate_hz))
        out = np.zeros(count)
        lo, hi = max(first, 0), min(first + count, rf.size)
        if hi > lo:
            out[lo - first:hi - first] = rf[lo:hi] - mean
        return out
    return source


# --- Figure 25 level and the spectrum's shape --------------------------------------------


def pulse_spectrum(times, polarity, t_begin, t_end):
    """One-sided PSD of b, Welch with Hann segments, the cell sinc divided out."""
    rate = CELLS_PER_BIT * F_BIT_HZ
    n = LEVEL_SEGMENT_CELLS
    window = np.hanning(n)
    total = int((t_end - t_begin) * rate)
    acc, segments = np.zeros(n // 2 + 1), 0
    for first in range(0, total - n + 1, n // 2):
        cells = ra.pulse_cell_averages(times, polarity, t_begin + first / rate, rate, n)
        acc += np.abs(np.fft.rfft((cells - cells.mean()) * window)) ** 2
        segments += 1
    f = np.fft.rfftfreq(n, 1.0 / rate)
    psd = 2.0 * acc / segments / (rate * np.sum(window ** 2)) / np.sinc(f / rate) ** 2
    return f, psd


def rbw_power(f, psd, centre_hz):
    sigma = RBW_HZ / (2.0 * math.sqrt(2.0 * math.log(2.0)))
    return float(np.sum(psd * np.exp(-0.5 * ((f - centre_hz) / sigma) ** 2)) * (f[1] - f[0]))


def carrier_line(times, polarity, t_begin, t_end, guess_hz=NTSC.carrier_hz):
    """The carrier's frequency and line amplitude from the edges."""
    def amplitude(fr):
        return abs(ra.pulse_spectrum_line(times, polarity, fr, t_begin, t_end))
    span = t_end - t_begin
    grid = guess_hz + np.linspace(-20.0, 20.0, 81) / span
    best = grid[int(np.argmax([amplitude(g) for g in grid]))]
    lo, hi = best - 0.5 / span, best + 0.5 / span
    for _ in range(50):
        a, b = lo + 0.382 * (hi - lo), lo + 0.618 * (hi - lo)
        if amplitude(a) > amplitude(b):
            hi = b
        else:
            lo = a
    frequency = 0.5 * (lo + hi)
    return frequency, amplitude(frequency)


def efm_level(times, polarity, t_begin, t_end, clock: EfmClock = NTSC) -> dict:
    f, psd = pulse_spectrum(times, polarity, t_begin, t_end)
    carrier_hz, carrier = carrier_line(times, polarity, t_begin, t_end, clock.carrier_hz)
    reference = carrier ** 2 / 2.0
    centres = np.arange(LEVEL_BAND_HZ[0], LEVEL_BAND_HZ[1] + 1.0, 1e3)
    powers = np.array([rbw_power(f, psd, c) for c in centres])
    peak = int(np.argmax(powers))
    return {"level_db": 10.0 * math.log10(powers[peak] / reference),
            "peak_hz": float(centres[peak]), "carrier_hz": carrier_hz,
            "carrier_amplitude": carrier, "spectrum": (f, psd), "reference": reference}


def nrz_spectrum(stretches, first_bit, count):
    """One-sided PSD of the truth NRZ at the bit rate, the bit's sinc applied."""
    levels = truth_levels(stretches, first_bit, count).astype(float)
    n = 1 << 17
    window = np.hanning(n)
    acc, segments = np.zeros(n // 2 + 1), 0
    for first in range(0, levels.size - n + 1, n // 2):
        acc += np.abs(np.fft.rfft(levels[first:first + n] * window)) ** 2
        segments += 1
    f = np.fft.rfftfreq(n, 1.0 / F_BIT_HZ)
    return f, 2.0 * acc / segments / (F_BIT_HZ * np.sum(window ** 2)) * np.sinc(f / F_BIT_HZ) ** 2


def spectrum_shape(level: dict, stretches, first_frame, t_begin, t_end,
                   clock: EfmClock = NTSC) -> dict:
    """The recorded EFM spectrum against |H_E|² × the truth NRZ's, in 30 kHz."""
    f, psd = level["spectrum"]
    b_lo = math.ceil(bit_of(t_begin, first_frame, clock))
    b_hi = math.floor(bit_of(t_end, first_frame, clock))
    fn, gn = nrz_spectrum(stretches, b_lo, b_hi - b_lo)
    grid = np.linspace(1e3, 2.5e6, 2500)
    h = np.abs(derivations.efm_shaper(grid)) ** 2
    model = np.interp(fn, grid, h) * gn
    centres = np.arange(SHAPE_BAND_HZ[0], SHAPE_BAND_HZ[1] + 1.0, 10e3)
    ratio = np.array([rbw_power(f, psd, c) / rbw_power(fn, model, c) for c in centres])
    db = 10.0 * np.log10(ratio / np.mean(ratio))
    return {"worst_db": float(np.max(np.abs(db))), "rms_db": float(np.sqrt(np.mean(db ** 2))),
            "gain_db": float(10.0 * np.log10(np.mean(ratio)))}


def netlist_group_delay_ns(f_hz=0.72e6) -> float:
    """The Figure 23 network's group delay near the T3 fundamental."""
    return float(derivations.group_delay(np.array([f_hz]), derivations.ALL_SECTIONS,
                                         df=100.0)[0] * 1e9)


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("resolved", type=Path, help="the run's rf.resolved.yaml")
    parser.add_argument("d4", type=Path, help="base path of the run's recording_limiter tap")
    parser.add_argument("--begin", type=float, help="start, seconds (default: the tap's)")
    parser.add_argument("--end", type=float, help="end, seconds (default: the tap's)")
    parser.add_argument("--level", action="store_true", help="measure the Figure 25 level")
    parser.add_argument("--rf", type=Path, help="also recover the EFM from this RF (.ddd.flac or .s16)")
    parser.add_argument("--json", type=Path)
    args = parser.parse_args(argv)

    run = read_resolved(args.resolved)
    stretches = read_truth(run.efm_path, run.clock)
    tap = ra.read_tap(args.d4)
    times, polarity = tap.records["time_s"], tap.records["polarity"]
    t_begin = args.begin if args.begin is not None else float(tap.descriptor["range_begin"]) + 1e-4
    t_end = args.end if args.end is not None else float(tap.descriptor["range_end"]) - 1e-4
    result = {"d4": recover(edge_source(times, polarity), CELLS_PER_BIT * F_BIT_HZ, stretches,
                            run.first_frame, t_begin, t_end, clock=run.clock)}
    print("D4: %(t_values)d t-values, %(t_value_errors)d wrong; %(bits)d bits, "
          "%(bit_errors)d wrong; eye %(eye).3f; delay %(delay_ns).1f ns" % result["d4"])
    if args.level:
        level = efm_level(times, polarity, t_begin, t_end, run.clock)
        shape = spectrum_shape(level, stretches, run.first_frame, t_begin, t_end, run.clock)
        level.pop("spectrum")
        result["level"], result["shape"] = level, shape
        print("EFM level %.3f dB at %.0f kHz (carrier %.3f Hz); shape against |H_E|^2 G_NRZ: "
              "worst %.3f dB" % (level["level_db"], level["peak_hz"] / 1e3,
                                 level["carrier_hz"], shape["worst_db"]))
    if args.rf:
        rf = ra.read_rf(args.rf, run.profile)
        result["rf"] = recover(rf_source(rf), 40e6, stretches, run.first_frame, t_begin, t_end,
                               invert_arcsin=False, clock=run.clock)
        print("RF: %(t_values)d t-values, %(t_value_errors)d wrong; eye %(eye).3f" % result["rf"])
    if args.json:
        args.json.write_text(json.dumps(result, indent=2, default=float))
    ok = result["d4"]["t_value_errors"] == 0 and result["d4"]["bit_errors"] == 0
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
