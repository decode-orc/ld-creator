# Player events: track jumps, lead-in and lead-out — implementation plan

Extend the disc model beyond a player that reads the spiral forward without
interruption. A real player also:

- jumps whole tracks during field blanking on CAV discs, for still pictures,
  step, slow, fast and reverse play (BBC RD 1986/01 §1.1; IEC 60857 and
  IEC 60856, introduction);
- jumps tracks it was not told to, mid-field, on a damaged disc or a signal
  its tracking servo handles badly (BBC RD 1986/01 §5.1.1);
- starts reading in the lead-in area and runs on into the lead-out area
  (IEC 60857 and IEC 60856 §4.9–4.14, §10.1.1–10.1.2, §10.2.1–10.2.3);
- stops at a picture stop code on CAV (§10.1.4).

The RF ld-creator writes today is one forward read of the input's frames,
starting at 0H of line 1, inside the programme area. A decoder's handling
of field sequence, repeated and missing pictures, splices mid-field, and
the lead-in and lead-out codes therefore goes untested. This plan adds the
events to the model, writes their truth, and judges a decode against it.

Scope: NTSC and PAL, CAV and CLV, video with analogue audio or EFM.

**Status.** Phases 1 and 2 are done (Phase 1 on 2026-12-10, `18274cd`;
Phase 2 on 2026-12-11, `faa3184` and `49beb34`). Nothing in them is open.
The jump crossing (D4), which this plan left unscheduled, was modelled and
judged by the [signal-loss plan](signal-loss-and-artefacts-plan.md)
(complete 2026-12-12), and is no longer open in HLD §7.
The model is in the [S10](disc-model/s10-playback-mechanics.md#playback-events)
and [S11](disc-model/s11-optical-readout.md#playback-events) notes, the
truth in the published RF output reference, and the results in the
metrics documents, "Playback events", and the
[findings](ld-decode-findings.md#playback-events). Where the work departs
from a task below:

- Task 1.2's unit tests use the real `CuttingTrajectory`, not a mock: its
  closed-form spirals give the expected offsets exactly.
- Task 1.4's independent check compares the RF carrier's phase with S5's,
  sample by sample in every segment, rather than its instantaneous
  frequency either side of each splice: the phase difference is the same
  constant in every segment, and is lost if the previous segment's offset
  is used instead.
- The time-base limit is checked over the run's whole radius range, which
  holds every radius a playback visits.

---

## Ground rules

The ground rules of the [modulation plan](ntsc-video-modulation-plan.md#ground-rules)
and the [HLD open-points plan](hld-open-points-plan.md#ground-rules) apply
unchanged. That means the prediction comes before the run, and the ideal
player with no events gives byte-identical RF, taps and resolved projects
on both standards. In addition:

- **The design comes from the player and the standard, not the decoder.**
  What a player does, and what its RF looks like, are taken from IEC 60857
  and IEC 60856, the secondary sources and ld-creator's own model. ld-decode
  is used only through its command line and outputs, as in
  [ld-decode findings](ld-decode-findings.md); its source is not read to
  decide what to model, what to test or what a pass is.
- **The truth is what the player read.** For every field period of the RF,
  the truth names the disc field the spot read, or the splice where it
  left one track for another. A decode is judged against that sequence, not
  against the input file's order.
- **Defects belong to the disc** (open-points plan). A CAV still frame
  shows the same defects on every read, and a jump back meets the same
  defects again.
- **Events are deterministic.** A run's events come from its project. Any
  random event placement is seeded from the project and independent of
  block size, thread count and host.
- **Two phases, and no rerun of the existing round trips.**
  - Phase 1 changes the model. Its end checks are:
    - the build;
    - the unit tests and the script self-tests;
    - the functional tests;
    - `verify_stages.py`;
    - both standards' hash checks;
    - `mkdocs build --strict`.
  - The same set took 18 minutes at the last end check.
  - While the hashes are unchanged, the existing RF is byte-identical, and
    so are its decodes. The existing round trips, impairments and sweeps
    are therefore not rerun. If a hash moves, the change that moved it is
    a fault to fix, not a result to restate.
  - Only Phase 2 decodes anything, and only its own playback runs.
  - Within Phase 1, a task runs the unit tests and only the runs its own
    prediction needs.

---

## Sources

| Fact | Source |
|------|--------|
| CAV allows still pictures and slow motion; CLV does not allow still pictures | IEC 60857 and IEC 60856, introduction |
| Players jump complete tracks in the field blanking period for still pictures and non-standard speeds | BBC RD 1986/01 §1.1 |
| A jump is a pulse added to the radial (tracking) servo's loop, followed by compensation so the spot stays on the new track; the tracking mirror is close to a second-order system, ξ ≈ 0.35, ω_n ≈ 250 rad/s | Isailović 1985 §3.7.3 |
| Player features: freeze frame, frame-by-frame forward and reverse, scan, slow motion forward and reverse, search, autostop | Isailović 1985 §1.2 |
| Unintended track jumping on a disc whose signal disturbs the tracking servo | BBC RD 1986/01 §5.1.1 |
| Lead-in tracks start at or inside 53.5 mm; the programme starts at or outside 55 mm and ends at or inside 145 mm (12-inch); lead-out tracks follow the programme directly, at least 2 mm | IEC 60857 and IEC 60856 §4.9–4.14 |
| Lead-in code 88FFFF on lines 17, 18, 280, 281 (PAL 17, 18, 330, 331) for at least 1.5 mm before the programme; lead-out code 80EEEE for at least 2 mm after it | IEC 60857 and IEC 60856 §10.1.1, §10.1.2 |
| Picture stop code 82CFFF (CAV only) switches the player to still picture | IEC 60857 and IEC 60856 §10.1.4 |
| A chapter number's zero stop bit, for 400 tracks, disables the player's search action | IEC 60857 and IEC 60856 §10.1.5 |
| NTSC FM code: white flag on line 11 for 1.5 mm of lead-in; on lines 11 and 274 for at least 600 tracks of lead-out; picture number 0 in the lead-in and frozen at the last programme picture in the lead-out | IEC 60857 §10.2.1–10.2.3 |

None of the sources gives the spot's path during a jump: its duration, the
RF as it crosses the tracks between, or how long the servo takes to settle.
The plan therefore uses an instantaneous jump, and leaves the crossing
[unscheduled](#not-scheduled-the-jump-crossing-d4) (since modelled by the
signal-loss plan).

---

## What exists and what changes

The state before Phase 1, and what the plan changes in it.

- **S10, the spot's path.** `ISpotTrajectory` (`spot_trajectory.h`) maps
  playback time to arc length along the track, x_s(τ). The interface
  requires x_s to be strictly increasing and invertible, and every
  trajectory (`LockedSpotTrajectory`, `ImpairedSpotTrajectory`) is a
  continuous forward read. A jump makes x_s discontinuous, and a jump back
  makes it non-monotonic.
- **S11, the readout.** The three renderers (`edge_sum_renderer.cpp`,
  `multi_track_renderer.cpp`, `phase_pit_renderer.cpp`) are fed pit edges
  in arc order. They wait on a watermark, `ArcLengthAt(complete_until_s)`,
  and drop edges the spot has passed. Crosstalk keeps one revolution of
  edges either side. A jump back needs edges that were dropped, and a jump
  forward needs edges not yet cut.
- **The run's length.** `disc_run.cpp` sets the readout's sample count and
  end arc length from the input's frame count. With events, the RF's
  length is the playback duration, which is no longer the recording
  duration.
- **Truths keyed to input frames.** The dropout truth (`dropout_truth.cpp`)
  places each crossing in cutting time and converts arc to time with
  `TimeAtArcLength`. Under a jump back, one arc is read more than once.
- **The comparator.** `cvbs_compare._pair_frames` pairs decoded frames to
  the truth by picture number. It notes repeated pictures, missing
  pictures and frames that start on field 2, then skips them. None of
  these is judged.
- **Area limits.** The validator treats the whole run as programme area.
  It checks the run's end against §4.12's 145 mm (`kMaximumEndRadiusMm`),
  so a lead-out past 145 mm needs `allow_out_of_tolerance`. Nothing checks
  that the lead-in reaches 53.5 mm or that the lead-out is 2 mm long.
  `start_radius_mm` already accepts 41.5–150 mm.
- **The input already carries the areas.** videosynth writes lead-in and
  lead-out sections with their codes (`area: lead_in`, `area: lead_out`
  in the round-trip projects). The CVBS file does not record which frames
  are which area.

---

## Decisions

Taken with the user on 2026-12-10, before Phase 1.

| # | Decision | Decided |
|---|----------|----------|
| D1 | How a run's events are written | An explicit list in `playback_mechanics.playback`, and nothing else. It gives where to start (frame and field, or an arc offset for a start at any angle), and the jumps. Each jump has a kind (`commanded` or `unintended`), a signed track count and a repeat count. A commanded jump gives a field number and is placed in that field's blanking; an unintended jump gives a time in seconds. ld-creator has no named modes. A helper in `round_trip.py` writes the lists for still, step, slow, fast and reverse play (Task 2.2) |
| D2 | Which events | Commanded jumps on CAV: still, step forward and back, slow, fast and reverse at whole-field rates; picture stop. Unintended jumps on CAV and CLV: forward or back, any track count, at any instant; and a repeating jump back, the "sticking" player. A start at any disc angle, and a run from the lead-in through the programme into the lead-out. **Not in scope:** scan and search across many tracks (no source for the RF while the spot sweeps across tracks); spin-up, focus acquisition and spin-down |
| D3 | Commanded jumps on CLV | All refused by the validator. Commanded jumps are the field-aligned modes of play, and IEC 60857 and IEC 60856 say CLV does not allow still pictures. Unintended jumps on CLV are allowed |
| D4 | The jump itself | Instantaneous: the spot leaves one track and reads the same disc angle on the other. A commanded jump is placed in the field blanking (BBC RD 1986/01 §1.1). The crossing and the servo's settling are [not scheduled](#not-scheduled-the-jump-crossing-d4) here (since modelled by the signal-loss plan) |
| D5 | Lead-in and lead-out geometry | Two new `disc_cutter` keys give the input's programme frames, the first and the last. The validator applies §4.10–4.14 per area: the programme from at least 55 mm to at most 145 mm, the lead-in up to the programme, the lead-out at least 2 mm long. Without the keys every frame is programme, as today |
| D6 | What a decode is judged on | The order of fields it outputs, against the played sequence. Each whole field's content, with the existing metrics. The VBI codes of every field, including the lead-in, lead-out and picture stop codes. Audio and EFM errors confined to a window around each splice. A field containing a splice is reported, not judged, because no source says what a decoder should output for one. The comparator's notes on repeats and gaps become metrics |
| D7 | Holding the edges a jump needs | A retained store, bounded at 4 GB of edges (Task 1.1, with the user). S10 passes on only the edges within the arc intervals the schedule reads, each widened by a revolution and the 2 mm defect margin; the S11 renderers keep every edge from the lowest arc still to be read, and find their window again after a jump. Measured: 1.628 × 10⁷ edges/s on NTSC and 1.415 × 10⁷ on PAL, the same on CAV inner, outer and CLV (the prediction of 1.6–2.0 × 10⁷ held on NTSC; PAL is below it, its carrier being lower), about 13–14 MB of edges per frame at 24 bytes an edge. A disc run takes 0.23 s/frame (NTSC) and 0.33 s/frame (PAL) with the ideal readout, about 0.5–0.7 s/frame with the phase-pit model and 2.3–2.8 s/frame with crosstalk (peak 0.65 GB); S1–S9 take at most 0.17 s/frame. The cases: a 300-frame still frame holds three revolutions of edges (about 40 MB); a 2× reverse play over 100 frames holds the 100 frames (about 1.3 GB); a forward jump of 1000 tracks holds little, and S1–S9 still pass the skipped frames (about 3 minutes); a 900-track lead-in is a forward read. The validator refuses a schedule whose retained recording time, at the bound of two edges per cycle of the highest carrier, exceeds 4 GB: about 8.5 s of recording on NTSC and 10.5 s on PAL. A per-segment pass of S1–S9 was rejected: the integrator and IIR states of S4, S5, S7 and A2–A4 cannot be restored at a segment's start without replaying the run from its beginning |

---

## Phase 1 — The model and its truth

### Task 1.1 — Edge record and design choice (D7)

- Measure the pit edges per second of RF on NTSC and PAL, CAV inner and
  outer and CLV, and their memory at the renderers' precision. Measure a
  disc run's time per frame on the same projects.
- For each D7 design, compute the peak memory and run time of:
  - a 300-frame still frame;
  - a 2× reverse play over 100 frames;
  - a forward unintended jump of 1000 tracks;
  - a 900-track lead-in (1.5 mm at 1.6667 µm).
- **Prediction, before measuring:** about 2 edges per carrier cycle, so
  1.6–2.0 × 10⁷ edges per second on both standards.
- For the per-segment design, establish from the code whether S1–S9 can
  restore their state (the S5 phase above all) at a segment's start, or
  must replay the run from its beginning, and cost it accordingly.
- **Outcome:** the design, agreed with the user and recorded as D7 with
  the numbers. The
  memory bound goes into the S10 note, and the validator refuses a
  schedule that exceeds it.

### Task 1.2 — The playback schedule

- Add a `PlaybackSchedule` (`include/ld_creator/playback_mechanics/`):
  the D1 event list, resolved into forward segments. Each segment gives the
  playback interval and the recording-time offset that maps it onto the
  disc.
- **The offset of a jump of N tracks:**
  - on CAV, exactly N revolution periods;
  - on CLV, the recording time of N revolutions at the jump's radius,
    found from `CuttingTrajectory`'s turns, at the same disc angle.
- Generalise the trajectory interface:
  - Each segment is an `ISpotTrajectory` that is strictly increasing
    within its segment, so S10's existing eccentricity, time-base and
    Newton inverse apply unchanged.
  - A segment's time-base phase follows the disc angle, so the spindle
    keeps its rotation phase across a jump.
- Validator:
  - D1 and D3: a commanded jump only on CAV, and only at a field's
    blanking;
  - the radius bounds for every segment;
  - the time-base check over the radii the schedule actually visits.
- Unit tests, with a mock cutting trajectory:
  - a still frame repeats the same arc interval;
  - a jump lands at the same disc angle;
  - the CLV offset matches N revolutions;
  - the segment boundaries are exact to 10⁻¹⁵ s.

### Task 1.3 — Rendering across segments

- Implement D7 in the S11 renderers. A segment boundary resets the
  renderer's arc position and window. The phase-pit model and crosstalk
  read the new track's neighbours from the same record.
- S12–S14 run unchanged in playback time. Their filters carry their state
  across the splice, as a player's would.
- The RF's sample count is the schedule's playback duration. Both passes
  of a disc run (the capture level and the write) use the schedule.
- **Prediction:** a jump of 0 tracks at a field's blanking gives RF
  byte-identical to the run without it. A still frame of one revolution,
  read twice, gives two identical spans of photocurrent before S12. This
  holds on all three readout models, with the ideal player.
- **Check:** with no `playback` block, `regression_hashes.py check` on
  both standards is unchanged.

### Task 1.4 — Independent verification

- Extend `verify_stages.py` (shares no code with ld-creator). From the
  resolved schedule and the S5 phase tap, it predicts the RF carrier phase
  at each segment's start. It checks the instantaneous frequency on either
  side of each splice against the frames the truth names.


### Task 1.5 — Field sequence truth

- Write `<name>.playback.json` beside the RF:
  - for each field period, the input frame and field read, the RF sample
    span, and whether it is whole or spliced;
  - for a spliced field, the line and sample of the splice and the field
    on each side.
- Its schema is documented in [RF output](../../docs/reference/rf-output.md).

### Task 1.6 — Truths that follow the schedule

- **The dropout truth.** Each defect crossing is placed by segment, so a
  defect read twice appears twice. A spliced field carries no
  `dropout_run` row for the splice itself; the splice is in the playback
  truth.
- **Analogue audio.** A played-audio WAV: the input audio cut and joined by
  the schedule's recording-time map, at the input's rate.
- **EFM.** The played t-values, cut and joined the same way, with the
  splice positions listed.
- Unit tests: a still frame repeats one revolution of audio and EFM; a
  forward jump removes the skipped span.

### Task 1.7 — Lead-in and lead-out geometry (D5)

- Add the programme-frame keys and the validator's per-area checks, and
  record the areas in the resolved project.
- Without the keys, a run's limits are unchanged, so existing projects
  validate as before.

### Task 1.8 — Lead-in and lead-out programmes

- videosynth programmes that carry the §10.1.1–10.1.2 and (NTSC)
  §10.2.1–10.2.3 codes on both standards, CAV and CLV:
  - the last frames of a lead-in;
  - a short programme with a picture stop and a chapter change;
  - the first frames of a lead-out.
- A full 1.5 mm lead-in on CAV is 900 frames (NTSC, 1.6667 µm pitch):
  about 3.5–5 minutes with the ideal readout, and about 35–42 minutes
  with the phase-pit model and crosstalk (Task 1.1). It is one optional
  run, not part of the default set.
- Confirm that videosynth writes the picture stop code (§10.1.4) and the
  CLV lead-in and lead-out time codes. If one is missing, report it to
  videosynth rather than add it here.

### Task 1.9 — Model documentation

- The S10 and S11 notes, and a register row for every new parameter.
- [Playback mechanics](../../docs/mastering-process/playback-mechanics.md),
  [project file](../../docs/reference/project-file.md) and
  [RF output](../../docs/reference/rf-output.md).
- HLD §1 and §2: the events, the schedule and the played truth.

**End of Phase 1:** the checks listed under
[Ground rules](#ground-rules), once.

---

## Phase 2 — Judging a decode

### Task 2.1 — Metrics

Defined in both round-trip metrics documents before any run:

| Metric | What it measures |
|--------|------------------|
| J1 | Field sequence: every whole played field is in the decode, in order, with its parity; none is invented. Judged: 100 % |
| J2 | Whole-field content: the existing video metrics on each whole field, against the ideal disc's decode of the same field. Judged at the existing thresholds |
| J3 | Recovery: lines after a splice until the decoded lines match the truth within the video thresholds. Reported |
| J4 | VBI: picture numbers, picture stop, chapter, lead-in and lead-out codes on every whole field. Judged: 100 % |
| J5 | Analogue audio: residual against the played audio outside a window around each splice. Judged at the existing audio thresholds. Inside the window it is reported |
| J6 | EFM: block errors outside a window around each splice (the CIRC interleave's reach, as decision D7 of the open-points plan) within Amendment 2 §13.1.6; decode-orc's output against the played EFM. Judged |

`cvbs_compare.py` and `cvbs_compare_pal.py` pair by the playback truth,
not by picture number alone, so a repeated picture is paired to each of
its reads.

### Task 2.2 — Round-trip runs

A helper in `round_trip.py` writes each mode of play as a D1 jump list:
still, step forward and back, slow, fast and reverse. Unit tests in
`test_round_trip.py` check each list's fields against the mode.
`round_trip.py --playback` runs:

- On each standard:
  - **CAV:** still frame, step forward and back, slow ½, fast ×3,
    reverse ×1, picture stop;
  - **CAV and CLV:** an unintended jump forward and back mid-field, and
    sticking;
  - a start at a random angle;
  - a run from lead-in to programme;
  - a run from programme to lead-out.
- Each run's prediction is written first.
- Each run is also decoded by the reference demodulator where its
  time-base handling allows, as in the impairment runs.
- The programmes are short, 20–50 frames each. About 30 runs, at about a
  second per frame plus the decode, should take an hour or two in total.
  The measured time is recorded with the results.

### Task 2.3 — Findings and close-out

- Discrepancies are triaged as in [ld-decode findings](ld-decode-findings.md).
  Each is either attributed or recorded as an unattributed row with its
  evidence.
- [Round-trip testing](../../docs/user-manual/round-trip-testing.md): the
  playback runs and their metrics.
- HLD §7: the scope exclusions of D2, and the jump crossing below, as open
  questions, each with what would close it.
- The end checks: the unit tests and self-tests, and `mkdocs build
  --strict`. Phase 2 changes no model code, so the hashes are not rerun.

---

## Not scheduled: the jump crossing (D4)

**Now modelled** by Phase 1 of the
[signal loss plan](signal-loss-and-artefacts-plan.md): a jump with a
`crossing_us` moves the spot across the tracks, and the servo settles after
it ([S10 note](disc-model/s10-playback-mechanics.md#loss-of-tracking)). A
jump without one is still instantaneous. Phase 3 of that plan judged a
decode of it on both standards: ld-decode invents no field, and a CAV
field after a crossing matches the forward read at once but at one PAL
crossing ([findings](ld-decode-findings.md#signal-loss-and-artefacts)).
The notes below are kept as the record of what was planned.

Phases 1 and 2 use an instantaneous jump. Modelling the crossing itself is
left until a decode shows that it matters, or a source gives the crossing's
duration and the RF during it. It would take:

- **The model**, written into the [S10 note](disc-model/s10-playback-mechanics.md):
  - the crossing as a cross-track offset that moves from one track to the
    next over a set duration, at most the field blanking for a commanded
    jump;
  - the settling as the second-order response of Isailović §3.7.3 to the
    residual offset.
  - Each parameter is a **Model choice** with a register row and stated
    bounds.
- **A time-varying cross-track readout.** Today the offset is static
  (`tracking_offset_um`), limited to ±0.5 µm, and reads one neighbour on
  each side. A crossing passes half the pitch (0.83 µm at 1.6667 µm), and a
  jump of N tracks reads N − 1 tracks between, so the readout's reach
  grows with the offset. The crossing needs pit geometry, as the tracking
  offset does.
- **A prediction:** the RF amplitude dips during the crossing, by the
  readout's cross-track response. The `sweep_crosstalk_offset_*` runs
  measure that response at 0.1 and 0.2 µm; it would be extended to half the
  pitch before the run.
