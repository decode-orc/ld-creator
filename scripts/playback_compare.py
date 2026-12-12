# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Round trip of a playback: a decode against what the player read (J1-J6).

Playback-events plan Task 2.1; docs-tech/user/ntsc-round-trip-metrics.md,
"Playback events" (PAL: pal-round-trip-metrics.md, "Playback events"). The
truth is ld-creator's `<rf name>.playback.json` with the input CVBS, and,
with audio or EFM, `<rf name>.played.wav` and `<rf name>.played.efm`.
Imports nothing from ld-creator or ld-decode; ld-decode's output files are
read through their CVBS metadata, and the VBI is decoded by cvbs_compare.

    python3 -E -B scripts/playback_compare.py <truth.cvbs> <rf>.playback.json
        <decoded.cvbs> <reference_decoded.cvbs> [--json out.json]

- **J1, the field sequence.** The truth's reads (each field the spot read,
  whole or partial) and the decode's fields (two per decoded frame) are
  aligned by an edit distance: a whole read pairs with a decoded field of
  the same identity (its VBI codes) and parity (its test signals); a whole
  read left out is a missing field, a decoded field left out an invented
  one; a partial read pairs with anything or nothing. Reads before the
  first and after the last whole read paired are the decoder's start and
  end, reported.
- **J2, whole-field content.** L1-P1 on each paired whole programme read
  against the same field of the reference's decode (the same programme on
  the same disc read forward), on the field's own lines.
- **J3, recovery.** The lines from each splice until ten lines in a row
  are within the line threshold of the reference's decode.
- **J4, the VBI.** V1-V3 on each paired whole read, against the truth, on
  the field's own lines.
- **J5, analogue audio** and **J6, EFM** (`audio_checks`, `efm_checks`):
  each segment of play away from its splices against the played truth.

Signal-loss plan, Phase 3 (metrics document, "Signal loss and artefacts"):
a read the truth marks off the track (`on_track` false) is disturbed, and
pairs like a partial read; a decoded field beside one lies in the
disturbance and is not invented. **J7** counts the whole reads on the track
from the end of each disturbance to the first one decoded right, and **J8**
places the decode's first field and ld-find-start's result against the
truth's first programme read.
"""

from __future__ import annotations

import argparse
import copy
import json
import math
import shutil
import sqlite3
import sys
from dataclasses import dataclass, field
from pathlib import Path

import numpy as np

import audio_compare as ac
import cvbs_compare as cc
import cvbs_compare_pal as ccp
import efm_compare as ec

# ---------------------------------------------------------------------------
# The fields of a frame (metrics document, "Playback events", "Alignment")
# ---------------------------------------------------------------------------


@dataclass(frozen=True)
class Layout:
    """Where a standard's fields, codes and test signals are in a frame."""
    name: str
    lines: tuple  # (field 1 lines, field 2 lines); the shared half line left out
    codes: tuple  # per field: the biphase code lines, then the FM code line (NTSC)
    parity: tuple  # per field: a test-signal line that differs between the fields
    line_threshold: float  # J3: DO4's ±1 IRE (NTSC), ±7 mV (PAL)
    active: tuple  # J3's window, µs from 0H

    def field_of_line(self, line: int) -> int | None:
        return next((f + 1 for f in range(2) if line in self.lines[f]), None)


NTSC = Layout("NTSC", (frozenset(range(1, 263)), frozenset(range(264, 526))),
              ((16, 17, 18, 10), (279, 280, 281, 273)), (cc.COMPOSITE_LINE, cc.COMBINATION_LINE),
              1.0, cc.ACTIVE)
PAL = Layout("PAL", (frozenset(range(1, 313)), frozenset(range(314, 626))),
             ((16, 17, 18), (329, 330, 331)), (ccp.LINE_19, ccp.LINE_332), ccp.LEVEL_MV,
             ccp.ACTIVE)
# IEC 60857 and IEC 60856 §10.1.1 and §10.1.2: the lead-in and lead-out codes.
LEAD_IN_CODE, LEAD_OUT_CODE = 0x88FFFF, 0x80EEEE
RECOVERED_LINES = 10  # J3: ten lines in a row within the threshold
LINE_TIME_ROUNDING_S = 1e-9  # a splice's line time below this is at the line's 0H
PARITY_WINDOW_US = (12.0, 60.0)  # the test signals' part of the line


def layout_of(cvbs) -> Layout:
    return PAL if getattr(cvbs, "standard", "NTSC") == "PAL" else NTSC


def line_samples(lay: Layout, frame: np.ndarray, line: int, t0: float, t1: float) -> np.ndarray:
    if lay is PAL:
        return frame[ccp.window(line, t0, t1, False)]
    return frame[cc.row(line), cc.window(t0, t1, whole_cycles=False)]


def field_codes(lay: Layout, frame: np.ndarray, f: int) -> tuple:
    """The codes on field f's lines, in Layout.codes order (None: not decoded)."""
    out = []
    for ln in lay.codes[f - 1]:
        if lay is PAL:
            out.append(ccp.decode_biphase(frame, ln))
        elif ln in cc.FM_LINES:
            fm = cc.decode_fm(frame[cc.row(ln)])
            out.append(None if fm is None else (fm.field_one, fm.number))
        else:
            out.append(cc.decode_biphase(frame[cc.row(ln)]))
    return tuple(out)


def identity_matches(decoded: tuple, truth: tuple) -> bool:
    """A decoded field's codes match a read's: a code not decoded matches any
    value, and at least one code is decoded and equal."""
    return (all(d is None or d == t for d, t in zip(decoded, truth))
            and any(d is not None and d == t for d, t in zip(decoded, truth)))


def field_parity(lay: Layout, frame: np.ndarray, slot: int, reference: np.ndarray) -> int:
    """The field whose test signal the slot's field carries (1 or 2).

    The slot's own test-signal line is compared with the reference frame's
    field 1 and field 2 lines; when those are the same (a programme without
    test signals) the slot's parity stands.
    """
    def luma(line, source):
        # The mean of each 4 samples at 4fsc cancels the subcarrier, whose
        # phase on a line changes from frame to frame (PAL's 8-field
        # sequence, NTSC's 4-field one).
        x = line_samples(lay, source, line, *PARITY_WINDOW_US)
        x = x[:x.size // 4 * 4]
        return x.reshape(-1, 4).mean(axis=1)

    mine = luma(lay.parity[slot - 1], frame)
    ones, twos = luma(lay.parity[0], reference), luma(lay.parity[1], reference)
    n = min(mine.size, ones.size, twos.size)
    apart = float(np.mean(np.abs(ones[:n] - twos[:n])))
    if apart < lay.line_threshold:
        return slot
    d1 = float(np.mean(np.abs(mine[:n] - ones[:n])))
    d2 = float(np.mean(np.abs(mine[:n] - twos[:n])))
    return 1 if d1 <= d2 else 2


# ---------------------------------------------------------------------------
# The truth's reads and the decode's fields
# ---------------------------------------------------------------------------


@dataclass
class Read:
    index: int
    frame: int  # the input file's frame
    field: int
    whole: bool
    first_rf_sample: int
    end_rf_sample: int
    codes: tuple = ()
    programme: bool = False
    # Signal-loss plan, Phase 3: false when the truth marks any part of the
    # read as off the track, out of focus or off speed (a disturbance).
    on_track: bool = True

    @property
    def disturbed(self) -> bool:
        return not self.on_track

    @property
    def judged(self) -> bool:
        """A whole read on the track: J1 requires it, J2 and J4 judge it."""
        return self.whole and self.on_track


@dataclass
class DecodedField:
    frame: int  # the decoded frame
    slot: int  # 1 or 2: its place in the frame
    codes: tuple
    parity: int


def read_truth(path) -> dict:
    return json.loads(Path(path).read_text())


def is_programme(lay: Layout, frame: np.ndarray) -> bool:
    """A frame of the programme area: a biphase code on either field, and no
    lead-in or lead-out code (§10.1.1, §10.1.2). Field 2 of a CAV frame may
    carry no biphase code of its own, so the frame decides."""
    biphase = [c for f in (1, 2) for c in field_codes(lay, frame, f)[:3] if c is not None]
    return bool(biphase) and not any(c in (LEAD_IN_CODE, LEAD_OUT_CODE) for c in biphase)


def truth_reads(lay: Layout, truth, playback: dict) -> list:
    reads = []
    codes_of, programme_of = {}, {}
    for i, r in enumerate(playback["fields"]):
        key = (r["frame"], r["field"])
        if key not in codes_of:
            codes_of[key] = field_codes(lay, truth.frame(r["frame"]), r["field"])
        if r["frame"] not in programme_of:
            programme_of[r["frame"]] = is_programme(lay, truth.frame(r["frame"]))
        reads.append(Read(i, r["frame"], r["field"], bool(r["whole"]), r["first_rf_sample"],
                          r["end_rf_sample"], codes_of[key], programme_of[r["frame"]],
                          bool(r.get("on_track", True))))
    return reads


def decoded_fields(lay: Layout, decoded, reference_frame: np.ndarray, offset: float = 0.0) -> list:
    out = []
    for d in range(decoded.frame_count):
        frame = decoded.frame(d) + offset
        for slot in (1, 2):
            out.append(DecodedField(d, slot, field_codes(lay, frame, slot),
                                    field_parity(lay, frame, slot, reference_frame)))
    return out


# ---------------------------------------------------------------------------
# J1: the alignment
# ---------------------------------------------------------------------------


def pairs_with(read: Read, d: DecodedField) -> bool:
    if not read.judged:
        return True
    return d.parity == read.field and identity_matches(d.codes, read.codes)


def align(reads: list, fields: list) -> dict:
    """The edit-distance alignment of J1.

    Returns the pairs (read index, decoded field index), the missing whole
    reads and the invented decoded fields within the judged span, and the
    reads before and after it. A disturbed read pairs like a partial one; a
    decoded field left out beside a disturbed read costs less than an
    invented one and is counted in a disturbance (metrics document, "Signal loss
    and artefacts", "Alignment").
    """
    n, m = len(reads), len(fields)
    big = 1 << 30
    # A missing read costs 2 and an invented field 3, so that a decode with
    # fewer fields than the reads is explained by missing reads, not by
    # leaving the trailing reads as the decoder's end and inventing fields.
    missing_cost, invented_cost = 2, 3
    # A field left out beside a disturbed read lies in the disturbance. It
    # costs less than an invented field, but more than a pair, so that a
    # field that can pair (with a disturbed read too) does.
    disturbance_cost = 1
    # cost[i][j]: reads[:i] against fields[:j]; leading reads are free (the
    # decoder's start), trailing reads too (its end), taken at the end.
    cost = np.full((n + 1, m + 1), big, dtype=np.int64)
    move = np.zeros((n + 1, m + 1), dtype=np.int8)  # 1 pair, 2 skip read, 3 skip field
    # beside[i]: a decoded field placed after reads[:i] lies beside a
    # disturbed read (the last read before it or the next after it).
    beside = [(i > 0 and reads[i - 1].disturbed) or (i < n and reads[i].disturbed)
              for i in range(n + 1)]
    cost[:, 0] = 0
    move[1:, 0] = 2
    for j in range(1, m + 1):
        cost[0, j] = cost[0, j - 1] + (disturbance_cost if beside[0] else invented_cost)
        move[0, j] = 3
    for i in range(1, n + 1):
        r = reads[i - 1]
        skip_read = missing_cost if r.judged else 0
        skip_field = disturbance_cost if beside[i] else invented_cost
        for j in range(1, m + 1):
            best, how = big, 0
            if pairs_with(r, fields[j - 1]):
                best, how = cost[i - 1, j - 1], 1
            c = cost[i - 1, j] + skip_read
            if c < best:
                best, how = c, 2
            c = cost[i, j - 1] + skip_field
            if c < best:
                best, how = c, 3
            cost[i, j], move[i, j] = best, how
    i = int(np.argmin(cost[:, m]))  # trailing reads are free
    pairs, skipped_reads, invented, disturbance = [], [], [], []
    trailing = list(range(i, n))
    j = m
    while i > 0 or j > 0:
        how = move[i, j]
        if how == 1:
            pairs.append((i - 1, j - 1))
            i, j = i - 1, j - 1
        elif how == 2:
            skipped_reads.append(i - 1)
            i -= 1
        else:
            (disturbance if beside[i] else invented).append(j - 1)
            j -= 1
    pairs.reverse()
    whole_paired = [r for r, _ in pairs if reads[r].judged]
    if not whole_paired:
        return {"pairs": pairs, "first": None, "last": None, "missing": [],
                "invented": sorted(invented), "in_disturbance": sorted(disturbance),
                "before": [], "after": trailing, "span_reads": 0}
    first, last = whole_paired[0], whole_paired[-1]
    missing = sorted(r for r in skipped_reads if first < r < last and reads[r].judged)
    before = sorted(r for r in skipped_reads if r < first) + \
        [r for r, _ in pairs if r < first]
    after = sorted(set(trailing) | {r for r in skipped_reads if r > last}
                   | {r for r, _ in pairs if r > last})
    paired_fields = {d for r, d in pairs}
    span_first = next(d for r, d in pairs if r == first)
    span_last = next(d for r, d in pairs if r == last)
    # A decoded field that pairs with no read is invented wherever it is:
    # only the reads before and after the span are the decoder's start and end.
    return {"pairs": pairs, "first": first, "last": last, "missing": missing,
            "invented": sorted(invented),
            "invented_outside_span": sorted(j for j in invented
                                            if not span_first < j < span_last),
            "in_disturbance": sorted(disturbance),
            "before": sorted(set(before)), "after": after,
            "span_reads": sum(1 for r in reads[first:last + 1] if r.judged),
            "unpaired_fields": m - len(paired_fields)}


def describe_read(r: Read) -> str:
    notes = ("" if r.whole else ", partial") + ("" if r.on_track else ", disturbed")
    return f"read {r.index} (frame {r.frame} field {r.field}{notes})"


def j1_summary(reads: list, fields: list, a: dict) -> dict:
    span = a["span_reads"]
    paired = span - len(a["missing"])
    ok = span > 0 and not a["missing"] and not a["invented"]
    paired_reads = {r for r, _ in a["pairs"]}
    return {"whole_reads_in_span": span, "paired": paired,
            "share": (paired / span) if span else None,
            "missing": [describe_read(reads[r]) for r in a["missing"]],
            "invented": [f"decoded frame {fields[j].frame} field {fields[j].slot}"
                         for j in a["invented"]],
            # Signal-loss plan, Phase 3: the decoded fields that lie in a
            # disturbance, paired with a disturbed read or beside one.
            "disturbed_reads": sum(1 for r in reads if r.disturbed),
            "in_disturbance": len(a.get("in_disturbance", []))
            + sum(1 for r in paired_reads if reads[r].disturbed),
            "reads_before": len(a["before"]), "reads_after": len(a["after"]),
            "first_paired": describe_read(reads[a["first"]]) if a["first"] is not None else None,
            "verdict": "confirmed" if ok else ("no data" if not span else "refuted")}


# ---------------------------------------------------------------------------
# J2-J4
# ---------------------------------------------------------------------------


def reference_frames(lay: Layout, truth, reference) -> dict:
    """{input frame: the reference decode's frame}.

    A reference frame is paired with the one input frame whose field 1 codes
    its own match (identity_matches); frames whose codes several input
    frames share (the lead-in's, the lead-out's) are not paired.
    """
    codes = {}
    for t in range(truth.frame_count):
        codes.setdefault(field_codes(lay, truth.frame(t), 1), []).append(t)
    out = {}
    for d in range(reference.frame_count):
        mine = field_codes(lay, reference.frame(d), 1)
        found = [ts for key, ts in codes.items() if identity_matches(mine, key)]
        if len(found) == 1 and len(found[0]) == 1:
            out.setdefault(found[0][0], d)
    return out


def _metric_tables(lay: Layout):
    return (ccp.metric_table() if lay is PAL else cc.metric_table())


def _measure(lay: Layout):
    return ccp.measure_pair if lay is PAL else cc.measure_pair


VBI_KEYS = ("V1", "V2", "V3")


def empty_like(table: dict) -> dict:
    """The same measurements with no values: one field's, added to the
    table only when all of them could be made."""
    out = {}
    for k, m in table.items():
        one = copy.copy(m)
        one.values = []
        out[k] = one
    return out


def table_verdict(table: dict, unmeasured=()) -> str:
    """Refuted when a judged measurement is outside its threshold or a field
    could not be measured; no data when no judged measurement has a value. A
    measurement with no value (one whose line no read carries) is not judged."""
    summaries = [m.summary() for m in table.values() if m.threshold is not None]
    if unmeasured or any(s["verdict"] == "refuted" for s in summaries):
        return "refuted"
    if not any(s["count"] for s in summaries):
        return "no data"
    return "confirmed"


def content_and_vbi(lay: Layout, truth, decoded, reference, reads, fields, a, ref_of: dict,
                    offset: float = 0.0, from_rf_sample: int | None = None) -> dict:
    """J2 (against the reference's decode, on the reads from `from_rf_sample`,
    the first splice, on) and J4 (against the truth, on every paired read)."""
    j2, j4 = _metric_tables(lay), _metric_tables(lay)
    measure = _measure(lay)
    notes, unmeasured = [], []
    no_reference = []
    # J7: whether each read measured is right, by J2 where it is judged
    # and by J4 otherwise (read index: {"j2": bool | None, "j4": bool}).
    per_read = {}
    for r_i, f_i in a["pairs"]:
        r, d = reads[r_i], fields[f_i]
        if not r.judged or r_i < a["first"] or r_i > a["last"]:
            continue
        lines = lay.lines[r.field - 1]
        if d.slot != r.field:
            notes.append(f"{describe_read(r)}: decoded in slot {d.slot}")
            continue
        label = f"read {r.index}"
        frame = decoded.frame(d.frame) + offset
        one = empty_like(j4)
        measure(label, truth.frame(r.frame), frame, one, False, lines)
        for k, m in one.items():
            j4[k].values += m.values
        per_read[r_i] = {"j2": None, "j4": within(one, VBI_KEYS)}
        if not r.programme or from_rf_sample is None or r.first_rf_sample < from_rf_sample:
            continue
        if r.frame not in ref_of:
            no_reference.append(r.index)
            continue
        one = empty_like(j2)
        try:
            measure(label, reference.frame(ref_of[r.frame]), frame, one, True, lines)
        except (ArithmeticError, IndexError, ValueError) as e:
            unmeasured.append((label, f"{type(e).__name__}: {e}"))
            continue
        for k, m in one.items():
            if k not in VBI_KEYS:
                j2[k].values += m.values
        per_read[r_i]["j2"] = within(one, [k for k in one if k not in VBI_KEYS])
    for k in VBI_KEYS:
        j2.pop(k, None)
    j4 = {k: m for k, m in j4.items() if k in VBI_KEYS and m.values}
    return {"j2": {"metrics": [m.summary() for m in j2.values()],
                   "verdict": table_verdict(j2, unmeasured),
                   "unmeasured": unmeasured, "no_reference": no_reference},
            "j4": {"metrics": [m.summary() for m in j4.values()], "verdict": table_verdict(j4)},
            "notes": notes, "per_read": per_read}


def within(table: dict, keys) -> bool:
    """Every judged measurement of `keys` with a value within its threshold."""
    return all(abs(x) <= table[k].threshold for k in keys
               if k in table and table[k].threshold is not None for _, x in table[k].values)


# ---------------------------------------------------------------------------
# J7 and J8: recovery after a disturbance, and the start
# ---------------------------------------------------------------------------

RECOVERY_SEARCH_READS = 20  # J7: reads searched after a disturbance
START_KINDS = ("focus", "no_signal", "run_up")  # J8: the disturbances of a start-up


def disturbance_groups(playback: dict) -> list:
    """The truth's disturbances, overlapping or touching ones merged: (first
    RF sample, end RF sample, kinds in order of start)."""
    spans = sorted((d["first_rf_sample"], d["end_rf_sample"], d["kind"])
                   for d in playback.get("disturbances", []))
    groups = []
    for a, b, kind in spans:
        if groups and a <= groups[-1][1]:
            g = groups[-1]
            groups[-1] = (g[0], max(g[1], b), g[2] + ([kind] if kind not in g[2] else []))
        else:
            groups.append((a, b, [kind]))
    return groups


def recovery_after_disturbances(reads: list, a: dict, per_read: dict, playback: dict) -> list:
    """J7: for each disturbance, the whole reads on the track from its end
    up to the first that is paired and right (metrics document, "Signal loss
    and artefacts", "Measurements")."""
    paired = {r for r, _ in a["pairs"]}
    out = []
    for first, end, kinds in disturbance_groups(playback):
        after = [r for r in reads if r.judged and r.first_rf_sample >= end]
        row = {"first_rf_sample": first, "end_rf_sample": end, "kinds": kinds, "fields": None}
        if not after:
            out.append({**row, "note": "no whole read on the track after it"})
            continue
        for k, r in enumerate(after[:RECOVERY_SEARCH_READS]):
            right = per_read.get(r.index, {})
            ok = right.get("j2") if right.get("j2") is not None else right.get("j4")
            if r.index in paired and ok:
                row.update(fields=k, read=describe_read(r))
                break
        out.append({**row, "note": None if row["fields"] is not None else
                    f"not within {min(len(after), RECOVERY_SEARCH_READS)} reads"})
    return out


def read_at_sample(reads: list, sample: int) -> Read | None:
    """The read whose RF samples hold `sample`."""
    return next((r for r in reads if r.first_rf_sample <= sample < r.end_rf_sample), None)


def start_of_decode(reads: list, fields: list, a: dict, playback: dict,
                    find_start_sample: int | None = None) -> dict:
    """J8: the truth's first whole read on the track and its first
    programme read, against the decode's first field and ld-find-start's
    sample, each in fields from the first programme read."""
    field_samples = playback["field_period_s"] * playback["rf_sample_rate_hz"]
    on_track = next((r for r in reads if r.judged), None)
    programme = next((r for r in reads if r.judged and r.programme), None)
    origin = programme or on_track

    def place(r: Read | None) -> dict | None:
        if r is None:
            return None
        out = {"read": describe_read(r), "first_rf_sample": r.first_rf_sample}
        if origin is not None:
            out["fields_from_programme"] = round(
                (r.first_rf_sample - origin.first_rf_sample) / field_samples, 2)
        return out

    first = None
    if fields:
        by_field = {f: r for r, f in a["pairs"]}
        if 0 in by_field:
            first = {**place(reads[by_field[0]]), "how": "paired"}
        else:
            # The read the alignment places it beside: the first read paired
            # after it, less one.
            later = sorted(r for r, f in a["pairs"])
            nearest = reads[max(later[0] - 1, 0)] if later else None
            how = ("in a disturbance" if 0 in a.get("in_disturbance", []) else "invented")
            first = {**(place(nearest) or {}), "how": how}
    out = {"first_on_track": place(on_track), "first_programme": place(programme),
           "decode_first_field": first}
    if find_start_sample is not None:
        r = read_at_sample(reads, find_start_sample)
        out["find_start"] = {"sample": find_start_sample, **(place(r) or {}),
                             "on_track": None if r is None else r.on_track}
        if origin is not None:
            out["find_start"]["fields_from_programme"] = round(
                (find_start_sample - origin.first_rf_sample) / field_samples, 2)
    return out


def recovery(lay: Layout, decoded, reference, reads, fields, a, ref_of: dict, playback: dict,
             offset: float = 0.0) -> list:
    """J3: for each splice, the lines until RECOVERED_LINES in a row match."""
    paired = {r: f for r, f in a["pairs"]}
    out = []
    for s in playback["splices"]:
        fr, to = s["from"], s["to"]
        # The reads either side of the splice.
        before = next((r for r in reversed(reads) if r.end_rf_sample <= s["rf_sample"]), None)
        after = next((r for r in reads if r.first_rf_sample >= s["rf_sample"]), None)
        row = {"rf_sample": s["rf_sample"], "kind": s["kind"], "tracks": s["tracks"],
               "from": fr, "to": to}
        mid_field = before is not None and not before.whole
        start_read = before if mid_field else after
        if start_read is None or start_read.index not in paired:
            start_read = after if mid_field else None
        if start_read is None or start_read.index not in paired:
            out.append({**row, "lines": None, "note": "the field is not in the decode"})
            continue
        d = fields[paired[start_read.index]]
        # A jump within a line leaves that line mixed; one at its 0H (to
        # rounding) does not.
        first = fr["line"] + (1 if fr["line_time_s"] > LINE_TIME_ROUNDING_S else 0)
        shift = to["line"] - fr["line"]
        # A jump that does not land on the same line (CLV) makes the field
        # longer or shorter. A decoder may carry the lines on in sequence
        # (decoded line L is the line read, L + shift) or place each at its
        # own number in the picture (L); either counts as recovered.
        sequence = []  # (decoded frame, decoded line, reference frame, reference lines)
        if to["frame"] in ref_of:
            for line in sorted(lay.lines[d.slot - 1]):
                if line < first:
                    continue
                own = [line + s for s in dict.fromkeys((shift, 0))
                       if (line + s) in lay.lines[d.slot - 1]]
                if own:
                    sequence.append((d.frame, line, ref_of[to["frame"]], own))
        # On into the next whole read's field.
        nxt = next((r for r in reads if r.index > start_read.index and r.whole
                    and r.index in paired), None)
        if nxt is not None and nxt.frame in ref_of:
            dn = fields[paired[nxt.index]]
            for line in sorted(lay.lines[dn.slot - 1]):
                sequence.append((dn.frame, line, ref_of[nxt.frame], [line]))
        if not sequence:
            out.append({**row, "lines": None, "note": "no reference field"})
            continue
        good, placed = [], []
        for df, dl, rf_, rls in sequence:
            x = line_samples(lay, decoded.frame(df) + offset, dl, *lay.active)
            match = None
            for rl in rls:
                y = line_samples(lay, reference.frame(rf_), rl, *lay.active)
                n = min(x.size, y.size)
                if math.sqrt(float(np.mean((x[:n] - y[:n]) ** 2))) <= lay.line_threshold:
                    match = rl - dl
                    break
            good.append(match is not None)
            placed.append(match)
        run, found = 0, None
        for k, g in enumerate(good):
            run = run + 1 if g else 0
            if run == RECOVERED_LINES:
                found = k - RECOVERED_LINES + 1
                break
        placement = None
        if found is not None and shift != 0 and sequence[found][0] == d.frame:
            placement = "in sequence" if placed[found] == shift else "at its own number"
        out.append({**row, "lines": found, "first_line": first, "placement": placement,
                    "note": None if found is not None else "not within the field and the next"})
    return out


# ---------------------------------------------------------------------------
# The whole comparison
# ---------------------------------------------------------------------------


@dataclass
class Result:
    j1: dict
    j2: dict
    j3: list
    j4: dict
    notes: list = field(default_factory=list)
    alignment: dict = field(default_factory=dict)
    j7: list = field(default_factory=list)
    j8: dict = field(default_factory=dict)

    def verdict(self) -> str:
        """J1, J2 and J4. J2 is not judged on a run without a splice (a
        start, a lead-in or lead-out read), which J1 and J4 judge alone."""
        judged = [self.j1["verdict"], self.j2["verdict"], self.j4["verdict"]]
        if "refuted" in judged:
            return "refuted"
        if self.j1["verdict"] == "no data" or self.j4["verdict"] == "no data":
            return "no data"
        return "confirmed"

    def to_json(self) -> dict:
        return {"verdict": self.verdict(), "j1": self.j1, "j2": self.j2, "j3": self.j3,
                "j4": self.j4, "j7": self.j7, "j8": self.j8, "notes": self.notes,
                "pairs": self.alignment.get("pairs", [])}


def compare(truth, playback: dict, decoded, reference, offset: float = 0.0,
            find_start_sample: int | None = None) -> Result:
    """J1-J4, J7 and J8 of a decode. `offset` is added to every decoded
    sample (the comparator's own check); `find_start_sample` is
    ld-find-start's first decoded field, for J8."""
    lay = layout_of(truth)
    reads = truth_reads(lay, truth, playback)
    sample_frame = truth.frame(reads[0].frame)
    fields = decoded_fields(lay, decoded, sample_frame, offset)
    a = align(reads, fields)
    ref_of = reference_frames(lay, truth, reference)
    j1 = j1_summary(reads, fields, a)
    # J8 judges a player's start: a run-up or a focus path at the start.
    starting = any(d["kind"] in START_KINDS for d in playback.get("disturbances", []))
    j8 = (start_of_decode(reads, fields, a, playback, find_start_sample)
          if starting or find_start_sample is not None else {})
    if a["first"] is None:
        empty = {"metrics": [], "verdict": "no data"}
        return Result(j1, empty, [], empty, ["no whole read is paired"], a, [], j8)
    splices = playback.get("splices", [])
    first_splice = min((s["rf_sample"] for s in splices), default=None)
    cv = content_and_vbi(lay, truth, decoded, reference, reads, fields, a, ref_of, offset,
                         first_splice)
    if first_splice is None:
        # A run without a splice is a forward read, which the baselines judge.
        cv["j2"] = {"metrics": [], "verdict": "not judged"}
    j3 = recovery(lay, decoded, reference, reads, fields, a, ref_of, playback, offset)
    j7 = recovery_after_disturbances(reads, a, cv["per_read"], playback)
    return Result(j1, cv["j2"], j3, cv["j4"], cv["notes"], a, j7, j8)


def markdown(result: Result) -> list:
    j1 = result.j1
    out = ["| # | Measurement | Result | Verdict |", "|---|---|---|---|"]
    share = "—" if j1["share"] is None else f"{100 * j1['share']:.1f} %"
    disturbed = (f"; {j1['in_disturbance']} in a disturbance ({j1['disturbed_reads']} "
                 "disturbed reads)" if j1.get("disturbed_reads") else "")
    out.append(f"| J1 | Field sequence | {j1['paired']} of {j1['whole_reads_in_span']} whole "
               f"reads paired ({share}); {len(j1['invented'])} invented{disturbed}; "
               f"{j1['reads_before']} reads before the first paired, {j1['reads_after']} "
               f"after the last | {j1['verdict']} |")
    for key, part in (("J2", result.j2), ("J4", result.j4)):
        if part["verdict"] == "not judged":
            out.append(f"| {key} | Whole-field content | no splice: a forward read, which the "
                       "baselines judge | not judged |")
            continue
        bad = [s["key"] for s in part["metrics"] if s["verdict"] in ("refuted", "no data")
               and s["threshold"] is not None]
        counted = max((s["count"] for s in part["metrics"]), default=0)
        text = f"{counted} values per measurement at most" + (
            f"; outside: {', '.join(bad)}" if bad else "")
        out.append(f"| {key} | {'Whole-field content' if key == 'J2' else 'VBI'} | {text} | "
                   f"{part['verdict']} |")
    lines = [r["lines"] for r in result.j3]
    known = [x for x in lines if x is not None]
    text = (f"{len(result.j3)} splices; lines to recover {min(known)}–{max(known)}"
            if known else f"{len(result.j3)} splices")
    if len(known) < len(lines):
        text += f"; {len(lines) - len(known)} not measured or not recovered"
    out.append(f"| J3 | Recovery | {text} | reported |")
    for g in result.j7:
        text = (f"{g['fields']} fields to {g['read']}" if g["fields"] is not None
                else g["note"])
        out.append(f"| J7 | Recovery after {', '.join(g['kinds'])} (RF samples "
                   f"{g['first_rf_sample']}–{g['end_rf_sample']}) | {text} | reported |")
    if result.j8:
        out.append(f"| J8 | Start | {start_text(result.j8)} | reported |")
    return out


def start_text(j8: dict) -> str:
    def where(p):
        if not p:
            return "none"
        at = p.get("fields_from_programme")
        return f"{p.get('read', 'no read')}" + ("" if at is None else f", {at:+.2f} fields")
    parts = [f"first on the track: {where(j8.get('first_on_track'))}",
             f"first programme read: {where(j8.get('first_programme'))}"]
    first = j8.get("decode_first_field")
    if first is not None:
        parts.append(f"decode's first field: {where(first)} ({first['how']})")
    if "find_start" in j8:
        parts.append(f"ld-find-start: sample {j8['find_start']['sample']}, "
                     f"{where(j8['find_start'])}")
    return "; ".join(parts)


# ---------------------------------------------------------------------------
# J5: analogue audio
# ---------------------------------------------------------------------------

AUDIO_RATE_HZ = ac.AUDIO_RATE_HZ
SPLICE_WINDOW_S = 5e-3  # DO5's distance from a defect
SEARCH_S = 2e-3  # the decode's delay, about the first field's placement
PEAK_TIE = 0.01  # correlation peaks this close to the highest are equal (a tone)
REFINE_SAMPLES = 2  # each segment, about the decode's delay
SIGNAL_DBFS = -40.0  # a channel with signal in a segment


def _fractional_peak(c: np.ndarray, k: int) -> float:
    if 0 < k < c.size - 1:
        a, b, d = c[k - 1], c[k], c[k + 1]
        den = a - 2 * b + d
        if den:
            return k + 0.5 * (a - d) / den
    return float(k)


def audio_checks(played: np.ndarray, decoded: np.ndarray, playback: dict, decode_start_s: float,
                 gain_db: float = ac.LD_DECODE_GAIN_DB) -> dict:
    """J5. `decode_start_s`: the playback time of the decode's sample 0.

    The decode's audio is synchronous to its frames, so it has one delay: the
    peak of the segments' interiors' (SPLICE_WINDOW_S from their ends)
    cross-correlation summed over segments, within SEARCH_S of where the
    first decoded field puts it. A tone repeats, so of the peaks within
    PEAK_TIE of the highest the nearest to that place is taken. Each segment
    is then found within REFINE_SAMPLES of that delay, moved there by an
    exact FFT shift, and fitted per channel with signal: gain (judged against
    AU1's) and residual (flagged above AU3's -60 dB). Within SPLICE_WINDOW_S
    of each splice, the residual's peak is reported against the segment's
    residual rms.
    """
    rate = AUDIO_RATE_HZ
    search = int(round(SEARCH_S * rate))
    lag0 = int(round(-decode_start_s * rate))
    windows = {}
    for k, seg in enumerate(playback["segments"]):
        # The interior, within the decode (which starts after the first reads).
        a = max(int(math.ceil((seg["start_s"] + SPLICE_WINDOW_S) * rate)), search - lag0)
        b = min(int(math.floor((seg["end_s"] - SPLICE_WINDOW_S) * rate)),
                decoded.shape[0] - search - lag0)
        if b - a >= rate // 100:
            windows[k] = (a, b)
    offsets = np.arange(-search, search + 1)
    total = np.zeros((offsets.size, played.shape[1]))
    for a, b in windows.values():
        p = played[a:b]
        for i, x in enumerate(offsets):
            total[i] += np.sum(decoded[a + lag0 + x:b + lag0 + x] * p, axis=0)
    score = np.sum(np.abs(total), axis=1)
    common = None
    if windows and score.max() > 0:
        near = np.flatnonzero(score >= (1 - PEAK_TIE) * score.max())
        common = lag0 + int(offsets[near[np.argmin(np.abs(offsets[near]))]])
    rows, splices = [], []
    for k, seg in enumerate(playback["segments"]):
        if k not in windows or common is None:
            rows.append({"segment": k, "note": "too short or outside the decode"})
            continue
        a, b = windows[k]
        p = played[a:b]
        lags = np.arange(common - REFINE_SAMPLES, common + REFINE_SAMPLES + 1)
        cs = np.array([float(np.sum(np.abs(np.sum(decoded[a + x:b + x] * p, axis=0))))
                       for x in lags])
        lag = float(lags[0]) + _fractional_peak(cs, int(np.argmax(cs)))
        whole = int(math.floor(lag))
        frac = lag - whole
        span = decoded[a + whole - 1:b + whole + 1]
        shifted = ac.fft_shift(span, -frac)[1:-1]
        channels = []
        for c in range(p.shape[1]):
            x, y = p[:, c], shifted[:, c]
            rms = math.sqrt(float(np.mean(x ** 2)))
            if rms <= 0 or 20 * math.log10(rms) < SIGNAL_DBFS:
                channels.append({"channel": ac.CHANNELS[c], "signal": False})
                continue
            g = float(np.dot(x, y) / np.dot(x, x))
            residual = y - g * x
            level = 20 * math.log10(abs(g))
            res_db = 20 * math.log10(max(math.sqrt(float(np.mean(residual ** 2))), 1e-12)
                                     / (abs(g) * rms))
            channels.append({"channel": ac.CHANNELS[c], "signal": True, "gain_db": level,
                             "error_db": level - gain_db, "residual_db": res_db,
                             "judged": "confirmed" if abs(level - gain_db) <= ac.AU1_TOLERANCE_DB
                             else "refuted", "polarity": "+" if g > 0 else "-"})
        rows.append({"segment": k, "start_s": seg["start_s"], "end_s": seg["end_s"],
                     "delay_samples": lag - lag0, "channels": channels})
        # The splice at this segment's start: the residual's peak within the
        # window, against the segment's residual rms.
        if k == 0:
            continue
        s0 = int(round((seg["start_s"] - SPLICE_WINDOW_S) * rate))
        s1 = int(round((seg["start_s"] + SPLICE_WINDOW_S) * rate))
        if s0 + whole < 0 or s1 + whole > decoded.shape[0]:
            continue
        peaks = []
        for ch in channels:
            if not ch.get("signal"):
                continue
            c = ac.CHANNELS.index(ch["channel"])
            g = 10 ** (ch["gain_db"] / 20) * (1 if ch["polarity"] == "+" else -1)
            residual = decoded[s0 + whole:s1 + whole, c] - g * played[s0:s1, c]
            floor = abs(g) * math.sqrt(float(np.mean(p[:, c] ** 2))) \
                * 10 ** (ch["residual_db"] / 20)
            peaks.append({"channel": ch["channel"],
                          "peak_over_rms_db": 20 * math.log10(
                              max(float(np.max(np.abs(residual))), 1e-12) / max(floor, 1e-12))})
        splices.append({"at_s": seg["start_s"], "peaks": peaks})
    judged = [c["judged"] for r in rows for c in r.get("channels", []) if c.get("signal")]
    verdict = "no data" if not judged else ("confirmed" if all(j == "confirmed" for j in judged)
                                            else "refuted")
    flagged = [c["residual_db"] for r in rows for c in r.get("channels", [])
               if c.get("signal") and c["residual_db"] > ac.AUDIO_FLAG_DB]
    return {"segments": rows, "splices": splices, "verdict": verdict,
            "residual_flagged": len(flagged)}


# ---------------------------------------------------------------------------
# J6: EFM
# ---------------------------------------------------------------------------


def locate_segments(played: np.ndarray, decoded: np.ndarray, playback: dict) -> list:
    """Each segment's first run in the decoded stream, or None.

    A window of ec.ANCHOR_RUNS runs from the middle of the segment's played
    t-values is found in the decode, searching onwards from the previous
    segment's place.
    """
    index = ec.Index.build(decoded.astype(np.uint8))
    out, lo = [], 0
    for seg in playback["segments"]:
        a, b = seg.get("first_played_t_value", 0), seg.get("end_played_t_value", 0)
        if b - a < ec.ANCHOR_RUNS:
            out.append(None)
            continue
        mid = a + (b - a - ec.ANCHOR_RUNS) // 2
        found = index.find(played[mid:mid + ec.ANCHOR_RUNS].astype(np.uint8), lo=lo)
        if found < 0:
            out.append(None)
            continue
        start = found - (mid - a)
        out.append(max(start, 0))
        lo = found + ec.ANCHOR_RUNS
    return out


def efm_checks(played: ec.EfmFile, decoded: ec.EfmFile, playback: dict,
               standard: str = "NTSC") -> dict:
    """J6: EF2 over the decode cut at the splices, with each splice's run-in
    and run-out counted apart; EF1 and EF5 reported."""
    starts = locate_segments(played.t_values, decoded.t_values, playback)
    cuts = sorted({s for k, s in enumerate(starts) if s is not None and k > 0})
    bounds = [0, *cuts, decoded.t_values.size]
    stretches = [decoded.t_values[x:y] for x, y in zip(bounds[:-1], bounds[1:]) if y > x]
    run_in = ec.run_in_frames(standard)
    d_frames = [ec.read_frames(s) for s in stretches if s.size]
    seg_bounds = [s["first_played_t_value"] for s in playback["segments"]][1:]
    p_bounds = [0, *seg_bounds, played.t_values.size]
    p_stretches = [played.t_values[x:y] for x, y in zip(p_bounds[:-1], p_bounds[1:]) if y > x]
    p_frames = [ec.read_frames(s) for s in p_stretches if s.size]
    ef2 = ec.bler(d_frames, run_in=True, run_in_frames=run_in)
    ef1 = ec.align_t_values(played.t_values, decoded.t_values,
                            gaps=[(x - 1, x) for x in seg_bounds if x > 0])
    ef5 = ec.compare_subcode(ec.q_blocks(p_frames), ec.q_blocks(d_frames),
                             ec.run_in_q(p_frames, run_in))
    return {"located": [s is not None for s in starts], "cuts": cuts, "ef1": ef1, "ef2": ef2,
            "ef2_truth": ec.bler(p_frames, run_in=True, run_in_frames=run_in), "ef5": ef5,
            "verdict": ef2["verdict"]}


def write_played_cvbs(decoded_cvbs: Path, played_efm: Path, out: Path) -> Path:
    """A CVBS file of the decode's frames with the played EFM beside it, for
    decode-orc: `<out>.cvbs`, `.meta`, `.efm` and `.efm.meta`, the played
    t-values spread over the frames in order."""
    out = out.with_suffix(".cvbs")
    shutil.copyfile(decoded_cvbs, out)
    shutil.copyfile(decoded_cvbs.with_suffix(".meta"), out.with_suffix(".meta"))
    efm = Path(str(out.with_suffix("")) + ".efm")
    shutil.copyfile(played_efm, efm)
    meta = Path(str(efm) + ".meta")
    meta.unlink(missing_ok=True)
    count = efm.stat().st_size
    size = decoded_cvbs.stat().st_size
    with sqlite3.connect(f"file:{decoded_cvbs.with_suffix('.meta')}?mode=ro", uri=True) as db:
        preset = db.execute("SELECT preset FROM cvbs_file").fetchone()[0]
    frame_bytes = 2 * (ccp.FRAME_SAMPLES if preset == "PAL" else cc.FRAME_LINES * cc.LINE_SAMPLES)
    frames = max(size // frame_bytes, 1)
    with sqlite3.connect(meta) as db:
        db.execute("""CREATE TABLE efm_frame (
                cvbs_file_id    INTEGER NOT NULL,
                frame_id        INTEGER NOT NULL CHECK (frame_id >= 0),
                t_value_offset  INTEGER NOT NULL CHECK (t_value_offset >= 0),
                t_value_count   INTEGER NOT NULL CHECK (t_value_count >= 0),
                PRIMARY KEY (cvbs_file_id, frame_id))""")
        edges = [round(count * k / frames) for k in range(frames + 1)]
        db.executemany("INSERT INTO efm_frame VALUES (1, ?, ?, ?)",
                       [(k, edges[k], edges[k + 1] - edges[k]) for k in range(frames)])
    return out


def splice_sections(played: np.ndarray, playback: dict, standard: str = "NTSC") -> set:
    """Q addresses J6 leaves out of decode-orc's PCM: about each segment's
    start and end in the played EFM. The CIRC de-interleaver mixes the
    frames either side of a splice into the sections up to its reach before
    and after it, so a segment's first complete section is left out from that
    reach (and the partial section) before it to the restart's run-in after
    it, and its last from that reach before it to that reach after it (the
    output that follows on, at the next addresses, until a Q block places it
    again). The decode's start and end are left out the same way."""
    reach = math.ceil(ec.INTERLEAVE_REACH_FRAMES / ec.SECTION_FRAMES)
    run_in = math.ceil(ec.run_in_frames(standard) / ec.SECTION_FRAMES)
    out = set()
    for seg in playback["segments"]:
        x, y = seg.get("first_played_t_value", 0), seg.get("end_played_t_value", 0)
        if y <= x:
            continue
        addresses = [ec.q_address(q) for _, q in ec.q_blocks_of(ec.read_frames(played[x:y]))
                     if q is not None]
        addresses = [a for a in addresses if a is not None]
        if not addresses:
            continue
        first, last = addresses[0], addresses[-1]
        out.update(range(first - reach - 1, first + run_in + 1))
        out.update(range(last - reach, last + reach + 2))
    return out


def decode_orc_pcm(decoded_cvbs: Path, played_efm_path: Path, playback: dict, out_dir: Path,
                   log=None, standard: str = "NTSC") -> dict:
    """J6's decode-orc check: PCM of the decoded and the played EFM, compared
    sample for sample outside the splices' sections."""
    if not ec.orc_available():
        return {"skipped": "orc-cli is not on PATH"}
    played_cvbs = write_played_cvbs(decoded_cvbs, played_efm_path,
                                    out_dir / f"{decoded_cvbs.stem}_played_truth")
    wavs = {}
    for side, cvbs in (("truth", played_cvbs), ("decoded", decoded_cvbs)):
        wavs[side] = ec.read_pcm16(ec.orc_decode(
            cvbs, out_dir / f"{decoded_cvbs.stem}_orc_played_{side}.wav", "audio", log, standard))
    played = ec.read_efm(played_efm_path).t_values
    skip = splice_sections(played, playback, standard)
    t, d = wavs["truth"], wavs["decoded"]
    n = min(t.shape[0], d.shape[0])
    keep = np.ones(n, dtype=bool)
    samples_per_section = 588  # 44 100 / 75 sections a second
    # The decode's end: its last sections lack the frames after them that
    # the de-interleaver mixes in.
    end = n // samples_per_section
    skip |= set(range(end - math.ceil(ec.INTERLEAVE_REACH_FRAMES / ec.SECTION_FRAMES) - 1,
                      end + 1))
    for address in skip:
        keep[address * samples_per_section:(address + 1) * samples_per_section] = False
    live = np.flatnonzero((np.any(t[:n] != 0, axis=1) | np.any(d[:n] != 0, axis=1)) & keep)
    compared = live
    differ = np.flatnonzero(np.any(t[:n][compared] != d[:n][compared], axis=1))
    return {"truth_samples": int(t.shape[0]), "decoded_samples": int(d.shape[0]),
            "compared": int(compared.size), "left_out_sections": len(skip),
            "differing": int(differ.size),
            "first_difference": int(compared[differ[0]]) if differ.size else None,
            "verdict": "confirmed" if (differ.size == 0 and compared.size) else
            ("no data" if not compared.size else "refuted")}


# ---------------------------------------------------------------------------
# The comparator's own check (metrics document, "Playback events")
# ---------------------------------------------------------------------------


@dataclass
class FrameList:
    """Frames in memory, as a CVBS file reads (for the comparator's check)."""
    frames: list
    standard: str = "NTSC"

    @property
    def frame_count(self) -> int:
        return len(self.frames)

    def frame(self, index: int) -> np.ndarray:
        return self.frames[index]


def assemble(truth, playback: dict, lay: Layout | None = None) -> FrameList:
    """A decode built from the truth: each whole read's field, two to a frame."""
    return assemble_with_reads(truth, playback, lay)[0]


def assemble_with_reads(truth, playback: dict, lay: Layout | None = None) -> tuple:
    """assemble(), with the two reads each built frame holds."""
    lay = lay or layout_of(truth)
    out, sources, current, first = [], [], None, None
    for i, r in enumerate(playback["fields"]):
        if not r["whole"]:
            continue
        source = truth.frame(r["frame"])
        if r["field"] == 1:
            current, first = np.array(source, copy=True), i
            continue
        if current is None:
            # Field 1 was cut (a crossing into it): a decoder outputs the
            # frame all the same, its field 1 slot pairing with the partial read.
            current, first = np.array(source, copy=True), i
        mask = field_mask(lay, current.shape, 2)
        current[mask] = source[mask]
        out.append(current)
        sources.append((first, i))
        current = None
    return FrameList(out, getattr(truth, "standard", "NTSC")), sources


def field_mask(lay: Layout, shape, f: int) -> np.ndarray:
    """A frame's samples of field f's lines."""
    mask = np.zeros(shape, dtype=bool)
    if lay is PAL:
        first = math.ceil(ccp.zero_h(min(lay.lines[f - 1])))
        last = math.ceil(ccp.zero_h(max(lay.lines[f - 1]) + 1))
        mask[max(first, 0):last] = True
    else:
        rows = [cc.row(ln) for ln in lay.lines[f - 1]]
        mask[rows, :] = True
    return mask


EXACT = 1e-9  # the comparator's check: equal to floating-point rounding


def self_check(truth, playback: dict) -> dict:
    """The truth-built decode scores exactly; a removed, doubled or swapped
    field is found."""
    lay = layout_of(truth)
    built, sources = assemble_with_reads(truth, playback, lay)
    good = compare(truth, playback, built, built)
    fields = playback["fields"]

    def clean(i: int) -> bool:
        """A whole read on the track, with no partial or disturbed read
        beside it, so that a frame removed or doubled there costs."""
        near = fields[max(i - 1, 0):i + 2]
        return all(r["whole"] and r.get("on_track", True) for r in near)

    # The frame nearest the middle whose reads are clean: the reads before
    # the first jump are the decoder's free start, where a missing frame
    # costs nothing, and beside a partial or disturbed read a doubled
    # field may pair with it.
    candidates = [k for k in range(1, len(built.frames) - 1)
                  if all(clean(i) for i in sources[k])]
    middle = len(built.frames) // 2
    k = min(candidates, key=lambda c: abs(c - middle)) if candidates else middle
    removed = FrameList(built.frames[:k] + built.frames[k + 1:], built.standard)
    one_less = compare(truth, playback, removed, built)
    doubled = FrameList(built.frames[:k + 1] + built.frames[k:], built.standard)
    one_more = compare(truth, playback, doubled, built)
    swapped_frame = np.array(built.frames[k], copy=True)
    m1, m2 = field_mask(lay, swapped_frame.shape, 1), field_mask(lay, swapped_frame.shape, 2)
    f1, f2 = swapped_frame[m1].copy(), swapped_frame[m2].copy()
    n = min(f1.size, f2.size)
    a = np.flatnonzero(m1.reshape(-1))[:n]
    b = np.flatnonzero(m2.reshape(-1))[:n]
    flat = swapped_frame.reshape(-1)
    flat[a], flat[b] = f2[:n], f1[:n]
    swapped = FrameList(built.frames[:k] + [swapped_frame] + built.frames[k + 1:],
                        built.standard)
    parity = compare(truth, playback, swapped, built)
    # Every judged measurement exact, to rounding (a reported one, such as
    # PAL's N1, the decode's own SNR, is not a difference).
    j2_exact = all(abs(s.get("max", 0)) <= EXACT and abs(s.get("min", 0)) <= EXACT
                   for s in good.j2["metrics"] if s["count"] and s["threshold"] is not None)
    result = {
        "built": good.j1["verdict"] == "confirmed" and good.j4["verdict"] == "confirmed"
        and j2_exact,
        "removed": bool(one_less.j1["missing"]),
        "doubled": bool(one_more.j1["invented"]) or bool(one_more.j1["missing"]),
        "swapped": parity.j1["verdict"] == "refuted",
    }
    # Signal-loss plan, Phase 3: a frame doubled where it holds a disturbed
    # read lies in the disturbance, and nothing is invented or missing.
    disturbed = [d for d, pair in enumerate(sources)
                 if any(not fields[i].get("on_track", True) for i in pair)]
    if disturbed:
        d = disturbed[len(disturbed) // 2]
        beside = FrameList(built.frames[:d + 1] + built.frames[d:], built.standard)
        in_disturbance = compare(truth, playback, beside, built)
        result["doubled_in_disturbance"] = (not in_disturbance.j1["invented"]
                                            and not in_disturbance.j1["missing"]
                                            and in_disturbance.j1["in_disturbance"] > 0)
    result["ok"] = all(result.values())
    return result


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("truth", type=Path, help="the input .cvbs")
    parser.add_argument("playback", type=Path, help="<rf name>.playback.json")
    parser.add_argument("decoded", type=Path)
    parser.add_argument("reference", type=Path, help="the reference run's decoded .cvbs")
    parser.add_argument("--json", type=Path)
    args = parser.parse_args(argv)
    result = compare(cc.read_cvbs(args.truth), read_truth(args.playback),
                     cc.read_cvbs(args.decoded), cc.read_cvbs(args.reference))
    print("\n".join(markdown(result)))
    print(f"Verdict: {result.verdict()}")
    if args.json:
        args.json.write_text(json.dumps(result.to_json(), indent=1))
    return 0 if result.verdict() == "confirmed" else 1


if __name__ == "__main__":
    sys.exit(main())
