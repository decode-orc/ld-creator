# NTSC analogue audio, EFM digital audio and EFM data — implementation plan

Add the two analogue audio channels and the EFM channel to the NTSC disc
model, so that ld-creator records a programme's complete signal on the disc,
not only its video. The EFM channel carries either digital audio or data. Then
confirm that ld-decode recovers each one.

Today the video path is complete
([ntsc-video-modulation-plan.md](ntsc-video-modulation-plan.md)), and S6 is a
pass-through. Audio and EFM come in where S6 already says they will. They
build a slice level *s*(t), and S7 cuts the disc where `cos φ(t) = s(t)`.
Every stage after S7 already works on pit edges. Duty-cycle modulation is
just another edge pattern to them, so they need no structural change.

Scope:

- **NTSC only.** PAL's audio and EFM are the
  [PAL plan](pal-parity-plan.md)'s Phases 4 and 5. On PAL the low band
  carries analogue audio or EFM, never both (IEC 60856 Amendment 2 §13.4;
  HLD §3.4).
- **Analogue and EFM together.** On NTSC both can be recorded on one disc.
  The analogue subcarriers sit at 2.3 and 2.8 MHz, and EFM sits below
  1.75 MHz (IEC 60857 Amendment 2, Figure 25).
- **EFM audio and EFM data.** In ld-creator these are the same path.
  videosynth turns a channel pair (`laserdisc.efm_audio`) or a sector image
  (`laserdisc.efm_data`) into the same t-value stream. ld-creator records
  t-values and never encodes CIRC, subcode or sectors (HLD §2.2).

---

## Ground rules

Every ground rule of the video plan still applies:

- no unexplained formulas;
- the project file is the complete description of a run;
- ld-decode is the instrument under test;
- sources.

See [ntsc-video-modulation-plan.md, "Ground rules"](ntsc-video-modulation-plan.md#ground-rules).

This plan adds three rules.

- **Audio off means the RF does not change.** With no audio or EFM input
  named, S6 stays the pass-through, and the RF is byte-identical to the
  current ideal disc's. Every existing round-trip baseline must reproduce
  unchanged.
- **The truth is not altered.** ld-creator does not clip, limit or resample
  away anything in the WAV or the t-value stream to make it fit the
  standard. A WAV whose pre-emphasised peak would exceed the §8.1 ±150 kHz
  limit is a validation error unless that key is in
  `allow_out_of_tolerance`. The same applies to a t-value outside T3–T11.
- **Line lock is exact.** The subcarrier frequencies and the EFM bit clock
  are exact rational multiples of fH, computed from the
  `standards/ntsc_timing.h` constants and never typed as rounded constants:
  - channel I: 146.25 fH = 2 301 136.36… Hz;
  - channel II: 178.75 fH = 2 812 500 Hz exactly (the standard's
    "2 812 499 Hz nominal" is a rounding);
  - EFM sample rate: Fs = 7007/2500 fH = 44 100 Hz exactly
    (Amendment 2 §13.2);
  - EFM channel bit rate: 98 Fs = 4 321 800 bit/s = (343 343/1 250) fH.

  This gives 245.245 EFM frames per video frame, and 49 049 EFM frames
  (28 840 812 channel bits) every 200 video frames.

### Sources

**Primary (normative):**

- [IEC 60857-1986](../analogue-video-specifications/docs/laserdisc/IEC-60857-1986-Laservision-NTSC/IEC-60857-1986-Laservision-NTSC.md):
  - §7.1, the channel applications;
  - §7.2.1, symmetrical double-edge PWM;
  - §7.2.2, the subcarrier level, −26 ± 1 dB;
  - §8, the subcarrier frequencies;
  - §8.1, the ±100 kHz deviation at 100 %, with every peak below ±150 kHz;
  - §8.2, the polarity;
  - §8.3 and Figure 5, the pre-emphasis;
  - §8.4 and Appendix B, the CX compression;
  - §10.1.8 and Appendix C, the programme status code.
- [IEC 60857 Amendment 2](../analogue-video-specifications/docs/laserdisc/IEC-60857-1986-Laservision-NTSC-Amendment-2/IEC-60857-1986-Laservision-NTSC-Amendment-2.md):
  - §13.1.1–13.1.5 and Figures 22–25, the EFM signal processing and level
    (−27 ± 1 dB);
  - §13.1.6, the BLER;
  - §13.2, the sample frequency;
  - §13.3, the time delay;
  - §13.4, the analogue subcarriers at −30 ± 1 dB when EFM is present;
  - §13.5, the polarity;
  - §13.6, the subcode.
- [IEC 60908](../analogue-video-specifications/docs/efm/IEC-60908-1999/IEC-60908-1999.md)
  and [ECMA-130](../analogue-video-specifications/docs/efm/ECMA-130/ECMA-130.md):
  - the EFM channel code, run lengths and NRZI;
  - the frame structure;
  - the C1 code for BLER;
  - ECMA-130 sectors for data.
- [CVBS spec, audio data](../cvbs-file-format-specification/docs/audio-data.md):
  the WAV pairs, 48 kHz synchronous audio, and the 1602/1601 NTSC sequence.
- [CVBS spec, EFM extension](../cvbs-file-format-specification/docs/extensions/efm-extension-format.md):
  the `.efm` byte layout (t-value and doubt) and the `.efm.meta` frame index.

**Secondary:**

- P.F. Panter, *Modulation, Noise and Spectral Analysis*, p. 542 (cited by
  §7.2.1). It is loan-only. Sun (2012) is the open substitute
  ([S6 note](disc-model/s06-recording-signal-combiner.md#open-items)).
- [US 4 485 483](../analogue-video-specifications/docs/laserdisc/US4485483-2-FM-Stereophonic-System-Incorporating-Companding-of-Difference-Signal/us4485483.md),
  for the CX companding circuit.
- [Isailović](../analogue-video-specifications/docs/laserdisc/Videodisc-and-Optical-Memory-Systems/Videodisc-and-Optical-Memory-Systems.md),
  for the 75 µs audio pre-emphasis.
- videosynth's EFM design, at the pinned revision (its
  `docs-tech/design/high-level-design.md`, "LaserDisc Digital Audio (EFM)
  Output"). This is the producer contract for the `.efm` timing only, never a
  source of modulation parameters.

### Specification gap

- **The NTSC Figure 5 transcription has no equation.** It shows the
  1 + jωt₁ curve without its formula or t₁. The PAL transcription of the
  same figure gives t₁ = 75 ± 1.5 µs, and Isailović §1.9.1 gives 75 µs for
  NTSC ([A3](disc-model/a03-audio-pre-emphasis.md)). The tolerance is
  taken from the PAL figure until the NTSC text is recovered. The missing
  text is raised with the upstream `analogue-video-specifications`
  repository; the submodule is never edited here.

---

## Pipeline additions

Two source branches feed S6. They have their own stage numbers, A (audio)
and E (EFM), so S1–S14 keep their numbers, their notes and their links.

```
WAV pair ─► A1 audio_input ─► A2 audio_compressor ─► A3 audio_pre_emphasis ─► A4 audio_subcarrier_modulator ─┐
                              (CX, optional)                                   θ_I(t), θ_II(t)              │
                                                                                                             ├─► S6 ─► S7 …
.efm/.efm.meta ─► E1 efm_input ─► E2 efm_signal_shaper ──────────────────────────────────────── e(t) ────────┘
                  t-values with    NRZ → §13.1.2 low-pass → Fig. 24 pre-emphasis + high-pass
                  channel-bit times
```

| # | Stage (module) | Physical process | Input → output | Initial model and source | Ideal setting |
|---|----------------|------------------|----------------|--------------------------|---------------|
| A1 | `audio_input` | Programme sound | `_audio_<pair>.wav` → **DA1**, channels I and II as a fraction of full scale at 48 kHz | CVBS spec audio data; channel I = first interleaved channel (§7.1 a) | — |
| A2 | `audio_compressor` | CX encoder (programme maker's option) | DA1 → DA1 | §8.4, Appendix B, Figures B1–B3 | Off (§8.4: optional) |
| A3 | `audio_pre_emphasis` | Audio pre-emphasis | DA1 → DA1 | §8.3, Figure 5: 1 + jωt₁, t₁ = 75 µs (Isailović §1.9.1; see above) | — |
| A4 | `audio_subcarrier_modulator` | FM subcarrier oscillators | DA1 → **DA2**, the subcarrier phases θ_I, θ_II at Fm | §8, §8.1, §8.2 | — |
| E1 | `efm_input` | EFM encoder output (the truth) | `.efm` + `.efm.meta` → **DE1**, runs with exact channel-bit start times | EFM extension; Amendment 2 §13.2 bit clock | — |
| E2 | `efm_signal_shaper` | EFM filters before the modulator | DE1 → **DE2**, the filtered EFM e(t) at Fm | Amendment 2 §13.1.2–13.1.4, Figures 23 and 24 | — |
| S6 | `recording_signal_combiner` | Sum before the limiter (Amendment 2 Figure 22) | D3 + DA2 + DE2 → D3 with *s*(t) | §7.2.1, §7.2.2, Amendment 2 §13.1.5, §13.4 | Pass-through when neither input is named |
| S7 | `recording_limiter` | Binary cut | D3 → D4 | Edges at `cos φ = s` | — |

Amendment 2 Figure 22 sums the video, audio and EFM signals *before* the
limiter. The slice level is therefore the negated sum of the other signals:

```
s(t) = −[ a_A·(cos θ_I(t) + cos θ_II(t)) + a_E·e(t) ]
```

Here a_A and a_E are the levels that give §7.2.2 / §13.4 and §13.1.5. The
pit is where `cos φ > s` (S7 note, "Polarity").

---

## Phase 1 — Design, stage notes and decisions

Documentation only.

### Task 1.1 — Design update
- Update [high-level-design.md](../design/high-level-design.md):
  - §2.2: the audio and EFM inputs, how a pair is chosen, and `first_frame`
    alignment for each.
  - §3.1: the A and E rows, marked *designed*.
  - §3.3 and §3.4: rewrite them from the table above.
  - §3.5: the slice-level equation.
  - §4: the new modules.
  - §7: the new open questions.
- Add this plan to [README.md](README.md).
- **Acceptance:** the HLD and this plan agree, and every new stage is marked
  *designed*.

### Task 1.2 — Stage notes
- Write `disc-model/a01-audio-input.md` … `a04-audio-subcarrier-modulator.md`,
  `e01-efm-input.md` and `e02-efm-signal-shaper.md`. Use the fixed headings
  of the video plan's Task 1.2.
- Rewrite [S6](disc-model/s06-recording-signal-combiner.md) and extend
  [S7](disc-model/s07-recording-limiter.md).
- Each note must settle these points.
  - **A1:**
    - samples are normalised as code / 2²³;
    - the offset of `first_frame` in the 8008-sample NTSC sequence;
    - a missing or short WAV is an error.
  - **A3:**
    - the realisation. The candidate needs no discrete filter: deviation
      ∝ x + t₁·x′, so the phase is ∝ X + t₁·x, where X is the integral of
      the band-limited interpolant of the 48 kHz samples;
    - the band the WAV can carry (up to 24 kHz), and the boost at the top
      of that band;
    - why Figure 5's unbounded zero needs no pole.
  - **A4:**
    - θ(t) = 2π·f_sc·t + 2π·k_d·(pre-emphasised audio), accumulated like S5;
    - the mapping from WAV level to deviation, and the polarity (Task 1.5,
      decisions 1–3);
    - an error budget that keeps the model's noise well below any audio
      SNR the round trip can measure.
  - **E1:**
    - each run's start time is (Σ earlier t)/f_bit from the stream's
      datum;
    - how a stream that restarts after frames with no t-values is placed
      (Task 1.4);
    - the polarity of the first run;
    - doubt ≠ 0 or t ∉ 3–11 is rejected.
  - **E2:**
    - the low-pass is the Figure 23 ladder, normalised to 1.75 MHz. Derive
      its transfer function from the netlist, as S13 does for the
      DomesdayDuplicator, and check it against the §13.1.2 magnitude and
      group-delay table;
    - Figure 24 is first-order rational;
    - the candidate method: a piecewise-constant NRZ input through a
      rational filter, which is a sum of closed-form step responses at the
      transition times. That is exact, and it avoids sampling the 4.32 Mbit/s
      NRZ.
  - **S6:**
    - the derivation of each level against the unmodulated carrier (Task
      1.3);
    - the bound on |s|.
  - **S7:**
    - the edges solve φ(t) = 2πk ± arccos s(t);
    - each branch is monotone while |s′|/√(1 − s²) < φ′, which the stage
      checks;
    - the new edge-time error budget.
- **Acceptance:** every equation in the notes is cited or derived, and every
  unknown is listed as an open item.

### Task 1.3 — Level derivation (S6)
- Derive the spectrum of sign(cos φ + s) for a sinusoidal carrier with a
  slowly varying *s*, which is the symmetrical double-edge PWM of §7.2.1.
  Use Sun (2012) as the template until Panter p. 542 is read. Give:
  - the baseband (subcarrier or EFM) component against s;
  - the unmodulated carrier's fundamental;
  - the intermodulation products (fc ± 2fa, fc − fa_I − fa_II, …).
- From this, derive a_A for −26 dB (−30 dB with EFM) and a_E for −27 dB.
  Amendment 2 Figure 25 measures the EFM level in a 30 kHz RBW at
  400–500 kHz during digital silence, so a_E is computed from the
  spectrum of the actual digital-silence t-value stream, measured as the
  figure measures it.
- State where "the recorded frequency spectrum" is taken. The candidate is
  the cut pit pattern (D4), before the readout MTF.
- **Acceptance:** the closed form agrees with a numerical spectrum of a
  synthetic PWM pit train to 0.05 dB, and the register has rows for a_A and
  a_E.

### Task 1.4 — EFM timing contract
- From videosynth's pinned design, record the rules that place the stream:
  - its datum (frame 0, first frame sync);
  - which video frame a t-value is indexed to;
  - where a run restarts after a `SkipFrames` gap: which F1 frame on the
    44.1 kHz grid.
- Define E1's check of each frame's t-value sum against the channel-bit
  budget of that frame (144 204.06 bits on average).
- If a rule is not stated upstream, raise it with videosynth. Do not infer
  it from videosynth's code.
- **Acceptance:** E1's placement and checks can be written from the note
  alone.

### Task 1.5 — Record the decisions
The sources leave these choices open. They were decided with the user
before Phase 1. Record each one in the named stage note, and in the
decisions list of [disc-model/README.md](disc-model/README.md#decisions).

1. **Audio reference level (A4).** A low-frequency full-scale signal (±1.0,
   where the Figure 5 pre-emphasis has unity gain) is 100 % modulation,
   ±100 kHz (§8.1).
   - Key: `audio_subcarrier_modulator.deviation_khz_at_full_scale`,
     default 100.
   - Consequence: a full-scale 1 kHz sine gives about ±110 kHz, and full
     scale reaches the ±150 kHz limit at 2.37 kHz.
2. **Over-deviation (A4, validator).** A pre-emphasised peak beyond
   ±150 kHz is a validation error.
   - `--validate` scans the WAV pair, computes the peak deviation, and
     names the first offending frame.
   - When the key is listed in `allow_out_of_tolerance`, the audio is
     recorded unclipped. Nothing is ever clipped.
3. **Polarity (A4).** Key `audio_subcarrier_modulator.polarity`:
   `positive` or `negative`, default `positive` (a higher sample gives a
   higher frequency, §8.2).
   - On a disc that carries EFM, `negative` is outside Amendment 2 §13.5,
     so it is a validation error unless allowed.
4. **The −30 dB rule (S6).** If the run has any EFM input, audio or data,
   the analogue level defaults to −30 dB (§13.4) for the whole run, gaps
   included. Otherwise it defaults to −26 dB (§7.2.2).
   - Key: `recording_signal_combiner.analogue_level_db`. Its tolerance
     (±1 dB) is checked against whichever default applies.
5. **Where levels are measured (S6).** The §7.2.2, §13.4 and §13.1.5
   levels are "in the recorded frequency spectrum", in the recorded
   parameters of Section Three. They are calibrated on the cut pit
   pattern (D4), independent of radius and readout.
   - The readout-side levels are then a prediction, which Task 8.3 tests
     against captures.
6. **EFM decode for the round trip (Phase 6).** Three layers, each with
   its own instrument:
   - `scripts/efm_compare.py` aligns t-values and gives the t-value error
     rate;
   - the same script computes BLER (§13.1.6) with an independent C1
     check written from IEC 60908;
   - decode-orc is pinned in `flake.lock` as a third tool, for the
     byte-level PCM and sector comparison. Its tests skip when it is
     absent.

   A failure in decode-orc is triaged separately from ld-decode's.
7. **CX (A2).** Deferred, with the slot kept.
   - A2 is a pass-through.
   - `audio_compressor` is a reserved block: it is accepted when empty, and
     any key in it is an error until Phase 7.
   - Phase 7 runs after the Phase 6 baselines, so CX cannot confound them.

**Acceptance:** each decision is recorded in its stage note and in the
decisions list.

### Task 1.6 — Register, schema and metrics
- **Register.** Add rows to the
  [parameter register](disc-model/parameter-register.md) for every A, E and
  S6 parameter. Correct the channel II frequency.
- **Schema.** Extend the
  [project schema](disc-model/project-file-schema.md). The proposed keys:
  - `input.audio_pair`, which names the WAV pair for channels I and II;
  - `input.efm_path`, which defaults to the `.efm` beside the `.cvbs` and
    is used only when that `.efm` is present and named;
  - an `audio_subcarrier_modulator` block, with
    `deviation_khz_at_full_scale` and `polarity` (Task 1.5, decisions 1
    and 3);
  - `recording_signal_combiner` level keys, including `analogue_level_db`
    (decision 4), with their IEC tolerances.

  Remove `recording_signal_combiner.*` from "Reserved for later phases",
  and add `audio_compressor.*` there for Phase 7 (decision 7).
- **Metrics.** Add audio and EFM sections to
  [ntsc-round-trip-metrics.md](ntsc-round-trip-metrics.md):
  - alignment: the WAV sample datum, and the t-value stream aligned by
    cross-correlation of run lengths;
  - analogue measurements: level, frequency response, THD+N, SNR and
    inter-channel crosstalk, each with its predicted value and threshold;
  - EFM measurements: the t-value error rate and BLER against §13.1.6
    (≤ 3 × 10⁻² recommended, ≤ 8 × 10⁻² limit);
  - PCM and data sectors byte-identical through decode-orc (decision 6);
  - the video measurements repeated with audio and EFM on.
- **Acceptance:**
  - every new key has one register row;
  - the Phase 6 comparators can be written from the metrics document
    alone.

---

## Phase 2 — Inputs (A1, E1) and project file

### Task 2.1 — Project parser and validator
- Parse and validate the Task 1.6 keys, with their defaults and tolerances.
  `recording_signal_combiner` stops rejecting its keys.
- **Acceptance:**
  - unit tests cover each key, its default and its errors;
  - with no audio or EFM named, the resolved project is byte-identical to
    today's.

### Task 2.2 — WAV reader (A1)
- Read RIFF and RF64, 24-bit stereo at 48 kHz, through an injected reader.
- Check that the sample count equals offset(N) for the run's frames.
- Slice at `first_frame` by the SMPTE 272M sequence.
- Add the WAV hashes to the resolved project.
- **Acceptance:**
  - unit tests on in-memory WAVs: each code maps to code / 2²³;
  - the frame-n offsets match the CVBS spec table;
  - a truncated WAV, a wrong rate and RF64 are each tested.

### Task 2.3 — EFM reader (E1)
- Read `.efm.meta` (SQLite) and `.efm` through injected readers.
- Check the frame-index rules of the extension.
- Place every run on the channel-bit clock by the Task 1.4 contract,
  including restarts after empty frames and the start at `first_frame`.
- Add the hashes to the resolved project.
- **Acceptance:** unit tests check:
  - continuous streams, gaps and `first_frame` > 0;
  - that the 200-frame budget (28 840 812 bits) is met exactly on a
    synthetic stream;
  - that doubt ≠ 0, t ∉ 3–11, an offset mismatch and a missing `.efm` are
    each reported, with the key path.

### Task 2.4 — Run setup
- `run_setup.cpp` checks the audio and EFM inputs against the video:
  - the same frame count;
  - the `cvbs_file_id`;
  - the end radius, which is unchanged.
- **Acceptance:** a functional test validates a committed project against
  videosynth output with audio and EFM. This needs the Phase 5 videosynth
  project, written early.

---

## Phase 3 — Analogue audio path (A3, A4) and the slice-level limiter

### Task 3.1 — Pre-emphasis (A3)
- Implement the Task 1.2 realisation.
- **Acceptance:** for sinusoids from 20 Hz to 20 kHz, the deviation matches
  |1 + jωt₁| and its phase to 0.01 dB and 0.1°, measured from θ′.

### Task 3.2 — Subcarrier modulator (A4)
- Compute θ_I and θ_II at Fm on the S5 clock: whole cycles plus a fraction,
  with the derivative carried for Hermite interpolation.
- Add the §8.1 over-deviation scan to `--validate` (decision 2): the peak
  of the pre-emphasised programme, reported under
  `audio_subcarrier_modulator.deviation_khz_at_full_scale` with the first
  frame beyond ±150 kHz. It needs A3, so it is not part of Task 2.1.
- **Acceptance:**
  - with silence, the frequencies are 146.25 fH and 178.75 fH to < 0.01 Hz;
  - a 1 kHz tone at the reference level gives ±100 kHz deviation, to the
    note's bound;
  - the output does not depend on the block split.

### Task 3.3 — Combiner (S6)
- Form *s*(t) from DA2 with a_A, and carry it in
  `CarrierPhaseBlock::slice_level`.
- **Acceptance:**
  - with no inputs, the output is identical to today's (an identity test);
  - |s| stays within the note's bound;
  - the levels follow the keys.

### Task 3.4 — Limiter with a slice level (S7)
- Remove the rejection of a non-zero *s*.
- Solve φ(t) = 2πk ± arccos s(t) on the Hermite interpolants of φ and s,
  with the monotonicity check of Task 1.2.
- **Acceptance:**
  - for constant s, the land fraction is arccos(−s)/π (the pit fraction
    arccos(s)/π) to 10⁻¹²;
  - for a sinusoidal s, the edges match an analytic root to the note's
    budget;
  - with s ≡ 0, the edges are bit-identical to today's.

### Task 3.5 — Carrier diagnostic and taps
- `carrier_diagnostic` renders cos φ − s, the pre-limiter sum of Figure 22,
  so that audio can be bisected before S7.
- Add an S6 tap for *s*(t), an A4 tap for the deviation θ′/2π − f_c (θ
  follows from it), and the A1 tap (DA1). The E1 tap (DE1) comes with E1's
  wiring into the run (Task 4.4): until then no run reads DE1.
- **Acceptance:**
  - functional tests produce the expected length;
  - the tap formats are documented in `docs/reference/diagnostic-taps.md`.

### Task 3.6 — End-to-end wiring
- Wire A1–A4 into `disc_run` and `carrier_diagnostic_run`. A1 reads its
  48 kHz input in step with S1, so that output stays streaming.
- **Acceptance:**
  - a disc run with analogue audio is byte-identical across thread counts
    and block sizes;
  - a rerun from the resolved project gives the same bytes.

---

## Phase 4 — EFM path (E2)

### Task 4.1 — Low-pass filter
- Build the Figure 23 network's rational transfer function from its
  netlist, scaled to Fc = 1.75 MHz.
- **Acceptance:**
  - it meets every §13.1.2 magnitude and group-delay row;
  - if the netlist does not, stop and ask (AGENTS.md §12). Do not tune it.

### Task 4.2 — Pre-emphasis and high-pass
- Figure 24: t₁ = 75 µs, t₂ = 5 µs, t₃ = 318 ns.
- **Acceptance:** unit tests match the analytic response to 0.01 dB from
  1 kHz to 3 MHz.

### Task 4.3 — Shaper (E2)
- Render e(t) at Fm from the DE1 runs through the cascade, by the Task 1.2
  method. During a gap with no t-values, e(t) decays as the filters
  dictate and then holds at zero.
- **Acceptance:**
  - an isolated transition gives the cascade's analytic step response;
  - a long random run matches a brute-force oversampled reference to the
    note's bound;
  - the output does not depend on the block split.

### Task 4.4 — EFM in the combiner and the run
- Add a_E·e(t) to *s*.
- Switch the analogue level to the §13.4 value when the run has EFM
  (Task 1.5, decision 4).
- Wire E1–E2 into both runs, and add the E1 (DE1) and DE2 taps.
- **Acceptance:**
  - the D4 spectrum of a digital-silence stream shows −27 dB, measured as
    Figure 25 measures it, to ±0.1 dB;
  - the output is byte-identical across thread counts.

---

## Phase 5 — Independent verification

The scripts are written from the notes and share no code with ld-creator
(TESTING.md, "Independent verification").

### Task 5.1 — videosynth projects
- Commit an NTSC CAV project to `tests/functional/projects/`, with:
  - a lead-in of at least one TOC cycle;
  - the existing VITS and VBI codes;
  - pair 0 as analogue test audio: 1 kHz at the reference level, a 20 Hz–
    20 kHz sweep, a multitone, silence, and different content on L and R
    for crosstalk;
  - pair 1 as `efm_audio`, with content different from pair 0.
- Commit a second project with `efm_data`. Its sector image is generated
  into the build tree by a seeded script, because media is never committed.
- No `laserdisc.channel` impairments, which includes `fm_beat`: the beat
  now comes from ld-creator.
- **Acceptance:** `videosynth --validate` and `ld-creator --validate` pass
  on both.

### Task 5.2 — Analogue checks
- Extend `scripts/rf_analysis.py` and `scripts/verify_stages.py`:
  - subcarrier frequency and deviation from the A4 tap;
  - pre-emphasis response from the sweep;
  - each subcarrier's level and the intermodulation products in the D4
    spectrum, against Task 1.3.
- **Acceptance:** each result is within the note's prediction, and the
  results table is recorded in the A3, A4 and S6 notes.

### Task 5.3 — Independent audio demodulator
- Extend `scripts/reference_demod.py` to recover channels I and II from the
  RF, from IEC 60857 §8 alone.
- **Acceptance:** on the ideal disc, its level, response and THD+N meet the
  Task 1.6 predictions, which shows that the RF carries the truth
  independently of ld-decode.

### Task 5.4 — EFM checks
- Write `scripts/efm_measure.py`, which:
  - slices E2's input back out of D4 by low-pass filtering the duty cycle;
  - recovers the runs with an ideal clock;
  - compares them with the `.efm` truth;
  - measures the EFM level as Figure 25 does.
- **Acceptance:** the ideal disc's recovered t-values equal the truth, and
  the measured level is −27 ± 0.1 dB.

### Task 5.5 — Occupancy
- Update [rf-occupancy.md](disc-model/rf-occupancy.md) with the spectrum
  below 3.5 MHz and the residual above Nyquist.
- Check that the S13 DomesdayDuplicator AC coupling leaves the EFM band
  intact.
- **Acceptance:** results are recorded. Any conflict with a note is raised
  as an open item.

---

## Phase 6 — Round trip

### Task 6.1 — Comparators
- Write `scripts/audio_compare.py`, which compares the WAV pairs by the
  Task 1.6 measurements.
- Write `scripts/efm_compare.py`, which:
  - aligns the decoded t-values to the truth and gives the t-value error
    rate;
  - computes BLER with an independent C1 syndrome check, using the IEC 60908
    EFM table and the RS(32,28) code;
  - for EFM audio and data, compares decode-orc's PCM and sectors with the
    truth byte for byte (Task 1.5, decision 6).
- Unit-test both on synthetic inputs (`scripts/test_*.py`).
- **Acceptance:**
  - the truth against itself passes;
  - a WAV at +0.5 dB fails;
  - one t-value in 10³ changed raises BLER above zero.

### Task 6.2 — Runner
- Extend `scripts/round_trip.py` to run videosynth with the Phase 5
  projects, then ld-creator, then `ld-decode --NTSC`, with its defaults and
  its CVBS output with WAV and `.efm`.
- Add decode-orc as a `flake.nix` input and put it on the dev shell's
  `PATH` (decision 6). Updating the lock is a pin change, so it needs the
  user's go-ahead. Record it in `BUILDING.md`.
- After ld-decode, run decode-orc's EFM decoder on its `.efm`.
- Run the audio and EFM comparators alongside the video comparator.
- Extend `tests/functional/test_round_trip.cpp`, which skips when a tool is
  missing.
- **Acceptance:** the run reproduces from a clean build, and the tool
  versions are logged.

### Task 6.3 — Baselines
- Run the round trip on:
  - the carrier diagnostic;
  - the ideal disc at CAV inner, CAV outer and CLV;
  - each disc with analogue audio only, with EFM audio, and with EFM data.
- **Acceptance:** each prediction is marked confirmed or refuted in the
  metrics document. The existing video baselines are unchanged when audio
  is off.

### Task 6.4 — Effect of audio and EFM on the video
- A/B the video measurements with and without audio and EFM, on the same
  disc. Expect the beat products of Task 1.3, for example near 3.5 MHz
  from fc − 2·fa_I.
- **Acceptance:** each change in a video row is predicted or classified,
  and the products are compared with the
  [real-disc plan Task 3.5](real-disc-validation-plan.md#task-35--carrier-harmonics-and-intermodulation-s6s9)
  data where it exists.

### Task 6.5 — Triage
- Classify each refuted prediction as in the video plan's Task 7.5, using:
  - the carrier diagnostic;
  - the S6 and E2 taps;
  - the independent demodulator.
- Record ld-decode findings in [ld-decode-findings.md](ld-decode-findings.md).
  A finding needs real-disc evidence, as before.
- **Acceptance:** every discrepancy is classified with evidence.

---

## Phase 7 — CX compression (A2)

Optional (§8.4). Deferred until the Phase 6 baselines are recorded (Task
1.5, decision 7). Until then, A2 is a pass-through and `audio_compressor`
is reserved.

### Task 7.1 — CX model
- Model Appendix B (Figures B1–B3) as a continuous-time system:
  - the 500 Hz high-pass;
  - full-wave rectification with the knee;
  - the fast and slow attack and release, and the 2 s integrator;
  - the attack compensator.

  Write the method and its error bound in the A2 note. Use US 4 485 483
  where Appendix B is silent, and list anything neither source settles.
- **Acceptance:** unit tests reproduce the Figure B1 static curve and each
  time constant to ±5 % (the Appendix B tolerance).

### Task 7.2 — CX round trip
- Make a videosynth project with the programme status code set to CX on,
  and an A/B run with A2 on and off.
- **Acceptance:**
  - the ld-decode output is compared with the truth compressed by A2 (the
    recorded signal), since ld-decode does not expand CX;
  - any expansion that ld-decode does apply is a finding.

---

## Phase 8 — Impairments, tolerances and close-out

### Task 8.1 — Disc impairments with audio and EFM
- Rerun the Phase 8–10 impairments of the video plan with audio and EFM on:
  - noise at the §12.2.2 limit;
  - crosstalk;
  - time-base error;
  - phase-pit widths.
- Report the audio SNR and BLER against each.
- **Acceptance:** results and triage are recorded. BLER is compared with
  §13.1.6.
*Revised:* run as A/B pairs on the audio programme
(`round_trip.py --audio-impairments`): noise at the §12.2.2 limit at 55 mm
and on CLV, the two time-base errors, 0.8 µm pits with and without
crosstalk, and 0.4 and 0.8 µm phase pits. The noise model predicts the
reference demodulator's added audio noise within 0.4 dB; BLER at the noise
limit (4.75–7.0 × 10⁻²) is beyond §13.1.6's recommended value but within
its limit. ld-decode follows the time base in its audio. 0.8 µm phase pits
break the EFM (BLER 0.71). The tolerance sweep found six in-tolerance edges
that the model cannot record: programme EFM drives the slice level past
its limit (S6 note, open items).

### Task 8.2 — Tolerance sweep
- Sweep each new toleranced parameter to both edges, as an A/B on the ideal
  disc:
  - the levels (§7.2.2, §13.4, §13.1.5, ±1 dB);
  - t₁ (±1.5 µs);
  - the Figure 24 time constants;
  - the §13.1.2 filter limits.
- **Acceptance:** a results table is in the metrics document.
*Revised:* Figure 23 gives no component tolerances, so the §13.1.2 limits
are swept by a new key, `efm_signal_shaper.low_pass_cutoff_mhz`, which
scales the whole network in frequency (decided with the user); its
tolerance, 1.7497–1.7578 MHz, keeps every §13.1.2 point the nominal
network meets inside its limit (E2 note). Each edge is an A/B on the inner
CAV disc against the nominal settings (`round_trip.py --audio-tolerance`).

### Task 8.3 — Real captures
- Using the catalogue of the
  [real-disc validation plan](real-disc-validation-plan.md), compare the
  model's subcarrier and EFM levels and intermodulation products with
  captured discs that carry them.
- **Acceptance:** each difference is explained, or a `calibrated` register
  row names the dataset and the fit.
*Revised:* not met. `scripts/audio_efm_levels.py` measured GGV1069 (no
EFM) at three radii on two players, and three discs with EFM, against
ld-creator's RF at the same radii (the prediction, recorded first). The
subcarriers read 2.4–4.3 dB below the prediction near 55 mm and 1.2–2.0 dB
below at 74.6 and 96.3 mm. Only a flatter readout (an effective NA of 0.48)
matches that, and it breaks the FM-band chroma that NA 0.40 with
0.5–0.6 µm phase pits matches, so no `calibrated` row is added. The EFM
reads a further 1.9–3.6 dB low. Both are recorded as unexplained in the
metrics document and handed to the real-disc plan's Task 3.5. No product
line is seen above the captures' backgrounds, as the model predicts.

### Task 8.4 — Documentation close-out
- Mark the A and E stages *implemented* in the HLD.
- Write a `docs/mastering-process/` page for each new stage, with:
  - its row and diagram node on `mastering-flow.md`;
  - `.nav.yml` entries;
  - renumbered navigation lines;
  - figures from `scripts/doc_diagrams.py`.
- Update:
  - `docs/reference/input-files.md`, `project-file.md`, `rf-output.md`
    and `diagnostic-taps.md`;
  - `docs/user-manual/round-trip-testing.md`;
  - `docs/misc/troubleshooting.md`;
  - `TESTING.md`.
- **Acceptance:**
  - `doc_diagrams.py --check` passes;
  - `mkdocs build --strict` passes;
  - the documentation matches the code (AGENTS.md §9).
*Revised:* the audio and EFM steps are pages 6–11 of 20 (Audio input, CX
compression, Audio pre-emphasis, Audio FM modulation, EFM input, EFM
signal shaping), with Signal combination keeping the slice level and the
levels. Six figures were added; the CX curve is drawn by
`scripts/cx_model.py`, a second model of A2 written from its note, which
agrees with A2 to 0.001 dB.
