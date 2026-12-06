# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Decoded analogue audio against the truth WAV (measurements AU1-AU7).

Audio and EFM plan Task 6.1; docs-tech/user/ntsc-round-trip-metrics.md,
"Audio and EFM". Imports nothing from ld-creator or ld-decode.

    python3 -E -B scripts/audio_compare.py <truth_audio_0.wav> <decoded_audio_0.wav>
        [--gain-db G] [--frame-offset F] [--json out.json]

- **Material.** The sections of
  tests/functional/projects/ntsc_audio_efm_round_trip_videosynth.yaml, by
  video frame (SECTIONS); a frame's first sample follows the CVBS
  specification's 8008 samples per 5 frames. `--standard pal` reads the PAL
  programme (pal_analogue_round_trip_videosynth.yaml: the same sections,
  frame for frame), at exactly 1920 samples per frame (PAL plan Task 7.3).
- **Alignment.** The decoded WAV is 48 kHz and synchronous to its own video
  frames, as the truth is, so only a delay separates them. Its whole-sample
  part comes from the peak of |cross-correlation| of the two files (the sign
  is the polarity); the fraction from the slope of the multitone's phase,
  and the decode is moved by it with an exact FFT shift. AU7 reports the
  delay beyond `--frame-offset` frames' samples (the video's pairing).
- **AU1-AU6** as the metrics document defines them, with the decoder's own
  full scale as an expected gain: ld-decode writes 371 081 Hz of deviation
  as full scale, so 100 kHz reads −11.386 dB (`LD_DECODE_GAIN_DB`).
"""

from __future__ import annotations

import argparse
import json
import math
import sys
from pathlib import Path

import numpy as np

import audio_efm_test_media as media

AUDIO_RATE_HZ = 48_000  # CVBS spec, audio data: 48 kHz synchronous
# The videosynth project's sections, [first, last) video frame.
SECTIONS = {"Silence": (60, 120), "ToneI": (120, 150), "ToneII": (150, 180),
            "Sweep": (180, 270), "Multitone": (270, 300)}
TONE_HZ = 1000.0
AUDIO_BAND_HZ = (20.0, 20_000.0)
MEASURE_MARGIN_S = 0.1  # kept clear of each section's ends
MULTITONE_SETTLE_SAMPLES = 24  # 0.5 ms after the joint with the sweep
RESPONSE_POINTS_HZ = (20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 15000, 20000)
RESPONSE_BAND_OCTAVES = 1 / 6
SWEEP_END_TAPER_S = 0.01  # the sweep's last 67 Hz

# Metrics document thresholds.
AU1_TOLERANCE_DB = 0.1
AU2_TOLERANCE_DB, AU2_LIMIT_HZ = 0.5, 15e3
AUDIO_FLAG_DB = -60.0  # AU3-AU5: flagged above -60 dB

# lddecode/dsp.py, dsa_rescale_and_clip: full scale is 371 081 Hz of deviation,
# against 100 kHz for the truth (A4, decision 1).
LD_DECODE_FULL_SCALE_HZ = 371_081.0
LD_DECODE_GAIN_DB = 20 * math.log10(100e3 / LD_DECODE_FULL_SCALE_HZ)
CHANNELS = ("I", "II")


def read_wav(path: Path) -> np.ndarray:
    """A PCM WAV as (samples, channels) fractions of full scale."""
    data = path.read_bytes()
    pos, fmt, payload = 12, None, None
    while pos + 8 <= len(data):
        tag, size = data[pos:pos + 4], int.from_bytes(data[pos + 4:pos + 8], "little")
        body = data[pos + 8:pos + 8 + size]
        if tag == b"fmt ":
            fmt = (int.from_bytes(body[2:4], "little"), int.from_bytes(body[14:16], "little"))
        elif tag == b"data":
            payload = body
        pos += 8 + size + (size & 1)
    channels, bits = fmt
    raw = np.frombuffer(payload, dtype=np.uint8)
    raw = raw[:raw.size - raw.size % (bits // 8)].reshape(-1, bits // 8)
    if bits == 24:
        words = (raw[:, 0].astype(np.int32) | (raw[:, 1].astype(np.int32) << 8)
                 | (raw[:, 2].astype(np.int32) << 16))
        words = np.where(words >= 1 << 23, words - (1 << 24), words)
        x = words / float((1 << 23) - 1)
    elif bits == 16:
        x = raw.view("<i2")[:, 0] / 32767.0
    elif bits == 32:
        x = raw.view("<f4")[:, 0].astype(float)
    else:
        raise ValueError(f"unsupported WAV sample size {bits}")
    return x[:x.size - x.size % channels].reshape(-1, channels)


PAL_SAMPLES_PER_FRAME = 1920  # CVBS spec, audio data: 48 kHz over 25 frames/s


def wav_index_of_frame(frame: int, standard: str = "NTSC") -> int:
    """WAV samples before video frame `frame` (CVBS spec, audio data): 8008
    per 5 NTSC frames, 1920 per PAL frame."""
    if standard == "PAL":
        return PAL_SAMPLES_PER_FRAME * frame
    full, rest = divmod(frame, 5)
    return 8008 * full + sum((1602, 1601, 1602, 1601, 1602)[:rest])


def section_window(name, margin_s=MEASURE_MARGIN_S, standard: str = "NTSC"):
    first, last = SECTIONS[name]
    margin = int(margin_s * AUDIO_RATE_HZ)
    return (wav_index_of_frame(first, standard) + margin,
            wav_index_of_frame(last, standard) - margin)


def fit_tone(t, x, frequency_hz):
    """Complex amplitude A·e^{jψ} of A·cos(ωt + ψ), with a constant."""
    w = 2 * np.pi * frequency_hz * t
    design = np.column_stack([np.ones_like(w), np.cos(w), np.sin(w)])
    (_, a, b), *_ = np.linalg.lstsq(design, x, rcond=None)
    return complex(a, -b)


def band_limited(x, rate_hz, band):
    f = np.fft.rfftfreq(x.size, 1 / rate_hz)
    spectrum = np.fft.rfft(x) * ((f >= band[0]) & (f <= band[1]))
    return np.fft.irfft(spectrum, x.size)


def band_response(x, y, rate_hz, centre_hz, octaves=RESPONSE_BAND_OCTAVES, model=None):
    """Σ Y·X* / Σ |X|² over a fractional-octave band: the transfer function.

    Both records are tapered over their last SWEEP_END_TAPER_S by a half
    cosine, so that the end does not leak into the band: the pre-emphasised
    sweep steps by up to 0.94 of full scale where the section ends at
    20 kHz. The start is left square: the sweep starts from 0 at 20 Hz,
    and a taper there would remove the lowest frequencies, which a linear
    sweep plays only at its start. With `model(f)`, returns the same average
    of the model instead, Σ H·|X|² / Σ |X|², which is what the measurement
    estimates where H varies across the band.
    """
    w = np.ones(x.size)
    n = int(SWEEP_END_TAPER_S * rate_hz)
    w[-n:] = 0.5 * (1 + np.cos(np.pi * np.arange(n) / n))
    f = np.fft.rfftfreq(x.size, 1 / rate_hz)
    sel = (f >= centre_hz * 2 ** (-octaves / 2)) & (f <= centre_hz * 2 ** (octaves / 2))
    xs = np.fft.rfft(x * w)[sel]
    if model is not None:
        return np.sum(model(f[sel]) * np.abs(xs) ** 2) / np.sum(np.abs(xs) ** 2)
    ys = np.fft.rfft(y * w)[sel]
    return np.sum(ys * np.conj(xs)) / np.sum(np.abs(xs) ** 2)


# --- Alignment -------------------------------------------------------------------------------


def multitone_window(standard: str = "NTSC") -> tuple[int, int]:
    """One second, the file's own period (its tones are whole hertz)."""
    lo = wav_index_of_frame(SECTIONS["Multitone"][0], standard) + MULTITONE_SETTLE_SAMPLES
    return lo, lo + AUDIO_RATE_HZ


def fft_shift(x: np.ndarray, samples: float) -> np.ndarray:
    """x delayed by `samples` (a fraction), band-limited and circular."""
    n = x.shape[0]
    f = np.fft.rfftfreq(n)
    phase = np.exp(-2j * np.pi * f * samples)[:, None]
    return np.fft.irfft(np.fft.rfft(x, axis=0) * phase, n, axis=0)


def multitone_delay(truth: np.ndarray, decoded: np.ndarray, standard: str = "NTSC") -> float:
    """The decode's delay in samples from the multitone's phase slope to 15 kHz."""
    lo, hi = multitone_window(standard)
    tones = media.multitone_frequencies()
    slopes = []
    for c in (0, 1):
        own = tones[c::2].astype(int)
        own = own[own <= AU2_LIMIT_HZ]
        X, Y = np.fft.rfft(truth[lo:hi, c])[own], np.fft.rfft(decoded[lo:hi, c])[own]
        slopes.append(np.polyfit(2 * np.pi * own, np.unwrap(np.angle(Y / X)), 1)[0])
    return float(-np.mean(slopes) * AUDIO_RATE_HZ)


def align(truth: np.ndarray, decoded: np.ndarray,
          standard: str = "NTSC") -> tuple[np.ndarray, dict]:
    """The decode on the truth's sample index (zero outside it), and its delay."""
    x, y = truth.sum(axis=1), decoded.sum(axis=1)
    n = 1 << int(math.ceil(math.log2(x.size + y.size)))
    c = np.fft.irfft(np.fft.rfft(y, n) * np.conj(np.fft.rfft(x, n)), n)
    lag = int(np.argmax(np.abs(c)))
    if lag > n // 2:
        lag -= n
    polarity = 1.0 if c[lag] >= 0 else -1.0
    # decoded[k] ≈ g·truth[k − lag]: the truth's sample m is decoded[m + lag].
    aligned = np.zeros_like(truth)
    m = np.arange(truth.shape[0])
    ok = (m + lag >= 0) & (m + lag < decoded.shape[0])
    aligned[ok] = decoded[m[ok] + lag]
    fraction = multitone_delay(truth, aligned, standard)
    aligned = fft_shift(aligned, -fraction)
    return aligned, {"lag_samples": lag, "fraction_samples": fraction,
                     "delay_samples": lag + fraction, "polarity": polarity,
                     "covered": (int(m[ok][0]), int(m[ok][-1]) + 1) if ok.any() else (0, 0)}


# --- Measurements ----------------------------------------------------------------------------


def measure(truth: np.ndarray, decoded: np.ndarray, gain_db: float = 0.0,
            polarity: str = "positive", standard: str = "NTSC") -> tuple[dict, bool]:
    """AU1-AU6 of `decoded`, already on the truth's sample index.

    `gain_db` is the expected level of the decode (its full scale against
    the truth's) and `polarity` the expected sign; AU1 is judged against the
    gain, AU6 reported against the polarity.
    """
    gain = 10 ** (gain_db / 20)
    results, ok = {}, True
    level, thd, crosstalk = [], [], []
    for section, c in (("ToneI", 0), ("ToneII", 1)):
        lo, hi = section_window(section, standard=standard)
        t = np.arange(lo, hi) / AUDIO_RATE_HZ
        reference = fit_tone(t, truth[lo:hi, c], TONE_HZ)
        got = fit_tone(t, decoded[lo:hi, c], TONE_HZ)
        ratio = got / reference
        level.append({"channel": CHANNELS[c], "db": 20 * math.log10(abs(ratio)) - gain_db,
                      "phase_deg": math.degrees(np.angle(ratio))})
        y = decoded[lo:hi, c]
        w = 2 * np.pi * TONE_HZ * t
        residual = y - (got.real * np.cos(w) - got.imag * np.sin(w))
        residual = band_limited(residual - residual.mean(), AUDIO_RATE_HZ, AUDIO_BAND_HZ)
        thd.append({"channel": CHANNELS[c],
                    "db": 20 * math.log10(np.sqrt(np.mean(residual ** 2)) / (abs(got) / math.sqrt(2)))})
        leak = fit_tone(t, decoded[lo:hi, 1 - c], TONE_HZ)
        crosstalk.append({"from": CHANNELS[c], "db": 20 * math.log10(abs(leak) / abs(got))})
    results["level"] = level
    au1 = all(abs(r["db"]) <= AU1_TOLERANCE_DB for r in level)
    ok &= au1
    results["thd_n"] = thd
    results["crosstalk"] = crosstalk
    sign = "positive" if all(abs(r["phase_deg"]) < 90 for r in level) else "negative"
    results["polarity"] = sign
    results["polarity_expected"] = polarity

    lo, hi = section_window("Silence", standard=standard)
    noise = []
    for c in (0, 1):
        x = decoded[lo:hi, c]
        x = band_limited(x - x.mean(), AUDIO_RATE_HZ, AUDIO_BAND_HZ)
        noise.append({"channel": CHANNELS[c],
                      "db": 20 * math.log10(max(np.sqrt(np.mean(x ** 2)), 1e-30)
                                            / (gain / math.sqrt(2)))})
    results["noise"] = noise

    lo, hi = section_window("Sweep", 0.0, standard)
    response = []
    for c in (0, 1):
        x, y = truth[lo:hi, c], decoded[lo:hi, c]
        ref = band_response(x, y, AUDIO_RATE_HZ, TONE_HZ)
        for f in RESPONSE_POINTS_HZ:
            db = 20 * math.log10(abs(band_response(x, y, AUDIO_RATE_HZ, f) / ref))
            judged = f <= AU2_LIMIT_HZ
            good = not judged or abs(db) <= AU2_TOLERANCE_DB
            ok &= good
            response.append({"channel": CHANNELS[c], "hz": f, "db": db, "judged": judged,
                             "pass": good})
    results["response"] = response

    # Multitone: each tone's gain, the other channel's leak.
    lo, hi = multitone_window(standard)
    tones = media.multitone_frequencies()
    multitone = []
    for c in (0, 1):
        X, Y = np.fft.rfft(truth[lo:hi, c]), np.fft.rfft(decoded[lo:hi, c])
        own = tones[c::2].astype(int)
        gains = Y[own] / X[own] / gain
        other = tones[1 - c::2].astype(int)
        leak = np.abs(Y[other]) / np.abs(np.fft.rfft(truth[lo:hi, 1 - c])[other]) / gain
        db = 20 * np.log10(np.abs(gains))
        low = own <= AU2_LIMIT_HZ
        slope = np.polyfit(2 * np.pi * own[low], np.unwrap(np.angle(gains[low])), 1)[0]
        multitone.append({"channel": CHANNELS[c], "delay_us": float(-slope * 1e6),
                          "worst_gain_db": float(np.max(np.abs(db))),
                          "worst_gain_to_15k_db": float(np.max(np.abs(db[own <= AU2_LIMIT_HZ]))),
                          "worst_leak_db": float(20 * np.log10(leak.max()))})
    results["multitone"] = multitone
    results["flagged"] = [name for name, rows in (("THD+N", thd), ("noise", noise),
                                                  ("crosstalk", crosstalk))
                          if any(r["db"] > AUDIO_FLAG_DB for r in rows)]
    results["verdicts"] = {"AU1": "confirmed" if au1 else "refuted",
                           "AU2": "confirmed" if all(r["pass"] for r in response) else "refuted"}
    return results, ok


def compare(truth: np.ndarray, decoded: np.ndarray, gain_db: float = LD_DECODE_GAIN_DB,
            polarity: str = "negative", frame_offset: int | None = None,
            standard: str = "NTSC") -> dict:
    """Align, then measure: the round trip's comparison of one decoded WAV."""
    aligned, delay = align(truth, decoded, standard)
    results, ok = measure(truth, aligned, gain_db, polarity, standard)
    if frame_offset is not None:
        # The decode's frame 0 is truth frame `frame_offset`: its WAV starts at
        # that frame's first sample, so the audio's own delay is the rest.
        expected = -wav_index_of_frame(frame_offset, standard) if frame_offset >= 0 else \
            wav_index_of_frame(-frame_offset, standard)
        delay["delay_beyond_frame_us"] = (delay["delay_samples"] - expected) / AUDIO_RATE_HZ * 1e6
    results["delay"] = delay
    results["verdict"] = "confirmed" if ok else "refuted"
    return results


def self_check(truth: np.ndarray, standard: str = "NTSC") -> dict:
    """Plan Task 6.1: the truth against itself passes; the truth at +0.5 dB fails."""
    same = compare(truth, truth, gain_db=0.0, polarity="positive", standard=standard)
    loud = compare(truth, truth * 10 ** (0.5 / 20), gain_db=0.0, polarity="positive",
                   standard=standard)
    return {"truth_vs_truth": same["verdict"], "plus_half_db": loud["verdict"],
            "ok": same["verdict"] == "confirmed" and loud["verdict"] == "refuted"}


def markdown(r: dict) -> list:
    lvl = ", ".join(f"{x['channel']} {x['db']:+.3f} dB" for x in r["level"])
    resp = {c: max((abs(x["db"]) for x in r["response"] if x["channel"] == c and x["judged"]),
                   default=0) for c in CHANNELS}
    top = {c: next(x["db"] for x in r["response"] if x["channel"] == c and x["hz"] == 20000)
           for c in CHANNELS}
    d = r["delay"]
    delay = (f"{d['delay_beyond_frame_us']:+.1f} µs beyond the frame pairing"
             if "delay_beyond_frame_us" in d else f"{d['delay_samples']:+.3f} samples")
    rows = ["| # | Measurement | Result | Verdict |", "|---|---|---|---|",
            f"| AU1 | Level, re the expected gain | {lvl} | {r['verdicts']['AU1']} |",
            "| AU2 | Response re 1 kHz, 20 Hz–15 kHz | worst " + ", ".join(
                f"{c} {resp[c]:.3f} dB" for c in CHANNELS) + "; at 20 kHz " + ", ".join(
                f"{c} {top[c]:+.2f} dB" for c in CHANNELS) + f" | {r['verdicts']['AU2']} |",
            "| AU3 | THD+N | " + ", ".join(f"{x['channel']} {x['db']:.1f} dB" for x in r["thd_n"])
            + (" | flagged |" if "THD+N" in r["flagged"] else " | reported |"),
            "| AU4 | Noise on silence, re 100 % | " + ", ".join(
                f"{x['channel']} {x['db']:.1f} dB" for x in r["noise"])
            + (" | flagged |" if "noise" in r["flagged"] else " | reported |"),
            "| AU5 | Crosstalk | " + ", ".join(f"from {x['from']} {x['db']:.1f} dB"
                                               for x in r["crosstalk"])
            + (" | flagged |" if "crosstalk" in r["flagged"] else " | reported |"),
            f"| AU6 | Polarity | {r['polarity']} (expected {r['polarity_expected']}) | reported |",
            f"| AU7 | Delay | {delay} | reported |"]
    return rows


def response_table(r: dict) -> list:
    out = ["| f (Hz) | Response I | Response II |", "|---|---|---|"]
    for f in RESPONSE_POINTS_HZ:
        v = {x["channel"]: x["db"] for x in r["response"] if x["hz"] == f}
        out.append(f"| {f} | {v['I']:+.3f} dB | {v['II']:+.3f} dB |")
    return out


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("truth", type=Path)
    parser.add_argument("decoded", type=Path)
    parser.add_argument("--gain-db", type=float, default=LD_DECODE_GAIN_DB,
                        help="expected level of the decode (default: ld-decode's full scale)")
    parser.add_argument("--polarity", choices=("positive", "negative"), default="negative")
    parser.add_argument("--frame-offset", type=int,
                        help="truth frame of the decode's first frame (for AU7)")
    parser.add_argument("--standard", choices=("ntsc", "pal"), default="ntsc",
                        help="the programme's video standard (PAL: 1920 samples a frame)")
    parser.add_argument("--json", type=Path)
    args = parser.parse_args(argv)
    r = compare(read_wav(args.truth), read_wav(args.decoded), args.gain_db, args.polarity,
                args.frame_offset, args.standard.upper())
    print("\n".join(markdown(r) + [""] + response_table(r)))
    if args.json:
        args.json.write_text(json.dumps(r, indent=1))
    return 0 if r["verdict"] == "confirmed" else 1


if __name__ == "__main__":
    sys.exit(main())
