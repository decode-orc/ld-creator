# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Reference IEC 60857 NTSC video demodulator for ld-creator RF.

A decoder written from the standard alone, to test whether ld-creator's RF
carries the IEC 60857 video signal: if this decodes the RF to the truth
within the round-trip thresholds, the RF is right by the standard, and a
disagreement with ld-decode lies between the standard and ld-decode's
calibration. It shares no code with ld-creator or ld-decode.

Chain, per frame, in the frequency domain:

1. Analytic signal of the RF over the FM band (optionally divided by the
   S11 readout transfer, computed independently, for disc RF).
2. Instantaneous frequency, from z and its exact derivative.
3. Video in IRE from the §9.2.1-§9.2.3 carrier frequencies.
4. De-emphasis, the exact inverse of the §9.2.4 pre-emphasis.
5. Optionally, the playback equaliser that §9.1.7's pre-distortion
   presumes: a group delay of −t_d(f).
6. A zero-phase video low-pass, and resampling to the CVBS stored
   frames (4fsc, 0H-aligned).

    python3 -E -B scripts/reference_demod.py <rf.s16> <truth.cvbs> <out.cvbs>
        [--playback-equaliser] [--mtf <resolved project>]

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

The output is a 32-bit float stereo WAV whose sample m is the truth WAV's
sample m (silent before the run), so the two compare sample for sample.
"""

from __future__ import annotations

import argparse
import math
import re
import shutil
import sys
from pathlib import Path

import numpy as np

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
# The inverse readout transfer is applied where H is at least this.
MIN_TRANSFER = 0.005

PAD_S = 100e-6


def raised_cosine_band(f, low, high, edge):
    """1 in [low, high], falling to 0 over `edge` outside it."""
    a = np.abs(f)
    g = np.ones_like(a)
    lo = a < low
    g[lo] = 0.5 * (1 + np.cos(np.pi * np.clip((low - a[lo]) / edge, 0, 1)))
    hi = a > high
    g[hi] = 0.5 * (1 + np.cos(np.pi * np.clip((a[hi] - high) / edge, 0, 1)))
    return g


def video_lowpass(f):
    a = np.abs(f)
    x = np.clip((a - VIDEO_PASS_HZ) / (VIDEO_STOP_HZ - VIDEO_PASS_HZ), 0, 1)
    return 0.5 * (1 + np.cos(np.pi * x))


def de_emphasis(f):
    w = 2j * np.pi * f
    return (1 + w * T2_S) / (1 + w * T1_S)


def playback_equaliser(f):
    """Group delay −t_d(f): the player response §9.1.7 pre-distorts for.

    t_d is interpolated linearly between the table points and held beyond
    4.2 MHz; the phase is −2π∫τ df, odd in f.
    """
    fm = np.array([p[0] for p in PREDISTORTION]) * 1e6
    td = np.array([p[1] for p in PREDISTORTION]) * 1e-9
    grid = np.linspace(0, max(np.abs(f).max(), fm[-1]), 20001)
    tau = -np.interp(grid, fm, td)
    phase = -2 * np.pi * np.concatenate(
        [[0.0], np.cumsum(0.5 * (tau[1:] + tau[:-1]) * np.diff(grid))])
    return np.exp(1j * np.sign(f) * np.interp(np.abs(f), grid, phase))


class ReadoutInverse:
    """1/H(f/v) from the S11 linear readout (independent quadrature)."""

    def __init__(self, project_text: str):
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

    def speed(self, t: float) -> float:
        if self.format == "clv":
            return self.velocity
        r = self.radius_m + self.pitch_m * t / FRAME_PERIOD_S
        return 2 * math.pi * r / FRAME_PERIOD_S

    def gain(self, f, t: float):
        nu = np.abs(f) / self.speed(t) * ra.READOUT_WAVELENGTH_M / self.na
        h = np.interp(nu, self.nu, self.h, right=0.0)
        g = np.zeros_like(h)
        ok = h >= MIN_TRANSFER
        g[ok] = 1.0 / h[ok]
        return g


def demodulate(x, rate_hz, mtf_gain=None):
    """Video in IRE (before de-emphasis) from RF samples."""
    n = x.size
    f = np.fft.fftfreq(n, 1 / rate_hz)
    spectrum = np.fft.fft(x - x.mean())
    band = raised_cosine_band(f, *RF_BAND_HZ, RF_EDGE_HZ) * (f > 0) * 2
    if mtf_gain is not None:
        band = band * mtf_gain(f)
    z_spec = spectrum * band
    z = np.fft.ifft(z_spec)
    dz = np.fft.ifft(2j * np.pi * f * z_spec)
    inst = np.imag(np.conj(z) * dz) / (2 * np.pi * np.maximum(np.abs(z) ** 2, 1e-300))
    return (inst - BLANKING_HZ) / HZ_PER_IRE


def video_filter(f, equalise: bool):
    g = de_emphasis(f) * video_lowpass(f)
    if equalise:
        g = g * playback_equaliser(f)
    return g


def decode_frame(rf, frame: int, equalise: bool, readout: ReadoutInverse | None):
    """One stored frame (477 750 samples of IRE)."""
    pad_out = int(round(PAD_S * OUT_RATE_HZ))
    start_s = frame * FRAME_PERIOD_S + ORIGIN_S - pad_out / OUT_RATE_HZ
    n0 = math.floor(start_s * RF_RATE_HZ)
    delta = start_s - n0 / RF_RATE_HZ
    blocks = math.ceil((FRAME_SAMPLES + 2 * pad_out) * 176 / 63 / 176)
    blocks += blocks % 2
    n = 176 * blocks
    m = 63 * blocks
    x = np.zeros(n)
    lo, hi = max(n0, 0), min(n0 + n, rf.size)
    if hi > lo:
        x[lo - n0:hi - n0] = rf[lo:hi]
    t_mid = (frame + 0.5) * FRAME_PERIOD_S
    gain = (lambda f: readout.gain(f, t_mid)) if readout else None
    video = demodulate(x, RF_RATE_HZ, gain)
    f = np.fft.fftfreq(n, 1 / RF_RATE_HZ)
    v = np.fft.fft(video) * video_filter(f, equalise) * np.exp(2j * np.pi * f * delta)
    out = np.zeros(m, dtype=complex)
    half = m // 2
    out[:half] = v[:half]
    out[-half + 1:] = v[-half + 1:]
    samples = np.real(np.fft.ifft(out)) * m / n
    return samples[pad_out:pad_out + FRAME_SAMPLES]


def write_cvbs_s16(frames_ire, path: Path):
    """CVBS_S16_4FSC: int16 = (code − 240)·32, codes clamped to 4-1019."""
    with path.open("wb") as out:
        for ire in frames_ire:
            code = np.clip(np.round(240 + 5.6 * ire), 4, 1019)
            out.write(((code - 240) * 32).astype("<i2").tobytes())


# --- Analogue audio (IEC 60857 §8) --------------------------------------------

# §8: channel I at 146.25 fH, channel II at 178.75 fH; as fractions of the
# 40 MHz RF rate, 146.25·4.5 MHz/(286·40 MHz) = 81/1408 and 9/128 exactly.
SUBCARRIERS = (("I", 81, 1408), ("II", 9, 128))
AUDIO_FULL_SCALE_HZ = 100e3  # §8.1: 100 % modulation is ±100 kHz
AUDIO_T1_S = 75e-6  # §8.3 Figure 5 (A3 note)
AUDIO_RATE_HZ = 48_000  # the WAV's rate (CVBS spec, audio data)
SUBCARRIER_PASS_HZ, SUBCARRIER_STOP_HZ = 200e3, 330e3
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


def subcarrier_deviation(rf, numerator: int, denominator: int) -> np.ndarray:
    """The subcarrier's deviation in Hz at 64 kHz; sample k at k/64 kHz."""
    step = AUDIO_CHUNK - 2 * AUDIO_OVERLAP
    out = []
    n_all = np.arange(AUDIO_CHUNK, dtype=np.int64)
    f = np.fft.fftfreq(AUDIO_CHUNK, 1 / RF_RATE_HZ)
    band = raised_cosine_lowpass(f, SUBCARRIER_PASS_HZ, SUBCARRIER_STOP_HZ)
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


def demodulate_audio(rf, first_frame: int):
    """Channels I and II as fractions of full scale on the run's WAV grid.

    Returns (m0, deviation_hz, audio): sample j of each is the WAV's sample
    m0 + j; `deviation_hz` is before de-emphasis (the A4 deviation), `audio`
    after it.
    """
    rate64 = RF_RATE_HZ / (FIRST_DECIMATION * SECOND_DECIMATION)
    origin = -8008 * first_frame / 5 + AUDIO_RATE_HZ * ORIGIN_S  # WAV m at (m + origin)/48 kHz
    m0 = math.ceil(-origin)
    advance = (m0 + origin) / AUDIO_RATE_HZ
    devs, audio = [], []
    for _, numerator, denominator in SUBCARRIERS:
        d = subcarrier_deviation(rf, numerator, denominator)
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
    parser = argparse.ArgumentParser(description="Reference IEC 60857 §8 audio demodulator")
    parser.add_argument("rf", type=Path)
    parser.add_argument("resolved", type=Path, help="the run's resolved project")
    parser.add_argument("output", type=Path)
    args = parser.parse_args(argv)
    first_frame, profile = resolved_first_frame_and_profile(args.resolved.read_text())
    rf = ra.read_rf_s16(args.rf, profile)
    m0, _, audio = demodulate_audio(rf, first_frame)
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
    rf = np.memmap(args.rf, dtype="<i2", mode="r")
    readout = ReadoutInverse(args.mtf.read_text()) if args.mtf else None
    frames = int(rf.size / RF_RATE_HZ / FRAME_PERIOD_S + 1e-9)
    write_cvbs_s16((decode_frame(rf, k, args.playback_equaliser, readout)
                    for k in range(frames)), args.output)
    meta = args.truth.with_suffix(".meta")
    shutil.copyfile(meta, args.output.with_suffix(".meta"))
    print(f"{frames} frames → {args.output}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
