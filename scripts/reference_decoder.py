# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Runs the reference IEC 60857/60856 demodulator (`tools/reference_demod`).

The reference demodulator is a decoder written from the standards alone,
built with ld-creator as `reference-demod` and sharing no code with it
(TESTING.md, "Independent verification"). This module finds the executable
and wraps its three modes:

- `decode_video`: every whole frame of an RF file to CVBS_S16_4FSC;
- `demodulate_audio` / `decode_audio`: the §8 analogue audio;
- `demodulate_block`: one block of RF samples to video, for the scripts
  that decode synthetic lines (chroma_prediction.py).

The executable is `$REFERENCE_DEMOD` when set, else
`<build>/tools/reference_demod/reference-demod`, where `<build>` is the
directory given to `set_build_dir` (the scripts' `--build-dir`), by
default `build`.
"""

from __future__ import annotations

import os
import subprocess
import tempfile
from pathlib import Path

import numpy as np

import laservision_standard as lv

REPO = Path(__file__).resolve().parent.parent
DEFAULT_BUILD = REPO / "build"
_build_dir = DEFAULT_BUILD


def set_build_dir(build_dir: Path) -> None:
    """The build directory the executable is found in from now on."""
    global _build_dir
    _build_dir = Path(build_dir)


def executable(build_dir: Path | None = None) -> Path:
    """The reference-demod executable."""
    override = os.environ.get("REFERENCE_DEMOD")
    path = Path(override) if override else (
        Path(build_dir or _build_dir) / "tools" / "reference_demod" / "reference-demod")
    if not path.is_file():
        raise FileNotFoundError(
            f"{path}: build it with `cmake --build <build> --target reference-demod` "
            "(or set REFERENCE_DEMOD)")
    return path


def _run(args, build_dir: Path | None = None) -> str:
    result = subprocess.run([str(executable(build_dir)), *map(str, args)],
                            capture_output=True, text=True)
    if result.returncode != 0:
        raise RuntimeError(f"reference-demod failed: {result.stderr.strip()}")
    return result.stdout


def video_options(equalise: bool = True, mtf: Path | None = None) -> list:
    """The options of a video decode: the playback equaliser, and the
    inverse readout of a resolved project for disc RF."""
    return (["--playback-equaliser"] if equalise else []) + (
        ["--mtf", str(mtf)] if mtf else [])


def decode_video(rf: Path, truth: Path, output: Path, options=(), threads: int = 0,
                 build_dir: Path | None = None) -> str:
    """Decodes every whole frame of `rf` to `output` (CVBS_S16_4FSC, the
    truth's `.meta` copied); `options` as from `video_options`."""
    extra = ["--threads", threads] if threads else []
    return _run([rf, truth, output, *options, *extra], build_dir)


def decode_audio(rf: Path, resolved: Path, output: Path, deviation: Path | None = None,
                 build_dir: Path | None = None) -> int:
    """Decodes the analogue audio to a 32-bit float WAV on the run's WAV
    grid (silent before the run); returns the run's first WAV sample m0."""
    extra = ["--deviation", deviation] if deviation else []
    text = _run(["audio", rf, resolved, output, *extra], build_dir)
    # "<count> samples from WAV sample <m0> → <output>"
    return int(text.split("from WAV sample ")[1].split()[0])


def demodulate_audio(rf: Path, resolved: Path, output: Path,
                     build_dir: Path | None = None):
    """As decode_audio, also returning (m0, deviation_hz, audio): row j of
    each is WAV sample m0 + j; `deviation_hz` is before de-emphasis, `audio`
    after it as a fraction of full scale, channels I and II."""
    with tempfile.TemporaryDirectory(dir=Path(output).parent) as tmp:
        deviation_path = Path(tmp) / "deviation.f64"
        m0 = decode_audio(rf, resolved, output, deviation_path, build_dir)
        deviation = np.fromfile(deviation_path, dtype="<f8").reshape(-1, 2)[m0:]
    audio = np.fromfile(output, dtype="<f4", offset=44).reshape(-1, 2)[m0:].astype(float)
    return m0, deviation, audio


def demodulate_block(x: np.ndarray, rate_hz: float, gain: np.ndarray | None = None,
                     std: lv.Standard = lv.NTSC, pit_train: bool = False,
                     work_dir: Path | None = None,
                     build_dir: Path | None = None) -> np.ndarray:
    """Video (IRE or mV, before de-emphasis) from one block of RF samples.

    `gain`, when given, is the inverse readout at np.fft.rfftfreq(x.size,
    1/rate_hz) (x.size//2 + 1 values); `pit_train` says the RF was read
    from pits. Temporary files go under `work_dir` (default: the build
    directory).
    """
    base = Path(work_dir or build_dir or _build_dir)
    base.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=base) as tmp:
        tmp = Path(tmp)
        np.ascontiguousarray(x, dtype="<f8").tofile(tmp / "rf.f64")
        args = ["block", "--standard", std.name, "--rate", repr(float(rate_hz))]
        if gain is not None:
            g = np.asarray(gain, dtype="<c16")
            if g.size != x.size // 2 + 1:
                raise ValueError("gain: not x.size//2 + 1 values")
            g.tofile(tmp / "gain.c128")
            args += ["--gain", tmp / "gain.c128"]
        if pit_train:
            args.append("--pit-train")
        _run([*args, tmp / "rf.f64", tmp / "video.f64"], build_dir)
        return np.fromfile(tmp / "video.f64", dtype="<f8")
