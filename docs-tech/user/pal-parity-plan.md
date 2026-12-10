# PAL at parity with NTSC — implementation plan

Bring PAL (IEC 60856) to the same level as NTSC (IEC 60857): the same
stages, effects, verification, round trip, real-disc checks and user
documentation. NTSC reached that level through the
[video plan](ntsc-video-modulation-plan.md), the
[audio and EFM plan](ntsc-audio-and-efm-plan.md), the
[real-disc plan](real-disc-validation-plan.md) and the
[outliers plan](ntsc-model-outliers-plan.md). This plan does the same for
PAL, and makes the code standard-neutral first so that PAL does not
duplicate it.

Today no code has a video-standard type. Timing and IEC values are
compile-time constants in `include/ld_creator/standards/ntsc_timing.h` and
`iec_60857.h`, used at about 50 sites, and S1 rejects every preset except
`NTSC` (`src/cvbs_input/cvbs_metadata.cpp`). Several stages also assume
line-locked sampling, which PAL 4fsc does not have:

| Assumption | Where | Why it fails for PAL |
|------------|-------|----------------------|
| Whole samples per line (910) and blocks of whole lines | S1 `ReadBlock`, `ICvbsInput` contract, `kLinesPerBlock` in the runs | PAL 4fsc is 1135.0064 samples per line on average. Only the frame is normative: 709 379 samples |
| Fm = 6 · 910 · fH | A3 positions, A4 subcarrier ratios (3/112, 11/336), E2 event grid (Fm/f_bit = 75 000/3773), carrier diagnostic | For PAL, Fm/fH is not an integer |
| Sample origin 57/90 | S2 phases u_m = (15m − 57)/90, A1, A3, E1 | The PAL origin is ½ sample (CVBS spec, PAL preset) |
| Rates as rationals with NTSC denominators | `disc_run.cpp` (Fr/Fm = 176/189, 8 008 000 per 3 frames), S8 (fr = 30000/1001) | PAL has other numerators and denominators |
| Sequences of 8008/5 audio samples and 245.245 EFM frames per frame | A1, A3, A4 scan, E1 | PAL has exactly 1920 audio samples and 294 EFM frames per frame |
| `constexpr` defaults filled when `ProjectConfig` is built | `project_config.h`, `project_validator.cpp` | The standard is not known until the `.meta` has been read |

Per-frame arithmetic stays exact for PAL, as the table below shows.

| Per PAL frame (1/25 s) | Count |
|---|---|
| 4fsc samples | 709 379 |
| 6 × 4fsc samples | 4 256 274 |
| 80 MHz readout samples | 3 200 000 |
| 48 kHz audio samples | 1920 |
| EFM frames | 294 |
| Channel bits | 172 872 |

Scope:

- **Everything implemented for NTSC:**
  - video, analogue audio with CX, EFM digital audio and EFM data;
  - the carrier diagnostic and the disc run;
  - every disc impairment, the noise, crosstalk, phase-pit readout and
    player profiles;
  - the independent verification;
  - the round trip;
  - the real-disc checks.
- **Analogue audio or EFM, never both.** On a PAL disc with EFM, "the
  analogue audio subcarriers shall not be recorded" (IEC 60856
  Amendment 2 §13.4; programme status code mode 2, Appendix C). NTSC
  instead lowers them to −30 dB.
- **Not in scope:** features NTSC does not yet have, namely
  dropouts and the time-base spectrum, now in the
  [HLD open-points plan](hld-open-points-plan.md). Each is built on the
  standard-neutral core of Phase 2 and accepted on both standards when it
  lands.
- **No new outputs.** The output stays `.s16`, the resolved project and the
  taps.

---

## Ground rules

The ground rules of the
[video plan](ntsc-video-modulation-plan.md#ground-rules), the
[audio and EFM plan](ntsc-audio-and-efm-plan.md#ground-rules) and the
[real-disc plan](real-disc-validation-plan.md#ground-rules) apply to PAL
unchanged: no unexplained formulas; the project file is the complete
description of a run; ld-decode is the instrument under test; the
prediction comes first; the judge is the standard. In addition:

- **NTSC does not move.** Every NTSC project gives byte-identical RF,
  taps and resolved project before and after each phase. Phase 2 records
  the hashes, and each later phase rechecks them. The NTSC round-trip
  baselines reproduce unchanged.
- **One pipeline.** PAL is a set of values and exact ratios passed to the
  same stages, not a copy of them. Where a stage's realisation depends on
  the standard (S2's phases, A4's ratios, E2's grid), the stage derives it
  from the standard's rationals when it is built. No `if (pal)` branches
  appear inside the per-sample loops.
- **The standard comes from the input.** The video standard is read from
  the `.meta` preset (HLD §2.2). A project cannot override it.
- **Line lock is exact.** Every PAL frequency and clock is an exact
  rational multiple of fH = 15 625 Hz, never a rounded constant:
  - fsc = (1135/4 + 1/625) fH = 4 433 618.75 Hz;
  - 4fsc = 17 734 475 Hz;
  - audio channel I = 43.75 fH = 683 593.75 Hz;
  - audio channel II = 68.25 fH = 1 066 406.25 Hz;
  - Fs = 1764/625 fH = 44 100 Hz (Amendment 2 §13.2).
- **Analogue audio with EFM is an error.** A PAL project that names both
  `input.audio_pair` and `input.efm_path` fails validation, citing
  Amendment 2 §13.4. It is not an IEC tolerance, so
  `allow_out_of_tolerance` cannot waive it.
- **Documentation ships with the code.** Each phase that changes
  user-visible behaviour updates the published pages it names, in that
  phase (AGENTS.md §9). A page never describes PAL behaviour before it is
  implemented. Until then, it says what is not yet available.

### Sources

**Primary (normative):**

- [IEC 60856-1986](../analogue-video-specifications/docs/laserdisc/IEC-60856-1986-Laservision-PAL/IEC-60856-1986-Laservision-PAL.md):
  - §4: disc geometry. §4.7: CAV at one revolution per frame (25 rev/s),
    CLV at 8.4–9.5 m/s. §4.15: pitch. §4.18.1: radial deviation 160 µm.
    §4.19.1: time-base error, CAV 12 µs p-p at 55 mm and 4.6 µs p-p at
    145 mm (25 Hz, 12 dB/octave); CLV 12 µs p-p at 55 mm (25 Hz) and at
    145 mm (9 Hz). §4.19.2: adjacent tracks ±25 ns.
  - §7.2: PWM and the subcarrier level, −26 ± 1 dB.
  - §8: subcarriers at 43.75 fH and 68.25 fH. §8.1: deviation. §8.3 and
    Figure 5: pre-emphasis, 1 + jωt₁, t₁ = 75 ± 1.5 µs. §8.4 and Appendix
    B: CX.
  - §9.1.2 and Figure 6: the 240 fH pilot burst. §9.1.3: VITS. §9.1.6 and
    Figure 11: group-delay pre-distortion.
  - §9.2.2: blanking at 7.1 MHz ± 50 kHz. §9.2.3: 800 ± 20 kHz from
    blanking to white. §9.2.4 and Figure 12: pre-emphasis, t₁ = 400 ± 8 ns,
    t₂ = 100 ± 2 ns.
  - §10 and Appendix C: VBI codes and the programme status code.
  - §11: reference readout. §12: disc noise and dropouts.
- [IEC 60856 Amendment 1](../analogue-video-specifications/docs/laserdisc/IEC-60856-1986-Laservision-PAL-Amendment-1/IEC-60856-1986-Laservision-PAL-Amendment-1.md):
  §12.1.4.
- [IEC 60856 Amendment 2](../analogue-video-specifications/docs/laserdisc/IEC-60856-1986-Laservision-PAL-Amendment-2/IEC-60856-1986-Laservision-PAL-Amendment-2.md):
  - §13.1.2 and Figure 24: the EFM low-pass;
  - §13.1.3, §13.1.4 and Figure 25: the high-pass and pre-emphasis;
  - §13.1.5 and Figure 26: the level, −27 ± 1 dB;
  - §13.1.6: BLER;
  - §13.2: Fs;
  - §13.4: no analogue subcarriers;
  - §13.5: polarity and the TOC;
  - Appendix C: mode 2;
  - Figure B.3, replaced.
- [CVBS spec, PAL preset](../cvbs-file-format-specification/docs/video-standard-presets.md):
  - 709 379 samples per frame, non-orthogonal;
  - origin midway between EBU 3280-E samples 957 and 958;
  - levels 4, 256, 844 and 1019.

  Related pages: [signal states](../cvbs-file-format-specification/docs/signal-state-presets.md),
  where PAL 4fsc cannot be line-locked;
  [audio data](../cvbs-file-format-specification/docs/audio-data.md), 1920
  samples per frame; and the
  [EFM extension](../cvbs-file-format-specification/docs/extensions/efm-extension-format.md).
- Video: [ITU-R BT.1700](../analogue-video-specifications/docs/video_formats/BT-1700-E/),
  [CCIR Report 624](../analogue-video-specifications/docs/video_formats/BT-624-4-1990/) (cited by
  §9.1.1), [EBU Tech 3280-E](../analogue-video-specifications/docs/video_formats/EBU-Tech-3280-E/),
  and the [VITS](../analogue-video-specifications/docs/video_metadata/VITS/) definitions.
- EFM: IEC 60908 and ECMA-130, as for NTSC.

**Findings from the specifications that this plan relies on:**

- **The EFM filters.** The PAL Figure 24 component values, and Figure 25's
  t₁, t₂ and t₃, equal NTSC's Figures 23 and 24. E2's filters therefore
  carry over; only its event grid changes. PAL's figure numbers are NTSC's
  plus one.
- **CX.** PAL has CX (IEC 60856 §8.4, Appendix B). Amendment 2 replaces
  Figure B.3, the bilingual encoder.
- **Figure 12.** The NTSC Figure 9 transcription lacks its constants, but
  the PAL Figure 12 transcription gives them.

---

## Phase 1 — Design, decisions and stage notes

Documentation only.

### Task 1.1 — Design update

- Update the [HLD](../design/high-level-design.md):
  - §1–§3: the pipeline as standard-neutral, with PAL columns marked
    *designed*.
  - §3.4: replace the "PAL coexistence" open question with the §13.4
    rule.
  - §4: the standards module's runtime timing object.
  - §6: the PAL round trip.
  - §7: PAL open questions.
- Add this plan to [README.md](README.md).
- **Acceptance:** the HLD and this plan agree, and nothing in the HLD
  describes PAL as implemented.

### Task 1.2 — PAL timing and the modelling rate

Derive and record in the S2 note and a new "Standards" section of
[disc-model/README.md](disc-model/README.md):

- **Every PAL constant as an exact rational of fH:** fsc, 4fsc, the frame
  rate, the ½-sample origin, Fs and f_bit (172 872 bits per frame), and the
  per-frame counts in the table above.
- **The PAL modelling rate.** Redo the S2 edge-time bound with PAL's band
  (2fsc = 8.87 MHz) and its largest deviation. That deviation is the
  pre-emphasised sync-to-white step (t₁/t₂ = 4), and the pilot burst on
  sync, whose peak-to-peak is 6/7 of blanking-to-white and so reaches about
  −86 % of white. The candidate is 6 × 4fsc = 106 406 850 Hz: 4 256 274
  samples per frame, with S2 phases u_m = (m − 3)/6.
- **The exact ratios each stage needs at the chosen Fm, with an int64
  headroom check for each:**
  - Fr/Fm (1 600 000/2 128 137 at the candidate);
  - 40 MHz/Fm;
  - f_I/Fm = 109 375/17 025 096 and f_II/Fm = 56 875/5 675 032;
  - Fm/f_bit = 709 379/28 812 (E2's event grid);
  - the A3 position formula.
- **Cost.** The run's cost per PAL frame against NTSC's (AGENTS.md §5).
- **Acceptance:** each bound meets the S7 4 ps edge budget, or the note
  gives the rate that does, and each ratio is checked by a short derivation
  in the note.

### Task 1.3 — Stage notes

Add a PAL section, under the fixed headings of the video plan's Task 1.2,
to each note in [disc-model/](disc-model/README.md). Each section must
settle these points:

- **S1:**
  - the PAL preset;
  - codes 256 (blanking) and 844 (white);
  - the PAL level unit, mV (blanking 0, white 700, sync −300), while NTSC
    keeps IRE (Task 1.5);
  - the pilot burst carried as input;
  - blocks by sample count, not by line.
- **S2:** Task 1.2.
- **S3:** the Figure 11 table (0.5–4.8 MHz, including 4.43 MHz) and its
  tolerances; the tap count and design band redone for PAL's 4fsc and
  band.
- **S4:** Figure 12.
- **S5:**
  - 7.1 MHz at blanking;
  - 8 kHz per % above it (800 kHz to white);
  - sync tip at about 6.757 MHz;
  - the pilot burst's lowest frequency.
- **S6:**
  - the −26 dB analogue solve at PAL's carrier;
  - the −27 dB EFM-only solve (a_E alone, no a_A) on a PAL digital-silence
    stream's statistics;
  - why the NTSC reference statistics can or cannot be reused.
- **S7:** the bound on vanished pits with the pilot burst's swing.
- **S8:**
  - CAV at 25 rev/s;
  - CLV at 8.4–9.5 m/s;
  - the §4.12 end radius;
  - the aperture corrector's delay. The 33 ns is the patent's NTSC figure,
    so state the PAL value or declare one.
- **S9 and S11:**
  - the noise reference speed and carrier (today 10.1 m/s and 8.1 MHz);
  - the video SNR band (today SMPTE 170M's 4.2 MHz; for PAL, 5.5 MHz:
    Task 1.5);
  - the §11 values against IEC 60857's.
- **S10:**
  - the §4.19.1 PAL limits and corner frequencies;
  - §4.19.2;
  - the §11.3.2 depth of focus.
- **S12 and S13:** confirm they are standard-neutral. The `bbc_vlp830`
  profile's source is the BBC's measurement of a PAL player, so state what
  it means on each standard.
- **A1:** 1920 samples per frame; the origin; the 21-sample context
  re-justified.
- **A2:** IEC 60856 Appendix B against IEC 60857's, value by value.
- **A3:** t₁ = 75 ± 1.5 µs (the PAL Figure 5 is complete); the position
  formula at PAL Fm.
- **A4:** the PAL ratios and the §8.1 scan.
- **E1:** A_k = 294k; the gap-restart rule; the PAL origin.
- **E2:** the grid at PAL Fm; the filter equality checked value by value;
  the figure numbers.
- **Acceptance:** every PAL value is cited or derived, every unknown is an
  open item, and no note claims an implementation.

### Task 1.4 — Register and schema

- Add PAL rows to the [parameter register](disc-model/parameter-register.md).
  Every row with a standard-specific value gets a PAL value, source and
  tolerance:
  - S1: fsc, rate, origin, frame;
  - S3–S5 values;
  - A3, A4, E1;
  - S6 levels, with "not recorded with EFM";
  - S8 velocity and corrector;
  - S9 noise reference and band;
  - S10 limits.
- In [project-file-schema.md](disc-model/project-file-schema.md), record:
  - that the standard comes from the `.meta`;
  - that omitted keys take the standard's ideal value;
  - that the resolved project records `video_standard` (read-only; a
    project that sets it is an error).
- **Acceptance:** every key with a standard-dependent default or range
  lists both standards.

### Task 1.5 — Decisions with the user

Record each answer in this plan, the notes and the register. The user
answered all seven:

| # | Question | Decision |
|---|----------|----------|
| 1 | The level unit (Task 1.3, S1) | NTSC keeps IRE. PAL uses mV: blanking 0, white 700, sync −300. Codes map at 25/21 mV per code (256 → 0, 844 → 700). Each stage takes its unit and its deviation per unit (NTSC 1.7 MHz/140 IRE = 12.14 kHz/IRE, PAL 8/7 kHz/mV) as standard data |
| 2 | The PAL modelling rate (Task 1.2) | Fm = 6 × 4fsc = 106 406 850 Hz |
| 3 | The PAL video band for S2's passband and S9's SNR band | 5.5 MHz (System I). NTSC keeps 4.2 MHz |
| 4 | The aperture corrector's PAL delay | 33 ns × 8.1/7.1 = 37.65 ns, the same phase at the blanking carrier; `declared` |
| 5 | The PAL VITS the round trip measures (§9.1.3 lines 19, 20, 332 and 333), and their thresholds | All four lines. Thresholds are new, derived from the IEC 60856 tolerances and the PAL predictions, not NTSC's rescaled |
| 6 | Which PAL captures Phase 9 uses | GGV1011 (the PAL test disc, CAV, both sides) only |
| 7 | How each mastering-process page presents two standards (Task 1.7) | One page per process, with NTSC and PAL columns where the standards differ |

Four more questions came up while writing the PAL sections, and the user
answered them:

| # | Question | Decision |
|---|----------|----------|
| 8 | The PAL level threshold, which sets the S7 edge budget | ±7 mV, the equivalent of NTSC's ±1 IRE. The budget is then 2.6 ps (a tenth of the threshold, 800 Hz, at the 12.36 MHz peak carrier), which Fm = 6 × 4fsc meets with 89–96 % used. IEC 60856 Figure 7a's ±0.5 % is a tolerance on the inserted test signal, checked on the truth |
| 9 | The PAL input encodings | `CVBS_U10_4FSC` and `CVBS_S16_4FSC` only; `CVBS_U16_4FSC` and `CVBS_TPG21_4FSC` would clip the pilot burst at sync (§9.1.2) |
| 10 | Whether ld-decode's servos are switched off | Each PAL baseline is decoded twice: with the defaults, and with `--no_mtf_servo --no_chroma_dg --no_auto_chroma`. Rows those servos act on (F2k, C3a, C3p, chroma levels) are reported for both |
| 11 | The surface-noise reference on PAL | Standard-neutral: 802 pits/mm, 10.1 m/s, 30 kHz, so one key means one disc surface on both standards. A PAL run at the inner CAV radius needs about 63 dB to clear §12.2.2's 30 dB |

- **Acceptance:** each decision is answered and recorded.

### Task 1.6 — videosynth's PAL output

Confirm from the pinned videosynth that it produces each of the following,
then run each into the build tree:

- PAL 4fsc CVBS with the §9.1.2 pilot burst;
- the IEC 60856 §10 VBI codes (lead-in, picture numbers, CLV time code,
  status code with mode 2 when EFM is present);
- the §9.1.3 VITS;
- PAL WAV pairs at 1920 samples per frame;
- EFM audio and data at 294 EFM frames per frame with the PAL TOC
  (§13.5.2).

- Record each gap as an upstream request. A `flake.lock` bump needs the
  user (AGENTS.md §6).
- **Acceptance:** a table of each capability, present or missing, at the
  pinned revision. A missing one blocks the phase that needs it, which
  says so.

**Result.** At the pinned videosynth (`2241123`, 2026-11-28), every
capability is present. Each was run for 7–13 frames into
`build/pal_videosynth_check/` and measured. Levels are 10-bit codes:
blanking 256, white 844, sync 4.

| Capability | Present | Measured | Gap (upstream request) | Affects |
|---|---|---|---|---|
| PAL 4fsc CVBS and `.meta` | yes | Each file is exactly frames × 709 379 samples; `.meta` preset `PAL` | None. The pilot trough lies below code 4, so the inputs use `CVBS_S16_4FSC`, and the `.meta` sets `has_nonstandard_values = 1`, which S1 must accept | Phase 3 |
| §9.1.2 pilot burst (`laserdisc.pilot_burst: true`) | partial | Triangle at 3.75 MHz, 599.9 mV p-p, centred on −300 mV (−600 to 0 mV), on every sync, broad and equalising pulse (Figure 6a shape) | It starts about 0.25 µs after the sync edge's mid-point, so t₁ ≈ 3.85 µs and t_e ≈ 1.86 µs, against Figure 6's p = 0.5 ± 0.1 µs, t₁ = 4.1 ± 0.1 µs and t_e = 2.1 ± 0.1 µs | Truth conformance only; Phase 7 if a check covers pilot timing |
| §10 VBI codes | yes | Biphase decoded independently: lead-in, lead-out, CAV picture numbers, chapter, users code, CLV time code and CLV picture number, and status `8BA027` (mode 2) | (a) Mode 2 is not set automatically: `programme_status` is given by the project, so PAL EFM projects set `0x8BA027` (CX off) or `0x8DC027` (CX on). (b) A trailing 1 bit ends in an unshaped step that overshoots to code 880 (+43 mV above white), against Figure 14's 225 ± 25 ns edge | Phase 5 projects; the overshoot is noted in S5's peak-deviation check |
| §9.1.3 VITS, lines 19, 20, 332, 333 | partial | `vits17` on 19 (bar 700 mV, staircase, 2T, 20T); `itu-multiburst` on 20; `itu-composite` on 332 (4.434 MHz at about 270 mV p-p); `itu-combination` on 333. Lines 22 and 335 blank | (a) Line 20's packets are at 0.5, 1.0, 2.0, 4.0, 4.8 and 5.8 MHz, against Figure 8's 0.5, 1.3, 2.3, 4.2, 4.8 and 5.8 MHz ± 2 %. (b) videosynth's docs seed `uk-national`/`vits20` as the PAL LaserDisc set; Figures 7–10 are the signals above | Phase 7: until (a) is fixed, line 20 is measured at videosynth's frequencies and recorded as a departure from Figure 8 |
| PAL WAV pairs | yes | 48 kHz, 24-bit stereo, 1920.0 samples per frame | None | — |
| EFM audio and data | yes | 294 × 588 channel bits per frame exactly; subcode Q CRC-good, ADR 4; TOC A0 PFRAME 22 (§13.5.2) | (a) PFRAME 23 (digital bilingual) cannot be produced. (b) videosynth enforces EFM-or-analogue only for `efm_data`, so ld-creator's validator is the only check of §13.4 for `efm_audio` | Phase 5 |

No gap blocks a phase. The gaps were raised upstream as
[decode-orc/videosynth#38](https://github.com/decode-orc/videosynth/issues/38)
and fixed in videosynth `657aff5`. That revision, built outside the lock and
run on the same projects, measures:

| Gap | At `657aff5` |
|---|---|
| Pilot timing | p = 0.50–0.54 µs, t₁ = 4.11–4.13 µs, t_e = 2.09–2.11 µs |
| Biphase trailing edge | Shaped like the other transitions; peak code 844 (white), none above |
| Line 20 | New type `laserdisc-multiburst`: packets at 0.483 (window-limited), 1.300, 2.300, 4.200, 4.800 and 5.800 MHz, 419 mV p-p; bars 560 and 140 mV, pedestal 350 mV |
| PAL LaserDisc VITS set | videosynth's docs seed `vits17`, `laserdisc-multiburst`, `itu-composite`, `itu-combination` on 19, 20, 332, 333 |
| Status code with EFM | Warning on PAL when `efm_audio` or `efm_data` is set and a `programme_status` code's mode is not 2 |
| PFRAME 23 | `laserdisc.efm_audio.sound: bilingual` gives TOC A0 PFRAME 23 (decoded) |

`flake.lock` pins `5d5e5a6`, which keeps these fixes, so the gaps in the first table are closed. The PAL projects (Task 7.1) use
`laserdisc-multiburst` on line 20.

### Task 1.7 — Metrics and documentation design

- Write `pal-round-trip-metrics.md`, mirroring
  [ntsc-round-trip-metrics.md](ntsc-round-trip-metrics.md):
  - alignment for a non-orthogonal frame;
  - the PAL measurements and thresholds (Task 1.5);
  - the predictions, with results empty.
- Settle the published layout:
  - **Mastering-process pages:** one page per process, as now (AGENTS.md
    §9.2.1). Where the standards differ, a PAL and NTSC column in the
    tables and both values in the equations' symbol tables. Figures that
    differ are drawn for both by `scripts/doc_diagrams.py`.
  - **Reference pages:** `project-file.md` gives each key's default and
    range per standard.
- **Acceptance:** the metrics document exists, and the layout is recorded
  in this task.

---

## Phase 2 — A standard-neutral core

NTSC only. This is a refactor: no user-visible change, and NTSC output is
byte-identical.

### Task 2.1 — NTSC hashes

- Before any change, record SHA-256 of the RF, every tap and the resolved
  project for every committed NTSC project:
  - `tests/functional/projects/`;
  - `scripts/projects/`;
  - `docs-tech/user/disc-model/examples/`.
- Record them in the build tree, with a script that checks them.
- **Acceptance:** the script passes on the unchanged tree. Later tasks run
  it as their NTSC acceptance check.

### Task 2.2 — Standard timing object

- In `include/ld_creator/standards/`, add a runtime `VideoStandard` and a
  `StandardTiming` value built from exact rationals:
  - fH, fsc, 4fsc;
  - origin;
  - samples per frame;
  - frame rate;
  - Fm and its ratios;
  - audio samples per frame (as a sequence);
  - EFM bits per frame;
  - subcarrier ratios;
  - level codes.
- Add the IEC values per standard: an `iec_60856.h` beside `iec_60857.h`,
  and one accessor by standard.
- The NTSC instance is built from today's constants and checked equal to
  them.
- **Acceptance:** unit tests for every field of the NTSC instance, against
  today's constants, and for the PAL instance, against Task 1.2's values.
  int64 headroom is asserted for the largest run the validator allows.

### Task 2.3 — Detect the standard

- `CheckNtscCompositeInput` becomes a composite-input check that returns
  the standard and the encoding. `run_setup` carries the standard in
  `PreparedRun`.
- PAL is still rejected, now after detection, with a message that PAL is
  not yet supported.
- **Acceptance:** unit tests for detection and the rejection; the NTSC
  hashes match.

### Task 2.4 — Thread the timing through the stages

- Replace `kModellingRateHz`, `kModellingSamplesPerFrame` and the `ntsc::`
  uses with values from `StandardTiming`, passed by constructor in:
  - S2–S8 and S10;
  - A1–A4, E1 and E2;
  - the carrier diagnostic;
  - `disc_run`, `carrier_diagnostic_run` and `audio_chain`;
  - `EndRadiusMm`.
- S2's phases, A3's positions, A4's ratios and E2's grid are derived from
  the rationals when the stage is built, replacing the `static_assert`ed
  literals with run-time checks.
- **Acceptance:** the NTSC hashes match; every existing test passes; NTSC
  run time is within 5 % of before (AGENTS.md §5).

### Task 2.5 — Sample-based S1 blocks

- Drop the whole-line contract of `ICvbsInput`. S1 reads blocks of a
  sample count within a frame. `kLinesPerBlock` becomes a sample count.
- **Acceptance:** the NTSC hashes match; S1 is unit tested at block sizes
  that split lines and frames.

### Task 2.6 — Standard-dependent defaults and validation

- Fill the project's omitted keys and check its ranges once the standard
  is known. The validator takes the standard and cites "IEC 60856" or
  "IEC 60857" in each message.
- `--validate` reads the `.meta` before validating stage values.
- The resolved project writes `video_standard`.
- The standard-dependent defaults include
  `playback_mechanics.time_base_error_hz` (NTSC 30 Hz, PAL 25 Hz) and
  `disc_cutter.aperture_corrector_delay_ns` (NTSC 33 ns, PAL 37.65 ns),
  with every other key listed in
  [project-file-schema.md](disc-model/project-file-schema.md).
- **Acceptance:**
  - unit tests of each standard-dependent key's default and range;
  - the NTSC hashes match, except for the resolved project's new
    `video_standard` line, which is shown to be the only difference;
  - the troubleshooting page has every new or changed message.

### Phase 2 result

Done 2026-12-04, on top of `c1304fe`. The NTSC output is unchanged: every
hash matches, and run time is within 0.5 %.

**NTSC hashes (Tasks 2.1, 2.3–2.6).** `scripts/regression_hashes.py` runs each
committed NTSC project twice:

- as committed: the RF and the resolved project;
- as a 2-frame run with every stage the validator accepts tapped: each
  tap and its resolved project.

Each run's input comes from the videosynth project that writes it. The
record is `build/ntsc_hashes/hashes.json`, written with the `c1304fe`
binary.

| Check | Result |
|---|---|
| `check --ignore-video-standard`, all 34 projects | 34 of 34 match, 994 files (RF, taps, resolved projects); 3 h 16 m |
| `check` without the flag, `ntsc_bars_disc` | The only difference is the added `video_standard: "NTSC"` line in each resolved project |
| Unit tests | 482 of 482 pass |
| Functional tests | 33 of 33 pass |

**Run time (Task 2.4).** User CPU seconds, alternating the `c1304fe` and
Phase 2 binaries on the same input:

| Run | `c1304fe` | Phase 2 | Change |
|---|---|---|---|
| `ntsc_audio_efm_round_trip`, 30 frames, 1 thread (2 runs each) | 92.32 | 92.74 | +0.46 % |
| `ntsc_audio_efm_round_trip`, 4 frames, 1 thread (6 runs each) | 13.47 | 13.53 | +0.4 % |
| `ntsc_round_trip_cav_inner`, whole run, 8 threads (2 runs each) | 261.1 | 263.1 | +0.8 % |
| `ntsc_audio_efm_round_trip`, whole run, 8 threads (2 runs each) | 1169.7 | 1231.6 | +5.3 % |

The single-threaded runs are the measure:

- Each binary varies by under 1 % between them.
- The 8-thread runs of the same binary differ by up to 3 %.
- A profile of both binaries, from 60 s into the 8-thread audio and EFM
  run for 120 s, shows the same functions in the same proportions.
- The stages whose per-sample code changed (A3's position and A4's
  render) take about 0.3 % of the samples in each binary.

Wall-clock times on this laptop are unusable: macOS idle sleep paused
two runs, by 8 and 25 minutes.

**Departures from the task list.**

- **S2 at an input sample.** S2's sinc returned NaN at x = 0. NTSC's
  phases never fall there; PAL's phase 3 does. It now returns 1, and the
  NTSC output is unchanged.
- **A3's integers.** A3 reduces the stored origin to lowest terms, 19/30
  in place of 57/90. NTSC's position is now 22·(5n − 19) + 8008·F·39 375
  over 196 875, in place of 22·(15n − 57) + … over 590 625. The ratio is
  unchanged, and so are the hashes.
- **Where `video_standard` is written.** It is in the resolved project's
  `resolved:` block, beside the other output-only values:
  - a top-level `video_standard` key is an error;
  - a rerun whose `resolved.video_standard` differs from the input's
    standard is an input error.
- **Checks deferred to later phases.** These are model-based rather than
  table-based: §12.2.2's SNR prediction on PAL's carrier and band, the
  corrector's speeds, and §13.4's no-analogue-with-EFM rule. They land
  with Tasks 3.3, 3.4 and 5.1
  ([project-file-schema.md](disc-model/project-file-schema.md)). Until
  then PAL is refused after detection, so none can be reached.
- **Test constants.** `include/ld_creator/standards/ntsc_timing.h` is
  gone: no stage uses a fixed NTSC constant. The tests' NTSC constants
  moved to `tests/support/ntsc_constants.h`.
- **macOS build.** Two fixes were needed to build `c1304fe` on macOS:
  - `phase_pit_renderer.cpp` gained an explicit int64 cast for
    clang-tidy; the value is unchanged.
  - `test_carrier_bessel_null.cpp` uses a local Bessel series, as macOS
    libc++ has no `std::cyl_bessel_j`.

  The baseline binary has the first fix.

---

## Phase 3 — PAL video on the ideal disc (S1–S14)

### Task 3.1 — PAL input (S1, S2)

- Accept the PAL preset in `CVBS_U10_4FSC` and `CVBS_S16_4FSC`, and reject
  `CVBS_U16_4FSC` and `CVBS_TPG21_4FSC`, which clip the pilot burst at
  sync (Task 1.5): codes 256/844, the 709 379-sample frame, the ½-sample
  origin, and the pilot burst carried below sync.
- S2 at PAL Fm.
- **Acceptance:** unit tests:
  - levels;
  - frame size;
  - origin;
  - a frame-spanning block;
  - S2's gain within 0.01 dB and delay within 0.1 ns at 0.5, 4.43 and
    5.5 MHz;
  - the rejected encodings' error.

### Task 3.2 — Video stages (S3–S5)

- The Figure 11 table and tolerances, Figure 12, 7.1 MHz and 800 kHz as
  PAL defaults, each validated against its IEC 60856 tolerance.
- **Acceptance:** unit tests:
  - S3 against Figure 11 within its tolerance;
  - S4 against Figure 12;
  - S5 at sync tip, blanking, white and the pilot burst's trough.

### Task 3.3 — Mastering and mechanics (S7–S10)

- S8: CAV at 25 rev/s, CLV at 8.4–9.5 m/s, the PAL end radius and the PAL
  corrector delay.
- S10: the §4.19.1 and §4.19.2 checks and the PAL corner frequencies.
- S7: the vanished-pit count with the pilot burst.
- **Acceptance:** unit tests:
  - spiral radius and turns;
  - neighbour arc length at 25 rev/s;
  - each §4.19.1 limit at both radii;
  - validator cases at each PAL tolerance edge.

### Task 3.4 — Readout, noise and the front end (S9, S11, S12)

- The video SNR band for PAL (5.5 MHz). The noise reference stays
  standard-neutral (802 pits/mm, 10.1 m/s, 30 kHz; Task 1.5), so one key
  means one disc surface on both standards.
- Confirm S11's phase-pit, crosstalk, focus, tilt and surface noise, and
  S12's profiles, at PAL's carrier and speeds.
- **Acceptance:** unit tests that a key gives the same noise density on
  both standards, and of the PAL video SNR against the S9 table; the
  readout-invariant tests run on both standards.

### Task 3.5 — PAL runs and functional tests

- Enable PAL for video-only projects: the carrier diagnostic and the disc
  run.
- Add these committed projects:
  - `pal_bars_videosynth.yaml` and `pal_bars_disc.yaml`;
  - a PAL carrier-diagnostic project;
  - `docs-tech/user/disc-model/examples/ideal-pal-cav.yaml`.

  Extend the functional tests (`test_disc_output.cpp`,
  `test_carrier_diagnostic_output.cpp`, `test_example_projects.cpp`) to
  run them.
- **Acceptance:**
  - the PAL RF is deterministic at 1, 2 and 8 threads;
  - its sample count is 3 200 000 · N / 2 at 40 MHz;
  - the NTSC hashes match.

### Task 3.6 — User documentation: PAL video

- **Reference:**
  - `reference/input-files.md`: the PAL preset, frame size, levels and
    origin.
  - `reference/project-file.md`: PAL defaults and ranges for S3–S5 and
    S8–S11.
  - `reference/rf-output.md`: the PAL video column, no longer "planned".
  - `reference/diagnostic-taps.md`: the time origin per standard.
- **Mastering process:**
  - pages to update: `programme-input.md`, `rate-conversion.md`,
    `group-delay-predistortion.md`, `pre-emphasis.md`, `fm-modulation.md`,
    `recording-limiter.md`, `disc-cutting.md`, `replication.md`,
    `playback-mechanics.md`, `optical-readout.md`, `player-front-end.md`;
  - each gets PAL values, equations, symbols and settings;
  - the figures that differ are redrawn by `doc_diagrams.py`: group delay,
    pre-emphasis, FM, the spiral;
  - `mastering-flow.md`: PAL video implemented.
- **User manual:**
  - `user-manual/overview.md` and `user-manual/disc-model.md`: PAL video
    implemented, audio and EFM not yet.
  - `user-manual/cli.md`: the accepted inputs.
  - `user-manual/carrier-diagnostic.md`: a PAL example.
- **Getting started:** `index.md` and `getting-started/quick-start.md`, a
  PAL example.
- **Troubleshooting:** `misc/troubleshooting.md`, the PAL messages; the
  "only NTSC" message becomes "PAL audio and EFM not yet supported".
- **Acceptance:**
  - `mkdocs build --strict` passes;
  - `doc_diagrams.py --check` passes;
  - each touched page is read against the code (AGENTS.md §9.2.1).

### Phase 3 result

Done 2026-12-05, on top of `71505ef`. PAL video runs end to end on the
ideal disc and on the carrier diagnostic; PAL analogue audio and EFM are
refused until Phases 4 and 5.

| Check | Result |
|---|---|
| NTSC hashes, all 34 projects (`record` with the `71505ef` binary and with the Phase 3 binary, compared) | 34 of 34 match, 994 files (RF, taps, resolved projects); both records run side by side with `--jobs 10` in 53 min |
| Unit tests | 538 of 538 pass |
| Functional tests | 41 of 41 pass |
| PAL RF, 3 frames of bars (`pal_bars_disc.yaml`) | 4 800 000 samples; byte-identical at 1, 2, 4 and 8 threads and from the resolved project |
| ld-decode on a 12-frame PAL run (`--pal`, defaults) | Locks, sequence continuous, burst residual ≤ 0.16°; blanking 256 and white 844 in its U10 output |
| `doc_diagrams.py --check`, `mkdocs build --strict` | Pass |

**Measured against the stage notes.**

- S3: the realised delays match the predicted ones (−9.4, −34.7, −86.1,
  −136.4, −198.4 ns; −67.3 ns at the pilot), each within 0.15 ns.
- S4: +11.37, +11.55 and +11.71 dB at 3.75 MHz, fsc and 5.5 MHz; the
  note's +11.72 dB at 5.5 MHz was a rounding slip (11.7146) and is
  corrected.
- S7: the pilot-burst case (6.71 ± 1.32 MHz at 3.75 MHz, both PAL
  subcarriers at 0.55) cuts 9 519 edges, none outside 2.6 ps; 145 pits and
  140 lands vanish inside their bound; worst error 0.11 ps; worst ratio to
  the bound past the peak 0.97.
- S9: the predicted PAL SNR matches the note's table within 0.05 dB, 7.8 dB
  below NTSC at the same key; one key renders the same noise on both
  standards.
- S12: `bbc_vlp830` reads 7.1 MHz at |P| (−0.19 dB) within 10⁻⁶.

**Departures from the task list.**

- **S3's flat band.** The fit's weight is 1 up to the larger of the last
  table point and a per-standard flat band (0 on NTSC, the 5.5 MHz video
  band on PAL), set by `GroupDelayDesignFor`; NTSC's weights are unchanged.
- **The SNR prediction takes the timing.** `PredictedVideoSnrDb` takes the
  run's `StandardTiming` for its video band (`video_band_hz`, new) and the
  standard's deviation span for the signal.
- **Input refusals.** PAL is refused in `CVBS_U16_4FSC` and
  `CVBS_TPG21_4FSC` (they clip the §9.1.2 pilot), and a PAL run that names
  `input.audio_pair` or `input.efm_path` is refused, until Phases 4 and 5.
- **The NTSC hash check skips PAL.** A videosynth project whose preset is PAL,
  and every ld-creator project that reads its output or a `pal_*` input,
  is not an NTSC project and is left out; the script still finds the same
  34 NTSC projects. It also gained `--jobs N`: each `ld-creator` run keeps
  only one or two cores busy, so N projects run at once, each with its own
  log. Two records side by side with `--jobs 10` took 53 min, against
  about 3 h for one record serially. They oversubscribed the 32 cores
  (load 74): the end-to-end projects use about 5 cores each, which starved
  the single-threaded `ntsc_round_trip_cav_inner_corrector` (20 min alone,
  about 50 min here). Fewer jobs, or starting that project first, would
  shorten it further.
- **Functional-test directories.** The disc-output and carrier-diagnostic
  tests write to a directory per test suite and test, as the PAL suites
  reuse the NTSC test names.
- **Open, for Phases 4 and 5.** The S7 note's PAL 5.39 MHz total (5.2 ps)
  includes the EFM slice term, which PAL video runs cannot have; the slice
  analysis is re-checked when PAL subcarriers and EFM land. Validator
  messages print unrounded doubles (for example `k = 0.5097865827062235`),
  on both standards.

---

## Phase 4 — PAL analogue audio (A1–A4, S6)

### Task 4.1 — Audio input (A1)

- 1920 samples per frame, the PAL origin, and the WAV sample-count check.
- **Acceptance:** unit tests of sample times at frames 0, 1 and F, and a
  short WAV rejected.

### Task 4.2 — Pre-emphasis and subcarriers (A3, A4)

- A3's position formula, and A4's exact phases at 43.75 fH and 68.25 fH
  at PAL Fm.
- The §8.1 scan with PAL's frame mapping.
- **Acceptance:** unit tests:
  - subcarrier frequency exact to the rational;
  - the phase after 10⁷ samples matches the closed form exactly;
  - a ±150 kHz overrun rejected;
  - int64 headroom at the longest run.

### Task 4.3 — CX (A2)

- Apply Task 1.3's comparison: shared values reused, any differing value
  given by standard.
- **Acceptance:** the A2 unit tests pass on both standards' constants.

### Task 4.4 — Combiner and wiring (S6)

- The −26 dB a_A at PAL's carrier, solved by run setup. Enable PAL with
  `input.audio_pair`.
- Add `pal_audio_disc.yaml` and its videosynth project, and extend
  `test_audio_disc_output.cpp` and `test_audio_efm_inputs.cpp`.
- **Acceptance:**
  - a_A checked against a numerical pit-train spectrum to 10⁻⁴ dB;
  - the PAL audio RF is deterministic;
  - the NTSC hashes match.

### Task 4.5 — User documentation: PAL analogue audio

- **Mastering process:** `audio-input.md`, `cx-compression.md`,
  `audio-pre-emphasis.md`, `audio-fm-modulation.md` and
  `signal-combination.md`, with PAL frequencies, equations and settings.
  The subcarrier and CX figures are redrawn where they differ.
- **Reference:** `reference/input-files.md` (1920 samples per frame),
  `reference/rf-output.md` and `reference/project-file.md`.
- **User manual:** `user-manual/overview.md`.
- **Acceptance:** the same as Task 3.6.

### Phase 4 result

Done 2026-12-05, on top of `7a4e1b5`. PAL analogue audio runs end to end:
`input.audio_pair` on a PAL input records the subcarriers at −26 dB, with
CX when asked. PAL EFM is still refused until Phase 5.

The audio stages needed no new code: Phase 2 had already built A1, A3, A4
and run setup from the run's `StandardTiming`. Phase 4 lifted the input
refusal, limited one validator rule to NTSC, pinned A2's constants to both
standards, and added the tests, projects and documents.

| Check | Result |
|---|---|
| NTSC hashes, all 34 projects (the Phase 4 binary checked against the `71505ef` record) | 34 of 34 match, 994 files (RF, taps, resolved projects); one check with `--jobs 6` in about 40 min |
| Unit tests | 558 of 558 pass (20 new) |
| Functional tests | 48 of 48 pass (7 new) |
| PAL audio RF, 2 frames (`pal_audio_disc.yaml`) | 3 200 000 samples per frame; byte-identical at 1, 3, 4 and 7 threads and from the resolved project; differs from the video-only run |
| `doc_diagrams.py --check`, `mkdocs build --strict` | Pass (28 figures) |

**Measured against the stage notes.**

- A1: 1920 samples per frame; t_m against (1/2)/4fsc + (m − 1920F)/48 kHz
  to 10⁻¹⁵ s at F = 0, 1 and 90 000. videosynth's PAL WAV (5760 samples, 3
  frames) validates against its video. A WAV one sample short names
  frame 2.
- A2: a unit test reads one WAV through A1 on both standards' constants;
  A2 gives the same output, sample for sample, where both runs emit.
- A3: u_n equals 320·(n − 3 + 4 256 274·F)/709 379 exactly, checked in
  128-bit integers up to the last sample of a 4809 s side from frame
  120 225. At n = 3 the position is 1920F with fraction 0.
- A4:
  - f/Fm is 109 375/17 025 096 and 56 875/5 675 032, and the subcarriers
    are 683 593.75 Hz and 1 066 406.25 Hz exactly;
  - with silence, the phase equals the closed form exactly at every
    997th sample up to n = 10⁷;
  - the response holds at PAL Fm within 0.01 dB and 0.1°, 20 Hz–20 kHz;
  - an overrun of the §8.1 limit is refused, citing IEC 60856;
  - the scan names frame 3 for a tone starting 95 samples into frame 3,
    and frame 2 for one starting 200 samples before frame 3.
- S6: on the pit pattern A4, S6 and S7 cut (silent audio, 7.1 MHz
  carrier, 20 lines), both subcarriers read −26.000000 dB and
  2f_I − f_II reads −84.04 dB. NTSC reads −26.00001 and −26.00002 dB in
  the same test. Run setup solves a_A = 0.099367 on PAL.
- S7: computed at PAL's a_A, the subcarrier interpolation bound is
  δs ≤ 4.8 × 10⁻⁹, giving at most 0.0002 ps at 5.39 MHz. This settles the
  subcarrier half of the S7 note's open item 2. The note's 4.4 × 10⁻⁹,
  scaled from NTSC, is corrected.

**Departures from the task list.**

- **The pit-pattern check is a unit test.** Task 4.4's "a_A against a
  numerical pit-train spectrum to 10⁻⁴ dB" runs on the model's own A4,
  S6 and S7 with silent audio and an unmodulated carrier
  (`CutPitPatternLevelTest`, both standards). The functional disc's tone
  and video FM spread the lines, so a 10⁻⁴ dB reading is not possible
  there. The functional tests check that the run is deterministic and that
  the taps fall on the PAL grids.
- **The EFM polarity rule is NTSC only.** The validator applied IEC 60857
  Amendment 2 §13.5 (negative polarity with EFM is out of tolerance) on
  both standards. IEC 60856 has no counterpart, so the rule now runs only
  on NTSC. No accepted PAL project changes: a PAL project with EFM is
  refused before validation.
- **A2's constants.** A2 keeps IEC 60857's names.
  `audio_compressor.cpp` checks at compile time that each IEC 60856 CX
  value equals them, and a unit test checks the same at run time.
- **The PAL fixture has audio only.** `pal_audio_videosynth.yaml` makes 3
  frames of bars with the pilot burst and a tone, with no EFM, since a PAL
  disc never carries both. `test_audio_efm_inputs.cpp` gains a PAL suite
  for the audio checks and for the PAL EFM refusal.
- **Figures.** `low-band-pal.svg` is new: the PAL subcarriers at their
  levels, computed from the S6 closed form. The CX static curve and the
  audio pre-emphasis curve are the same on PAL, so they are not redrawn.
- **The A4 headroom test** checks a·n and the position numerator at the
  last sample of a 4809 s side in 128-bit integers. Rendering 4809 s in
  a unit test would take far too long.

---

## Phase 5 — PAL EFM, exclusive of analogue audio (E1, E2, S6)

### Task 5.1 — The exclusivity rule

- The validator rejects a PAL project with both `input.audio_pair` and
  `input.efm_path`, citing Amendment 2 §13.4, whatever
  `allow_out_of_tolerance` holds.
- **Acceptance:**
  - unit tests: rejected with and without `allow_out_of_tolerance`;
  - NTSC with both is still accepted;
  - `misc/troubleshooting.md` has the message.

### Task 5.2 — EFM input (E1)

- A_k = 294k, 172 872 bits per frame, the PAL origin, and the restart
  after a gap.
- **Acceptance:** unit tests of run placement across frames and after a
  gap; the frame-sum check against the PAL span.

### Task 5.3 — EFM shaper (E2)

- The event grid at PAL Fm. The filters are unchanged.
- **Acceptance:**
  - unit tests: the modal propagation is exact on the PAL grid;
  - the response matches the NTSC response, because the filters are
    equal;
  - int64 headroom.

### Task 5.4 — EFM-only combiner (S6)

- Solve a_E alone for −27 dB on the statistics of a PAL digital-silence
  stream from videosynth (Task 1.3).
- Enable PAL with `input.efm_path`.
- **Acceptance:** on the cut pit pattern, the EFM reads −27 ± 0.02 dB in
  Figure 26's bandwidth, and no subcarrier appears.

### Task 5.5 — Functional tests

- Add PAL counterparts of the NTSC EFM projects: `pal_efm_disc`,
  `pal_efm_data_gap`, `pal_efm_digital_silence` and the inputs project.
- Extend `test_efm_disc_output.cpp` and `test_audio_efm_inputs.cpp`.
- **Acceptance:** the tests pass and the NTSC hashes match.

### Task 5.6 — User documentation: PAL EFM

- **Mastering process:** `efm-input.md`, `efm-signal-shaping.md` and
  `signal-combination.md`, with PAL timing, figure numbers and the
  EFM-only level.
- **Reference:** `reference/rf-output.md` corrects the "audio subcarrier
  level with EFM" row for PAL: not recorded. `reference/project-file.md`
  and `reference/input-files.md` are updated.
- **User manual:** `user-manual/overview.md` states the rule in a
  `!!! note`.
- **Acceptance:** the same as Task 3.6.

### Phase 5 result

Done 2026-12-05, on top of `c95b31d`. PAL EFM runs end to end:
`input.efm_path` on a PAL input records the EFM alone at −27 dB, and a PAL
project that also names `input.audio_pair` is refused at validation, citing
IEC 60856 Amendment 2 §13.4.

As in Phase 4, E1 and E2 needed no new code: Phase 2 had already built
them from the run's `StandardTiming`. Phase 5 lifted the input refusal,
added the exclusivity rule to the validator, gave S6 a reference per
standard (`ReferenceEfmStatisticsFor`) with PAL's committed from its own
digital-silence stream, pinned E2's constants to both standards, and added
the tests, projects, figure and documents.

| Check | Result |
|---|---|
| NTSC hashes, all 34 projects (the Phase 5 binary against the `71505ef` record) | 34 of 34 match, 994 files (RF, taps, resolved projects); one check with `--jobs 6` |
| Unit tests | 571 of 571 pass (13 new) |
| Functional tests | 59 of 59 pass (11 new) |
| PAL EFM RF, 2 frames (`pal_efm_disc.yaml`) | 3 200 000 samples per frame; byte-identical at 1 and 7 threads and from the resolved project (3 threads), and in the carrier diagnostic at 1 and 6; differs from the video-only run |
| `doc_diagrams.py --check`, `mkdocs build --strict` | Pass (29 figures); 19 published pages updated, and `misc/troubleshooting.md` gives the new message |

**Measured against the stage notes.**

- E1: A_k = 294k and 588·A_k = 172 872k up to 10⁶ frames; bit 0 at
  (1/2)/4fsc, and bit 172 872·F on a run from frame F at the same
  instant exactly. The pinned videosynth's PAL streams pass every check:
  digital silence (60 frames, 2 040 319 t-values), EFM audio (7 frames,
  238 294) and EFM data with a gap at frames 6–8 (15 frames, 436 901),
  the last from frames 5, 7 and 9 and recorded from frames 5 and 8. A
  stream on the NTSC spans fails at frame 0.
- E2: the IEC 60856 values give the NTSC H_E bit for bit. On the PAL grid
  a step at bit 0 lands at the end of interval 2 and follows its closed
  form to 10⁻¹²; T3/T11 and a random 40-run pattern match their Fourier
  series to 10⁻¹⁰ and 5 × 10⁻⁸; the output does not depend on the block
  split; the same runs at frame 10⁶ − 1 give the same output, bit for bit,
  as at frame 0.
- S6:
  - the PAL reference reproduces the Phase 1 design values exactly:
    P_RBW = 1.062501 × 10⁻³ at 446 kHz, the last bin 0.283984;
  - a_E alone = 1.835808, and the closed form gives −27 dB back to
    10⁻⁹ dB; NTSC's a_E on the PAL reference would read −26.958 dB;
  - on the cut pit pattern of the whole PAL reference stream (E1, E2, S6
    and S7, the 7.1 MHz carrier unmodulated), the EFM reads
    **−27.0147 dB** at 446 kHz in Figure 26's analyser (acceptance
    ±0.02 dB; NTSC −27.0157 dB in the same test), and the subcarrier
    frequencies read −81.51 dB and −114.75 dB: no line;
  - on `pal_efm_disc.yaml` the S6 tap equals −1.835808·e from the E2 tap
    to 10⁻⁶ and peaks below 0.67 (the note's 0.66 bound on silence).
- The exclusivity rule: one error, with and without
  `allow_out_of_tolerance` listing either level key or both, in the
  validator, run setup and the CLI. NTSC with both inputs is still
  accepted at −30 and −27 dB.

**Departures from the task list.**

- **E1's span test.** Task 5.2 asked for the spans "for k = 0 … 200";
  PAL has no sequence, so the test samples k up to 10⁶ instead, where the
  int64 headroom matters.
- **The inputs project.** NTSC's `ntsc_audio_efm_inputs.yaml` has analogue
  audio and EFM; a PAL disc cannot. Its PAL counterpart is
  `pal_efm_inputs.yaml` with `pal_efm_audio_videosynth.yaml` (EFM audio
  only). The fixture's 48 kHz WAV is used to show the refusal of both
  inputs from the CLI. The gap fixture is `pal_efm_data_gap_videosynth.yaml`
  with `pal_efm_data_gap_inputs.yaml`.
- **The PAL fixtures have no pilot burst** and use `CVBS_U10_4FSC`: the
  burst belongs to the analogue audio (IEC 60856 §9.1.2), which a PAL EFM
  disc does not carry. The Phase 1 measurement used the same video.
- **E2's and S6's constants.** As A2 in Phase 4, the shaper and the
  project defaults keep IEC 60857's names; `efm_signal_shaper.cpp` checks
  at compile time that each IEC 60856 EFM value equals them, and a unit
  test checks that the PAL response is the NTSC one.
- **The S6 interface.** `LevelsWithEfmDb` and `RecordingAmplitudesFor`
  take the reference statistics; the NTSC constants
  (`kReferenceEfmBandPower`, `ReferenceEfmMagnitudes`) became the NTSC
  entry of `ReferenceEfmStatisticsFor`, with the same values, so the NTSC
  solve is unchanged. The NTSC unit test now also pins the register's
  0.059260, 1.836891 and 1.843791.
- **Figures.** `low-band-pal-efm.svg` is new: the EFM filters below the
  PAL video carrier, with the subcarrier positions marked as not recorded.
  The EFM low-pass and shaping figures are the same on PAL, so they are
  not redrawn.
- **The programme status code** (§13.4, mode 2) stays unchecked, as the
  S6 note's open item says: it is in the VBI, which ld-creator does not
  decode.

---

## Phase 6 — Independent verification

The scripts take the standard from the CVBS `.meta`, or from a
`--standard` option, and share no code with ld-creator (TESTING.md).

### Task 6.1 — Analysis tools

- Parameterise `scripts/rf_analysis.py` by standard:
  - carrier band;
  - frame and line period;
  - the CAV spiral;
  - the video band;
  - the HFMI reference.
- Add PAL cases to `scripts/test_rf_analysis.py`.
- **Acceptance:** the script tests pass on both standards.

### Task 6.2 — Stage-by-stage checks

- Give `scripts/verify_stages.py` PAL projects in `scripts/projects/`
  (patterns and VITS), and checks written from IEC 60856:
  - S3 against Figure 11;
  - S4 against Figure 12;
  - S5 at sync tip, blanking, white and the pilot burst;
  - S7 and S8 at 25 rev/s;
  - S11 against radius;
  - each disc impairment, noise and crosstalk check.
- **Acceptance:** every check passes, and the results are recorded in the
  stage notes' PAL sections.

### Task 6.3 — Reference demodulator

- Extend `scripts/reference_demod.py` with a PAL path written from
  IEC 60856 alone: 7.1 MHz and 800 kHz, Figure 12's de-emphasis, and the
  subcarriers at 0.68 and 1.07 MHz.
- **Acceptance:** the ideal PAL disc decodes to the truth within the
  metrics document's thresholds.

### Task 6.4 — Audio and EFM checks

- Parameterise `scripts/audio_efm_checks.py`, `audio_efm_derivations.py`,
  `audio_efm_test_media.py` and `audio_efm_levels.py` by standard: 1920
  and 294 per frame, the PAL subcarriers, PAL's sync-to-white band and
  noise lines.
- **Acceptance:** the analogue level reads −26 dB and the EFM −27 dB on
  the PAL discs, independently of ld-creator.

### Task 6.5 — Occupancy and figures

- Add a PAL section to [rf-occupancy.md](disc-model/rf-occupancy.md),
  covering the instantaneous-frequency range, occupied bandwidth and
  residual above the capture Nyquist frequency.
- `scripts/doc_diagrams.py --check` covers every PAL figure.
- **Acceptance:** the measured occupancy is recorded, and the figure check
  passes.

### Phase 6 result

Done 2026-12-05, on top of `965b43b`. Phase 6 changed only `scripts/` and
documents, so the ld-creator binary, and with it every NTSC output, is
unchanged.
`scripts/verify_stages.py --standard pal` passes all 28 of its checks, and
the NTSC run passes all 33.

| Check | Result |
|---|---|
| Script self-tests | 138 of 138 pass, with the new PAL cases in `test_rf_analysis.py`, `test_reference_demod.py` and `test_efm_measure.py` |
| `verify_stages.py --standard pal` (full) | 28 of 28 pass. 26 came from the full run; the audio and EFM checks were then rerun with the sweep and multitone added (10 of 10) |
| `verify_stages.py` (NTSC, full) | 33 of 33 pass. The stage checks are line for line those of the last recorded run (ld-creator `2c2beb3`, videosynth `2241123`). The audio rows move in the fourth decimal because of the videosynth bump to `657aff5` |
| NTSC outputs of the changed scripts | `audio_efm_levels.py` on the NTSC audio programme and `audio_efm_test_media.py` are byte-identical to `965b43b`'s |
| `doc_diagrams.py --check` | Pass (29 figures, the five PAL ones among them) |

**Measured against the stage notes** (each recorded in its note's PAL
section):

- **Video and timing:**
  - S3 at the table frequencies within 0.6 ns of the realised delays;
  - S4 within 0.0123 dB of Figure 12 from 0.1 to 6 MHz;
  - S5 within 44.3 Hz at sync tip, blanking and white;
  - the pilot's S4 gain within 0.0049 dB, and its lowest carrier within
    1.9 kHz of the prediction;
  - S7 at most 0.095 ps over 586 773 edges in each of six runs;
  - S8 track position within 1.1 × 10⁻⁷ nm.
- **Readout:** S11 modulation depth within 1.4 × 10⁻⁶. The multiburst
  gain is within 0.07 dB of the narrow-band estimate at 55 mm, on one
  sideband, which closes the S11 open item.
- **Impairments:**
  - S10 eccentricity 9.4180 × 10⁻⁴ against 9.4182 × 10⁻⁴;
  - exposure within 1.11 × 10⁻¹⁵ m;
  - focus, tilt, pit geometry, phase pits, crosstalk and tracking offset
    against `rf_analysis`;
  - surface noise within ±0.04 dB per band, and video SNR 30.31 dB
    against 30.41 dB predicted;
  - detector noise −0.002 dB; `bbc_vlp830` within 0.0066 dB.
- **Reference demodulator (Task 6.3):** on the carrier diagnostic and the
  145 mm disc with the ideal capture, the levels are within 0.65 mV, F1
  within 0.119 dB and the chroma within 0.61 %.
- **Audio (Task 6.4)**, from the analogue disc:
  - −26.0000 dB on both subcarriers from the pit pattern, and every
    product to 10⁻⁴ dB of the closed form;
  - the A4 deviation within 0.00002 dB;
  - the A3 pre-emphasis within 0.024 dB on the sweep and 0.0006 dB on the
    multitone;
  - the reference demodulator's audio level within 0.0001 dB, crosstalk
    −101 dB, response within 0.001 dB.
- **EFM (Task 6.4)**, from the EFM disc:
  - −27.056 dB on digital silence;
  - every t-value from D4 and from the DdD RF on digital silence
    (338 723) and across the data gap (216 606).
- **Occupancy (Task 6.5):** every pattern inside S4's 1.96–12.36 MHz. The
  floor, 5.464 MHz, is the pilot burst. DdD rejection is 45.9–47.6 dB and
  `ideal`'s 105.7–108.9 dB ([RF occupancy](disc-model/rf-occupancy.md#pal-iec-60856)).

**Departures from the task list.**

- **The pilot is a triangle.** The pinned videosynth's pilot is a
  600 mV p-p triangle at 3.75 MHz, not a sine (Task 1.6). The pilot check
  therefore fits the fundamental together with its odd harmonics' aliases
  at 4fsc (6.48, 1.02 and 8.52 MHz). It compares the minima of the
  continuous reconstructions, because a sinusoid alone reads 0.14 dB low
  and a sampled minimum 8 kHz off.
- **Reference acceptance on the ideal capture.** At 145 mm through the
  DdD capture the reference decode reads F1 −1.1 dB at 4.2–4.8 MHz, C1
  −11.9 % and L1 −19.3 mV. The cause is the DdD capture chain, which a
  demodulator written from IEC 60856 alone does not undo: the same disc
  through the `ideal` capture passes. NTSC's reference reads C1 −15 %
  there for the same reason. The
  acceptance is therefore judged on the carrier diagnostic and on 145 mm
  with the `ideal` capture. The DdD and 55 mm decodes are reported.
- **The reference check is a subset** of the metrics document: the
  levels L1 and L3–L6, F1 and C1/C4, scored by `verify_stages.py`. The
  full comparator is Phase 7's (Task 7.2).
- **Surface noise at 63 dB**, not NTSC's 55 dB: at 55 dB the PAL video
  SNR at 55 mm would fall below §12.2.2's 30 dB, which the validator
  refuses (S9 PAL). Bands beyond the 10.92 MHz cut-off at 55 mm are not
  measured.
- **Multiburst.** Line 20 is videosynth's `laserdisc-multiburst`
  (Figure 8's 0.5–5.8 MHz packets), not `itu-multiburst`.
- **Audio and EFM on separate discs.** IEC 60856 Amendment 2 §13.4 allows
  only one of the two on a disc:
  - the analogue checks use a new project,
    `scripts/projects/pal_audio_round_trip_videosynth.yaml`: silence, a
    1 kHz tone, a sweep and the multitone;
  - the EFM checks use the PAL fixtures of `tests/functional/projects`;
  - NTSC's checks of analogue audio with EFM beside it (the −30 dB lines,
    the EFM in the subcarrier band) and its occupancy with audio have no
    PAL counterpart;
  - `audio_efm_derivations.py audio-floor` stays NTSC's alone.
- **The S6 independent level** is read from the D4 edges (exactly, as on
  NTSC). `audio_efm_levels.py --standard pal` reads the RF's recorded
  level from the carrier's AM as −25.76 dB, within the method's accuracy
  (it reads NTSC's −30 dB as −30.62 dB). On PAL it finds line sync
  below 2 MHz, under the pilot burst, and takes σ_E as zero.
- **Not run:** S11's Bessel-null case after the disc. On NTSC it belongs
  to the validation plan, not to `verify_stages.py`.

---

## Phase 7 — The PAL round trip

### Task 7.1 — videosynth projects

- Add these videosynth projects:
  - `pal_round_trip_videosynth.yaml`: 100 PAL CAV frames, lead-in,
    numbered programme frames, the VITS and VBI, and no
    `laserdisc.channel` impairments;
  - an analogue audio programme on pair 0;
  - an EFM digital-audio programme;
  - an EFM data programme with a gap.

  The analogue and EFM programmes are separate discs, by §13.4.
- **Acceptance:** each runs with the pinned videosynth into the build
  tree.

### Task 7.2 — Video comparator

- Extend `scripts/cvbs_compare.py` to PAL:
  - the non-orthogonal 709 379-sample frame;
  - EBU 3280 levels;
  - IEC 60856 §10 VBI on lines 16–18 and 329–331;
  - the chosen VITS measurements (Task 1.5);
  - the CVBS spec's note on where ld-decode's PAL `.tbc` starts.
- Port the PAL-relevant parts of `vits_measure.py`, `chroma_prediction.py`
  and `standard_burst.py`, adding a PAL burst.
- **Acceptance:**
  - comparator self-check: the truth against itself is confirmed, and the
    truth + 2 % is refuted;
  - script unit tests pass.

### Task 7.3 — Runner, audio and EFM comparators

- `scripts/round_trip.py --standard pal`:
  - `ld-decode --PAL`, twice per baseline: with its defaults, and with
    its servos off (`--no_mtf_servo --no_chroma_dg --no_auto_chroma`;
    Task 1.5);
  - the `pal_round_trip_<baseline>.yaml` projects: carrier, CAV inner,
    CAV outer and CLV;
  - PAL status-code checks.
- `audio_compare.py` and `efm_compare.py` read PAL; the PAL TOC is P
  frame 22 or 23.
- The pinned decode-orc decodes the PAL `.efm`.
- **Acceptance:** each baseline runs end to end and logs tool versions
  and pins.

### Task 7.4 — Functional test

- Extend `tests/functional/test_round_trip.cpp` with the PAL
  carrier-diagnostic baseline. It skips cleanly when a tool is missing.
- **Acceptance:** it passes with the dev shell's tools, and skips without
  them.

### Task 7.5 — Baselines and triage

- Run every baseline, with and without audio and with and without EFM.
  Measure the effect of the audio or EFM on the video as an A/B against
  the same disc without them.
- Record the results in `pal-round-trip-metrics.md`. Classify each
  discrepancy, as the NTSC metrics do. Decoder discrepancies go to
  [ld-decode-findings.md](ld-decode-findings.md), labelled PAL.
- **Acceptance:** every measurement is within its threshold or classified
  with evidence.

### Task 7.6 — User documentation: round trip

- `user-manual/round-trip-testing.md`: the PAL runs, options and
  baselines.
- `getting-started/quick-start.md`: `ld-decode --PAL`.
- `TESTING.md`: the PAL functional tests and round trip.
- **Acceptance:** `mkdocs build --strict` passes, and the commands on the
  pages run as written.

### Phase 7 result

Done 2026-12-06, on top of `9edbb48`. Phase 7 changed only `scripts/`,
tests, test projects and documents, so the ld-creator binary is Phase 6's
and every NTSC output is unchanged.

| Check | Result |
|---|---|
| Script self-tests | 149 of 149 pass, with `test_cvbs_compare_pal.py` |
| Comparator self-check (Task 7.2) | The truth against itself confirmed; the truth + 2 % (14 mV) refuted on L1, L3–L6 and L8 |
| NTSC byte-identity | The comparators, `vits_measure.py` (cvbs and rf), `standard_burst.py` and `audio_efm_test_media.py` give byte-identical NTSC outputs. An end-to-end NTSC carrier run gives the same RF, decode, `results.md` and `results.json` as `9edbb48`'s runner, apart from the commit line |
| Functional test (Task 7.4) | The PAL carrier-diagnostic test passes in 122 s with the dev shell's tools, and skips without them. It checks every judged row of the reference demodulator except C3a and C3p |
| Baselines (Task 7.5) | Four baselines, each decoded with ld-decode's defaults and with its servos off, and by the reference decoder; then 24 audio and EFM discs. Every run completes end to end and logs its tools and pins |
| Triage (Task 7.5) | Every refuted prediction is classified ([PAL metrics](pal-round-trip-metrics.md#triage-plan-task-75), [Audio and EFM results](pal-round-trip-metrics.md#audio-and-efm-results-plan-task-75)); PAL-U1 to PAL-U4, PAL-A1 and PAL-A2 are in [ld-decode-findings.md](ld-decode-findings.md#pal) |
| Documentation (Task 7.6) | `mkdocs build --strict` passes. The quick-start's PAL commands and the round-trip page's PAL audio example run as written |

**What the round trip shows.**

- **Levels and codes:** ld-decode recovers the levels within 0.7 mV and
  every VBI code on all four baselines, with either decode.
- **Chroma and response:** the discrepancies are unattributed (PAL-U1 to
  PAL-U4). Four bisection runs place the rest: the DdD capture, the binary
  pit pattern, ld-decode's RF band-pass and the noise.
- **Audio:** AU1 within 0.005 dB. AU2 is A1's response on PAL (PAL-A1),
  and AU3 is A2's distortion (PAL-A2).
- **EFM:** BLER at most 4.2 × 10⁻⁴, and decode-orc's PCM identical on
  every disc (open item 10 resolved). EF5 loses one section on each disc
  EFM-audio run, to one subcode symbol, the same frame on every disc. EF4
  loses sector 331 to the run-out before the data gap.
- **Video with EFM:** it changes on every disc, the carrier diagnostic
  included (N1 −24.5 dB). PAL's EFM band meets the video carrier's lower
  sideband, and the reference decoder reads the products too. On NTSC
  they fall outside the video band.

**Departures from the task list.**

- **PAL CX is not run.** The metrics document gives its method; the runs
  follow plan Task 4.3.
- **`chroma_prediction.py` stays NTSC's.** Its PAL port belongs with the
  Phase 8 impairment predictions.
- **`vits_measure.py --rf` stays NTSC's.** Its PAL port goes to Task 9.2,
  where real PAL RF is measured.
- **The ld-creator version string is stale.** The results' "ld-creator
  build" reads `71505ef-dirty`: the version is fixed when the build is
  configured, and the binary has not been reconfigured since Phase 2.
  The binary is Phase 6's, as the commit line records.
- **AV2's derivation is incomplete** (PAL metrics open item 14), and EF4
  does not leave out the run-out's sector before a stop, because the rule
  would change NTSC's counts (open item 15). Both are classified with
  evidence.
- **The runner labels both video A/Bs AV1.** The metrics document's AV2
  is the runner's AV1 on the EFM discs. Renaming it would change NTSC's
  output and functional test.
- **The AV1/AV2 triage decodes 80 frames.** The reference decoder takes
  about 16 minutes per 330-frame decode, so the triage reads the
  first 80 frames, 20 of them paired.

---

## Phase 8 — PAL impairments, noise and tolerances

### Task 8.1 — A/B projects

- Add `pal_round_trip_cav_inner_<effect>.yaml` for every NTSC effect
  project:
  - corrector, crosstalk, detector noise, eccentricity, equalised,
    exposure, focus, impaired, noise, noisy;
  - phase pit, phase pit with crosstalk, pit geometry, player, production
    pits, tilt.
- Add sweeps to the IEC 60856 limits: §4.19.1 at both radii, the §12.2.2
  noise limit, and §4.18.1.
- **Acceptance:** each pair differs only in the effect's keys, and runs
  with `--variants` and `--sweep`.

### Task 8.2 — Impairments with audio, and with EFM

- Run the impaired discs with the analogue programme, then separately with
  the EFM programme.
- **Acceptance:** BLER is judged against §13.1.6, and the audio's level
  and response by their change from the unimpaired disc.

### Task 8.3 — Tolerance sweep

- Run each toleranced IEC 60856 key at both tolerance edges: §9.2.2,
  §9.2.3, Figures 11 and 12, §8.1, §8.3, and §7.2.2 / §13.1.5 levels.
- **Acceptance:** each edge reads as predicted, or is a register row.

### Task 8.4 — Results

- Record the results in `pal-round-trip-metrics.md` and the findings.
- **Acceptance:** the HLD §6 describes the PAL impairment runs as
  implemented.

### Phase 8 result

Done 2026-12-06, on top of `c9833d7`. Phase 8 changed only `scripts/`,
tests, test projects and documents, so the ld-creator binary is Phase 6's
and every NTSC output is unchanged.

| Check | Result |
|---|---|
| A/B projects (Task 8.1) | 16 `pal_round_trip_cav_inner_<effect>.yaml`, one per NTSC effect project. `scripts/test_round_trip.py` checks that each equals its baseline plus the effect's keys, as `round_trip.py` writes it, and that every PAL reference resolves. The functional test validates all 16 |
| Sweeps (Tasks 8.1, 8.3) | 61 points: §4.19.1 at 55 and 145 mm, §4.18.1's 80 µm, the time-base errors, the §12.2.2 noise limits at 55 mm, 145 mm and on CLV, NTSC's model sweeps, and the §9.2.2, §9.2.3, Figure 11 and Figure 12 edges. ld-creator's validator accepts all 107 PAL projects |
| Audio and EFM (Tasks 8.2, 8.3) | 8 impaired runs on the analogue disc and 8 on the EFM disc, and 15 tolerance edges, each on the one disc it concerns (§13.4) |
| Runs | Every video run decoded twice (defaults, servos off) and every audio and EFM run complete, logging tools and pins. The four Phase 7 baselines reproduce their RF hashes |
| Script self-tests | 160 of 160 pass, with `test_round_trip.py` |
| Functional test | The PAL carrier-diagnostic test passes in 89 s |
| NTSC byte-identity | The runner writes the same NTSC projects, variants and sweeps. An NTSC carrier round trip with HEAD's runner and this one gives the same RF, decodes, audio and EFM, and the same `results.md` and `results.json` apart from the timestamp and commit line |
| Documentation (Task 8.4) | `mkdocs build --strict` passes. HLD §6 describes the PAL impairment runs as implemented |

**What the runs show** ([PAL metrics](pal-round-trip-metrics.md#disc-impairments-and-tolerances-plan-tasks-81-and-83)).

- **Time base:** ld-decode removes eccentricity and time-base error to
  §4.19.1's limits and to §4.18.1's 80 µm, in the video and the audio.
- **Chroma:** with the servos off, ld-decode's chroma change under each
  disc effect follows the narrow-band estimate. With the defaults, the
  auto chroma reverses rises of 9 % or more at 55 mm. NTSC's pit-geometry
  sign disagreement lies there.
- **Tolerance edges:** Figure 11, Figure 12, §9.2.3, the upper §9.2.2 edge,
  §8.3, §7.2.2, §13.1.5 and the EFM filters read as their transfer
  functions predict. At the lower §9.2.2 edge (7.05 MHz) ld-decode decodes
  no frame (PAL-U5). At §8.1's ±150 kHz its channel II moves below 200 Hz
  (PAL-A3).
- **Noise:** the video SNR matches the prediction for detector noise and at
  145 mm, and reads 6–7 dB better for surface noise at 55 mm and on CLV.
  The audio noise matches its prediction within 1 dB, and BLER at the
  §12.2.2 limits is about 1 × 10⁻³.
- **Phase pits:** the 0.8 µm phase-pit readout overwhelms the EFM
  (BLER 0.57), as on NTSC; 0.4 µm pits leave it within 1.1 × 10⁻³.

**Departures from the task list.**

- **Register rows.** Task 8.3 asks for each edge that does not read as
  predicted to be a register row. The PAL section of the outliers register
  is Phase 9's (Task 9.4). Until then the two edges are findings PAL-U5
  and PAL-A3, and the departures that are not decoder findings are PAL
  metrics open items 16 (the tilt delay) and 17 (F1 at 2.3 MHz).
- **Predictions corrected after the runs.** Figure 12's prediction was
  referred to 0.5 MHz, where F1 is measured against DC; the corrected
  values match. The 7.15 MHz edge's chroma change was not predicted; the
  readout explains it. Both are marked as worked out after the runs.
- **`chroma_prediction.py` stays NTSC's.** The PAL predictions use the
  narrow-band estimate (`scripts/impairment_predictions.py`). The
  full-chain prediction's port waits on open item 16.
- **The reference demodulator is not run on the A/B runs**, as on NTSC, so
  the RF's own share of the cutting-exposure change is not measured.
- **Two PAL settings differ from NTSC's.** The aperture corrector's sweep
  thresholds are 0.49 and 0.51, because at PAL's 55 mm only 0.482–0.518 is
  valid. The noise variants use 63 dB and 66 dB, because NTSC's 60 dB is
  outside §12.2.2 on PAL.
- **NTSC's 145 mm sweep points start at 144.83 mm,** 3.3 µm inside their
  baseline's 144.8333 mm, so they move the disc as well as the effect.
  PAL's use the baseline's radius. NTSC's are unchanged, because changing
  them would change NTSC's recorded RF.
- **§8.1 has one edge.** The test programme peaks at ±125.42 kHz at the
  nominal 100 kHz, so only raising the deviation reaches §8.1's ±150 kHz.
- **The EFM shaper keys are run as well** (high-pass t₁, pre-emphasis t₂
  and t₃, the low-pass cutoff), as on NTSC.
- **Empty decodes.** The comparator now reads a decode with no frames as
  no frames, scored as no data. It could not map the empty file before,
  so the first video run stopped at the 7.05 MHz edge.

---

## Phase 9 — Real PAL discs and outliers

Captures stay outside the repository and are named by catalogue label
(real-disc plan ground rules).

### Task 9.1 — PAL catalogue

Phase 9 uses the GGV1011 PAL test disc, both sides, and no other PAL
capture (Task 1.5). It is CAV, so it does not test CLV. EFM-only PAL is
tested on real discs only if GGV1011 carries EFM. A gap left by that choice
is recorded as an outliers-register row, not filled by other captures.

- Extend `scripts/capture_catalogue.py`, which already detects 625 lines,
  to classify the GGV1011 captures from their RF:
  - analogue subcarriers at 0.68 and 1.07 MHz;
  - EFM;
  - CAV or CLV from the §10 VBI;
  - picture numbers;
  - the VITS present on lines 19, 20, 332 and 333.
- A capture carrying both subcarriers and EFM is a finding against §13.4.
- **Acceptance:** a PAL catalogue section in the real-disc plan, with each
  GGV1011 capture confirmed from the RF, and the CLV and EFM gaps stated.

### Task 9.2 — Measurement tools

- Make `scripts/line_lock.py` frame-locked for PAL, which cannot be
  line-locked.
- Give `capture_survey.py`, `timebase_spectrum.py`, `crosstalk_noise.py`,
  `baseband_replica.py` and `audio_efm_levels.py` PAL geometry, carriers
  and `ld-decode --PAL`.
- **Acceptance:** each tool's unit tests pass with PAL cases.

### Task 9.3 — Single effects on PAL captures

- Repeat the real-disc plan's Phase 3 measurements where the prediction is
  sharp, against the PAL model's prediction written first:
  - the readout response against radius;
  - the subcarrier or EFM levels;
  - the video replica;
  - crosstalk;
  - surface noise;
  - time base.
- Test whether the NTSC-calibrated rows hold on PAL players held out from
  their fits: `S11.player_readout_fit`, `S12.vlp830_fit`, and
  `S10.eccentricity_captured`.
- **Acceptance:** results are in `pal-round-trip-metrics.md`, and each
  calibrated row is marked as holding or failing on PAL.

### Task 9.4 — PAL outliers

- Add a PAL section to the [outliers register](ntsc-model-outliers-plan.md#register),
  in its M/P/R/G/D classes. It holds every PAL result that disagrees with
  its prediction, the standard, a source or a real disc. Rows shared with
  NTSC cite the NTSC row.
- **Acceptance:** every PAL discrepancy from Phases 6–9 is a row with its
  evidence and what would settle it.

### Phase 9 result

Done 2026-12-06, on top of `ed66314`. Phase 9 changed only `scripts/`,
tests and documents, so the ld-creator binary is Phase 6's and every NTSC
output is unchanged.

| Check | Result |
|---|---|
| Catalogue (Task 9.1) | Both GGV1011 captures confirmed from the RF as PAL, CAV, both analogue subcarriers, no EFM, VITS on lines 19 and 332 ([real-disc plan, PAL](real-disc-validation-plan.md#pal-ggv1011)). Neither carries both subcarriers and EFM, so there is no §13.4 finding |
| Tools (Task 9.2) | `line_lock.py` frame-locks PAL. `capture_survey.py`, `vits_measure.py`, `timebase_spectrum.py`, `crosstalk_noise.py`, `baseband_replica.py` and `audio_efm_levels.py` take `--standard pal`, `readout_radius.py` takes `--pal`, and `capture_catalogue.py` finds the standard from each capture. Each tool with self-tests has PAL cases; `capture_survey.py` (a wrapper that runs ld-decode and the other tools) and `audio_efm_levels.py` have no self-tests on either standard |
| Script self-tests | 186 of 186 pass, with `test_capture_catalogue.py` new |
| Single effects (Task 9.3) | 18 excerpts (9 radii, 55.5–94.2 mm, each side) against the model at each radius, with phase-pit and noise runs for the replica and noise ([PAL metrics, GGV1011](pal-round-trip-metrics.md#ggv1011-plan-task-93)) |
| Register (Task 9.4) | A [PAL section](ntsc-model-outliers-plan.md#pal) of the outliers register: PAL-M1, M2; PAL-P1 to P6; PAL-R1 to R5; PAL-G1 |
| NTSC byte-identity | On a 16-frame GGV1069 excerpt, HEAD's and this tree's `line_lock.py`, `timebase_spectrum.py`, `crosstalk_noise.py noise`, `baseband_replica.py`, `vits_measure.py rf` and `audio_efm_levels.py` write byte-identical outputs. The NTSC paths of `capture_catalogue.py`, `capture_survey.py` and `readout_radius.py` were not rerun |
| Documentation | `mkdocs build --strict` passes. HLD §7's PAL status describes Phase 9 as implemented |

**What the captures show.**

- **Readout:** NA and a symmetric gain about the carrier, the form of
  `S11.player_readout_fit`, fit GGV1011's player within 0.35–0.39 dB held
  out, at NA 0.453 and +2.5 dB. That is beyond every NTSC player, and each
  NTSC player's values leave 0.68–1.18 dB. `S12.vlp830_fit` does not
  describe it.
- **Subcarrier levels:** −2.7 to +0.6 dB against the model. The fitted NA
  accounts for most of the slope with radius.
- **Replica:** the model's sign, 5.9–7.6 dB below 0.4 µm phase pits, falling
  at nearly the model's rate.
- **Crosstalk:** not measurable on a still-run boundary (the −16 dB method
  floor), as on NTSC.
- **Noise:** additive CNR 57–65 dB in 30 kHz with a phase-only part 2–6 dB
  above it. The disc meets §12.2.2 at 55.5 mm (30.9 dB), 3–6 dB above the
  S9 prediction at its CNR.
- **Time base:** inside §4.19.1 everywhere. The eccentric part is 22.8 and
  15.4 µm, so `S10.eccentricity_captured` holds. The radius-independent
  once-around part and the 2nd harmonic are larger than on NTSC.

**Departures from the task list.**

- **Frame locking changed after the runs.** The model's RF first
  frame-locked a field late: the PAL truth has a sixth post-equalising
  pulse on line 6 at `657aff5` (PAL-M1), and field 1 was told from field 2 by the
  normal-sync lines alone. `line_lock.frame_starts` now uses the broad
  pulses' half-line phase. The capture measurements, which the old rule
  had locked correctly (their VBI reads field 1 first), give the same frame
  starts; the model's VITS and noise were measured again.
- **The predictions were written down after the runs.** They are the NTSC
  rows and the model as they stand, with nothing fitted to GGV1011. The
  time base and one excerpt's VITS had been seen while the tools were
  written.
- **No `ld-decode --PAL` decodes of GGV1011.** `capture_survey.py` gains the
  PAL decode, but no Phase 9 measurement uses it: every measurement is
  through the IEC chain. With no documented recorded values on GGV1011, a
  decode would attribute none of PAL-U1 to PAL-U5.
- **`S12.vlp830_fit` was tested as the front end of GGV1011's player**, the
  only PAL test available. Its fit to BBC Fig. 8 is not tested by this
  (outliers R7).
- **GGV1011's lines 19 and 332 carry no Figure 7 2T at the comparator's
  window**, so the B1 and F rows of `vits_measure.py` do not read them. The
  readout uses the burst, D2 and the carrier envelope.
- **Gaps left by decision 6** (no CLV, no EFM, no radius beyond 94.2 mm, no
  player recorded) are register row PAL-G1, not filled by other captures.

---

## Phase 10 — Close-out

### Task 10.1 — Design and developer documents

- Update these documents:
  - HLD: every PAL row marked *implemented*; §7 open questions current.
  - Stage notes and register: no PAL item left *designed*.
  - [disc-model/README.md](disc-model/README.md).
  - `README.md`.
  - `TESTING.md`.
  - `scripts/README.md`.
- Mark the scope lines of the dropout, time-base and real-disc plans that
  say "NTSC only" as covering both standards, or as NTSC only with a
  reason.
- **Acceptance:** no developer document describes PAL as planned where it
  is implemented.

### Task 10.2 — Published site review

- Read every page in `docs/` against the code for both standards
  (AGENTS.md §9.2.1, "Check before finishing"):
  - no remaining "NTSC only" or "PAL planned" wording where it no longer
    holds;
  - every PAL default and limit matches `project-file.md` and the
    validator;
  - `mastering-flow.md` lists the effects simulated on each standard, and
    what is not modelled.
- **Acceptance:**
  - `mkdocs build --strict` passes;
  - `doc_diagrams.py --check` passes;
  - every mismatch found is fixed or reported to the user.

### Task 10.3 — Final regression

- Run the full unit and functional suites, the NTSC hash check, and both
  standards' round-trip baselines.
- **Acceptance:** all pass, and the NTSC baselines are unchanged.

### Phase 10 result

Done 2026-12-06, on top of `4454db0`. Phase 10 changed only `scripts/`,
test projects and documents, so the ld-creator binary is Phase 6's.

| Check | Result |
|---|---|
| Developer documents (Task 10.1) | HLD §2.2 gives the PAL audio alignment and §4 marks every module implemented on both standards. The S1, S11 and S12 notes, the disc-model README and the project schema drop the PAL text that was out of date. The dropout and time-base plans' scope covers both standards; the real-disc plan stays NTSC and points to Phase 9. `TESTING.md` and `scripts/README.md` say which tools are NTSC only, and `scripts/README.md` why |
| Published site (Task 10.2) | Every page read against the code and the stage notes on both standards; every mismatch found is fixed (below). `mkdocs build --strict` and `doc_diagrams.py --check` (29 figures) pass |
| Unit tests | 571 of 571 pass |
| Functional tests | 60 of 60 pass (12.5 min) |
| Script self-tests | 188 of 188 pass, with the two new CX tests in `test_round_trip.py` |
| NTSC hashes | 34 of 34 projects match the `71505ef` record, 994 files (RF, taps, resolved projects) |
| NTSC baselines | `results.md` and `results.json` identical to the run before Phase 10, apart from the timestamp and commit line |
| PAL baselines | As NTSC: identical apart from the timestamp and commit line |
| PAL CX | Run (below); the NTSC CX discs rerun with the changed runner score as recorded |

**Site mismatches fixed (Task 10.2).**

- The home page said the PAL RF had not been compared with a real disc;
  Phase 9 compared it with GGV1011.
- The replication and optical readout pages said no PAL noise or
  one-sideband chroma had been measured; GGV1011 and Task 6.2 measured
  them, and the readout page gains GGV1011's player fit.
- The troubleshooting page listed "PAL with EFM" as an input error that
  ends with the `.meta` path; it is a project validation error. Two EFM
  index messages were missing.
- The round-trip page omitted PAL's servos-off decode file and said each
  PAL audio impairment runs on one disc; it runs on both.
- Smaller corrections: the PAL slice-rate figure on the recording limiter
  page (1.3 × 10⁷ s⁻¹), the pit packing on the disc cutting page, PAL's
  0.35 ns group-delay residual, the resolved project's standard, where CX
  and the aperture corrector are limited on PAL, the EFM origin
  (28.19 ns), and two change-history phrases.

**The PAL CX round trip.** The scope includes analogue audio with CX, but
no earlier task built a PAL CX programme (Phase 7 departures). Phase 10
adds it: `tests/functional/projects/pal_cx_round_trip_videosynth.yaml`,
the analogue programme with the NTSC CX levels and the status code `8DC000`
(Amendment 2 C.1), and the runner's `cx` programme on PAL. The CX helpers
now take the standard, so that the tone windows use PAL's 1920 samples per
frame. CX0 reads CX on, and CX1 is confirmed on both discs: `ld-decode
--PAL` applies no expansion, following the recorded programme within
0.005 dB ([PAL metrics, CX results](pal-round-trip-metrics.md#cx-results)).
The four NTSC CX discs, rerun with the changed runner, give their recorded
CX1, A2 gain and AV1 verdicts; their RF hashes differ from the recorded
ones because the videosynth pin has changed.

**Departures from the task list.**

- **The NTSC hash check skipped 21 projects.** The script treated
  every ld-creator project that reads `round_trip.cvbs` or
  `efm_data_round_trip.cvbs` as PAL, since Phase 7's PAL programmes write
  the same names. It now treats such a project as NTSC unless it is named
  `pal_*`. The 21 skipped projects were then checked and match.
- **The hash check's inputs are the recorded videosynth's.** It reuses the
  inputs it made at record time, so it isolates the binary from the
  videosynth pin change.
- **The baselines were rerun at the new pin (`a7c0467`), not against the
  Phase 7 record.** "Unchanged" compares them with the runs made just
  before Phase 10 at the same pin.
- **Left as they are:**
  - `chroma_prediction.py` and `end_to_end.py` stay NTSC only, with the
    reasons in `scripts/README.md`.
  - PAL programme-EFM slice levels stay unmeasured (S6, S7).
  - The variants, sweep, audio and EFM runs and the GGV1011 model RF were
    made at videosynth `657aff5`. The PAL metrics state this.
