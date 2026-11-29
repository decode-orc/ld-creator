# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""The chroma change a burst-referred gain makes under noise, from the noise alone.

Outliers plan Task 2.5 (P7, finding U7). Zero-mean noise adds no chroma to
the RF, but a decoder that sets its chroma gain from the measured burst
level reads a burst inflated by the noise, and so scales its chroma down.
ld-decode measures each line's burst as rms·√2 of the demodulated burst
area (5.5–7.9 µs from 0H, its mean removed; `lddecode/field.py`,
`get_burstlevel`) and servos its inverse-MTF strength until the median over
the field equals the specified 20 IRE (`_deemp_calibrate`). For a burst of
amplitude A in noise of variance σ² over the window, E[2·rms²] = A² + 2σ²,
so the servo settles with the true burst, and the chroma with it, scaled by

    g = 1 / √(1 + 2σ²/A²).

σ² is measured here from the decodes alone: the noisy run's decode minus
the noiseless baseline's, frame by frame (paired through the truth's
picture numbers), on every normal-sync line's burst window, each line's
mean removed. A is the baseline decode's burst. Nothing about the chroma
enters, so the prediction can be set against the decoder's measured C1.
The comparator's own phasor estimate of the burst (B1) is biased far less,
by about σ_b²/(4A²) with σ_b² the noise in its fitted phasor.

    nix develop "git+file://$PWD" --command python3 -E -B scripts/burst_noise_bias.py \\
        <truth.cvbs> <baseline_decoded.cvbs> <noisy_decoded.cvbs> [...]
"""

from __future__ import annotations

import argparse
import math
import sys
from pathlib import Path

import numpy as np

import cvbs_compare as cc

LD_DECODE_BURST_US = (5.5, 7.9)


def paired(truth: cc.CvbsFile, decoded: cc.CvbsFile) -> dict:
    """Truth label → decoded frame index, for the programme frames."""
    truth_vbi = [cc.read_vbi(truth.frame(i)) for i in range(truth.frame_count)]
    decoded_vbi = [cc.read_vbi(decoded.frame(i)) for i in range(decoded.frame_count)]
    pairs, _ = cc._pair_frames(truth_vbi, decoded_vbi)
    return {label: d for _, d, label, programme in pairs if programme}


def burst_statistics(baseline: cc.CvbsFile, noisy: cc.CvbsFile, frames: list[tuple[int, int]]):
    """(A, σ²): the baseline's burst amplitude and the noise variance in the window."""
    window = cc.window(*LD_DECODE_BURST_US, whole_cycles=False)
    rows = [cc.row(line) for line in cc.NORMAL_SYNC_LINES]
    amplitudes, variances = [], []
    for base_index, noisy_index in frames:
        base, test = baseline.frame(base_index), noisy.frame(noisy_index)
        noise = test[rows, window] - base[rows, window]
        noise = noise - noise.mean(axis=1, keepdims=True)
        variances.append(np.mean(noise ** 2))
        amplitudes += [abs(cc.fsc_phasor(base[r], *cc.BURST)) for r in rows]
    return float(np.median(amplitudes)), float(np.mean(variances))


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("truth", type=Path)
    parser.add_argument("baseline", type=Path, help="the noiseless run's decode")
    parser.add_argument("noisy", type=Path, nargs="+", help="the noisy runs' decodes")
    args = parser.parse_args(argv)
    truth = cc.read_cvbs(args.truth)
    baseline = cc.read_cvbs(args.baseline)
    base_pairs = paired(truth, baseline)
    print("| Decode | Frames | A (IRE) | σ (IRE rms) | Predicted chroma change, rms burst servo (%) |")
    print("|---|---|---|---|---|")
    for path in args.noisy:
        noisy = cc.read_cvbs(path)
        noisy_pairs = paired(truth, noisy)
        frames = [(base_pairs[k], noisy_pairs[k]) for k in sorted(base_pairs) if k in noisy_pairs]
        amplitude, variance = burst_statistics(baseline, noisy, frames)
        gain = 1 / math.sqrt(1 + 2 * variance / amplitude ** 2)
        print(f"| `{path.name}` | {len(frames)} | {amplitude:.2f} | {math.sqrt(variance):.2f} | "
              f"{100 * (gain - 1):+.2f} |")
    return 0


if __name__ == "__main__":
    sys.exit(main())
