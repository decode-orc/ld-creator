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

And the loss of tracking (S10 note, "Loss of tracking", "Start-up"; S11
note, "Loss of tracking"):

- the photocurrent's carrier power at static tracking offsets up to half
  the pitch, against the prediction from the cross-track transfer
  H(ν; y₀) (`rf_analysis.readout_transfer_pit`) and the on-track spectra;
- a slow crossing's photocurrent, at the instants its S-curve passes each
  of those offsets, against the static run at that offset;
- the RF carrier through a start-up's run-up against S5 at the recording
  time from the speed profile integrated here, and its frequency in
  windows against S5's scaled by the speed.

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

# Loss of tracking. The pits of the crosstalk sweep (round_trip.py's PITS),
# read by the linear model with the neighbours recorded.
TRACKING_BLOCKS = {"disc_replicator": {"pit_width_um": 0.8, "wall_angle_deg": 45},
                   "optical_readout": {"model": "linear", "adjacent_tracks": "recorded"}}
WALL_RUN_M = ra.READOUT_WAVELENGTH_M / (4 * ra.SUBSTRATE_INDEX)  # 45° walls, optimum depth
# Offsets in pitches, to half the pitch: on S11's nodes (every p/32 from 0)
# and half-way between two (8.5/32 and 14.5/32), where the blend is
# furthest from a node.
OFFSET_FRACTIONS = (0.0, 0.125, 8.5 / 32, 0.375, 14.5 / 32, 0.5)
NODE_SPACING_PITCHES = 1 / 32
# Up to 12.5 MHz, and below CUTOFF_FRACTION of the optical cutoff
# 2·NA/λ·v, where H is zero (55 mm CAV: 13.09 MHz NTSC, 10.92 MHz PAL).
OFFSET_BAND_HZ = (3e6, 12.5e6)
CUTOFF_FRACTION = 0.95
OFFSET_FREQUENCIES = 49
# The crossing: one track out over CROSSING_S from 1.2 frames in; its
# photocurrent is compared with the static run's within ±CROSSING_WINDOW_S
# of each instant. The offset moves by up to 0.03 nm in that time, which
# changes the photocurrent by under 4·10⁻⁴ of its AC part (over ±10 µs the
# change, 1.2 nm, would dominate).
CROSSING_S = 0.02
CROSSING_WINDOW_S = 0.25e-6
# Pass limits: the carrier power against the prediction (the frames'
# carriers are uncorrelated, which leaves a cross term of a few hundredths
# of a dB); the crossing against the static read, its AC part and its mean
# level separately. At a node, within CROSSING_NODE_LIMIT. At half the
# pitch the crossing's nearest track changes at the window's centre, from
# reading tracks −1, 0, +1 to 0, +1, +2, while the static read keeps −1, 0,
# +1; so there only the half-window before the centre is compared.
# Between nodes, within twice the blend's error predicted from H(ν; y₀):
# for the AC part the largest over the carrier band
# (BLEND_FREQUENCIES_HZ), for the mean level at ν = 0, relative to the
# pits' share of it, 1 − mean.
OFFSET_POWER_LIMIT_DB = 0.2
CROSSING_NODE_LIMIT = 1e-3
BLEND_FREQUENCIES_HZ = (4e6, 6e6, 8.1e6, 10e6, 12e6)
# The run-up: half speed to nominal over 10 ms, about a quarter of a
# revolution of drift; the carrier's frequency in windows of
# RUN_UP_WINDOW_S.
RUN_UP = {"speed_fraction": 0.5, "run_up_ms": 10}
RUN_UP_WINDOW_S = 200e-6
RUN_UP_FREQUENCY_LIMIT = 1e-3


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


# S10 note, "Loss of tracking": the crossing's trapezoid of cross-track
# speed, accelerating over a of it and braking over b, peak v.
CROSSING_A, CROSSING_B = 0.01, 0.15
CROSSING_V = 1 / (1 - CROSSING_A / 2 - CROSSING_B / 2)
# S10 note, "Start-up": the run-up's even acceleration over k of it.
RUN_UP_K = 0.85


def crossing_shape_inverse(y: float) -> float:
    """s with S(s) = y, S the crossing's path: v·s²/(2a) to a, v·(s − a/2)
    to 1 − b, then 1 − v·(1 − s)²/(2b)."""
    a, b, v = CROSSING_A, CROSSING_B, CROSSING_V
    if y <= v * a / 2:
        return math.sqrt(2 * a * y / v)
    if y <= 1 - v * b / 2:
        return y / v + a / 2
    return 1 - math.sqrt(2 * b * (1 - y) / v)


def run_up_shape(x: np.ndarray) -> np.ndarray:
    """f(x) of the run-up: c·x to k, then 1 − c·(1 − x)²/(2(1 − k)), c = 2/(1 + k)."""
    k = RUN_UP_K
    c = 2 / (1 + k)
    return np.where(x <= k, c * x, 1 - c * (1 - x) ** 2 / (2 * (1 - k)))


def band_power(x: np.ndarray, rate_hz: float, band_hz, frequencies=None):
    """The AC power of x in a band, and its spectrum at `frequencies`."""
    spectrum = np.fft.rfft(x - x.mean())
    f = np.fft.rfftfreq(x.size, 1 / rate_hz)
    power = np.abs(spectrum) ** 2
    inside = (f >= band_hz[0]) & (f < band_hz[1])
    if frequencies is None:
        return float(power[inside].sum())
    # The power in bins about each frequency: what the prediction weights.
    edges = np.concatenate([[band_hz[0]], 0.5 * (frequencies[1:] + frequencies[:-1]),
                            [band_hz[1]]])
    return np.array([power[(f >= a) & (f < b)].sum() for a, b in zip(edges[:-1], edges[1:])])


def check_offsets(static, crossing, geometry, frame_s: float) -> tuple[dict, bool]:
    """Static offsets against the prediction, and the crossing against them.

    `static` maps each offset fraction to its run (four frames, no
    playback); frame 1's window has a recorded neighbour on each side. Prediction: the photocurrent's power at f is Σ_k |H(ν; kp − δ)/
    H(ν; 0)|²·P_k(f), P_k the on-track power of the frame track k reads
    (CAV: the same window one frame earlier or later), ν = f/v.
    """
    p = geometry.track_pitch_m
    speed = 2 * math.pi * geometry.start_radius_m / frame_s
    cutoff_hz = 2 * 0.40 / ra.READOUT_WAVELENGTH_M * speed
    band = (OFFSET_BAND_HZ[0], min(OFFSET_BAND_HZ[1], CUTOFF_FRACTION * cutoff_hz))
    frequencies = np.linspace(*band, OFFSET_FREQUENCIES)
    centres = frequencies

    def transfer(y):
        return np.array([ra.readout_transfer_pit(f / speed, 0.8e-6, WALL_RUN_M, math.pi,
                                                 0.40, y) for f in centres])

    on_track = transfer(0.0)
    taps = {d: r.tap("optical_readout") for d, r in static.items()}
    rate = taps[0.0].rate_hz
    begin, end = frame_s + 1e-3, 2 * frame_s - 1e-3

    def window(tap, shift):
        return tap.window(begin + shift, end + shift)[1]

    # On track: the three frames' spectra in the middle frame's window.
    spectra = {k: band_power(window(taps[0.0], k * frame_s), rate, band, frequencies)
               for k in (-1, 0, 1)}
    reference = float(spectra[0].sum())
    rows, power_ok = [], True
    for d in OFFSET_FRACTIONS:
        delta = d * p
        predicted = sum(spectra[k] * (transfer(k * p - delta) / on_track) ** 2 for k in (-1, 0, 1))
        expected_db = 10 * math.log10(float(predicted.sum()) / reference)
        measured_db = 10 * math.log10(band_power(window(taps[d], 0.0), rate, band)
                                      / band_power(window(taps[0.0], 0.0), rate, band))
        power_ok &= abs(measured_db - expected_db) <= OFFSET_POWER_LIMIT_DB
        rows.append({"offset_pitches": d, "offset_um": delta * 1e6,
                     "predicted_db": expected_db, "measured_db": measured_db})

    # The blend's error between nodes, from the transfer: each track's H at
    # the offset against the nodes' blended, the largest over the band.
    def blend_error(d, frequencies):
        below = math.floor(d / NODE_SPACING_PITCHES + 1e-9) * NODE_SPACING_PITCHES
        if abs(d - below) < 1e-9:
            return 0.0
        w = (d - below) / NODE_SPACING_PITCHES
        worst = 0.0
        for f in frequencies:
            def h(y):
                return ra.readout_transfer_pit(f / speed, 0.8e-6, WALL_RUN_M, math.pi, 0.40, y)
            exact = np.array([h(k * p - d * p) for k in (-1, 0, 1)])
            blended = np.array([(1 - w) * h(k * p - below * p)
                                + w * h(k * p - (below + NODE_SPACING_PITCHES) * p)
                                for k in (-1, 0, 1)])
            if f == 0.0:
                # The mean level: the tracks' gains add.
                error = abs(blended.sum() - exact.sum()) / abs(exact.sum())
            else:
                error = float(np.linalg.norm(blended - exact) / np.linalg.norm(exact))
            if not math.isfinite(error):
                raise ValueError(f"blend error at {f / 1e6:g} MHz is not finite")
            worst = max(worst, error)
        return worst

    # The crossing at the instants its offset is each of the static ones.
    tap = crossing.tap("optical_readout")
    start = 1.2 * frame_s
    crossing_ok = True
    for row in rows:
        d = row["offset_pitches"]
        at = start + CROSSING_S * crossing_shape_inverse(d)
        after = 0.0 if d == 0.5 else CROSSING_WINDOW_S
        _, got = tap.window(at - CROSSING_WINDOW_S, at + after)
        _, want = taps[d].window(at - CROSSING_WINDOW_S, at + after)
        size = min(got.size, want.size)
        got, want = got[:size], want[:size]
        difference = got - want
        error = float(np.std(difference) / np.std(want))
        # The pits' share of the mean level, over a millisecond of the
        # static read.
        _, around = taps[d].window(at - 0.5e-3, at + 0.5e-3)
        mean_error = float(abs(difference.mean()) / (1 - around.mean()))
        predicted = blend_error(d, [f for f in BLEND_FREQUENCIES_HZ if f < band[1]])
        predicted_mean = blend_error(d, (0.0,))
        limit = CROSSING_NODE_LIMIT if predicted == 0.0 else 2 * predicted
        mean_limit = CROSSING_NODE_LIMIT if predicted_mean == 0.0 else 2 * predicted_mean
        row.update({"crossing_error": error, "blend_error_predicted": predicted,
                    "crossing_mean_error": mean_error,
                    "blend_mean_error_predicted": predicted_mean})
        crossing_ok &= error <= limit and mean_error <= mean_limit
    # Before the crossing the read is the static one at offset 0.
    before = (frame_s + 1e-3, start - 1e-3)
    _, got = tap.window(*before)
    _, want = taps[0.0].window(*before)
    size = min(got.size, want.size)
    on_track_error = float(np.max(np.abs(got[:size] - want[:size])))
    crossing_ok &= on_track_error <= 1e-12
    passed = power_ok and crossing_ok
    return {"rows": rows, "band_hz": band, "on_track_error": on_track_error,
            "power_pass": power_ok,
            "crossing_pass": crossing_ok, "pass": passed}, passed


def run_up_warp(segment: dict):
    """W(d) and W′(d) of a start-up segment, by integrating its speed
    profile (S10 note, "Start-up": s₀ for T_h, then s₀ + (1 − s₀)·f(x)
    over T_r, then 1) on a 0.1 µs grid."""
    s0, hold, ramp = segment["speed_start"], segment["hold_s"], segment["ramp_s"]
    d = np.arange(0.0, segment["end_s"] - segment["start_s"] + 1e-7, 1e-7)
    x = np.clip((d - hold) / ramp, 0.0, 1.0)
    speed = np.where(d <= hold, s0, s0 + (1 - s0) * run_up_shape(x))
    warp = np.concatenate([[0.0], np.cumsum(0.5 * (speed[1:] + speed[:-1]) * 1e-7)])
    return d, warp, speed


def check_run_up(r) -> tuple[dict, bool]:
    """The RF carrier through the run-up against S5 at t′ = Δ + W(τ)."""
    truth = json.loads((r.directory / "rf.playback.json").read_text())
    first, after = truth["segments"][0], truth["segments"][1]
    tap = r.tap("fm_phase_modulator")
    phi = (tap.times(), tap.samples)
    rf = ra.read_rf(r.rf_path, r.profile)
    rf_phase = np.angle(ra.analytic_signal(rf, RF_RATE_HZ, CARRIER_BAND_HZ))
    d, warp, speed = run_up_warp(first)

    def disc_time(tau):
        return first["disc_offset_s"] + np.interp(tau - first["start_s"], d, warp)

    # The chain's delay from the nominal-speed read after the loop closes.
    n_after = np.arange(math.ceil((after["start_s"] + 1e-3) * RF_RATE_HZ),
                        min(rf.size, math.floor((after["end_s"] - 1e-3) * RF_RATE_HZ)))
    n_after = n_after[::max(1, n_after.size // 200_000)]
    delay = chain_delay(rf_phase, phi, n_after, n_after / RF_RATE_HZ + after["disc_offset_s"])

    ramp_end = first["hold_s"] + first["ramp_s"]
    n = np.arange(math.ceil(20e-6 * RF_RATE_HZ), math.floor((ramp_end - 20e-6) * RF_RATE_HZ))
    tau = n / RF_RATE_HZ
    residual = carrier_residual(rf_phase, phi, n, disc_time(tau - delay), 0.0)
    coherence = float(abs(np.mean(np.exp(1j * residual))))
    nominal = carrier_residual(rf_phase, phi, n, tau + first["disc_offset_s"], delay)
    nominal_coherence = float(abs(np.mean(np.exp(1j * nominal))))

    # The frequency in windows: the RF's phase slope against S5's along
    # the recording time read, times the speed.
    unwrapped_rf = np.unwrap(rf_phase)
    phi_unwrapped = (phi[0], np.unwrap(phi[1]))
    rows, worst = [], 0.0
    for start in np.arange(50e-6, ramp_end - RUN_UP_WINDOW_S, 4 * RUN_UP_WINDOW_S):
        m = np.arange(math.ceil(start * RF_RATE_HZ),
                      math.floor((start + RUN_UP_WINDOW_S) * RF_RATE_HZ))
        t = m / RF_RATE_HZ
        measured = ra.phase_slope_frequency(t, unwrapped_rf[m])
        predicted = ra.phase_slope_frequency(t, np.interp(disc_time(t - delay), *phi_unwrapped))
        error = abs(measured / predicted - 1)
        worst = max(worst, error)
        rows.append({"start_ms": start * 1e3, "speed": float(np.interp(start, d, speed)),
                     "measured_mhz": measured / 1e6, "predicted_mhz": predicted / 1e6,
                     "relative_error": error})
    passed = (coherence >= SEGMENT_COHERENCE_MINIMUM
              and nominal_coherence <= WRONG_OFFSET_COHERENCE_LIMIT
              and worst <= RUN_UP_FREQUENCY_LIMIT)
    return {"run": r.name, "coherence": coherence, "nominal_coherence": nominal_coherence,
            "chain_delay_ns": delay * 1e9, "worst_frequency_error": worst, "rows": rows,
            "pass": passed}, passed


def run_tracking_checks(runner, profile, cav_geometry, cvbs) -> tuple[dict, list]:
    """The loss-of-tracking checks: (results, [(check name, passed)])."""
    frame_s = profile.std.frame_period_s
    p_um = cav_geometry.track_pitch_m * 1e6
    static = {}
    for d in OFFSET_FRACTIONS:
        name = f"cav_055_offset_{round(d * 64)}_64p"
        print(f"ld-creator: {name}", flush=True)
        static[d] = runner.disc(
            name, cvbs, 0, cav_geometry, "ideal", ["optical_readout"],
            blocks={**TRACKING_BLOCKS,
                    "playback_mechanics": {"tracking_offset_um": round(d * p_um, 6)}},
            frames=4)
    print("ld-creator: cav_055_crossing", flush=True)
    crossing = runner.disc(
        "cav_055_crossing", cvbs, 0, cav_geometry, "ideal", ["optical_readout"],
        blocks={**TRACKING_BLOCKS, "playback_mechanics": {"playback": {
            "field_count": 4, "jumps": [{"kind": "unintended", "time_s": 1.2 * frame_s,
                                         "tracks": 1, "crossing_us": CROSSING_S * 1e6}]}}},
        frames=4, tap_frames=2)
    results, checks = {}, []
    results["offsets"], ok = check_offsets(static, crossing, cav_geometry, frame_s)
    checks.append(("S11 loss of tracking: carrier power at offsets to half the pitch against "
                   "the cross-track prediction, and a crossing against the static reads", ok))
    print("ld-creator: cav_055_run_up", flush=True)
    run_up = runner.disc(
        "cav_055_run_up", cvbs, 0, cav_geometry, "ideal", ["fm_phase_modulator"],
        blocks={**TRACKING_BLOCKS, "playback_mechanics": {"playback": {
            "field_count": 4, "start_up": RUN_UP}}},
        frames=2)
    results["run_up"], ok = check_run_up(run_up)
    checks.append(("S10 start-up: the RF carrier through the run-up against S5 at the "
                   "recording time of the integrated speed profile", ok))
    return results, checks


def tracking_report(results) -> list:
    yes = lambda ok: "yes" if ok else "NO"
    offsets, run_up = results["offsets"], results["run_up"]
    lines = ["", "## Loss of tracking (S10, S11)", "",
             f"Photocurrent carrier power ({offsets['band_hz'][0] / 1e6:g}–"
             f"{offsets['band_hz'][1] / 1e6:.4g} MHz) at static tracking offsets, against the "
             "prediction from the cross-track transfer and the on-track spectra; a crossing "
             f"over {CROSSING_S * 1e3:g} ms against the static read at each offset (within "
             f"±{CROSSING_WINDOW_S * 1e6:g} µs; at half the pitch the half before it, as the "
             "crossing's nearest track changes there): the difference's AC part relative to the "
             "static read's, and its mean relative to the pits' share of the mean level, "
             "1 − mean; between nodes, the blend's error predicted from the transfer.", "",
             "| Offset | Predicted | Measured | Crossing: AC | Blend: AC | Crossing: mean "
             "| Blend: mean |",
             "|---|---|---|---|---|---|---|"]
    for row in offsets["rows"]:
        lines.append(f"| {row['offset_pitches']:.4g} p ({row['offset_um']:.3f} µm) "
                     f"| {row['predicted_db']:.2f} dB | {row['measured_db']:.2f} dB "
                     f"| {row['crossing_error']:.1e} | {row['blend_error_predicted']:.1e} "
                     f"| {row['crossing_mean_error']:.1e} "
                     f"| {row['blend_mean_error_predicted']:.1e} |")
    lines += ["", f"- On track before the crossing, largest difference "
              f"{offsets['on_track_error']:.1e}. Power pass: {yes(offsets['power_pass'])}; "
              f"crossing pass: {yes(offsets['crossing_pass'])}.", "",
              f"Run-up ({run_up['run']}): carrier coherence with S5 at the integrated "
              f"recording time {run_up['coherence']:.4f}, at nominal speed "
              f"{run_up['nominal_coherence']:.3f}; chain delay {run_up['chain_delay_ns']:.1f} ns.",
              "", "| From | Speed | RF carrier | S5 × speed | Relative error |",
              "|---|---|---|---|---|"]
    for row in run_up["rows"]:
        lines.append(f"| {row['start_ms']:.2f} ms | {row['speed']:.3f} "
                     f"| {row['measured_mhz']:.4f} MHz | {row['predicted_mhz']:.4f} MHz "
                     f"| {row['relative_error']:.1e} |")
    lines += ["", f"- Largest frequency error {run_up['worst_frequency_error']:.1e}. "
              f"Pass: {yes(run_up['pass'])}."]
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
