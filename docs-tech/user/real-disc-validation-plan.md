# Validating the disc model against real discs — implementation plan

Test whether ld-creator's model of a LaserVision disc, stage by stage,
represents real NTSC discs read on real players. The
[NTSC modulation plan](ntsc-video-modulation-plan.md) built the model from
the standard and the literature and checked it against the standard (the
IEC reference demodulator) and against ld-decode. This plan checks it
against captures of real discs, and against mathematical results the model
must satisfy whatever the data say.

The plan works in this order:

1. a catalogue of the available captures, and tools to cut and measure them;
2. mathematical checks that need no capture;
3. single effects with a sharp prediction, measured on chosen captures;
4. separating what the player contributes from what the disc contributes;
5. a closed loop: re-master a real capture's video through the model and
   compare the two RF signals sample by sample;
6. close-out: calibrated parameters, settled findings, documentation.

Scope: NTSC. The PAL real-disc checks are the
[PAL plan](pal-parity-plan.md)'s Phase 9, on GGV1011 alone (its decision
6), catalogued in [PAL (GGV1011)](#pal-ggv1011) below. The other PAL
captures (most of the Domesday material) are not used: outliers row
[PAL-G1](ntsc-model-outliers-plan.md#pal).

---

## Ground rules

The modulation plan's [ground rules](ntsc-video-modulation-plan.md#ground-rules)
apply unchanged. In addition:

### Captures stay outside the repository

- Captures are read in place from the capture shares. Excerpts are cut into
  `build/captures/`, never into the source tree (AGENTS.md).
- The paths of the captures, and who contributed them, are kept in an
  untracked manifest, `build/captures/manifest.yaml`. Committed documents
  and scripts name a capture by a **catalogue label** (disc, side, player,
  year), never by path or contributor.
- Each excerpt's SHA-256 is recorded with its label, so a result can be
  reproduced from the same excerpt.

### The prediction comes first

- For every measurement on a real capture, the model's prediction, with
  the parameters it uses, is written into
  [ntsc-round-trip-metrics.md](ntsc-round-trip-metrics.md) **before** the
  capture is measured. An agreement found after tuning the model to the
  capture is not an agreement.
- A parameter may be fitted to a capture only under the modulation plan's
  rule (dataset named, method documented, register row `calibrated`). It
  is then checked on captures, radii or players **not** used in the fit.

### The judge is the standard, not ld-decode

- Measurements on real RF use the independent tools: the IEC reference
  demodulator (`tools/reference_demod`, run by `scripts/reference_decoder.py`), `scripts/vits_measure.py` and
  `scripts/rf_analysis.py`. ld-decode's results are reported next to them,
  as in the modulation plan, but never serve as the reference.
- In the closed loop (Phase 5) the source video is estimated with the
  reference demodulator, not with ld-decode, so that ld-decode's
  calibration cannot enter the comparison.

### What the model does not carry

The model carries analogue audio and EFM (the
[audio and EFM plan](ntsc-audio-and-efm-plan.md)) but no disc defects;
real captures carry all three. A comparison with a model run without audio
or EFM, as every comparison before that plan was, masks:

- the analogue audio carriers (2.3 and 2.8 MHz, §8) ± 150 kHz, and their
  intermodulation products listed by Task 3.5;
- 0–1.75 MHz on discs with EFM (HLD §3.4);
- lines and fields flagged by a dropout detector (Task 1.4).

---

## Capture catalogue

The shares hold about 390 capture files. The NTSC ones useful here are
listed below by catalogue label. **Player** is the player model, or its
code name where the model is not recorded. Task 1.1 confirmed every entry from
the RF (`scripts/capture_catalogue.py`; one row per capture in the untracked
`build/captures/catalogue/catalogue.md`). Every capture is NTSC at
39.996–40.013 MHz unless noted. EFM is read from the spectrum (0.3–1.5 MHz
over 1.9–2.15 MHz: +20 to +28 dB with EFM, −6 to +11 dB without), the
analogue carriers from their lines (15 dB over the floor), CAV or CLV from
the VBI. A player is as the manifest records it: the RF cannot name one.

### One disc on several players

| Disc | Players | Use |
|---|---|---|
| GGV1069 side 1 (Pioneer test disc) | LD-V4300D (unit 1), captured 2019, 2020 and 2025; LD-V4400 (from the file name); CLD-V2800 | CAV, no EFM, both analogue carriers. Repeatability on one player across six years; differences between three players on one title (Phase 4) |
| GGV1069 side 2 | LD-V4400 (from the file name; its readout matches side 1's LD-V4400 capture within 0.22 dB) | CAV, pictures 853 to the lead-out, no EFM. Carries the NTC-7 composite and combination signals and VIRS at 58–97 mm |
| Super Don Quix-ote (CAV) | LD-V4300D "Banana1"; CLD-V2600 | Two players on one title; no EFM |
| Pyramid Patrol (CAV, Mega-LD) | LD-V4300D "Banana1"; unidentified player "SolidSnake", two captures | Two players and repeatability on one title; carries EFM |
| Time Traveler (CAV) | CLD-V2600 (disc A); LD-V8000 (disc B, both sides); CLD-V2600 (Japanese pressing, both sides) | Players and pressings, partly crossed; every copy carries EFM. The Japanese side 1 capture's last excerpt reads picture 1130, so it does not end at the side's end |
| Dragon's Lair 1983 (CAV) | LD-V1000 (three copies); unknown players (four more copies) | Players and pressings; no EFM. The LD-V1000 captures are time-base corrected before the capture (no rotation term) |

There are two LD-V4300D units, "unit 1" and "Banana1". No disc has been
captured on both, so the difference between two units of one model can
only be inferred indirectly (Task 4.3).

The plan uses only the captures listed here. It makes no new captures.

### Discs without EFM (the U8 replica test)

The replica of [U8](ld-decode-findings.md#u8-chroma-level-with-phase-pits-plan-task-101)
lies below 1.5 MHz, where EFM would hide it. These discs predate digital
audio on LaserVision or are arcade discs with analogue audio only.
Confirmed from the RF spectrum (Task 1.1), with the exceptions noted:

| Disc | Players | Notes |
|---|---|---|
| National Gallery of Art (CAV, 1983, both sides) | LD-V4300D unit 1 | No EFM. Still-frame runs: 23 positions on side 1, 51 on side 2 (Task 3.3) |
| Voyager Gallery (CAV) | LD-V4300D "Banana1" | Side 1 has no EFM. **Side 2 carries EFM** (+24.6 dB), so only side 1 serves U8. Side 2 has 55 still positions (Task 3.3) |
| Dragon's Lair 1983, Space Ace 1983, Star Rider, Cliff Hanger, Cobra Command, Albegas, Firefox, MACH3, Thayer's Quest (arcade, CAV) | Several, see above | Early-1980s arcade discs, several copies of most; none carries EFM. Cobra Command disc A and MACH3 disc E carry no audio channel II; MACH3 disc D is a partial capture (16 895 frames) |
| Begas Battle, Super Don Quix-ote (CAV) | LD-V4300D "Banana1" (and CLD-V2600) | Arcade; no EFM |
| Squibnocket (eight short excerpts) | Not recorded | **Not EFM-free:** CLV with EFM (+22 dB) and both analogue carriers; 300 frames each, at playing times 0:00:48 to 0:19:53. The content is not identifiable from the RF |
| GGV1069 | Several | Confirmed without EFM on all five side 1 captures and on side 2: the disc used for U8 (Task 3.1) |

### Pressings of one title

| Disc | Copies | Use |
|---|---|---|
| MACH3 (CAV) | Four Pioneer pressings, one 3M ("Scotch") pressing with visible rot | Pit geometry from two plants |
| Thayer's Quest, Halcyon release (CAV, both sides) | Three copies on one CLD-V2600 | Pressing spread with the player held fixed |
| Dragon's Lair II rev 2 (CAV) | Three serial numbers on one player, plus one more copy | Pressing spread, one player |
| Dragon's Lair 1983, Space Ace 1983, Star Rider, Thayer's Quest arcade (CAV) | Two to seven copies each | Pressing spread |
| Time Traveler (CAV) | US and Japanese pressings | Two plants |

### Test-signal and other discs

| Disc | Player | Use |
|---|---|---|
| Video Essentials test materials (CAV) | Not recorded | CAV, pictures 29 409–46 464 (numbered on from the first side), with EFM and audio channel I only. Carries the NTC-7 composite and combination signals and VIRS at 56–73.5 mm |
| "vidtuningfork2" | Not recorded | CLV, 0:00:00 to 0:41:34, with EFM and both analogue carriers. Carries the NTC-7 composite and combination signals and VIRS |
| GGV1001 | Not recorded | CAV, pictures 3–53 713, no EFM, both analogue carriers. Carries the NTC-7 composite and combination signals and VIRS at 56–104 mm |
| Checking Dolby Surround, Computer Graphics Special (CAV, NTSC-J) | LD-V4300D unit 1 | Already in the [findings' "Other discs"](ld-decode-findings.md#other-discs) survey |
| Bambi, Cinderella (CLV, both sides) | LD-V4300D unit 1 | CLV to the outer radius: crosstalk and the readout's high-frequency limit |
| The Great Pyramid (CLV, start of disc) | LD-V4300D "Banana1" | CLV at the inner radius |
| Airbus, cat-a-log, Highlander THX opening, Terminator 2 (NTSC-J) | LD-V4300D "Banana1" | More discs on the second LD-V4300D. Airbus has no EFM; cat-a-log has. Terminator 2 side 2 and the Highlander opening, labelled CAV, are CLV (time codes), with EFM and no audio channel II |
| Apple Future Worlds; Space Disc Planets (delamination marks) | Not recorded | Condition contrast; CAV, no EFM |
| MIT Aspen map; NASA optics; MIT media; HE010 | Not recorded | The content is not identifiable from the RF. MIT Aspen map: CAV (pictures 286–53 838), no EFM, and no excerpt shows a 525-line frame (stills and jumps), so it is unusable for line-locked work. NASA optics: NTSC, no EFM, and no picture numbers or time codes read. MIT media: CAV, both sides, no EFM. HE010: CAV, with EFM |

### PAL (GGV1011)

The [PAL plan](pal-parity-plan.md)'s Phase 9 uses one PAL disc, the
GGV1011 test disc, both sides, and no other PAL capture (its decision 6).
`scripts/capture_catalogue.py` confirms both captures from the RF (untracked
`build/captures/catalogue_pal/catalogue.md`). It names the standard from
the line timing: IEC 60856's sync, found on the carrier at 7.1 MHz, gives
625-line frames, and IEC 60857's chain finds no sync in this RF. It reads
the §10 VBI from 625-line frames, the analogue carriers at 0.68 and
1.07 MHz (43.75 fH and 68.25 fH) against the floor at 150–250 kHz, EFM from
the spectrum at 0.1–0.45 MHz against 1.85–2.15 MHz, and which of IEC 60856's
test lines 19, 20, 332 and 333 (§9.1.3) carry a signal: an active part more
than 100 mV from blanking, or a subcarrier above 100 mV p-p. A capture carrying both carriers and EFM
would be a finding against §13.4.

| Disc | Player | Frames | Sample rate (MHz) | Format, pictures | EFM | Audio I / II | Test lines |
|---|---|---|---|---|---|---|---|
| GGV1011 side 1 (PAL test disc) | Not recorded | 24 244 | 40.002 | CAV, 75 to 23 715 (55.0–94.2 mm) | no (+2.6 dB) | yes / yes (26 / 31 dB) | 19, 332 |
| GGV1011 side 2 (PAL test disc) | Not recorded | 24 202 | 39.995 | CAV, 104 to 23 702 (55.0–94.2 mm) | no (+2.4 dB) | yes / yes (26 / 31 dB) | 19, 332 |

Line 19 carries Figure 7's white bar, 2T and 20T pulses and staircase, and
line 332 its modulated staircase (Figure 9). Lines 20 and 333 are blank.
The programme is chapters of test signals: multiburst, flat fields, colour
bars, sweeps.

The disc leaves three gaps, recorded in the PAL section of the
[outliers register](ntsc-model-outliers-plan.md#pal):

- **No CLV.** Both sides are CAV, so PAL CLV is not checked on a real disc.
- **No EFM.** Neither side carries EFM, so PAL's EFM-only discs (§13.4)
  are not checked on a real disc. Neither capture carries both, so there is
  no §13.4 finding.
- **No outer radius.** Both sides end at about 94 mm, so PAL beyond 94 mm
  is not checked.

Discs with rot, cracks or delamination (MACH3 disc E, Dragon's Lair 1983
disc B, Space Disc Planets) are measured only away from the damage, and
catalogued for a future defect model (Task 4.4).

---

## Phase 1 — Capture catalogue and measurement tools

### Task 1.1 — Catalogue

- Write `scripts/capture_catalogue.py`. It reads the untracked manifest
  and, for each capture:
  - confirms the format and sample rate from the RF (the line rate of the
    demodulated sync, not the file name);
  - reads the VBI frame numbers or CLV time codes at the start, middle and
    end, so it knows CAV or CLV and the frame range;
  - measures the RF spectrum in 0.1–2 MHz and around 2.3 and 2.8 MHz, and
    from it records whether EFM and the analogue audio carriers are
    present;
  - writes one row per capture to `build/captures/catalogue.md`.
- Commit the confirmed catalogue tables above, with labels only.
- **Acceptance:** every capture in the tables above has a confirmed row,
  or is marked unusable with the reason. Every *to confirm* and *to
  identify* entry is resolved. The script's spectrum test identifies EFM
  correctly on a disc known to carry it and on ld-creator's RF, which
  carries none.

### Task 1.2 — Excerpts and radius

- Extend `scripts/capture_survey.py` to cut excerpts by catalogue label and
  frame range, record their hashes, and estimate their radius.
- Radius:
  - on CAV, from the frame number and the track pitch;
  - on CLV, from the time code and the CLV speed (§4);
  - cross-checked in both cases by the carrier envelope slope, as in
    [findings, "Excerpts"](ld-decode-findings.md#excerpts).
- **Acceptance:** on the three GGV1069 excerpts already used, the radius
  agrees with the findings within 0.5 mm. On ld-creator RF of known radius,
  the estimate is within 0.2 mm.

### Task 1.3 — Line-locked RF and timing

- Write `scripts/line_lock.py`:
  - find each line's sync time from the reference demodulator's video, with
    no truth file;
  - write that timing series out;
  - resample the RF onto a line-locked grid (an integer number of samples
    per line).
- Both Phase 3 (timebase, Task 3.6) and Phase 5 (comparison without the
  player's timebase) use it.
- **Acceptance:**
  - On ld-creator RF with eccentricity and speed variation (S10), the
    timing series matches the S10 tap within 1 ns rms.
  - The line-locked RF of the impaired run matches the line-locked RF of
    the unimpaired run within the model's quadrature error.
  - Unit tests follow TESTING.md.

### Task 1.4 — Spectral measurement library

- Add to `scripts/rf_analysis.py`:
  - Welch PSD, cross-spectrum, coherence and residual transfer function,
    each with its confidence interval;
  - per-line carrier-band power;
  - a dropout detector (envelope below a threshold), whose flagged lines
    are masked everywhere else.
- **Acceptance:**
  - Unit tests on synthetic signals with known spectra, coherence and
    transfer function. The confidence intervals cover the truth at their
    stated level in a seeded Monte Carlo.
  - The dropout detector finds dropouts inserted at known positions into
    ld-creator RF, with no false positives on clean RF.

---

## Phase 2 — Mathematical checks

These need no capture. They establish that the model is correct as
mathematics before it is compared with discs.

### Task 2.1 — Bessel-null deviation check (S5, S7)

- Modulate a single sine tone and raise its amplitude through the first
  carrier null, where J₀(β) = 0 at β = 2.4048. This is the classic FM
  deviation calibration and needs no reference data.
- Also compare the sideband amplitudes Jₙ(β) for n ≤ 4 with the Bessel
  functions, on the S5 output and after S7 and the ideal disc.
- **Acceptance:** on the S5 output:
  - the null lies at the deviation implied by §9.2.1–9.2.3 within 0.1 %;
  - the carrier at the null is below −60 dBc;
  - Jₙ agree within 0.05 dB.

  After S7 and the ideal disc, any departure is explained by those stages'
  documented behaviour.

### Task 2.2 — Invariants of the readout (S11)

Property-based unit tests, with seeded random pit patterns, of both readout
models:

- **Passivity:** the photocurrent stays in [0, 1].
- **Shift equivariance:** shifting the pits shifts the output.
- **Time reversal:** reversing the track reverses the output (the spot is
  symmetric).
- **Speed scaling:** doubling the track speed while halving every length
  gives the same RF.
- **Limits:**
  - phase → 0 gives the land level;
  - width → 0 gives the land level;
  - a pit as wide as every track gives no AC signal;
  - narrow pits give the linear model with contrast 4m.
- **Continuity:** small parameter changes give small output changes.

**Acceptance:** every property holds within the model's quadrature error,
on at least 100 random patterns each, at the round-trip parameters and at
the edges of their ranges.

### Task 2.3 — Convergence (S11)

- Halve each discretisation of the phase-pit model in turn:
  - pupil quadrature;
  - frequency grid;
  - mode floor;
  - track-part floor;
  - kernel table interval;
  - window.
- Estimate each error by Richardson extrapolation.
- **Acceptance:** each estimated error is at or below the tolerance the
  S11 note and the unit tests state (10⁻⁴ in harmonics, 2·10⁻⁴ in the
  mean). Any that is not is fixed or the tolerance corrected.

### Task 2.4 — Reproduce the literature (S11)

- Reproduce the published signal-against-pit-geometry curves:
  - Braat, Dirksen and Janssen, "Diffractive read-out of optical discs",
    already acquired ([secondary sources](disc-model/secondary-sources.md));
  - Hopkins, JOSA 69 (1979), and the readout chapter of Bouwhuis et al.
    (1985), both to acquire. The modulation plan's Task 1.4 lists them as
    paywalled and loan-only.
- **Acceptance:** each reproduced curve matches the published one within
  its digitisation error, or the difference is explained (different pupil
  filling, wall model, normalisation) in the S11 note.

### Task 2.5 — Bound on the scalar approximation (S11)

- The pits (0.4–0.6 µm wide) are narrower than the wavelength (632.8 nm
  in the §11.1.1 reference player, about 780 nm in laser-diode players),
  where scalar diffraction starts to fail and polarisation matters. The
  bound is computed at both wavelengths.
- Write an independent rigorous coupled-wave analysis of a 1-D lamellar
  grating, `scripts/rcwa_grating.py`, after Moharam et al., JOSA A 12,
  1068 (1995), for TE and TM.
- Compare its diffraction-order amplitudes with the scalar thin-mask
  result for two gratings:
  - the cross-track grating of tracks (pitch 1.67 µm, groove of the pit
    width);
  - the along-track grating at carrier periods (1.1–2.0 µm).
- Carry the order amplitudes into the predicted fundamental and mean.
- **Acceptance:**
  - The script reproduces a published RCWA benchmark.
  - The S11 note records the bound on the scalar model's fundamental and
    mean, for each pit width in use.
  - If the bound exceeds 1 dB in the fundamental, or 20 % in the slope of
    the mean against pit frequency (the U8 replica), it is put to the user
    (AGENTS.md §12) before Phase 3 measures U8.

---

## Phase 3 — Single effects on real captures

Each task records its prediction first, measures it on the captures named,
and reports agreement, or a finding.

### Task 3.1 — Baseband video replica (U8, S11)

- On the confirmed EFM-free discs, at three radii each, estimate the
  complex transfer from the reference demodulator's video (luma and
  chroma bands) to the RF in 0–1.5 MHz.
- Use at least two players.
- Also measure the burst's line-to-line scatter through the IEC chain,
  which the replica raises (U8).
- Model the low-frequency response of the player's RF path and of the
  capture (S12, S13) from the noise floor's shape, because a high-pass
  there would remove the replica.
- **Acceptance:** the replica's level and its dependence on radius are
  measured with confidence intervals. U8 is settled one of three ways:
  - real discs carry the replica at the model's level for a fitted pit
    width;
  - they carry it weaker, which is evidence against the scalar model at
    these widths, read together with Task 2.5;
  - it is absent.

### Task 3.2 — Readout response against radius (S9, S11)

- On every disc with multiburst, measure through the IEC chain:
  - the multiburst;
  - the 3.58 MHz VIRS chroma;
  - the carrier envelope slope.

  Measure at five or more radii from the inner to the outer edge, on
  GGV1069 on all three players and on the test-signal discs.
- Predict from the model with the IEC reference optics.
- Fit pit width and effective NA per disc and player. Validate on held-out
  radii.
- **Acceptance:** for each disc and player, either the reference optics
  explain the curve within 0.5 dB, or a `calibrated` register row records
  the fit and its held-out residual.

### Task 3.3 — Crosstalk (S11)

- **CAV still frames** (National Gallery of Art, Voyager Gallery):
  - Inside a run of identical frames, both neighbours are aligned copies,
    and the model predicts a coherent contribution of about −26 dB, not
    interference.
  - At a run's first and last frame, one neighbour differs, and the model
    predicts uncorrelated crosstalk of −39 to −72 dB.
  - Measure the excess difference between consecutive identical frames at
    the run boundaries over the interior.
- **CLV outer radius** (Bambi, Cinderella): measure the neighbour's beat on
  the flat-field VITS lines against radius.
- **Acceptance:** the measured levels are within 3 dB of the prediction,
  or the difference becomes a finding with the measurement attached.

### Task 3.4 — Surface noise: additive or not (S11, S12)

- Average a VITS line, which repeats every frame, over many frames. The
  residual is noise plus crosstalk.
- Measure the residual's PSD near the carrier and away from it.
- Test whether its level follows the instantaneous carrier envelope, as
  pit-edge jitter would, or stays constant, as the additive model assumes
  (a Phase 10 decision).
- Also measure the noise PSD on the blank regions the catalogue finds.
- **Acceptance:** the additive assumption is confirmed within the
  measurement's confidence interval, or the user is asked (AGENTS.md §12)
  whether to model a signal-dependent part, with the measured size of that
  part.

### Task 3.5 — Carrier harmonics and intermodulation (S6–S9)

- On real RF, measure:
  - the carrier's second harmonic, up to 20 MHz, which the 40 MSPS capture
    reaches;
  - the analogue audio carriers' levels relative to the video carrier;
  - the audio–video intermodulation products, such as fc ± 2fa and
    2fa1 − fa2.
- Predict the second harmonic from the duty cycle (S7, S8 pit length bias)
  and the phase-pit readout.
- **Acceptance:**
  - the second harmonic agrees within 2 dB, or the duty cycle is
    calibrated from it;
  - the audio levels and products are recorded as data for the future
    audio stages (S6), with the list of frequencies the comparisons mask.
- The audio and EFM plan's Task 8.3 has measured the subcarrier and EFM
  levels and the subcarriers' products on seven excerpts
  ([metrics](ntsc-round-trip-metrics.md#audio-and-efm-levels-on-real-captures-audio-and-efm-plan-task-83)).
  Two differences from the model are left unexplained for this task: the
  subcarriers read 2.4–4.3 dB below the model near 55 mm and 1.2–2.0 dB
  below further out, and the EFM a further 1.9–3.6 dB low. The outliers
  plan's Phase 3 measures them further (its R1 and R2).

### Task 3.6 — Timebase (S10)

- From Task 1.3's timing series, take the spectrum of the line timing
  error on each player: eccentricity at the rotation frequency and its
  harmonics, spindle speed variation, and residual jitter.
- **Acceptance:** for each player, either the S10 parameters in use explain
  the spectrum, or they are calibrated from it (register rows naming the
  captures), and the round trip's timebase thresholds are checked against
  the measured worst case.

---

## Phase 4 — Player and disc

### Task 4.1 — Repeatability and players on GGV1069

- **Repeatability floor:** the three LD-V4300D unit 1 captures of one disc
  (2019, 2020, 2025), measured as in Phase 3. This is the floor any
  between-player difference must exceed.
- Then compare that player with the LD-V4400 and the CLD-V2800 on GGV1069.
- **Acceptance:** for each quantity measured in Phase 3, a table of the
  repeatability floor and the between-player differences with confidence
  intervals. A difference counts as a player effect only above the floor.

### Task 4.2 — Pressings and plants (S8, S9)

- Fit pit width and effective NA (Task 3.2's method) on each copy of the
  multi-copy titles. Hold the player fixed where the catalogue allows:
  Thayer's Quest Halcyon and Dragon's Lair II rev 2.
- Compare the Pioneer and 3M pressings of MACH3, and the US and Japanese
  pressings of Time Traveler.
- **Acceptance:** the spread of pit width within and between plants is
  recorded. The register's pit-width range and the end-to-end projects'
  0.6 µm are checked against it, and corrected if they lie outside it.

### Task 4.3 — Separating player from disc

- Fit, by least squares over the crossed set (GGV1069, Super Don Quix-ote,
  Pyramid Patrol, Time Traveler, Dragon's Lair 1983), a model of the form:
  - response in dB = disc term (radius, frequency) + player term
    (frequency).
- Check it on pairs left out of the fit.
- The two LD-V4300D units fall in groups that share no player: unit 1
  with the LD-V4400 and CLD-V2800 (GGV1069), "Banana1" with the CLD-V2600
  (Super Don Quix-ote) and "SolidSnake" (Pyramid Patrol). Compare the two
  units through their disc terms instead: estimate each disc's term from
  its fitted pit width and effective NA (Task 4.2), then compare the
  player terms that remain. Record the unit-to-unit spread with its
  interval, which carries the error of the disc-term estimate.
- **Acceptance:**
  - player terms for each player, with intervals;
  - the held-out residual is within the repeatability floor, or the
    additive form is rejected and the finding recorded;
  - the S12 player profiles (`bbc_vlp830` and any new ones) are checked
    against the player terms.

### Task 4.4 — Defect catalogue

- On the damaged discs, record dropout length, rate and depth against
  radius with Task 1.4's detector. Record it as data only.
- **Acceptance:** a table in the metrics document, and an open item in the
  S9 note for a future defect model. No model change.

---

## Phase 5 — Closed-loop re-mastering

### Task 5.1 — Source estimate

- Write `scripts/rf_to_cvbs.py`. It decodes a real capture with the
  reference demodulator, with no truth file and Task 1.3's timing, into a
  4fsc NTSC `.cvbs` with its `.meta`, which S1 accepts.
- Where the capture carries a test signal that videosynth generates
  exactly (VITS, VIRS, test-disc patterns), the generated signal replaces
  the estimate on those lines.
- **Acceptance:** S1 validates the output. On ld-creator RF, the estimate
  matches the original truth within the round-trip thresholds.

### Task 5.2 — Method floor

- Apply the whole loop to ld-creator RF, whose source is known:
  - real-like RF from a project;
  - its source estimate;
  - re-mastered RF from the estimate;
  - comparison of the two RF signals on the line-locked grid.

  Run it with and without noise and crosstalk.
- **Acceptance:**
  - coherence and residual transfer function are recorded against
    frequency;
  - the floor is quantified, for example residual flat within 0.2 dB and
    coherence at least 0.99 in 4–13 MHz without noise;
  - the error the estimate's own channel effects add is shown to be second
    order. These numbers are the limit against which real captures are
    judged.

### Task 5.3 — Real captures

- Run the loop on:
  - GGV1069 on all three players, at three radii;
  - one CLV disc;
  - two EFM-free discs.
- Use the masks from the ground rules. Set the disc and player parameters
  from Phases 3 and 4 (calibrated where they were).
- **Acceptance:** residual transfer functions and coherence against
  frequency and radius, compared with the method floor. Each band where
  coherence falls below the floor is attributed to a stage or recorded as
  a finding.

### Task 5.4 — Ablation

- Switch each stage's effect off in turn on the Task 5.3 runs:
  - cutting exposure;
  - pit geometry;
  - phase-pit or linear readout;
  - focus and tilt;
  - noise;
  - crosstalk;
  - the player front end;
  - eccentricity.

  Record each one's change in coherence and residual.
- **Acceptance:** a table per stage and capture. A stage whose removal
  *raises* coherence is a finding against that stage, and is put to the
  user before anything changes.

### Task 5.5 — Held-out validation

- With every parameter calibrated in Phases 3–5 fixed, run the loop on
  captures and radii used in no fit: at least one disc and one player
  each.
- **Acceptance:** the held-out coherence and residual are within the
  in-sample ones' intervals, or the overfit is recorded and the
  calibration revised.

---

## Phase 6 — Close-out

### Task 6.1 — Calibrated player and disc profiles

- Turn the calibrated parameters into documented project profiles, for
  example an LD-V4300D player in S12 and a measured pressing's pit
  geometry in S9, each naming the captures it was fitted on.
- Run the round trip on them.
- **Acceptance:** the profiles validate. Their register rows are
  `calibrated` with their datasets. The round trip's results on them are in
  the metrics document.

### Task 6.2 — Findings and stage notes

- Update every U-item the phases settled, the stage notes' assumptions and
  open items, and the parameter register.
- **Acceptance:** each U-item is either attributed with evidence, or
  remains open with the measurement that would settle it.

### Task 6.3 — Tools, tests and documentation

- Unit tests for every new script, and a functional test that runs
  catalogue, excerpt, line lock and closed loop on ld-creator RF, so it
  needs no share.
- Update the user documentation where calibrated profiles appear:
  - `docs/user-manual/round-trip-testing.md`;
  - `docs/reference/project-file.md`;
  - the published stage pages.
- Update `scripts/README.md` and `TESTING.md`.
- **Acceptance:** tests pass, `mkdocs build --strict` passes, and the
  documentation matches the code (AGENTS.md §9).
