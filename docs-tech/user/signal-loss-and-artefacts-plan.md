# Signal loss, player artefacts and laser rot — implementation plan

Extend the disc model to three conditions that real captures contain and
ld-creator cannot yet generate (the
[coverage gaps](ld-decode-coverage-gaps.md)):

1. **Loss of tracking and start-up.** The spot crossing tracks during a
   jump or with the tracking loop open, focus acquisition, and the spindle
   running up before the programme. Today every field ld-creator writes
   has intact sync: jumps are instantaneous, and a run starts at full
   speed, in focus, on track (HLD §1.1 and §7; playback-events plan D4).
2. **Player and capture artefacts.** A reflection in the RF path between
   player and capture device, discrete spurs from the player's own clocks,
   and intermodulation the player adds to the recorded signal. Today the
   player is linear and spur-free, and the capture has no reflection.
3. **Laser rot.** Corrosion of the reflective layer, which degrades the
   signal over areas of the disc and adds noise instead of only taking
   signal away. Today every defect is a reflectivity or modulation loss.

Scope: NTSC and PAL, CAV and CLV, video with analogue audio or EFM.

**Status.** Phase 1 (loss of tracking and start-up) complete, 2026-12-12; Phase 2 (player artefacts and laser rot) complete, 2026-12-12; Phase 3 (judging a decode) complete, 2026-12-12. The plan is complete.

---

## Ground rules

The ground rules of the [playback events plan](playback-events-plan.md#ground-rules)
apply unchanged. That means the prediction comes before the run, events
are deterministic and seeded, defects belong to the disc, and the ideal
player with none of the new keys gives byte-identical RF, taps and resolved
projects on both standards. In addition:

- **No input from ld-decode's source.** The
  [coverage gaps](ld-decode-coverage-gaps.md) note names the conditions
  only. Every frequency, level, duration and shape in this plan comes from
  a player's documentation, a standard, the secondary sources, ld-creator's
  own model, or a measurement of a real capture with ld-creator's own
  scripts. A number that appears in the coverage note is used only if one
  of those sources gives it too. ld-decode is used through its command line
  and outputs only.
- **Measure before modelling an artefact.** Phase 2 adds no artefact the
  survey (Task 2.1) has not found on a real capture. An artefact that no
  capture shows is recorded as not observed and is not modelled.
- **Off by default.** Every new block or key is absent by default, and is
  then exactly the existing model.
- **End checks** are those of the playback events plan, run at the end of
  Phases 1 and 2. The full `verify_stages.py` (its audio step needs more
  than 12 GB) runs one standard at a time under a 24 GB memory cap
  (`systemd-run --user --scope -p MemoryMax=24G -p MemorySwapMax=0`).

---

## Sources

| What | Source |
|------|--------|
| Start-up order: tray in, slide to its start position, disc detected, tilt control, laser on, focus control (focus found from `FPI` and the zero crossing of the focus error), turntable to speed, radial loop closed, motor locked to the read-out video, frame lock, TBC active, then the lead-in code is read and course pulses take the spot to picture 1; until then the outputs carry a reference sync | VP415 service guide, circuit description, "Start-up sequence" (Fig. CR1, CR2) |
| Turntable control in three regimes: acceleration at minimum PWM duty, frequency control from 1500 rpm, then phase lock to the video | VP415 service guide, circuit description, "Motor control: three regimes" |
| A jump: the radial loop switch `RLS` opens the loop, and course pulses `CP1` (forward) or `CP2` (reverse) throw the mirror across one or more tracks; the mirror's range is limited, so larger moves go to the slide; "instant jump of up to 50 frames" | VP415 service guide, module M and circuit description "Radial"; VP400 series features |
| The servo's settling as a second-order response | Isailović 1985 §3.7.3 (as cited in the playback events plan) |
| With the tracking loop open, the tracking error and the RF sum signal cycle as tracks pass the spot (the Lissajous checks); the RF at TP1-1 is set to 300 mV ± 20 mV | LD-V4300D service manual, adjustments 7–10 |
| Radial deviation up to 160 µm per revolution; eccentricity | IEC 60857 and IEC 60856 §4.18.1 |
| The depth of focus | IEC 60857 and IEC 60856 §11.3.2 |
| The player's crystals and clocks (digital audio, TBC, character generator) | LD-V4300D service manual: parts lists, schematics, adjustment table |
| The audio carriers (NTSC 146.25 and 178.75 fH, 2.3011 and 2.8125 MHz; PAL 43.75 and 68.25 fH, 0.6836 and 1.0664 MHz) and the 44.1 kHz EFM sample rate | IEC 60857 and IEC 60856 §8 ([A4 note](disc-model/a04-audio-subcarrier-modulator.md)); IEC 60908 |
| The capture input: impedance, filter, converter | DdD hardware guide and schematic (S13 note) |
| Reflection at a mismatched cable | Transmission-line theory: echo delay twice the cable delay, gain the product of the two reflection coefficients |
| The surface noise model reused for rot | S9 note, "Surface noise" (Badger & Allen) |
| Real captures | [Real-disc validation](real-disc-validation-plan.md) catalogue; the dropout survey of S9 |

**No source gives** the RF while the spot crosses tracks, the duration
of a jump, the spin-up time of a given player, the level of a clock spur,
or how laser rot looks in RF. The crossing RF follows from the existing
readout model (S11) once the spot's path is given. The others are measured
(Task 2.1) or are model choices with stated bounds.

---

## What exists and what changes

| Today | Change |
|-------|--------|
| S10 playback: segments joined by instantaneous jumps | Segments can be joined by a **crossing**: the cross-track offset follows a path over a set duration, then settles |
| S11 readout: static `tracking_offset_um`, ±0.5 µm, one neighbour each side | **Time-varying** cross-track offset over any number of tracks; the readout reaches the tracks the offset passes |
| S10 focus: static `focus_error_um`, ±10 µm | A **focus path** (acquisition), with S11's defocus response extended or bounded to the offsets it reaches |
| S10 time base: speed offset ±100 ppm | A **spindle run-up** segment from a start speed to nominal |
| Playback truth: the disc field read in each field period | Adds the **segment kind** (crossing, open loop, out of focus, run-up) and its span |
| S12 player front end: linear, no spurs | Optional **spurs** and an optional **memoryless nonlinearity**, each only if measured |
| S13 capture: no reflection | Optional **reflection** (delay and gain) |
| S9 defects: reflectivity and modulation losses | A **rot** class: local loss plus local surface noise, in the disc's fixed cells |

---

## Decisions

| # | Topic | Decision |
|---|-------|----------|
| D1 | The crossing path | The cross-track offset moves from 0 to *n* pitches along a symmetric accelerate–decelerate path (the mirror driven by a course pulse, VP415), over a duration that is a key. A commanded jump lasts at most the field blanking. Settling is the Isailović second-order response to a residual offset, with damping and natural frequency as keys. All are **Model choice** with register rows and bounds; Task 2.1 replaces them with measured values where a capture resolves a jump |
| D2 | Open tracking loop | Over an open-loop span the spot holds its radius relative to the spindle. The track moves under it by the spiral's pitch per revolution plus eccentricity, so the crossing rate is **derived** from S8 and S10, with no new parameter |
| D3 | Focus acquisition | A focus-error path from a start offset to 0 at a set rate. Where the offset leaves the range S11's defocus response is valid for, the RF is the detector noise alone (S12), marked in the truth as "no signal" |
| D4 | Run-up | A spindle speed ramp from a start fraction of nominal to nominal, then lock. The ramp's shape follows the VP415's regimes (acceleration, then frequency control, then phase lock); its duration is a key. The run follows the VP415 order: focus, run-up, tracking closed, lead-in read, then a jump to the first programme picture (CAV) |
| D5 | The truth | The playback truth gains a segment kind and span. A field period that holds no complete field read on track is named as such, so a decode is judged on not inventing fields there and on recovering after |
| D6 | Artefacts | Modelled only if Task 2.1 finds them, at the measured level. A spur is a frequency and level (with any sidebands measured). A reflection is a delay and gain. A nonlinearity is a low-order polynomial fitted to measured products beyond what S7 and the pulse-width combination predict |
| D7 | Rot | A defect class: regions of the disc, drawn in fixed cells from the seed, where the readout keeps 1 − δ of the signal and adds surface noise at a local CNR. Extent, density, δ and CNR are **Calibrated** from the captures Task 2.1 finds. If none is found, rot stays a declared model with no claimed realism, or is deferred (the user decides at Task 2.1's close) |

---

## Phase 1 — Loss of tracking and start-up

### Task 1.1 — Model notes and register rows

Write the crossing, open loop, focus path and run-up into the S10 note, and
the time-varying cross-track readout into the S11 note. Include each
equation, its source or model-choice status, and its bounds. Add the
register rows and project keys (under `playback_mechanics.playback`), the
validation rules (commanded jumps within field blanking, CAV only as
today; run-up only at the start of a playback), and the reference
documentation.

### Task 1.2 — Time-varying cross-track readout

Extend S11 to read an offset that changes along the track and passes any
number of tracks. It reads the tracks within reach of the spot at each
offset, using pit geometry as `tracking_offset_um` does. Predict first:
the RF envelope against offset over one pitch, from the existing
cross-track response. The existing crosstalk sweep extended to half the
pitch checks it.

*Done differently:* the round trip's `sweep_crosstalk_offset_*` variants
were not extended. `scripts/verify_stages.py` checks the prediction
instead, on both standards: static offsets from 0 to half the pitch, and a
crossing against them, compared with the photocurrent directly rather than
through a decode ([S11 note](disc-model/s11-optical-readout.md#verification),
"Loss of tracking"). How ld-decode behaves at those offsets is not
measured.

### Task 1.3 — Crossing, settling and open loop

Implement D1 and D2 in the playback schedule. The spot's offset is a
function of playback time, and each crossing or open-loop span becomes a
segment. Unit tests: the path's endpoints and duration, the settling's
overshoot against the closed form, and the open-loop crossing rate against
pitch and eccentricity.

### Task 1.4 — Focus acquisition and run-up

Implement D3 and D4. The run-up scales the read speed, so the carrier,
audio and EFM frequencies scale with it, through the existing time base
with a wider range for this segment only. The focus path drives S11's
defocus. Unit tests against the closed forms; an independent script check
of the carrier frequency during the ramp.

### Task 1.5 — Truth

Write the segment kinds and spans into the playback truth (D5), and the
"no signal" spans into the dropout truth. Update the RF output reference.

### Task 1.6 — Phase end

The end checks. The hashes of every existing project are unchanged.

---

## Phase 2 — Player artefacts and laser rot

### Task 2.1 — Capture survey

With ld-creator's own scripts, and no decoder, measure on the catalogued
captures:

- **Spurs.** Lines in the RF spectrum that do not move with the disc's
  speed, so they are not on the disc. Check each against the player's
  clocks from its service manual. Record frequency, level and any
  sidebands, by player.
- **Reflections.** An echo of the RF at a fixed delay, from the RF's
  autocorrelation or cepstrum. Record delay and gain, by player and cable
  where known.
- **Player intermodulation.** Products of the audio carriers and the video
  carrier beyond what the model predicts for the same disc from S7 and
  the pulse-width combination.
- **Rot.** Captures of discs with visible rot. Record where it is on the
  disc, its extent, its depth and the local noise against the clean
  neighbourhood.
- **Jumps and start-up.** Where a capture holds a jump, a search or a
  player's start, measure the crossing time, settling and run-up, to
  replace the D1, D3 and D4 model choices.

Report each finding, and each artefact not observed, in the
[findings](ld-decode-findings.md) and the outliers register. Close with the
user's decision on D7 if no rot capture exists.

*Done:* `scripts/artefact_survey.py` (modes `start`, `jumps`, `products`,
`echo`, `rot`; self-tests in `scripts/test_artefact_survey.py`), written
up in the findings, ["Capture artefacts"](ld-decode-findings.md#capture-artefacts),
and the outliers register (G13–G15). A rot capture exists (Dragon's Lair
1983 disc B, with two sound copies), so D7 needed no decision. The
measured values replace D1's and D4's shapes:

- **D1.** The crossing is a trapezoid of cross-track speed (1 %
  accelerating, 15 % braking), not the symmetric path. The captures'
  multi-track jumps outlast the field blanking, so the blanking bound now
  applies to a commanded jump of one track only. Settling is not resolved
  and stays a model choice.
- **D4.** The run-up accelerates evenly for 85 % of it and then eases into
  nominal speed, in place of 2x − x²; `run_up_ms` reaches 20 s, as the
  captures' run-ups do.
- **D3** is not resolved: focus and spin-up cannot be told apart on the
  carrier. It stays a model choice.

None of the regression projects has a crossing or a start-up, so their
hashes are unchanged.

### Task 2.2 — Capture reflection

If Task 2.1 found one: an `rf_capture` reflection (delay, gain) applied
before the anti-alias filter, with the transmission-line derivation in
the S13 note. Unit test against an impulse.

*Not observed, so not modelled* (S13 note, "Reflection: not observed";
register `S13.reflection`).

### Task 2.3 — Player spurs and nonlinearity

If Task 2.1 found them: `player_front_end` spurs (frequency, level,
sidebands) and a memoryless nonlinearity, each **Calibrated** to the
survey, by player profile. Unit tests: the spur's line in the spectrum;
the nonlinearity's products against the closed form for two tones.

*Done for the spurs; no nonlinearity is observed* (S12 note, "Spurs" and
"Nonlinearity: not observed"). `player_front_end.spurs` is a list of
lines, each a frequency, level and phase; a sideband is a line of its own.
The measured sets are tabled per player in the S12 note rather than built
in as profiles, since most of the captures' players differ in their
lines; a project copies a player's lines. Only lines that hold in play at
their lead level are kept. *Added:* the capture's own 10 MHz line, found
on every player, is `rf_capture.spurs` (S13 note, "Spurs"). Unit tests in
`tests/unit/test_signal_artefacts.cpp`: a line's level and phase by a
least-squares fit, its value depending only on the sample index, and its
place at the test point.

### Task 2.4 — Laser rot

Implement D7 as a `disc_replicator.defects.rot` class, reusing the S9
surface-noise generator with a local CNR. It writes its spans to the
dropout truth, with a class field so a decode can be judged separately on
rot and on losses.

*Done* (S9 note, "Laser rot"; register `S9.defect_rot`). The local CNR
falls linearly outward (68.5 dB at 55 mm, −0.204 dB/mm), and the loss
1 − δ grows outward (0.032 dB/mm, declared 0 at 55 mm, as the captures'
gains differ), applied as a factor of the defects' reflectivity. Coverage
is 1, as on the measured disc. The spans go to a table of their own,
`ld_creator_truth_span` with class `rot`, written only with rot, so the
dropout table of every existing project is unchanged.

### Task 2.5 — Phase end

The end checks; existing hashes unchanged.

*Done,* 2026-12-12: the build (clang-format and clang-tidy clean); 767 unit
tests and 61 functional tests; 310 script self-tests; both standards'
hash checks (NTSC 35 of 35, PAL 31 of 31 projects unchanged);
`verify_stages.py` on each standard under the 24 GB cap; `doc_diagrams.py
--check`; `mkdocs build --strict`. The first `verify_stages.py` run failed
its run-up and crossing checks on both standards: the script's own model
still had Phase 1's shapes. With the measured shapes written into
`playback_checks.py` from the S10 note, both pass on both standards.

---

## Phase 3 — Judging a decode

### Task 3.1 — Metrics

From the truth, without decoder internals:

- **No invented fields.** Every decoded field matches a truth field read
  on track, or lies in a span the truth marks as disturbed.
- **Recovery.** Fields from the end of a disturbance to the first
  correctly decoded field, by segment kind.
- **Start.** `ld-find-start`'s result and ld-decode's first field against
  the truth's first programme field.
- **Dropout detection on rot.** Hit and false-alarm rates against the rot
  spans, beside those for losses.
- **Artefact options.** For each modelled artefact, the decode with the
  matching ld-decode option on and off, and without the artefact. The
  option should bring the decode back towards the clean one, and do
  nothing when the artefact is absent.

*Done,* 2026-12-12: J1 with disturbed reads, J7, J8, R1, R2 and A1–A3 in
the [NTSC metrics](ntsc-round-trip-metrics.md#signal-loss-and-artefacts)
(PAL's differences in the [PAL metrics](pal-round-trip-metrics.md#signal-loss-and-artefacts)),
in `playback_compare.py`, `dropout_compare.py` and `round_trip.py
--signal-loss`, each with its own check and self-tests.

### Task 3.2 — Round-trip runs

Projects for each new condition on both standards: jumps with crossings,
open-loop spans, a full start-up into the lead-in, rot at the surveyed
density, and the measured artefacts. Write each prediction before its run.

*Done,* 2026-12-12: 8 playback runs, 4 rot runs and 5 artefact runs on
NTSC (4 on PAL, which has no CLD-V2600 run). The predictions were written
before the runs; one trial decode of the start-up, made while setting it
up, is disclosed with them. Results are in the metrics documents' Results,
"Signal loss and artefacts (signal-loss plan Task 3.2)".

### Task 3.3 — Findings and close-out

Record the results in the findings and metrics documents. Update HLD §1.1
and §7, so that the crossing and start-up are no longer open questions,
and the [coverage gaps](ld-decode-coverage-gaps.md) note with what is now
covered. Update this plan's status.

*Done,* 2026-12-12:
- The [findings](ld-decode-findings.md#signal-loss-and-artefacts) record
  what is confirmed and add S1–S3:
  - `--rf_echo_cancel` detects an echo on noiseless RF.
  - Rot costs NTSC 3 detections.
  - PAL's first crossing takes 48 lines.
- The start-up's J2 is P3's servo change.
- HLD §1.1 and §6 state that the decode is judged. In §7, the jump
  crossing's row is closed, and the playback row keeps only scan, search
  and spin-down.
- The coverage-gaps note marks gaps 1–4 and 6 as judged.
- The user documentation:
  - [Round-trip testing](../../docs/user-manual/round-trip-testing.md)
    describes the `--signal-loss` runs, J7 and J8, and what they show.
  - The disc model summary and the mastering flow's overview list loss of
    tracking, laser rot and the spurs, which Phases 1 and 2 had added only
    to their process pages.
  - `TESTING.md` describes the runs.
  - The feature notes' index lists this plan and the coverage-gaps note.
  - The playback-events plan marks its jump crossing as taken on here.
- The end checks:
  - 327 script self-tests.
  - `doc_diagrams.py --check`.
  - `mkdocs build --strict`.
  - No C++ changed, so the hashes are unaffected.
