# NTSC model outliers — register and investigation plan

Every place where the NTSC implementation does not agree with its
prediction, its own mathematics, the IEC standard, a source, or a real
disc capture, and the phased plan to settle each one.

The evidence stays where it is recorded:

- results: [ntsc-round-trip-metrics.md](ntsc-round-trip-metrics.md);
- decoder discrepancies: [ld-decode-findings.md](ld-decode-findings.md);
- stage notes, open items and parameter register: [disc-model/](disc-model/README.md).

This document indexes those records and does not repeat the derivations.
It covers the whole NTSC chain: video (S1–S14), analogue audio (A1–A4) and
EFM (E1–E2).

Scope: NTSC. PAL, the `.lds`/`.ldf` outputs, run time, and the HLD
non-goals (player servo dynamics, CVBS-domain impairments) are not
outliers.

---

## Classes

| Class | Meaning |
|-------|---------|
| **M** | Mathematics or standard: the implementation, or a value derived for it, departs from the IEC standard or from its own derivation |
| **P** | Prediction: a result on model RF that the stage notes predicted wrongly, or that is still unattributed |
| **R** | Real disc: the model disagrees with a real capture, or with a measured figure in the literature |
| **G** | Gap: a number or a piece of physics that no source supplies, so the stage uses an ideal value, a declared reading or a single-source value |
| **D** | Documentation: two documents, or a document and the code, disagree |

An outlier is **open** until it is explained, corrected, or recorded as a
`calibrated` register row checked on data it was not fitted to. Deviations
accepted by a recorded decision are listed separately ("Accepted
deviations") and are not reopened unless a later result depends on them.

---

## Register

### M — mathematics and the standard

| ID | Stage | Outlier | Evidence | Settled by |
|----|-------|---------|----------|------------|
| M1 | E2 | `low_pass_cutoff_mhz`'s tolerance 1.743–1.757 MHz was derived from the 1.75 MHz point alone. At 1.743 MHz the 2 MHz point reads −28.93 dB, outside §13.1.2's −26 ± 2 dB, so the lower edge is out of tolerance; the nominal network itself is −27.96 dB. Keeping 2 MHz within −28 dB puts the lower edge at 1.7497 MHz. The Task 8.2 run at 1.743 MHz therefore tested an out-of-tolerance setting | [E2 note](disc-model/e02-efm-signal-shaper.md), "Cutoff tolerance": its table contradicts the sentence that follows it; metrics "Impairments and tolerances with audio and EFM"; `audio_efm_derivations.py lowpass-cutoff` | Task 1.1 |
| M2 | S6, S7 | Six in-tolerance edges stop the run at the slice limit (\|s\| 0.9996–1.023 against 0.999): `analogue_level_db` −29 with EFM, `efm_level_db` −26, `high_pass_t1_us` 80, `pre_emphasis_t2_us` 4.9, `pre_emphasis_t3_ns` 324, `low_pass_cutoff_mhz` 1.757. Programme EFM reaches \|s\| 0.988 at nominal. \|s\| ≥ 1, where a pit or land vanishes, is refused rather than modelled. `--validate` checks only digital silence (\|s\| < 0.78), so it passes these projects | [S6 note](disc-model/s06-recording-signal-combiner.md#open-items), item 4; metrics "Tolerance sweep with audio and EFM" | Task 1.2 |
| M3 | A2 | Figure B1 at the knee (−43.88 dB in): the model is −0.431 dB off against the ±5 % band of ±0.42 dB, "within it only to rounding". The unit test checks the curve away from the knee | [A2 note](disc-model/a02-audio-compressor.md), "Figure B1" | Task 2.1 |
| M4 | S11 | The ±10 µm kernel window gives content below 110 cycles/mm a DC mass of 1 − 0.00305. The note says this "must be revisited when audio or EFM exists". Both now exist, and EFM at 0.02–0.5 MHz is −4.4 dB of the RF's power | [S11 note](disc-model/s11-optical-readout.md), kernel window; [rf-occupancy](disc-model/rf-occupancy.md) | Task 2.2 |
| M5 | S11, S9 | Mathematical checks owed by the real-disc plan's Phase 2 are not done: the Bessel-null deviation check (Task 2.1), readout invariants (2.2), Richardson convergence (2.3), and the RCWA bound on the scalar model (2.5). Task 2.4 is done in part | [real-disc plan](real-disc-validation-plan.md), Phase 2 | Task 2.3 |

### P — predictions refuted or unattributed on model RF

The decoder classes and their evidence are in
[ld-decode-findings.md](ld-decode-findings.md). The items below are listed
because settling each one decides whether the **model** has to change.

| ID | Stage | Outlier | Evidence | Settled by |
|----|-------|---------|----------|------------|
| P1 | S6, S11 | AV1, video unchanged by audio and EFM, is refuted on every disc and confirmed on the carrier diagnostic. Examples: CAV 55 mm with EFM gives C3a +7.2 %, C3p −6.0° and F3d +25 ns; CAV 145 mm analogue only gives P1 +1.06 IRE. Classed as a disc effect, from the 2f_c ± f_I sidebands (13.90 MHz passes at 145 mm) and deep slice levels. The reference demodulator sees the same. Not yet seen on any real disc: Task 8.3 found no product line above the captures' backgrounds | S6 note, item 3; metrics "Audio and EFM baselines" | Tasks 3.4, 4.3 |
| P2 | S6, E2 | EF2 on the ideal disc is not 0: 1, 6 and 1 of 73 572 blocks (CAV 55, CAV 145, CLV), and 12–40 of about 46 600 on the data discs. The cause is the video's FM sidebands in the EFM band; an ideal slicer errs once in 568 076 bits on 75 % bars. Whether real discs show it is open | E2 note, open item 3; rf-occupancy | Task 3.3 |
| P3 | S9, E2 | At the §12.2.2 noise limit, BLER is 7.0 × 10⁻² (CAV 55) and 4.75 × 10⁻² (CLV): beyond the recommended 3 × 10⁻², inside the 8 × 10⁻² limit. A disc at the video SNR limit is therefore at the EFM limit. Whether real discs at that CNR read this BLER is untested | metrics "Impairments with audio and EFM" | Task 3.3 |
| P4 | S8 | U5, cutting exposure. The default exposure model (θ = ½, 0.6 µm) moves C1 by +4.29 %, where "no change" was predicted. θ = 0.55 and 0.6 move ld-decode's C1 by −4.0 % and −26 %, while the reference reads +10.7 % and +11.4 % (opposite sign). The narrow-band estimate, worked out after the runs, gives +10 %: the sign agrees, the size does not. A recorder aperture corrector (Isailović §2.6) is not modelled | findings U5; metrics "Disc impairments" | Tasks 2.4, 5.3 |
| P5 | S9, S10, S11 | U6, pit geometry and focus. +8.6 % was predicted (+1.9 to +2.5 % burst-referred, after the runs); widths 0.6–1.0 µm measure C1 −1.6 to −2.35 %, the opposite sign. With the pit reference, CLV goes the opposite way to CAV 55 (+2.96 %), which the estimate does not predict either | findings U6 | Task 2.4 |
| P6 | S11 | Tangential tilt F3d (+29.2 and +20.9 ns) matched only after the prediction script was corrected after the runs (from −11.0 / −7.9 to +23.2 / +16.6 ns). The common delay was predicted at −39 ns and T1 moved −1.8 ns | metrics "Disc impairments" | Task 2.4 |
| P7 | S9, S12 | U7: mean chroma falls with noise (C1 −1.51 % at the 55 mm limit, −3.33 % at 145 mm), where zero-mean noise predicts no change. The RF's noise matches its prediction within 0.05 dB. The reference demodulator was not run on these RFs | findings U7 | Task 2.5 |
| P8 | S11 | U8: with phase pits, ld-decode's chroma depends strongly on width (C1 +0.9 % at 0.4 µm to −36.9 % at 0.8 µm), and its calibration fails at 0.8 and 1.0 µm. Through the IEC chain, 0.5–0.6 µm phase pits match GGV1069 within about 0.3 dB, yet ld-decode reads 0.6 µm 6–8 % lower than it reads GGV1069 | findings U8 | Tasks 4.1, 4.2 |
| P9 | S6, A4 | The AU4 floor did not follow the analogue level: it stayed at −65.0 → −65.5 dB (ld-decode) and −71.6 → −71.5 dB (reference) at −31 dB. The floor with EFM is the EFM's intermodulation with the subcarriers. This is explained after the run, and the prediction document was not revised | metrics "Tolerance sweep with audio and EFM" | Task 2.6 |
| P10 | E1 | EF4 and EF5 are refuted at the restart after the data gap: 396–2641 runs to relock. Classed as a lead-in shortfall at the restart. The run-in of EFM after a restart, which would settle it, is not done | findings E1 | Task 1.4 |
| P11 | — | The decoder-side items: U1–U4 (chroma level, chroma-to-luma delay, 3–4.2 MHz, differential phase), A1 (audio response above 10 kHz, a decoder characteristic) and A2 (THD+N and noise 4–13 dB above the reference). Each needs real-disc evidence to decide between the model and the decoder | findings, "Unattributed discrepancies" | Tasks 4.4, 6.3 |

### R — real discs and measured literature

| ID | Stage | Outlier | Evidence | Settled by |
|----|-------|---------|----------|------------|
| R1 | S6, S11, S12 | Analogue subcarrier levels, capture minus model, I/II: GGV1069 on the LD-V4300D reads −3.51/−3.72 dB at 55 mm, −1.74/−1.98 dB at 74.6 mm and −1.19/−1.44 dB at 96.3 mm. GGV1069 on the LD-V4400 at 55 mm reads −4.12/−4.32 dB. Dolby reads −2.43/−2.40 dB, Bambi −2.51/−2.65 dB, Cinderella −3.13/−3.12 dB. The tolerance is ±1.5 dB. Pit width, depth, exposure and a uniform pupil do not explain it; NA 0.48 fits the levels but moves chroma 8 IRE and 2 dB from GGV1069. Unexplained; Task 8.3's acceptance is not met | metrics "Audio and EFM levels on real captures (Task 8.3)" | Phase 3 |
| R2 | S6, E2, S12 | The EFM level reads a further 1.9–3.6 dB low: −4.33, −6.14 and −6.71 dB against the prediction on Dolby, Bambi and Cinderella. The candidates are a recording below −27 ± 1 dB, or a 2–4 dB player roll-off from 2.3 to 0.45 MHz; the captures cannot tell which | as R1 | Phase 3 |
| R3 | S11 | Near the carrier, GGV1069 carries 1.2–1.5 dB more chroma than the model at 74.6 and 96.3 mm (burst 41.9 against 37.5 IRE and 39.7 against 34.9 IRE; 3.58 MHz +0.87 against −0.33 dB and +0.51 against −1.02 dB); at 55 mm the two agree within 0.3 dB. This is recorded as one disc's mastering. More FM deviation than §9.2.4 is not separated from a readout curvature over 4.5–13 MHz. Pit width falling with radius (US 4,230,915: 800 nm inner to 500 nm outer) is not modelled | findings "Through the IEC chain" | Task 4.1 |
| R4 | S11 | The low band of a disc without EFM. GGV1069 at 400–500 kHz reads −50.1/−54.6/−56.9 dB, against the 0.5 µm phase-pit replica's −49.9/−54.4/−58.6 dB: consistent, not proof. Line-rate structure stands +1.5/+8.2 dB above the inter-line spectrum, against the model's +11.2 dB. The metrics document's U8 paragraph still says that no real spectrum has been compared | metrics Task 8.3, "The low band"; HLD §7 | Task 4.2 |
| R5 | S11 | Literature not reproduced: Bouwhuis Figs. 2.22–2.29 (about 1 dB above and 3–4 dB below; best 0.65 dB rms) and Fig. 3.28 (625 nm pits: model about 0.9, book 0.5–0.7, with the opposite trend in width). Satoh's calculated 2–15 MHz roll-off is −10.5 dB, the model's −12.2 dB. Kondo's "about 4 dB per 0.1 µm" off-track rate is not reproduced. Bouwhuis pp. 49–52 give −29 dB of crosstalk at 1.67 µm pitch with a 0.2 µm offset and a comatic spot; that figure is not compared in the S11 note | [S11 note](disc-model/s11-optical-readout.md#open-items), items 9–10; [secondary sources](disc-model/secondary-sources.md) | Tasks 2.3, 4.3 |
| R6 | S13 | The DdD filter: from 6.8 to 12.1 MHz the nominal netlist is 0.5–2.9 dB off one board's measurement, outside part tolerances. The model uses effective components fitted to that board (C404 1.77× nominal, C406 0.64×, C407 1.47×; the amplifier pole moved to 15.7 MHz against the datasheet's 29.4 MHz). The cause is unknown, and no second board has been measured | [S13 note](disc-model/s13-rf-capture.md#open-items); HLD §7 | Task 5.4 |
| R7 | S11, S12 | Calibrated rows checked on no held-out data: `S11.vlp830_equivalent_optics` (fitted to all 10 retained points of BBC Fig. 6, which shows a digital disc at 1500 rpm), `S12.vlp830_fit` (all 24 points of Fig. 8) and `S13.filter_fit` (one board) | [parameter register](disc-model/parameter-register.md) | Tasks 4.1, 5.4 |

### G — missing numbers and physics

These are the gaps that could explain an R or P outlier. Each names the
outliers it bears on. The gaps that explain no outlier stay as declared
ideals and are listed under "Accepted deviations".

| ID | Stage | Gap | Bears on | Settled by |
|----|-------|-----|----------|------------|
| G1 | S6 | The recorded level reference. Decision 5 reads "in the recorded frequency spectrum" as the spectrum of b(t) on D4, before the MTF, with the carrier line in the same spectrum. Panter p. 542, cited by §7.2.1, is unread. US 4,683,502 gives subcarriers "around one tenth the video carrier level", lowered a further 6 dB by the limiter | R1, R2 | Tasks 3.1, 5.1 |
| G2 | S6 | The Figure 25 EFM detector is not stated; rms is declared. A detector that reads high (peak or quasi-peak) would put less EFM on a real disc | R2 | Tasks 3.1, 5.1 |
| G3 | S12 | The player's RF response. The PA0037 OEIC (LD-V4300D) is undocumented and modelled flat. BBC Fig. 8 falls below 50 kHz (−6.5 dB at 12 kHz), which is not modelled. The cosine equaliser of real players is not modelled. Only one measured player response exists, and its phase is unmeasured | R1, R2, R3 | Tasks 3.2, 5.2 |
| G4 | S9 | Pit width: the sources give 0.4, 0.6 and 0.8 µm, and a SEM top width of 0.53 µm. Width variation with radius and pit length (US 4,230,915) is not modelled. Wall angle (0° default, against a design 45–50°), depth transfer (1, against 0.72–0.96 for moulded CDs) and production depth (0.12 µm, against λ/4n = 103.7 nm) are unsourced for pressed discs | R1, R3, R4, P5, P8 | Tasks 4.1, 5.1 |
| G5 | S11 | Scalar diffraction, with the walls' even part neglected (up to 0.013 of land at 802 pits/mm). Bouwhuis's vector results depart from the model for wide pits; Hopkins 1979 is unread | R4, R5, P8 | Tasks 2.3, 5.1 |
| G6 | S8 | Cutting: the spot (0.6 µm read as FWHM), the threshold (½), the recording NA and the resist constants at 457.9 nm are not separately sourced. Development nonlinearity, the second threshold and the recorder's aperture corrector are not modelled | P4 | Tasks 2.4, 5.1 |
| G7 | S9, S12 | Noise: Badger & Allen's VCNR bandwidth is inferred as 30 kHz. The density against frequency and radius has not been measured on a LaserVision disc. Disc noise does not depend on the pits. The detector noise's spectrum and level in a real player are unknown | P3, P7 | Task 4.3 |
| G8 | S11 | Crosstalk against pitch and tracking offset is not measured. Only the two nearest neighbours are read. The CAV adjacent-track shift (§4.19.2) is always zero, because the eccentricity phase is fixed to the disc | R5 | Task 4.3 |
| G9 | S10 | Time-base error at harmonics of the rotation rate: the shape is sourced, the magnitudes are not, so only one sinusoid can be set. Servo residuals are not modelled | P11 (U4) | Task 4.4 |
| G10 | S13 | Capture non-idealities: ADC noise, DNL and INL, clock interference, amplifier noise, the oscillator's offset (about ±50 ppm, part unknown) and PLL jitter | R6 | Task 5.4 |
| G11 | S9 | Dropouts and defects: the statistics' shape is sourced, typical rates are not. Not implemented | — (no outlier; a missing feature) | Task 6.2 |
| G12 | A3 | The NTSC Figure 5 transcription has no formula and no t₁. 75 µs is from Isailović, and ±1.5 µs is the PAL figure's tolerance | — | Task 5.1 |

### D — documentation

| ID | Where | Disagreement |
|----|-------|--------------|
| D1 | [E2 note](disc-model/e02-efm-signal-shaper.md), [EFM signal shaping page](../../docs/mastering-process/efm-signal-shaping.md), metrics "Impairments and tolerances with audio and EFM" | "Every other §13.1.2 point stays inside the table at both edges" is false at 1.743 MHz (M1) |
| D2 | [S7 note](disc-model/s07-recording-limiter.md) | Digital silence is quoted as \|s\| ≤ 0.83 "(S6)"; S6 gives a bound of 0.78 (0.75 measured) |
| D3 | [A1 note](disc-model/a01-audio-input.md), parameter table | `A1.outside_run` reads "0 (declared)"; the register and the text read 21 of the file's own samples on each side |
| D4 | [E1 note](disc-model/e01-efm-input.md), parameter table | `E1.datum` is "(declared)" in the note and `sourced` in the register |
| D5 | [S11 note](disc-model/s11-optical-readout.md) | Verification gives "crosstalk within 2 % and the mean within 4e-4"; the accuracy section gives 1.3 % and 3 × 10⁻⁴. Hopkins 1979 and Bouwhuis et al. 1985 are listed as not yet read, yet the note uses the latter and secondary-sources.md lists it as read |
| D6 | [source-acquisition.md](disc-model/source-acquisition.md), item 10 | "PWM spectrum for a sinusoidal carrier … to be derived", although S6 derives it exactly ("The recorded waveform, exactly"). Item 7 says the crosstalk is "from the linear readout"; S11 now also models phase-pit crosstalk |
| D7 | [real-disc plan](real-disc-validation-plan.md), "What the model does not carry" | It says the model carries no analogue audio and no EFM; both are implemented |
| D8 | [HLD](../design/high-level-design.md) §3 | "the rest are planned" (every module is ticked); recording_signal_combiner "(EFM later)"; the pipeline row names only the analogue audio chain |
| D9 | [quick-start](../../docs/getting-started/quick-start.md) | The warning says the comparison with ld-decode is not implemented; the round trip is (HLD §6) |
| D10 | [metrics](ntsc-round-trip-metrics.md), "Phase-pit readout" | "No real capture's spectrum has yet shown how strong a real disc's replica is" predates Task 8.3's low-band measurement (R4) |
| D11 | [ld-decode-findings](ld-decode-findings.md), U2 | The "Points towards the decoder" bullet appears twice, with different text |
| D12 | [ld-decode-findings](ld-decode-findings.md), A2 | The text gives AU4 differences of "about 9 to 13 dB" and a reference THD+N with EFM of "−61 to −64 dB"; the table gives 6.6–8.9 dB on the discs with EFM, and −60.9 dB |

### Accepted deviations

Each is recorded with its decision or its bound and is not reopened by this
plan.

| Stage | Deviation | Record |
|-------|-----------|--------|
| E2 | Figure 23 as drawn: +0.509 dB passband peak (limit ±0.5 dB), −49.6 dB stop band (limit −50 dB) | Phase 3–4 decision; E2 note |
| A2 | Appendix B's silent points settled from US 4 376 916; θ_a after the high-pass | Phase 7 decisions; A2 note |
| A3, A4 | No pole in Figure 5 (≤ 0.043 dB at 24 kHz); f_II = 2 812 500 Hz; ideal oscillators | A3, A4 notes |
| S3 | Smooth target through the §9.1.7 points; the delay above 4.2 MHz held | S3 note |
| S4, S5, S7 | No clipper; ideal linear modulator; ideal limiter | S4, S5, S7 notes |
| S8 | Pure CLV, not stepped (−0.27 rad/s² against −0.32) | S8 note |
| S9 | Exact copy at the ideal setting; linear readout below Figure 18 for widths under about 0.69 µm (the phase-pit model meets it) | S9 note |
| S10 | Locked player, no tangential correction; §4.19.1 and §11.3.2 interpolated linearly between 55 and 145 mm; the §4.18.1/§4.19.1 tension is the standard's own | S10 note |
| S11 | Wavelength fixed at 632.8 nm; objective aberrations not modelled | S11 note |
| S1, S2, S14 | Exact conversions within their stated bounds | stage notes |

---

## Ground rules

The ground rules of the [modulation plan](ntsc-video-modulation-plan.md#ground-rules)
and the [real-disc plan](real-disc-validation-plan.md#ground-rules) apply
unchanged:

- the prediction is written first;
- captures are named by catalogue label only;
- the judge is the IEC reference demodulator, not ld-decode;
- a fit becomes a `calibrated` row only if it is checked on data it was not fitted to.

In addition:

- Each task closes outliers by ID. Closing one means editing the record that
  holds its evidence (stage note, register, metrics, findings) and this
  register's row. A closed row is removed here; the git history keeps it.
- A task that refutes its own hypothesis records the refutation and leaves
  the outlier open, with the next candidate.
- Where this plan runs a real-disc plan task, that task's acceptance applies
  as well as the outlier's.

---

## Phase 1 — Corrections

Errors that need no new data.

### Task 1.1 — EFM low-pass cutoff tolerance (M1, D1)

- Derive the tolerance from every §13.1.2 point that the nominal network
  meets, not from the 1.75 MHz point alone. The 2 MHz point puts the lower
  edge at 1.7497 MHz. The two points the network already misses (the
  passband peak and the stop band) are excluded, as accepted departures.
- Change `kEfmLowPassCutoffToleranceMhz`, the validator's message test, the
  E2 note's table and text, the register row `E2.lp_cutoff`, project-file
  docs and the EFM signal shaping page.
- Rerun the Task 8.2 low-cutoff edge at the new value, and record that the
  old 1.743 MHz run was out of tolerance.
- **Acceptance:**
  - `audio_efm_derivations.py lowpass-cutoff` reports every included point at both edges;
  - unit tests cover the new edges;
  - the metrics table carries the rerun.

### Task 1.2 — Programme EFM past the slice limit (M2)

- **Decided with the user: model it.** Where \|s\| ≥ 1, the carrier no
  longer crosses the slice level, so S7 records no edge there: the pit and
  the land on either side merge, as a real recorder would cut them. The
  run completes, and the merged edges are counted in the run summary.
- In the S7 note, before coding:
  - derive where the crossings vanish and reappear: \|s\| passing 1
    between two carrier extrema;
  - derive the changes to the edge budget, the root solver and the
    slice-branch logic, and their error at the transition;
  - replace the declared \|s\| < 0.999 limit (`S6.slice_limit`) with the
    bound the new solver needs. Keep a refusal only where the solver's
    accuracy cannot be held, and say where that is.
- Check against an independent recomputation of the crossings from φ and
  s (as S7's existing check does), including runs through \|s\| = 1.
- Rerun the six edges with audio and EFM, scored as in Task 8.2. Record the
  merged edges per run and their effect on BLER and AU4.
- **Acceptance:**
  - the six edges record, and their results are in the metrics document;
  - the independent check matches the solver to its stated budget through
    \|s\| = 1;
  - the S6 and S7 notes, register, signal-combination page,
    troubleshooting and HLD describe the new behaviour.

### Task 1.3 — Documentation inconsistencies (D2–D12)

- Correct each D row against its source: the code, the register, or the
  table the text summarises.
- **Acceptance:** each D row's two places agree; `mkdocs build --strict`
  and `doc_diagrams.py --check` pass.

### Task 1.4 — EFM run-in after a restart (P10)

- Give the round-trip programme a run-in of EFM after the data gap. Its
  length comes from the largest relock measured (2641 runs), with margin.
- **Acceptance:** EF4 and EF5 are confirmed on the four data discs, or a
  relock beyond the run-in is recorded in finding E1 with its length.

---

## Phase 2 — Mathematics without captures

### Task 2.1 — CX knee (M3)

- Recompute Figure B1 at the knee with `scripts/cx_model.py`, under each
  reading the patent leaves open: θ_a placement, the knee as a floor, and
  the rectifier scale.
- Read Figure B1's knee point again from the source scan, with its
  reading error.
- **Acceptance:** either a reading puts the knee within ±0.42 dB, and the A2
  note says which and why, or the 0.011 dB excess is shown to be within
  the figure's reading error, and the unit test checks the knee with that
  bound.

### Task 2.2 — Kernel DC mass under audio and EFM (M4)

- Compute the S11 kernel's error at the subcarrier and EFM spatial
  frequencies at 55 mm, 145 mm and on CLV, as levels in dB and as BLER-
  and AU4-relevant changes.
- Widen the window if any error exceeds a tenth of its threshold.
- **Acceptance:** the S11 note's flag is resolved, with the numbers.

### Task 2.3 — The real-disc plan's Phase 2 (M5, R5, G5)

- Carry out real-disc plan Tasks 2.1, 2.2, 2.3 and 2.5 as written, and
  finish Task 2.4 with Hopkins 1979 if it can be obtained.
- Add the Bouwhuis pp. 49–52 crosstalk case (1.67 µm pitch, 0.2 µm offset,
  comatic spot, −29 dB) to Task 2.4.
- **Acceptance:** each real-disc task's acceptance. For R5, the
  non-reproduced figures are either reproduced, or bounded by the RCWA
  result (Task 2.5) as a departure of the scalar model, with its size.

### Task 2.4 — Predictions for exposure, geometry, focus and tilt (P4, P5, P6, G6)

- Derive, before any run, the burst-referred chroma change for each Phase 8
  impairment through the full readout. Use the S11 transfer of the actual
  pit train, not the narrow-band estimate, and include the change of the
  mean (S13 capture mean).
- Apply it to the reference demodulator's reading, then to ld-decode's.
- Where the derivation still disagrees with the reference demodulator,
  bisect between the RF and the derivation: synthesise the same pit
  train's RF from the derivation and compare it sample by sample.
- **Acceptance:** for each of P4–P6, either the reference demodulator's
  change is predicted within 0.5 % (chroma) and 2 ns (delay), or the
  model's departure from its note is found and fixed (Model class). The
  decoder's reading is then triaged against a correct prediction.

### Task 2.5 — Chroma under noise with the reference demodulator (P7)

- Run the reference demodulator on the Phase 9 noise RFs and compute its
  A/B change in burst-referred chroma.
- Measure the burst-referred gain against a known burst under the same
  noise, from the noise statistics alone.
- **Acceptance:** U7 is attributed: either the reference shows the same
  fall, and the noise derivation is corrected to include it, or it does
  not, and U7 is a property of ld-decode's burst estimator, recorded in
  the findings.

### Task 2.6 — The audio floor with EFM (P9)

- Derive the AU4 floor with EFM in closed form: the EFM's cubic-term
  intermodulation into the subcarrier bands (S6), through the reference
  demodulator and de-emphasis, as a function of a_A and a_E.
- Predict the Task 8.2 level edges from it.
- **Acceptance:** the predicted floor matches the reference's −71.6 dB
  within 1 dB at nominal, and the level edges within 0.5 dB; the S6 note
  holds the derivation.

---

## Phase 3 — Subcarrier and EFM levels on real discs (R1, R2)

The difference has two parts:

- one that does not depend on radius (about −1 to −2.5 dB on every disc);
- one that grows towards the inner radius (−3.5 dB at 55 mm, −1.2 dB at
  96.3 mm on GGV1069).

A recording-level reference (G1, G2) can only move the first part. The
readout and the player (G3, G4) can move the second. The tasks separate
the two parts before fitting anything.

### Task 3.1 — The recorded level reference (G1, G2)

- Obtain Panter p. 542 (loan-only; see [source acquisition](disc-model/source-acquisition.md))
  and US 4,683,502's full text, and any recorder documentation for the
  §7.2.2 and §13.1.5 level settings and the Figure 25 detector.
- Derive the levels on D4 that each reading of "in the recorded frequency
  spectrum" gives: b(t) before the MTF (decision 5), the carrier before
  the limiter, and the read signal. Derive the same for the rms, peak and
  quasi-peak detectors behind Figure 25.
- **Acceptance:** a table of the level each reading gives against the
  prediction. Either one reading accounts for the radius-independent part
  of R1 and R2 on every disc, and decision 5 or 6 is reopened with the
  user, or none does, and the readings are recorded as excluded.

### Task 3.2 — Radius and player dependence of the levels (G3)

- Measure the subcarrier and EFM levels with `scripts/audio_efm_levels.py`
  at five or more radii on GGV1069 and on one CLV disc with EFM. Use every
  player the catalogue holds for that disc.
- Measure the carrier envelope slope at the same radii (real-disc Task
  3.2), so that the readout's ratio H(2.3–2.8 MHz)/H(8.1 MHz) is
  estimated from the capture itself.
- **Acceptance:**
  - the difference is decomposed into a constant, a term in the readout
    ratio, and a per-player term, each with a confidence interval;
  - the decomposition is checked on held-out radii;
  - the per-player term is compared with the LD-V4300D/LD-V4400
    difference of 0.6 dB.

### Task 3.3 — BLER on real discs (P2, P3)

- Decode the EFM of the Phase 8 real captures, and of every catalogued
  disc with EFM, with decode-orc. Record BLER against radius, and the
  capture's CNR measured as for S9.
- **Acceptance:** real discs' BLER against CNR is tabulated against the
  model's (P3). For P2, whether real discs at high CNR show the same
  video-sideband errors, or none.

### Task 3.4 — Products and the second harmonic (P1)

- Run real-disc plan Task 3.5 on the captures with audio. Measure the
  2f_c ± f_I and 2f_c ± f_II lines where the readout passes them (outer
  radius, CAV), and the carrier line's depth on programme EFM peaks.
- **Acceptance:** real-disc Task 3.5's acceptance. For P1, the products'
  level against the model's −26.1 dB within 3 dB, or an upper bound that
  excludes it.

### Task 3.5 — Fit or explain (R1, R2)

- With Tasks 3.1–3.4, either explain each part of the difference, or fit
  the remaining parameter(s) on part of the data. Admissible parameters are
  the recorded levels, the player's low-frequency response, and pit
  geometry against radius.
- Check any fit on held-out discs, radii and players, and on the video
  chroma (burst, VIRS and the 3.58 MHz multiburst). The NA-only fit failed
  that chroma check.
- **Acceptance:** Task 8.3's acceptance of the audio and EFM plan. Each
  difference is within ±1.5 dB, either by explanation or by a `calibrated`
  register row with its held-out residual.

---

## Phase 4 — Readout outliers on real discs

These tasks run the real-disc plan's Phase 1 and Phase 3 tasks, with the
outliers' acceptance added.

### Task 4.1 — Readout response against radius (R3, P8, G4, R7)

- Run real-disc plan Tasks 1.1–1.4 (catalogue, excerpts, line lock,
  spectral library), and then Task 3.2.
- Add pit width against radius as a fitted parameter. The candidates are
  constant, and the US 4,230,915 profile.
- Add the second-sideband test that separates extra FM deviation from a
  readout curvature (findings, "Through the IEC chain").
- **Acceptance:**
  - real-disc Task 3.2's acceptance;
  - R3 is explained by deviation, curvature or width against radius, or a
    `calibrated` row records it;
  - `S11.vlp830_equivalent_optics` is checked against this data, held out
    from its fit.

### Task 4.2 — The video replica (R4, P8, G5)

- Run real-disc plan Task 3.1 on the confirmed EFM-free discs.
- Include the line-rate structure measure from Task 8.3 (+1.5/+8.2 dB
  against the model's +11.2 dB).
- **Acceptance:** real-disc Task 3.1's acceptance; U8 and R4 are settled one
  of its three ways; HLD §7's replica question is closed.

### Task 4.3 — Crosstalk and noise (G7, G8, R5)

- Run real-disc plan Tasks 3.3 and 3.4.
- **Acceptance:** their acceptances. The S9 and S12 noise rows and the S11
  crosstalk rows become `calibrated` or `sourced`, or the model's values are
  shown within the measurement's interval.

### Task 4.4 — Time base, and the decoder-side items (G9, P11)

- Run real-disc plan Task 3.6 (time base per player).
- Search the catalogue's test-signal discs for one whose VITS chroma-luma
  timing or differential phase is known (U2, U4).
- **Acceptance:**
  - real-disc Task 3.6's acceptance;
  - for each of U1–U4, either real-disc evidence attributes it (Model or
    Decoder finding), or the finding records which disc would settle it
    and that none is held.

---

## Phase 5 — Sources and missing numbers

Acquisition and reading. Each item has a named outlier, or has a gap that
blocks one.

### Task 5.1 — Mastering and disc sources (G1, G2, G4, G5, G6, G12)

- In [source-acquisition.md](disc-model/source-acquisition.md)'s order,
  obtain and read:
  - Panter p. 542;
  - Dil & Wesdorp 1979;
  - Legierse 1987;
  - Jacobs 1978;
  - Pasman et al. 1985;
  - Hopkins 1979;
  - any recorder documentation.
- Raise the missing NTSC Figure 5 text (G12) with the
  analogue-video-specifications repository. Never edit the submodule.
- **Acceptance:** each source is read and its numbers entered in
  secondary-sources.md and the register, or recorded as unobtainable with
  where it was sought. Every G row it touches is updated.

### Task 5.2 — Player documentation (G3)

- Search for the PA0037 datasheet, LD-V4300D and LD-V4400 service manuals,
  and any other measured player RF response.
- **Acceptance:** the S12 open items are updated with what was found; any
  measured response becomes a profile, with the register row's status.

### Task 5.3 — The recorder aperture corrector (P4, G6)

- From Isailović §2.6 and any recorder documentation, derive the corrector's
  response and model it as an S8 option only if a source gives it.
- **Acceptance:** U5 is re-predicted with and without it (Task 2.4's
  method), or the S8 note records that no source gives the corrector's
  response.

### Task 5.4 — The capture chain (R6, G10, R7)

- Measure a second DomesdayDuplicator board's filter with a network
  analyser, if one is available.
- Read the DE0-Nano oscillator's part marking, or measure CLOCK_50.
- **Acceptance:** `S13.filter_fit` is checked on the second board, or held
  open with the request recorded; the clock row is sourced.

---

## Phase 6 — Close-out

### Task 6.1 — Register, notes and HLD

- For every outlier closed in Phases 1–5:
  - update the stage note, register, metrics and findings;
  - remove its row here.
- Update HLD §7.
- **Acceptance:** each row left in this register names its remaining
  evidence and what would settle it; HLD §7 and this register agree.

### Task 6.2 — Gaps not tied to an outlier (G11)

- Decide with the user which gaps to model next: dropouts (S9), time-base
  harmonics (S10), and capture non-idealities (S13). Write each as a plan of
  its own; this plan does not implement them.
- **Acceptance:** each is either planned or recorded as a declared ideal.

### Task 6.3 — Rerun and documentation

- Rerun the video baselines, the audio and EFM baselines and the Phase 8
  sets with every change made, and compare them with the recorded results.
- Update TESTING.md and the user docs for every behaviour change.
- **Acceptance:**
  - no previously confirmed row is refuted without an explanation;
  - `mkdocs build --strict`, `doc_diagrams.py --check` and all tests pass.
