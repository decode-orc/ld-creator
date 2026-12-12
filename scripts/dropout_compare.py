# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Dropouts in the round trip: a decoder's dropout list against the truth.

HLD open-points plan Task 3.1. The metrics are those of the NTSC and PAL
round-trip metrics documents, "Dropouts":

- **Detection** (DO1-DO3): the decode's `<name>.dropouts.meta` (the CVBS
  dropout extension, as ld-decode writes it) against the truth ld-creator
  writes beside the RF. Hits, misses and false alarms, and each hit's start
  and end error, by depth and by length.
- **The line control** (DO4): the decode of a run with defects against the
  decode of the same disc without them, line by line. Lines no truth
  dropout touches must not change.
- **Audio clicks** (DO5): the decoded analogue audio's residual around each
  defect, against its residual elsewhere.
- **EFM** (DO6): the errored blocks the defects add, against a bound from
  their number and lengths.
- **Rot** (R1; signal-loss plan, Phase 3): the decode's dropouts away from
  the truth's losses, inside and outside the truth's rot spans (the
  `ld_creator_truth_span` rows of class `rot`).

Both files index the input CVBS's frames and 4fsc samples; the decode's
frames are carried to the truth's by the comparator's frame pairing
(cvbs_compare.compare), so a dropout of either file is a run of samples on
one time axis, the truth's.

Shares no code with ld-creator.
"""

from __future__ import annotations

import bisect
import math
import sqlite3
from dataclasses import dataclass, field
from pathlib import Path

import numpy as np

# The D1 clock of the input CVBS (S9 note, "The truth"; cvbs_compare and
# cvbs_compare_pal): 4fsc, samples per frame.
RATE_HZ = {"NTSC": 4 * 315e6 / 88, "PAL": 4 * 4_433_618.75}
FRAME_SAMPLES = {"NTSC": 525 * 910, "PAL": 709_379}
FRAME_LINES = {"NTSC": 525, "PAL": 625}
NTSC_LINE_SAMPLES = 910

# The base tolerance on a dropout's ends (metrics, "Dropouts"): one sample
# of the truth's rounding, the FM demodulator's and video filters' response
# (the 4.2 MHz and 5.5 MHz low-passes take about 0.25 µs from 10 % to 90 %)
# and the decoder's line-locking. Each run adds its defects' edge and its
# time base (`tolerance_s`).
BASE_TOLERANCE_S = 0.5e-6

# The bins of the report: severity (the truth's depth in %, 100 for a
# modulation loss) and length in µs.
DEPTH_BINS = ((0, 50, "below 0.5"), (50, 75, "0.5-0.74"), (75, 90, "0.75-0.89"),
              (90, 100, "0.9-0.99"), (100, 101, "1 (full or modulation loss)"))
LENGTH_BINS_US = ((0.0, 0.5, "below 0.5 µs"), (0.5, 2.0, "0.5-2 µs"), (2.0, 10.0, "2-10 µs"),
                  (10.0, 100.0, "10-100 µs"), (100.0, math.inf, "100 µs or more"))
# DO2: the judged class, a carrier lost whole for at least this long.
JUDGED_SEVERITY = 100
JUDGED_MIN_LENGTH_S = 0.5e-6

# DO4: the line control's threshold, L1's (±1 IRE; PAL ±7 mV, 1 % of 700 mV).
CONTROL_THRESHOLD = {"NTSC": 1.0, "PAL": 7.0}
CONTROL_UNIT = {"NTSC": "IRE", "PAL": "mV"}
# Lines either side of a touched line that count as touched: a dropout on
# one line's end reaches the next line's sync, which the decoder locks to.
CONTROL_MARGIN_LINES = 1

# DO5: a click is a residual peak this far above the residual's rms away
# from every defect, within the window around the defect.
CLICK_DB = 20.0
CLICK_WINDOW_S = 2e-3
CLICK_QUIET_S = 5e-3

# DO6: one C1 block per EFM frame, 588 channel bits at 4.3218 MHz.
EFM_BLOCK_S = 588 / 4.3218e6


def read_runs(path: Path) -> list:
    """(frame, start, count, severity) rows of a `.dropouts.meta`.

    A decoder that finds no dropout writes no file: that is no rows.
    """
    path = Path(path)
    if not path.exists():
        return []
    con = sqlite3.connect(f"file:{path}?mode=ro", uri=True)
    try:
        return [tuple(int(x) for x in r) for r in con.execute(
            "SELECT frame_id, sample_start, sample_count, severity FROM dropout_run "
            "ORDER BY frame_id, sample_start")]
    finally:
        con.close()


def read_spans(path: Path, span_class: str = "rot") -> list:
    """(frame, start, count) rows of a truth's `ld_creator_truth_span` table
    of one class (RF output reference, "Laser rot"). No table: no rows."""
    path = Path(path)
    if not path.exists():
        return []
    con = sqlite3.connect(f"file:{path}?mode=ro", uri=True)
    try:
        tables = {r[0] for r in con.execute("SELECT name FROM sqlite_master WHERE type='table'")}
        if "ld_creator_truth_span" not in tables:
            return []
        return [tuple(int(x) for x in r) for r in con.execute(
            "SELECT frame_id, sample_start, sample_count FROM ld_creator_truth_span "
            "WHERE class = ? ORDER BY frame_id, sample_start", (span_class,))]
    finally:
        con.close()


@dataclass
class Event:
    """A dropout on the truth's time axis: samples [start, end)."""
    start: int
    end: int
    severity: int

    @property
    def length(self) -> int:
        return self.end - self.start


def events(rows: list, standard: str, frame_map: dict | None = None, gap: int = 0) -> list:
    """The rows as events on the truth's axis, merged where they touch.

    `frame_map` carries a decode's frame to the truth's (rows of an unpaired
    frame are left out); without it the rows are the truth's own. Rows
    closer than `gap` samples are one event: the truth splits a dropout at
    frame boundaries, a decoder at line boundaries.
    """
    per_frame = FRAME_SAMPLES[standard]
    runs = []
    for frame, start, count, severity in rows:
        f = frame if frame_map is None else frame_map.get(frame)
        if f is None:
            continue
        a = f * per_frame + start
        runs.append((a, a + count, severity))
    runs.sort()
    out = []
    for a, b, s in runs:
        if out and a <= out[-1].end + gap:
            out[-1].end = max(out[-1].end, b)
            out[-1].severity = max(out[-1].severity, s)
        else:
            out.append(Event(a, b, s))
    return out


def frame_map_from_pairs(pairs: list) -> dict:
    """Decoded frame → truth frame, from cvbs_compare's (truth, decoded, label) pairs."""
    return {int(d): int(t) for t, d, *_ in pairs}


def _bin(value, bins):
    for lo, hi, label in bins:
        if lo <= value < hi:
            return label
    return bins[-1][2]


@dataclass
class Score:
    hits: list = field(default_factory=list)      # (truth event, start error, end error)
    misses: list = field(default_factory=list)    # truth events
    false_alarms: list = field(default_factory=list)  # decoded events
    unscored: int = 0                             # truth events outside the decoded frames


def match(truth: list, decoded: list, tolerance: int, scored=None) -> Score:
    """Each truth event against the decoded events within `tolerance` samples.

    A truth event is hit when a decoded event overlaps it widened by the
    tolerance; its errors are the first such event's start and the last
    one's end against its own. A decoded event that overlaps no widened
    truth event is a false alarm. `scored(event)` says whether a truth
    event lies where the decode was compared at all.
    """
    score = Score()
    # Both lists are merged events, disjoint and in order, so their ends
    # are in order too.
    starts = [d.start for d in decoded]
    ends = [d.end for d in decoded]
    truth_starts = [t.start for t in truth]
    truth_ends = [t.end for t in truth]
    used = np.zeros(len(decoded), dtype=bool)
    for t in truth:
        if scored is not None and not scored(t):
            score.unscored += 1
            continue
        lo, hi = t.start - tolerance, t.end + tolerance
        # Decoded events that end after lo and start before hi.
        near = range(bisect.bisect_right(ends, lo), bisect.bisect_left(starts, hi))
        if len(near):
            used[near.start:near.stop] = True
            score.hits.append((t, decoded[near[0]].start - t.start, decoded[near[-1]].end - t.end))
        else:
            score.misses.append(t)
    for i, d in enumerate(decoded):
        if used[i]:
            continue
        # Unmatched by a scored event; one near an unscored truth event is
        # not a false alarm either.
        lo, hi = d.start - tolerance, d.end + tolerance
        if bisect.bisect_right(truth_ends, lo) >= bisect.bisect_left(truth_starts, hi):
            score.false_alarms.append(d)
    return score


def score_run(truth_rows: list, decoded_rows: list, pairs: list, standard: str,
              tolerance_s: float, judge_full_losses: bool = True) -> dict:
    """DO1-DO3 for one decode. `pairs` are cvbs_compare's frame pairs. DO2
    is judged when `judge_full_losses` (every defect of the run removes the
    carrier whole) and reported otherwise."""
    rate, per_frame = RATE_HZ[standard], FRAME_SAMPLES[standard]
    tolerance = int(math.ceil(tolerance_s * rate))
    fmap = frame_map_from_pairs(pairs)
    paired = set(fmap.values())
    truth = events(truth_rows, standard)
    decoded = events(decoded_rows, standard, fmap, gap=2)
    unpaired_rows = sum(1 for r in decoded_rows if r[0] not in fmap)

    def scored(e):
        return all(f in paired for f in range(e.start // per_frame, (e.end - 1) // per_frame + 1))

    s = match(truth, decoded, tolerance, scored)
    us = 1e6 / rate

    def table(key):
        rows = {}
        for t, a, b in s.hits:
            r = rows.setdefault(key(t), {"truth": 0, "hits": 0, "start": [], "end": []})
            r["truth"] += 1
            r["hits"] += 1
            r["start"].append(a)
            r["end"].append(b)
        for t in s.misses:
            r = rows.setdefault(key(t), {"truth": 0, "hits": 0, "start": [], "end": []})
            r["truth"] += 1
        out = []
        for label, r in rows.items():
            errs = {}
            for end in ("start", "end"):
                x = np.array(r[end], dtype=float)
                errs[end] = ({"median_samples": float(np.median(x)),
                              "worst_samples": float(x[np.argmax(np.abs(x))]),
                              "within": int(np.count_nonzero(np.abs(x) <= tolerance))}
                             if x.size else None)
            out.append({"bin": label, "truth": r["truth"], "hits": r["hits"], **errs})
        return out

    order_d = [b[2] for b in DEPTH_BINS]
    order_l = [b[2] for b in LENGTH_BINS_US]
    by_depth = sorted(table(lambda t: _bin(t.severity, DEPTH_BINS)),
                      key=lambda r: order_d.index(r["bin"]))
    by_length = sorted(table(lambda t: _bin(t.length * us, LENGTH_BINS_US)),
                       key=lambda r: order_l.index(r["bin"]))
    judged = [(t, a, b) for t, a, b in s.hits
              if t.severity >= JUDGED_SEVERITY and t.length / rate >= JUDGED_MIN_LENGTH_S]
    judged_missed = [t for t in s.misses
                     if t.severity >= JUDGED_SEVERITY and t.length / rate >= JUDGED_MIN_LENGTH_S]
    frames = len(paired) or 1
    n_judged = len(judged) + len(judged_missed)
    do2 = ("reported" if not judge_full_losses
           else "not judged (no such dropout)" if n_judged == 0
           else "confirmed" if not judged_missed else "refuted")
    all_errors = np.array([x for _, a, b in s.hits for x in (a, b)], dtype=float)
    return {
        "standard": standard, "tolerance_s": tolerance_s, "tolerance_samples": tolerance,
        "truth_events": len(truth), "decoded_events": len(decoded),
        "scored": len(s.hits) + len(s.misses), "unscored": s.unscored,
        "unpaired_decoded_rows": unpaired_rows,
        "hits": len(s.hits), "misses": len(s.misses), "false_alarms": len(s.false_alarms),
        "false_alarms_per_frame": len(s.false_alarms) / frames,
        "truth_per_frame": (len(s.hits) + len(s.misses)) / frames,
        "paired_frames": len(paired),
        "false_alarm_samples": int(sum(d.length for d in s.false_alarms)),
        "within_tolerance": int(np.count_nonzero(np.abs(all_errors) <= tolerance)),
        "ends": int(all_errors.size),
        "by_depth": by_depth, "by_length": by_length,
        "judged": n_judged, "judged_missed": len(judged_missed), "do2": do2,
        "sample_us": us,
    }


def self_check(truth_rows: list, standard: str, tolerance_s: float = BASE_TOLERANCE_S) -> dict:
    """Task 3.1: a decode that marks exactly the truth's runs scores no
    misses and no false alarms, with zero errors; the truth moved by twice
    the tolerance and more scores every event a miss and a false alarm.
    """
    frames = sorted({r[0] for r in truth_rows}) or [0]
    pairs = [(f, f, f"frame {f}") for f in range(frames[0], frames[-1] + 1)]
    same = score_run(truth_rows, truth_rows, pairs, standard, tolerance_s)
    tol = same["tolerance_samples"]
    truth = events(truth_rows, standard)
    shift = 2 * tol + 1 + max((e.length for e in truth), default=0)
    moved = [(f, s + shift, c, v) for f, s, c, v in truth_rows]
    # Rows moved past their frame's end stay on the truth's axis: frame f,
    # sample beyond FRAME_SAMPLES is the next frame's, which events() allows.
    off = score_run(truth_rows, moved, pairs, standard, tolerance_s)
    isolated = all(b.start - a.end > shift + 2 * tol for a, b in zip(truth, truth[1:]))
    ok = (same["misses"] == 0 and same["false_alarms"] == 0 and same["hits"] == same["scored"]
          and same["within_tolerance"] == same["ends"]
          and all(r["start"]["worst_samples"] == 0 and r["end"]["worst_samples"] == 0
                  for r in same["by_depth"] if r["start"]))
    if isolated:
        ok = ok and off["hits"] == 0 and off["misses"] == off["scored"]
    return {"truth_vs_truth": {k: same[k] for k in ("hits", "misses", "false_alarms")},
            "moved": {k: off[k] for k in ("hits", "misses", "false_alarms")},
            "moved_samples": shift, "isolated": isolated, "ok": ok}


# --- R1: rot marked as dropout ----------------------------------------------------------------


def _frame_mask(rows: list, frame: int, per_frame: int, widen: int = 0) -> np.ndarray:
    """A truth frame's samples that `rows` (events on the truth's axis) cover,
    each widened by `widen` samples."""
    mask = np.zeros(per_frame, dtype=bool)
    base = frame * per_frame
    for e in rows:
        a, b = max(e.start - widen - base, 0), min(e.end + widen - base, per_frame)
        if a < b:
            mask[a:b] = True
    return mask


def rot_scores(truth_rows: list, rot_rows: list, decoded_rows: list, pairs: list,
               standard: str, tolerance_s: float) -> dict:
    """R1 (metrics document, "Signal loss and artefacts"): the decode's
    dropouts on paired frames away from every truth loss (widened by the
    tolerance), inside the rot spans over the rot samples scored, and outside
    them over the rest; and their events per frame, each counted inside when
    any of it is."""
    rate, per_frame = RATE_HZ[standard], FRAME_SAMPLES[standard]
    tolerance = int(math.ceil(tolerance_s * rate))
    fmap = frame_map_from_pairs(pairs)
    frames = sorted(set(fmap.values()))
    losses = events(truth_rows, standard)
    rot = events([(f, s, c, 0) for f, s, c in rot_rows], standard)
    decoded = events(decoded_rows, standard, fmap, gap=2)
    rot_samples = other_samples = marked_rot = marked_other = 0
    inside, outside = set(), set()
    starts = [d.start for d in decoded]
    for f in frames:
        lo, hi = f * per_frame, (f + 1) * per_frame
        near = [e for e in losses if e.end + tolerance > lo and e.start - tolerance < hi]
        away = ~_frame_mask(near, f, per_frame, tolerance)
        in_rot = _frame_mask([e for e in rot if e.end > lo and e.start < hi], f, per_frame)
        first = max(bisect.bisect_right(starts, lo) - 1, 0)
        mine = [(k, d) for k, d in enumerate(decoded[first:], first) if d.start < hi]
        marked = np.zeros(per_frame, dtype=bool)
        for k, d in mine:
            a, b = max(d.start - lo, 0), min(d.end - lo, per_frame)
            if a >= b:
                continue
            marked[a:b] = True
            piece = away[a:b]
            if np.any(piece & in_rot[a:b]):
                inside.add(k)
            elif np.any(piece):
                outside.add(k)
        rot_samples += int(np.count_nonzero(away & in_rot))
        other_samples += int(np.count_nonzero(away & ~in_rot))
        marked_rot += int(np.count_nonzero(marked & away & in_rot))
        marked_other += int(np.count_nonzero(marked & away & ~in_rot))
    n = len(frames) or 1
    outside -= inside
    return {"frames": len(frames), "rot_samples": rot_samples, "other_samples": other_samples,
            "rot_share": rot_samples / max(rot_samples + other_samples, 1),
            "marked_in_rot": marked_rot, "marked_outside_rot": marked_other,
            "share_in_rot": marked_rot / rot_samples if rot_samples else None,
            "share_outside_rot": marked_other / other_samples if other_samples else None,
            "events_in_rot": len(inside), "events_outside_rot": len(outside),
            "events_in_rot_per_frame": len(inside) / n,
            "events_outside_rot_per_frame": len(outside) / n}


def rot_self_check(rot_rows: list, standard: str) -> dict:
    """R1's own check: a decode that marks exactly the rot spans scores 1
    inside and 0 outside; one that marks nothing, 0 and 0."""
    frames = sorted({r[0] for r in rot_rows}) or [0]
    pairs = [(f, f, f"frame {f}") for f in range(frames[0], frames[-1] + 1)]
    exact = rot_scores([], rot_rows, [(f, s, c, 100) for f, s, c in rot_rows], pairs, standard,
                       BASE_TOLERANCE_S)
    none = rot_scores([], rot_rows, [], pairs, standard, BASE_TOLERANCE_S)
    ok = (exact["share_in_rot"] in (None, 1.0) and exact["marked_outside_rot"] == 0
          and none["marked_in_rot"] == 0 and none["marked_outside_rot"] == 0)
    return {"exact": [exact["share_in_rot"], exact["share_outside_rot"]],
            "none": [none["share_in_rot"], none["share_outside_rot"]], "ok": ok}


def rot_markdown(r: dict, without: dict | None = None) -> str:
    def share(x):
        return "—" if x is None else f"{100 * x:.3f} %"
    text = (f"R1: over {r['frames']} frames ({100 * r['rot_share']:.1f} % of the samples "
            f"scored in rot), the decode marks {share(r['share_in_rot'])} of the rot and "
            f"{share(r['share_outside_rot'])} of the rest, {r['events_in_rot_per_frame']:.2f} "
            f"and {r['events_outside_rot_per_frame']:.2f} events per frame")
    if without is not None:
        text += (f"; the disc without rot, {without['events_outside_rot_per_frame']:.2f} "
                 "events per frame")
    return text + " (reported)."


# --- DO4: the line control --------------------------------------------------------------------


def _pal_zero_h():
    import cvbs_compare_pal as pal
    return [float(pal.zero_h(line)) for line in range(1, FRAME_LINES["PAL"] + 1)]


def sample_line(sample: int, standard: str, _cache={}) -> int:
    """The 1-based frame line a frame sample belongs to (from its 0H on)."""
    if standard == "NTSC":
        return sample // NTSC_LINE_SAMPLES + 1
    if "PAL" not in _cache:
        _cache["PAL"] = _pal_zero_h()
    return max(1, bisect.bisect_right(_cache["PAL"], sample))


def touched_lines(truth_rows: list, standard: str,
                  margin: int = CONTROL_MARGIN_LINES) -> dict:
    """Truth frame → the frame lines a truth dropout touches, widened by `margin`."""
    per_frame, lines = FRAME_SAMPLES[standard], FRAME_LINES[standard]
    out = {}
    for e in events(truth_rows, standard):
        for f in range(e.start // per_frame, (e.end - 1) // per_frame + 1):
            a = max(e.start, f * per_frame) - f * per_frame
            b = min(e.end, (f + 1) * per_frame) - f * per_frame - 1
            for ln in range(sample_line(a, standard) - margin,
                            sample_line(b, standard) + margin + 1):
                # Past a frame's ends: the neighbouring frame's lines.
                g, k = (f - 1, ln + lines) if ln < 1 else (f + 1, ln - lines) if ln > lines \
                    else (f, ln)
                out.setdefault(g, set()).add(k)
    return out


def _active(frame: np.ndarray, line: int, standard: str) -> np.ndarray:
    if standard == "NTSC":
        import cvbs_compare as cc
        return frame[cc.row(line)][cc.window(*cc.ACTIVE, whole_cycles=False)]
    import cvbs_compare_pal as pal
    return frame[pal.window(line, *pal.ACTIVE, whole_cycles=False)]


def active_lines(standard: str):
    if standard == "NTSC":
        import cvbs_compare as cc
        return list(cc.ACTIVE_LINES)
    import cvbs_compare_pal as pal
    return list(pal.ACTIVE_LINES)


def line_control(reference, run, reference_pairs: list, run_pairs: list, truth_rows: list,
                 standard: str) -> dict:
    """DO4: the run's decode against its reference's, active line by line.

    `reference` and `run` are cvbs_compare files. Frames are matched through
    the truth frame each was paired with. The rms of the difference over
    each active line's picture is taken; on untouched lines it is judged
    against L1's threshold, on touched lines reported.
    """
    ref_of = {int(t): int(d) for t, d, *_ in reference_pairs}
    run_of = {int(t): int(d) for t, d, *_ in run_pairs}
    touched = touched_lines(truth_rows, standard)
    lines = active_lines(standard)
    quiet, hit = [], []
    worst = (0.0, None, None)
    for t in sorted(set(ref_of) & set(run_of)):
        a, b = reference.frame(ref_of[t]), run.frame(run_of[t])
        marks = touched.get(t, set())
        for ln in lines:
            d = _active(b, ln, standard) - _active(a, ln, standard)
            rms = float(np.sqrt(np.mean(d * d)))
            if ln in marks:
                hit.append(rms)
            else:
                quiet.append(rms)
                if rms > worst[0]:
                    worst = (rms, t, ln)
    threshold = CONTROL_THRESHOLD[standard]
    q, h = np.array(quiet), np.array(hit)
    return {"unit": CONTROL_UNIT[standard], "threshold": threshold,
            "frames": len(set(ref_of) & set(run_of)),
            "untouched_lines": int(q.size), "touched_lines": int(h.size),
            "untouched_median": float(np.median(q)) if q.size else None,
            "untouched_worst": worst[0], "untouched_worst_at": [worst[1], worst[2]],
            "untouched_over": int(np.count_nonzero(q > threshold)),
            "touched_median": float(np.median(h)) if h.size else None,
            "touched_worst": float(h.max()) if h.size else None,
            "touched_over": int(np.count_nonzero(h > threshold)),
            "verdict": ("no data" if not q.size else
                        "confirmed" if np.all(q <= threshold) else "refuted")}


def touched_frames(truth_rows: list, standard: str) -> set:
    """Truth frames a dropout touches (with the line margin)."""
    return set(touched_lines(truth_rows, standard))


# --- DO5: audio clicks -------------------------------------------------------------------------


def clicks(truth: np.ndarray, aligned: np.ndarray, truth_rows: list, standard: str,
           audio_rate_hz: float, sample_offset: int = 0) -> dict:
    """DO5: the decode's residual around each defect against its residual elsewhere.

    `aligned` is the decode on the truth's sample index (audio_compare.align).
    Each channel is scaled to the truth by least squares first, so the
    residual holds what the decode adds. The time of a truth sample on the
    WAV is its time from the first frame (`sample_offset` WAV samples before
    the CVBS's frame 0).
    """
    n = min(truth.shape[0], aligned.shape[0])
    x, y = truth[:n], aligned[:n]
    valid = np.any(y != 0, axis=1)
    resid = np.zeros_like(x)
    for c in range(x.shape[1]):
        yy = y[valid, c]
        g = float(np.dot(yy, x[valid, c]) / max(np.dot(yy, yy), 1e-30))
        resid[:, c] = np.where(valid, g * y[:, c] - x[:, c], 0.0)
    ev = events(truth_rows, standard)
    rate = RATE_HZ[standard]
    centres = [sample_offset + int(round((e.start + e.end) / 2 / rate * audio_rate_hz))
               for e in ev]
    half = int(CLICK_WINDOW_S * audio_rate_hz)
    quiet_half = int(CLICK_QUIET_S * audio_rate_hz)
    quiet = valid.copy()
    for m in centres:
        quiet[max(0, m - quiet_half):max(0, m + quiet_half)] = False
    out = {"defects": len(centres), "channels": []}
    for c in range(x.shape[1]):
        r = resid[:, c]
        # With no sample 5 ms from every defect there is no floor to
        # measure against: the peaks are given, and no click is counted.
        floor = float(np.sqrt(np.mean(r[quiet] ** 2))) if np.any(quiet) else None
        peaks = []
        for m in centres:
            lo, hi = max(0, m - half), min(n, m + half)
            if hi > lo and np.all(valid[lo:hi]):
                peaks.append(float(np.max(np.abs(r[lo:hi]))))
        p = np.array(peaks)
        judged = p.size and floor is not None
        above = 20 * np.log10(np.maximum(p, 1e-30) / max(floor, 1e-30)) if judged else p
        out["channels"].append({
            "floor_dbfs": None if floor is None else 20 * math.log10(max(floor, 1e-30)),
            "measured": int(p.size),
            "clicks": int(np.count_nonzero(above >= CLICK_DB)) if floor is not None else None,
            "worst_dbfs": 20 * math.log10(max(float(p.max()), 1e-30)) if p.size else None,
            "worst_above_floor_db": float(above.max()) if judged else None})
    return out


# --- DO6: EFM ----------------------------------------------------------------------------------


def efm_bound(truth_rows: list, standard: str) -> dict:
    """DO6: the errored C1 blocks the defects can add at most: each defect
    errs the blocks it overlaps, 1 + ⌈ℓ/T_block⌉, T_block = 588 bits at
    4.3218 Mbit/s (136 µs)."""
    ev = events(truth_rows, standard)
    rate = RATE_HZ[standard]
    blocks = sum(1 + math.ceil(e.length / rate / EFM_BLOCK_S) for e in ev)
    return {"defects": len(ev), "bound_blocks": int(blocks),
            "dropout_time_s": float(sum(e.length for e in ev) / rate)}


# --- Reports -----------------------------------------------------------------------------------


def markdown(r: dict) -> list:
    """The detection tables of one decode (metrics, "Dropouts")."""
    us = r["sample_us"]
    out = [f"Truth dropouts {r['truth_events']} ({r['scored']} in paired frames, "
           f"{r['truth_per_frame']:.2f} per frame); decoded {r['decoded_events']}. Hits "
           f"{r['hits']}, misses {r['misses']}, false alarms {r['false_alarms']} "
           f"({r['false_alarms_per_frame']:.2f} per frame). Tolerance ±{r['tolerance_s'] * 1e6:.2f} µs "
           f"({r['tolerance_samples']} samples); ends within it {r['within_tolerance']} of "
           f"{r['ends']}. DO2 (every full loss of 0.5 µs or more detected, {r['judged']} "
           f"dropouts, {r['judged_missed']} missed): **{r['do2']}**.", ""]

    def err(e):
        if not e:
            return "—"
        return f"{e['median_samples'] * us:+.2f} / {e['worst_samples'] * us:+.2f}"

    for title, rows in (("Depth", r["by_depth"]), ("Length", r["by_length"])):
        out += [f"| {title} | Truth | Hits | Start error median / worst (µs) | "
                "End error median / worst (µs) |", "|---|---|---|---|---|"]
        out += [f"| {x['bin']} | {x['truth']} | {x['hits']} | {err(x['start'])} | {err(x['end'])} |"
                for x in rows]
        out.append("")
    return out


def control_markdown(c: dict) -> str:
    u = c["unit"]
    med = "—" if c["touched_median"] is None else f"{c['touched_median']:.3f}"
    worst = "—" if c["touched_worst"] is None else f"{c['touched_worst']:.3f}"
    return (f"DO4, active lines against the reference's decode ({c['frames']} frames): "
            f"untouched {c['untouched_lines']} lines, rms median "
            f"{c['untouched_median'] or 0:.3f} {u}, worst {c['untouched_worst']:.3f} {u} "
            f"(frame {c['untouched_worst_at'][0]}, line {c['untouched_worst_at'][1]}), "
            f"{c['untouched_over']} over ±{c['threshold']:g} {u}: **{c['verdict']}**. "
            f"Touched {c['touched_lines']} lines: median {med}, worst {worst} {u}, "
            f"{c['touched_over']} over (reported).")


def main(argv=None) -> int:
    import argparse
    import json
    ap = argparse.ArgumentParser(description="A decoder's dropout list against the truth (DO1-DO3).")
    ap.add_argument("truth", type=Path, help="the truth, <rf>.dropouts.meta")
    ap.add_argument("decoded", type=Path, help="the decode's <name>.dropouts.meta")
    ap.add_argument("--standard", choices=("ntsc", "pal"), required=True)
    ap.add_argument("--frame-offset", type=int, default=0,
                    help="truth frame of the decode's frame 0 (default 0)")
    ap.add_argument("--tolerance-us", type=float, default=BASE_TOLERANCE_S * 1e6)
    ap.add_argument("--json", type=Path)
    a = ap.parse_args(argv)
    standard = a.standard.upper()
    truth, decoded = read_runs(a.truth), read_runs(a.decoded)
    check = self_check(truth, standard, a.tolerance_us * 1e-6)
    # Every frame from the first to the last either file names is paired;
    # the decode's frame f is the truth's f + offset.
    frames = {r[0] for r in decoded} | {r[0] - a.frame_offset for r in truth}
    pairs = [(f + a.frame_offset, f, f"frame {f}")
             for f in range(max(min(frames, default=0), 0), max(frames, default=-1) + 1)]
    r = score_run(truth, decoded, pairs, standard, a.tolerance_us * 1e-6)
    print(f"Self-check: {'passed' if check['ok'] else 'FAILED'}")
    print("\n".join(markdown(r)))
    if a.json:
        a.json.write_text(json.dumps({"self_check": check, "score": r}, indent=1, default=str))
    return 0 if check["ok"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
