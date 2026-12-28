# HLD open points — plan

A phased plan to close the open points of the
[high-level design](../design/high-level-design.md): physical dropouts
(HLD §1.1, §7), a time-base error with real players' spectrum (§7), the
open rows of the [outliers register](ntsc-model-outliers-plan.md#register)
that model RF can settle without new sources, and the engineering items of
§2.3 and §7. Every task covers NTSC (IEC 60857) and PAL (IEC 60856), CAV
and CLV.

This plan replaces the earlier NTSC dropout and time-base plans, whose
tasks are folded in below.

Some open points cannot be closed by work in this repository: they wait on
a source, a capture or a measurement nobody has. They are listed in
[Open points this plan cannot close](#open-points-this-plan-cannot-close)
with what would unblock each, so the HLD can say why they are still open.

---

## Open points and where they go

| Open point | Where it is recorded | Task |
|------------|----------------------|------|
| Physical dropouts, designed but not implemented | HLD §1.1, §7; S9 note "Disc defects"; register G11, P3 | Phases 1–3 |
| Time-base error with harmonics of the rotation rate, servo wander, speed offset and drift | HLD §7; S10 note; register G9, R9, PAL-R5 | Phase 4 |
| §4.19.1 and §11.3.2 interpolated linearly between 55 and 145 mm | HLD §7; S10 note | Kept (D6b); Task 7.1 moves it out of the open questions |
| Reference demodulator 26 % low at the 8.15 MHz blanking edge | HLD §7; register P12 | Task 5.1 |
| The full-readout bisection of pit geometry, focus and tilt | register P5, P6 | Task 5.2 |
| PAL tilt delay through the full readout | register PAL-P2 | Task 5.2 |
| PAL F1 at 2.3 MHz under t₂ 98 ns and surface noise | register PAL-P3 | Task 5.3 |
| PAL video SNR under surface noise, 6–7 dB better than predicted | HLD §7; register PAL-P4 | Task 5.3 |
| The video change that EFM causes on PAL discs | HLD §7; register PAL-P1, P1 | Task 5.4 |
| EF4's run-out rule (PAL sector 331) | register PAL-P6 | Task 5.5 (D7) |
| PAL truth: D1 step inequality and D2 differential phase from quantisation restarts | register PAL-M1 | Task 5.5 |
| Figure 7d's step inequality reference | register PAL-M2 | Task 5.5 (a reading agreed with the user) |
| `S11.player_readout_fit` against the subcarrier levels, not yet run | register R1 | Task 5.6 |
| Reference demodulator chroma at high saturation: the FM image and the pit train's harmonics (PAL C4 G1 100 % −0.9 %, ±0.3–0.9 % with the carrier phase) | This plan, Phase 4 results | Task 5.7 |
| NTSC L1 and L2 on `sweep_surface_noise_clv` over 1 IRE with the fitted reference | This plan, Task 5.7 outcome | Task 5.8 |
| A disc run takes about a second per frame; not profiled | HLD §7 | Task 6.1 |
| `RAW_S16_*` high-rate presets as input | HLD §7 | Not implemented (D8a); Task 7.1 states why |
| `.lds`, `.ldf` and `.ddd.flac` output "may be added later" | HLD §2.3 | `.ddd.flac` as the default output (D8b); Task 6.2 |
| The EFM level detector of Amendment 2 Figure 25 (rms declared) | HLD §7; S6 note | Settled (decision 6, kept by the user); Task 7.1 moves it out of the open questions |
| An ideal capture (no ADC, amplifier or clock non-idealities) | HLD §7; S13 note | Settled (the user's decision in outliers Task 6.2); Task 7.1 moves it out of the open questions |
| The remaining register rows | register | [Open points this plan cannot close](#open-points-this-plan-cannot-close) |

---

## Ground rules

The ground rules of the [modulation plan](ntsc-video-modulation-plan.md#ground-rules),
the [real-disc plan](real-disc-validation-plan.md#ground-rules) and the
[PAL plan](pal-parity-plan.md) apply unchanged:

- the prediction is written before the run;
- captures are named by catalogue label only;
- the judge is the IEC reference demodulator;
- a fit becomes a `calibrated` register row only if it is checked on data
  it was not fitted to;
- one pipeline for both standards: no per-sample branch on the standard;
  standard-dependent values come from `StandardTiming` or
  `LaserVisionValuesFor`.

In addition:

- **Off is the ideal disc.** With every new key at its default the RF, taps
  and resolved project are byte-identical to today's, on both standards
  (`scripts/regression_hashes.py check`, with `--standard ntsc` and
  `--standard pal`).
- **The long checks run once, at the end of each phase.** The long checks
  are:
  - both standards' full hash checks;
  - `verify_stages.py` on both standards;
  - the functional tests;
  - the round trips' decodes and scores (`round_trip.py`, the DdD
    re-decodes), and restating the metrics values that move.

  Within a phase, a task runs the quick checks only:
  - the unit tests and the script self-tests;
  - `regression_hashes.py check --only` on the projects that use what the
    task changed, on both standards;
  - the runs and decodes its own prediction needs, on the fewest frames
    that judge it.

  A task that names a long check (a rerun, a rescore, a restatement)
  leaves it to its phase's end checks. The phase records their results
  once. If one fails, the tasks that touched what it measures are reopened,
  and after the fix only the failing checks are rerun.
- **Defects belong to the disc.** The defect map is drawn in disc
  coordinates from the project's seed, independent of the run. So:
  - a CAV still frame shows the same defects on every read;
  - two runs of the same disc that start at different frames share the
    defects where they overlap;
  - a time-base error moves when the spot meets a defect, not the defect.
- **Random parts are seeded from the project** and do not depend on block
  size, thread count or host.
- **The truth CVBS stays clean.** The round trip's videosynth programmes
  carry no CVBS-domain dropouts or `laserdisc.channel` impairments (HLD
  §1.1). ld-creator writes the dropout truth itself (Task 2.4).
- Heavy runs are capped with `systemd-run --user --scope -p MemoryMax=12G
  -p MemorySwapMax=0`, and their concurrency is limited.

---

## Decisions

Taken with the user on 2026-12-07, before Phase 0.

| # | Decision | Decided |
|---|----------|---------|
| D1 | Where the dropout positions come from | ld-creator generates its own defect map in disc space and writes the truth. videosynth is not changed |
| D2 | The RF shape of a dropout | Two parts, with each defect's depth and split between them fitted from Phase 1's captures. A *modulation loss*: the pits in the defect are not replicated, so S9 removes their edges (exact, and the same for every S11 model). A *reflectivity loss*: S11 scales the readout by 1 − d, smoothed by the spot. Phase 1 could not measure the split, so the default is a pure reflectivity loss (`modulation_share` 0; Task 1.2) |
| D3 | A defect's shape | Two-dimensional. Point defects are round or elliptical spots, with a size from the size law. Scratches are long, thin lines at an angle to the track. Each track crosses the shape where it meets it, so recurrence on consecutive CAV revolutions and the defect in the neighbours' crosstalk come from the geometry. Added after Phase 1 (Task 1.2): *defocused* defects, discs at a distance from the information layer, read as a reflectivity loss blurred by the beam's footprint there |
| D4 | The §12.2.1 100 µs length bound | The validator bounds the law: the largest defect's longest along-track chord (a spot's largest size, or a scratch's width over the sine of its smallest angle to the track) over the slowest track speed in the run. More than 100 µs is an error unless the key is in `allow_out_of_tolerance`. The run summary reports the longest dropout placed |
| D5 | How the statistics are set | Physical units: defects per cm²; a size law, one of Isailović's three (`a·e^(−bx)`, `a/x²`, `a·e^(−b√x)`), chosen and fitted in Phase 1; a depth distribution and its split (D2). Scratches have their own count, length, width, angle range and depth. Rates per frame follow from the geometry |
| D6a | The time-base components | Harmonics of the rotation rate (amplitude and phase per order, each optionally linear in radius, for PAL-R5's 2nd harmonic); a band-limited wander as a seeded sum of sinusoids, a closed form in τ, so S10's Newton inverse stays exact; a speed offset and a drift |
| D6b | §4.19.1 over a spectrum | Each component weighted by the 30 Hz, 12 dB/octave roll-off. The deterministic components (eccentricity, harmonics, sinusoid) add linearly. The wander counts as 2√2 times its weighted rms and adds to them. The limit stays interpolated linearly between 55 and 145 mm |
| D7 | EF4 and the last sector before a data gap | A sector with data within a stated number of EFM frames of a stream's stop (the reach of the CIRC interleave) is listed, not scored. The same rule holds on both standards, for the truth and the decode |
| D8a | `RAW_S16_*` input | Not implemented. The HLD says why: S2 is exact to its stated bound, and a second input path would double S1's tests and the truth's handling |
| D8b | The RF output format | `<name>.ddd.flac`, the DomesdayDuplicator's FLAC-compressed s16, becomes the default output, at FLAC compression level 8, about 50 % of the `.s16`'s size. `.s16` stays available by an output key. `.lds` is not implemented |

---

## Phase 0 — Preparation

### Task 0.1 — A PAL regression check

`scripts/ntsc_hashes.py` skips PAL, so nothing proves today that a change
leaves PAL RF unchanged.

- Record PAL hashes the same way: every committed PAL project, as committed
  and as a two-frame tap run. Either extend the script with `--standard`
  or add a PAL twin; keep the NTSC record unchanged.
- **Acceptance:** `record` and `check` on both standards on the unchanged
  tree; the script's self-tests; `scripts/README.md` and `TESTING.md`
  updated.

### Task 0.2 — Fold in the two plans

- Remove `ntsc-disc-dropouts-plan.md` and `ntsc-time-base-plan.md`, and
  point their links here: HLD §7, the outliers register (P3, R9, G9, G11,
  PAL-R5), the S9 and S10 notes, the PAL plan, and
  [README.md](README.md).
- **Acceptance:** `grep` finds no link to either file; `mkdocs build
  --strict` passes.

### Results

Done 2026-12-07, on top of `4075a6d`.

- **Task 0.1.** `scripts/ntsc_hashes.py` is now
  `scripts/regression_hashes.py --standard ntsc|pal` (default `ntsc`), with
  one work root and record per standard (`build/ntsc_hashes/`,
  `build/pal_hashes/`). The NTSC record's format and project names are
  unchanged, and the script still finds the same 34 NTSC projects. PAL has
  30. `ideal-pal-cav.yaml` reads `pal_cav.cvbs`, which no videosynth project
  writes, so the script links the PAL bars programme under that name.
  `scripts/test_regression_hashes.py` tests the classification: PAL and
  NTSC programmes that share file names, one standard per committed
  project, and an input for each.

  | Check | Result |
  |---|---|
  | PAL `record`, 30 projects | Recorded at `4075a6d` |
  | PAL `check` | 30 of 30 match |
  | NTSC `check` against the `71505ef` record | 34 of 34 match, without `--ignore-video-standard` |
  | `python3 -m unittest discover -s scripts` | 203 tests pass |

- **Task 0.2.** Both plans are removed. Their links in HLD §4 and §7, the
  outliers register (P3, R9, G9, G11, PAL-R5), the disc-model README, the
  NTSC metrics, the PAL plan, the user site's mastering flow and
  [README.md](README.md) point here. The S9 and S10 notes had no links to
  them. No link to either file remains, every relative link in
  `docs-tech/` resolves, and `mkdocs build --strict` passes.
- `ideal-pal-cav.yaml`'s header no longer says PAL audio and EFM are
  unsupported.

---

## Phase 1 — Dropouts on real discs

### Task 1.1 — Survey

- Write `scripts/dropout_survey.py` on `rf_analysis.detect_dropouts`
  (envelope against its local median, both standards' carrier bands). For
  each dropout, record:
  - its radius, angle and length;
  - its depth, as V₃/V₁ in the terms of §12.2.1 (Figure 17 NTSC, Figure 18
    PAL);
  - its envelope shape and edge time;
  - the split between the carrier's loss and the mean photocurrent's,
    where the capture allows (D2).
- On CAV, link dropouts at the same angle on consecutive revolutions into
  one defect, and estimate its size across the track from how many
  revolutions it spans (D3). Classify linked defects as spots or scratches
  from how their angle moves with radius.
- Run it on every catalogued capture (`scripts/capture_catalogue.py`): the
  NTSC discs and GGV1011 for PAL.
- **Acceptance:**
  - a table per capture in the [NTSC metrics](ntsc-round-trip-metrics.md)
    and [PAL metrics](pal-round-trip-metrics.md): density per cm²;
    the size distribution along and across the track; depth, split and
    edge time; scratches with their length, width and angle;
  - §12.2.1's 100 µs bound checked;
  - the fit of Isailović's three laws to the size distribution, with the
    one chosen;
  - unit tests of the survey on synthetic RF with known dropouts, single
    and recurring.

### Task 1.2 — Write the model

- From Task 1.1, write the S9 note's "Disc defects" section before
  implementation:
  - the map's construction (Task 2.1);
  - the rendering (Task 2.3);
  - the truth (Task 2.4);
  - the keys of D5, their defaults from the captures, and their register
    rows and status;
  - the PAL values.
- Name the key paths with the user.
- **Acceptance:** the section and the register rows reviewed by the user.

### Results

Task 1.1 done 2026-12-07, on top of `e835aec`:

- `scripts/dropout_survey.py` and its 17 self-tests; the survey of 97 NTSC
  captures and both sides of GGV1011, in the
  [NTSC metrics](ntsc-round-trip-metrics.md#dropouts-on-real-discs-hld-open-points-plan-task-11)
  and [PAL metrics](pal-round-trip-metrics.md#dropouts-on-ggv1011-hld-open-points-plan-task-11).
  Two captures were skipped: the catalogue has no format for them.
- The size law: exponential on 7 of the 12 discs with enough spots,
  `a·e^(−b√x)` on 5, `a/x²` on none; none fits well.
- §12.2.1's 100 µs bound is exceeded only on five damaged discs, by
  defocused defects.

The survey changes three of the decisions' premises, for Task 1.2:

- **A third class.** Defocused defects (edges over 1 µs, 130–680 µm, 0.2–1.2 mm
  from the layer) are the only dropouts over 100 µs. D3 has spots and
  scratches only.
- **No long scratches** in any capture.
- **The split of D2 is not measurable**: the player's RF polarity and gain
  below the carrier band set the baseband step's sign and size.

Task 1.2 done 2026-12-07: the S9 note's "Disc defects" section and the
`S9.defect_*` register rows, reviewed by the user. The user took the
defocused class (D3), a reflectivity loss as the default split (D2) and
the key paths under `disc_replicator.defects` (`spots`, `scratches`,
`defocused`).

---

## Phase 2 — Dropouts in ld-creator

### Task 2.1 — The defect map

- New keys in `disc_replicator.defects` (absent by default):
  - `seed`;
  - for spots: a density per cm², the size law and its parameters with a
    minimum and maximum size, an aspect-ratio range, the depth
    distribution and the split;
  - for scratches: a count per disc side, and ranges of length, width,
    angle to the track and depth;
  - for defocused defects (D3, Task 1.2): a density per cm², and ranges of
    diameter, distance from the information layer and depth.

  The key paths and defaults are in the S9 note's "Disc defects" section.
- The map covers the recorded area in fixed polar cells. Each cell's defects
  come from a counter-based generator addressed by the seed and the cell.
  So the map does not depend on the run's frames, and only the cells the
  run's radii reach are drawn. A scratch belongs to the cell of its centre,
  and is found from every cell it crosses.
- A query interface returns, for an interval of arc length on the spiral,
  every shape that meets the track's centre line there, with the crossing
  interval. Neighbour tracks use the same query at their own arc length.
- Validator:
  - range checks on every key;
  - D4's bound, from the slowest track speed in the run (`CuttingTrajectory`
    at the run's radii);
  - `allow_out_of_tolerance` for the bound.
- The resolved project records every effective key.
- **Acceptance:**
  - unit tests: the map's density and size distribution against the law;
    the same map for the same seed at any block size and thread count;
    the same defects in two runs that overlap; crossings of a known spot
    and scratch on CAV and CLV against closed forms;
  - `--validate` reports each error with its key path;
  - the project-file reference and the troubleshooting page updated.

### Task 2.2 — Placement in time

- A defect's crossing becomes a cutting-time interval through the
  trajectory's inverse. S10 then reads it at the playback time its
  trajectory gives, so eccentricity and time-base error move the dropout
  in playback time as they move the pits.
- **Acceptance:** unit tests on both standards: a defect read under
  eccentricity and time-base error at the expected playback time.

### Task 2.3 — Rendering

- *Modulation loss* (D2): S9 removes each edge whose position on the
  track's centre line lies in a defect's modulation part, leaving land.
  Neighbours read the same spiral, so the multi-track renderer sees the
  defect on every track it crosses with no extra work. This is exact for
  the linear, multi-track and phase-pit readouts.
- *Reflectivity loss* (D2): S11 scales each track's contribution by
  1 − d·(m ⊛ h), in every renderer:
  - m is the defect's indicator along that track's centre line;
  - h is the spot's intensity line-spread at that radius.

  The S11 note states the approximation: across the track the spot sees
  the shape only through the followed and neighbour lines.
- Surface noise scales with the signal; S12's detector noise does not.
- A `disc_replicator` diagnostic tap of the defects the run meets: shape,
  disc position, crossing, depth and split.
- The run summary gives the defects met, the longest dropout and the
  share of the run's time in dropout.
- **Acceptance:**
  - unit tests: byte-identical RF with no `defects` block; the same RF at
    any block size and thread count; a single defect's depth and edge on
    the readout against the closed form;
  - the S9 and S11 notes, the parameter register, HLD §1.1, §3.1, §3.3
    and §4 updated;
  - the user manual's impairments and project-file pages updated, for
    both standards.

### Task 2.4 — The dropout truth

- A run with defects writes `<name>.dropouts.meta` next to the RF, in the
  CVBS dropout extension's schema (`dropout_run`, schema version 5):
  - `cvbs_file_id`, `frame_id` and `sample_start`/`sample_count` in the
    input CVBS's coordinates: the frame of the input file and its 4fsc
    clock (NTSC origin 57/90, PAL ½; PAL's 709 379 samples per frame);
  - the run's cutting-time interval, with no time-base error;
  - `severity` the defect's depth as a percentage;
  - one row per crossing per frame, split at frame boundaries.

  The resolved project records its SHA-256.
- A crossing of a neighbour track only is not a row: the followed track
  never meets it.
- **Acceptance:**
  - unit tests of the rows against known crossings on both standards;
  - the file read by `scripts/` and by decode-orc's dropout reader;
  - the output reference page updated.

### Task 2.5 — Independent verification

- `verify_stages.py` (both standards) runs a programme with defects. From
  the RF alone it checks each dropout's position against the truth file,
  and its length and depth against the keys, with the spot edge and the
  time-base displacement predicted. It checks the density of the map, from
  the `disc_replicator` tap, against the law.
- **Acceptance:** each check within its stated tolerance; the S9 note's
  Verification section and `scripts/README.md` updated.

### Results

Done 2026-12-07, on top of `453ac6e`.

- **Task 2.1.** `disc_replicator.defects` with the keys of the S9 note's
  table (the scratch ranges declared), parsed, range-checked with their
  key paths, and written in full to the resolved project. The map
  (`src/disc_replicator/defect_map.cpp`) draws 1 mm polar cells with
  SplitMix64, and `CrossingsIn` answers the query. D4 is checked at the
  run's slowest speed, with `allow_out_of_tolerance` on
  `spots.size_max_um`, `scratches.width_um` and `defocused.diameter_um`.
  The defocused defaults reach 128.6 µs at 55 mm on NTSC, so turning them
  on needs the allowance, as the survey's damaged discs would.
- **Task 2.2.** A crossing is a cutting-time interval; S10 reads it where
  the impaired trajectory meets it (unit tests on both standards).
- **Task 2.3.**
  - `DefectReplicator` removes the edges of modulation losses.
  - `DefectReflectivity` scales the linear, multi-track and phase-pit
    readouts by g; surface noise is scaled by g, detector noise is not.
    Without the block the stages are the unchanged ones (null factor,
    `ExactCopyReplicator`).
  - The `disc_replicator` tap writes D6 and `<path>.defects.csv`.
  - The run logs the defects met, the dropouts, the longest and the
    share of the run in dropout.
  - Notes, register, HLD §1.1, §2.3, §3.1, §3.3, §4, §5 and §7, and the
    user site's replication, disc-model, project-file, taps, output and
    troubleshooting pages updated.
- **Task 2.4.** `<name>.dropouts.meta`, built in memory and written
  through the byte sinks, its SHA-256 in `resolved.dropouts_sha256`. The
  truth of both standards' check runs reads back identically through
  decode-orc's CVBS source and sink (1 238 NTSC and 1 237 PAL rows),
  placed beside a copy of the input as `<cvbs name>.dropouts.meta`.
- **Task 2.5.** `scripts/defect_checks.py`, run by `verify_stages.py`
  (`--skip-defects` leaves it out), with self-tests. Every check passes on
  both standards (S9 note, "Verification"):

  | Check | NTSC | PAL | Tolerance |
  |---|---|---|---|
  | Truth rows equal those rebuilt from the tap | 1 238 of 1 238 | 1 237 of 1 237 | exact |
  | Isolated dropouts' ends against the truth | 571 dropouts, worst 0.105 µs | 656, 0.095 µs | 0.15 µs |
  | Durations against the chords | 0.101 µs | 0.135 µs | 0.30 µs |
  | Plateaus of 2.5 µs or more against 1 − δ (or 0) | 100, worst 0.011 | 178, 0.020 | 0.03 |
  | Defocused 10–90 % edge against 2·u₉₀·ρ_f/v | 15, 1.73 % | 15, 1.49 % | 5 % |
  | Ratio outside every reach; samples clipped | 0.0129; 0 | 0.0126; 0 | 0.02; 0 |
  | Spot, scratch, defocused crossings against the law (z) | +1.42, +2.47, +0.71 | the same map | 3 |
  | Spot chords, KS p; modulation share z | 0.76; +0.59 | the same map | ≥ 0.001; 3 |

  The scratch count's +2.47 is chance: eight more seeds at 10 000
  scratches give 1 121 scratches met against 1 086 expected (+1.05).

Interpretations taken where the plan leaves a choice:

- `modulation_share` is drawn per defect: a defect is either unpressed or
  dimmed, and the truth gives a modulation loss severity 100.
- Between lines, the multi-track and phase-pit models scale the neighbour
  term by √(g₀·g_k), so both reduce to g₀·i when every line has the same
  g (S11 note, "Disc defects").
- The capture's level is measured on the disc without its defects (S13
  note, "Level"; decided with the user in Task 3.2), so away from its
  defects a run's RF is the same disc's without them. The checks take the
  envelope ratio relative to its median, which is then 1.

Checks run:

- `ctest`: 672 of 672 pass. `python3 -m unittest discover -s scripts`:
  226 pass.
- RF and truth byte-identical at 1, 3 and 8 threads, on both standards'
  check projects.
- Off is the ideal disc: `regression_hashes.py check` on a subset,
  covering the linear, multi-track and phase-pit readouts, the carrier
  diagnostic, audio and EFM. NTSC: 13 of 13 match (the examples,
  `end_to_end`, `*_disc`, `*_carrier`, `*_inputs`). PAL: 9 of 9 match
  (the same groups and `pal_round_trip_cav_inner_phase_pit_crosstalk`).
  The other 21 projects of each standard, the long round-trip impairment
  runs, were not run.

Found on the way, not caused by this phase: `verify_stages.py --standard
pal` fails its reference-demodulator check on C4 G1 at 100 %: −1.12 % on
the carrier diagnostic and −1.93 % on the ideal 145 mm disc, against
±1.00 %. The carrier diagnostic has no disc stage. The last passing run
(2026-12-05) used videosynth `657aff5`, and this one used `a7c0467`, pinned
by `4454db0`. Phase 4's results give the cause: the row depends on the
FM carrier's phase, and the videosynth change moved it.

---

## Phase 3 — Dropouts in the round trip

### Task 3.1 — Metrics

Write the metrics before the runs, in both metrics documents:

- **Detection.** ld-decode's dropout list (its field metadata) against the
  truth file:
  - hits, misses and false alarms;
  - start and end error in samples;
  - each by depth and length.

  The tolerance includes the spot edge and the run's time-base error.
- **Effect on the measurements.** The judged video rows on lines a defect
  touches and on lines it does not. The untouched lines are a control: they
  must not change against the baseline.
- **Audio and EFM.** Analogue audio clicks and level around each defect.
  EFM BLER, C1 and C2 against the defect rate. decode-orc's PCM and sectors
  against the truth.
- A comparator self-check on synthetic input: a decode that marks exactly
  the truth's runs scores no misses.
- **Acceptance:** the metrics and thresholds written; the self-check passes.

### Task 3.2 — Runs and triage

- Committed A/B pairs `ntsc_round_trip_cav_inner_dropouts.yaml` and
  `pal_round_trip_cav_inner_dropouts.yaml`, at the densities measured in
  Task 1.1.
- `--sweep` points:
  - depth from 0.5 to 1, at each end of the split;
  - size up to the §12.2.1 bound, and beyond it with
    `allow_out_of_tolerance`;
  - density from Task 1.1's cleanest capture to US 4,500,392's 15 and 50
    per frame;
  - scratches across and along the track;
  - 55 and 145 mm, and CLV.
- With `--audio`: the NTSC audio and EFM discs. PAL runs its analogue disc
  and its EFM disc separately (Amendment 2 §13.4).
- Triage decoder findings into [ld-decode-findings.md](ld-decode-findings.md).
- **Acceptance:**
  - results in both metrics documents;
  - P3 settled or narrowed: the model's BLER at the captures' measured
    densities compared with the real discs';
  - register rows G11 and P3 updated;
  - `scripts/test_round_trip.py` checks each new pair differs from its
    baseline only in the defect keys.

### Results

Done 2026-12-07, on top of `b45adcb`.

- **Task 3.1.** The metrics DO1–DO6 and the A/B over untouched frames are
  in both metrics documents ("Dropouts"), with the predictions written
  before the runs. `scripts/dropout_compare.py` scores ld-decode's
  `.dropouts.meta` against the truth's, with a command line of its own; its
  self-check (a decode that marks exactly the truth's runs) passes on both
  standards.
- **Task 3.2.**
  - `round_trip.py` scores the committed pairs and the `sweep_dropouts_*`
    points, each decoded with ld-decode's defaults and with its servos off,
    and `--audio-dropouts` the audio discs with the defects of the median,
    dense, rotted and CLV captures: NTSC's audio and EFM disc, PAL's
    analogue and EFM discs in turn. The size point near the bound is
    950 µm on NTSC and 800 µm on PAL.
  - The run that judges a disc with defects takes the A/B over the frames
    no dropout touches, with DO2 and DO4; where a dropout touches every
    frame the run is judged on DO2 and DO4, and the report says so.
  - Results: [NTSC](ntsc-round-trip-metrics.md#dropouts-hld-open-points-plan-task-32)
    and [PAL](pal-round-trip-metrics.md#dropouts-hld-open-points-plan-task-32)
    metrics. Findings D1–D9 in
    [ld-decode findings](ld-decode-findings.md#dropouts).
  - P3 narrowed (outliers plan): each dropout adds about one EFM block, so
    the model's BLER is about 4 × 10⁻³ per dropout a frame on NTSC. That
    accounts for Bambi's BLER at its surveyed density, and not Dolby's,
    Cinderella's or the Highlander opening's. On PAL it is about
    3 × 10⁻³, with no PAL EFM capture to compare.
  - Register rows G11 and P3 updated.
  - `test_round_trip.py` checks that each committed pair differs from its
    baseline only in `disc_replicator.defects`.

Interpretations taken where the plan leaves a choice:

- **The capture's level** is measured on the disc without its defects
  (decided with the user). The first NTSC run had measured it with them,
  and one deep defect's undershoot lowered the gain of the whole run by
  5.3 dB, so the DdD's 10 bits requantised every line (C3p 1.35° on
  untouched frames). A deep defect's transient may now clip: 127 samples
  in the NTSC pair. `defect_checks.py` takes the envelope ratio relative
  to its median.
- **The A/B of the audio runs' video** is judged over untouched frames,
  as on the video runs, and the touched frames are reported.
- **A frame that cannot be measured** (a decode flat across the burst, on
  `scratches_along`) is recorded as unmeasured with its error, and refutes
  the A/B if it is among the compared frames; a burst of zero gives no
  phase.
- **DO5 without a floor:** where no audio sample is 5 ms from every defect
  (the rot discs), the worst peak is reported and no click is counted.

Checks run:

- `ctest`: 672 of 672 pass. `python3 -m unittest discover -s scripts`:
  258 pass. `mkdocs build --strict` passes.
- The comparator self-check passes on both standards' runs.
- Off is the ideal disc: `regression_hashes.py check` on Phase 2's subset.
  NTSC: 13 of 13 match; PAL: 9 of 9 match. The other 21 projects of each
  standard were not run.
- The dropout runs: NTSC and PAL, every sweep point with both decodes, and
  the audio discs with fresh references (`build/round_trip*/results.md`).

Found on the way: `--reuse` keeps any RF already in the output directory,
including an audio reference from an older build. The first audio runs met
references from 2026-11-28 (NTSC) and 2026-12-05 (PAL), under which nearly
every sample differed; they were set aside and regenerated before the
results above.

---

## Phase 4 — The time-base spectrum

### Task 4.1 — The spectrum to reproduce

- From `scripts/timebase_spectrum.py` on the 25 NTSC excerpts and
  GGV1011's, state per player:
  - the harmonic amplitudes and phases relative to the eccentricity, and
    their dependence on radius;
  - the wander's spectral density;
  - the period offset and drift.
- Settle R9 first. On Bambi, fit the CLV once-around error against radius
  with an eccentricity plus a spindle-speed error at the rotation rate, and
  say which the data support. Look for a second CLV disc or player in the
  catalogue.
- For PAL-R5, find whether GGV1011's 2nd harmonic, rising with radius, has
  a geometric cause (an elliptic track, a warp). D6a's per-order radius
  slope expresses it either way.
- **Acceptance:** a table in both metrics documents; R9 and PAL-R5
  explained, or left open with their next candidate.

### Task 4.2 — Write the model

- Write D6a's equations and D6b's weighting into the S10 note before
  implementation, with the keys, their register rows and the PAL values.
- Name the key paths with the user, and say which values need
  `allow_out_of_tolerance`.
- **Acceptance:** the section and the register rows reviewed by the user.

### Task 4.3 — Implementation

- Implement the keys in `playback_mechanics`, summed with the
  eccentricity and the existing sinusoid into t′(τ).
- Extend the validator's §4.19.1 check to the whole spectrum by D6b.
- **Acceptance:**
  - unit tests: each component's spectrum; defaults byte-identical on
    both standards; deterministic at any block size and thread count; the
    Newton inverse converged at the largest permitted amplitudes;
  - `verify_stages.py` checks the spectrum from the D7 tap;
  - the S10 note, the register, HLD §3.1, §3.3 and §4, and the user
    manual updated.

### Task 4.4 — Player profiles

- Fit a profile per player from Task 4.1 and check each on excerpts it was
  not fitted to (another radius, year or clamping; GGV1011's two sides).
- **Acceptance:** `calibrated` register rows, or `declared` with the
  reason the held-out check failed.

### Task 4.5 — Round trip

- A/B runs with each profile at 55 and 145 mm and on CLV, on both
  standards. They include the worst NTSC excerpt (CLD-V2800, 15.51 µs
  weighted) and GGV1011's profile, with `allow_out_of_tolerance` where
  needed.
- Judge chroma phase (C2, C3p) and the frequency-response rows, and record
  whether U4 (differential phase) moves.
- Rerun Phase 3's detection metrics with a profile on, since the time-base
  error moves the dropouts in playback time.
- **Acceptance:**
  - results in both metrics documents;
  - decoder findings in [ld-decode-findings.md](ld-decode-findings.md);
  - register rows G9, R9, U4 and PAL-R5 updated.

### Results

Done 2026-12-08, on top of `fcaac19`.

- **Task 4.1.** `scripts/timebase_spectrum.py` reports each capture's
  harmonic phases, the wander's density and slope, and the offset; the
  tables are in both metrics documents ("The time-base spectrum").
  - R9 is explained on three of four players as a speed error at the
    rotation rate, the same term as CAV's fixed-rate part. Where it comes
    from is not settled.
  - PAL-R5 stays open. The 2nd harmonic's rise with radius appears on NTSC
    too, and neither an elliptic track nor a saddle warp explains it.
- **Task 4.2.** The model is in the S10 note, with the keys named with the
  user:
  - a grouped `playback_mechanics.time_base` block holding the sinusoid
    (`sinusoid.{us_pp,hz,phase_deg}`), `rotation_harmonics`, `wander`,
    `speed_offset_ppm` and `speed_drift_ppm_per_s`. The old `time_base_error_*`
    keys are rejected;
  - `allow_out_of_tolerance` per component, at `time_base.sinusoid.us_pp`,
    `time_base.rotation_harmonics` and `time_base.wander`.
- **Task 4.3.**
  - `playback_mechanics` sums every component with the eccentricity into
    t′(τ).
  - The validator checks D6b's weighted sum against §4.19.1 at the run's
    ends, and at every whole mm between them when harmonics are set. It
    also bounds the summed rate modulation, the offset and drift, and each
    harmonic over the run.
  - The unit tests cover each component's spectrum, the defaults, block
    size and thread count, and the Newton inverse at the largest permitted
    amplitudes.
  - `verify_stages.py` recovers all three harmonics from the D7 tap on
    both standards: amplitude to three decimals, phase to 0.1°, and t − τ
    to 3.5 × 10⁻¹⁷ s.
  - The S10 note, register, HLD, user manual, project-file reference and
    troubleshooting are updated.
- **Task 4.4.** Five profiles are in the register (four NTSC players and
  GGV1011's), all `declared`:
  - on one capture a profile holds over radius;
  - across discs and clampings, the speed error, the 2nd harmonic and the
    wander's level do not hold, and orders 3–10 and the wander's slope
    mostly do.
  The metrics documents give the held-out tables.
- **Task 4.5.** Ten NTSC runs and five PAL runs, each PAL run decoded
  twice:
  - no mean measurement moves beyond the predictions, except one F3g mean
    that the run's eccentricity explains;
  - the only refuted rows are single frames of C3p and C3a, within U4's
    scatter and the PAL comparator's floor;
  - U4 does not move;
  - dropout detection is unchanged on both standards.
  - DO4 is refuted against the ideal disc (NTSC worst 0.36 IRE against the
    predicted 0.3; PAL five or six lines over 7 mV). The profile alone
    gives the same lines. Against the profile run without defects, DO4
    matches `density_70`.
  - Findings, and register rows G9, R9, U4 and PAL-R5, are updated.

Interpretations taken where the plan leaves a choice:

- **§4.19.1 and the wander.** The wander is a random process, so it counts
  as 2√2 times its weighted rms, the peak-to-peak of a sinusoid of that
  rms. The speed offset and drift are not counted: they are a constant
  rate, which §4.19.1's weighting removes.
- **The CLV speed error** is carried as order 1 linear through r = 0
  (`us_pp` = 2δ·55 mm/v, `us_pp_per_mm` = 2δ/v), the form R9's fit takes.
- **DO4 with a time-base error.** The dropout run with a profile is
  judged, for its A/B and DO4, against the same profile without defects
  (its `reference` in `round_trip.py`), so both measure the dropouts and
  not the time-base error. Rescored from the same decodes (`--reuse`),
  every run with dropouts is confirmed: DO4's worst is 0.250 IRE on NTSC,
  and 1.71 mV and 1.70 mV on PAL. No other verdict changes.

Checks run:

- `ctest`: 693 of 693 pass. `python3 -m unittest discover -s scripts`:
  267 pass. `mkdocs build --strict` passes.
- Off is the ideal disc. `regression_hashes.py record` on both standards:
  every RF and tap hash is unchanged. The only differences are the
  resolved YAML's renamed keys, whose values match in every project.
- `verify_stages.py`: every NTSC check passes. On PAL every check passes
  except the reference demodulator's C4 G1 100 % (−1.12 % and −1.93 %
  against ±1 %). The same failure, with the same table, occurs at
  `fcaac19` without this phase's changes, so it predates the phase.
- The round trips: `build/round_trip_profiles` and
  `build/round_trip_pal_profiles`.

Found on the way: the PAL reference demodulator's C4 G1 100 % row passed
on 2026-12-05 (−0.61 % and +0.06 %) and fails at `fcaac19`. It depends on
the FM carrier's phase, not on a change to the model.

- At ld-creator `4ae8d31`, PAL `verify_stages.py` with videosynth
  `657aff5` (the lock file left at `a7c0467`) gives the 2026-12-05 table
  and passes.
- The two videosynths' frames differ only on line 6 (field 1's fifth
  post-equalizing pulse, now a line sync) and the 2T pulse on lines 19
  and 332. Line 333, where C4 is measured, is identical.
- Those changes move the integrated FM phase on every later line. On the
  carrier diagnostic with `fm_phase_modulator.initial_phase_rad` at
  kπ/8, k = 0–7, C4 G1 100 % ranges from −0.57 % to −1.16 % (mean
  −0.88 %) with `657aff5`, and from −0.60 % to −1.15 % (mean −0.87 %)
  with `a7c0467`, repeating every π. The 20 % and 60 % rows stay within
  their limits at every phase.

So the check, measured on one frame at one carrier phase, is not
repeatable to its ±1 % limit. `verify_stages.py` now cuts the two judged
runs at an initial phase of 0, π/4, π/2 and 3π/4 and judges each row's
mean, and PAL passes every check. C4 G1 100 % is −0.85 % (−1.12 % to
−0.60 %) on the carrier diagnostic and −0.97 % (−1.93 % to −0.01 %) on
the ideal 145 mm disc. The disc's mean is 0.03 % inside the limit, and its
phase term is three times the carrier diagnostic's.

Both terms are the reference demodulator's, not ld-creator's:

- **The FM mirror image.** At the 100 % bar (348 mV of chroma on 350 mV,
  pre-emphasised to about 1.5 MHz peak deviation on a 7.5 MHz carrier),
  the second lower sideband lies at about −1.4 MHz. The real RF carries
  its mirror at +1.4 MHz, inside the 1.5–16 MHz band, and the analytic
  signal keeps it. On synthetic IEC 60856 FM, decoded by
  `reference_demod.py`'s own functions, this gives −0.90 % over a whole
  record (−0.71 % from the image, −0.24 % from the band edges) and, over
  C4's 3.2 µs window, −1.18 % to −0.62 % with the carrier phase: the
  carrier diagnostic's −1.12 % to −0.57 %. C1 (210 mV) gives −0.33 %,
  measured −0.29 % to −0.32 %. Cancelling the image (estimate θ, rebuild
  e^{jθ}, subtract its mirror and restore its negative-frequency part)
  narrows the carrier diagnostic's range to −0.61 % to −0.43 %.
- **The pit train's harmonics.** The disc's extra swing comes from RF
  between about 13 and 15 MHz, where the third harmonic's chroma
  sidebands fall (3f_c − 2f_s ≈ 13.6 MHz), and `--mtf` divides the
  readout out there. With the band's upper edge at 12 MHz, the disc's
  range narrows from 1.92 % to 0.53 %, the carrier diagnostic's, but the
  means move by −0.5 % as the upper sidebands are cut. Image cancellation
  alone leaves the disc's swing unchanged.

Task 5.7 makes the reference demodulator cancel both. Runs and logs:
`build/c4g1_bisect`.

---

## Phase 5 — Register rows that model RF can settle

Each task writes its prediction first and records the outcome in its
register row, as settled or with its next candidate. The long checks run
once, after the last task ([Phase 5 end checks](#phase-5-end-checks)).

### Task 5.1 — The reference demodulator at 8.15 MHz (P12)

- Trace the chroma path of `scripts/reference_demod.py` (band filter, line
  timing, C1 fit window) on the 8.15 MHz RF. Run 8.10–8.15 MHz in steps
  to find where the loss starts.
- Check PAL's §9.2.2 edges for the same effect.
- **Acceptance:** P12 attributed, with a fix and a self-test if the cause
  is the reference demodulator, or the RF feature named if it is not.

### Task 5.2 — The full-readout bisection (P5, P6, PAL-P2)

- Render the derivation's pit train through S8–S13 and compare it with the
  RF sample by sample (outliers Task 2.4's bisection).
- Make the PAL tilt derivation, and run the reference decoder on the tilted
  PAL RF at 145 mm.
- Tilt's chroma–luma delay reads +2.3 ns from the instantaneous frequency
  and +12.3 ns from the fitted reference (predicted +16.6 ns). Decode
  synthetic FM with a known chroma–luma delay through both decoders, and
  state which one reads it, before the delay is compared with the
  prediction.
- The fitted reference moves NTSC's chroma through the DdD at 145 mm by
  up to 0.79 % (F3g) and the carrier diagnostic by under 0.1, against a
  synthetic prediction of under 0.03 %. Name the stage of the capture
  chain that carries the term the synthetic signal lacks.
- **Acceptance:** P5 and P6 settled or narrowed to one stage; PAL-P2 with
  its derivation; the decoder that reads the tilt delay named; the NTSC
  DdD term placed in one stage.

### Task 5.3 — PAL F1 and SNR (PAL-P3, PAL-P4)

- Run the reference decoder on the PAL plan's Phase 8 RF:
  - at 145 mm under t₂ 98 ns and surface noise (PAL-P3);
  - on the noise RFs, band by band, for the video SNR against the S9
    prediction (PAL-P4).
- Check the NTSC noise runs the same way, to say whether the gap is PAL's
  own.
- **Acceptance:** each placed in the RF or in the decoder; the S9
  prediction corrected if it is the model's.

### Task 5.4 — Video with EFM (PAL-P1, P1)

- Derive the video change from the EFM spectrum, the carrier's deviation
  and a decoder's RF band, on both standards, and check it against
  Amendment 2's video requirements with EFM.
- Test P1's other candidate: the readout of the duty cycle against the
  captures' carrier fall on EFM peaks (NTSC; PAL has no EFM capture).
- **Acceptance:** AV1 and AV2's refutation explained or bounded; P1 and
  PAL-P1 updated.

### Task 5.5 — EF4 and the PAL truth (PAL-P6, PAL-M1, PAL-M2)

- Implement D7 in `efm_compare.py`:
  - derive the interleave's reach in EFM frames from IEC 60908, and state
    it in both metrics documents;
  - apply the rule at every stop, to the truth and the decode;
  - add a self-test.

  Before adopting it, check NTSC's EF4 counts: sector 301 is already
  listed. If the rule also lists sector 300, record that change with the
  user's agreement.
- Trace the PAL truth's quantisation restarts to videosynth or to the
  programme's sections. If videosynth is the cause, raise it there.
- Agree a reading of Figure 7d with the user.
- **Acceptance:** EF4 rescored on both standards; PAL-P6, PAL-M1 and
  PAL-M2 settled or with their next candidate.

### Task 5.6 — `S11.player_readout_fit` on the subcarrier levels (R1)

- Run the test the register names: each fitted player's readout against
  the measured subcarrier levels on the same captures, both standards.
- **Acceptance:** R1 and PAL-R2 updated with the result.

### Task 5.7 — The reference demodulator's FM image and pit-train harmonics

Phase 4's results trace the reference demodulator's chroma error at high
saturation to two terms of the real RF that its analytic signal keeps:
the mirror of the FM sidebands below 0 Hz, and the pit train's harmonic
sidebands inside the 1.5–16 MHz band. On PAL's G1 100 % they give a −0.9 %
mean and a carrier-phase swing of ±0.3 % (carrier diagnostic) and ±0.9 %
(ideal disc at 145 mm), against C4's ±1 %. `verify_stages.py` averages
four carrier phases until this task is done. Do it before Task 5.1: P12's
chroma loss may have the same cause.

- **Prediction**, written before the implementation, for each term and
  standard: the mean and the phase swing of C1 and C4 (NTSC C1 and the
  NTC-7 rows) on the carrier diagnostic and the ideal disc at 55 and
  145 mm, from synthetic FM and pit trains.
- **The image.** After the first demodulation, rebuild a·e^{jθ̂} from the
  estimated phase. Subtract the mirror of its negative-frequency part from
  the analytic signal, restore that part, and iterate to convergence (the
  prototype converges in three passes).
- **The harmonics.** Rebuild the pit train from θ̂ by the S7 edge rule
  (edges at φ = (k + ½)π), pass it through the readout transfer the run
  uses (`--mtf`, or none on the carrier diagnostic), and subtract all but
  its fundamental's band in the same loop. The pit train's harmonics
  follow from IEC 60856 and IEC 60857 alone, so the reference stays
  independent of ld-creator.
- **Self-tests** on synthetic FM and on a synthetic pit train through a
  known transfer, on both standards:
  - C4 G1 100 % over a 3.2 µs window, within ±0.05 % of its whole-record
    value at eight carrier phases;
  - the whole-record gain at 348 mV, at the band edges' loss alone
    (−0.24 % on PAL);
  - the existing tests still pass.
- Rerun the NTSC and PAL `verify_stages.py`, judged at one carrier phase
  again if the swing is within ±0.1 %, and the round trips' reference
  decodes. Restate in both metrics documents every reference chroma value
  that moves by more than 0.1 %.
- **Acceptance:** the reference's C1 and C4 within ±0.1 % of their
  whole-record value at every carrier phase, on the carrier diagnostic and
  the ideal disc, on both standards; the band-edge loss stated in both
  metrics documents; and Task 5.1 told whether P12 shares the cause.

### Task 5.8 — Noise through the fitted reference's inverse readout (NTSC L1, L2)

With the fitted reference, L1 and L2 on NTSC `sweep_surface_noise_clv`
read 1.13 and 1.06 IRE on their worst frames, against 1 IRE; they passed
with the instantaneous-frequency decode. The 1 IRE threshold stays as it
is.

- **Prediction**, written before the runs: the added noise lies where the
  inverse readout's gain is highest, at the top of the band, which the
  fit now uses and the old decode did not.
- Decode the capture with both decoders and compare the noise spectra of
  a flat field band by band, against the readout's transfer at that
  radius.
- If the prediction holds, the cause is the reference's: bound the
  inverse readout's gain where the transfer passes almost nothing, judged
  against the standard's video band, with a self-test that noise there is
  not amplified. List the round trips whose reference decodes use
  `--mtf`; the phase's end checks rerun them and restate the values that
  move.
- If it is refuted, the noise is in the RF: record L1 and L2 as an open
  item with the cause named.
- **Acceptance:** L1 and L2 on `sweep_surface_noise_clv` attributed to the
  reference or to the RF, and the NTSC metrics updated.

### Phase 5 end checks

After the last Phase 5 task, once:

- `ctest`, with the functional tests, and the script self-tests;
- both hash checks in full;
- `verify_stages.py` on both standards;
- the round trips' reference decodes, with Task 5.8's `--mtf` runs if its
  fix changes the reference, and the metrics values that move restated in
  both metrics documents;
- `mkdocs build --strict`.

Checks run:

- `ctest`: 699 of 699 pass. `python3 -m unittest discover -s scripts`:
  280 pass. `mkdocs build --strict` passes.
- Off is the ideal disc. `regression_hashes.py check`: 35 of 35 NTSC
  projects and 31 of 31 PAL projects match.
- `verify_stages.py`: every check passes on both standards (40 NTSC, 35
  PAL).
- The round trips' reference decodes: 44 NTSC and 7 PAL runs with
  `--mtf`, and the blanking and tolerance decodes of Tasks 5.1 and 5.2.
  They broke the NTSC 145 mm runs' VBI codes, which reopened Task 5.2
  (the capture filter's inverse at 145 mm); the 145 mm runs were decoded
  again after its fix, and `verify_stages.py` and the script self-tests
  rerun. The values that move are restated in "The capture filter's
  inverse" of both metrics documents. Runs and logs:
  `build/reference_image`, `build/phase5_end`.

### Results

#### Task 5.7

**Prediction**, written before the implementation. Synthetic IEC FM of a
chroma bar (4.43 MHz on 350 mV, PAL; 3.58 MHz on 50 IRE, NTSC), decoded by
the reference as it is; the gain − 1 over 3.2 µs windows at eight carrier
phases (mean, and range):

| Signal | Current reference | The band edges alone |
|--------|-------------------|----------------------|
| PAL carrier, G1 100 % (350 mV) | −0.91 % (−1.23 to −0.60) | −0.24 % |
| PAL carrier, 210 mV (G1 60 %, reference E) | −0.33 % (−0.53 to −0.14) | −0.09 % |
| PAL carrier, 70 mV (G1 20 %) | −0.04 % (−0.10 to +0.03) | −0.01 % |
| PAL disc 145 mm, G1 100 % | −1.07 % (−2.34 to +0.19) | −0.33 % |
| PAL disc 145 mm, 210 mV | −0.38 % (−1.18 to +0.43) | −0.12 % |
| PAL disc 145 mm, 70 mV | −0.04 % (−0.32 to +0.23) | −0.01 % |
| PAL disc 55 mm, G1 100 % | −49.2 % (−49.6 to −48.9) | −49.3 % |
| NTSC carrier, 80 IRE p-p | −0.007 % (−0.016 to +0.002) | −0.004 % |
| NTSC disc 145 mm, 80 IRE p-p | −0.06 % (−0.064 to −0.057) | −0.055 % |
| NTSC disc 55 mm, 80 IRE p-p | −0.72 % (−0.79 to −0.66) | −0.72 % |

- The image is PAL's: −0.67 % at G1 100 % and ±0.3 % with the phase. On
  NTSC the 8.7 MHz carrier puts the image's sideband (the third, J₃(0.34))
  at −0.007 %.
- The pit train's harmonics move the whole record by −0.08 % but swing
  ±1.3 % over a 3.2 µs window on PAL at 145 mm. Over the whole record no
  term depends on the phase.
- At 55 mm the readout cuts the chroma's upper sideband (the inverse is
  not applied where H < 0.005). That is the band-edge term, so 55 mm stays
  reported.
- **After the fix**, every row equals its band-edge term within ±0.05 % at
  every phase. On the real runs: PAL C4 G1 100 % on the carrier diagnostic
  rises by about 0.67 % (from −0.85 % to about −0.2 %), and on the disc at
  145 mm by about 0.74 % (from −0.97 % to about −0.2 %); C1 reference E and
  G1 60 % rise by about 0.25 %; each within ±0.1 % over the phases. NTSC's
  rows move by less than 0.03 %, so P12 does not share the cause (it would
  need a 26 % loss). The image prototype raised the real carrier
  diagnostic's G1 100 % by only 0.32 %; if the fix does no better, the
  synthetic signal misses a term of the real one.

**Outcome.** `reference_demod.demodulate` fits θ(t) and a(t) by
Gauss-Newton to the analytic band over 1.5–14 MHz, with the FM image and
the pit train's 3rd and 5th harmonics in the RF it predicts (scripts
README). `FmImageAndPitTrainTest` checks the gain at eight carrier phases
from the carrier and from a pit train; the old decode fails its two PAL
cases.

- **Synthetic.** Every row of the prediction table reads within ±0.007 %
  at every phase, the band-edge term and 55 mm included. The prediction
  that the band-edge term would stay is refuted in the fit's favour: the
  fit takes the band's top, and the sideband the readout cuts at 55 mm,
  from the rest of the FM signal.
- **Real PAL.** C4 G1 100 % rises by more than predicted: on the carrier
  diagnostic from −0.87 to +0.06 % (predicted about −0.2 %), and through
  the `ideal` capture at 145 mm from −1.00 to +0.45 % (predicted about
  −0.2 %). C1 (reference E) rises by 0.34 and 0.48 %, C4 60 % by 0.33 and
  0.82 % (predicted about 0.25 %). On a 16-bit carrier diagnostic G1 100 %
  reads +0.036 to +0.039 % over four carrier phases. At 55 mm and on CLV
  (DdD) C1 goes from −48.7 to +2.0 %; through the DdD at 145 mm from −12.0
  to −11.2 %. PAL metrics, "The fitted reference demodulator", restates
  the rows and the readings that change: the one-sideband reading at
  55 mm (open item 5, PAL-U4) and the binary pit pattern's C4 scatter
  (now Measurement, corrected).
- **Real NTSC.** The prediction that NTSC moves by under 0.03 % is
  refuted at 145 mm: through the DdD, C1 rises 0.11 %, C3a 0.16 % and F3g
  0.79 %; the carrier diagnostic moves by under 0.1. At 55 mm and on CLV
  the fit restores the upper sideband (C3a −24.4 → −13.9 % and −34.5 →
  −13.1 %, C1 on CLV −54.5 → −9.9 %). NTSC metrics, "The fitted reference
  demodulator", restates them.
- **The fade.** The first re-decode broke lines at 55 mm and on CLV: the
  fade of the frequency where there is no carrier, a⁴/(a⁴ + ε⁴), was
  below 1 at the carrier's level, and where the inverse readout makes the
  level follow the frequency it drifted θ about a cycle per field off the
  carrier. It is now a smoothstep, exactly 1 above 20 % of the level;
  `LevelFollowsFrequencyTest` fails by 147 IRE with the old fade.
- **Re-decodes.** 57 runs (48 NTSC, 9 PAL). One verdict changes for the
  worse: L1 and L2 on NTSC `sweep_surface_noise_clv` (worst frames 1.13
  and 1.06 IRE), the noise through the inverse readout (Task 5.8). On
  PAL, C3m, C4 20 % and F1 4.2 MHz change to confirmed at 55 mm and on
  CLV, and C4 60 % through the `ideal` capture.
- **The full-readout prediction** (`chroma_prediction.py`) decodes with
  the same fit, and is compared with the reference as ratios on both
  sides. Its ideal-disc offsets match the reference's baselines (C1
  −14.1, −15.0, −10.0 % against −14.6, −15.0, −9.9 %). Tilt's chroma–luma
  delay depends on the decoder: +12.3 and +7.0 ns fitted (predicted +16.6
  and +11.7 ns), against +2.3 and +0.1 ns from the instantaneous
  frequency. P4–P6 are restated; Task 5.2 takes them up.
- **P12.** The fit moves NTSC's carrier and 145 mm chroma by under 1 %, so
  it does not explain a 26 % loss at 8.15 MHz. Task 5.1 decodes that RF
  with the fitted reference.

#### Task 5.5

- **D7.** `efm_compare.run_out_sectors` lists every sector whose section
  ends within the CIRC interleave's reach of a stop of the truth's stream,
  `INTERLEAVE_REACH_FRAMES` = 2 + 27 × 4 + 1 = 111 EFM frames (ECMA-130
  Annex C). The sector address is the Q absolute time, in mode 1 or 4.
  EF4 lists these sectors and does not score them. `round_trip.py` passes
  the truth `.efm`. `InterleaveRunOutTest` tests the reach, the sectors in
  reach of a stop, and that they are listed, not scored.

  | Run | EF4 before | EF4 with D7 |
  |---|---|---|
  | NTSC, 4 data discs | 296 of 296 | 296 of 296 (in reach: 301, 563, 564, none recovered from the truth) |
  | PAL, 4 data discs | 355 of 356, 331 missing; refuted | 355 of 355, run-out 331; confirmed |

  NTSC's counts do not change, and sector 300 is not in reach. PAL-P6 is
  settled.
- **PAL-M1.** The truth's 4-frame sequence shifts two positions at frames
  50 and 63; the joins at 76 and 88 are continuous. videosynth keys the
  sequence on PN − 1 in a section whose picture number has a `start_value`
  and on the schedule position elsewhere. Only Bars75 has one (1, the
  default), and the 50-frame lead-in is not a multiple of 4, so the index
  falls back by 50 at frame 50 and returns at frame 63. NTSC's period, 2,
  divides 50. Raised as [videosynth#40](https://github.com/decode-orc/videosynth/issues/40); the
  project and truth stay as they are. The pinned videosynth `5d5e5a6`
  fixes it: it keys the sequence on PN − 1 in every frame that carries a
  picture number, and the PAL truth's 4-frame sequence is continuous
  through all 100 frames. PAL-M1 is settled.
- **PAL-M2.** Agreed with the user: Figure 7d's step inequality is read
  as (largest − smallest step) / mean step, the conventional luminance
  non-linearity. The truth reads 0.85 %; L4i stays reported. PAL-M2 is
  settled.

#### Task 5.1

**Prediction**, written before the runs. P12 is the readout inverse's
floor, not the band filter, the line timing or the C1 window.

- The instantaneous-frequency reference sets the inverse readout to zero
  where the transfer is below `MIN_TRANSFER` (0.005). At 55 mm CAV
  (10.36 m/s, NA 0.4) that is above 12.55 MHz.
- C1's VIRS chroma sits on 70 IRE, so its upper first sideband is at the
  blanking carrier + 0.85 + 3.58 MHz: 12.53 MHz at 8.10 MHz and
  12.58 MHz at 8.15 MHz. Between the two it crosses the floor, and the
  decode keeps one sideband (C1 about −50 % against the truth, as
  measured in the first frame).
- The radius grows 0.1 mm over 60 frames, which raises the floor's
  frequency by about 23 kHz, the same as lowering the carrier by that
  much. That is the drift from −50 % to −42 %.

Rendered at 8.10–8.15 MHz in 10 kHz steps, and at 8.05 MHz, on the
`cav_inner` baseline:

- **Instantaneous-frequency reference.** C1 within ±1 % of its 8.10 MHz
  value at 8.05 and 8.11 MHz. It falls through 8.12–8.14 MHz, and is about
  26 % below at 8.15 MHz. C3a follows; luminance does not move.
- **Fitted reference.** C1 within ±1 % of its 8.10 MHz value at every
  step, as ld-decode reads it (+0.46 % at 8.15 MHz). The fit takes the
  cut sideband from the rest of the FM signal, as it does at 55 mm and on
  CLV (Task 5.7).
- **PAL.** At 55 mm (8.64 m/s) the floor is at about 10.5 MHz, below
  every chroma upper sideband at 7.05–7.15 MHz. The old reference reads
  one sideband at both edges and at 7.10 MHz alike (C1 about −49 %), with
  no step between them. The fitted reference reads all three within
  ±1 % of each other.
- If this holds, P12 is the reference's and Task 5.7 has fixed it. The
  self-test is `FmImageAndPitTrainTest` at 55 mm, already in place, plus a
  case whose sideband crosses the floor.

**Outcome.** Rendered at ld-creator `cb3cfed` (`build/p12_steps/`); C1
against each decoder's own 8.10 MHz value, mean of 100 frames:

| Blanking | 8.05 | 8.10 | 8.11 | 8.12 | 8.13 | 8.14 | 8.15 MHz |
|---|---|---|---|---|---|---|---|
| Instantaneous frequency | +1.04 % | −16.46 % | −0.77 % | −4.98 % | −12.51 % | −22.02 % | −31.51 % |
| Fitted | −0.37 % | −14.88 % | +0.79 % | +1.12 % | +1.86 % | +3.02 % | +4.22 % |

- **The instantaneous-frequency reference: confirmed.** C1 holds to
  8.11 MHz and falls through 8.12–8.15 MHz as the upper sideband crosses
  the floor; luminance moves only by the blanking offset. P12 is the
  reference's (31.5 % on this render, 26.3 % before).
- **The fitted reference: refuted.** It does not lose the sideband, but
  C1 rises with the carrier, by 4.2 % at 8.15 MHz; C3a moves by under
  0.6 %. On synthetic FM through the reference's own 55 mm transfer it
  reads 0.00 % at every step, so the fit is not the cause.
- **The floor.** On frames 50–59 of the 8.10 and 8.15 MHz RFs, with
  `MIN_TRANSFER` raised:

  | Floor | C1 at 8.10 MHz | C1 at 8.15 MHz | Change | C3a at 8.10 MHz |
  |---|---|---|---|---|
  | 0.005 | −14.32 % | −10.67 % | +4.27 % | −13.62 % |
  | 0.01 | −9.90 % | −9.82 % | +0.09 % | −12.40 % |
  | 0.02 | −9.14 % | −9.08 % | +0.07 % | −10.16 % |
  | 0.05 | −9.13 % | −9.09 % | +0.05 % | −8.44 % |

  Between transfers of 0.005 and 0.01 (12.25–12.55 MHz at 55 mm) the RF
  carries less than the reference's linear 1/H expects, and the inverse
  amplifies the difference 100–200 times. Above 0.01 the edge's change is
  within 0.1 %. C1 at 8.10 MHz settles from 0.02; C3a still moves at
  0.05.
- **PAL: confirmed.** At 7.05 and 7.15 MHz the instantaneous-frequency
  reference reads one sideband as at 7.10 MHz (C1 −48.41, −48.71,
  −48.97 %), and the fitted reference within 0.6 % of its 7.10 MHz value
  on C1 and every C4 level (C1 +2.58, +2.00, +1.45 %).
- P12 is the reference's. What remains is the floor of its inverse
  readout: where ld-creator's RF departs from the linear transfer near
  the cut-off, every reference reading at 55 mm and on CLV depends on it.
  Task 5.2's bisection says whether that departure is the full readout's;
  Task 5.8 depends on the same floor.
- **Closed by Task 5.2.** The RF does not depart from the linear
  transfer near the cut-off (D8 within 0.1 % of H times the pit train to
  12.75 MHz); the departure was S13's DdD filter, which the reference did
  not divide by. Dividing by it, with `MIN_TRANSFER` 0.02, the 8.15 MHz
  edge reads within 0.05 % of 8.10 MHz and C1 within 0.15 % of the truth
  at every floor from 0.02. P12 is settled.

#### Task 5.2

**The transfer near the cut-off: prediction**, written before the runs.
The 55 mm baseline reads the pits as stripes through the linear readout
(`optical_readout.model: linear`), then S13's DdD filter and amplifier
(`rf_capture.profile: domesday_duplicator`). The reference divides the RF
by the readout's H alone.

- **S11.** The `optical_readout` tap (D8) against the exact Fourier
  transform of the `playback_mechanics` tap's pit edges (D7), times the
  linear H at the track speed: within 1 % in magnitude and 1° in phase
  wherever H ≥ 0.005. ld-creator's line-spread function takes the same
  H, wavelength (632.8 nm), NA and rim intensity, by a 512-node
  quadrature.
- **S13.** The `rf_capture` tap against D8: the DdD filter and amplifier
  of `fit_ddd_filter.py`'s netlist within 1 %. That response is 0.80 at
  6 MHz (the lower sideband), 0.87 at 9 MHz (the carrier on the VIRS
  chroma) and 0.69 at 12.25 MHz (the upper sideband), with 40° more phase
  lag there than at the carrier.
- **So the departure is S13's, not S11's.** The reference does not divide
  by the capture filter, and its fit takes the upper sideband about 20 %
  weaker against the carrier than the lower. Where the inverse keeps the
  upper sideband (floor 0.005, 8.10 MHz), C1 reads low; where the floor
  removes it, the fit takes the chroma from the lower sideband. That is
  Task 5.1's +4.2 %.
- **Test.** The floor probe of Task 5.1 again with the reference dividing
  by the capture filter as well: the change from 8.10 to 8.15 MHz within
  ±0.5 % at floor 0.005, and C1 at 8.10 MHz within ±0.5 % at every floor
  from 0.005 to 0.05.
- If S11 departs instead, the departure is ld-creator's readout, and the
  model has a fault near the cut-off to fix.

**Outcome.** Taps of frame 50 of the 8.10 MHz baseline
(`build/p12_steps/transfer_probe.py`): cross-spectra over 12 Hann-windowed
segments of 819 µs, H weighted bin by bin by the pit train's power, in
250 kHz bands.

- **S11: confirmed.** D8 is the linear H times the exact pit train within
  0.1 % and 0.00° from 0.5 MHz to 12.75 MHz (H 0.0048), and 1.2 % at
  12.875 MHz (H 0.0014). The readout has no fault near the cut-off.
- **S13: confirmed.** The `rf_capture` tap is D8 through the netlist's
  filter and amplifier within 0.01 % and 0.01° at every band.
- **The departure is S13's: confirmed.** Task 5.1's floor probe again
  with the reference dividing by the capture filter too (DC left out; the
  filter is AC-coupled):

  | Floor | C1 at 8.10 MHz | C1 at 8.15 MHz | Change | C3a at 8.10 MHz |
  |---|---|---|---|---|
  | 0.005 | +0.48 % | −0.72 % | −1.19 % | +0.39 % |
  | 0.01 | −0.76 % | −0.72 % | +0.05 % | −0.02 % |
  | 0.02 | +0.14 % | +0.11 % | −0.02 % | +0.23 % |
  | 0.05 | +0.14 % | +0.13 % | −0.01 % | +0.10 % |

  The predicted bounds are refuted at the lowest floor (−1.19 % change;
  C1 at 8.10 MHz moving 1.24 % over the floors), but most of the effect
  was not predicted at all. Without the capture filter's inverse the
  reference reads C1 −14.3 % and C3a −13.6 % on this ideal disc; with it,
  +0.5 % and +0.4 %. The 55 mm "ideal-disc offset" of the metrics
  documents (C1 −14.6 %, C3a −13.9 %, and the full-readout prediction's
  −14.1 %, which includes the filter) is the DdD's filter and amplifier,
  not the disc.
- From a floor of 0.02, C1 and C3a hold within 0.15 % and the edge within
  0.05 %. What moves them below 0.02, on an RF the linear H describes to
  0.1 %, is not yet named; the inverse's gain there is 50–200.

**P5 and P6 with the reference as it now is: prediction**, written before
the runs. Task 5.7 compared the derivation with a reference that did not
divide by the capture filter, which weights the chroma's upper sideband
about 20 % below its lower at 55 mm (above). Pit width and tilt change
the balance of the readout transfer between the two sidebands, so that
weighting moves their C1 and delay differently from the ideal disc's.

- With the reference dividing by the filter (floor 0.02) on the RF, and
  `chroma_prediction.py --capture-filter`, which decodes the same way:
  the three vertical-wall pit widths' C1 against `cav_inner` agree within
  0.5 % (3.3–4.5 % apart in Task 5.7), and the tangential tilts' F3d
  within 2 ns (4.3 and 4.7 ns apart).
- If they still differ by more, the next step is S11 itself: the
  `transfer_probe.py` measurement on a pit-width run's taps, against
  `rf_analysis.readout_transfer_pit`.

**Outcome.** Frames 50–59 of each run, decoded by the current reference,
against `cav_inner` decoded the same way; the derivation with
`--capture-filter`:

| Case | C1, derivation | C1, reference | F3d, derivation | F3d, reference |
|---|---|---|---|---|
| Pit 0.6 µm, vertical | +12.86 % | +12.72 % | −9.7 ns | −8.0 ns |
| Pit 0.7 µm, vertical | +11.81 % | +11.69 % | −9.3 ns | −8.7 ns |
| Pit 1 µm, vertical | +8.18 % | +8.08 % | −7.7 ns | −9.2 ns |
| Pit 0.8 µm, 45° (`cav_inner_pit_geometry`) | +11.16 % | +11.06 % | −9.0 ns | −9.8 ns |
| Tangential tilt 10 mrad | −2.85 % | −2.86 % | +26.0 ns | +38.1 ns |
| Tilt 7.07 + 7.07 mrad (`cav_inner_tilt`) | −2.02 % | −2.04 % | +19.3 ns | +30.7 ns |

- **P5: confirmed.** The pits' C1 agrees within 0.15 % and their delay
  within 1.7 ns. Task 5.7's 3.3–4.5 % was the capture filter the
  reference left in. The burst (B1) is not in the prediction: the
  reference reads it 0.7 % lower than the derivation on the vertical
  pits, so C1b differs by 0.3–0.8 %.
- **P6: C1 confirmed, the delay refuted.** The tilts' C1 agrees within
  0.03 %, but the reference reads the delay 11–12 ns longer than the
  derivation. Both decode with `reference_demod.demodulate`, so the
  difference is in what they decode: the RF against the derivation's
  aberrated transfer.

**P6 at S11: prediction**, written before the run. One frame (50) of
`sweep_tangential_tilt_10`'s resolved project with the current build,
tapped at D7, D8 and D9. If S11 realises the derivation's transfer
(`rf_analysis.readout_transfer_aberrated` at 10 mrad), D8 against the
exact pit train is −m·H*(f/v) within 1 % and 1° from 2 to 12 MHz, after
one constant; a 12 ns difference in the chroma's delay would need the
phase to depart by about 15° between the chroma's sidebands, 7.1 MHz
apart. If S11 matches, the difference is after S11.

**Outcome.** D8 is −m·H*(f/v) of the derivation's transfer at 10 mrad
within 0.03 % and 0.00° from 1 to 12.5 MHz, with no pure delay between
them: S11 is confirmed. Fed with ld-creator's own D7 edges of the same
line (frame 50, line 20) instead of its S7 edges, the derivation's chain
reads the ideal disc +2.8 ns (the reference, `cav_inner`: +2.7 ns) and
the tilt's change +28.4 ns (+26.0 ns from its own edges): 2.4 ns of the
gap is upstream of S8. The rest is not in the RF: the stored run is
byte-identical to the current build's, and the reference's line-20 delay
scatters from frame to frame on this noise-free disc (ideal −1.3 to
+9.3 ns, tilt +35.8 to +48.6 ns over frames 50–61), where the derivation
decodes one line at one carrier phase.

**The carrier phase: prediction**, written before the run. The reference's
delay swings with the carrier's phase against the line, as its chroma
did before Task 5.7, and more under tilt, whose transfer turns 140° over
the band. The derivation, with the carrier's phase at the line start
stepped over eight values and the delays averaged, gives the tangential
tilt's F3d change within 3 ns of the reference's +38.1 ns and the
combined tilt's within 3 ns of +30.7 ns, with a swing over the phases
comparable to the reference's spread over frames (about ±6 ns).

**Outcome: refuted.** Over eight carrier phases the derivation's delay
change moves by under 1.2 ns (tangential +24.9 to +26.0 ns, mean +25.4;
combined +18.5 to +19.3, mean +18.9), and C1 by 0.01 %. The carrier
phase is not the cause.

**Bisected instead: the frame decode.** The derivation's chain fed with
each frame's own D7 edges (frames 50–61 of the run, tapped from a
byte-identical rerun), against the reference's frame decode of the same
frames:

| | Ideal F3d (mean) | Tangential tilt's change (mean, range) |
|---|---|---|
| Derivation, its own S7 edges | +0.3 ns | +25.4 ns |
| Derivation's chain, ld-creator's D7 edges | +2.9 ns | +29.4 ns (+26.9 to +31.7) |
| Reference, `decode_frame` on the RF | +2.6 ns | +38.9 ns (+26.5 to +46.9) |
| ld-decode (U6) | | +29.2 ns |

- Upstream of S8, ld-creator's S3–S7 against the derivation's idealised
  equaliser and limiter (edges 18 ns rms apart) add 4 ns to the tilt's
  change and 2.6 ns to the ideal disc.
- S11 and S13 are exact.
- For the same edges, through the same transfer and the same
  `demodulate`, the reference's frame decode reads the tilt's delay
  9.5 ns longer than the periodic-line decode does, and scatters ±5 ns
  from frame to frame on a noise-free disc (±2.7 ns on the ideal disc,
  where the means agree). ld-decode reads +29.2 ns, the periodic-line
  value.
- **P6's delay is the reference's**, in what `decode_frame` does around
  `demodulate` (its segments, padding or sample rate) under the tilt's
  dispersive transfer, which turns 140° over the band. The model RF's
  delay is +29 ns, as ld-decode reads it. Next candidate: decode a
  frame-length RF of one repeated line, which removes the content of the
  neighbouring lines, and vary `decode_frame`'s padding and rate.

**A known delay through both decoders: prediction**, written before the
run. The truth's line 20 (frame 10), its video above 1.8 MHz (a raised
cosine 1.3–2.3 MHz) delayed by 20 ns, through `chroma_prediction.py`'s
chain at 55 mm (pre-distortion, FM, S7's limiter, the pit train), read
through a flat transfer, through the nominal H, and through the 10 mrad
tangential tilt's, then decoded by `demodulate` (the fit) and by its first
step alone (the instantaneous frequency, no fit passes), each with the
nominal H divided out where it is read through one. F3d against the same
chain without the delay:

- flat and nominal transfers: both decoders read +20.0 ns within 0.5 ns;
- under the tilt: both read the added delay as +20 ns within 1 ns, while
  the tilt's own change against the nominal transfer is the fit's
  +26.0 ns within 2 ns and the instantaneous frequency's more than 10 ns
  away from it.

So both decoders read a delay the FM carries, and the tilt's delay is
not one the FM carries alone: it is how each decoder weighs the
sidebands through a transfer whose phase turns across them.

**Outcome.** F3d in ns; "added" is the delayed line's against the
undelayed one's, through the same transfer and decoder:

| Transfer | Fit: base | Fit: added | Instantaneous: base | Instantaneous: added |
|---|---|---|---|---|
| Flat | +0.49 | +19.98 | +0.60 | +19.82 |
| Nominal H, 55 mm | −0.05 | +20.07 | +66.67 | +20.45 |
| Tangential tilt 10 mrad | +22.89 | +19.99 | +98.44 | +21.63 |

- **The known delay: confirmed** for both decoders through the flat and
  nominal transfers (within 0.5 ns), and for the fit under the tilt
  (0.01 ns). The instantaneous frequency reads it 1.6 ns long under the
  tilt, and through the nominal H it is 67 ns off on the undelayed line:
  the pit train's harmonics and the mirror of the sidebands, which the
  fit predicts and removes.
- **The tilt's own change: refuted in both parts.** The fit reads
  +22.95 ns (prediction +26.0 ns within 2 ns; that value was with S13's
  filter in the RF and divided out, this chain has none), and the
  instantaneous frequency +31.77 ns, 8.8 ns from the fit, not more
  than 10.
- **The decoder that reads the delay is the fit.** Every current decoding
  of the tilt reads +23 to +32 ns: the fit here, the fit with the capture
  filter (+26.0 ns), the fit fed ld-creator's D7 edges (+29.4 ns), and
  ld-decode (+29.2 ns). Outliers Task 2.4's +2.3 ns was read before
  Task 5.7, by the instantaneous frequency with the capture filter left
  in, and is not reproduced by either decoder as it now is. The tilt's
  chroma–luma delay is the RF's, not ld-decode's (U6's tilt paragraph,
  NTSC metrics F3d under tangential tilt).

**The NTSC DdD term at 145 mm.** Task 5.7 found the fit moving F3g
through the DdD at 145 mm by 0.79 % against the instantaneous-frequency
decode, where a synthetic signal without the capture filter moved it by
under 0.03 %. `build/round_trip`'s `cav_outer`, pictures 1–10, against the
truth:

| Decode | C1 | C3a | F3g | F3d |
|---|---|---|---|---|
| Instantaneous frequency, filter left in | −15.06 % | −15.26 % | −15.77 % | −16.2 ns |
| Fitted, filter left in | −14.95 % | −15.09 % | −14.95 % | −15.8 ns |
| Fitted, filter divided out (now) | +0.11 % | +0.08 % | +0.01 % | +3.2 ns |

The fit's F3g against the instantaneous frequency's is +0.81 % here, the
term. With S13's filter divided out the reference reads the truth's F3g
within 0.01 %: the term is **S13's DdD filter and amplifier**, whose slope
over the chroma's sidebands the two decoders weighed differently.

**PAL-P2: prediction**, written before the runs. The PAL derivation is
made the way the NTSC bisection read the model RF's delay: ld-creator's
own D7 edges of line 19 (the 20T pulse), each frame's line as a periodic
pit train, through the derivation's transfer at the tilt, S13's filter
and `reference_demod.demodulate` with the PAL values, then the PAL
comparator's 20T fit; against the same with the nominal transfer.
Frames 50–59.

- At 55 mm the model RF's delay change is within 3 ns of ld-decode's
  +23.9 ns (10 mrad tangential) and +17.2 ns (7.07 + 7.07 mrad), as on
  NTSC, where the two agreed within 0.2 ns.
- At 145 mm, where both chroma sidebands pass, the change scales as the
  tilt's spatial delay over the track speed, 2.6 times faster: about
  +9 and +6.6 ns.
- The reference's frame decode of the same RF reads more than the model
  RF's delay under tilt, by over 2 ns, as on NTSC.

**Outcome.** PAL F3d change against the ideal disc at the same radius,
pictures 1–10 (frames 50–59); the 145 mm tilted runs made for this test
with the current build (their ideal disc byte-identical to the stored
`cav_outer`):

| | 10 mrad tangential | 7.07 + 7.07 mrad |
|---|---|---|
| Model RF, 55 mm (the PAL derivation) | +24.2 ns | +17.3 ns |
| ld-decode, 55 mm | +26.9 ns | +19.8 ns |
| Reference frame decode, 55 mm | +27.1 ns | +19.6 ns |
| Model RF, 145 mm | −1.4 ns | −1.0 ns |
| Reference frame decode, 145 mm | −2.1 ns | −2.0 ns |

- **55 mm: confirmed, against a misquoted reading.** The prediction's
  +23.9 and +17.2 ns are the narrow-band estimate, not ld-decode's
  reading; over the same pictures ld-decode reads +26.9 and +19.8 ns
  (+26.4 and +18.9 ns over all 49). The model RF's delay is within 3 ns
  of it: 2.7 and 2.5 ns short; the frame-to-frame range is 0.4 ns. The
  reference's frame decode reads within 0.2 ns of ld-decode. So on PAL
  the two decoders agree, and both read about 2.6 ns more than the
  periodic-line derivation, where on NTSC ld-decode read the
  derivation's delay and the reference 9.5 ns more.
- **145 mm: the scaling refuted.** The delay is about −1 ns, not +9 and
  +6.6 ns: at 145 mm the chroma's sidebands lie at low spatial
  frequencies, where the tilt's phase is close to a pure displacement,
  which luma shares. The reference reads it within 1.1 ns.
- **PAL-P2 settled:** the PAL derivation is made, and the RF carries
  +24.2 and +17.3 ns of the +26.9 and +19.8 ns ld-decode reads. The
  2.6 ns the two decoders share beyond the periodic-line derivation is
  joined to P6, whose next candidate (a frame-length RF of one repeated
  line) separates the derivation's periodic line from the frame
  decode.

**The capture filter's inverse at 145 mm: prediction**, written before
the runs. The phase's end re-decodes with the reference as Task 5.2 left
it break the NTSC 145 mm runs: V1 and V3 wrong in 24 of 47 frames, and
one frame's L1 and L2 at 14–16 IRE, where the decode without the filter's
inverse had none. The decoded lines carry clicks to the clamp at white
edges. The inverse is 1/(H·C) wherever H ≥ 0.02. At 145 mm (27.3 m/s) H
stays above that to the band's top, 18.5 MHz, while C falls from 1.1 at
14 MHz to 0.16 at 16 MHz and 0.03 at 18 MHz: the gain reaches 15 and 87
there, on a band that is the filter's stopband and noise. At 55 mm and on
CLV H ends the inverse at 11.5–13.1 MHz, below that.

- With C undone up to the fit band's top (14 MHz, as the module's
  comment states) and held at its value there above it: the NTSC 145 mm
  runs read V1 and V3 with no wrong line and L1 and L2 within ±1 IRE in
  every frame, and C1, C3a and F3g within ±0.5 % of the truth (Task
  5.2's 145 mm pictures 1–10: +0.11, +0.08, +0.01 %).
- Every 55 mm and CLV decode, NTSC and PAL, is byte-identical to the
  decode before the change.
- If the clicks stay, the cause is not the gain above 14 MHz.

**Outcome: confirmed.** `capture_response_undone` holds C at its 14 MHz
value above the fit band; the gain at 18 MHz at 145 mm falls from 87 to
2.6. The nine 145 mm runs with the DdD capture, decoded again (100
frames each):

- The ideal disc (`cav_outer` of `round_trip_ab`, `round_trip_p9`,
  `round_trip_p10` and the profiles): V1 and V3 with no wrong line, L1
  and L2 within ±0.07 IRE in every frame, C1 +0.12 %, C3a +0.11 %, F3g
  +0.02 %.
- The 145 mm sweeps without noise (θ 0.4, focus 2.49 µm): V1 and V3 with
  no wrong line, L1 and L2 within ±0.1 IRE.
- `sweep_surface_noise_145mm` keeps L1 and L2 refuted (worst 1.95 and
  2.00 IRE, against 1.88 and 1.83 IRE from the decode without the
  filter's inverse): its noise, as before; V1 and V3 have no wrong line.
- PAL at 145 mm: V3 with no wrong line, L1 within ±0.35 mV, C1 +0.23 %.
- The 55 mm frames tried (four, `round_trip_p9/cav_inner`) are
  byte-identical to the decode before the change; at 55 mm and on CLV
  the inverse ends below 14 MHz, where the change does nothing.

#### Task 5.3

**PAL-P3: prediction**, written before the runs. ld-decode's F1 at
2.3 MHz reads −0.16 dB under t₂ 98 ns against the S4 prediction of
+0.12 dB (55 mm), and rises by 0.31 dB under surface noise at 145 mm,
where every other packet stays within 0.1 dB. The reference decoder, on
the same RFs at 145 mm (where it reads both sidebands), pictures 1–20,
against `cav_outer`:

- under t₂ 98 ns (the run made at 145 mm), F1 at 2.3 MHz reads the
  S4 prediction, +0.12 dB, within ±0.05 dB, so the −0.28 dB is not in
  the RF;
- under surface noise, F1 at 2.3 MHz moves by under 0.1 dB, as the other
  packets do, so the rise is ld-decode's.

**Outcome: confirmed.** Against `cav_outer`, F1 at 2.3 MHz reads
+0.114 dB under t₂ 98 ns (prediction +0.12 dB; the other packets +0.01 to
+0.17 dB, rising with frequency as S4 gives), and −0.007 dB under surface
noise (every packet within 0.02 dB). The RF carries S4's response and no
rise under noise: **PAL-P3 is ld-decode's**, in both readings. S4 acts
before the disc, so the RF's pre-emphasis is the same at 55 mm.

**PAL-P4: prediction**, written before the runs. ld-decode reads the video
SNR 5.9 dB (CAV 55 mm, 63 dB key) and 7.0 dB (CLV) above the S9
prediction (30.4 and 30.0 dB), and on the prediction at 145 mm, where the
reference decoder reads 30.1 dB (above, against 30.0 dB). At the slower
speeds the surface noise is densest at low RF frequencies; with the
carrier near 7.1 MHz, RF below 2.3 MHz lands near 5 MHz of video, where
FM noise weighs most. ld-decode's RF band starts at 2.3 MHz, the
reference's at 1.5 MHz.

- The reference decoder's N1 on `cav_inner_noise`, `sweep_surface_noise_62p6`
  and `sweep_surface_noise_clv` (pictures 1–20) is within 2 dB of the S9
  prediction: it keeps the low RF band, so ld-decode's 6–7 dB is its RF
  band's.
- Band by band (the noisy decode minus the noise-free one), the noise the
  reference keeps and ld-decode drops lies above 4 MHz of video.

**Outcome: refuted.** The reference reads 35.98 dB (`cav_inner_noise`),
35.58 dB (62.6 dB key) and 36.14 dB (CLV): 5.6–6.1 dB above the
prediction, as ld-decode does (36.3, 35.9, 37.0 dB). The gap is not
ld-decode's RF band; both decoders read it. Band by band on
`cav_inner_noise` (mV² per band; the noisy decode minus the noise-free
one, active lines, 20 frames):

| Video band | 0.1–1 | 1–2 | 2–3 | 3–4 | 4–5 | 5–5.5 MHz |
|---|---|---|---|---|---|---|
| Measured | 1.50 | 4.60 | 15.3 | 30.0 | 49.0 | 30.9 |
| S9 as tabulated | 1.76 | 8.56 | 29.4 | 80.9 | 180.0 | 144.8 |
| S9 with the decoder's inverse readout | 1.45 | 4.04 | 6.40 | 7.63 | 11.8 | 7.71 |

Worked out after the runs, two terms the S9 formula leaves out:

- **The inverse readout.** Both decoders divide the RF by the readout's
  transfer before demodulating, which scales the noise at fc ± f against
  the carrier by |H(fc)/H(f)|². At the slower speeds the surface noise is
  densest below the carrier, where H is several times H(fc), so the
  dominant noise falls. Below 2 MHz of video the measurement follows this.
- **One sideband.** Above about 3.5 MHz of video the upper sideband,
  fc + f, lies beyond the inverse's floor, and only the lower sideband
  carries the phase. One sideband carries half the deviation, and the
  fit's weighted least squares restores it, which multiplies that
  sideband's noise power by 4: the measurement is 3.9–4.2 times the
  equalised density there. With the fit's sideband weights w± (its band
  and the inverse's mask), the density at video frequency f is
  f²·4(w₊⁴S₊ + w₋⁴S₋)/((w₊² + w₋²)²A²) on the equalised noise S±, which
  is the S9 formula when w₊ = w₋.

This gives 35.95, 35.55, 36.23 and 30.05 dB for the four runs, against
35.98, 35.58, 36.14 and 30.08 dB measured. At 145 mm H is flat over the
band and both sidebands pass, so the S9 formula holds there unchanged.

**NTSC: prediction**, written before the decodes, from the same model
(the reference decoder; 100 IRE over the rms of the noisy decode minus
the noise-free one, active lines, 0.1–4.2 MHz, 20 frames):

| Run | S9 as tabulated | Reference, predicted |
|---|---|---|
| `sweep_surface_noise_54p8` (55 mm) | 30.0 dB | 34.0 dB |
| `sweep_surface_noise_57` | 32.2 dB | 36.2 dB |
| `cav_inner_noise` (60 dB) | 35.2 dB | 39.2 dB |
| `sweep_surface_noise_65` | 40.2 dB | 44.2 dB |
| `sweep_surface_noise_clv` (10.1 m/s) | 30.1 dB | 33.9 dB |
| `sweep_surface_noise_145mm` | 30.1 dB | 30.1 dB |

each within ±0.5 dB. So the gap is not PAL's own: NTSC has it at 55 mm
and on CLV, 4 dB rather than PAL's 5.5–6, because NTSC's faster track
and higher carrier keep the upper sideband to a higher video frequency.
`sweep_surface_noise_clv` and `clv` were decoded for Task 5.8 before this
prediction; their SNR was not read.

**Outcome.**

| Run | S9 as tabulated | Predicted | Measured |
|---|---|---|---|
| `sweep_surface_noise_54p8` | 30.0 dB | 34.0 dB | 33.0 dB |
| `sweep_surface_noise_57` | 32.2 dB | 36.2 dB | 35.2 dB |
| `cav_inner_noise` | 35.2 dB | 39.2 dB | 38.0 dB |
| `sweep_surface_noise_65` | 40.2 dB | 44.2 dB | 42.5 dB |
| `sweep_surface_noise_clv` | 30.1 dB | 33.9 dB | 33.2 dB |
| `sweep_surface_noise_145mm` | 30.1 dB | 30.1 dB | 20.7 dB |

- **The gap is not PAL's own: confirmed.** At 55 mm and on CLV the
  reference reads 2.3–3.1 dB above the S9 formula on NTSC.
- **Its size: refuted by 0.7–1.7 dB.** The shortfall grows as the noise
  falls (1.0 dB at 54.8 dB, 1.7 dB at 65 dB), as a floor of the
  reference's own would; not traced here.
- **145 mm: the reference fails.** The noisy decode's lines are not
  Gaussian noise: per line the rms is 4.2 IRE at the median, 16.3 IRE at
  the 90th percentile. PAL's 145 mm run read the prediction (30.1 dB).
  A new open point, for the reference decoder.

PAL-P3 and PAL-P4 are placed in the decoders. The RF carries S4's
response and the predicted noise. The S9 formula is a receiver's that
reads both sidebands from the raw RF. Every decoder here divides by the
readout's transfer, and at the slower speeds reads only one sideband
above about 3.5 MHz of video (PAL). The S9 prediction stays as it is,
stated as that receiver's.

#### Task 5.8

**Prediction**, written before the runs. L1 and L2 score each line's
back-porch mean (0.8 µs) and sync-tip mean (2.7 µs); the worst line of
about 48 000 sits near 4.2σ, so 1.13 IRE is σ ≈ 0.27 IRE against 0.22
before. At 10.1 m/s (CLV) the linear transfer relative to the 8.1 MHz
blanking carrier, H(8.1 MHz)/H(f), is 0.83–1.24 within ±0.5 MHz of the
carrier, 2.7 at 10 MHz and 6.0 at 11 MHz. With the floor at 0.005 the
inverse ran to 12.23 MHz, where the ratio reaches 43; with the floor at
0.02 it stops at 11.51 MHz, at 10.7. The DdD inverse moves the gain by
under 20 % within 2 MHz of the carrier.

- The decoded-minus-truth noise of the fitted reference at the 0.005
  floor (the decode that read 1.13 and 1.06 IRE) matches the
  instantaneous-frequency decode's within 10 % in power below 2 MHz of
  video, and exceeds it by more than twice above 3 MHz, from the RF
  above 11 MHz. That excess reaches L1 and L2 through their windows'
  sidelobes.
- With the floor at 0.02 and the DdD inverse (the reference since Task
  5.2), the excess above 3 MHz falls by at least half, and L1 and L2's
  worst lines on `sweep_surface_noise_clv` are within ±1 IRE.
- If the excess is below 2 MHz instead, the cause is not the inverse's
  gain at the top of the band, and the prediction is refuted.

**Outcome.** The surface noise through each decoder is the noisy run's
decode minus the same decoder's decode of `clv`, the same disc without
the noise (100 frames, every normal-sync line). Noise power by video band,
relative to the instantaneous-frequency decode at the 0.005 floor:

| Decode | 0–0.5 MHz | 0.5–1 | 1–2 | 2–3 | 3–4.2 | 4.2–6 |
|---|---|---|---|---|---|---|
| Fitted, floor 0.005 | 1.24 | 1.01 | 1.00 | 1.01 | 1.35 | 3.65 |
| Fitted, floor 0.02, DdD inverse | 1.44 | 1.06 | 1.11 | 1.32 | 1.75 | 3.90 |

| Decode | L1 mean, σ (IRE) | L2 mean, σ (IRE) | Sync-tip samples at code 4 |
|---|---|---|---|
| Instantaneous frequency, floor 0.005 | +0.001, 0.251 | +0.163, 0.120 | 16.2 % |
| Fitted, floor 0.005 | +0.001, 0.279 | +0.278, 0.163 | 20.8 % |
| Fitted, floor 0.02, DdD inverse | +0.000, 0.291 | +0.352, 0.181 | 23.0 % |

- **Refuted.** Raising the floor did not lower the noise: the current
  reference reads L1 worst 1.26 IRE (13 frames outside ±1 IRE) and L2
  1.30 IRE (35 frames), against the truth. The excess that L1 sees is
  below 0.5 MHz of video (σ +11 % and +16 %, as the power there), not
  the top of the band.
- **L2 is the clamp.** The decoded CVBS is clamped at code 4 (SMPTE 244M
  reserves 0–3), −42.1 IRE, 2.1 IRE below the sync tip. Under this noise
  16–23 % of the sync-tip samples are clamped, cutting off the negative
  excursions. Gaussian noise cut there predicts the mean's rise from the
  clamped share: +0.19 IRE for the instantaneous-frequency decode and
  +0.39 IRE for the current reference, against +0.16 and +0.35 measured.
  ld-decode's output is clamped at the same level (17.5 % of the samples).
  So every decoder's L2 on a noisy run reads high by its noise's spread at
  the sync tip; the blanking (L1) is never clamped and has no offset.
- **L1 is the noise at the §12.2.2 limit.** At 55.4 dB CNR the worst of
  25 300 line values sits near 4σ: 1.21 IRE from the instantaneous-
  frequency decode's noise alone, 1.18 from ld-decode against the truth.
  The 0.94 IRE it read before was the draw. The fitted reference adds 11–16 %
  to σ, in the video band below 0.5 MHz; the RF is the same for every
  decode, so the excess is the reference's.
- **Attributed:** L1 and L2 to the reference (the clamp of its output for
  L2's offset; its fit's noise below 0.5 MHz for the rest), and L1's
  1 IRE edge to the §12.2.2 noise limit, which every decoder reaches. Next
  candidates, not taken in this task: scoring L2 by the window's median,
  which a clamp of under half the samples does not move (a change to the
  comparator's definition, for the user); and the mechanism of the fit's
  low-frequency noise.

#### Task 5.4

**The derivation.** The carrier diagnostic renders cos φ less S6's slice
level, so with EFM its RF is the twin's (rescaled by the renderer's
1/(1 + slice peak)) plus the EFM itself, at baseband. On the blank line
of N1 the carrier sits at blanking, and EFM at f_c − f in a decoder's RF
band reads as a lower sideband of video frequency f with nothing above
the carrier to balance it. With the RF band's weights w± at f_c ± f and
the EFM's density S relative to the carrier's amplitude A, the video
density is f²·w₋²·S/A² for a decoder that reads the instantaneous
frequency and f²·4w₋⁴S/((w₊² + w₋²)²A²) for the fit (Task 5.3's
one-sideband model with S₊ = 0), then de-emphasised and integrated over
N1's band. The EFM is read from the PAL EFM-audio carrier diagnostic
less its video-only twin (1 s from 2 s): −26.9 dB in 30 kHz at 450 kHz
against the carrier, Amendment 2's −27 ± 1 dB.

| Decoder and RF band | Derived N1 (EFM alone) | Derived change (63.2 dB floor) | Measured change (Task 7.5, the reference before Task 5.7) |
|---|---|---|---|
| Reference, from 1.5 MHz, instantaneous frequency | 33.0 dB | −30.2 dB | −30.3 dB |
| Reference, from 2.5 MHz, instantaneous frequency | 50.9 dB | −12.6 dB | −13.6 dB |
| ld-decode's bands (2.3 MHz order-2 high-pass, 14 MHz order-3 low-pass, 6.3 MHz order-16 video low-pass; its MTF left out) | 39.3 dB | −23.9 dB | −24.5 dB |

These were derived after the measurements, so they explain them and do
not test them. On NTSC the same model puts the EFM and the subcarriers
(the analogue-and-EFM carrier diagnostic) at 64 dB of 100 IRE or more in
the 4.2 MHz band, the A/B difference's own quantisation: the products
lie beyond 5.8 MHz of video, and NTSC's carrier-diagnostic AV1 holds.

**Prediction**, written before the decodes. The fitted reference as it
now is, on the same pair (programme frames 50–69 of each), N1 on lines
22 and 335 against the twin's:

- with its declared band (from 1.5 MHz) w₊ = w₋ = 1 over the products,
  so the fit reads as the instantaneous frequency did: N1 33.0 dB with
  EFM, a change of −30.2 dB, each within ±1 dB;
- with the band from 2.5 MHz, w₋ is small over the products and the fit
  weighs it by w₋⁴/((w₊² + w₋²)²/4) rather than w₋²: N1 56.8 dB, a
  change of −6.4 dB (±1.5 dB), half the instantaneous frequency's in dB.

**Outcome: confirmed.** Decoded without a readout inverse (a carrier
diagnostic has no disc, as `round_trip.py` decodes it), pictures 1–20:

| RF band | N1, EFM | N1, twin | Change | Predicted |
|---|---|---|---|---|
| From 1.5 MHz | 32.91 dB | 63.02 dB | −30.11 dB | 33.0 dB, −30.2 dB |
| From 2.5 MHz | 55.65 dB | 62.54 dB | −6.89 dB | 56.8 dB, −6.4 dB |

AV2's refutation on PAL is derived: the EFM's top, 1.6–2.3 MHz, lies in
every decoder's RF band as an unbalanced lower sideband of 4.8–5.5 MHz
video, and the decoder's lower band edge and its weighing of the
sidebands set how much reaches N1. The fit weighs it least. N1 with EFM
stays above §12.2.2's 30 dB in every decoder here (32.9 dB at the
least), and Amendment 2 sets no other video requirement with EFM: it
records the EFM at −27 dB with its spectrum to 1.75 MHz (§13.1.2,
§13.1.5), which the model's RF reads (−26.9 dB).

**P1's other candidate: prediction**, written before the runs. Outliers
Task 3.2's project (NTSC CLV 10.1 m/s at 121.8 mm, 40 frames of the
analogue-and-EFM programme) with phase pits of 0.5, 0.6, 0.7 and 0.8 µm at
45° walls, and with stripes, rendered by the current build and measured by
`audio_efm_levels.py` as the captures were; on the programme's EFM
(frames 180–219, as the captures' programmes), and on its digital silence
(frames 62–101, Task 3.2's):

- the carrier on the top 0.1 % of EFM moves monotonically with the pit
  width, from the 0.5 µm pits' value (+0.84 dB on silence) towards the
  stripes' (−2.69 dB on programme, −1.59 dB on silence), and on the
  programme passes the captures' −0.01 to −0.41 dB between 0.5 and
  0.7 µm;
- the blank lines' video SNR on the programme stays at or below the
  stripes' 36.9 dB (+0.5 dB) at every width: the EFM reaches the video
  through the slice level's products, which a readout of the duty cycle
  does not remove.

If both hold, the readout explains the carrier's fall on EFM peaks but
not the captures' cleaner blank lines, and P1's video points to the
slice levels (R2).

**Outcome** (`build/p1_readout`; 0.4 µm added after the others were
measured):

| Readout | Carrier on EFM peaks, programme / silence | Video SNR, programme |
|---|---|---|
| Stripes | −2.69 / −1.59 dB | 36.9 dB |
| Phase pits 0.4 µm | −0.31 dB / — | 34.1 dB |
| 0.5 µm | +0.38 / +0.84 dB | 32.7 dB |
| 0.6 µm | +1.11 / +1.46 dB | 31.1 dB |
| 0.7 µm | +1.91 / +2.16 dB | 29.1 dB |
| 0.8 µm | +2.76 / +2.93 dB | 27.2 dB |

- **The carrier on EFM peaks: monotonic, refuted in direction.** It rises
  with the pit width, away from the stripes, not towards them. The
  captures' −0.01 to −0.41 dB lies between the stripes and 0.5 µm; the
  0.4 µm pits read −0.31 dB, inside it.
- **The video SNR: confirmed.** Every phase-pit readout leaves the blank
  lines noisier than the stripes (34.1 dB at 0.4 µm down to 27.2 dB at
  0.8 µm), and none reaches the captures' 35.8–44.9 dB.
- So a narrow phase pit's readout of the duty cycle can match the
  captures' carrier on EFM peaks, but not their cleaner blank lines. P1's
  video effect points to the slice levels the discs are recorded with
  (R2), the other candidate.

#### Task 5.6

**R1: prediction**, written before the calculation. GGV1069's five
captures at nine radii (`levels_radius_model` and `phase3__ggv1069_*`
JSONs) give D, the subcarriers' level re the carrier, capture minus
model, −1.2 to −4.3 dB. Each player's `S11.player_readout_fit` changes
the model's level re the carrier by
ΔH + c·((f − 8.1 MHz)/3.58 MHz)², where ΔH is the stripe readout's
H(f)/H(8.1 MHz) at NA_eff less at 0.40, at the capture's radius:

- the gain term at 2.301 and 2.8125 MHz (×2.62 and ×2.18 of c) is
  +3.99 and +3.32 dB for the LD-V4300D, +3.28 and +2.73 dB for the
  LD-V4400 and +1.55 and +1.29 dB for the CLD-V2800; ΔH is under 0.5 dB;
- so D less the change falls to about −5 to −8 dB on the LD-V4300D, and
  the per-player terms of the decomposition (LD-V4400 +0.53 dB, CLD-V2800
  −0.65 dB against the LD-V4300D) grow to about +1.2 and +1.8 dB;
- the fit, made on the carrier's sidebands (4.5–11.7 MHz), does not
  extend to the subcarriers: R1 is not the players' readout as fitted.

**Outcome** (`build/levels_radius_model/json`, 44 capture–radius pairs,
both subcarriers):

| | Mean | Range | SD |
|---|---|---|---|
| D | −2.32 dB | −4.51 to −1.17 dB | 0.82 dB |
| D less NA_eff's ΔH alone | −1.24 dB | −2.70 to −0.51 dB | 0.64 dB |
| D less ΔH and the gain | −4.32 dB | −5.25 to −3.43 dB | 0.40 dB |
| The last, less the recorded level from the AM | −1.79 dB | | 0.37 dB |

- **ΔH under 0.5 dB: refuted.** NA_eff raises H at the carrier more
  than at the subcarriers: ΔH is −2.2 dB at 55 mm (LD-V4300D) falling to
  −0.6 dB at 96 mm. It carries R1's radius dependence.
- **The player terms grow: refuted.** Against the LD-V4300D on the same
  pictures, the LD-V4400's −0.24 dB becomes +0.09 dB and the
  CLD-V2800's −1.26 dB becomes +0.79 dB. With NA_eff alone they are
  −0.5 and −1.5 dB, in the order of c, at about 60 % of the gain's
  extension.
- **R1 is not the readout as fitted: refuted in its shape, open in its
  constant.** The fitted readout halves D's spread over radius and
  players (0.82 to 0.40 dB) and leaves a constant: −4.3 dB with the gain
  extended to 2.3 MHz, −1.2 dB without it, and −1.8 dB (SD 0.37 dB) once
  the recorded level read from the carrier's AM is taken out. The
  constant depends on the players' response between 2.3 and 4.5 MHz,
  which no fit here reaches: G3, a measured player response. PAL-R2's
  test (GGV1011) gave the same split: the fitted NA takes most of the
  slope, and the gain extended below its range makes it worse.

---

## Phase 6 — Engineering

### Task 6.1 — Profile the disc run

- Profile a CAV and a CLV disc run on both standards (AGENTS.md §5), with
  and without the phase-pit readout, defects and the time-base spectrum.
- Optimise only what the profile shows. HLD §7 names S11's edge sum and
  S13's FIR. The output must stay byte-identical, so every change is
  checked by both hash checks.
- **Acceptance:** the profile and the per-stage times in the HLD; any
  gain measured; hashes unchanged.

**Outcome.** The profile of a 100-frame NTSC CAV run kept 2.1 of 32
hardware threads busy. Two single-threaded sums took most of the CPU
time:

- S11's edge sum, `EdgeSumRenderer::SampleAt` (45 %);
- S13's capture filter, `RfCapture::Emit` (31 %).

With a time-base spectrum, S11's serial spot positions took most of the
CPU time instead: 60 % of it in `SinCosTurns`, O(H + W) per sample.

These sums are now shared over the worker threads, each sample summed in
the old order:

- the edge sum and the multi-track sums, with the noise grid;
- the spot positions (`SpotSamples`);
- S12's FIR and detector noise;
- S13's filter.

The 100-frame run went from 99 s to 20 s. The nine runs of HLD §3.6
(CAV and CLV on both standards, phase pits, defects, the time-base
spectrum and the noisy player) run 1.6–9× faster, and their RF is
byte-identical. `regression_hashes.py check` is unchanged on all 35 NTSC
and 31 PAL projects against a record made with the single-threaded
build. Thread-count unit tests cover each shared sum.

The single-threaded S5, S7 and S3 now bound a run (HLD §3.6), with S5's
thread busy 79 % of each pass.

The regression check's timings showed a second bound: the aperture
corrector projects took 20 of the NTSC check's 60 minutes, almost all
in S8's crossing solver on one thread. S8 now resolves the crossings
known in each block on the worker threads (HLD §3.6), each in the laser
window its serial turn would see. Ten frames with the corrector went from
112 s to 7.5 s, and with the Gaussian spot alone from 10.8 s to 3.3 s,
with the RF byte-identical. A unit test checks the crossings at 1, 3 and
8 threads, with and without the corrector. `regression_hashes.py check
--only` is unchanged on every project that uses `gaussian_spot` (6 NTSC,
3 PAL); the full checks are Phase 6's end checks.

### Task 6.2 — `.ddd.flac` output (D8b)

- Before implementing, establish from the DomesdayDuplicator's source and
  a real `.ddd.flac` capture how it writes the file:
  - the FLAC header's sample rate, since FLAC cannot state 40 MHz;
  - bits per sample and channels;
  - block size and metadata.

  Then check that the pinned ld-decode reads it.
- Write the HLD §2.3 design before the code:
  - the output key (proposed `output.format: ddd_flac | s16`, default
    `ddd_flac`);
  - the encoder: libFLAC from the dev shell, pinned through `flake.lock`, at
    compression level 8;
  - how reproducibility is defined. The resolved project records a
    SHA-256 of the decoded samples as well as of the file, because a
    different FLAC encoder could write different bytes for the same
    samples.
- Implement it in `rf_sample_writer` (S14) behind the existing sample-sink
  interface, so the samples are identical in both formats.
- Update every consumer of `.s16`:
  - `round_trip.py` and the other `scripts/` that read the RF, through one
    reader that takes either format;
  - the functional tests;
  - the hash checks, which compare decoded samples. Committed projects
    that set no format change their file, not their samples.
- **Acceptance:**
  - unit tests: the encoded samples decode to the s16 words exactly, at
    any block size and thread count;
  - a functional test decodes a `.ddd.flac` run with the pinned ld-decode;
  - the file is about 50 % of the `.s16`'s size; the ratio measured on the
    round-trip baselines of both standards is recorded in the HLD;
  - both hash checks unchanged on the decoded samples, in the phase's end
    checks;
  - the output, CLI and project-file pages updated for both standards.

**Outcome.** The DomesdayDuplicator's `ddd-gui` source and a real capture
(an NTSC CAV side, libFLAC 1.5.0) give the format: native FLAC (`fLaC`,
not Ogg), mono, 16 bits, compression level 8 (4096-sample blocks), the
STREAMINFO rate field labelled 40 000 Hz (the label `ld-compress` uses
too), no seek table, and Vorbis comments with the real rate
(`DDD_SAMPLE_RATE_HZ=40000000`). The capture is 28 % of its words' size.
The pinned ld-decode reads a name ending `.flac` through PyAV.

- `output.format: ddd_flac | s16`, default `ddd_flac`; `output.rf_path`
  must end in the format's extension, and a `.s16` path with no format is
  an error that names both remedies. The resolved project and the dropout
  truth are named from the path without its extension.
- S14 maps the codes to words, hashes them, and hands them to a word sink:
  `Signed16WordSink`, or `DddFlacWordSink` (libFLAC from the dev shell,
  found through pkg-config, level 8, up to eight threads). The file is
  streamed: STREAMINFO states the run's sample count up front and leaves
  the MD5 unset. The comments are `ENCODER`, `DDD_SAMPLE_RATE_HZ` and
  `DDD_DECIMATION`.
- The resolved project records `rf_samples_sha256`, the words as `.s16`
  bytes, beside `rf_sha256`, the file's hash. Since the samples hash of a
  `.ddd.flac` is the `.s16` file's hash, the earlier records stay
  comparable.
- Every committed project now writes `.ddd.flac`. The scripts read RF
  through one reader, `rf_analysis.read_rf_words` (`.ddd.flac` through
  libsndfile, `.s16` memory-mapped). `round_trip.py`, `verify_stages.py`
  and `end_to_end.py` write `.ddd.flac`, and `regression_hashes.py`
  hashes decoded samples and leaves `rf_sha256` out of the resolved text.
- Unit tests: a `.ddd.flac` decodes to the `.s16` words at block sizes
  1000, 4096 and 65 536 and 1, 3 and 8 threads, and its bytes are the same
  at each; its header; the samples hash in both formats; a wrong sample
  count is refused; the paths and the validator. Functional tests read the
  decoded samples, and `format: s16` holds the same samples as the
  default. The round-trip tests decode `.ddd.flac` with the pinned
  ld-decode.
- Size, on the 100-frame round-trip baselines: 22.4–24.8 % of the `.s16`
  on NTSC and 21.1–23.9 % on PAL, recorded in HLD §2.3. That is half the
  50 % D8b assumed.

### Phase 6 end checks

After Task 6.2, once: as [Phase 5's](#phase-5-end-checks), with the round
trips run from `.ddd.flac` output.

Checks run (`build/phase6_end`):

- `ctest`: 707 of 707 pass. `python3 -m unittest discover -s scripts`:
  289 pass. `mkdocs build --strict` passes.
- `regression_hashes.py check`, against the records made from `.s16`: on
  all 35 NTSC and 31 PAL projects, every RF's samples and every tap file
  match, and each `rf_samples_sha256` (70 NTSC, 62 PAL) equals the
  recorded `.s16` hash. The resolved projects differ only by the
  `.ddd.flac` `rf_path`, the `format` line and the `rf_samples_sha256`
  line, so `check` reports every project and the records were not
  rewritten.
- `verify_stages.py`: every check passes on both standards (40 NTSC, 35
  PAL).
- The baseline round trips from `.ddd.flac`: on NTSC, ld-decode's results
  on all four baselines equal the `.s16` record's, every value. The PAL
  record predates the `5d5e5a6` pin, which changed the truth, so the
  format was checked directly: ld-decode's CVBS, EFM and audio from PAL
  CAV 55 mm are byte-identical from the `.ddd.flac` and from its decoded
  `.s16`, and so are the reference demodulator's (NTSC carrier and
  CAV 55 mm).

---

## Phase 7 — Close-out

### Task 7.1 — HLD, register and notes

- HLD:
  - §1.1 and §3.1 say dropouts are implemented;
  - §2.3 lists the dropout truth file and the `.ddd.flac` default (D8b);
  - §3.3 and §4 give the new keys and modules;
  - §5 and §6 give the new checks and runs;
  - §7 keeps only open questions. The settled choices move into the
    sections they belong to, as declared choices with their reason: the rms
    EFM detector, the ideal capture, the interpolated §4.19.1 (D6b) and
    the 4fsc-only input (D8a).
- Update every register row this plan touched, and every stage note's
  open items and PAL section.
- **Acceptance:** no "designed but not implemented" left in the HLD for
  work this plan did; every remaining open point names what would close it.

### Task 7.2 — Documentation and checks

- User manual: the defect and time-base keys, the dropout truth file, the
  impairments pages and the round-trip page, for NTSC and PAL. Developer
  docs: [README.md](README.md), `TESTING.md`, `scripts/README.md`.
- Run every check:
  - the unit tests;
  - the script self-tests;
  - the functional tests;
  - both hash checks;
  - `mkdocs build --strict`;
  - `scripts/doc_diagrams.py --check`;
  - clang-format and clang-tidy.
- **Acceptance:** all pass; the results recorded in this plan.

### Results

Done 2026-12-10, on top of `f0d7622`.

- **Task 7.1.**
  - HLD: §2.2 states the 4fsc-only input as a declared choice (D8a); §3's
    status, §3.1's impairment list and §3.5's S9, S10, S11 and S13
    realisations give the defects and the time-base spectrum with their
    keys and modules; §3.5 states the rms EFM detector, the linear
    interpolation of §4.19.1 and §11.3.2 (D6b) and the ideal capture as
    declared choices with their reasons; §4 gives S14's two sinks; §5 the
    time-base check and the reference demodulator's fit; §6 the profile
    runs, EF4's run-out rule and the readout-MTF note. §7 is a table of
    the open questions, each with its register rows and what would close
    it. No "not implemented" or "planned" is left for this plan's work.
  - Register: the rows this plan touched already carried their outcomes;
    PAL-M1's "Settled by" now covers the quantisation as well as the
    breaks.
  - Stage notes: S1 (PAL-M1), S6 (the Figure 25 detector marked declared;
    PAL-P1's derivation), S11 (P5 settled, the tilt delay, PAL-P2) and S13
    (the capture chain's check and the "ideal-disc offset") updated. The
    other notes' open items and PAL sections were current.
- **Task 7.2.**
  - User manual: the README, the site's home page, the mastering flow and
    the disc-model page no longer call the time-base spectrum planned;
    the round-trip page has the player-profile runs, and its PAL noise
    row gives PAL-P4's cause. Developer docs: [README.md](README.md),
    `TESTING.md` (the profile runs), `scripts/README.md` and
    `capture_survey.py`'s help (an RF file, not an `.s16`).

Checks run (`build/phase7_end`, predictions written first):

| Check | Result |
|---|---|
| `cmake --build build --clean-first`, with clang-format and clang-tidy | no warning, no error |
| `python3 -m unittest discover -s scripts` | 289 pass |
| `ctest`, unit and functional | 707 of 707 pass |
| `mkdocs build --strict` | passes |
| `scripts/doc_diagrams.py --check` | 29 figures up to date |
| `regression_hashes.py check`, NTSC | every RF samples hash and tap matches the pre-Phase 6 record; the only differences are Phase 6's resolved-project lines (`rf_path` suffix, `format`, `rf_samples_sha256`; 70 of each), so it exits 1, its log identical to the Phase 6 end check's |
| `regression_hashes.py --standard pal check` | the same: 62 of each line, nothing else |

The hash records still predate the `.ddd.flac` output; recording them
again at this commit makes `check` exit 0.

---

## Open points this plan cannot close

These wait on something outside the repository. Task 7.1 keeps each in the
HLD's §7 or the register with what would close it.

| Rows | What is missing |
|------|-----------------|
| M5, R5, G5 | The conditions of Bögels's 1976 crosstalk measurement; Dil & Jacobs 1979, or a crossed-grating calculation |
| P8, G4, PAL-R3 | The duty cycle a disc was cut with (de Haan & Velzel 1977), and the pit shape: an AFM of a pressed disc, or Legierse 1987 |
| P4, G6 | Recorder documentation of the cutting exposure and the aperture corrector; a disc with known mastering parameters |
| R1, R2, R8, R12, G3, PAL-R1, PAL-R2 | A player's measured RF response (a modulated-laser test at the photodiodes, or a service manual), or a recorder's level record |
| R6, R7 | A second DomesdayDuplicator board measured with a network analyser |
| P11, PAL-P5 | A test disc that documents its recorded values (for PAL, with IEC 60856 Figures 8 and 10), and a PAL capture below 7.06 MHz |
| P3 (part) | A capture near the §12.2.2 noise limit (Phase 3 covers the dropout part) |
| G7, PAL-R4 | A capture's noise floor against frequency at several radii; a player's detector-noise measurement; a second PAL disc or player |
| G8 | Crosstalk measured against tracking offset, at stated conditions |
| PAL-G1 | PAL captures beyond GGV1011: a CLV disc, an EFM disc, one reaching 145 mm, a recorded player (the user's decision); with it, the PAL programme-EFM slice levels |
