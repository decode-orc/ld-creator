# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Analogue audio subcarrier and EFM levels, and audio products, in raw RF.

Audio and EFM plan Task 8.3. Measures the same quantities the same way on
any NTSC or PAL RF at 40 MSPS (ld-creator's `.s16`, or a DomesdayDuplicator
capture cut with ld-cut), so that the model's RF is the prediction for a
capture. The values below are NTSC's; `--standard pal` takes IEC 60856's
instead (PAL plan Task 6.4), listed under "PAL" at the end.

- **Carrier**: the RF's envelope at blanking (8.2–9.0 µs after 0H, after
  the burst), demodulated and line-locked as `vits_measure.py rf` does
  (4–18.5 MHz band). It is the carrier's amplitude A_c at 8.1 MHz through
  the readout and the player and capture chain.
- **Subcarriers I and II** (146.25 fH and 178.75 fH, IEC 60857 §8): the RF's
  power within ±150 kHz of each (the §8.1 peak deviation), less the
  background density of the gap between them (2.45–2.66 MHz) over the same
  width, as an amplitude √(2P) relative to A_c. FM keeps a carrier's power
  whatever its modulation, so the audio content does not matter.
- **EFM**: the mean density over 400–500 kHz times 30 kHz (Amendment 2
  Figure 25's resolution bandwidth), relative to A_c²/2.
- **Background** near the subcarriers: the gap's density in 30 kHz,
  relative to A_c²/2.
- **Carrier envelope slope** (outliers plan Task 3.2): the envelope
  against the instantaneous frequency, on every flat stretch of every
  line-locked line (the video within 5 IRE p-p over 1 µs: sync tip, blanking,
  flat grey levels; chroma and edges are left out), as the median envelope
  in 0.1 MHz bins over 7.6–9.3 MHz; the slope of a straight-line fit in
  dB/MHz, and the ratio of blanking (8.1 MHz) to sync tip (7.6 MHz). It is
  the readout's and the player's transfer across the carrier's band, read
  from the capture itself.
- **Video SNR** (outliers plan Task 3.3): 100 IRE over the rms noise, in
  4.2 MHz unweighted, of lines 11–15 of each field, which the disc leaves
  at blanking (12–60 µs after 0H, flat lines only), as the S9 note defines
  the video signal-to-noise ratio.
- **Recorded levels from the carrier's AM** (outliers plan Task 3.1). On
  the pit pattern the carrier's amplitude is (4/π)·√(1 − s²), with s the
  slice level (S6 note), so the read carrier's envelope carries s² as AM
  close to the carrier, where the readout's transfer is that of the carrier
  itself. With the envelope of the carrier band (4.5–12 MHz, below the
  second harmonic's sidebands):
  - analogue audio: s² holds −a_A²·cos(θ_I − θ_II) at f_II − f_I
    (511 kHz). Its coherent average against the subcarriers' measured
    phase difference (each phase low-passed at 50 kHz, the audio's band),
    over the mean of the envelope², gives a_A, and the D4 level by the S6
    closed form, independent of the readout's and the player's transfer at
    2.3–2.8 MHz. The mean of s² in that normalisation includes the EFM's
    σ_E², estimated from the read EFM (10 kHz–1.75 MHz) against subcarrier
    I, both at the low end of the readout where it is nearly flat.
- **Second-harmonic products and the carrier on EFM peaks** (outliers plan
  Task 3.4). 2f_c − f_I and 2f_c − f_II (S6 note: the second harmonic
  carries the slice level, −26.1 dB re the carrier on D4 at −26 dB) are
  detected coherently over 12–18.5 MHz against 2φ_c − θ_a, φ_c the carrier
  band's phase and θ_a the subcarrier's low-passed phase, relative to the
  mean carrier envelope; the floor is the same detection against 2φ_c + θ_a,
  where nothing lies. The carrier on EFM peaks is the mean envelope² where
  the read EFM baseband is in its top 0.1 %, relative to its mean (S6 note:
  the carrier line falls as √(1 − s²)).
- **Products** 2f_I − f_II (1.789 MHz) and 2f_II − f_I (3.324 MHz), the two
  third-order products of the subcarriers that do not move with the video
  carrier (S6 note, "Lines"): the power within ±5 kHz less the density
  10–40 kHz either side, relative to A_c²/2. Their lines are narrow only
  while the audio is quiet; a product not above its background is reported
  as an upper bound, the background over the same 10 kHz.

Every level is of the RF as read, so it carries the transfer of the readout
and the player at the subcarrier against the carrier. The model's RF,
measured here, predicts that transfer for the IEC reference chain.

PAL (IEC 60856): subcarriers 43.75 fH and 68.25 fH (683.59 and
1066.41 kHz), the gap between their ±150 kHz bands 0.85–0.90 MHz; the
carrier at blanking 7.1 MHz, read 8.6–10.1 µs after 0H (after the burst);
the envelope slope over sync tip (6.757 MHz) to white (7.9 MHz); the video
in mV, sync found on the video low-passed to 2 MHz, below the 3.75 MHz
pilot burst on the sync tip (§9.1.2); the video SNR 700 mV over the noise
in 5.5 MHz (S9 note, PAL) on lines 8–15 and 320–327, blank on a PAL
LaserVision disc; the AM carrier band 3.5–11.5 MHz, below the lowest
second-harmonic product 2·6.757 − 1.22 = 12.3 MHz, and those products over
12–16 MHz. A PAL disc carries analogue audio or EFM, never both (IEC 60856
Amendment 2 §13.4), so σ_E is taken as zero in a_A.

    nix develop "git+file://$PWD" --command python3 -E -B scripts/audio_efm_levels.py \\
        <label>=<file.s16> [<label>=<file.s16> ...] [--standard pal] [--json out.json]

Imports nothing from ld-creator.
"""

from __future__ import annotations

import argparse
import json
import math
import sys
from dataclasses import dataclass
from pathlib import Path

import numpy as np
from scipy import ndimage, signal

import reference_demod as rd
import vits_measure as vm

FH_HZ = 4.5e6 / 286
SUBCARRIERS_HZ = {"I": 146.25 * FH_HZ, "II": 178.75 * FH_HZ}  # IEC 60857 §8
PEAK_DEVIATION_HZ = 150e3  # IEC 60857 §8.1: every peak below ±150 kHz
GAP_HZ = (2.45e6, 2.66e6)  # between the subcarriers' ±150 kHz bands
EFM_BAND_HZ = (400e3, 500e3)  # Amendment 2 Figure 25
RBW_HZ = 30e3  # Figure 25's resolution bandwidth
LINE_HALF_HZ = 5e3
FLANK_HZ = (10e3, 40e3)
SEGMENT = 1 << 16  # Welch segments: 610 Hz bins at 40 MSPS
BLANKING_US = (8.2, 9.0)
SLOPE_BAND_HZ = (7.55e6, 9.35e6)  # sync tip (7.6 MHz) to peak white (9.3 MHz), IEC 60857 §9.2.4
SLOPE_BIN_HZ = 0.1e6
FLAT_WINDOW_US = 1.0
FLAT_RANGE_IRE = 5.0  # max − min of the video over the window; chroma is tens of IRE
MIN_BIN_SAMPLES = 200
# Video noise (outliers plan Task 3.3): lines 11–15 of each field, which a
# LaserVision disc leaves at blanking (§10 codes are on lines 10, 16–18),
# 12–60 µs after 0H; unweighted, 4.2 MHz (S9 note, "Video signal-to-noise
# ratio"). A line counts only if it is flat (mean and spread within 5 IRE).
BLANK_LINE_OFFSETS = range(1, 6)  # after line 10, the first normal-sync line
BLANK_SPAN_US = (12.0, 60.0)
BLANK_LIMIT_IRE = 5.0
VIDEO_BAND_HZ = 4.2e6
MAX_SAMPLES = 40 * 1_334_667  # 40 frames


@dataclass(frozen=True)
class LevelsStandard:
    name: str
    subcarriers_hz: dict
    gap_hz: tuple
    blanking_us: tuple
    slope_band_hz: tuple
    tip_bin_mhz: float  # centre of the 0.1 MHz bin holding the sync tip
    blank_bin_mhz: float
    flat_range: float  # video units
    blank_limit: float
    signal: float  # sync-to-white … the SNR's signal, blanking to white
    blank_line_offsets: range  # after the first normal-sync line of a field
    video_band_hz: float
    am_carrier_band_hz: tuple
    harmonic_band_hz: tuple
    efm_with_audio: bool
    max_samples: int

    @property
    def products(self):
        f_i, f_ii = self.subcarriers_hz["I"], self.subcarriers_hz["II"]
        return {"2f_I − f_II": 2 * f_i - f_ii, "2f_II − f_I": 2 * f_ii - f_i}


NTSC = LevelsStandard(
    "NTSC", SUBCARRIERS_HZ, GAP_HZ, BLANKING_US, SLOPE_BAND_HZ, 7.6, 8.1, FLAT_RANGE_IRE,
    BLANK_LIMIT_IRE, 100.0, BLANK_LINE_OFFSETS, VIDEO_BAND_HZ,
    (4.5e6, 12.0e6),  # AM: below 2·7.6 MHz − 2.8 MHz = 12.4 MHz
    (12.0e6, 18.5e6),  # 2f_c − f_a: 2·7.6 − 2.8 to 2·9.3 − 2.3 MHz, within 20 MHz
    True, MAX_SAMPLES)
PAL_FH_HZ = 15_625.0
PAL = LevelsStandard(
    "PAL",
    {"I": 43.75 * PAL_FH_HZ, "II": 68.25 * PAL_FH_HZ},  # IEC 60856 §8
    (0.85e6, 0.90e6),  # 833.6 kHz (I + 150 kHz) to 916.4 kHz (II − 150 kHz)
    (8.6, 10.1),  # burst 5.6–7.85 µs; back porch to 10.5 µs
    (6.65e6, 7.95e6),  # sync tip 7.1 − 0.8·300/700 = 6.757 MHz to white 7.9 MHz (§9.1)
    6.8, 7.1,
    35.0, 35.0,  # 5 IRE of 140 is 25 mV of 700; 35 mV keeps NTSC's margin over the noise
    700.0,
    range(2, 10),  # lines 8–15 after line 6, 320–327 after line 318
    5.5e6,  # S9 note, PAL: the video band
    (3.5e6, 11.5e6), (12.0e6, 16.0e6),
    False,  # IEC 60856 Amendment 2 §13.4
    40 * 1_600_000)
STANDARDS = {"ntsc": NTSC, "pal": PAL}

# PAL line sync: the video in mV, low-passed below the pilot burst.
PAL_RF_BAND_HZ = (2.0e6, 16.0e6)  # carrier band; subcarrier II (1.07 MHz) outside the edge
PAL_SYNC_LOW_PASS_HZ = 2.0e6
PAL_SYNC_SLICE_MV = -150.0
PAL_SYNC_WIDTH_US = (4.2, 5.2)  # 4.7 µs; equalising 2.35, broad 27.3
PAL_SYNC_TIP_US = (1.0, 3.5)
PAL_BACK_PORCH_US = (8.6, 10.1)
PAL_LINE_RF = 64e-6 * rd.RF_RATE_HZ


def demodulate_block(x, std):
    """Video (NTSC IRE, PAL mV, de-emphasised) and the carrier envelope."""
    if std is NTSC:
        return vm.demodulate_block(x, vm.RF_BAND_HZ, False)
    n = x.size
    f = np.fft.fftfreq(n, 1 / rd.RF_RATE_HZ)
    spectrum = np.fft.fft(x - x.mean())
    z_spec = spectrum * rd.raised_cosine_band(f, *PAL_RF_BAND_HZ, vm.RF_EDGE_HZ) * (f > 0) * 2
    z = np.fft.ifft(z_spec)
    dz = np.fft.ifft(2j * np.pi * f * z_spec)
    inst = np.imag(np.conj(z) * dz) / (2 * np.pi * np.maximum(np.abs(z) ** 2, 1e-300))
    raw = (inst - rd.PAL.blanking_hz) / float(rd.PAL.hz_per_unit)
    video = np.real(np.fft.ifft(np.fft.fft(raw) * rd.video_filter(f, False, rd.PAL)))
    return video, np.abs(z)


def sync_edges(video, std):
    """0H of each normal-sync line (fractional RF samples)."""
    if std is NTSC:
        return vm.sync_edges(video)
    f = np.fft.rfftfreq(video.size, 1 / rd.RF_RATE_HZ)
    slow = np.fft.irfft(np.fft.rfft(video) * rd.raised_cosine_band(
        f, 0.0, PAL_SYNC_LOW_PASS_HZ, 0.5e6), video.size)
    low = slow < PAL_SYNC_SLICE_MV
    falls = np.flatnonzero(~low[:-1] & low[1:])
    rises = np.flatnonzero(low[:-1] & ~low[1:])
    us = rd.RF_RATE_HZ * 1e-6
    out = []
    for k in falls:
        i = np.searchsorted(rises, k)
        if i >= rises.size or not PAL_SYNC_WIDTH_US[0] * us < rises[i] - k < PAL_SYNC_WIDTH_US[1] * us:
            continue
        if k < 40 or k + 11.0 * us >= video.size:
            continue
        tip = slow[int(k + PAL_SYNC_TIP_US[0] * us):int(k + PAL_SYNC_TIP_US[1] * us)].mean()
        blank = slow[int(k + PAL_BACK_PORCH_US[0] * us):int(k + PAL_BACK_PORCH_US[1] * us)].mean()
        half = 0.5 * (tip + blank)
        j = k - 40 + np.flatnonzero((slow[k - 40:k + 40] > half) & (slow[k - 39:k + 41] <= half))
        if j.size == 0:
            continue
        j = int(j[-1])
        out.append(j + (slow[j] - half) / (slow[j] - slow[j + 1]))
    return np.array(out)


def line_rf(std):
    return vm.LINE_RF if std is NTSC else PAL_LINE_RF


def local_timebase(edges, i, std):
    """As vits_measure.local_timebase, at the standard's line period."""
    if std is NTSC:
        return vm.local_timebase(edges, i)
    period = line_rf(std)
    a, b = max(i - vm.TIMEBASE_HALF, 0), min(i + vm.TIMEBASE_HALF + 1, edges.size)
    idx = np.rint((edges[a:b] - edges[i]) / period)
    resid = edges[a:b] - edges[i] - idx * period
    ok = np.abs(resid) < vm.TIMEBASE_TOLERANCE * period
    if ok.sum() < 4 or np.unique(idx[ok]).size != ok.sum():
        return None
    slope, intercept = np.polyfit(idx[ok], edges[a:b][ok], 1)
    if abs(slope / period - 1) > vm.TIMEBASE_TOLERANCE:
        return None
    return intercept, slope


def carrier_amplitude(x: np.ndarray, std: LevelsStandard = NTSC) -> tuple[float, int, dict]:
    """Mean envelope at blanking over every line-locked line, the count, and the slope."""
    values = []
    bin_ids, bin_env, noise = [], [], []
    start = 0
    us = rd.RF_RATE_HZ * 1e-6
    width = int(round(FLAT_WINDOW_US * us))
    while start + 2 * vm.PAD < x.size:
        stop = min(start + vm.BLOCK, x.size)
        block = x[start:stop]
        video, env = demodulate_block(block, std)
        edges = sync_edges(video, std)
        period = line_rf(std)
        lo, hi = (vm.PAD if start else 0), video.size - vm.PAD
        flat = (ndimage.maximum_filter1d(video, width) - ndimage.minimum_filter1d(video, width)
                < std.flat_range)
        if std is NTSC:
            freq = rd.BLANKING_HZ + video * rd.HZ_PER_IRE
        else:
            freq = rd.PAL.blanking_hz + video * float(rd.PAL.hz_per_unit)
        for i, h in enumerate(edges):
            if not lo <= h < hi or h + period + 50 > video.size:
                continue
            if local_timebase(edges, i, std) is None:
                continue
            values.append(env[int(h + std.blanking_us[0] * us):int(h + std.blanking_us[1] * us)].mean())
            span = slice(int(h), int(h + period))
            band = std.slope_band_hz
            sel = flat[span] & (freq[span] >= band[0]) & (freq[span] < band[1])
            bins = ((freq[span][sel] - band[0]) // SLOPE_BIN_HZ).astype(int)
            bin_ids.append(bins)
            bin_env.append(env[span][sel])
            if i > 0 and edges[i] - edges[i - 1] > 2.5 * period:
                noise += blank_line_noise(video, edges, i, std)
        if stop == x.size:
            break
        start = stop - 2 * vm.PAD
    sums = {}
    if bin_ids:
        ids, envs = np.concatenate(bin_ids), np.concatenate(bin_env)
        sums = {int(b): envs[ids == b] for b in np.unique(ids)}
    return float(np.mean(values)), len(values), envelope_slope(sums, std), noise


def blank_line_noise(video: np.ndarray, edges, first: int, std: LevelsStandard = NTSC) -> list:
    """Noise power (IRE², PAL mV²) in the video band on each flat blank line
    after the field's first normal-sync line at edges[first] (NTSC 11–15
    after line 10)."""
    us = rd.RF_RATE_HZ * 1e-6
    out = []
    for k in std.blank_line_offsets:
        if first + k >= len(edges):
            break
        h = edges[first + k]
        seg = video[int(h + BLANK_SPAN_US[0] * us):int(h + BLANK_SPAN_US[1] * us)]
        if seg.size < (BLANK_SPAN_US[1] - BLANK_SPAN_US[0]) * us - 2:
            continue
        if abs(seg.mean()) > std.blank_limit or seg.std() > std.blank_limit:
            continue
        spectrum = np.fft.rfft(seg - seg.mean())
        f = np.fft.rfftfreq(seg.size, 1 / rd.RF_RATE_HZ)
        out.append(float(2 * np.sum(np.abs(spectrum[f <= std.video_band_hz]) ** 2) / seg.size ** 2))
    return out


def envelope_slope(bins: dict, std: LevelsStandard = NTSC) -> dict:
    """Straight-line fit of 20·log10(median envelope) against bin centre."""
    centres, levels = [], []
    for b in sorted(bins):
        if len(bins[b]) >= MIN_BIN_SAMPLES:
            centres.append(std.slope_band_hz[0] + (b + 0.5) * SLOPE_BIN_HZ)
            levels.append(20 * math.log10(float(np.median(bins[b]))))
    if len(centres) < 2:
        return {"db_per_mhz": None, "bins": len(centres)}
    c = np.array(centres) / 1e6
    fit = np.polyfit(c, levels, 1)
    level = dict(zip(np.round(c, 2), levels))
    tip, blank = level.get(std.tip_bin_mhz), level.get(std.blank_bin_mhz)
    return {"db_per_mhz": float(fit[0]), "bins": len(centres),
            "span_mhz": [float(c[0]), float(c[-1])],
            "blanking_re_sync_tip_db": (float(blank - tip) if tip is not None and blank is not None
                                        else None),
            "residual_db": float(np.std(np.array(levels) - np.polyval(fit, c)))}


SUBCARRIER_HALF_BAND_HZ = 200e3
EFM_BASEBAND_HZ = (0.01e6, 1.75e6)  # §13.1.2
PHASE_LOW_PASS_HZ = 50e3  # the audio band and its FM phase
EFM_PEAK_FRACTION = 1e-3
AM_EDGE_HZ = 50e3


def d4_level_db(a_a: float, m: int = 256) -> float:
    """The S6 closed form: the subcarrier line on D4 re the carrier line, no EFM."""
    th = 2 * np.pi * np.arange(m) / m
    t1, t2 = np.meshgrid(th, th, indexing="ij")
    s = a_a * (np.cos(t1) + np.cos(t2))
    beta1 = 2 * np.mean(np.arcsin(s) * np.cos(t1))
    return 20 * math.log10(beta1 / (2 * np.mean(np.sqrt(1 - s ** 2))))


def recorded_levels(x: np.ndarray, std: LevelsStandard = NTSC) -> dict:
    """a_A, and its D4 level, from the carrier's AM at f_II − f_I."""
    block, pad = vm.BLOCK, vm.PAD
    coherent, power, count = 0j, 0.0, 0
    efm_power, sub_power = 0.0, 0.0
    products, floors = {"I": 0j, "II": 0j}, {"I": 0j, "II": 0j}
    amplitude_sum = 0.0
    peak_y, peak_env = [], []
    start = 0
    while start + 2 * pad < x.size:
        stop = min(start + block, x.size)
        seg = x[start:stop] - x[start:stop].mean()
        f = np.fft.fftfreq(seg.size, 1 / rd.RF_RATE_HZ)
        spectrum = np.fft.fft(seg)
        positive = 2 * (f > 0)
        t = (start + np.arange(seg.size)) / rd.RF_RATE_HZ

        def analytic(lo, hi, edge):
            return np.fft.ifft(spectrum * rd.raised_cosine_band(f, lo, hi, edge) * positive)

        def audio_phase(name):
            # The subcarrier's phase less its nominal ramp is an audio-band
            # signal; low-passing it removes the fast phase noise that EFM
            # and the disc put on the band.
            fa = std.subcarriers_hz[name]
            z = analytic(fa - SUBCARRIER_HALF_BAND_HZ, fa + SUBCARRIER_HALF_BAND_HZ, AM_EDGE_HZ)
            ramp = 2 * np.pi * fa * t
            beta = np.unwrap(np.angle(z * np.exp(-1j * ramp)))
            smooth = np.real(np.fft.ifft(np.fft.fft(beta) * rd.raised_cosine_band(
                f, 0.0, PHASE_LOW_PASS_HZ, PHASE_LOW_PASS_HZ / 2)))
            return ramp + smooth, z

        carrier = analytic(*std.am_carrier_band_hz, vm.RF_EDGE_HZ)
        env2 = np.abs(carrier) ** 2
        (th1, z1), (th2, _) = audio_phase("I"), audio_phase("II")
        # Second-harmonic products 2f_c − f_a: their phase is 2φ_c − θ_a,
        # with φ_c the carrier's own phase, so the FM spread collapses.
        harmonic = analytic(*std.harmonic_band_hz, vm.RF_EDGE_HZ)
        phi2 = 2 * np.angle(carrier)
        u = np.exp(-1j * (th1 - th2))
        lo, hi = (pad if start else 0), (seg.size - pad if stop < x.size else seg.size)
        coherent += np.sum(env2[lo:hi] * u[lo:hi])
        for name, th in (("I", th1), ("II", th2)):
            ref = np.exp(-1j * (phi2 - th))
            products[name] += np.sum(harmonic[lo:hi] * ref[lo:hi])
            # The same with the subcarrier's phase reversed: no product, the floor.
            floors[name] += np.sum(harmonic[lo:hi] * np.exp(-1j * (phi2 + th))[lo:hi])
        amplitude_sum += np.sum(np.abs(carrier[lo:hi]))
        power += np.sum(env2[lo:hi])
        count += hi - lo
        y = np.real(np.fft.ifft(spectrum * rd.raised_cosine_band(f, *EFM_BASEBAND_HZ, AM_EDGE_HZ)))
        efm_power += np.sum(y[lo:hi] ** 2)
        peak_y.append(np.abs(y[lo:hi:4]))
        peak_env.append(env2[lo:hi:4])
        sub_power += np.sum(np.abs(z1[lo:hi]) ** 2) / 2
        if stop == x.size:
            break
        start = stop - 2 * pad
    ratio = abs(coherent / count) / (power / count)  # (a²/2)/(1 − a² − σ_E²)
    # σ_E² on D4 from the read EFM against subcarrier I, both near the
    # carrier's low end where the readout is nearly flat: σ_E² ≈ a²·P_E/P_I.
    efm_re_sub = efm_power / sub_power if std.efm_with_audio else 0.0
    a_a = math.sqrt(2 * ratio)
    for _ in range(5):
        a_a = math.sqrt(2 * ratio * (1 - a_a ** 2 * (1 + efm_re_sub)))
    out = {"am_a_A": a_a, "am_d4_level_db": d4_level_db(a_a),
           "am_sigma_E": a_a * math.sqrt(efm_re_sub)}
    mean_amplitude = amplitude_sum / count
    for name in products:
        out[f"harmonic_2fc_minus_{name}_db"] = 20 * math.log10(
            abs(products[name] / count) / mean_amplitude)
        out[f"harmonic_floor_{name}_db"] = 20 * math.log10(abs(floors[name] / count) / mean_amplitude)
    y_all, e_all = np.concatenate(peak_y), np.concatenate(peak_env)
    top = y_all >= np.quantile(y_all, 1 - EFM_PEAK_FRACTION)
    out["carrier_on_efm_peaks_db"] = 10 * math.log10(float(e_all[top].mean() / e_all.mean()))
    return out


def measure(x: np.ndarray, std: LevelsStandard = NTSC) -> dict:
    a_c, lines, slope, noise = carrier_amplitude(x, std)
    carrier_power = a_c * a_c / 2
    f, p = signal.welch(x - x.mean(), rd.RF_RATE_HZ, nperseg=SEGMENT)
    df = f[1] - f[0]

    def density(lo, hi):
        sel = (f >= lo) & (f < hi)
        return float(p[sel].mean())

    def power(lo, hi):
        sel = (f >= lo) & (f < hi)
        return float(p[sel].sum() * df)

    gap = density(*std.gap_hz)
    out = {"carrier_amplitude": a_c, "lines": lines, "envelope_slope": slope,
           "video_snr_db": (20 * math.log10(std.signal / math.sqrt(float(np.mean(noise))))
                            if noise else None),
           "blank_lines": len(noise),
           "background_db": 10 * math.log10(gap * RBW_HZ / carrier_power),
           "efm_db": 10 * math.log10(density(*EFM_BAND_HZ) * RBW_HZ / carrier_power)}
    for name, fa in std.subcarriers_hz.items():
        total = power(fa - PEAK_DEVIATION_HZ, fa + PEAK_DEVIATION_HZ)
        net = total - gap * 2 * PEAK_DEVIATION_HZ
        out[f"subcarrier_{name}_db"] = 10 * math.log10(net / carrier_power)
    products = {}
    for name, fp in std.products.items():
        line = power(fp - LINE_HALF_HZ, fp + LINE_HALF_HZ)
        flank = 0.5 * (density(fp - FLANK_HZ[1], fp - FLANK_HZ[0])
                       + density(fp + FLANK_HZ[0], fp + FLANK_HZ[1]))
        floor = flank * 2 * LINE_HALF_HZ
        excess = line - floor
        # A line is taken as present when it is at least 3 dB above its
        # background over the same 10 kHz.
        if excess > floor:
            products[name] = {"db": 10 * math.log10(excess / carrier_power), "bound": False}
        else:
            products[name] = {"db": 10 * math.log10(floor / carrier_power), "bound": True}
    out["products"] = products
    out.update(recorded_levels(x, std))
    return out


def slope_cell(r: dict) -> str:
    e = r["envelope_slope"]
    if e["db_per_mhz"] is None:
        return "—"
    return f"{e['db_per_mhz']:+.2f} dB/MHz ({e['span_mhz'][0]:.2f}–{e['span_mhz'][1]:.2f} MHz)"


def table(results: dict, std: LevelsStandard = NTSC) -> list:
    labels = list(results)
    pal = std is PAL
    gap = f"{std.gap_hz[0] / 1e6:g}–{std.gap_hz[1] / 1e6:g} MHz"
    rows = [("Carrier envelope at blanking (codes)",
             lambda r: f"{r['carrier_amplitude']:.0f} ({r['lines']} lines)"),
            ("Carrier envelope slope, " + ("6.76–7.9 MHz" if pal else "7.6–9.3 MHz"), slope_cell),
            ("Video SNR, " + ("lines 8–15 and 320–327, unweighted 5.5 MHz" if pal
                              else "lines 11–15, unweighted 4.2 MHz"),
             lambda r: (f"{r['video_snr_db']:.1f} dB ({r['blank_lines']} lines)"
                        if r["video_snr_db"] is not None else "—")),
            ("Recorded subcarrier level from the carrier's AM (D4)",
             lambda r: f"a_A {r['am_a_A']:.4f}, {r['am_d4_level_db']:+.2f} dB"),
            ("2f_c − f_I, 2f_c − f_II re carrier (floor)",
             lambda r: f"{r['harmonic_2fc_minus_I_db']:+.1f}, {r['harmonic_2fc_minus_II_db']:+.1f} dB "
                       f"({r['harmonic_floor_I_db']:+.1f}, {r['harmonic_floor_II_db']:+.1f})"),
            ("Carrier on the top 0.1 % of EFM", lambda r: f"{r['carrier_on_efm_peaks_db']:+.2f} dB"),
            ("Subcarrier I re carrier", lambda r: f"{r['subcarrier_I_db']:+.2f} dB"),
            ("Subcarrier II re carrier", lambda r: f"{r['subcarrier_II_db']:+.2f} dB"),
            ("EFM, 400–500 kHz in 30 kHz, re carrier", lambda r: f"{r['efm_db']:+.2f} dB"),
            (f"Background {gap} in 30 kHz, re carrier",
             lambda r: f"{r['background_db']:+.2f} dB")]
    rows += [(f"Product {name} re carrier",
              lambda r, n=name: ("< " if r["products"][n]["bound"] else "")
              + f"{r['products'][n]['db']:+.1f} dB") for name in std.products]
    out = ["| Quantity | " + " | ".join(labels) + " |",
           "|---|" + "---|" * len(labels)]
    out += [f"| {title} | " + " | ".join(fn(results[k]) for k in labels) + " |"
            for title, fn in rows]
    return out


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("sources", nargs="+", help="<label>=<file.s16>")
    parser.add_argument("--standard", choices=sorted(STANDARDS), default="ntsc",
                        help="the RF's standard (default ntsc)")
    parser.add_argument("--json", type=Path)
    args = parser.parse_args(argv)
    std = STANDARDS[args.standard]
    results = {}
    for source in args.sources:
        label, _, path = source.partition("=")
        x = np.fromfile(path, dtype="<i2", count=std.max_samples).astype(np.float64)
        results[label] = measure(x, std)
    print("\n".join(table(results, std)))
    if args.json:
        args.json.write_text(json.dumps(results, indent=1))
    return 0


if __name__ == "__main__":
    sys.exit(main())
