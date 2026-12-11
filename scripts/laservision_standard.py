# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""The IEC 60857 (NTSC) and IEC 60856 (PAL) values and filters the analysis
scripts share.

These are the same definitions the reference demodulator
(`tools/reference_demod`, run through `reference_decoder.py`) is written
from: the carrier frequencies, the pre-emphasis and its inverse, the
group-delay pre-distortion and its playback equaliser, the declared FM band
and video low-pass, and the CVBS levels. Nothing here is taken from
ld-creator's code.
"""

from __future__ import annotations

from dataclasses import dataclass
from fractions import Fraction

import numpy as np

import fit_ddd_filter as ddd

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
# The band the reference demodulator fits the carrier over; the capture
# filter's inverse is held at its top above it.
FIT_BAND_HZ = (1.5e6, 14.0e6)

# The analogue audio (IEC 60857 and IEC 60856 §8).
AUDIO_FULL_SCALE_HZ = 100e3  # §8.1 of both: 100 % modulation is ±100 kHz
AUDIO_T1_S = 75e-6  # §8.3 Figure 5 of both (A3 note)
AUDIO_RATE_HZ = 48_000  # the WAV's rate (CVBS spec, audio data)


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


def raised_cosine_lowpass(f, pass_hz, stop_hz):
    x = np.clip((np.abs(f) - pass_hz) / (stop_hz - pass_hz), 0.0, 1.0)
    return 0.5 * (1.0 + np.cos(np.pi * x))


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


def video_filter(f, equalise: bool, std: Standard = NTSC):
    """De-emphasis times the video low-pass (and the playback equaliser)."""
    g = de_emphasis(f, std) * video_lowpass(f, std)
    if equalise:
        g = g * playback_equaliser(f, std)
    return g


def capture_response_undone(f):
    """The DdD's C(f) as an inverse readout divides by it: over the fit
    band, and held at its value at the band's top above it.

    Above 14 MHz C is the filter's stopband (0.16 at 16 MHz, 0.03 at
    18 MHz). At 145 mm, where H passes the whole RF band, dividing by it
    there raises the stopband's noise up to 87 times, and the decoded lines
    click (HLD open-points plan Task 5.2).
    """
    top = FIT_BAND_HZ[1]
    return ddd.response(np.clip(np.asarray(f, dtype=float), -top, top))
