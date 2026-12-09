# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Decoded EFM against the truth: t-values, BLER, subcode and decode-orc.

Audio and EFM plan Task 6.1; measurements EF1-EF5 of
docs-tech/user/ntsc-round-trip-metrics.md, "Audio and EFM". Written from
IEC 60908 and ECMA-130 alone; imports nothing from ld-creator, ld-decode or
decode-orc, which it runs only as a program.

    python3 -E -B scripts/efm_compare.py <truth.efm> <decoded.efm> [--json out.json]
    python3 -E -B scripts/efm_compare.py --bler <file.efm>

- **EF1, t-values.** The decoded stream is anchored to the truth by a window
  of 1000 run lengths that matches exactly, then walked forward. Where the
  two differ, a banded edit distance over the next 64 runs finds the
  cheapest path to 32 runs that match again, so a slip (a run inserted or
  lost) costs one edit and does not misalign the rest. Decoded runs before
  the anchor (the decoder settling) and spans where the truth has no EFM
  (a data gap) are reported, not scored.
- **EF2, BLER (IEC 60908 §11.1).** The channel bits (a transition, NRZ-I
  "1", at the start of each run) are split into frames at the 24-bit sync
  pattern (§14, two T11 runs), and each frame's 33 symbols are 14-to-8
  demodulated by the Figure 7 table (§13), skipping the merging bits.
  Symbol 0 is the subcode; symbols 1-32 are the F2 frame. Its C1 (32, 28)
  codeword takes the odd bytes of one frame and the even bytes of the next
  (ECMA-130 Figure C.4: the encoder delays alternate bytes by one frame),
  with the 8 parity bytes (12-15, 28-31) un-inverted (§16.2). A block is
  erroneous when a frame is missing, a symbol is not an EFM code, or a C1
  syndrome H_P·V_P is not zero (§16.2, GF(2⁸) by x⁸ + x⁴ + x³ + x² + 1,
  α = 2). BLER is erroneous blocks over blocks, in every 10 s (73 500
  blocks: Amendment 2 §13.2's 44.1 kHz gives 7350 frames per second) and
  over the run.
- **EF5, subcode Q (§17.5).** Sections start at the S0 and S1 patterns
  (ECMA-130 §19.1); bit Q of symbols 2-97 gives 96 bits, whose CRC
  (x¹⁶ + x¹² + x⁵ + 1, parity inverted on the disc) must check. The decoded
  sections' Q blocks must equal the truth's, in order.
- **The run-in after a restart.** Where the stream restarts after a data
  gap, the first RESTART_RUN_IN_FRAMES (one video frame; PAL's
  RESTART_RUN_IN_FRAMES_PAL with `--standard pal`) are a run-in, as
  a lead-in is: EF2 counts their blocks apart, EF5 leaves out the
  sections there (the truth's Q blocks, and a decoded CRC failure just
  before them), and EF4 leaves out the first RESTART_RUN_IN_SECTORS
  sectors the truth recovers after the gap. Each is reported.
- **The run-out before a stop.** Where the stream stops (a data gap, or the
  end of the stream), a decoder's frame slots run on into the gap as
  missing frames where the truth's stretch simply ends. The erroneous
  blocks that run up to a segment's end are that run-out: EF2 counts them
  apart, as it does the run-in, and reports them. EF4 lists, and does not
  score, every sector whose section ends within INTERLEAVE_REACH_FRAMES of
  a stop of the truth's stream (HLD open-points plan, decision D7): part of
  its data is recorded after the stop, so the de-interleave has it only
  through C2's erasure correction, in the truth's decode as in any other.
- **EF3 and EF4, decode-orc.** `orc-cli` runs a two-stage project (CVBS
  source, EFM decoder sink) on each `.efm`, in audio or data mode, and the
  outputs are compared byte for byte: PCM aligned by the Q absolute time
  (`zero_pad`, which anchors both to 00:00:00), sectors by their address.
"""

from __future__ import annotations

import argparse
import json
import shutil
import sqlite3
import subprocess
import sys
from dataclasses import dataclass, field
from pathlib import Path

import numpy as np

# --- IEC 60908 Figure 7: the EFM conversion table (NRZ-I, bit C1 first) ---------------------

EFM_CODES = (
    "01001000100000", "10000100000000", "10010000100000", "10001000100000",  # 0-3
    "01000100000000", "00000100010000", "00010000100000", "00100100000000",  # 4-7
    "01001001000000", "10000001000000", "10010001000000", "10001001000000",  # 8-11
    "01000001000000", "00000001000000", "00010001000000", "00100001000000",  # 12-15
    "10000000100000", "10000010000000", "10010010000000", "00100000100000",  # 16-19
    "01000010000000", "00000010000000", "00010010000000", "00100010000000",  # 20-23
    "01001000010000", "10000000010000", "10010000010000", "10001000010000",  # 24-27
    "01000000010000", "00001000010000", "00010000010000", "00100000010000",  # 28-31
    "00000000100000", "10000100001000", "00001000100000", "00100100100000",  # 32-35
    "01000100001000", "00000100001000", "01000000100000", "00100100001000",  # 36-39
    "01001001001000", "10000001001000", "10010001001000", "10001001001000",  # 40-43
    "01000001001000", "00000001001000", "00010001001000", "00100001001000",  # 44-47
    "00000100000000", "10000010001000", "10010010001000", "10000100010000",  # 48-51
    "01000010001000", "00000010001000", "00010010001000", "00100010001000",  # 52-55
    "01001000001000", "10000000001000", "10010000001000", "10001000001000",  # 56-59
    "01000000001000", "00001000001000", "00010000001000", "00100000001000",  # 60-63
    "01001000100100", "10000100100100", "10010000100100", "10001000100100",  # 64-67
    "01000100100100", "00000000100100", "00010000100100", "00100100100100",  # 68-71
    "01001001000100", "10000001000100", "10010001000100", "10001001000100",  # 72-75
    "01000001000100", "00000001000100", "00010001000100", "00100001000100",  # 76-79
    "10000000100100", "10000010000100", "10010010000100", "00100000100100",  # 80-83
    "01000010000100", "00000010000100", "00010010000100", "00100010000100",  # 84-87
    "01001000000100", "10000000000100", "10010000000100", "10001000000100",  # 88-91
    "01000000000100", "00001000000100", "00010000000100", "00100000000100",  # 92-95
    "01001000100010", "10000100100010", "10010000100010", "10001000100010",  # 96-99
    "01000100100010", "00000000100010", "01000000100100", "00100100100010",  # 100-103
    "01001001000010", "10000001000010", "10010001000010", "10001001000010",  # 104-107
    "01000001000010", "00000001000010", "00010001000010", "00100001000010",  # 108-111
    "10000000100010", "10000010000010", "10010010000010", "00100000100010",  # 112-115
    "01000010000010", "00000010000010", "00010010000010", "00100010000010",  # 116-119
    "01001000000010", "00001001001000", "10010000000010", "10001000000010",  # 120-123
    "01000000000010", "00001000000010", "00010000000010", "00100000000010",  # 124-127
    "01001000100001", "10000100100001", "10010000100001", "10001000100001",  # 128-131
    "01000100100001", "00000000100001", "00010000100001", "00100100100001",  # 132-135
    "01001001000001", "10000001000001", "10010001000001", "10001001000001",  # 136-139
    "01000001000001", "00000001000001", "00010001000001", "00100001000001",  # 140-143
    "10000000100001", "10000010000001", "10010010000001", "00100000100001",  # 144-147
    "01000010000001", "00000010000001", "00010010000001", "00100010000001",  # 148-151
    "01001000000001", "10000010010000", "10010000000001", "10001000000001",  # 152-155
    "01000010010000", "00001000000001", "00010000000001", "00100010010000",  # 156-159
    "00001000100001", "10000100001001", "01000100010000", "00000100100001",  # 160-163
    "01000100001001", "00000100001001", "01000000100001", "00100100001001",  # 164-167
    "01001001001001", "10000001001001", "10010001001001", "10001001001001",  # 168-171
    "01000001001001", "00000001001001", "00010001001001", "00100001001001",  # 172-175
    "00000100100000", "10000010001001", "10010010001001", "00100100010000",  # 176-179
    "01000010001001", "00000010001001", "00010010001001", "00100010001001",  # 180-183
    "01001000001001", "10000000001001", "10010000001001", "10001000001001",  # 184-187
    "01000000001001", "00001000001001", "00010000001001", "00100000001001",  # 188-191
    "01000100100000", "10000100010001", "10010010010000", "00001000100100",  # 192-195
    "01000100010001", "00000100010001", "00010010010000", "00100100010001",  # 196-199
    "00001001000001", "10000100000001", "00001001000100", "00001001000000",  # 200-203
    "01000100000001", "00000100000001", "00000010010000", "00100100000001",  # 204-207
    "00000100100100", "10000010010001", "10010010010001", "10000100100000",  # 208-211
    "01000010010001", "00000010010001", "00010010010001", "00100010010001",  # 212-215
    "01001000010001", "10000000010001", "10010000010001", "10001000010001",  # 216-219
    "01000000010001", "00001000010001", "00010000010001", "00100000010001",  # 220-223
    "01000100000010", "00000100000010", "10000100010010", "00100100000010",  # 224-227
    "01000100010010", "00000100010010", "01000000100010", "00100100010010",  # 228-231
    "10000100000010", "10000100000100", "00001001001001", "00001001000010",  # 232-235
    "01000100000100", "00000100000100", "00010000100010", "00100100000100",  # 236-239
    "00000100100010", "10000010010010", "10010010010010", "00001000100010",  # 240-243
    "01000010010010", "00000010010010", "00010010010010", "00100010010010",  # 244-247
    "01001000010010", "10000000010010", "10010000010010", "10001000010010",  # 248-251
    "01000000010010", "00001000010010", "00010000010010", "00100000010010",  # 252-255
)

# IEC 60908 §14 and Figure 8: the 24-bit frame sync, two T11 runs.
SYNC_HEADER = "100000000001000000000010"
# ECMA-130 §19.1: the subcode sync patterns in symbol 0 of a section's first two frames.
SUBCODE_SYNC = ("00100000000001", "00000000010010")
S0, S1, INVALID = 256, 257, -1

FRAME_BITS = 588  # IEC 60908 §14
SYMBOLS = 33  # subcode + 24 data + 8 parity
SYMBOL_BITS, MERGING_BITS = 14, 3
SECTION_FRAMES = 98  # §17.3
FRAMES_PER_S = 7350  # 44 100 Hz / 6 samples per frame (Amendment 2 §13.2)
BLER_WINDOW_FRAMES = 10 * FRAMES_PER_S  # §11.1.2: averaged over any 10 s
BLER_RECOMMENDED, BLER_LIMIT = 3e-2, 8e-2  # Amendment 2 §13.1.6
PARITY_BYTES = (12, 13, 14, 15, 28, 29, 30, 31)  # §16.2: Q and P, recorded inverted
# A frame-to-frame gap longer than two sections is a span without EFM (a
# data gap, or the decoder out of lock), reported rather than counted.
GAP_FRAMES = 2 * SECTION_FRAMES

ANCHOR_RUNS = 1000  # metrics document: a window of 1000 run lengths
# The run-in after a restart of the stream (a data gap's end), not scored
# by EF2, EF4 or EF5, as a lead-in is not (outliers plan Task 1.4; finding
# E1): one video frame of EFM, 7350 × 1001/30 000 = 245.2 frames, rounded
# up. ld-decode's largest relock measured after the gap is 2641 runs, 21
# frames, and CIRC spreads a block over 109 frames, so a decoder that has
# relocked delivers its first whole block about 130 frames after the
# restart; the run-in is about twice that.
RESTART_RUN_IN_FRAMES = 246
# The same run-in in data sectors of 98 frames, rounded up: 294 frames.
RESTART_RUN_IN_SECTORS = -(-RESTART_RUN_IN_FRAMES // SECTION_FRAMES)
# PAL (pal-round-trip-metrics.md, EF2): one PAL video frame is exactly
# 7350/25 = 294 EFM frames (IEC 60856 Amendment 2 §13.2), three sectors.
RESTART_RUN_IN_FRAMES_PAL = 294
RESTART_RUN_IN_SECTORS_PAL = -(-RESTART_RUN_IN_FRAMES_PAL // SECTION_FRAMES)


# D7: the reach of the CIRC interleave in F-frames (ECMA-130 Annex C, the
# CIRC of IEC 60908 §16): the first delay section delays one group of words
# by 2 frames, the second delays the 28 symbols by 0 to 27·D frames with
# D = 4, and the third every alternate byte by 1. A section's last symbol
# is recorded up to 2 + 108 + 1 frames after the section.
INTERLEAVE_REACH_FRAMES = 2 + 27 * 4 + 1


def run_in_frames(standard: str = "NTSC") -> int:
    return RESTART_RUN_IN_FRAMES_PAL if standard == "PAL" else RESTART_RUN_IN_FRAMES
HASH_RUNS = 16  # 16 × 4 bits fills a 64-bit hash
LOCAL_RUNS, LOCAL_BAND, RESYNC_RUNS = 64, 8, 32


# --- Reading ---------------------------------------------------------------------------------


@dataclass
class EfmFile:
    t_values: np.ndarray  # uint8, the low nibble (EFM extension: t = byte & 0x0F)
    doubt: np.ndarray  # uint8, the high nibble
    frames: list  # (frame_id, offset, count) from the .efm.meta

    def frame_of(self, index: int) -> int:
        """The video frame whose t-values hold run `index`."""
        offsets = np.array([o for _, o, _ in self.frames])
        k = int(np.searchsorted(offsets, index, side="right")) - 1
        return self.frames[max(k, 0)][0]


def read_efm(path: Path) -> EfmFile:
    data = np.fromfile(path, dtype=np.uint8)
    meta = Path(str(path) + ".meta")
    frames = []
    if meta.exists():
        with sqlite3.connect(f"file:{meta}?mode=ro", uri=True) as db:
            frames = db.execute("SELECT frame_id, t_value_offset, t_value_count FROM efm_frame "
                                "ORDER BY frame_id").fetchall()
    return EfmFile(data & 0x0F, data >> 4, frames)


# --- Channel bits and frames -----------------------------------------------------------------


def channel_bits(t_values: np.ndarray) -> np.ndarray:
    """NRZ-I channel bits: 1 at the transition that starts each run (§13)."""
    t = t_values.astype(np.int64)
    bits = np.zeros(int(t.sum()), dtype=np.uint8)
    bits[np.concatenate([[0], np.cumsum(t[:-1])])] = 1
    return bits


def symbol_table() -> np.ndarray:
    lut = np.full(1 << SYMBOL_BITS, INVALID, dtype=np.int16)
    for byte, code in enumerate(EFM_CODES):
        lut[int(code, 2)] = byte
    lut[int(SUBCODE_SYNC[0], 2)] = S0
    lut[int(SUBCODE_SYNC[1], 2)] = S1
    return lut


LUT = symbol_table()


def sync_positions(t_values: np.ndarray) -> np.ndarray:
    """Bit positions of the sync pattern: a T11 run followed by another."""
    t = t_values.astype(np.int64)
    starts = np.concatenate([[0], np.cumsum(t[:-1])])
    k = np.flatnonzero((t[:-1] == 11) & (t[1:] == 11))
    return starts[k]


@dataclass
class Frames:
    """The stream's frame slots in order; a slot of -1 had no frame there."""
    starts: np.ndarray  # bit position of each slot's sync, or -1
    symbols: np.ndarray  # (slots, 33): byte, S0, S1, or INVALID
    segment_end: np.ndarray  # True on a segment's last slot (before a gap or the end)
    gaps: list = field(default_factory=list)  # (from bit, to bit) without EFM


def frame_slots(bits: np.ndarray, syncs: np.ndarray) -> Frames:
    """Frames at each sync; between syncs, slots on the 588-bit grid.

    A slot between two syncs that are a whole number of frames apart is
    demodulated in place, as a decoder's sync flywheel would; otherwise it is
    missing. A spacing of more than GAP_FRAMES ends the segment.
    """
    starts, ends, gaps = [], [], []
    for i, p in enumerate(syncs):
        q = syncs[i + 1] if i + 1 < len(syncs) else None
        if q is not None and q - p < FRAME_BITS // 2:
            continue  # a false sync inside a frame
        starts.append(int(p))
        ends.append(False)
        if q is None:
            ends[-1] = True
            break
        n = int(round((q - p) / FRAME_BITS))
        if n > GAP_FRAMES:
            ends[-1] = True
            gaps.append((int(p) + FRAME_BITS, int(q)))
            continue
        exact = (q - p) == n * FRAME_BITS
        for k in range(1, n):
            starts.append(int(p) + k * FRAME_BITS if exact else -1)
            ends.append(False)
    starts = np.array(starts, dtype=np.int64)
    usable = (starts >= 0) & (starts + FRAME_BITS <= bits.size)
    symbols = np.full((starts.size, SYMBOLS), INVALID, dtype=np.int16)
    offsets = (SYNC_HEADER.__len__() + MERGING_BITS
               + (SYMBOL_BITS + MERGING_BITS) * np.arange(SYMBOLS))
    weights = 1 << np.arange(SYMBOL_BITS - 1, -1, -1)
    idx = starts[usable, None, None] + offsets[None, :, None] + np.arange(SYMBOL_BITS)
    codes = (bits[idx].astype(np.int64) * weights).sum(axis=-1)
    symbols[usable] = LUT[codes]
    starts[~usable] = -1
    return Frames(starts, symbols, np.array(ends, dtype=bool), gaps)


def read_frames(t_values: np.ndarray) -> Frames:
    return frame_slots(channel_bits(t_values), sync_positions(t_values))


def stretches(efm: "EfmFile") -> list:
    """The t-values split where video frames carry none (a stream restart)."""
    if not efm.frames:
        return [efm.t_values]
    out, current = [], []
    for _, offset, count in efm.frames:
        if count == 0:
            if current:
                out.append(np.concatenate(current))
            current = []
            continue
        current.append(efm.t_values[offset:offset + count])
    if current:
        out.append(np.concatenate(current))
    return out


def stream_frames(efm: "EfmFile") -> list:
    return [read_frames(t) for t in stretches(efm) if t.size]


# --- C1 (IEC 60908 §16; ECMA-130 Annex C) ----------------------------------------------------


def gf_tables():
    exp = np.zeros(512, dtype=np.int64)
    log = np.zeros(256, dtype=np.int64)
    x = 1
    for i in range(255):
        exp[i] = x
        log[x] = i
        x <<= 1
        if x & 0x100:
            x ^= 0x11D  # x⁸ + x⁴ + x³ + x² + 1
    exp[255:510] = exp[:255]
    return exp, log


GF_EXP, GF_LOG = gf_tables()


def gf_mul(a, b):
    a, b = np.asarray(a, dtype=np.int64), np.asarray(b, dtype=np.int64)
    out = GF_EXP[(GF_LOG[a] + GF_LOG[b]) % 255]
    return np.where((a == 0) | (b == 0), 0, out)


def c1_codewords(symbols: np.ndarray) -> tuple[np.ndarray, np.ndarray]:
    """C1 codeword c from slots c and c + 1, parity un-inverted, and its validity."""
    f2 = symbols[:, 1:]
    words = np.empty((max(symbols.shape[0] - 1, 0), 32), dtype=np.int64)
    words[:, 1::2] = f2[:-1, 1::2]
    words[:, 0::2] = f2[1:, 0::2]
    symbols_ok = np.all((words >= 0) & (words < 256), axis=1)
    words = np.where((words >= 0) & (words < 256), words, 0)
    words[:, PARITY_BYTES] ^= 0xFF
    return words, symbols_ok


def c1_syndromes(words: np.ndarray) -> np.ndarray:
    """S_i = Σ_j v_j·α^{i(31−j)}, i = 0…3: the rows of H_P (ECMA-130 C.7)."""
    j = np.arange(32)
    out = np.zeros((words.shape[0], 4), dtype=np.int64)
    for i in range(4):
        terms = gf_mul(words, GF_EXP[(i * (31 - j)) % 255])
        out[:, i] = np.bitwise_xor.reduce(terms, axis=1) if words.size else 0
    return out


def block_errors(frames: Frames) -> np.ndarray:
    """Per counted block, whether it is erroneous (§11.1.1).

    Block c needs slots c and c + 1 of the same segment, so a segment's last
    slot starts no block.
    """
    words, symbols_ok = c1_codewords(frames.symbols)
    present = (frames.starts[:-1] >= 0) & (frames.starts[1:] >= 0)
    syndromes_ok = np.all(c1_syndromes(words) == 0, axis=1)
    counted = ~frames.segment_end[:-1]
    return ~(present & symbols_ok & syndromes_ok)[counted]


def run_in_slots(frames: Frames, after_restart: bool,
                 run_in: int = RESTART_RUN_IN_FRAMES) -> np.ndarray:
    """The slots within `run_in` frames (one video frame) of a restart of the stream.

    A restart is the first slot after a segment's end (frame sync regained
    after a gap, as a decode shows a data gap) and, when `after_restart`,
    the stretch's first slot (as the truth shows one).
    """
    n = frames.starts.size
    restarts = list(np.flatnonzero(frames.segment_end[:-1]) + 1)
    if after_restart:
        restarts.insert(0, 0)
    mask = np.zeros(n, dtype=bool)
    for r in restarts:
        mask[r:r + run_in] = True
    return mask


def run_out_blocks(frames: Frames, errors: np.ndarray) -> np.ndarray:
    """The counted blocks of the run-out before each stop of the stream.

    `errors` is block_errors(frames). The run-out of a segment is the run of
    erroneous blocks that reaches its last counted block: the decoder's
    slots past the last frame before a gap or the stream's end.
    """
    counted = ~frames.segment_end[:-1]
    segment = np.cumsum(frames.segment_end)[:-1][counted]
    mask = np.zeros(errors.size, dtype=bool)
    last = np.flatnonzero(np.diff(np.append(segment, -1)) != 0)
    for j in last:
        k = j
        while k >= 0 and segment[k] == segment[j] and errors[k]:
            mask[k] = True
            k -= 1
    return mask


def bler(frames_list: list, run_in: bool = False,
         run_in_frames: int = RESTART_RUN_IN_FRAMES) -> dict:
    """BLER over the stretches' blocks (one Frames per stretch).

    A run of more than GAP_FRAMES consecutive erroneous blocks is a span
    without EFM (a decoder out of lock, or noise where a data gap is), so it
    is listed as a gap and not counted; the judged result also requires the
    gaps to match the truth's. With `run_in`, the blocks of the run-in after
    each restart, and of the run-out before each stop, are counted apart,
    not in the BLER.
    """
    errors, gaps = [], []
    run_in_blocks, run_in_erroneous, run_out_erroneous = 0, 0, 0
    for k, frames in enumerate(frames_list):
        e = block_errors(frames)
        if run_in:
            counted = ~frames.segment_end[:-1]
            masked = run_in_slots(frames, k > 0, run_in_frames)[:-1][counted]
            run_in_blocks += int(np.count_nonzero(masked))
            run_in_erroneous += int(np.count_nonzero(e[masked]))
            run_out = run_out_blocks(frames, e) & ~masked
            run_out_erroneous += int(np.count_nonzero(run_out))
            e = e[~(masked | run_out)]
        if k:
            gaps.append({"kind": "stream restarts", "after_block": int(sum(x.size for x in errors))})
        bad = np.concatenate([[False], e, [False]])
        edges = np.flatnonzero(np.diff(bad.astype(np.int8)))
        keep = np.ones(e.size, dtype=bool)
        for a, b in zip(edges[0::2], edges[1::2]):
            if b - a > GAP_FRAMES:
                keep[a:b] = False
                gaps.append({"kind": "no EFM", "blocks": int(b - a)})
        gaps += [{"kind": "no sync", "bits": int(g1 - g0)} for g0, g1 in frames.gaps]
        errors.append(e[keep])
    errors = np.concatenate(errors) if errors else np.zeros(0, dtype=bool)
    n = errors.size
    window = min(BLER_WINDOW_FRAMES, n)
    worst = 0.0
    if n:
        sums = np.concatenate([[0], np.cumsum(errors)])
        worst = float(np.max(sums[window:] - sums[:-window]) / window) if window else 0.0
    rate = float(errors.mean()) if n else 0.0
    return {"blocks": int(n), "erroneous": int(errors.sum()), "bler": rate,
            "worst_10s": worst, "window_blocks": int(window), "gaps": gaps,
            "run_in_blocks": run_in_blocks, "run_in_erroneous": run_in_erroneous,
            "run_out_erroneous": run_out_erroneous,
            "verdict": verdict_bler(worst, n)}


def verdict_bler(worst: float, blocks: int) -> str:
    if blocks == 0:
        return "no data"
    if worst <= BLER_RECOMMENDED:
        return "confirmed"
    return "refuted"


# --- Subcode Q (IEC 60908 §17) ---------------------------------------------------------------


def crc16(bits: np.ndarray) -> int:
    """x¹⁶ + x¹² + x⁵ + 1, MSB first, register from zero."""
    reg = 0
    for b in bits:
        top = ((reg >> 15) & 1) ^ int(b)
        reg = (reg << 1) & 0xFFFF
        if top:
            reg ^= 0x1021
    return reg


def q_blocks(frames_list: list) -> list:
    """(slot, 12 Q bytes or None when the CRC fails or a symbol is missing)."""
    out = []
    for frames in frames_list:
        out += q_blocks_of(frames)
    return out


def run_in_q(frames_list: list, run_in_frames: int = RESTART_RUN_IN_FRAMES) -> set:
    """The truth's Q blocks whose sections start in the run-in after a restart."""
    out = set()
    for k, frames in enumerate(frames_list):
        mask = run_in_slots(frames, k > 0, run_in_frames)
        out |= {q for slot, q in q_blocks_of(frames) if q is not None and mask[slot]}
    return out


def q_blocks_of(frames: Frames) -> list:
    sym0 = frames.symbols[:, 0]
    out = []
    for s in np.flatnonzero((sym0[:-1] == S0) & (sym0[1:] == S1)):
        if s + SECTION_FRAMES > sym0.size:
            break
        sub = sym0[s + 2:s + SECTION_FRAMES]
        if np.any((sub < 0) | (sub > 255)) or np.any(frames.starts[s:s + SECTION_FRAMES] < 0):
            out.append((int(s), None))
            continue
        q = ((sub >> 6) & 1).astype(np.uint8)
        stored = int("".join(map(str, q[80:])), 2) ^ 0xFFFF  # §17.5: inverted on the disc
        if crc16(q[:80]) != stored:
            out.append((int(s), None))
            continue
        out.append((int(s), bytes(np.packbits(q))))
    return out


def q_address(q: bytes) -> int | None:
    """A mode-1 or mode-4 Q block's absolute time in sections,
    (min·60 + s)·75 + frame (§17.5.1; mode 4, IEC 61104, shares the layout):
    the address decode-orc writes a data sector at. None for another mode."""
    if q[0] & 0x0F not in (1, 4):
        return None

    def bcd(x):
        return (x >> 4) * 10 + (x & 0x0F)
    return (bcd(q[7]) * 60 + bcd(q[8])) * 75 + bcd(q[9])


def run_out_sectors(efm: EfmFile) -> set:
    """D7: the addresses of the sections that end within
    INTERLEAVE_REACH_FRAMES of a stop of the stream: a segment's end, before
    a data gap or at the stream's end."""
    out = set()
    for frames in stream_frames(efm):
        stops = np.flatnonzero(frames.segment_end) + 1
        if stops.size == 0:
            continue
        for slot, q in q_blocks_of(frames):
            address = q_address(q) if q is not None else None
            if address is None:
                continue
            end = slot + SECTION_FRAMES
            stop = stops[np.searchsorted(stops, end)] if end <= stops[-1] else end
            if stop - end < INTERLEAVE_REACH_FRAMES:
                out.add(address)
    return out


def describe_q(q: bytes) -> str:
    control, adr = q[0] >> 4, q[0] & 0x0F
    if adr in (1, 4):  # mode 1 (§17.5.1) and mode 4 (IEC 61104) share the layout
        return (f"control {control:04b}, track {q[1]:02x}, index {q[2]:02x}, "
                f"absolute {q[7]:02x}:{q[8]:02x}:{q[9]:02x}")
    return f"control {control:04b}, ADR {adr}"


def compare_subcode(truth: list, decoded: list, run_in: set = frozenset()) -> dict:
    """EF5: each decoded section's Q against the truth's, in order.

    Sections of the run-in after a restart (`run_in`, the truth's Q blocks
    there) are not scored on either side, nor is a decoded section whose CRC
    fails just before one, where the decoder is still relocking.
    """
    excluded, excluded_failed = 0, 0
    kept = []
    for i, (slot, q) in enumerate(decoded):
        if q is None:
            following = next((x for _, x in decoded[i + 1:] if x is not None), None)
            if following in run_in:
                excluded += 1
                excluded_failed += 1
                continue
        elif q in run_in:
            excluded += 1
            continue
        kept.append((slot, q))
    decoded = kept
    truth = [(slot, q) for slot, q in truth if q not in run_in]
    truth_q = [q for _, q in truth if q is not None]
    position = {}
    for k, q in enumerate(truth_q):
        position.setdefault(q, k)
    valid = [q for _, q in decoded if q is not None]
    failed = sum(1 for _, q in decoded if q is None)
    matched, unmatched, out_of_order, last = 0, 0, 0, -1
    first = None
    for q in valid:
        k = position.get(q)
        if k is None:
            unmatched += 1
            continue
        if k <= last:
            out_of_order += 1
            continue
        if first is None:
            first = k
        matched += 1
        last = k
    covered = (last - first + 1) if first is not None else 0
    ok = failed == 0 and unmatched == 0 and out_of_order == 0 and matched == covered > 0
    return {"truth_sections": len(truth_q), "decoded_sections": len(decoded),
            "run_in_sections": excluded, "run_in_crc_failed": excluded_failed,
            "crc_failed": failed, "matched": matched, "unmatched": unmatched,
            "out_of_order": out_of_order, "missing": covered - matched,
            "first": describe_q(truth_q[first]) if first is not None else "",
            "last": describe_q(truth_q[last]) if first is not None else "",
            "verdict": "confirmed" if ok else "refuted"}


# --- EF1: t-value alignment ------------------------------------------------------------------


def window_hashes(t: np.ndarray) -> np.ndarray:
    t = t.astype(np.uint64)
    n = t.size - HASH_RUNS + 1
    h = np.zeros(max(n, 0), dtype=np.uint64)
    for m in range(HASH_RUNS):
        h = (h << np.uint64(4)) | t[m:m + n]
    return h


@dataclass
class Index:
    """Every HASH_RUNS window of a stream, sorted, to find a window's places."""
    t: np.ndarray
    order: np.ndarray
    sorted_hashes: np.ndarray

    @classmethod
    def build(cls, t):
        h = window_hashes(t)
        order = np.argsort(h, kind="stable")
        return cls(t, order, h[order])

    def find(self, window: np.ndarray, lo: int = 0, unique: bool = False) -> int:
        """The first position ≥ lo where `window` occurs exactly, or -1.

        With `unique`, -1 also when it occurs more than once: digital
        silence repeats frame for frame apart from the subcode, so a window
        can match in more than one section.
        """
        key = window_hashes(window[:HASH_RUNS])[0]
        a = np.searchsorted(self.sorted_hashes, key, side="left")
        b = np.searchsorted(self.sorted_hashes, key, side="right")
        found = []
        for p in np.sort(self.order[a:b]):
            if p >= lo and p + window.size <= self.t.size and \
                    np.array_equal(self.t[p:p + window.size], window):
                found.append(int(p))
                if not unique or len(found) > 1:
                    break
        if not found or (unique and len(found) > 1):
            return -1
        return found[0]


def local_alignment(a: np.ndarray, b: np.ndarray, a_full, b_full, i: int, j: int):
    """Cheapest edit path from (i, j) to a point where RESYNC_RUNS runs match.

    Banded edit distance over the next LOCAL_RUNS runs of each stream.
    Returns (di, dj, substitutions, insertions, deletions) or None.
    """
    n, m = a.size, b.size
    inf = 1 << 30
    cost = np.full((n + 1, m + 1), inf, dtype=np.int64)
    op = np.zeros((n + 1, m + 1), dtype=np.int8)  # 1 diag, 2 deletion (truth), 3 insertion
    cost[0, 0] = 0
    for p in range(n + 1):
        for q in range(max(0, p - LOCAL_BAND), min(m, p + LOCAL_BAND) + 1):
            if p == 0 and q == 0:
                continue
            best, how = inf, 0
            if p and q:
                c = cost[p - 1, q - 1] + (a[p - 1] != b[q - 1])
                if c < best:
                    best, how = c, 1
            if p and cost[p - 1, q] + 1 < best:
                best, how = cost[p - 1, q] + 1, 2
            if q and cost[p, q - 1] + 1 < best:
                best, how = cost[p, q - 1] + 1, 3
            cost[p, q], op[p, q] = best, how
    best = None
    for p in range(1, n + 1):
        for q in range(max(1, p - LOCAL_BAND), min(m, p + LOCAL_BAND) + 1):
            if cost[p, q] >= inf:
                continue
            ia, jb = i + p, j + q
            if ia + RESYNC_RUNS > a_full.size or jb + RESYNC_RUNS > b_full.size:
                continue
            if np.array_equal(a_full[ia:ia + RESYNC_RUNS], b_full[jb:jb + RESYNC_RUNS]):
                key = (cost[p, q], p)
                if best is None or key < best[0]:
                    best = (key, p, q)
    if best is None:
        return None
    _, p, q = best
    subs = ins = dels = 0
    while p or q:
        how = op[p, q]
        if how == 1:
            subs += int(a[p - 1] != b[q - 1])
            p, q = p - 1, q - 1
        elif how == 2:
            dels += 1
            p -= 1
        else:
            ins += 1
            q -= 1
    return best[1], best[2], subs, ins, dels


def align_t_values(truth: np.ndarray, decoded: np.ndarray, truth_index: Index | None = None,
                   gaps=()) -> dict:
    """EF1 over the aligned stream (metrics document, "Alignment").

    `gaps` lists truth run positions (from, to) where the truth stream
    restarts: a decoded span realigned across one is reported, not scored.
    """
    truth = truth.astype(np.uint8)
    decoded = decoded.astype(np.uint8)
    index = truth_index or Index.build(truth)
    anchor_j = anchor_i = -1
    for j in range(0, max(decoded.size - ANCHOR_RUNS, 0) + 1, 4096):
        i = index.find(decoded[j:j + ANCHOR_RUNS], unique=True)
        if i >= 0:
            anchor_i, anchor_j = i, j
            break
    result = {"truth_runs": int(truth.size), "decoded_runs": int(decoded.size),
              "substitutions": 0, "insertions": 0, "deletions": 0, "events": [],
              "unscored_spans": [], "settling_runs": max(anchor_j, 0)}
    if anchor_i < 0:
        result.update(scored_runs=0, error_rate=None, verdict="no data",
                      note="no window of 1000 runs matches the truth")
        return result
    # Back from the anchor while the runs still match: the decoder settled there.
    n = min(anchor_i, anchor_j)
    back = (truth[anchor_i - n:anchor_i] != decoded[anchor_j - n:anchor_j])[::-1]
    k = int(np.argmax(back)) if back.any() else n
    i, j = anchor_i - k, anchor_j - k
    result["settling_runs"] = j
    first_i = i
    unscored = 0
    while i < truth.size and j < decoded.size:
        n = min(truth.size - i, decoded.size - j)
        diff = np.flatnonzero(truth[i:i + n] != decoded[j:j + n])
        if diff.size == 0:
            i, j = i + n, j + n
            break
        i, j = i + int(diff[0]), j + int(diff[0])
        step = local_alignment(truth[i:i + LOCAL_RUNS], decoded[j:j + LOCAL_RUNS],
                               truth, decoded, i, j)
        if step is not None:
            di, dj, s, ins, dels = step
            result["substitutions"] += s
            result["insertions"] += ins
            result["deletions"] += dels
            if len(result["events"]) < 50:
                result["events"].append({"truth_run": i, "decoded_run": j, "substitutions": s,
                                         "insertions": ins, "deletions": dels})
            i, j = i + di, j + dj
            continue
        # Lost: find the next decoded window in the truth after i.
        found = -1
        jj = j + LOCAL_RUNS
        while jj + ANCHOR_RUNS <= decoded.size:
            found = index.find(decoded[jj:jj + ANCHOR_RUNS], lo=i)
            if found >= 0:
                break
            jj += 1024
        if found < 0:
            result["unscored_spans"].append({"truth_from": i, "decoded_from": j,
                                             "note": "no realignment before the end"})
            unscored += truth.size - i
            i = truth.size
            break
        # A noise run can match the truth's first few runs after a restart,
        # so the walk may lose its way just past the gap.
        gap = next(((g0, g1) for g0, g1 in gaps if i - LOCAL_RUNS <= g1 and found >= g0), None)
        span = {"truth_from": i, "truth_to": found, "decoded_from": j, "decoded_to": jj,
                "across_gap": gap is not None}
        if gap is not None:
            # The truth's runs from the restart to where the decode matches
            # again are the decoder reacquiring: reported with the span.
            span["reacquisition_runs"] = max(found - gap[1], 0)
            unscored += found - i
            result["unscored_spans"].append(span)
        else:
            result["deletions"] += found - i
            result["insertions"] += jj - j
            if len(result["events"]) < 50:
                result["events"].append({**span, "insertions": jj - j, "deletions": found - i})
        i, j = found, jj
    scored = i - first_i - unscored
    errors = result["substitutions"] + result["insertions"] + result["deletions"]
    result.update(first_truth_run=first_i, last_truth_run=i, scored_runs=int(scored),
                  error_rate=(errors / scored) if scored > 0 else None,
                  verdict="reported")
    return result


def truth_gaps(efm: EfmFile) -> list:
    """Run positions where the truth stream restarts after frames without t-values."""
    gaps, previous_empty = [], False
    for _, offset, count in efm.frames:
        if count == 0:
            previous_empty = True
            continue
        if previous_empty and offset > 0:
            gaps.append((offset - 1, offset))
        previous_empty = False
    return gaps


# --- decode-orc (EF3, EF4) -------------------------------------------------------------------


def orc_project(cvbs: Path, output: Path, mode: str, standard: str = "NTSC") -> str:
    """A two-stage orc-cli project: CVBS source into the EFM decoder sink."""
    sink = {"output_path": ("string", str(output)), "decode_mode": ("string", mode)}
    if mode == "audio":
        sink["zero_pad"] = ("bool", "true")  # anchor to Q absolute time 00:00:00
    else:
        sink["output_metadata"] = ("bool", "true")
    params = "\n".join(f"        {k}:\n          type: {t}\n          value: {v}"
                       for k, (t, v) in sink.items())
    return f"""# ORC Project File
# Version: 2.0

project:
  name: efm-compare-{mode}
  version: 2.0
  video_format: {standard}
  source_format: Composite
  amplitude_unit: 10bit
dag:
  nodes:
    - id: 1
      stage: {standard}_CVBS_Source
      node_type: SOURCE
      display_name: CVBS Source
      user_label: CVBS Source
      x: 0
      y: 0
      parameters:
        input_path:
          type: string
          value: {cvbs}
    - id: 2
      stage: EFMSink
      node_type: SINK
      display_name: EFM Decoder Sink
      user_label: EFM Decoder Sink
      x: 200
      y: 0
      parameters:
{params}
  edges:
    - from: 1
      to: 2
"""


def orc_available() -> bool:
    return shutil.which("orc-cli") is not None


def orc_decode(cvbs: Path, output: Path, mode: str, log=None, standard: str = "NTSC") -> Path:
    project = output.with_suffix(".orcprj")
    project.write_text(orc_project(cvbs.resolve(), output.resolve(), mode, standard))
    command = ["orc-cli", str(project), "--process", "--log-level", "warn"]
    if log is not None:
        log.run(command)
    else:
        subprocess.run(command, check=True, capture_output=True)
    return output


def read_pcm16(path: Path) -> np.ndarray:
    """A 16-bit WAV's samples as (samples, channels) int16."""
    data = path.read_bytes()
    pos, channels, payload = 12, 2, b""
    while pos + 8 <= len(data):
        tag, size = data[pos:pos + 4], int.from_bytes(data[pos + 4:pos + 8], "little")
        if tag == b"fmt ":
            channels = int.from_bytes(data[pos + 10:pos + 12], "little")
        elif tag == b"data":
            payload = data[pos + 8:pos + 8 + size]
        pos += 8 + size + (size & 1)
    return np.frombuffer(payload, dtype="<i2").reshape(-1, channels)


def compare_pcm(truth: np.ndarray, decoded: np.ndarray) -> dict:
    """EF3: both are anchored to Q absolute time 0, so sample n is sample n.

    Leading digital silence that only one side has (the lead-in each decode
    acquired) is outside the comparison: it starts at the first sample
    where either side is not zero.
    """
    n = min(truth.shape[0], decoded.shape[0])
    a, b = truth[:n], decoded[:n]
    live = np.flatnonzero(np.any(a != 0, axis=1) | np.any(b != 0, axis=1))
    start = int(live[0]) if live.size else n
    differ = np.flatnonzero(np.any(a[start:] != b[start:], axis=1))
    return {"truth_samples": int(truth.shape[0]), "decoded_samples": int(decoded.shape[0]),
            "compared_from": start, "compared": n - start, "differing": int(differ.size),
            "first_difference": int(differ[0] + start) if differ.size else None,
            "verdict": "confirmed" if (differ.size == 0 and n - start > 0) else "refuted"}


SECTOR_USER_BYTES = 2048  # ECMA-130 Mode 1 user data


def sector_records(bin_path: Path) -> dict:
    """{address: user data} of the sectors decode-orc recovered.

    Its data mode writes 2048 bytes of user data per sector at the position
    of its address, and lists the addresses it could not recover, one per
    line, in `<output>.bsm` (`output_metadata`); those are left out.
    """
    data = bin_path.read_bytes()
    bsm = Path(str(bin_path) + ".bsm")
    bad = {int(x) for x in bsm.read_text().split()} if bsm.exists() else set()
    return {k: data[k * SECTOR_USER_BYTES:(k + 1) * SECTOR_USER_BYTES]
            for k in range(len(data) // SECTOR_USER_BYTES) if k not in bad}


def compare_sectors(image: bytes, first_address: int, truth: dict, decoded: dict,
                    run_in_sectors: int = RESTART_RUN_IN_SECTORS,
                    run_out: set = frozenset()) -> dict:
    """EF4: each image sector, by address, against decode-orc's decodes.

    A sector that decode-orc does not recover from the truth `.efm` either
    (those the data gap cuts) is listed, not scored. So are the
    `run_in_sectors` the truth recovers first after such a gap, the run-in
    after the restart, and the `run_out` sectors, whose CIRC de-interleave a
    stop of the stream leaves short (D7, `run_out_sectors`). Every other
    one must come back from the decoded `.efm` equal to the image, as it
    does from the truth.
    """
    count = len(image) // SECTOR_USER_BYTES
    rows = {"sectors": count, "identical": 0, "differing": [], "missing": [],
            "truth_unrecovered": [], "truth_differing": [], "run_in": [], "run_out": []}
    recovered = [truth.get(first_address + k) is not None for k in range(count)]
    # A gap: unrecovered sectors with recovered ones before them.
    run_in = set()
    for k in range(1, count):
        if recovered[k] and not recovered[k - 1] and any(recovered[:k - 1]):
            run_in |= set(range(k, min(count, k + run_in_sectors)))
    for k in range(count):
        address = first_address + k
        want = image[k * SECTOR_USER_BYTES:(k + 1) * SECTOR_USER_BYTES]
        reference = truth.get(address)
        if reference is None:
            rows["truth_unrecovered"].append(address)
            continue
        if k in run_in:
            rows["run_in"].append(address)
            continue
        if address in run_out:
            rows["run_out"].append(address)
            continue
        if reference != want:
            rows["truth_differing"].append(address)
            continue
        got = decoded.get(address)
        if got is None:
            rows["missing"].append(address)
        elif got == want:
            rows["identical"] += 1
        else:
            rows["differing"].append(address)
    ok = (not rows["differing"] and not rows["missing"] and not rows["truth_differing"]
          and rows["identical"] > 0)
    rows["verdict"] = "confirmed" if ok else "refuted"
    rows["scored"] = (count - len(rows["truth_unrecovered"]) - len(rows["truth_differing"])
                      - len(rows["run_in"]) - len(rows["run_out"]))
    rows["truth_unrecovered"] = spans(rows["truth_unrecovered"])
    for key in ("differing", "missing", "truth_differing", "run_in", "run_out"):
        rows[key] = spans(rows[key])
    return rows


def spans(addresses: list) -> str:
    """152, 153, 154, 160 → "152-154, 160"."""
    out, run = [], []
    for a in addresses:
        if run and a == run[-1] + 1:
            run.append(a)
            continue
        if run:
            out.append(f"{run[0]}-{run[-1]}" if len(run) > 1 else f"{run[0]}")
        run = [a]
    if run:
        out.append(f"{run[0]}-{run[-1]}" if len(run) > 1 else f"{run[0]}")
    return ", ".join(out) or "none"


def decode_orc_checks(truth_cvbs: Path, decoded_cvbs: Path, mode: str, out_dir: Path,
                      image: bytes | None = None, first_address: int = 0, log=None,
                      standard: str = "NTSC", truth_efm: EfmFile | None = None) -> dict:
    """EF3 (mode "audio") or EF4 (mode "data"): decode-orc on both `.efm`.

    `standard` names decode-orc's CVBS source stage (NTSC_ or PAL_CVBS_Source)
    and sets the run-in after a restart. `truth_efm`, the truth's stream,
    gives EF4's run-out before each stop (D7).
    """
    key = "ef3" if mode == "audio" else "ef4"
    if not orc_available():
        return {key: {"skipped": "orc-cli is not on PATH"}}
    ext = ".wav" if mode == "audio" else ".bin"
    outputs = {}
    for side, cvbs in (("truth", truth_cvbs), ("decoded", decoded_cvbs)):
        outputs[side] = orc_decode(cvbs, out_dir / f"{decoded_cvbs.stem}_orc_{side}{ext}", mode,
                                   log, standard)
    if mode == "audio":
        return {key: compare_pcm(read_pcm16(outputs["truth"]), read_pcm16(outputs["decoded"]))}
    sectors = RESTART_RUN_IN_SECTORS_PAL if standard == "PAL" else RESTART_RUN_IN_SECTORS
    run_out = run_out_sectors(truth_efm) if truth_efm is not None else frozenset()
    return {key: compare_sectors(image, first_address, sector_records(outputs["truth"]),
                                 sector_records(outputs["decoded"]), sectors, run_out)}


# --- Self-check (Task 6.1 acceptance) --------------------------------------------------------


PERTURB_SEED = 60908  # IEC 60908, so the seed is not a tuned value


def perturbed(t: np.ndarray, every: int = 1000) -> np.ndarray:
    """One t-value in `every`, at seeded random places, moved by one channel bit.

    Kept within T3-T11. Random places, so that error-free windows of
    ANCHOR_RUNS exist to align on, as they do in a decode.
    """
    out = t.copy()
    rng = np.random.default_rng(PERTURB_SEED)
    k = rng.choice(out.size, size=out.size // every, replace=False)
    out[k] = np.where(out[k] >= 11, out[k] - 1, out[k] + 1)
    return out


def self_check(truth: np.ndarray) -> dict:
    """The truth against itself passes; one t-value in 10³ changed raises BLER."""
    same = bler([read_frames(truth)])
    changed = perturbed(truth)
    worse = bler([read_frames(changed)])
    sample = slice(0, min(truth.size, 400_000))
    align_same = align_t_values(truth[sample], truth[sample])
    align_changed = align_t_values(truth[sample], changed[sample])
    ok = (same["erroneous"] == 0 and same["blocks"] > 0 and worse["bler"] > 0
          and align_same["error_rate"] == 0 and (align_changed["error_rate"] or 0) > 0)
    return {"truth_bler": same["bler"], "truth_blocks": same["blocks"],
            "perturbed_bler": worse["bler"], "truth_error_rate": align_same["error_rate"],
            "perturbed_error_rate": align_changed["error_rate"], "ok": bool(ok)}


# --- One comparison --------------------------------------------------------------------------


def compare(truth: EfmFile, decoded: EfmFile, standard: str = "NTSC") -> dict:
    """EF1, EF2 and EF5; `standard` sets the run-in after a restart (one video frame)."""
    run_in = run_in_frames(standard)
    t_frames = stream_frames(truth)
    d_frames = stream_frames(decoded)
    ef1 = align_t_values(truth.t_values, decoded.t_values, gaps=truth_gaps(truth))
    if ef1.get("first_truth_run") is not None:
        ef1["first_frame"] = truth.frame_of(ef1["first_truth_run"]) if truth.frames else None
        ef1["last_frame"] = truth.frame_of(max(ef1["last_truth_run"] - 1, 0)) \
            if truth.frames else None
    return {"ef1": ef1, "ef2": bler(d_frames, run_in=True, run_in_frames=run_in),
            "ef2_truth": bler(t_frames, run_in=True, run_in_frames=run_in),
            "ef5": compare_subcode(q_blocks(t_frames), q_blocks(d_frames),
                                   run_in_q(t_frames, run_in)),
            "doubted_runs": int(np.count_nonzero(decoded.doubt))}


def markdown(result: dict) -> list:
    ef1, ef2, ef5 = result["ef1"], result["ef2"], result["ef5"]
    rate = "—" if ef1.get("error_rate") is None else f"{ef1['error_rate']:.2e}"
    out = ["| # | Measurement | Result | Verdict |", "|---|---|---|---|",
           f"| EF1 | t-value errors | {ef1['substitutions']} substituted, {ef1['insertions']} "
           f"inserted, {ef1['deletions']} deleted in {ef1.get('scored_runs', 0)} runs "
           f"(rate {rate}); {ef1['settling_runs']} decoded runs before the anchor; "
           f"{len(ef1['unscored_spans'])} unscored spans"
           + "".join(f" (across the truth's restart, {x['decoded_to'] - x['decoded_from']} "
                     f"decoded runs; the decode matches again {x['reacquisition_runs']} truth "
                     f"runs after the restart)" for x in ef1["unscored_spans"]
                     if x.get("across_gap"))
           + " | reported |",
           f"| EF2 | BLER | {ef2['erroneous']} of {ef2['blocks']} blocks ({ef2['bler']:.2e}); "
           f"worst {ef2['window_blocks']}-block window {ef2['worst_10s']:.2e}; truth "
           f"{result['ef2_truth']['erroneous']} of {result['ef2_truth']['blocks']}"
           + (f"; run-in after the restart, not scored: {ef2['run_in_erroneous']} of "
              f"{ef2['run_in_blocks']}" if ef2.get("run_in_blocks") else "")
           + (f"; run-out before a stop, not scored: {ef2['run_out_erroneous']} blocks"
              if ef2.get("run_out_erroneous") else "")
           + f" | {ef2['verdict']} |",
           f"| EF5 | Subcode Q | {ef5['matched']} sections equal the truth's, "
           f"{ef5['crc_failed']} CRC failures, {ef5['unmatched']} unmatched, "
           f"{ef5['missing']} missing ({ef5['first']} to {ef5['last']})"
           + (f"; run-in after the restart, not scored: {ef5['run_in_sections']} sections, "
              f"{ef5['run_in_crc_failed']} CRC failures" if ef5.get("run_in_sections") else "")
           + f" | {ef5['verdict']} |"]
    for key, title in (("ef3", "EF3 | Digital audio (decode-orc)"),
                       ("ef4", "EF4 | Data sectors (decode-orc)")):
        r = result.get(key)
        if r is None:
            continue
        if "skipped" in r:
            out.append(f"| {title} | {r['skipped']} | skipped |")
        elif key == "ef3":
            out.append(f"| {title} | {r['compared']} stereo samples from sample "
                       f"{r['compared_from']}: {r['differing']} differ | {r['verdict']} |")
        else:
            out.append(f"| {title} | {r['identical']} of {r['scored']} sectors identical; "
                       f"differing {r['differing']}; missing {r['missing']}; not recovered "
                       f"from the truth either (listed): {r['truth_unrecovered']}; "
                       f"run-in after the restart (listed): {r.get('run_in', 'none')}; "
                       f"run-out before a stop (listed): {r.get('run_out', 'none')} "
                       f"| {r['verdict']} |")
    return out


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("truth", type=Path, nargs="?")
    parser.add_argument("decoded", type=Path, nargs="?")
    parser.add_argument("--bler", type=Path, help="BLER and subcode of one .efm only")
    parser.add_argument("--standard", choices=("ntsc", "pal"), default="ntsc",
                        help="the disc's video standard (the run-in after a restart is one "
                             "video frame of EFM)")
    parser.add_argument("--json", type=Path)
    args = parser.parse_args(argv)
    if args.bler:
        frames = stream_frames(read_efm(args.bler))
        result = {"ef2": bler(frames), "q_sections": len(q_blocks(frames))}
        print(json.dumps(result, indent=1))
        return 0 if result["ef2"]["erroneous"] == 0 else 1
    if not (args.truth and args.decoded):
        parser.error("give the truth and the decoded .efm, or --bler")
    result = compare(read_efm(args.truth), read_efm(args.decoded), args.standard.upper())
    print("\n".join(markdown(result)))
    if args.json:
        args.json.write_text(json.dumps(result, indent=1))
    return 0 if result["ef2"]["verdict"] == "confirmed" and result["ef5"]["verdict"] == "confirmed" \
        else 1


if __name__ == "__main__":
    sys.exit(main())
