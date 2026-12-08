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
register row, as settled or with its next candidate.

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
- **Acceptance:** P5 and P6 settled or narrowed to one stage; PAL-P2 with
  its derivation.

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
  - both hash checks unchanged on the decoded samples;
  - the output, CLI and project-file pages updated for both standards.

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

---

## Open points this plan cannot close

These wait on something outside the repository. Task 7.1 keeps each in the
HLD's §7 or the register with what would close it.

| Rows | What is missing |
|------|-----------------|
| M5, R5, G5 | Hopkins 1979 and Velzel 1978 (paywalled), or a crossed-grating calculation |
| P8, G4, PAL-R3 | The pit shape: an AFM of a pressed disc, or Dil & Wesdorp 1979 and Legierse 1987 |
| P4, G6 | Recorder documentation of the cutting exposure and the aperture corrector; a disc with known mastering parameters |
| R1, R2, R8, R12, G3, PAL-R1, PAL-R2 | A player's measured RF response (a modulated-laser test at the photodiodes, or a service manual), or a recorder's level record |
| R6, R7 | A second DomesdayDuplicator board measured with a network analyser |
| P11, PAL-P5 | A test disc that documents its recorded values (for PAL, with IEC 60856 Figures 8 and 10), and a PAL capture below 7.06 MHz |
| P3 (part) | A capture near the §12.2.2 noise limit (Phase 3 covers the dropout part) |
| G7, PAL-R4 | A player's detector-noise measurement; Heemskerk 1978; a second PAL disc or player |
| G8 | Velzel 1978; crosstalk measured against pitch and tracking offset |
| G12 | The upstream answer to analogue-video-specifications issue 3 |
| PAL-G1 | PAL captures beyond GGV1011: a CLV disc, an EFM disc, one reaching 145 mm, a recorded player (the user's decision); with it, the PAL programme-EFM slice levels |
