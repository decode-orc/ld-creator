# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Seeded test media for the audio and EFM verification projects.

Audio and EFM plan Task 5.1. Generated media is never committed, so the two
inputs the committed videosynth projects read but cannot synthesise are made
here, deterministically, into the build tree:

    python3 -E -B scripts/audio_efm_test_media.py <output dir> [--standard pal]

- `audio_efm_multitone.wav`: one second (48 000 frames) of a stereo
  multitone, 48 kHz 24-bit PCM, played by
  `tests/functional/projects/ntsc_audio_efm_round_trip_videosynth.yaml`.
  The tones are whole numbers of hertz, so the file repeats seamlessly and
  every tone falls on a bin of a one-second DFT. Left and right carry
  interleaved halves of one logarithmic grid, so each channel's tones are
  absent from the other (crosstalk) and no tone is a harmonic of another in
  the same channel below 20 kHz. Each channel is scaled so that its
  pre-emphasised peak, 100 kHz · max|x + t1·x'| with t1 = 75 us (A3 and A4
  notes), is MULTITONE_PEAK_DEVIATION_HZ, inside the IEC 60857 §8.1
  ±150 kHz limit.
- `audio_cx_multitone.wav`: the same multitone CX_MULTITONE_DB lower, for
  `tests/functional/projects/ntsc_cx_round_trip_videosynth.yaml`, whose CX
  compressor raises a quiet programme by up to about 20 dB.
- `audio_efm_sectors.dat`: the EFM data image read by
  `tests/functional/projects/ntsc_efm_data_round_trip_videosynth.yaml`,
  SECTOR_COUNT sectors of 2048 bytes. Sector n holds its own address,
  FIRST_ADDRESS + n, as a big-endian 32-bit word in bytes 0-3, and seeded
  pseudo-random bytes after it, so that a decoded sector names its place.
  With `--standard pal` the addresses are PAL's (PAL plan Task 6.4):
  picture p starts at 3p + 150 (75 sectors a second, 25 pictures), so the
  image starts at 153, picture 1, and holds SECTOR_COUNT_PAL sectors, to
  picture 135. Its first SECTOR_COUNT sectors are the NTSC image's bodies
  (the same seeded stream) under PAL addresses.

The multitone is of the 48 kHz audio alone, so it serves both standards;
`--standard` changes only the sector image. The files are byte-identical
on every run. Prints each file's SHA-256.
"""

from __future__ import annotations

import hashlib
import sys
from pathlib import Path

import numpy as np

SEED = 60857  # IEC 60857, so the seed is not a tuned value

# --- Multitone ---------------------------------------------------------------
SAMPLE_RATE_HZ = 48_000  # CVBS spec audio data: 48 kHz synchronous audio
FULL_SCALE_24 = (1 << 23) - 1
T1_S = 75e-6  # A3: §8.3 Figure 5, t1 = 75 us
DEVIATION_HZ_AT_FULL_SCALE = 100e3  # A4, decision 1
MULTITONE_PEAK_DEVIATION_HZ = 100e3  # well inside ±150 kHz (§8.1)
# tests/functional/projects/ntsc_cx_round_trip_videosynth.yaml: CX raises a
# quiet multitone by up to about 20 dB, so its copy is 20 dB down.
CX_MULTITONE_DB = -20.0
TONE_COUNT = 30
TONE_LOW_HZ, TONE_HIGH_HZ = 31.0, 19_000.0
PEAK_GRID_OVERSAMPLE = 16  # as the A4 validator's scan: 16 × 48 kHz

# --- Sector image ---------------------------------------------------------------
SECTOR_BYTES = 2048  # ECMA-130 Mode 1 user data
FIRST_ADDRESS = 152  # NTSC picture 1 at the default 150-sector offset (videosynth)
# Addresses 152-489: picture p starts at floor(p * 75 * 1001 / 30000) + 150, so
# the image ends with picture 135, the last programme frame.
SECTOR_COUNT = 338
FIRST_ADDRESS_PAL = 153  # floor(p * 75 / 25) + 150 for picture 1
# Addresses 153-557: picture 135, the PAL data programme's last programme
# frame (pal_efm_data_round_trip_videosynth.yaml), starts at 555.
SECTOR_COUNT_PAL = 405


def first_address(standard: str) -> int:
    return FIRST_ADDRESS_PAL if standard == "pal" else FIRST_ADDRESS


def sector_count(standard: str) -> int:
    return SECTOR_COUNT_PAL if standard == "pal" else SECTOR_COUNT


def multitone_frequencies() -> np.ndarray:
    """TONE_COUNT whole-hertz tones, log-spaced, nudged to odd values and
    away from any harmonic of a lower tone of the same channel."""
    raw = np.geomspace(TONE_LOW_HZ, TONE_HIGH_HZ, TONE_COUNT)
    chosen: list[int] = []
    for f in raw:
        k = int(round(f)) | 1
        while any(k % c == 0 for c in chosen[len(chosen) % 2::2]) or k in chosen:
            k += 2
        chosen.append(k)
    return np.array(chosen, dtype=float)


def multitone_channels():
    """(left, right) as float arrays in [-1, 1], and each one's tones."""
    rng = np.random.default_rng(SEED)
    freqs = multitone_frequencies()
    phases = rng.uniform(0.0, 2.0 * np.pi, freqs.size)
    t = np.arange(SAMPLE_RATE_HZ * PEAK_GRID_OVERSAMPLE) / (SAMPLE_RATE_HZ * PEAK_GRID_OVERSAMPLE)
    out = []
    for channel in (0, 1):
        f, p = freqs[channel::2], phases[channel::2]
        arg = 2.0 * np.pi * np.outer(t, f) + p
        x = np.cos(arg).sum(axis=1)
        y = x - (2.0 * np.pi * f * T1_S * np.sin(arg)).sum(axis=1)  # x + t1·x'
        scale = MULTITONE_PEAK_DEVIATION_HZ / (DEVIATION_HZ_AT_FULL_SCALE * np.abs(y).max())
        samples = scale * x[::PEAK_GRID_OVERSAMPLE]
        out.append((samples, f, scale))
    return out


def write_wav_24(path: Path, left: np.ndarray, right: np.ndarray) -> None:
    codes = np.rint(np.stack([left, right], axis=1) * FULL_SCALE_24).astype("<i4")
    data = codes.astype("<i4").view(np.uint8).reshape(-1, 4)[:, :3].tobytes()
    header = b"".join([
        b"RIFF", (36 + len(data)).to_bytes(4, "little"), b"WAVE",
        b"fmt ", (16).to_bytes(4, "little"), (1).to_bytes(2, "little"),
        (2).to_bytes(2, "little"), SAMPLE_RATE_HZ.to_bytes(4, "little"),
        (SAMPLE_RATE_HZ * 6).to_bytes(4, "little"), (6).to_bytes(2, "little"),
        (24).to_bytes(2, "little"), b"data", len(data).to_bytes(4, "little")])
    path.write_bytes(header + data)


def sector_image(standard: str = "ntsc") -> bytes:
    rng = np.random.default_rng(SEED)
    sectors = []
    for n in range(sector_count(standard)):
        body = rng.integers(0, 256, SECTOR_BYTES - 4, dtype=np.uint8).tobytes()
        sectors.append((first_address(standard) + n).to_bytes(4, "big") + body)
    return b"".join(sectors)


def main(argv) -> int:
    standard = "ntsc"
    if len(argv) == 4 and argv[2] == "--standard" and argv[3] in ("ntsc", "pal"):
        standard, argv = argv[3], argv[:2]
    if len(argv) != 2:
        print(__doc__)
        return 2
    out = Path(argv[1])
    out.mkdir(parents=True, exist_ok=True)
    (left, f_left, s_left), (right, f_right, s_right) = multitone_channels()
    wav = out / "audio_efm_multitone.wav"
    write_wav_24(wav, left, right)
    # The CX round trip's multitone, CX_MULTITONE_DB down (the CX programme).
    cx_wav = out / "audio_cx_multitone.wav"
    cx_gain = 10 ** (CX_MULTITONE_DB / 20)
    write_wav_24(cx_wav, cx_gain * left, cx_gain * right)
    dat = out / "audio_efm_sectors.dat"
    dat.write_bytes(sector_image(standard))
    print("left tones (Hz): " + ", ".join("%d" % f for f in f_left))
    print("right tones (Hz): " + ", ".join("%d" % f for f in f_right))
    print("per-tone amplitude: left %.6f, right %.6f of full scale" % (s_left, s_right))
    for path in (wav, cx_wav, dat):
        print("%s  %s" % (hashlib.sha256(path.read_bytes()).hexdigest(), path))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
