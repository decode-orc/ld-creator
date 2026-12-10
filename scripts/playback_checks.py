# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Playback-event checks for verify_stages.py (S10 note, "Playback events").

Runs a CAV disc with commanded and unintended track jumps and a CLV disc
with unintended ones, and checks, from the S5 phase tap and the RF alone:

- the playback truth's segment offsets against an independent derivation
  from the disc geometry (CAV: N revolution periods; CLV: the time at which
  the spiral's radius has grown by N track pitches);
- the RF carrier, sample by sample in every segment, against the S5 phase
  at the recording time the truth names: the phase difference is the same
  constant in every segment, and is lost if the previous segment's offset
  is used instead;
- the splice positions the truth lists, recomputed from its segments;
- on an EFM disc, each segment's span of channel bits, and the played
  t-values (`.played.efm`) against the input `.efm` placed by the E1
  timing contract and cut at those spans (`efm_measure.read_truth`).

Shares no code with ld-creator; uses rf_analysis.py.
"""

from __future__ import annotations

import json
import math

import numpy as np

import efm_measure as em
import rf_analysis as ra

RF_RATE_HZ = 40e6
CARRIER_BAND_HZ = (2.5e6, 17e6)
# The front end's filters settle within this of a splice.
SPLICE_GUARD_S = 3e-6
# Delay search for the readout chain, against the S5 phase.
DELAY_SEARCH_S = 300e-9
DELAY_STEP_S = 1e-9
# Pass limits: the carrier phase's coherence with S5's within a segment,
# its mean from one segment to the next, and the coherence left with a
# wrong offset. The coherence, not the residual's spread, is judged: on
# frames with chroma the MTF passes the FM sidebands unequally and the
# carrier's analytic phase departs from φ by about 0.2 rad RMS on a forward
# read as on a played one.
SEGMENT_COHERENCE_MINIMUM = 0.9
SEGMENT_MEAN_LIMIT_RAD = 0.02
WRONG_OFFSET_COHERENCE_LIMIT = 0.2
CAV_OFFSET_LIMIT_S = 1e-12
CLV_OFFSET_LIMIT_S = 1e-9
FRAMES = 6


def cav_playback(frame_s: float) -> dict:
    """Frame 1 twice (back a track at field 2), frame 2 skipped (on a track
    at field 6), then an unintended jump back two tracks in mid-field."""
    return {"start_frame": 1, "field_count": 12, "jumps": [
        {"kind": "commanded", "field": 2, "tracks": -1},
        {"kind": "commanded", "field": 6, "tracks": 1},
        {"kind": "unintended", "time_s": 4.3 * frame_s, "tracks": -2}]}


def clv_playback(frame_s: float) -> dict:
    """Unintended jumps only (D3): back a track, then on a track."""
    return {"start_frame": 2, "field_count": 6, "jumps": [
        {"kind": "unintended", "time_s": 0.4 * frame_s, "tracks": -1},
        {"kind": "unintended", "time_s": 1.8 * frame_s, "tracks": 1}]}


def efm_playback(frame_s: float, tracks: int) -> dict:
    """Frame 1 twice (back a track at field 2), a step on a track at field
    6, then an unintended jump of `tracks` tracks in mid-field."""
    return {"start_frame": 1, "field_count": 12, "jumps": [
        {"kind": "commanded", "field": 2, "tracks": -1},
        {"kind": "commanded", "field": 6, "tracks": 1},
        {"kind": "unintended", "time_s": 3.3 * frame_s, "tracks": tracks}]}


def expected_offsets(playback: dict, geometry: ra.DiscGeometry, frame_s: float) -> list:
    """Each segment's recording-time offset, from the geometry alone."""
    field_s = frame_s / 2
    offset = playback["start_frame"] * frame_s
    events = []
    for k, jump in enumerate(playback["jumps"]):
        time = (jump["field"] * field_s if jump["kind"] == "commanded" else jump["time_s"])
        events.append((time, k, jump["tracks"]))
    offsets = [offset]
    previous = None
    for time, _, tracks in sorted(events):
        if geometry.format == "cav":
            offset += tracks * frame_s
        else:
            # r(t)² = r0² + p·v·t/π; the same angle N turns away is where
            # the radius is N pitches more.
            r0, p, v = (geometry.start_radius_m, geometry.track_pitch_m,
                        geometry.linear_velocity_m_s)
            t = time + offset
            r = math.sqrt(r0 * r0 + p * v * t / math.pi)
            landing = math.pi * ((r + tracks * p) ** 2 - r0 * r0) / (p * v)
            offset = landing - time
        if previous is not None and time == previous:
            offsets[-1] = offset
        else:
            offsets.append(offset)
        previous = time
    return offsets


def position(disc_s: float, frame_s: float, lines: int) -> tuple:
    """(frame, field, line) of a recording time: fields by halves of the
    frame period, lines of frame_s/lines from 0H of line 1."""
    field_index = math.floor((disc_s + 1e-9) / (frame_s / 2))
    frame = field_index // 2
    into = max(0.0, disc_s - frame * frame_s)
    line = min(math.floor(into / (frame_s / lines)), lines - 1) + 1
    return frame, field_index % 2 + 1, line


def carrier_residual(rf_phase, phi: tuple, n, disc_s, delay_s):
    """The RF carrier's phase less S5's at the recording time read, wrapped.
    `phi` is the S5 tap's (times, phases)."""
    phase = np.interp(disc_s - delay_s, *phi)
    return np.angle(np.exp(1j * (rf_phase[n] - phase)))


def chain_delay(rf_phase, phi, n, disc_s) -> float:
    """The delay that best aligns the RF carrier with S5's phase."""
    best, best_delay = -1.0, 0.0
    for delay in np.arange(-DELAY_SEARCH_S, DELAY_SEARCH_S + DELAY_STEP_S / 2, DELAY_STEP_S):
        coherence = abs(np.mean(np.exp(1j * carrier_residual(rf_phase, phi, n, disc_s, delay))))
        if coherence > best:
            best, best_delay = coherence, float(delay)
    return best_delay


def check_run(r, playback: dict, std) -> tuple[dict, bool]:
    frame_s = std.frame_period_s
    truth = json.loads((r.directory / "rf.playback.json").read_text())
    segments = truth["segments"]
    tap = r.tap("fm_phase_modulator")
    phi = (tap.times(), tap.samples)
    rf = ra.read_rf(r.rf_path, r.profile)
    rf_phase = np.angle(ra.analytic_signal(rf, RF_RATE_HZ, CARRIER_BAND_HZ))

    # The offsets against the geometry.
    expected = expected_offsets(playback, r.geometry, frame_s)
    limit = CAV_OFFSET_LIMIT_S if r.geometry.format == "cav" else CLV_OFFSET_LIMIT_S
    offset_errors = ([abs(s["disc_offset_s"] - e) for s, e in zip(segments, expected)]
                     if len(expected) == len(segments) else [math.inf])
    offsets_ok = max(offset_errors) <= limit

    # Each segment's samples, away from its splices.
    def samples(segment):
        first = math.ceil((segment["start_s"] + SPLICE_GUARD_S) * RF_RATE_HZ)
        end = math.floor((segment["end_s"] - SPLICE_GUARD_S) * RF_RATE_HZ)
        n = np.arange(max(first, 0), min(end, rf.size))
        return n, n / RF_RATE_HZ

    n0, tau0 = samples(segments[0])
    stride = max(1, n0.size // 200_000)
    delay = chain_delay(rf_phase, phi, n0[::stride], tau0[::stride] + segments[0]["disc_offset_s"])

    rows, means = [], []
    residual_ok, wrong_ok = True, True
    for k, segment in enumerate(segments):
        n, tau = samples(segment)
        residual = carrier_residual(rf_phase, phi, n, tau + segment["disc_offset_s"], delay)
        phasor = np.mean(np.exp(1j * residual))
        mean = float(np.angle(phasor))
        rms = float(np.sqrt(np.mean(np.angle(np.exp(1j * (residual - mean))) ** 2)))
        means.append(mean)
        row = {"segment": k, "samples": int(n.size), "coherence": float(abs(phasor)),
               "residual_mean_rad": mean, "residual_rms_rad": rms}
        residual_ok &= abs(phasor) >= SEGMENT_COHERENCE_MINIMUM
        if k > 0:
            wrong = carrier_residual(rf_phase, phi, n,
                                     tau + segments[k - 1]["disc_offset_s"], delay)
            coherence = float(abs(np.mean(np.exp(1j * wrong))))
            row["previous_offset_coherence"] = coherence
            wrong_ok &= coherence <= WRONG_OFFSET_COHERENCE_LIMIT
        rows.append(row)
    spread = max(abs(math.remainder(m - means[0], 2 * math.pi)) for m in means)
    means_ok = spread <= SEGMENT_MEAN_LIMIT_RAD

    # The splices the truth lists, from its segments.
    lines = std.lines_per_frame
    splices_ok = len(truth["splices"]) == len(segments) - 1
    for k, splice in enumerate(truth["splices"]):
        before, after = segments[k], segments[k + 1]
        time = after["start_s"]
        expected_from = position(time + before["disc_offset_s"], frame_s, lines)
        expected_to = position(time + after["disc_offset_s"], frame_s, lines)
        first = truth["input_first_frame"]
        got_from = (splice["from"]["frame"] - first, splice["from"]["field"], splice["from"]["line"])
        got_to = (splice["to"]["frame"] - first, splice["to"]["field"], splice["to"]["line"])
        splices_ok &= (got_from == expected_from and got_to == expected_to
                       and splice["rf_sample"] == math.ceil(time * RF_RATE_HZ - 1e-9 * RF_RATE_HZ))

    passed = offsets_ok and residual_ok and means_ok and wrong_ok and splices_ok
    return {"run": r.name, "segments": len(segments),
            "offset_error_s": max(offset_errors), "offsets_pass": offsets_ok,
            "chain_delay_ns": delay * 1e9, "segment_mean_spread_rad": spread,
            "rows": rows, "splices_pass": splices_ok, "pass": passed}, passed


def check_played_efm(r, playback: dict, clock, efm_path, first_frame: int) -> tuple[dict, bool]:
    """The truth's EFM bit spans against the geometry's offsets, and the
    played t-values against the input placed independently and cut there."""
    truth = json.loads((r.directory / "rf.playback.json").read_text())
    segments = truth["segments"]
    played = np.fromfile(r.directory / "rf.played.efm", dtype=np.uint8)
    stretches = em.read_truth(efm_path, clock)
    starts = np.concatenate([s.run_starts() for s in stretches])
    t_values = np.concatenate([s.t_values for s in stretches])
    ends = starts + t_values
    offsets = expected_offsets(playback, r.geometry, clock.frame_s)
    rows, span_error, ok, written = [], 0, len(segments) == len(offsets), 0
    for k, (segment, offset) in enumerate(zip(segments, offsets)):
        span = [math.ceil(float(em.bit_of(segment[key] + offset, first_frame, clock))
                          - 1e-9 * em.F_BIT_HZ) for key in ("start_s", "end_s")]
        got = (segment["first_efm_bit"], segment["end_efm_bit"])
        span_error = max(span_error, abs(got[0] - span[0]), abs(got[1] - span[1]))
        within = (starts >= got[0]) & (ends <= got[1])
        expected = t_values[within].astype(np.uint8)
        first, end = segment["first_played_t_value"], segment["end_played_t_value"]
        bytes_ok = (first == written and np.array_equal(played[first:end], expected))
        if expected.size:
            runs = (int(starts[within][0]), int(ends[within][-1]))
        else:
            runs = got
        runs_ok = (segment["first_whole_run_bit"], segment["end_whole_run_bit"]) == runs
        written = end
        ok &= bytes_ok and runs_ok
        rows.append({"segment": k, "first_efm_bit": got[0], "end_efm_bit": got[1],
                     "t_values": int(expected.size), "equal": bool(bytes_ok and runs_ok)})
    ok &= written == played.size and span_error == 0
    return {"run": r.name, "segments": len(segments), "span_error_bits": span_error,
            "played_t_values": int(played.size), "rows": rows, "pass": bool(ok)}, bool(ok)


def run_efm_check(runner, name, cvbs, efm_path, frames, geometry, clock, tracks) -> tuple:
    """Runs an EFM disc with playback events: (result, (check name, passed))."""
    first, count = frames
    playback = efm_playback(clock.frame_s, tracks)
    print(f"ld-creator: {name}", flush=True)
    r = runner.disc(name, cvbs, first, geometry, "ideal", [],
                    blocks={"playback_mechanics": {"playback": playback}}, frames=count,
                    inputs={"efm_path": str(efm_path)})
    result, ok = check_played_efm(r, playback, clock, efm_path, first)
    return result, (f"S10 playback events ({clock.name} EFM): each segment's channel bits from "
                    "the geometry, the played t-values against the input cut at them", ok)


def efm_report(result) -> list:
    yes = lambda ok: "yes" if ok else "NO"
    lines = ["", f"Played EFM, {result['run']}: the input `.efm` placed by the E1 timing "
             "contract and cut at each segment's channel bits, against `.played.efm`.", "",
             "| Segment | Channel bits | Whole t-values | Equal |", "|---|---|---|---|"]
    for row in result["rows"]:
        lines.append(f"| {row['segment']} | {row['first_efm_bit']}–{row['end_efm_bit']} "
                     f"| {row['t_values']} | {yes(row['equal'])} |")
    lines += ["", f"- Spans against the geometry within {result['span_error_bits']} bits; "
              f"{result['played_t_values']} t-values played. Pass: {yes(result['pass'])}."]
    return lines


def run_checks(runner, profile, cav_geometry, clv_geometry, cvbs) -> tuple[dict, list]:
    """Runs the playback-event checks: (results, [(check name, passed)])."""
    std = profile.std
    frame_s = std.frame_period_s
    results, checks = {}, []
    for name, geometry, playback in (
            ("cav_055_playback", cav_geometry, cav_playback(frame_s)),
            (f"clv_{clv_geometry.linear_velocity_m_s:g}_playback", clv_geometry,
             clv_playback(frame_s))):
        print(f"ld-creator: {name}", flush=True)
        r = runner.disc(name, cvbs, 0, geometry, "ideal", ["fm_phase_modulator"],
                        blocks={"playback_mechanics": {"playback": playback}}, frames=FRAMES)
        results[name], ok = check_run(r, playback, std)
        checks.append((f"S10 playback events ({geometry.format.upper()}): segment offsets "
                       "from the geometry, the RF carrier against S5 at the recording time "
                       "the truth names, the splices", ok))
    return results, checks


def report(results) -> list:
    yes = lambda ok: "yes" if ok else "NO"
    lines = ["", "## Playback events (S10, S11)", "",
             f"{FRAMES} frames of the test patterns, the ideal capture. Coherence: "
             "|mean e^{i(arg z_RF − φ)}| over a segment, φ the S5 phase at the recording "
             "time the truth names; with the previous segment's offset in its place for the "
             "last column.", "",
             "| Run | Segment | Samples | Coherence | Residual RMS | Previous offset |",
             "|---|---|---|---|---|---|"]
    for name, run in results.items():
        for row in run["rows"]:
            previous = row.get("previous_offset_coherence")
            lines.append(f"| {name} | {row['segment']} | {row['samples']} "
                         f"| {row['coherence']:.4f} | {row['residual_rms_rad']:.3f} rad "
                         f"| {'' if previous is None else f'{previous:.3f}'} |")
    lines.append("")
    for name, run in results.items():
        lines.append(f"- {name}: offsets against the geometry within "
                     f"{run['offset_error_s']:.2e} s (pass: {yes(run['offsets_pass'])}); "
                     f"segment means within {run['segment_mean_spread_rad']:.2e} rad; "
                     f"chain delay {run['chain_delay_ns']:.1f} ns; splices "
                     f"{yes(run['splices_pass'])}. Pass: {yes(run['pass'])}.")
    return lines
