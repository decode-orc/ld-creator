# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Reference IEC 60857 (NTSC) and IEC 60856 (PAL) video demodulator for ld-creator RF.

A decoder written from the standards alone, to test whether ld-creator's RF
carries the IEC 60857 or IEC 60856 video signal: if this decodes the RF to the truth
within the round-trip thresholds, the RF is right by the standard, and a
disagreement with ld-decode lies between the standard and ld-decode's
calibration. It shares no code with ld-creator or ld-decode.

Chain, per frame, in the frequency domain:

1. Analytic signal of the RF over the FM band (optionally divided by the
   S11 readout transfer, computed independently, for disc RF, and by the
   Domesday Duplicator's filter when the RF was captured through it).
2. Instantaneous frequency: the carrier's phase and amplitude fitted so
   that the RF they predict matches the analytic band. The prediction
   holds the FM image (the FM signal's spectrum below 0 Hz, folded back by
   the real RF) and, for disc RF, the pit train's harmonics (the S7 edge
   rule); the instantaneous frequency of z alone moves high chroma levels
   by up to ±1 % with the carrier's phase (HLD open-points plan Task 5.7).
3. Video in IRE (NTSC) or mV (PAL) from the §9.2.1-§9.2.3 carrier
   frequencies.
4. De-emphasis, the exact inverse of the §9.2.4 pre-emphasis.
5. Optionally, the playback equaliser that the group-delay pre-distortion
   presumes (IEC 60857 §9.1.7, IEC 60856 §9.1.6): a group delay of −t_d(f).
6. A zero-phase video low-pass, and resampling to the CVBS stored
   frames (4fsc, 0H-aligned).

    python3 -E -B scripts/reference_demod.py <rf.s16> <truth.cvbs> <out.cvbs>
        [--playback-equaliser] [--mtf <resolved project>]

The standard is the truth's, from its `.meta`. On PAL the resampling is
exact over two frames at a time (1 600 000 RF samples to 709 379 at 4fsc
per frame; the two counts are coprime), and the output's sample n is at
(n + ½)/4fsc after 0H of line 1 (CVBS spec, PAL preset).

The analogue audio (audio and EFM plan Task 5.3), from IEC 60857 §8 alone:

    python3 -E -B scripts/reference_demod.py audio <rf.s16> <resolved project> <out.wav>

1. Each subcarrier, 146.25 fH (channel I) and 178.75 fH (channel II, §8),
   mixed to 0 Hz with its exact phase (f/40 MHz = 81/1408 and 9/128), and
   band-limited to ±200 kHz (zero from ±330 kHz: the other subcarrier's
   nearest deviation is 361 kHz away).
2. Its instantaneous frequency from z and its exact derivative, at 1.6 MHz:
   the deviation, positive for a higher frequency (§8.2).
3. A zero-phase audio low-pass (flat to 21 kHz, zero from 24 kHz), 64 kHz.
4. The exact inverse of the §8.3 pre-emphasis, 1/(1 + jωt₁) with
   t₁ = 75 µs, and 100 % modulation as ±100 kHz (§8.1), so full scale is
   1.0 as in the WAV (A4, decision 1).
5. Band-limited resampling onto the WAV's own 48 kHz instants: sample m of
   the run's WAV is at (m − 8008·F/5)/48 000 Hz + (57/90)/4fsc from the
   run's 0H (CVBS spec, "Audio–Video Synchronisation").

On PAL (IEC 60856 §8): channel I at 43.75 fH and channel II at 68.25 fH,
35/2048 and 273/10 240 of the RF rate; the subcarriers are 382.8 kHz apart,
so the band is ±170 kHz, zero from ±240 kHz (the other subcarrier's peak
deviation of 150 kHz, §8.1, is 232.8 kHz away); WAV sample m is at
(m − 1920·F)/48 000 Hz + (½)/4fsc from the run's 0H. The standard is the
resolved project's `video_standard`.

The output is a 32-bit float stereo WAV whose sample m is the truth WAV's
sample m (silent before the run), so the two compare sample for sample.
"""

from __future__ import annotations

import argparse
import math
import re
import shutil
import sys
from dataclasses import dataclass
from fractions import Fraction
from pathlib import Path

import numpy as np

import fit_ddd_filter as ddd
import rf_analysis as ra

RF_RATE_HZ = 40e6
FSC_HZ = 315e6 / 88
OUT_RATE_HZ = 4 * FSC_HZ                    # 63/176 of the RF rate
FRAME_PERIOD_S = 1001 / 30000
FRAME_SAMPLES = 525 * 910
ORIGIN_S = (57 / 90) / OUT_RATE_HZ          # 0H to stored sample 0

# IEC 60857 §9.2.1-§9.2.3: blanking 8.1 MHz; sync tip (−40 IRE) to white
# (100 IRE) spans 1.7 MHz.
BLANKING_HZ = 8.1e6
HZ_PER_IRE = 1.7e6 / 140
# §9.2.4 pre-emphasis (1 + jωt1)/(1 + jωt2).
T1_S, T2_S = 320e-9, 120e-9
# §9.1.7 pre-distortion t_d(f) (MHz, ns), relative to 0.5 MHz.
PREDISTORTION = ((0.0, 0.0), (0.5, 0.0), (2.0, -15.0), (3.0, -45.0),
                 (3.58, -80.0), (4.0, -135.0), (4.2, -200.0))

# Declared filters: the FM band passed to the demodulator, and the video
# low-pass. Raised-cosine edges; both flat over the band the metrics use.
RF_BAND_HZ = (1.5e6, 18.5e6)
RF_EDGE_HZ = 1.0e6
VIDEO_PASS_HZ, VIDEO_STOP_HZ = 4.6e6, 6.0e6
# The inverse readout transfer is applied where H is at least this. On the
# 55 mm ideal disc, whose RF is the linear H to 0.1 % down to H = 0.005
# (HLD open-points plan Task 5.2), the chroma readings move by up to 1.2 %
# with a floor below 0.02 and hold within 0.15 % from 0.02 to 0.05.
MIN_TRANSFER = 0.02
# The fit of θ and a (demodulate):
# - FIT_BAND_HZ: the band the prediction is fitted over. It holds the
#   carrier and both first chroma sidebands of either standard at every
#   level (PAL 2.3–12.4 MHz, NTSC 4.0–12.9 MHz), and stops below the
#   carrier's third harmonic and a capture's anti-alias edge (the DdD's
#   is −3 dB at about 13.8 MHz). ReadoutInverse undoes the DdD's filter
#   over it;
# - FIT_PASSES: Gauss-Newton passes. On synthetic FM the chroma gain is
#   within 0.01 % of the truth after 6 (the residual falls about fourfold a
#   pass); on ld-creator's RF the step settles by the fourth, at the level
#   of what the prediction leaves out (quantisation, video above the video
#   band);
# - PIT_HARMONICS: the pit train's harmonics predicted. The 7th's in-band
#   part needs the 9th Bessel order, below 10⁻⁵;
# - OVERSAMPLE: e^{j5θ} reaches 62 MHz at PAL's highest carrier, inside
#   ±80 MHz;
# - AMPLITUDE_BAND_HZ: a(t) is smooth below this, clear of |z|'s ripple at
#   the chroma subcarrier;
# - PRECONDITION_FLOOR: the least sideband weight a phase step is divided
#   by;
# - FADE_LEVELS: where the carrier is taken as absent (below the first, as
#   a share of its level) and present (above the second).
FIT_BAND_HZ = (1.5e6, 14.0e6)
FIT_PASSES = 6
PIT_HARMONICS = (3, 5)
OVERSAMPLE = 4
AMPLITUDE_BAND_HZ = (1.0e6, 2.0e6)
PRECONDITION_FLOOR = 0.5
FADE_LEVELS = (0.05, 0.2)

PAD_S = 100e-6


@dataclass(frozen=True)
class Standard:
    """One standard's values, each from its IEC document.

    The video level is in the CVBS unit: IRE for NTSC, mV for PAL. A frame
    of `frame_samples` output samples is decoded from RF in blocks of
    `block` = (RF samples, output samples) with the exact ratio of the two
    rates.
    """
    name: str
    out_rate_hz: float
    frame_period_s: float
    frame_samples: int
    origin_s: float
    blanking_hz: float
    hz_per_unit: float
    t1_s: float
    t2_s: float
    predistortion: tuple
    rf_band_hz: tuple
    video_pass_hz: float
    video_stop_hz: float
    block: tuple
    blanking_code: int
    codes_per_unit: float
    subcarriers: tuple  # (name, numerator, denominator) of the RF rate
    subcarrier_pass_hz: float
    subcarrier_stop_hz: float
    audio_per_frame: Fraction


NTSC = Standard(
    name="NTSC", out_rate_hz=OUT_RATE_HZ, frame_period_s=FRAME_PERIOD_S,
    frame_samples=FRAME_SAMPLES, origin_s=ORIGIN_S, blanking_hz=BLANKING_HZ,
    hz_per_unit=HZ_PER_IRE, t1_s=T1_S, t2_s=T2_S, predistortion=PREDISTORTION,
    rf_band_hz=RF_BAND_HZ, video_pass_hz=VIDEO_PASS_HZ, video_stop_hz=VIDEO_STOP_HZ,
    block=(176, 63),  # 40 MHz : 4fsc = 176 : 63
    # CVBS NTSC preset: blanking 240, 5.6 codes per IRE (white 800).
    blanking_code=240, codes_per_unit=5.6,
    # §8: channel I at 146.25 fH, channel II at 178.75 fH; as fractions of the
    # 40 MHz RF rate, 146.25·4.5 MHz/(286·40 MHz) = 81/1408 and 9/128 exactly.
    subcarriers=(("I", 81, 1408), ("II", 9, 128)),
    subcarrier_pass_hz=200e3, subcarrier_stop_hz=330e3,
    audio_per_frame=Fraction(8008, 5),
)

_PAL_OUT_RATE_HZ = 17_734_475.0  # 4fsc, fsc = (1135/4 + 1/625)·15 625 Hz

PAL = Standard(
    name="PAL", out_rate_hz=_PAL_OUT_RATE_HZ, frame_period_s=1 / 25,
    frame_samples=709_379,
    origin_s=0.5 / _PAL_OUT_RATE_HZ,  # CVBS spec, PAL preset: 0H midway between samples
    # IEC 60856 §9.2.2–§9.2.3: blanking 7.1 MHz; 800 kHz from blanking to
    # white (700 mV).
    blanking_hz=7.1e6, hz_per_unit=800e3 / 700,
    t1_s=400e-9, t2_s=100e-9,  # §9.2.4, Figure 12
    # §9.1.6 pre-distortion t_d(f) (MHz, ns), relative to 0.5 MHz.
    predistortion=((0.0, 0.0), (0.5, 0.0), (2.0, -10.0), (3.0, -35.0), (4.0, -85.0),
                   (4.43, -135.0), (4.8, -200.0)),
    # The FM band: as NTSC's from below; above, clear of the third harmonic
    # of the 6.757 MHz sync tip (20.3 MHz).
    rf_band_hz=(1.5e6, 16.0e6),
    # Flat over line 20's 5.8 MHz packet (Figure 8), zero below 4fsc/2.
    video_pass_hz=6.0e6, video_stop_hz=7.5e6,
    block=(1_600_000, 709_379),  # one frame of each: coprime
    # CVBS PAL preset: blanking 256, white 844 (588 codes for 700 mV).
    blanking_code=256, codes_per_unit=588 / 700,
    # §8: channel I at 43.75 fH, channel II at 68.25 fH: 683 593.75 Hz and
    # 1 066 406.25 Hz, 35/2048 and 273/10 240 of 40 MHz exactly.
    subcarriers=(("I", 35, 2048), ("II", 273, 10_240)),
    subcarrier_pass_hz=170e3, subcarrier_stop_hz=240e3,
    audio_per_frame=Fraction(1920),
)

STANDARDS = {s.name: s for s in (NTSC, PAL)}


def raised_cosine_band(f, low, high, edge):
    """1 in [low, high], falling to 0 over `edge` outside it."""
    a = np.abs(f)
    g = np.ones_like(a)
    lo = a < low
    g[lo] = 0.5 * (1 + np.cos(np.pi * np.clip((low - a[lo]) / edge, 0, 1)))
    hi = a > high
    g[hi] = 0.5 * (1 + np.cos(np.pi * np.clip((a[hi] - high) / edge, 0, 1)))
    return g


def video_lowpass(f, std: Standard = NTSC):
    a = np.abs(f)
    x = np.clip((a - std.video_pass_hz) / (std.video_stop_hz - std.video_pass_hz), 0, 1)
    return 0.5 * (1 + np.cos(np.pi * x))


def de_emphasis(f, std: Standard = NTSC):
    w = 2j * np.pi * f
    return (1 + w * std.t2_s) / (1 + w * std.t1_s)


def playback_equaliser(f, std: Standard = NTSC):
    """Group delay −t_d(f): the player response the pre-distortion is for.

    t_d is interpolated linearly between the table points and held beyond
    the last (NTSC 4.2 MHz, PAL 4.8 MHz); the phase is −2π∫τ df, odd in f.
    """
    fm = np.array([p[0] for p in std.predistortion]) * 1e6
    td = np.array([p[1] for p in std.predistortion]) * 1e-9
    grid = np.linspace(0, max(np.abs(f).max(), fm[-1]), 20001)
    tau = -np.interp(grid, fm, td)
    phase = -2 * np.pi * np.concatenate(
        [[0.0], np.cumsum(0.5 * (tau[1:] + tau[:-1]) * np.diff(grid))])
    return np.exp(1j * np.sign(f) * np.interp(np.abs(f), grid, phase))


class ReadoutInverse:
    """1/H(f/v) from the S11 linear readout (independent quadrature).

    For a capture through the Domesday Duplicator (`rf_capture.profile:
    domesday_duplicator`), also 1/C(f) of its anti-alias filter and
    amplifier, from the DdD's netlist fitted to its measured response
    (`fit_ddd_filter.py`, register S13.filter_fit). Left in, C(f) falls
    from 0.87 at the NTSC VIRS carrier to 0.69 at its upper chroma
    sideband at 55 mm, and the chroma reads 10-15 % low (HLD open-points
    plan Task 5.2).
    """

    def __init__(self, project_text: str, std: Standard = NTSC):
        self.frame_period_s = std.frame_period_s
        def key(name):
            m = re.search(rf"^\s+{name}: (\S+)$", project_text, re.M)
            return m.group(1).strip('"') if m else None

        self.format = key("format")
        self.radius_m = float(key("start_radius_mm")) * 1e-3
        self.pitch_m = float(key("track_pitch_um")) * 1e-6
        self.na = float(key("numerical_aperture"))
        self.rim = float(key("rim_intensity"))
        velocity = key("linear_velocity_m_s")
        self.velocity = float(velocity) if velocity else None
        self.nu = np.linspace(0, 2, 4001)
        self.h = np.array([ra.readout_transfer(n, self.rim) for n in self.nu])
        capture = re.search(r"^rf_capture:\n(?:  .*\n)*?  profile: (\S+)$", project_text, re.M)
        self.capture = bool(capture) and capture.group(1) == "domesday_duplicator"

    def speed(self, t: float) -> float:
        if self.format == "clv":
            return self.velocity
        r = self.radius_m + self.pitch_m * t / self.frame_period_s
        return 2 * math.pi * r / self.frame_period_s

    def gain(self, f, t: float):
        nu = np.abs(f) / self.speed(t) * ra.READOUT_WAVELENGTH_M / self.na
        h = np.interp(nu, self.nu, self.h, right=0.0)
        g = np.zeros(h.shape, dtype=complex)
        ok = h >= MIN_TRANSFER
        g[ok] = 1.0 / h[ok]
        if self.capture:
            ok &= np.asarray(f) != 0  # the capture is AC-coupled
            g[ok] /= capture_response_undone(np.asarray(f)[ok])
        return g


def capture_response_undone(f):
    """The DdD's C(f) as the inverse divides by it: over the fit band, and
    held at its value at the band's top above it.

    Above 14 MHz C is the filter's stopband (0.16 at 16 MHz, 0.03 at
    18 MHz). At 145 mm, where H passes the whole RF band, dividing by it
    there raises the stopband's noise up to 87 times, and the decoded lines
    click (HLD open-points plan Task 5.2).
    """
    top = FIT_BAND_HZ[1]
    return ddd.response(np.clip(np.asarray(f, dtype=float), -top, top))


def _instantaneous_frequency(z_spec, f):
    z = np.fft.ifft(z_spec)
    dz = np.fft.ifft(2j * np.pi * f * z_spec)
    inst = np.imag(np.conj(z) * dz) / (2 * np.pi * np.maximum(np.abs(z) ** 2, 1e-300))
    return z, inst


def _chebyshev(c, m):
    """cos(mθ) from c = cos θ: T_m(c), by T_{k+1} = 2c·T_k − T_{k−1}."""
    previous, current = np.ones_like(c), c
    for _ in range(m - 1):
        previous, current = current, 2 * c * current - previous
    return current


def predicted_rf_spectrum(mean_hz, phase_spec, amplitude_spec, n, rate_hz, pit_train):
    """rfft (bins 0 … n/2) of the real RF that θ and a predict.

    θ(t) = 2π·mean_hz·t + the deviation whose rfft is `phase_spec`; a(t) has
    rfft `amplitude_spec`; both are length-n signals (nothing at n/2). The
    RF is a·cos θ from the carrier, or, from a pit train sign(cos θ) (S7:
    edges at θ = (k + ½)π), a·Σ c_m cos mθ over PIT_HARMONICS with
    c_m = (−1)^((m−1)/2)/m, its harmonics relative to the fundamental.
    cos mθ lies near m·f_c, so it is formed F = OVERSAMPLE times finer and
    only the bins below n/2 kept.

    The F·n samples are formed as F phases of n, sample F·i + r in phase r,
    so no array is longer than the frame: with w_r(k) = e^{2πi·k·r/(F·n)},
    phase r of the band-limited interpolation of X is irfft_n(X·w_r), and
    the length-F·n DFT at bin k < n/2 is Σ_r conj(w_r(k))·rfft_n(phase r)(k).
    """
    factor = OVERSAMPLE if pit_train else 1
    k = np.arange(n // 2 + 1)
    below = (n + 1) // 2  # the bins below n/2
    phase = np.zeros(k.size, dtype=complex)
    phase[:below] = phase_spec[:below]
    amplitude = np.zeros(k.size, dtype=complex)
    amplitude[:below] = amplitude_spec[:below]
    ramp = (2 * np.pi * mean_hz / rate_hz) * np.arange(n)
    spec = np.zeros(k.size, dtype=complex)
    for r in range(factor):
        shift = np.exp(2j * np.pi * k * r / (factor * n))
        theta = ramp + (2 * np.pi * mean_hz / rate_hz * r / factor) + np.fft.irfft(
            phase * shift, n)
        c = np.cos(theta)
        w = c.copy()
        if pit_train:
            for m in PIT_HARMONICS:
                w += (-1) ** ((m - 1) // 2) / m * _chebyshev(c, m)
        spec += np.fft.rfft(np.fft.irfft(amplitude * shift, n) * w) * np.conj(shift)
    return spec / factor


def demodulate(x, rate_hz, mtf_gain=None, std: Standard = NTSC, pit_train: bool = False):
    """Video in IRE or mV (before de-emphasis) from RF samples.

    The instantaneous frequency of the analytic band alone is biased at high
    chroma levels by two terms of the real RF: the mirror of the FM
    signal's sidebands below 0 Hz (on PAL at 100 % chroma the second lower
    sideband is near −1.4 MHz), and, from a disc, the pit train's harmonics
    (the third's lower sidebands fall at 13–15 MHz on PAL). Each moves a
    3 µs chroma measurement by up to ±1 % with the carrier's phase. So the
    phase θ and amplitude a are fitted, by Gauss-Newton, to make the RF
    they predict (`predicted_rf_spectrum`, both terms included) match the
    analytic band over FIT_BAND_HZ:

    1. θ from the band's instantaneous frequency, limited to the video band
       and integrated exactly; a from |z| below AMPLITUDE_BAND_HZ.
    2. Each pass: the residual r between the analytic band and the
       prediction's; the phase step Im(r·e^{−jθ})/a in the video band
       (faded out where there is no carrier),
       divided by the share of its two sidebands (f_c ± f) inside the fit
       band; the amplitude step Re(r·e^{−jθ}).
    3. The frequency is the fitted θ's derivative.

    `pit_train` says the RF was read from pits, with `mtf_gain(f)` the
    inverse readout where the readout passes, called at the frequencies
    0 … rate/2. Both terms follow from the IEC FM and
    the S7 edge rule; nothing of ld-creator's code is used.

    θ, a and the video are real, and every filter on them is even in f, so
    they are held as rfft half-spectra; the analytic band is held at its
    positive frequencies, bins 1 … `top` − 1.
    """
    n = x.size
    f = np.fft.rfftfreq(n, 1 / rate_hz)
    top = (n + 1) // 2  # the positive frequencies are bins 1 … top − 1
    band = raised_cosine_band(f, *std.rf_band_hz, RF_EDGE_HZ)
    if mtf_gain is not None:
        gain = mtf_gain(f)
        band_read = band * (np.abs(gain) > 0)
        band = band * gain
    else:
        band_read = band
    pos = np.zeros(f.size, dtype=bool)
    pos[1:top] = True
    measured = np.fft.rfft(x - x.mean()) * band * pos * 2
    analytic = np.zeros(n, dtype=complex)
    analytic[:top] = measured[:top]
    f_full = np.fft.fftfreq(n, 1 / rate_hz)
    z, inst = _instantaneous_frequency(analytic, f_full)
    video_band = video_lowpass(f, std)
    amplitude_band = raised_cosine_lowpass(f, *AMPLITUDE_BAND_HZ)
    fit = raised_cosine_band(f, *FIT_BAND_HZ, RF_EDGE_HZ) * band_read * pos
    # Step 1. Where there is no carrier (the record's padding beyond the RF,
    # a dropout) the frequency is 0/0; it is faded to the mean carrier there
    # before the low-pass spreads it. The fade is a
    # smoothstep from 5 % to 20 % of the carrier's level, exactly 1 above:
    # a fade below 1 at the level removes a share of the deviation, and
    # where the level follows the frequency (the inverse readout's gain)
    # that share drifts θ off the carrier by cycles a frame.
    amplitude_spec = np.fft.rfft(np.abs(z)) * amplitude_band
    level = np.fft.irfft(amplitude_spec, n)
    carrier_level = np.median(level[level > 0.5 * level.max()])
    floor = (0.1 * carrier_level) ** 2
    ramp_up = np.clip((level / carrier_level - FADE_LEVELS[0])
                      / (FADE_LEVELS[1] - FADE_LEVELS[0]), 0.0, 1.0)
    present = ramp_up ** 2 * (3 - 2 * ramp_up)
    mean_hz = np.sum(inst * present) / np.sum(present)
    inst = np.fft.irfft(np.fft.rfft(mean_hz + (inst - mean_hz) * present) * video_band, n)
    phase_spec = np.fft.rfft(inst - mean_hz)
    phase_spec[1:] /= 1j * f[1:]
    phase_spec[0] = 0
    ramp = 2 * np.pi * mean_hz / rate_hz * np.arange(n)
    theta = ramp + np.fft.irfft(phase_spec, n)
    phase_spec[0] = np.angle(np.sum(z * np.exp(-1j * theta))) * n
    # Step 2. The phase step fades out where there is no carrier:
    # Im(r·e^{−jθ})·a/(a² + ε²). A phase error at frequency f_e moves the RF
    # at f_c ± f_e, so the step is divided by the mean weight of the two (at
    # least PRECONDITION_FLOOR, so no step more than doubles).
    weight = fit[pos] ** 2
    share = 0.5 * (np.interp(mean_hz + f, f[pos], weight, left=0, right=0)
                   + np.interp(mean_hz - f, f[pos], weight, left=0, right=0))
    phase_gain = video_band / np.maximum(share, PRECONDITION_FLOOR)
    residual = np.zeros(n, dtype=complex)
    for _ in range(FIT_PASSES):
        unit = np.exp(1j * (ramp + np.fft.irfft(phase_spec, n)))
        predicted = predicted_rf_spectrum(mean_hz, phase_spec, amplitude_spec, n, rate_hz,
                                          pit_train) * band_read * 2
        residual[1:top] = (measured[1:top] - predicted[1:top]) * fit[1:top]
        q = np.fft.ifft(residual) * np.conj(unit)
        amplitude = np.fft.irfft(amplitude_spec, n)
        phase_spec = phase_spec + np.fft.rfft(
            np.imag(q) * amplitude / (amplitude ** 2 + floor)) * phase_gain
        amplitude_spec = amplitude_spec + np.fft.rfft(np.real(q)) * amplitude_band
    # Step 3.
    inst = mean_hz + np.fft.irfft(1j * f * phase_spec, n)
    return (inst - std.blanking_hz) / std.hz_per_unit


def video_filter(f, equalise: bool, std: Standard = NTSC):
    g = de_emphasis(f, std) * video_lowpass(f, std)
    if equalise:
        g = g * playback_equaliser(f, std)
    return g


def decode_frame(rf, frame: int, equalise: bool, readout: ReadoutInverse | None,
                 std: Standard = NTSC):
    """One stored frame (NTSC 477 750 samples of IRE, PAL 709 379 of mV)."""
    n_unit, m_unit = std.block
    pad_out = int(round(PAD_S * std.out_rate_hz))
    start_s = frame * std.frame_period_s + std.origin_s - pad_out / std.out_rate_hz
    n0 = math.floor(start_s * RF_RATE_HZ)
    delta = start_s - n0 / RF_RATE_HZ
    blocks = math.ceil((std.frame_samples + 2 * pad_out) * n_unit / m_unit / n_unit)
    blocks += blocks % 2
    n = n_unit * blocks
    m = m_unit * blocks
    x = np.zeros(n)
    lo, hi = max(n0, 0), min(n0 + n, rf.size)
    if hi > lo:
        x[lo - n0:hi - n0] = rf[lo:hi]
    t_mid = (frame + 0.5) * std.frame_period_s
    gain = (lambda f: readout.gain(f, t_mid)) if readout else None
    video = demodulate(x, RF_RATE_HZ, gain, std, pit_train=readout is not None)
    f = np.fft.rfftfreq(n, 1 / RF_RATE_HZ)
    v = np.fft.rfft(video) * video_filter(f, equalise, std) * np.exp(2j * np.pi * f * delta)
    out = np.zeros(m // 2 + 1, dtype=complex)
    half = m // 2
    out[:half] = v[:half]
    samples = np.fft.irfft(out, m) * m / n
    return samples[pad_out:pad_out + std.frame_samples]


def write_cvbs_s16(frames, path: Path, std: Standard = NTSC):
    """CVBS_S16_4FSC: int16 = (code − blanking)·32, codes clamped to 4-1019.

    NTSC: code = 240 + 5.6·IRE; PAL: code = 256 + 0.84·mV.
    """
    with path.open("wb") as out:
        for level in frames:
            code = np.clip(np.round(std.blanking_code + std.codes_per_unit * level), 4, 1019)
            out.write(((code - std.blanking_code) * 32).astype("<i2").tobytes())


# --- Analogue audio (IEC 60857 §8) --------------------------------------------

SUBCARRIERS = NTSC.subcarriers
AUDIO_FULL_SCALE_HZ = 100e3  # §8.1 of both: 100 % modulation is ±100 kHz
AUDIO_T1_S = 75e-6  # §8.3 Figure 5 of both (A3 note)
AUDIO_RATE_HZ = 48_000  # the WAV's rate (CVBS spec, audio data)
FIRST_DECIMATION = 25  # 1.6 MHz
SECOND_DECIMATION = 25  # 64 kHz = 4/3 of 48 kHz
# Zero from 24 kHz, so the resampling to 48 kHz truncates nothing and rings
# nowhere; flat over the 20 kHz audio band.
AUDIO_PASS_HZ, AUDIO_STOP_HZ = 21e3, 24e3
# Block and overlap are whole numbers of 64 kHz samples (625 RF samples), so
# every block's output falls on one grid, k/64 kHz from the run's start.
AUDIO_CHUNK = 625 * 13_440  # RF samples per block (0.21 s)
AUDIO_OVERLAP = 625 * 105  # each side (1.6 ms); every filter settles in < 0.2 ms


def raised_cosine_lowpass(f, pass_hz, stop_hz):
    x = np.clip((np.abs(f) - pass_hz) / (stop_hz - pass_hz), 0.0, 1.0)
    return 0.5 * (1.0 + np.cos(np.pi * x))


def subcarrier_deviation(rf, numerator: int, denominator: int,
                         std: Standard = NTSC) -> np.ndarray:
    """The subcarrier's deviation in Hz at 64 kHz; sample k at k/64 kHz."""
    step = AUDIO_CHUNK - 2 * AUDIO_OVERLAP
    out = []
    n_all = np.arange(AUDIO_CHUNK, dtype=np.int64)
    f = np.fft.fftfreq(AUDIO_CHUNK, 1 / RF_RATE_HZ)
    band = raised_cosine_lowpass(f, std.subcarrier_pass_hz, std.subcarrier_stop_hz)
    mid_rate = RF_RATE_HZ / FIRST_DECIMATION
    m = AUDIO_CHUNK // FIRST_DECIMATION
    f_mid = np.fft.rfftfreq(m, 1 / mid_rate)
    audio_band = raised_cosine_lowpass(f_mid, AUDIO_PASS_HZ, AUDIO_STOP_HZ)
    keep = AUDIO_OVERLAP // (FIRST_DECIMATION * SECOND_DECIMATION)
    for first in range(0, rf.size, step):
        start = first - AUDIO_OVERLAP
        x = np.zeros(AUDIO_CHUNK)
        lo, hi = max(start, 0), min(start + AUDIO_CHUNK, rf.size)
        x[lo - start:hi - start] = rf[lo:hi]
        cycles = ((start + n_all) * numerator) % denominator  # exact carrier phase
        z_spec = np.fft.fft(x * np.exp(-2j * np.pi * cycles / denominator)) * band
        z = np.fft.ifft(z_spec)[::FIRST_DECIMATION]
        dz = np.fft.ifft(2j * np.pi * f * z_spec)[::FIRST_DECIMATION]
        inst = np.imag(np.conj(z) * dz) / (2 * np.pi * np.maximum(np.abs(z) ** 2, 1e-300))
        smooth = np.fft.irfft(np.fft.rfft(inst) * audio_band, m)[::SECOND_DECIMATION]
        count = min(step, rf.size - first) // (FIRST_DECIMATION * SECOND_DECIMATION)
        out.append(smooth[keep:keep + count])
    return np.concatenate(out)


def demodulate_audio(rf, first_frame: int, std: Standard = NTSC):
    """Channels I and II as fractions of full scale on the run's WAV grid.

    Returns (m0, deviation_hz, audio): sample j of each is the WAV's sample
    m0 + j; `deviation_hz` is before de-emphasis (the A4 deviation), `audio`
    after it.
    """
    rate64 = RF_RATE_HZ / (FIRST_DECIMATION * SECOND_DECIMATION)
    # WAV m at (m + origin)/48 kHz.
    origin = -float(std.audio_per_frame * first_frame) + AUDIO_RATE_HZ * std.origin_s
    m0 = math.ceil(-origin)
    advance = (m0 + origin) / AUDIO_RATE_HZ
    devs, audio = [], []
    for _, numerator, denominator in std.subcarriers:
        d = subcarrier_deviation(rf, numerator, denominator, std)
        n = d.size - d.size % 4
        spectrum = np.fft.rfft(d[:n])
        f = np.fft.rfftfreq(n, 1 / rate64)
        spectrum = spectrum * np.exp(2j * np.pi * f * advance)
        out_n = 3 * n // 4
        f_out = f[:out_n // 2 + 1]
        # The same smooth edge again: the record's ends do not join, and a hard
        # cut at 24 kHz would ring from them across the record.
        kept = spectrum[:out_n // 2 + 1] * (out_n / n) * raised_cosine_lowpass(
            f_out, AUDIO_PASS_HZ, AUDIO_STOP_HZ)
        devs.append(np.fft.irfft(kept, out_n))
        audio.append(np.fft.irfft(kept / (1 + 2j * np.pi * f_out * AUDIO_T1_S), out_n)
                     / AUDIO_FULL_SCALE_HZ)
    return m0, np.stack(devs, axis=1), np.stack(audio, axis=1)


def resolved_first_frame_and_profile(text: str):
    frame = int(re.search(r"^input:\n(?:  .*\n)*?  first_frame: (\d+)$", text, re.M).group(1))
    profile = re.search(r"^rf_capture:\n(?:  .*\n)*?  profile: (\S+)$", text, re.M).group(1)
    return frame, profile


def resolved_standard(text: str) -> Standard:
    """The run's standard, from the resolved project's `video_standard`."""
    m = re.search(r"^\s+video_standard: \"?(\w+)\"?$", text, re.M)
    return STANDARDS[m.group(1)] if m else NTSC


def write_wav_float(path: Path, samples: np.ndarray, rate_hz: int = AUDIO_RATE_HZ):
    data = np.ascontiguousarray(samples, dtype="<f4").tobytes()
    channels = samples.shape[1]
    header = b"".join([
        b"RIFF", (36 + len(data)).to_bytes(4, "little"), b"WAVE", b"fmt ",
        (16).to_bytes(4, "little"), (3).to_bytes(2, "little"),
        channels.to_bytes(2, "little"), rate_hz.to_bytes(4, "little"),
        (rate_hz * 4 * channels).to_bytes(4, "little"), (4 * channels).to_bytes(2, "little"),
        (32).to_bytes(2, "little"), b"data", len(data).to_bytes(4, "little")])
    path.write_bytes(header + data)


def audio_main(argv) -> int:
    parser = argparse.ArgumentParser(description="Reference §8 audio demodulator")
    parser.add_argument("rf", type=Path)
    parser.add_argument("resolved", type=Path, help="the run's resolved project")
    parser.add_argument("output", type=Path)
    args = parser.parse_args(argv)
    text = args.resolved.read_text()
    first_frame, profile = resolved_first_frame_and_profile(text)
    rf = ra.read_rf_s16(args.rf, profile)
    m0, _, audio = demodulate_audio(rf, first_frame, resolved_standard(text))
    write_wav_float(args.output, np.concatenate([np.zeros((m0, 2)), audio]))
    print(f"{audio.shape[0]} samples from WAV sample {m0} → {args.output}")
    return 0


def main(argv=None) -> int:
    argv = sys.argv[1:] if argv is None else argv
    if argv and argv[0] == "audio":
        return audio_main(argv[1:])
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("rf", type=Path)
    parser.add_argument("truth", type=Path, help="the truth .cvbs (its .meta is copied)")
    parser.add_argument("output", type=Path)
    parser.add_argument("--playback-equaliser", action="store_true",
                        help="apply the player group delay §9.1.7 pre-distorts for")
    parser.add_argument("--mtf", type=Path,
                        help="resolved project: divide by its S11 readout transfer")
    args = parser.parse_args(argv)
    std = STANDARDS[ra.standard_of_cvbs(args.truth).name]
    rf = np.memmap(args.rf, dtype="<i2", mode="r")
    readout = ReadoutInverse(args.mtf.read_text(), std) if args.mtf else None
    frames = int(rf.size / RF_RATE_HZ / std.frame_period_s + 1e-9)
    write_cvbs_s16((decode_frame(rf, k, args.playback_equaliser, readout, std)
                    for k in range(frames)), args.output, std)
    meta = args.truth.with_suffix(".meta")
    shutil.copyfile(meta, args.output.with_suffix(".meta"))
    print(f"{frames} frames → {args.output}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
