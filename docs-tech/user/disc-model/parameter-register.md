# Parameter register

Every value the disc model uses, with its source. A constant in the code
without a row here fails review (plan, "No unexplained formulas").

**Status:**

- `sourced`: taken from a cited document;
- `derived`: computed from sourced values, with the derivation in the stage note;
- `declared`: a modelling decision, with its reason and error bound in the stage note;
- `calibrated`: fitted to named measured data, with the method in the stage note;
- `unsourced-ideal`: no source yet, so the stage uses its ideal behaviour and the row is an open item;
- `open`: to be set by a named plan task.

**Project key:** the YAML key path, `fixed` for a value the model does not
expose, or `—` for a limit used only in validation or later phases.

IEC references are IEC 60857-1986 unless marked otherwise. "Amd" means an
amendment to it.

**PAL rows.** The rows without a suffix are NTSC's (IEC 60857), the values
the stages use on NTSC runs. Where IEC 60856 (PAL) gives a different value,
tolerance or source, a row with the same ID and the suffix `(PAL)` follows
at the end of the stage's table; a quantity that exists only on PAL has a
`(PAL)` row with no NTSC row. A row with no `(PAL)` row has the same value
and tolerance on both standards, under the corresponding IEC 60856 clause
or figure, as checked in the stage note's `PAL (IEC 60856)` section. PAL
rows cite IEC 60856 explicitly. The video rows (S1–S5 and S7–S14) and the
analogue audio rows (A1–A4, `S6.analogue_level` and `S6.a_A`) and the EFM
rows (E1, E2, `S6.efm_level`, `S6.a_E`, `S6.efm_reference` and
`S6.exclusive_inputs`) are implemented ([PAL plan](../pal-parity-plan.md)
Phases 3–5). Their status is that of the value's source, as for NTSC rows. PAL video levels are in mV (blanking 0, white
700, sync tip −300), NTSC's in IRE (plan Task 1.5, decision 1).

## Project-level keys

| ID | Name | Value | Tolerance | Unit | Source | Status | Project key |
|----|------|-------|-----------|------|--------|--------|-------------|
| P.name | Project name | — | — | — | videosynth convention | declared | `project.name` |
| P.version | Project version | — | — | — | videosynth convention | declared | `project.version` |
| P.description | Description | — | — | — | videosynth convention | declared | `project.description` |
| P.taps | Diagnostic taps | none | — | — | Plan, ground rules | declared | `diagnostics.taps` (and its entries' `stage`, `path`, `first_frame`, `frame_count`) |
| P.allow | Out-of-tolerance list | empty | — | — | Plan Task 1.6 decision | declared | `allow_out_of_tolerance` |
| P.mode | Output mode | `disc` | — | — | Plan, carrier diagnostic | declared | `output.mode` |
| P.rf_path | RF file | — | — | — | [S14](s14-rf-sample-writer.md) | declared | `output.rf_path` |

## S1 — CVBS input

| ID | Name | Value | Tolerance | Unit | Source | Status | Project key |
|----|------|-------|-----------|------|--------|--------|-------------|
| S1.video_path | Input recording | — | — | — | [S1](s01-cvbs-input.md) | declared | `input.video_path` |
| S1.first_frame | First frame | 0 | — | frame | [S1](s01-cvbs-input.md) | declared | `input.first_frame` |
| S1.frame_count | Frame count | all | — | frames | [S1](s01-cvbs-input.md) | declared | `input.frame_count` |
| S1.fh | Line frequency | 4.5 × 10⁶ / 286 = 15 734.265… | exact | Hz | SMPTE 170M-2004 | sourced | fixed |
| S1.fsc | Colour subcarrier | 455/2 · fH = 3 579 545.45… | exact | Hz | SMPTE 170M-2004 | sourced | fixed |
| S1.sample_rate | Input sample rate | 4 fsc = 14 318 181.81… | exact | Hz | CVBS spec `NTSC` preset | sourced | fixed |
| S1.frame_rate | Frame rate | fH / 525 = 30000/1001 | exact | Hz | SMPTE 170M-2004 | sourced | fixed |
| S1.line_samples | Samples per line | 910 | exact | — | CVBS spec `NTSC` preset | sourced | fixed |
| S1.blanking_code | Blanking level | 240 | exact (no `.meta` key overrides it) | 10-bit | SMPTE 244M-2003 §4.2.1 | sourced | fixed |
| S1.white_code | White level | 800 | exact (no `.meta` key overrides it) | 10-bit | SMPTE 244M-2003 §4.2.1 | sourced | fixed |
| S1.ire_scale | IRE scale | 100 IRE = white − blanking | exact | IRE | §9.1.6 note | sourced | fixed |
| S1.h_origin | 0H to stored sample 0 | 57/90 | exact | sample | CVBS spec, NTSC stored line alignment | sourced | fixed |
| S1.fh (PAL) | Line frequency | 15 625 | exact | Hz | CVBS spec `PAL` preset | sourced | fixed |
| S1.fsc (PAL) | Colour subcarrier | (1135/4 + 1/625) · fH = 4 433 618.75 | exact | Hz | CVBS spec `PAL` preset | sourced | fixed |
| S1.sample_rate (PAL) | Input sample rate | 4 fsc = 709 379/625 · fH = 17 734 475 | exact | Hz | CVBS spec `PAL` preset | sourced | fixed |
| S1.frame_rate (PAL) | Frame rate | fH / 625 = 25 | exact | Hz | CVBS spec `PAL` preset | sourced | fixed |
| S1.line_samples (PAL) | Samples per line | no whole number: 1135.0064 on average (non-orthogonal lattice; the sync edge moves 4/625 sample per line) | exact | — | CVBS spec `PAL` preset; [S1](s01-cvbs-input.md#pal-iec-60856) | derived | fixed |
| S1.frame_samples (PAL) | Samples per frame | 709 379 (1 418 758 bytes); S1 reads blocks by sample count | exact | — | CVBS spec `PAL` preset | sourced | fixed |
| S1.blanking_code (PAL) | Blanking level | 256 | exact | 10-bit | EBU Tech. 3280-E, through the CVBS spec `PAL` preset | sourced | fixed |
| S1.white_code (PAL) | White level | 844 | exact | 10-bit | EBU Tech. 3280-E, through the CVBS spec `PAL` preset | sourced | fixed |
| S1.level_unit (PAL) | Video level unit (NTSC: S1.ire_scale) | mV: blanking 0, white 700, sync tip −300 (code 4); mV = (v − 256) · 25/21 | exact (within 2 × 10⁻¹³ mV for \|mV\| < 1024) | mV | Plan Task 1.5, decision 1; IEC 60856 §9.2.2, §9.2.3 (% = 30 + mV/10) | declared (decided with the user) | fixed |
| S1.h_origin (PAL) | 0H to stored sample 0 | ½, at frame line 1 only: sample n at t = (n + ½)/4fsc | exact | sample | CVBS spec `PAL` preset (EBU Tech. 3280-E §1.2) | sourced | fixed |
| S1.pilot_burst (PAL) | Pilot burst | carried in the input from videosynth: 240 fH on sync, 600 mV p-p about −300 mV (trough −600 mV, code −248); S1 neither adds nor checks it | 540–660 mV p-p (±10 %) | mV | IEC 60856 §9.1.1, §9.1.2, Figures 6, 6a | sourced | fixed |
| S1.encodings (PAL) | Accepted sample encodings | `CVBS_U10_4FSC` and `CVBS_S16_4FSC` only; `CVBS_U16_4FSC` and `CVBS_TPG21_4FSC` are rejected (they clip the pilot trough at code −248 to sync) | — | — | IEC 60856 §9.1.2; CVBS spec sample-encoding presets; [S1](s01-cvbs-input.md#pal-iec-60856) | declared (decided with the user) | fixed |

## S2 — Video rate converter

| ID | Name | Value | Tolerance | Unit | Source | Status | Project key |
|----|------|-------|-----------|------|--------|--------|-------------|
| S2.modelling_rate | Modelling rate `Fm` | 24 fsc = 6 × 4fsc = 945/11 MHz ≈ 85 909 091 | exact | Hz | [S2](s02-video-rate-converter.md): cubic Hermite phase error ≤ 1.45 ps against the 4 ps budget | derived | fixed |
| S2.kernel | Interpolation kernel | Kaiser-windowed sinc, cut-off 2fsc, ±20 input samples, β = 9; each phase scaled to unit DC gain | measured: ≤ 0.0005 dB, ≤ 0.08 ns to 6 MHz; images ≥ 91.5 dB down | — | [S2](s02-video-rate-converter.md) | declared | fixed |
| S2.passband_error | Allowed interpolation error | ≤ 0.01 dB, ≤ 0.1 ns, 0–6 MHz | — | — | [S2](s02-video-rate-converter.md) (a tenth of S3's ±0.1 dB, a fifth of S4's 0.05 dB) | derived | fixed |
| S2.modelling_rate (PAL) | Modelling rate `Fm` | 6 × 4fsc = 106 406 850 (4 256 274 per frame; phases u_m = (m − 3)/6) | exact | Hz | [S2](s02-video-rate-converter.md#pal-iec-60856): cubic Hermite phase error ≤ 1.49 ps, 57 % of the PAL 2.6 ps budget; plan Task 1.5, decision 2 | derived (decided with the user) | fixed |
| S2.kernel (PAL) | Interpolation kernel | NTSC's, unchanged, on 6 PAL phases | computed: ≤ 0.0003 dB, ≤ 0.016 ns to 6 MHz; images ≥ 96.8 dB down from 11.73 MHz | — | [S2](s02-video-rate-converter.md#pal-iec-60856) | declared | fixed |

## S3 — Group-delay pre-distortion

| ID | Name | Value | Tolerance | Unit | Source | Status | Project key |
|----|------|-------|-----------|------|--------|--------|-------------|
| S3.enabled | Pre-distortion applied | `true` | `false` is out of tolerance | — | §9.1.7 "shall" | sourced | `group_delay_predistorter.enabled` |
| S3.delay_points | Delay table, relative to 0.5 MHz | 0.5: 0; 2: −15; 3: −45; 3.58: −80; 4: −135; 4.2: −200 | ±15 at 2, 3, 3.58; ±30 at 4; ±50 at 4.2 | MHz: ns | §9.1.7, Figure 8 (Amd 2 replacement) | sourced | `group_delay_predistorter.delay_ns` |
| S3.magnitude | Magnitude response | flat | ±0.1 dB to 4.2 MHz | dB | §9.1.7 (delay only) | declared | fixed |
| S3.target_curve | Delay between table points | monotone cubic (Fritsch–Butland) through (0, 0) and the table, held beyond the last point | inside the Figure 8 band | ns | [S3](s03-group-delay-predistorter.md) | declared | fixed |
| S3.filter_taps | Filter length | 48 taps at 4fsc spacing (3.28 µs) | — | — | [S3](s03-group-delay-predistorter.md) | declared | fixed |
| S3.design_band | Least-squares fit | 0–6.8 MHz, 10 kHz grid; weight 1 to the last table point, 0.1 above; ridge 10⁻⁶ | — | — | [S3](s03-group-delay-predistorter.md) | declared | fixed |
| S3.bulk_delay | Removed constant delay | the filter span's centre, rounded to whole Fm periods (150 = 1 746.03 ns for the §9.1.7 table) | exact | — | [S3](s03-group-delay-predistorter.md) | derived | fixed |
| S3.enabled (PAL) | Pre-distortion applied | `true` | `false` is out of tolerance | — | IEC 60856 §9.1.6 "shall" | sourced | `group_delay_predistorter.enabled` |
| S3.delay_points (PAL) | Delay table, relative to 0.5 MHz | 0.5: 0; 2: −10; 3: −35; 4: −85; 4.43: −135; 4.8: −200 | ±15 at 2, 3; ±20 at 4, 4.43; ±50 at 4.8 | MHz: ns | IEC 60856 §9.1.6, Figure 11 (unchanged by Amendments 1 and 2) | sourced | `group_delay_predistorter.delay_ns` |
| S3.magnitude (PAL) | Magnitude response | flat | ±0.1 dB to 5.5 MHz (the PAL video band) | dB | IEC 60856 §9.1.6 (delay only); plan Task 1.5, decision 3 | declared | fixed |
| S3.filter_taps (PAL) | Filter length | 58 taps at 4fsc spacing (3.21 µs, NTSC's span) | — | — | [S3](s03-group-delay-predistorter.md#pal-iec-60856) | declared | fixed |
| S3.design_band (PAL) | Least-squares fit | 0–8.4 MHz (0.95 × 2fsc), 10 kHz grid; weight 1 to 5.5 MHz, 0.1 above; ridge 10⁻⁶ | — | — | [S3](s03-group-delay-predistorter.md#pal-iec-60856) | declared | fixed |
| S3.bulk_delay (PAL) | Removed constant delay | 182 Fm periods = 1 710.42 ns for the §9.1.6 table | exact | — | [S3](s03-group-delay-predistorter.md#pal-iec-60856) | derived | fixed |

## S4 — Video pre-emphasis

| ID | Name | Value | Tolerance | Unit | Source | Status | Project key |
|----|------|-------|-----------|------|--------|--------|-------------|
| S4.t1 | Zero time constant t₁ | 320 | ±8 | ns | §9.2.4, Figure 9 | sourced | `video_pre_emphasis.t1_ns` |
| S4.t2 | Pole time constant t₂ | 120 | ±2 | ns | §9.2.4, Figure 9 | sourced | `video_pre_emphasis.t2_ns` |
| S4.hf_gain | High-frequency gain | t₁/t₂ = 2.667 (+8.52 dB) | from t₁, t₂ | — | [S4](s04-video-pre-emphasis.md) | derived | fixed |
| S4.clipper | Overshoot clipping | none | — | — | Plan Task 1.6 decision | declared | fixed |
| S4.discretisation | Discrete filter | bilinear transform at Fm, no pre-warping, high-pass form with DC gain exactly 1 | measured ≤ 0.0055 dB, 0.1–6 MHz | — | [S4](s04-video-pre-emphasis.md) | declared | fixed |
| S4.t1 (PAL) | Zero time constant t₁ | 400 | ±8 | ns | IEC 60856 §9.2.4, Figure 12 | sourced | `video_pre_emphasis.t1_ns` |
| S4.t2 (PAL) | Pole time constant t₂ | 100 | ±2 | ns | IEC 60856 §9.2.4, Figure 12 | sourced | `video_pre_emphasis.t2_ns` |
| S4.hf_gain (PAL) | High-frequency gain | t₁/t₂ = 4 (+12.04 dB); 3.703 at 3.75 MHz | from t₁, t₂ (3.843–4.163 over the tolerances) | — | [S4](s04-video-pre-emphasis.md#pal-iec-60856) | derived | fixed |
| S4.discretisation (PAL) | Discrete filter | NTSC's, at PAL Fm | computed ≤ 0.0056 dB, 0.1–6 MHz | — | [S4](s04-video-pre-emphasis.md#pal-iec-60856) | declared | fixed |

## S5 — FM phase modulator

| ID | Name | Value | Tolerance | Unit | Source | Status | Project key |
|----|------|-------|-----------|------|--------|--------|-------------|
| S5.polarity | Modulation polarity | positive (white highest) | — | — | §9.2.1, §9.2.3 | sourced | fixed |
| S5.blanking_frequency | Carrier at blanking | 8 100 000 | ±50 000 | Hz | §9.2.2 | sourced | `fm_phase_modulator.blanking_hz` |
| S5.deviation | Sync tip → white deviation | 1 700 000 | ±35 000 | Hz | §9.2.3 | sourced | `fm_phase_modulator.deviation_hz` |
| S5.deviation_span | Span of the deviation | 140 (−40 to +100) | exact | IRE | §9.2.3 | sourced | fixed |
| S5.slope | Frequency per IRE | 1.7 MHz / 140 = 12 142.857 | from S5.deviation | Hz/IRE | [S5](s05-fm-phase-modulator.md) | derived | fixed |
| S5.initial_phase | Initial phase φ₀ | 0 | — | rad | [S5](s05-fm-phase-modulator.md) | declared | `fm_phase_modulator.initial_phase_rad` |
| S5.integration_rule | Phase integration over one Fm interval | (11, −93, 802, 802, −93, 11)/1440 on samples m−2 … m+3 | response error ≤ 2.2 × 10⁻⁵ to 6 MHz | — | [S5](s05-fm-phase-modulator.md) | derived | fixed |
| S5.phase_interpolant | φ between samples | cubic Hermite on φ and 2πf | ≤ 1.1 × 10⁻⁴ rad (S2 bound) | — | [S5](s05-fm-phase-modulator.md), [S2](s02-video-rate-converter.md) | declared | fixed |
| S5.blanking_frequency (PAL) | Carrier at blanking | 7 100 000 | ±50 000 | Hz | IEC 60856 §9.2.2 | sourced | `fm_phase_modulator.blanking_hz` |
| S5.deviation (PAL) | Blanking → white deviation | 800 000 | ±20 000 | Hz | IEC 60856 §9.2.3 | sourced | `fm_phase_modulator.deviation_hz` (its span follows the standard: sync tip → white on NTSC, blanking → white on PAL) |
| S5.deviation_span (PAL) | Span of the deviation | 700 (0 to 700) | exact | mV | IEC 60856 §9.2.3 | sourced | fixed |
| S5.slope (PAL) | Frequency per mV | 800 kHz / 700 = 8/7 kHz = 1 142.857 | from S5.deviation (PAL) | Hz/mV | [S5](s05-fm-phase-modulator.md#pal-iec-60856); plan Task 1.5, decision 1 | derived | fixed |

## A1 — Audio input

| ID | Name | Value | Tolerance | Unit | Source | Status | Project key |
|----|------|-------|-----------|------|--------|--------|-------------|
| A1.audio_pair | Channel pair recorded | none (no analogue audio) | — | — | [A1](a01-audio-input.md); HLD §2.2 | declared | `input.audio_pair` |
| A1.sample_rate | Audio sample rate | 48 000, synchronous (8008 per 5 frames) | exact | Hz | CVBS spec, audio data | sourced | fixed |
| A1.full_scale | Full scale | ±2²³ codes = ±1.0 | exact | — | [A1](a01-audio-input.md), decision 1 | declared | fixed |
| A1.time_origin | Time of WAV sample m | (57/90)/4fsc + (m − 8008F/5)/48 000 | exact | s | CVBS spec audio–video synchronisation; [S1](s01-cvbs-input.md) | derived | fixed |
| A1.outside_run | Samples outside the run | the file's own, 21 on each side (`kAudioContextSamples`, the A3 half-width + 1); 0 beyond the end of the file | — | — | [A1](a01-audio-input.md) | declared | fixed |
| A1.sample_rate (PAL) | Audio sample rate | 48 000, synchronous (1920 per frame) | exact | Hz | CVBS spec, audio data | sourced | fixed |
| A1.time_origin (PAL) | Time of WAV sample m | (1/2)/4fsc + (m − 1920F)/48 000 | exact | s | CVBS spec audio–video synchronisation; [S1](s01-cvbs-input.md#pal-iec-60856), [A1](a01-audio-input.md#pal-iec-60856) | derived | fixed |

## A2 — Audio compressor

| ID | Name | Value | Tolerance | Unit | Source | Status | Project key |
|----|------|-------|-----------|------|--------|--------|-------------|
| A2.enabled | CX compression | off | — | — | §8.4 ("may"); decision 7 | declared | `audio_compressor.enabled` |
| A2.mode | Control paths | stereo (one shared path, Figure B2); bilingual: one per channel (Figure B3) | — | — | Appendix B, Figures B2, B3; Amd 2 Figure B.3 | sourced | `audio_compressor.mode` |
| A2.high_pass | Control-path high-pass, first order | 500 | ±5 % | Hz | Appendix B, B2 1) | sourced | fixed |
| A2.fast_attack | Fast attack | 1 | ±5 % | ms | B2 3); US 4 376 916 | sourced | fixed |
| A2.fast_release | Fast release | 10 | ±5 % | ms | B2 3); US 4 376 916 | sourced | fixed |
| A2.slow_attack | Slow attack, on the common capacitor | 30 | ±5 % | ms | B2 4); US 4 376 916 | sourced | fixed |
| A2.slow_release | Slow release, on the common capacitor | 200 | ±5 % | ms | B2 4); US 4 376 916 | sourced | fixed |
| A2.integrator | Integrator, on the common capacitor | 2 | ±5 % | s | B2 4); US 4 376 916 | sourced | fixed |
| A2.slow_threshold | Slow blocks act beyond, as a diode offset | 0.26 V_CR | ±10 % | — | B2 5); US 4 376 916 (diode drop) | sourced | fixed |
| A2.compensator_decay | Attack compensator decay | 30 | ±5 % | ms | B2 6); US 4 376 916 | sourced | fixed |
| A2.compensator_threshold | Attack compensator acts beyond, on the high-passed fast output | 0.52 V_CR | ±10 % | — | B2 6); applied after the high-pass per US 4 376 916 | sourced (placement declared) | fixed |
| A2.v_cr | V_CR, the control voltage at ±40 kHz | 0.4 of the 0 dB reference | — | — | B2 5) | sourced | fixed |
| A2.knee | Threshold (knee), a floor on the rectifier output | 0.08 of the 0 dB reference (8 kHz of 100 kHz) | — | — | Figure B1; US 4 376 916 | sourced | fixed |
| A2.reference | 0 dB | 100 % modulation at 1 kHz = full scale | — | — | Figure B1; decision 1 | sourced | fixed |
| A2.stereo_combine | Stereo rectifiers combined | the larger of the two | — | — | US 4 376 916 | sourced | fixed |
| A2.rectifier_scale | Rectifier scale k | 1/0.786201: 1/mean(F) for a unit 1 kHz output | — | — | [A2](a02-audio-compressor.md), "Calibration of k" | derived | fixed |
| A2.start | State at WAV sample 0 | at rest: every state at the knee, high-pass at 0 | — | — | [A2](a02-audio-compressor.md) | declared | fixed |
| A2.sub_steps | Control-path steps per 48 kHz sample | 8 (explicit exponential integration) | within 1.2 % of the continuous system at a +40 dB step; 0.001 dB steady | — | [A2](a02-audio-compressor.md), "Error bound" | declared | fixed |
| A2.output_grid | Output rounding | nearest 2⁻²³ | ≤ 2⁻²⁴ of full scale | — | [A2](a02-audio-compressor.md) (A3's exact prefix sum) | declared | fixed |

## A3 — Audio pre-emphasis

| ID | Name | Value | Tolerance | Unit | Source | Status | Project key |
|----|------|-------|-----------|------|--------|--------|-------------|
| A3.t1 | Pre-emphasis time constant t₁ | 75 | ±1.5 | µs | §8.3, Figure 5 (value and tolerance; the printed figure, [A3](a03-audio-pre-emphasis.md#sources)); Isailović §1.9.1 and Bögels 1976 agree (75 µs) | sourced | `audio_pre_emphasis.t1_us` |
| A3.kernel | Interpolation kernel | Kaiser-windowed sinc, β = 10.4, half-width 20 samples, normalised to Σκ = 1; held as a degree-13 polynomial per interval | within 7.8 × 10⁻⁶ of flat to 20 kHz, images ≤ −102.8 dB from 28 kHz; polynomials within 7 × 10⁻¹⁵ | — | [A3](a03-audio-pre-emphasis.md); Kaiser 1974 (β from a scan, see the note) | declared | fixed |
| A3.integral | X in the phase pair | exact 64-bit prefix sum of the codes plus 2W kernel-integral terms | exact sum | — | [A3](a03-audio-pre-emphasis.md) | derived | fixed |
| A3.pole | Pole above the audio band | none | ≤ 0.043 dB at 24 kHz for any pole ≥ 240 kHz | — | [A3](a03-audio-pre-emphasis.md) | declared | fixed |
| A3.t1 (PAL) | Pre-emphasis time constant t₁ | 75 | ±1.5 | µs | IEC 60856 §8.3, Figure 5 (value and tolerance) | sourced | `audio_pre_emphasis.t1_us` |

## A4 — Audio subcarrier modulator

| ID | Name | Value | Tolerance | Unit | Source | Status | Project key |
|----|------|-------|-----------|------|--------|--------|-------------|
| A4.f1 | Channel I subcarrier | 146.25 fH = 2 301 136.36… | exact | Hz | §8 | sourced | fixed |
| A4.f2 | Channel II subcarrier | 178.75 fH = 2 812 500 (the standard's "2 812 499" is a rounding) | exact | Hz | §8 | sourced | fixed |
| A4.deviation | Deviation at full scale (100 %) | 100 | — | kHz | §8.1; decision 1 | sourced | `audio_subcarrier_modulator.deviation_khz_at_full_scale` |
| A4.peak_limit | Peak deviation | < 150 | — | kHz | §8.1; decision 2 | sourced | — (checked on the programme, reported under `audio_subcarrier_modulator.deviation_khz_at_full_scale`) |
| A4.polarity | Modulation polarity | positive | `negative` out of tolerance with EFM | — | Amd 2 §13.5 with EFM; without EFM §8.2 allows either polarity and `positive` is decision 3 | sourced (with EFM), declared (without) | `audio_subcarrier_modulator.polarity` |
| A4.initial_phase | θ_I(0), θ_II(0) | 0 | — | rad | [A4](a04-audio-subcarrier-modulator.md) | declared | fixed |
| A4.validator_grid | Over-deviation scan | 16 × 48 kHz; A4 rechecks every Fm sample | 0.48 % between grid points | — | [A4](a04-audio-subcarrier-modulator.md) | declared | fixed |
| A4.f1 (PAL) | Channel I subcarrier | 43.75 fH = 683 593.75; f/Fm = 109 375/17 025 096 | exact | Hz | IEC 60856 §8 | sourced | fixed |
| A4.f2 (PAL) | Channel II subcarrier | 68.25 fH = 1 066 406.25; f/Fm = 56 875/5 675 032 | exact | Hz | IEC 60856 §8 | sourced | fixed |
| A4.polarity (PAL) | Modulation polarity | positive | `negative` is within tolerance: IEC 60856 Amd 2 has no counterpart of IEC 60857 Amd 2 §13.5, and a PAL run with analogue audio has no EFM | — | IEC 60856 §8.2 allows either; `positive` is decision 3 | declared | `audio_subcarrier_modulator.polarity` |

## E1 — EFM input

| ID | Name | Value | Tolerance | Unit | Source | Status | Project key |
|----|------|-------|-----------|------|--------|--------|-------------|
| E1.efm_path | EFM t-value file | none (no EFM) | — | — | [E1](e01-efm-input.md) | declared | `input.efm_path` |
| E1.sample_rate | EFM audio sample rate Fs | 7007/2500 fH = 44 100 | exact | Hz | Amd 2 §13.2 | sourced | fixed |
| E1.bit_rate | Channel bit rate | 98 Fs = (343 343/1250) fH = 4 321 800 | exact | bit/s | Amd 2 §13.2; IEC 60908 | derived | fixed |
| E1.frame_bits | Channel bits per EFM frame | 588 | exact | bits | IEC 60908 | sourced | fixed |
| E1.frame_samples_44k | 44.1 kHz samples per video frame | 1472 (odd frame numbers) / 1471 (even, and 23, 47, 71), 147 147 per 100 frames | exact | samples | videosynth HLD, `.efm` timing contract rule 2 (pinned) | sourced | fixed |
| E1.datum | Channel bit 0 | at video frame 0's first stored sample | — | — | videosynth HLD, `.efm` timing contract (pinned); CVBS audio–video rule | sourced | fixed |
| E1.first_run_level | NRZ level of the first run of each stretch | +1 | — | — | [E1](e01-efm-input.md) | declared | fixed |
| E1.sample_rate (PAL) | EFM audio sample rate Fs | 1764/625 fH = 44 100 | exact | Hz | IEC 60856 Amd 2 §13.2 | sourced | fixed |
| E1.bit_rate (PAL) | Channel bit rate | 98 Fs = (172 872/625) fH = 4 321 800; f_bit/Fm = 28 812/709 379 | exact | bit/s | IEC 60856 Amd 2 §13.2; IEC 60908 | derived | fixed |
| E1.frame_samples_44k (PAL) | 44.1 kHz samples per video frame | 1764 in every frame (294 EFM frames, 172 872 channel bits; A_k = 294k) | exact | samples | videosynth HLD, `.efm` timing contract (pinned `5d5e5a6`) | sourced | fixed |
| E1.datum (PAL) | Channel bit 0 | at video frame 0's first stored sample, (1/2)/4fsc = 3/Fm after 0H | — | — | videosynth HLD, `.efm` timing contract (pinned); CVBS audio–video rule | sourced | fixed |

## E2 — EFM signal shaper

| ID | Name | Value | Tolerance | Unit | Source | Status | Project key |
|----|------|-------|-----------|------|--------|--------|-------------|
| E2.lowpass | Low-pass and group-delay pre-distortion | Figure 23 netlist as drawn, 1 Ω, k = 1 | §13.1.2 table (meets it within +0.009 dB passband and 0.4 dB stop band) | — | Amd 2 §13.1.2, Figure 23; [E2](e02-efm-signal-shaper.md) | sourced | fixed |
| E2.lowpass_normalisation | Frequency of the table's ω = 1 | 1.7302 (whole filter −3 dB at F_c = 1.75 MHz) | — | MHz | Amd 2 §13.1.2, Figure 23; [E2](e02-efm-signal-shaper.md) | derived | fixed |
| E2.lp_cutoff | Low-pass cutoff: the frequency the nominal network's −3 dB point moves to when the network is scaled | 1.75 | 1.7497–1.7578 (every §13.1.2 point the nominal network meets: 2 MHz at −26 ± 2 dB sets the lower edge, 1.75 MHz at −3 ± 0.5 dB the upper) | MHz | Amd 2 §13.1.2; the tolerance derived in [E2](e02-efm-signal-shaper.md), "Cutoff tolerance" | sourced (tolerance derived) | `efm_signal_shaper.low_pass_cutoff_mhz` |
| E2.hp_t1 | High-pass time constant | 75 | ±5 | µs | Amd 2 Figure 24 | sourced | `efm_signal_shaper.high_pass_t1_us` |
| E2.pe_t2 | Pre-emphasis pole | 5 | ±0.1 | µs | Amd 2 Figure 24 | sourced; cross-checked by Immink, Hoogendijk & Kahlman 1983 pp. 546–547 (30 kHz, 500 kHz, 23 dB) | `efm_signal_shaper.pre_emphasis_t2_us` |
| E2.pe_t3 | Pre-emphasis zero | 318 | ±6 | ns | Amd 2 Figure 24 | sourced | `efm_signal_shaper.pre_emphasis_t3_ns` |
| E2.propagation | Discretisation | exact modal propagation (13 modes of H_E's partial fractions) between events on the 1/(18 865·Fm) grid | rounding, about 10⁻¹⁴ in e | — | [E2](e02-efm-signal-shaper.md) | declared | fixed |
| E2.allpass_model | All-pass sections | constant-resistance, from each section's series coil and bridge (type A: T, C9; type B: L9, C17) | 7 × 10⁻⁵ in H against the drawn four-digit duals | — | [E2](e02-efm-signal-shaper.md) | declared | fixed |
| E2.lead_in | Where the filters start | at rest 40 slowest time constants before t = 0 (3 ms at t₁ = 75 µs) | transient e⁻⁴⁰ | — | [E2](e02-efm-signal-shaper.md); decided with the user | declared | fixed |
| E2.lowpass (PAL) | Low-pass and group-delay pre-distortion | IEC 60856 Amd 2 Figure 24 netlist: all 41 values equal to IEC 60857 Amd 2 Figure 23's (the same plate, IEC 434/97); high-pass and pre-emphasis in Figure 25 (IEC 60857 Amd 2 Figure 24) | IEC 60856 Amd 2 §13.1.2, the same table | — | IEC 60856 Amd 2 §13.1.2, Figures 24, 25; [E2](e02-efm-signal-shaper.md#pal-iec-60856) | sourced | fixed |
| E2.propagation (PAL) | Discretisation | as NTSC, on the 1/(28 812·Fm) grid (0.326 ps) | rounding | — | [E2](e02-efm-signal-shaper.md#pal-iec-60856) | declared | fixed |

## S6 — Recording signal combiner

| ID | Name | Value | Tolerance | Unit | Source | Status | Project key |
|----|------|-------|-----------|------|--------|--------|-------------|
| S6.slice_level | Slice level *s* | −[a_A(cos θ_I + cos θ_II) + a_E·e]; 0 with neither input | exact | — | [S6](s06-recording-signal-combiner.md); Amd 2 Figure 22 | derived | fixed |
| S6.analogue_level | Audio subcarrier level | −26; −30 on a run with EFM (decision 4) | ±1 | dB re carrier | §7.2.2; Amd 2 §13.4 | sourced | `recording_signal_combiner.analogue_level_db` |
| S6.efm_level | EFM level | −27 | ±1 | dB re carrier, 30 kHz RBW at 400–500 kHz | Amd 2 §13.1.5, Figure 25 | sourced | `recording_signal_combiner.efm_level_db` |
| S6.a_A | Subcarrier amplitude in the slice level | solved for `analogue_level_db`: 0.099367 (−26 dB), 0.063025 (−30 dB) without EFM; 0.059260 at −30 dB with −27 dB EFM; at most 0.4995, −9.25 dB, without EFM | solve to 10⁻¹⁴ | — | [S6](s06-recording-signal-combiner.md); Task 4.4 recomputes with EFM | derived | fixed |
| S6.a_E | EFM amplitude in the slice level | solved with a_A for `efm_level_db`: 1.836891 (−27 dB, −30 dB analogue), 1.843791 (−27 dB, no analogue audio); 1.947 first order | solve to 10⁻¹³ | — | [S6](s06-recording-signal-combiner.md#levels-with-efm) | derived | fixed |
| S6.efm_reference | Reference digital-silence statistics | P_RBW = 1.052320 × 10⁻³ at 446 kHz; \|e\| in 64 equal-probability bins (peak 0.359, rms 0.130) | — | — | `scripts/audio_efm_derivations.py efm-statistics` on `ntsc_efm_digital_silence_videosynth.yaml`; [S6](s06-recording-signal-combiner.md#levels-with-efm) | derived | fixed |
| S6.efm_gain_model | EFM gain through arcsin | G = E[x_E·arcsin x]/E[x_E²] (projection) | 0.006 dB against an exact time-domain computation | — | [S6](s06-recording-signal-combiner.md#levels-with-efm) | derived | fixed |
| S6.level_reference | Where a level is measured | line ratio on D4, carrier in the same spectrum | — | — | Decision 5; Philips Tech. Rev. 33 (1973) p. 182 ("10 : 2 : 1" before limiting, "20 : 2 : 1 after"); US 4,683,502 (set at one tenth before the limiter, 6 dB lower after); Bouwhuis et al. 1985 pp. 55, 233 (ε = 0.10, −20 dB, in the drive; −26 dB below the unmodulated carrier); Isailović 1987 p. 236 ("6 dB higher before limiting") ([S6](s06-recording-signal-combiner.md)) | sourced | fixed |
| S6.efm_detector | EFM level reading | 30 kHz Gaussian RBW, rms power, peak over 400–500 kHz | — | — | Amd 2 Figure 25; [S6](s06-recording-signal-combiner.md). The detector is unstated; rms kept by the user after Phase 3 (outliers plan, accepted deviations). A peak or quasi-peak reading would record the EFM 2.2–2.5 dB lower (outliers plan R2); Immink, Hoogendijk & Kahlman 1983 (EFM "approximately -22 dB"), Bouwhuis et al. 1985 and the patents do not state it | declared | fixed |
| S6.slice_limit | Largest \|s\| the level calibration admits | < 0.999 on the reference statistics (2a_A + a_E·max\|e\|); not a run-time limit, since S7 cuts past the peak | — | — | [S6](s06-recording-signal-combiner.md), "Bound on \|s\|" | declared | fixed |
| S6.analogue_level (PAL) | Audio subcarrier level | −26; not recorded with EFM | ±1 | dB re carrier | IEC 60856 §7.2.2; IEC 60856 Amd 2 §13.4 | sourced | `recording_signal_combiner.analogue_level_db` |
| S6.efm_level (PAL) | EFM level | −27 | ±1 | dB re carrier, 30 kHz RBW at 400–500 kHz | IEC 60856 Amd 2 §13.1.5, Figure 26 | sourced | `recording_signal_combiner.efm_level_db` |
| S6.a_A (PAL) | Subcarrier amplitude in the slice level | 0.099367 (−26 dB), NTSC's solve; checked at PAL frequencies (−26.0000 dB) | solve to 10⁻¹⁴ | — | [S6](s06-recording-signal-combiner.md#pal-iec-60856) | derived | fixed |
| S6.a_E (PAL) | EFM amplitude in the slice level | EFM alone: 1.835808 (−27 dB; G = 1.024486, C = 0.970471); on the cut pit pattern −27.0147 dB | solve to 10⁻¹³ | — | [S6](s06-recording-signal-combiner.md#pal-iec-60856), on S6.efm_reference (PAL) | derived | fixed |
| S6.efm_reference (PAL) | Reference digital-silence statistics | P_RBW = 1.062501 × 10⁻³ at 446 kHz; \|e\| in 64 equal-probability bins (peak 0.3593, rms 0.12999), from a PAL digital-silence stream. NTSC's cannot be reused: on the PAL stream it records the EFM 0.042 dB high, outside the ±0.02 dB acceptance | — | — | `scripts/audio_efm_derivations.py efm-statistics` on `pal_efm_digital_silence_videosynth.yaml`, committed as the PAL constants of `ReferenceEfmStatisticsFor`; [S6](s06-recording-signal-combiner.md#pal-iec-60856) | derived | fixed |
| S6.exclusive_inputs (PAL) | Analogue audio or EFM | never both: `input.audio_pair` with `input.efm_path` is a validation error that `allow_out_of_tolerance` cannot waive | — | — | IEC 60856 Amd 2 §13.4 (status code 0010, Appendix C) | sourced | `input.audio_pair`, `input.efm_path` |

## S7 — Recording limiter

| ID | Name | Value | Tolerance | Unit | Source | Status | Project key |
|----|------|-------|-----------|------|--------|--------|-------------|
| S7.edge_budget | Edge-time error budget (S2 + S5 + S7) | 4 | — | ps | [S7](s07-recording-limiter.md): δf = 2f²δt ≤ 0.1 IRE at 12.15 MHz | derived | fixed |
| S7.pit_polarity | Pit half-cycle | cos φ > s | — | — | [S7](s07-recording-limiter.md) | declared | fixed |
| S7.root_solver | Edge solver | Newton in the interval bracket, bisection fallback; stops at a step of 2ε in u or 64 iterations | < 10⁻²³ s | — | [S7](s07-recording-limiter.md) | derived | fixed |
| S7.slice_branches | Edges with a slice level | φ = kπ + arccos(±s); monotone while \|s′\|/√(1 − s²) < φ′, bounded per interval; s Hermite on (s, s′), split at EFM transitions | ≤ 0.1 ps added (0.013 ps measured with the subcarriers) | — | [S7](s07-recording-limiter.md) | derived | fixed |
| S7.monotone_slope_ratio | Largest end slope of a monotone Hermite segment, relative to its secant | 3 | — | — | Fritsch & Carlson 1980; [S7](s07-recording-limiter.md) | sourced | fixed |
| S7.vanished_crossing | Cut past the carrier's peak | Where the branch check fails, the cut is the sign of cos φ − s, split at its turns (bounded per piece); a half-cycle whose pit or land never forms is counted as vanished, and its neighbours merge | edge δt ≤ 2δs/(\|F′\| + √(F′² + 2\|F″\|δs)): within 4 ps except at features shorter than 0.33 ns, worst 36 ps | — | [S7](s07-recording-limiter.md), "Past the carrier's peak" | derived (decided with the user) | fixed |
| S7.edge_budget (PAL) | Edge-time error budget (S2 + S5 + S7) | 2.6 | — | ps | [S7](s07-recording-limiter.md#pal-iec-60856): δf = 2f²δt ≤ 0.7 mV (800 Hz) at 12.36 MHz, a tenth of the ±7 mV PAL level threshold, with Fm = 6 × 4fsc (plan Task 1.5) | derived (decided with the user) | fixed |
| S7.vanished_crossing (PAL) | Cut past the carrier's peak | as NTSC, bounded at the 5.39 MHz pilot-burst trough | within 2.6 ps except at features shorter than 0.42 ns, worst 33 ps | — | [S7](s07-recording-limiter.md#pal-iec-60856) | derived | fixed |

## S8 — Disc cutter

| ID | Name | Value | Tolerance | Unit | Source | Status | Project key |
|----|------|-------|-----------|------|--------|--------|-------------|
| S8.format | Disc format | required | `cav`, `clv` | — | §4.7.1, §4.7.2 | sourced | `disc_cutter.format` |
| S8.start_radius | Radius at the first frame | required | range 41.5–150; the programme must end ≤ 145 (`S8.programme_area`) | mm | §4.2, §4.5.2, §4.10–4.12 | sourced | `disc_cutter.start_radius_mm` |
| S8.track_pitch | Track pitch | required (examples: 1.6667) | 1.4–2.0 | µm | §4.15; example value derived in [S8](s08-disc-cutter.md) | sourced | `disc_cutter.track_pitch_um` |
| S8.linear_velocity | CLV linear velocity | required for CLV | 10.1–11.4 | m/s | §4.7.2 | sourced | `disc_cutter.linear_velocity_m_s` |
| S8.cav_rotation | CAV rotation | 1 revolution per frame | exact | — | §4.7.1 | sourced | fixed |
| S8.clv_acceleration_limit | CLV angular acceleration | ≥ −0.32 | — | rad/s² | §4.7.3, Figure 19 | sourced | — |
| S8.rotation_sense | Rotation seen from read side | anticlockwise | — | — | §4.6 | sourced | fixed |
| S8.edge_profile | Cut edge profile | `perfect_step`; `gaussian_spot`: the threshold contour of a Gaussian spot's exposure on the track centre | — | — | [S8](s08-disc-cutter.md); form: Isailović 1985 App. 2.2 (exposure contour); one threshold, centre line, constant exposure (declared) | declared | `disc_cutter.exposure_model` |
| S8.cutting_spot | Cutting spot FWHM | 0.6 | sweep 0.3–0.8 | µm | BBC RD 1986/01 §3.6 "effective spot size … about 0.6 µm", read as FWHM (declared reading); Legierse & Pasman 1989 p. 170: Airy spot, NA 0.6 at 457.9 nm, line-spread FWHM 0.38 µm (computed) | sourced | `disc_cutter.cutting_spot_fwhm_um` |
| S8.exposure_threshold | Resist threshold | 0.5 of a long pit's exposure | — | — | US 4,456,914 ("one-half of the peak intensity is equal to the threshold") | sourced | `disc_cutter.exposure_threshold` |
| S8.aperture_corrector | Recorder aperture corrector | `none` (ideal); `cosine`: P_eq = max(0, P − k(P(x − d) + P(x + d) − 1)), d = τv, k = 4πσ²f_c²/v², f_c = 1/(4τ) | k < θ < 1 − k, k < ½ | — | US 4,616,356 (Optical Disc Corp.): gain the inverse of the recording lens MTF, linear-phase cosine equaliser, slope varied with speed, average intensity kept; US 4,225,873: half-power bias; Isailović §2.6 (aim only); strength matched to the spot's MTF slope at f_c (declared reading), clipped at 0 ([S8](s08-disc-cutter.md#aperture-corrector-aperture_corrector-cosine)) | sourced | `disc_cutter.aperture_corrector` |
| S8.corrector_delay | Corrector delay τ | 33 | 10–100 | ns | US 4,616,356: "a delay line having a period of approximately 33 ns" for an NTSC carrier of about 8 MHz | sourced | `disc_cutter.aperture_corrector_delay_ns` |
| S8.exposure_reach | Exposure truncation | Φ replaced by its step beyond ±8σ (1 − Φ < 7·10⁻¹⁶); Φ tabulated at ≈ 2 nm, Hermite | crossing error < 2·10⁻¹⁵ m | — | [S8](s08-disc-cutter.md) | declared | fixed |
| S8.length_bias | Pit length bias | 0 at `perfect_step`; with `gaussian_spot`, 2σ·Φ⁻¹(1 − θ) for long pits (0 at θ = ½) | acceptance bound ≈ ±0.13 µm at 55 mm, 8.1 MHz (40–60 % duty cycle) | m | [S8](s08-disc-cutter.md); Isailović 1985 §2.3.1.2, §2.3.1.6 | derived | fixed |
| S8.cav_rotation (PAL) | CAV rotation | 1 revolution per frame = 25 rev/s | exact | — | IEC 60856 §4.7.1 | sourced | fixed |
| S8.linear_velocity (PAL) | CLV linear velocity | required for CLV | 8.4–9.5 | m/s | IEC 60856 §4.7.2 (Figure 20) | sourced | `disc_cutter.linear_velocity_m_s` |
| S8.corrector_delay (PAL) | Corrector delay τ | 37.65 (33 × 81/71 = 37.648: the phase of 33 ns at 8.1 MHz, at the 7.1 MHz blanking carrier) | 10–100 | ns | Plan Task 1.5, decision 4; US 4,616,356 gives the NTSC value only | declared (decided with the user) | `disc_cutter.aperture_corrector_delay_ns` |
| S8.length_bias (PAL) | Pit length bias | as NTSC | acceptance bound ≈ ±0.12 µm at 55 mm, 7.1 MHz | m | [S8](s08-disc-cutter.md#pal-iec-60856) | derived | fixed |
| S8.programme_area | Programme frames of the run | every frame | the programme from ≥ 55 mm (§4.11) to ≤ 145 mm (§4.12); the lead-out ≥ 2 mm (§4.14); the lead-in up to the programme | frames | §4.10–4.14, IEC 60856 the same; [S8](s08-disc-cutter.md#programme-area); [plan](../playback-events-plan.md) D5 (decided with the user) | sourced | `disc_cutter.first_programme_frame`, `disc_cutter.last_programme_frame` |

## S9 — Disc replicator

| ID | Name | Value | Tolerance | Unit | Source | Status | Project key |
|----|------|-------|-----------|------|--------|--------|-------------|
| S9.copy | Replication fidelity along the track | exact copy | — | — | [S9](s09-disc-replicator.md); BBC §3.7; Isailović 1985 §2.5 (ideal is exact reproduction; departures unquantified) | unsourced-ideal | fixed |
| S9.substrate_index | Substrate refractive index | 1.525 (design point) | Figure 1a region | — | §5.1, Figure 1a | sourced | fixed |
| S9.substrate_thickness | Protective layer thickness | 1.225 (design point) | Figure 1a region | mm | §4.1.1, Figure 1a | sourced | fixed |
| S9.reflectivity | Reflectivity | ≥ 70 | — | % | §5.3 | sourced | — |
| S9.pit_geometry | Pit cross-section | not represented (stripes) unless `pit_width_um` is set | — | — | [S9](s09-disc-replicator.md) | declared | `disc_replicator` |
| S9.pit_width | Width at half depth | required with geometry | 0.4–0.8 in the sources; predicted HFMI inside Figure 18 | µm | PTR 33 (0.8), PTR 39 and US 4,500,392 (0.6), PTR 40/42 (0.4); Legierse & Pasman 1989 Fig. 3 SEM, 0.53 ± 0.05 top width on a replica (0.41 at half depth with 45° walls); conflicting, so no default. On GGV1069 a width falling with radius (US 4,230,915: 0.8 → 0.5 µm) fits the readout within 0.01 dB of a constant width ([metrics](../ntsc-round-trip-metrics.md#readout-outliers-on-real-discs-outliers-plan-phase-4)) | sourced (range) | `disc_replicator.pit_width_um` |
| S9.pit_depth_optimum | Pit depth for maximum readout modulation | λ/(4n) = 103.74 | — | nm | Isailović 1985 §2.3.1.3, with S11.wavelength and S9.substrate_index | derived | default of `disc_replicator.pit_depth_nm` |
| S9.pit_depth | Master pit depth | λ/(4n) | 0.12 µm in production (PTR 39, 40; Legierse & Pasman 1989 p. 161, set by the resist thickness) | nm | [S9](s09-disc-replicator.md) | derived | `disc_replicator.pit_depth_nm` |
| S9.depth_transfer | Pressed / master depth | 1 | 0.72–0.96 for CD moulding (Hougum 1996, analogous) | — | [S9](s09-disc-replicator.md) | unsourced-ideal | `disc_replicator.depth_transfer` |
| S9.wall_angle | Wall angle from the normal | 0 | design 45–50°, acceptable 30–65° (US 4,230,915) | deg | [S9](s09-disc-replicator.md) | unsourced-ideal | `disc_replicator.wall_angle_deg` |
| S9.depth_contrast | Pit contrast from depth | m = (1 − cos φ)/2, φ = 4πnd/λ; wall contrast (1 − cos φf)/(1 − cos φ) | — | — | [S9](s09-disc-replicator.md): linear term of the reflected field, normalised to m = 1 at λ/(4n) | derived | fixed |
| S9.wall_symmetrisation | Along-track wall kernel | symmetric part of r′ | edge shift ≤ 16 nm (65°, 72 % depth); 0 at λ/(4n) | — | [S9](s09-disc-replicator.md) | declared | fixed |
| S9.noise_cnr | Surface noise, as carrier-to-noise ratio in 30 kHz of the reference carrier | none (noiseless) | typical discs 58–63 (Badger & Allen 1982); predicted video SNR ≥ 30 dB (§12.2.2). Measured on captures, additive part: 60.9–69.2 dB (GGV1069 55–96 mm on four players, rising 6.5 dB with radius; Bambi CLV 96 mm), a check, not a calibration ([metrics](../ntsc-round-trip-metrics.md#readout-outliers-on-real-discs-outliers-plan-phase-4)) | dB | [S9](s09-disc-replicator.md), Surface noise | sourced (range) | `disc_replicator.noise_cnr_db` |
| S9.noise_reference | Reference of the noise keys | ideal disc's carrier (m = 1, stripes, §11 optics) at 802 pits/mm read at 10.1 m/s, A = 0.13571; noise in 30 kHz | — | — | §12.3.1, §4.7.2; Amd 2 §13.1.5 Figure 25 (RBW 30 kHz); bandwidth of Badger & Allen inferred | declared | fixed |
| S9.noise_model | Surface noise model | isotropic 2-D white roughness, Gaussian, fixed to the disc, read linearly: P(ν) = ρ·R(ν), R = ∫\|H₂\|² dν_y | Not confirmed on GGV1069: every capture adds a phase-only noise of 0.3–0.9 times the additive density on an unmodulated carrier (0.9–1.8 on VITS lines); Bambi shows none; accepted as a deviation by the user ([metrics](../ntsc-round-trip-metrics.md#readout-outliers-on-real-discs-outliers-plan-phase-4)) | — | [S9](s09-disc-replicator.md); Isailović 1985 §6.3, §6.5; BBC Fig. 9(f) | declared | fixed |
| S9.seed | Surface-noise seed | 0 | — | — | Plan Phase 9 | declared | `disc_replicator.seed` |
| S9.video_snr_band | Predicted video SNR | 0–4.2 MHz, unweighted, de-emphasised (S4), flat receiver, 100 IRE signal | — | — | [S9](s09-disc-replicator.md); SMPTE 170M (4.2 MHz) | declared | — |
| S9.video_snr_limit | Video signal-to-noise ratio at blanking | ≥ 30, unweighted | — | dB | §12.2.2 | sourced | — |
| S9.dropout_length_limit | Maximum dropout length | 100 | — | µs | §12.2.1 | sourced | — |
| S9.defect_spot_density | Spot defects per cm² | 10 (median capture) | 0–3 800 on 97 NTSC captures (quartiles 2 and 28); none on GGV1011 | cm⁻² | [metrics](../ntsc-round-trip-metrics.md#dropouts-on-real-discs-hld-open-points-plan-task-11) | declared (decided with the user) | `disc_replicator.defects.spots.density_per_cm2` |
| S9.defect_spot_size_law | Spot length along the track | exponential, b = 0.25 µm⁻¹, 1–50 µm | median 3.9 µm, 10th–90th percentile 2.2–7.5 µm; exponential best on 7 of 12 discs, `a·e^(−b√x)` on 5, `a/x²` on none; Isailović §6.6 | µm | [metrics](../ntsc-round-trip-metrics.md#dropouts-on-real-discs-hld-open-points-plan-task-11); Isailović 1985 §6.6 | declared (decided with the user) | `disc_replicator.defects.spots.size_*` |
| S9.defect_spot_aspect | Spot width across over length along the track | 0.3–1.0 | 70 % of spots on one track, 18 % on two | — | [metrics](../ntsc-round-trip-metrics.md#dropouts-on-real-discs-hld-open-points-plan-task-11) | declared (decided with the user) | `disc_replicator.defects.spots.aspect_ratio` |
| S9.defect_depth | Defect depth δ | 0.75–1.0 | measured 0.73–1.0, censored below about 0.75 | — | [metrics](../ntsc-round-trip-metrics.md#dropouts-on-real-discs-hld-open-points-plan-task-11) | declared (decided with the user) | `disc_replicator.defects.*.depth` |
| S9.defect_modulation_share | Share of spots (and of scratches) that are modulation losses (D2), drawn per defect | 0 (a reflectivity loss) | not measurable on captures (player polarity and low-frequency gain unknown) | — | [metrics](../ntsc-round-trip-metrics.md#dropouts-on-real-discs-hld-open-points-plan-task-11) | declared (decided with the user) | `disc_replicator.defects.spots.modulation_share`, `…scratches.modulation_share` |
| S9.defect_defocused | Defocused defects: density, diameter, distance from the layer | 0 per cm²; 130–680 µm; 0.2–1.2 mm | none on most discs, up to 1 200 per cm² on damaged ones; distance from the edge with the §11 optics | — | [metrics](../ntsc-round-trip-metrics.md#dropouts-on-real-discs-hld-open-points-plan-task-11) | declared (decided with the user) | `disc_replicator.defects.defocused.*` |
| S9.defect_scratches | Scratches per disc side (a mean over 55–145 mm), length, width, angle to the track, depth | 0; 0.5–5 mm; 2–20 µm; 10–60°; 0.75–1.0 | none crossing many tracks in the captures; the ranges declared | — | [metrics](../ntsc-round-trip-metrics.md#dropouts-on-real-discs-hld-open-points-plan-task-11) | declared (decided with the user) | `disc_replicator.defects.scratches.*` |
| S9.defect_cells | Defect map cells and generator | rings of 1 mm, ⌈2π·r_mid/1 mm⌉ sectors; SplitMix64 addressed by seed, class, cell and draw; Poisson counts; positions, ranges and sizes as in the note | the map independent of the run, block size, threads and host | — | [S9](s09-disc-replicator.md), Disc defects | declared | `disc_replicator.defects.seed` |
| S9.defect_bound | Longest dropout a defect may cause (D4) | 100 µs over the largest chord: spot size_max; scratch width_max / sin(angle_min); defocused diameter_max + 2·ρ_f(distance_max), at the run's slowest speed | error unless in `allow_out_of_tolerance` | µs | §12.2.1 (IEC 60856 §12.2.1) | sourced | — |
| S9.defect_truth | Dropout truth | `<name>.dropouts.meta`, CVBS dropout extension user_version 5, input 4fsc samples from cutting time, severity = depth % (100 for a modulation loss) | — | — | [S9](s09-disc-replicator.md), Disc defects; CVBS format specification | declared | fixed |
| S9.defect_rot | Laser rot (D7): cells of the defect map rotted with probability `coverage`; a rotted cell adds surface noise at the local key k(r) = cnr_db + cnr_db_per_mm·(r − 55 mm) and keeps 10^(−L/20) of the reflectivity, L = max(0, loss_db + loss_db_per_mm·(r − 55 mm)); spans to the truth's `ld_creator_truth_span`, class `rot` | absent; with `rot`: coverage 1, k 68.5 dB, −0.204 dB/mm, L 0 dB, +0.032 dB/mm | key 20–100 dB and loss 0–40 dB over 55–145 mm; slopes ±2 dB/mm. Calibrated on Dragon's Lair 1983 disc B against discs A and C: key points within 2.5 dB of the line, loss growth residuals ±0.7 dB; loss at 55 mm not measurable (declared 0) | —, dB, dB/mm | [S9](s09-disc-replicator.md), Laser rot; [plan](../signal-loss-and-artefacts-plan.md) D7, Task 2.4; [findings](../ld-decode-findings.md#capture-artefacts) | calibrated | `disc_replicator.defects.rot.*` |
| S9.noise_reference (PAL) | Reference of the noise keys | NTSC's, unchanged (standard-neutral): one key is one disc surface on both standards. A PAL disc's blanking carrier at 802 pits/mm (8.853 m/s) reads the key − 0.57 dB | — | — | [S9](s09-disc-replicator.md#pal-iec-60856); decided with the user | declared (decided with the user) | fixed |
| S9.video_snr_band (PAL) | Predicted video SNR | 0–5.5 MHz, unweighted, Figure 12 de-emphasis, flat receiver, 700 mV (800 kHz) signal on the 7.1 MHz carrier; also the S11 video band | — | — | [S9](s09-disc-replicator.md#pal-iec-60856), [S11](s11-optical-readout.md#pal-iec-60856); System I, plan Task 1.5, decision 3 | declared (decided with the user) | — |

## S10 — Playback mechanics

| ID | Name | Value | Tolerance | Unit | Source | Status | Project key |
|----|------|-------|-----------|------|--------|--------|-------------|
| S10.lock | Playback time = recording time | exact (ideal) | — | — | [S10](s10-playback-mechanics.md) | declared | fixed |
| S10.player_model | Player with impairments | spindle at nominal angular velocity, no tangential correction, perfect radial tracking | — | — | [S10](s10-playback-mechanics.md); §4.18, §4.19 measurement condition (decision confirmed with the user) | declared | fixed |
| S10.eccentricity | Track centre to spindle axis | 0 | 2e ≤ 160 µm (§4.18.1) and §4.19.1 (51.78 µm at 55 mm CAV) | µm | [S10](s10-playback-mechanics.md): law of sines | derived | `playback_mechanics.eccentricity_um` |
| S10.eccentricity_captured | Eccentricity of real players, as captured | 17.6–69.5 µm, median 56.6 µm (eccentric part, fitted at two radii per capture), over 10 CAV captures on eight players: GGV1069 on LD-V4300D unit 1 (2019, 2020, 2025), LD-V4400 and CLD-V2800; Super Don Quix-ote on LD-V4300D Banana1 and CLD-V2600; Pyramid Patrol on LD-V4300D Banana1 and SolidSnake; Time Traveler disc B on LD-V8000. Per excerpt up to 88 µm (CLD-V2800). On PAL, GGV1011 (player not recorded) reads 22.8 and 15.4 µm on its two sides, two clampings ([PAL metrics](../pal-round-trip-metrics.md#ggv1011-plan-task-93)) | radius-independent residual within ±2.6 µs p-p; one disc on one player reads 69.5, 55.1 and 36.6 µm in three clampings | µm | `scripts/line_lock.py`, `scripts/timebase_spectrum.py`; [metrics](../ntsc-round-trip-metrics.md#readout-outliers-on-real-discs-outliers-plan-phase-4) | calibrated | `playback_mechanics.eccentricity_um` (the default stays 0, the declared ideal; beyond 51.78 µm needs `allow_out_of_tolerance`) |
| S10.eccentricity_phase | Disc angle of the offset at t = 0 | 0 | — | deg | [S10](s10-playback-mechanics.md) | declared | `playback_mechanics.eccentricity_phase_deg` |
| S10.time_base_error | Sinusoidal time-base error | 0 µs p-p at 30 Hz, phase 0 | §4.19.1 | µs p-p, Hz, deg | [S10](s10-playback-mechanics.md#time-base-spectrum) | declared | `playback_mechanics.time_base.sinusoid.us_pp`, `.hz`, `.phase_deg` |
| S10.rotation_harmonics | Time-base error at orders of the rotation rate, each linear in radius | none | §4.19.1 (weighted with the rest, checked every mm); 0–50 µs p-p and ±1 µs p-p per mm per order, orders 1–10 (declared). Measured (Task 4.1): the fundamental's fixed-rate part is a speed error δ at the rotation rate, 1.7–6.7 × 10⁻⁴ on LD-V4300D unit 1, none on vidtuningfork2's player; 2nd harmonic 0.07–0.72 µs p-p, rising with r on four of GGV1069's five captures (0.004–0.009 µs per mm); 3rd–10th ≤ 0.69 µs ([metrics](../ntsc-round-trip-metrics.md#the-time-base-spectrum-hld-open-points-plan-task-41)) | µs p-p, µs p-p per mm, deg | [S10](s10-playback-mechanics.md#time-base-spectrum); phase from frame line 1 | declared | `playback_mechanics.time_base.rotation_harmonics[].order`, `.us_pp`, `.us_pp_per_mm`, `.phase_deg` |
| S10.wander | Servo wander: 64 lines equal in log f, density ∝ f^−α | 0 ns rms; 0.5–30 Hz, α = 2, seed 0 | §4.19.1 as 2√2 × the weighted rms; 0–5000 ns rms, α 0–4 (declared). Measured: 24–1400 ns rms in 0.5–30 Hz, α 0.7–3.3 (median 2.1); one disc and player can differ by 10× between excerpts | ns rms, Hz, — | [S10](s10-playback-mechanics.md#time-base-spectrum) | declared | `playback_mechanics.time_base.wander.ns_rms`, `.low_hz`, `.high_hz`, `.slope`, `.seed` |
| S10.speed_offset | Constant spindle-speed offset and its linear drift | 0 ppm, 0 ppm/s | \|ε\| + \|d\|·T ≤ 100 ppm over the run (declared); not counted in §4.19.1. Measured: −6.8 to +8.0 ppm (spindle and capture clock together), drift ≤ 1 ppm/s away from seeks | ppm, ppm/s | [S10](s10-playback-mechanics.md#time-base-spectrum) | declared | `playback_mechanics.time_base.speed_offset_ppm`, `.speed_drift_ppm_per_s` |
| S10.profile (LD-V4300D unit 1) | Time-base profile fitted on GGV1069 2019 | order 1 3.82 µs p-p (δ 3.60 × 10⁻⁴); order 2 0.273 + 0.0092 µs per mm; orders 3–7 ≤ 0.19 µs; wander 85 ns, α 1.95; offset −3.4 ppm | Held out on eight sets: δ holds on GGV1069's other clampings (+7 %, +13 %, within 9°) but not on three of the six other sides; the 2nd harmonic, wander and offset fail across clampings and discs ([metrics](../ntsc-round-trip-metrics.md#player-profiles-hld-open-points-plan-task-44)) | µs p-p, ns, ppm | captures | declared | `playback_mechanics.time_base` |
| S10.profile (LD-V4400, CLD-V2800) | Time-base profiles fitted on alternate radii of one GGV1069 capture each | LD-V4400: order 1 3.50 µs, order 2 0.418 + 0.0088 µs per mm, wander 49 ns, α 2.13, +1.2 ppm. CLD-V2800: order 1 2.41 µs, order 2 0.617 − 0.0021 µs per mm, wander 28 ns, α 0.59, +3.3 ppm | Every component holds on the other radii of the same capture; no other disc or clamping to hold out, so not calibrated as a player ([metrics](../ntsc-round-trip-metrics.md#player-profiles-hld-open-points-plan-task-44)) | µs p-p, ns, ppm | captures | declared | `playback_mechanics.time_base` |
| S10.profile (LD-V4300D Banana1) | Time-base profile fitted on Super Don Quix-ote | order 1 1.16 µs (δ 1.09 × 10⁻⁴), order 2 0.153 + 0.0034 µs per mm, wander 452 ns, α 2.41, +6.0 ppm | δ (+141 %) and the wander fail on Pyramid Patrol; the wander and orders 3–10 on The Great Pyramid ([metrics](../ntsc-round-trip-metrics.md#player-profiles-hld-open-points-plan-task-44)) | µs p-p, ns, ppm | captures | declared | `playback_mechanics.time_base` |
| S10.time_base_weighting | §4.19.1 reading | deterministic components weighted by (corner/f)² above the corner and added; the wander as 2√2 × its weighted rms; speed offset and drift not counted; limit and corner linear in radius between 55 and 145 mm; checked at the run's ends and at every whole mm between when harmonics are set; summed rate modulation < 0.5 | — | — | [S10](s10-playback-mechanics.md#time-base-spectrum) | declared | — |
| S10.focus_error | Static focus error in the substrate | 0 | §11.3.2 (linear in radius for CAV, declared) | µm | [S10](s10-playback-mechanics.md) | declared | `playback_mechanics.focus_error_um` |
| S10.tilt | Static radial and tangential tilt | 0, 0 | total ≤ 10 mrad (§11.3.1) | mrad | [S10](s10-playback-mechanics.md) | declared | `playback_mechanics.radial_tilt_mrad`, `.tangential_tilt_mrad` |
| S10.tracking_offset | Static offset of the spot from the track centre, positive outward | 0 | no IEC limit; at most half the track pitch (declared) | µm | [S10](s10-playback-mechanics.md), Tracking offset | declared | `playback_mechanics.tracking_offset_um` |
| S10.playback | The player's start and track jumps | none: one forward read of the run | commanded jumps on CAV only, at a field's start; unintended jumps at any time, CAV or CLV; every read within the run; the jump instantaneous (declared) | frames, fields, s, tracks | [S10](s10-playback-mechanics.md#playback-events); BBC RD 1986/01 §1.1 (jumps in the field blanking); IEC 60857 and IEC 60856 introduction (no still pictures on CLV); [plan](../playback-events-plan.md) D1–D4 (decided with the user) | declared | `playback_mechanics.playback`: `start_frame`, `start_field`, `start_offset_us`, `field_count`, `jumps[].kind`, `jumps[].field`, `jumps[].time_s`, `jumps[].tracks`, `jumps[].repeat`, `jumps[].every_fields`, `jumps[].every_s` |
| S10.crossing | A jump's crossing: duration T and the residual offset r it lands with; the path q_a + (q_b − q_a)·S(s), S a trapezoid of cross-track speed accelerating over a = 0.01 of T and braking over b = 0.15 of it, peak v = 1/(1 − a/2 − b/2) | 0 µs, 0 µm (instantaneous, onto the centre) | T 0–100 ms; a commanded one-track jump's T within the field blanking (`S10.field_blanking_limit`); \|r\| ≤ 1 µm and half the pitch. Shape fitted to 2 024 crossings of 86 captures (rate first/middle 0.99, last/middle 0.78); their T ≈ 1.278 ms + 59.5 µs per track | µs, µm | [S10](s10-playback-mechanics.md#loss-of-tracking); VP415 service guide, "Radial" (loop opened, mirror thrown by course pulses); [plan](../signal-loss-and-artefacts-plan.md) D1, Task 2.1; [findings](../ld-decode-findings.md#capture-artefacts) | calibrated (shape); T and r keyed | `playback_mechanics.playback.jumps[].crossing_us`, `.residual_um` |
| S10.open_loop | A span with the tracking loop open: the spot holds its radius, q = q_a + R(t′_a) − R(t′), R = e·cos α + √(r² − e²·sin² α); the loop then closes on the nearest track | none | 1 µs–10 s; within the playback, not overlapping another event | s, ms | [S10](s10-playback-mechanics.md#loss-of-tracking): from S8's spiral and the eccentricity; [plan](../signal-loss-and-artefacts-plan.md) D2 | derived | `playback_mechanics.playback.open_loop[].time_s`, `.duration_ms` |
| S10.tracking_servo | The tracking loop's settling from a residual: second-order response, damping ζ and natural frequency ω_n; settled at an envelope of 0.1 nm | ζ = 0.35, ω_n = 250 rad/s | ζ 0.05–0.95, ω_n 10–10000 rad/s (declared) | —, rad/s | Isailović 1985 §3.7.3; [S10](s10-playback-mechanics.md#loss-of-tracking) | sourced | `playback_mechanics.playback.tracking_servo.damping`, `.natural_frequency_rad_s` |
| S10.start_up | The player's start: focus path from z₀ at rate ż with the disc at s₀ of nominal speed and the offset held at 0; run-up s₀ + (1 − s₀)·f(x) over T_r with the loop open, f even acceleration for k = 0.85 of T_r then even deceleration (c = 2/(1 + k)); then the loop closes on the nearest track | none (the run starts at speed, in focus, on track) | s₀ 0.05–0.99, z₀ ±100 µm, ż 0.001–100 µm/ms, T_r 1 ms–20 s; the static focus error within S11's focus limit; first of the events. Run-up shape fitted to 78 captures' starts (0.1 → 0.9 of nominal in 1.34 / 5.59 / 9.15 s, 10th / 50th / 90th percentile); focus timing not resolved by the captures | —, µm, µm/ms, ms | [S10](s10-playback-mechanics.md#start-up); VP415 service guide, "Start-up sequence" and "Motor control: three regimes" (the order; no speed against time); [plan](../signal-loss-and-artefacts-plan.md) D3, D4, Task 2.1; [findings](../ld-decode-findings.md#capture-artefacts) | calibrated (run-up shape); focus path declared | `playback_mechanics.playback.start_up.speed_fraction`, `.focus_start_um`, `.focus_rate_um_per_ms`, `.run_up_ms` |
| S10.field_blanking_limit | Field-blanking interval, the bound on a commanded one-track crossing (multi-track jumps take longer on the captures) | 20H + 1.5 µs (1272.6 µs) | — | µs | ITU-R BT.1700 Table 2 item j (M) | sourced | — |
| S10.newton_inverse | Inverse of the impaired trajectory | Newton from the locked inverse; stop at 4·10⁻¹⁶ of τ or 8 steps | — | — | [S10](s10-playback-mechanics.md) | declared | fixed |
| S10.radial_deviation_limit | Radial deviation per revolution | ≤ 160 | — | µm | §4.18.1 | sourced | — |
| S10.radial_hf_limit | Radial deviation above 2.2 kHz | ±0.1 | — | µm | §4.18.2 | sourced | — |
| S10.time_base_error_limit | Time-base error | CAV: 10 µs p-p at 55 mm, 4 µs p-p at 145 mm (30 Hz); CLV: 10 µs p-p (30 Hz / 10 Hz) | — | µs p-p | §4.19.1 | sourced | — |
| S10.adjacent_track_shift_limit | Adjacent-track shift (CAV) | ±25 | — | ns | §4.19.2 | sourced | — |
| S10.vertical_deviation_limit | Vertical deviation | ±2 µm above 1.1 kHz; 100 m/s² below | — | — | §4.16 | sourced | — |
| S10.depth_of_focus | Information plane within depth of focus | CAV ±1.3 µm (110 mm dia) to ±2.5 µm (290 mm); CLV ±1.3 µm | — | µm | §11.3.2 | sourced | — |
| S10.tilt_limit | Optical axis tilt | ≤ 10 | — | mrad | §11.3.1 | sourced | — |
| S10.eccentricity (PAL) | Track centre to spindle axis | 0 | 2e ≤ 160 µm (IEC 60856 §4.18.1) and IEC 60856 §4.19.1 (51.84 µm at 55 mm CAV) | µm | [S10](s10-playback-mechanics.md#pal-iec-60856): law of sines at 25 rev/s | derived | `playback_mechanics.eccentricity_um` |
| S10.time_base_error (PAL) | Sinusoidal time-base error; the spectrum keys as NTSC | 0 µs p-p at 25 Hz (the IEC 60856 §4.19.1 corner at 55 mm), phase 0 | IEC 60856 §4.19.1. Measured on GGV1011 (player not recorded, 55.5–94.2 mm): once-around 5.7–8.7 µs p-p at 25.000 Hz, of which 2.6 and 5.2 µs p-p do not depend on radius; 2nd harmonic 0.50–1.47 µs p-p, rising with radius (0.0124 and 0.0149 µs per mm, above NTSC's; no geometric cause found); the fixed-rate part a speed error δ = 2.1 and 4.4 × 10⁻⁴; 3rd–5th ≤ 0.39 µs; 24–39 ns rms in 0.5–30 Hz; all inside §4.19.1 ([PAL metrics](../pal-round-trip-metrics.md#ggv1011-plan-task-93)) | µs p-p, Hz, deg | [S10](s10-playback-mechanics.md#pal-iec-60856) | declared | `playback_mechanics.time_base.sinusoid.us_pp`, `.hz` (default 25), `.phase_deg` |
| S10.profile (PAL, GGV1011's player) | Time-base profile fitted on GGV1011 side 1 | order 1 2.63 µs p-p at 25 Hz (δ 2.07 × 10⁻⁴); order 2 0.435 + 0.0108 µs per mm; orders 3–6 ≤ 0.27 µs; wander 35 ns, α 1.25; −1.0 ppm | On side 2 the wander, orders 3–10, α and offset hold; δ (+113 %) and the 2nd harmonic (0.56 µs rms) do not ([PAL metrics](../pal-round-trip-metrics.md#player-profile-hld-open-points-plan-task-44)) | µs p-p, ns, ppm | capture | declared | `playback_mechanics.time_base` |
| S10.time_base_weighting (PAL) | §4.19.1 reading | as NTSC, with corners 25 Hz (CAV at both radii, CLV at 55 mm) and 9 Hz (CLV at 145 mm), the CLV corner linear in radius | — | — | [S10](s10-playback-mechanics.md#pal-iec-60856) | declared | — |
| S10.time_base_error_limit (PAL) | Time-base error | CAV: 12 µs p-p at 55 mm, 4.6 µs p-p at 145 mm (25 Hz); CLV: 12 µs p-p (25 Hz / 9 Hz) | — | µs p-p | IEC 60856 §4.19.1 | sourced | — |
| S10.field_blanking_limit (PAL) | Field-blanking interval, the bound on a commanded one-track crossing (multi-track jumps take longer on the captures) | 25H + 12 µs (1612 µs) | — | µs | ITU-R BT.1700 Table 2 item j (B, G, I) | sourced | — |
| S10.vertical_deviation_limit (PAL) | Vertical deviation | as NTSC (±2 µm above 1.1 kHz; 100 m/s² below), and a maximum vertical velocity of 0.18 m/s (not modelled) | — | — | IEC 60856 §4.16.2–§4.16.4 | sourced | — |
| S10.tilt (PAL) | Static radial and tangential tilt | 0, 0 | total ≤ 10 mrad (IEC 60856 §11.3.1, as NTSC); the disc's own radial tilt, ±1°, is IEC 60856 Amd 2 §4.16.5 (IEC 60857 Amd 2 §4.16.4) | mrad | [S10](s10-playback-mechanics.md#pal-iec-60856) | declared | `playback_mechanics.radial_tilt_mrad`, `.tangential_tilt_mrad` |

## S11 — Optical readout

| ID | Name | Value | Tolerance | Unit | Source | Status | Project key |
|----|------|-------|-----------|------|--------|--------|-------------|
| S11.wavelength | Wavelength λ | 632.8 | exact | nm | §11.1.1 | sourced | fixed |
| S11.numerical_aperture | Numerical aperture | 0.40 | ±0.01 | — | §11.1.2 (Amd 2 wording) | sourced | `optical_readout.numerical_aperture` |
| S11.rim_intensity | Rim-to-centre intensity | 0.23 | ±0.01 | — | §11.1.3 | sourced | `optical_readout.rim_intensity` |
| S11.beta | Gaussian pupil exponent β | −ln 0.23 = 1.4697 | from S11.rim_intensity | — | [S11](s11-optical-readout.md) | derived | fixed |
| S11.ring_limit | First-ring level | < 2 % (model: 0.72 %) | — | — | §11.1.4 | sourced | — |
| S11.cutoff | Spatial cut-off 2NA/λ | 1 264.2 | from NA, λ | cycles/mm | BBC §1.2; [S11](s11-optical-readout.md) | derived | fixed |
| S11.detection | Detector | whole returned beam on one photodiode | — | — | §11.2 | sourced | fixed |
| S11.model | Readout model | `phase_pit` with S9.pit_width, `linear` without (pits as stripes); `linear` selectable with geometry | — | — | [S11](s11-optical-readout.md), Phase-pit readout; default decided with the user | declared | `optical_readout.model` |
| S11.phase_pit_walls | Phase-pit wall contrast | separable `c·a(x)·q(y)`, walls (e^{iφf} − 1)/(e^{iφ} − 1); signed part as S(ν); even part e_s neglected | mean +0.005 to +0.013, p-p within 0.005 (brute force, 0.4–0.8 µm, 45°) | — | [S11](s11-optical-readout.md), Phase-pit readout | declared | fixed |
| S11.phase_pit_grid | Phase-pit frequency grid | f_m = m/Per, \|m\| ≤ 80, Per = 40·λ/NA (63.3 µm at NA 0.40) | aliasing below the window's error | — | [S11](s11-optical-readout.md), Phase-pit readout | declared | fixed |
| S11.phase_pit_quadrature | Phase-pit pupil quadrature | cut at every grid frequency; 6 points in θ × 24 across per panel; chord 32 points; Q tabulated at 1/512 NA/λ | converged to 1e-10 | — | [S11](s11-optical-readout.md), Phase-pit readout | declared | fixed |
| S11.phase_pit_train | Phase-pit periodic-train response (`PhasePitPeriodicResponse`: capture mean, predicted SNR) | pupil cut at ±1 and every m·ν ± 1, breaks closer than 1e-12 NA/λ merged; 16 points in θ × 64 across per panel; extremes from 4096 points of one period | — | — | [S11](s11-optical-readout.md), Phase-pit readout | declared | fixed |
| S11.phase_pit_modes | Phase-pit modes kept | λ_j ≥ 1e-4·λ₁ (13 for one track, 37 for three, 0.6 µm pits); a track's part dropped below 1e-10·λ₁ | harmonics within 1e-4, level within 2e-4 (one track) and 4e-4 (three) | — | [S11](s11-optical-readout.md), Phase-pit readout | declared | fixed |
| S11.defect_reflectivity | Reflectivity loss of disc defects | g = Π(1 − δ·w): w the crossing smoothed by the in-focus edge response (spot, scratch) or the projected footprint (defocused); field of line k scaled by √g_k | a defect seen only through the lines read; in-focus spread | — | [S11](s11-optical-readout.md), Disc defects | declared | fixed |
| S11.defect_footprint | Footprint of a defocused defect | ρ_f = z·tan(asin(NA/n)) = 0.2718·z (NA 0.40, n 1.525); 10–90 % edge 1.374·ρ_f | — | — | [S9](s09-disc-replicator.md), Disc defects; §11 optics | derived | `disc_replicator.defects.defocused.distance_mm` |
| S11.vlp830_equivalent_optics | A VLP830 with pressed copies, as the readout sees it | NA_eff 0.386 and +4.5 dB of electronic loss at 17 MHz beyond the Fig. 8 preamplifier (0.4 µm phase pits; NA_eff 0.379–0.386 and +3.4 to +6.9 dB over the models) | fit 0.76 dB rms, worst 1.29 dB on 10 points; held out on GGV1069 (four players, 55–96 mm, IEC chain): 0.67–0.87 dB rms, 1.39–1.81 dB worst ([metrics](../ntsc-round-trip-metrics.md#readout-outliers-on-real-discs-outliers-plan-phase-4)) | — | BBC RD 1986/01 Fig. 6 (VLP830 curve, from Fig. 9), least squares in dB over 91–135 mm excluding points within 10 dB of the noise floor; `scripts/compare_bbc_fig6.py`; [S11](s11-optical-readout.md), Calibration against measured data | calibrated | `optical_readout.numerical_aperture` (with `allow_out_of_tolerance`) |
| S11.player_readout_fit | Real players' readout, as the IEC chain sees it: NA_eff of the stripe readout and a symmetric gain about the carrier, 10^(c·((f − 8.1 MHz)/3.58 MHz)²/20) | LD-V4300D unit 1: NA_eff 0.440–0.449, c +1.50 to +1.53 dB (three captures, 2019–2025); LD-V4400: 0.430, +1.25 dB; CLD-V2800: 0.437, +0.59 dB | fitted on five GGV1069 side 1 radii, held out on four others: 0.23–0.28 dB rms, 0.45–0.58 dB worst; the LD-V4400's values on GGV1069 side 2 (58–97 mm): 0.22 dB rms, 0.64 dB worst. Not a disc property: the LD-V4400 values leave 1.55 and 2.19 dB on Video Essentials and GGV1001. On PAL no player's values hold on GGV1011 (0.68–1.18 dB); the form refits there (S11.player_readout_fit (PAL)). On GGV1069's subcarrier levels (2.3–2.8 MHz, below the fit's range) NA_eff carries the radius dependence (SD 0.82 to 0.40 dB); the gain's extension there is not established ([HLD open-points plan](../hld-open-points-plan.md) Task 5.6, outliers R1) | — | `scripts/readout_radius.py` (burst, 2/3.58/4.2 MHz multiburst re 1 MHz, sync tip → blanking); [metrics](../ntsc-round-trip-metrics.md#readout-outliers-on-real-discs-outliers-plan-phase-4). Whether c is the readout's or the player's RF path (G3) is not separated | calibrated | — (the gain is not implemented; NA_eff through `optical_readout.numerical_aperture` with `allow_out_of_tolerance`) |
| S11.phase_pit_rendering | Phase-pit kernels | window 5.0 µm flat, raised cosine to zero at 10.0 µm; far field from the pattern's mean; tables at Per/8192 by Boole's rule on 4 sub-steps, cubic Hermite | window under 1.5·10⁻⁵ of land | — | [S11](s11-optical-readout.md), Phase-pit readout | declared | fixed |
| S11.retained_edges | Edges held for reads back | from the lowest arc length read again; 24 bytes an edge | ≤ 4 GB at the bound 2·(f_blank + Δf) edges/s over the longest recording time held; measured 1.628 × 10⁷ edges/s (NTSC), 1.415 × 10⁷ (PAL) | bytes | [S11](s11-optical-readout.md#playback-events); [plan](../playback-events-plan.md) D7 (decided with the user) | declared | fixed |
| S11.tracking_nodes | Readout off the track: tracks j − 1, j, j + 1 about the nearest j = round(u/p), at ε = u − j·p; kernels at nodes every p/32 in ε (from the static offset) and every 0.25 µm in focus; photocurrents blended linearly between two nodes | — | blend error second order in the spacing (S11 note) | — | [S11](s11-optical-readout.md#loss-of-tracking) | declared | fixed |
| S11.focus_limit | Largest focus error rendered; beyond it the mean level (no signal) | min(10 µm, 2p/tan(asin(NA/n))), n = 1.525: 10 µm at 1.6667 µm and NA 0.40 | — | µm | [S11](s11-optical-readout.md#loss-of-tracking): the static focus range and the geometric blur reaching two pitches | declared | fixed |
| S11.hfmi_reference_frequency | HFMI spatial frequency | 802 | ±26 | pits/mm | Figure 18 (Amd 2) | sourced | fixed |
| S11.hfmi_limits | HFMI limits | 0.16–0.40 at 1.4 µm to 0.18–0.42 at 2.0 µm (read from the figure, ±0.01), linear in pitch between; no band outside 1.4–2.0 µm | — | — | Figure 18 (Amd 2) | sourced | — |
| S11.mtf_at_reference | H at 802 pits/mm | 0.21317 | < 10⁻¹² (quadrature, checked against the uniform-pupil closed form) | — | [S11](s11-optical-readout.md) | derived | fixed |
| S11.hfmi | HFMI of the modelled disc | 0.27142 (m = 1) | inside Figure 18 | — | [S11](s11-optical-readout.md) | derived | `optical_readout.hfmi` |
| S11.readout_rate | Readout rate Fr | 80 | exact | MHz | [S11](s11-optical-readout.md): band limit 35.7 MHz < 40 MHz | derived | fixed |
| S11.adjacent_tracks | Adjacent-track content | `blank`; `recorded` reads the neighbouring revolutions through H(ν; ∓p − δ) (needs S9.pit_width) | Not detected on real CLV captures: below −46.2 dB per neighbour at 8.1 MHz (Cinderella side 1, 100 mm) and −45.3 dB (side 2, 111 mm); the model's −45 to −58 dB lies inside ([metrics](../ntsc-round-trip-metrics.md#readout-outliers-on-real-discs-outliers-plan-phase-4)) | — | [S11](s11-optical-readout.md), Adjacent tracks | declared | `optical_readout.adjacent_tracks` |
| S11.neighbour_geometry | Neighbour beside the spot | same disc angle one revolution in or out; tracks straight and parallel over ±20 µm | curvature ≤ 3.6 nm; arc scale p/r ≈ 3·10⁻⁵ | — | [S11](s11-optical-readout.md), Adjacent tracks | declared | fixed |
| S11.neighbour_kernel | Neighbour kernels | as S11.kernel_window, from H(ν; y₀) | transfer within 1.6·10⁻⁵ from 110 cycles/mm | — | [S11](s11-optical-readout.md) | declared | fixed |
| S11.noise_rendering | Surface noise rendering | grid δ = 0.25 µm; kernel √R unchanged to ±5 µm, raised cosine to 0 at ±10 µm; scale √(ρδ) | transform within 1.2·10⁻⁴ of √R(0) from 110 cycles/mm | — | [S11](s11-optical-readout.md), Disc noise | declared | fixed |
| S11.noise_generator | Noise values | SplitMix64 (Steele, Lea & Flood 2014) at positions 2j + 1, 2j + 2 from the mixed seed; Box–Muller with portable log and cos; addressed by index | — | — | [S11](s11-optical-readout.md), Disc noise | declared | fixed |
| S11.kernel_window | Readout kernel window | LSF unchanged to ±10 µm, raised cosine to 0 at ±20 µm; far field from the pattern's mean | transfer within 1.1 × 10⁻⁴ of H from 110 cycles/mm; within 3.05 × 10⁻³ (−0.026 dB) below it, under a tenth of the subcarrier, EFM and E2 tolerances | — | [S11](s11-optical-readout.md), Rendering | declared | fixed |
| S11.kernel_table_spacing | Edge-response table spacing | 5 | interpolation < 10⁻¹⁰ per edge | nm | [S11](s11-optical-readout.md), Rendering | declared | fixed |
| S11.line_spread_quadrature | LSF quadrature | ν = fc(1 − t²), 32 panels × 16-point Gauss–Legendre | — | — | [S11](s11-optical-readout.md), Rendering | declared | fixed |
| S11.record_boundary | Pattern outside the record | its mean (d = 0) | affects 20 µm at each end | — | [S11](s11-optical-readout.md), Rendering | declared | fixed |
| S11.finite_pit_width_error | Error of the stripe approximation (0.8 µm pit) | shape +8.7 % to −18.9 % over 300 cycles/mm–0.833·fc; ±5 % over the carrier band at 55 mm; long-pit depth 0.72 | — | — | [S11](s11-optical-readout.md), Assumptions | derived | — |
| S11.aberration_model | Aberrated readout | generalised pupil a·e^{i2πW/λ}, W on the incident path; defocus n·Δz·cos θ; exact plate path through the tilted nominal substrate; piston and gradient at η = 0 removed | coma checked against W₃₁ = (d/2)(n² − 1)/n³·t·NA³ | — | [S11](s11-optical-readout.md), Aberrations | derived | — |
| S11.aberration_quadrature | Aberrated transfer quadrature | 40 points along (x = cos θ) × 32 across, per half lens | 2·10⁻⁷ against independent integration | — | [S11](s11-optical-readout.md) | declared | fixed |
| S11.cross_track_quadrature | Pit cross-section integral | ν_y = Y(1 − t²), 32 points per half | 2·10⁻⁶ against the finite-width integral | — | [S11](s11-optical-readout.md) | declared | fixed |
| S11.dc_gain | Readout DC gain G₀ | 1 for stripes; H_eff(0) with S9 geometry | — | — | [S11](s11-optical-readout.md), Pit cross-section | derived | fixed |
| S11.player_readout_fit (PAL) | Real players' readout, as the IEC chain sees it: NA_eff of the stripe readout and a symmetric gain about the PAL carrier, 10^(c·((f − 7.1 MHz)/4.43 MHz)²/20) | GGV1011's player (not recorded): NA_eff 0.452–0.454, c +2.47 to +2.51 dB (both sides) | fitted on five radii of each side (55.5–94.2 mm), held out on four: 0.35–0.39 dB rms, 0.71–0.75 dB worst. No NTSC player's values hold on it (0.68–1.18 dB rms) | — | `scripts/readout_radius.py --pal` (burst, D2 and the carrier envelope from sync tip to blanking and blanking to white); [PAL metrics](../pal-round-trip-metrics.md#ggv1011-plan-task-93); [S11](s11-optical-readout.md#pal-iec-60856). Readout and player RF path not separated (G3) | calibrated | — (the gain is not implemented) |

## S12 — Player front end

| ID | Name | Value | Tolerance | Unit | Source | Status | Project key |
|----|------|-------|-----------|------|--------|--------|-------------|
| S12.profile | Preamplifier response | `iec_reference` (flat, unity, noiseless) | — | — | §11.2 | sourced | `player_front_end.profile` |
| S12.mtf_equaliser | MTF equaliser | `none` (test-point RF); diagnostic `inverse`: G = 1/H(f/v) below fc·v, 0 above | — | — | [S12](s12-player-front-end.md); ld-decode `-m/--MTF` (decoder compensates); Isailović 1985 §3.4 | declared | `player_front_end.mtf_equaliser` |
| S12.vlp830_points | BBC Fig. 8, digitised | 24 points, 1–24 MHz (S12 note table) | ±0.2 dB flat, ±0.7 dB roll-off (reading) | dB | BBC RD 1986/01 §3.2.2, Fig. 8; [S12](s12-player-front-end.md) | sourced | — |
| S12.vlp830_fit | `bbc_vlp830` response | minimum phase; real pole 13.17 MHz, pole pair 16.63 MHz, Q 1.139; unity at DC; below 100 kHz not modelled | 0.13 dB rms, 0.42 dB worst against the points. As the front end of GGV1011's player (PAL) it leaves 1.16 dB rms, the flat model's: it does not describe that player ([PAL metrics](../pal-round-trip-metrics.md#ggv1011-plan-task-93)) | — | `scripts/fit_vlp830_response.py`; [S12](s12-player-front-end.md) | calibrated | `player_front_end.profile: bbc_vlp830` |
| S12.profile_realisation | Profile FIR at Fr | 2^15 response samples, smooth step 36–40 MHz, truncation 10⁻⁹ | within 10⁻⁶ to 35 MHz | — | [S12](s12-player-front-end.md) | declared | fixed |
| S12.noise_cnr | Detector noise, as carrier-to-noise ratio in 30 kHz of the reference carrier (S9.noise_reference) | none (noiseless) | 10–20 dB below the disc's noise (BBC §3.3) | dB | [S12](s12-player-front-end.md), Detector noise | declared | `player_front_end.noise_cnr_db` |
| S12.noise_model | Detector noise | white Gaussian at the preamplifier input, σ per Fr sample | — | — | [S12](s12-player-front-end.md) | declared | fixed |
| S12.spurs | Player clock lines at the test point: a_i·cos(2π(f_i·k/Fr + φ_i/360)), a_i = A_ref·10^(L_i/20), in real time | none | f 1 kHz–19.9 MHz, L −140 to −10 dB. Measured per player on the captures' silent leads, kept where the line holds in play at its lead level in half the player's captures; key = measured re RF + 2.5 dB (±0.4) | Hz, dB, ° | [S12](s12-player-front-end.md), Spurs (per-player table); [plan](../signal-loss-and-artefacts-plan.md) D6, Task 2.3; [findings](../ld-decode-findings.md#capture-artefacts) | calibrated | `player_front_end.spurs` |
| S12.nonlinearity | Player nonlinearity | none | not observed: the captures' subcarrier products follow the disc's readout | — | [S12](s12-player-front-end.md); [plan](../signal-loss-and-artefacts-plan.md) Task 2.3 | calibrated (absent) | — |
| S12.seed | Detector-noise seed | 0 | — | — | any seed is valid; 0 reproduces the committed results | declared | `player_front_end.seed` |
| S12.equaliser_kernel | `inverse` kernel | Kaiser-windowed sinc, A = 122 dB (β = 0.1102(A − 8.7)), W = 20 µm, fe = fc − Δν/2, Δν = (A − 7.95)/(14.36 · 2W) | 1 ± 10⁻⁶ to 0.843·fc; < 10⁻⁶ from fc | — | Kaiser 1974; [S12](s12-player-front-end.md) | declared | fixed |

## S13 — RF capture

DdD = DomesdayDuplicator repository, commit `0f015fa0c5d7`.

| ID | Name | Value | Tolerance | Unit | Source | Status | Project key |
|----|------|-------|-----------|------|--------|--------|-------------|
| S13.profile | Capture device | `domesday_duplicator` | — | — | Plan Task 1.6 decision | declared | `rf_capture.profile` |
| S13.level_fraction | Reference level | 0.75 of full scale: the run's RF peak-to-peak | — | — | DdD hardware guide gain table ("Aim for (75%)") and "Measuring RF signal amplitude"; hardware testing guide | sourced | `rf_capture.level_fraction` |
| S13.spurs | Capture lines at the stage's input, before the filter, as `S12.spurs` | none | the DdD's 10.000 MHz line (a quarter of its 40 MHz clock) on every player's captures: keys about −55.5 (unidentified players' set-up), −64.5 (LD-V4300D Banana1), −69.5 (CLD-V2600) | Hz, dB, ° | [S13](s13-rf-capture.md), Spurs; [plan](../signal-loss-and-artefacts-plan.md) D6; [findings](../ld-decode-findings.md#capture-artefacts) | calibrated | `rf_capture.spurs` |
| S13.reflection | Cable reflection | none | not observed: no echo above the echo-free model's floor at the sync edges (NTSC median −36.9 dB against −37 dB) | — | [S13](s13-rf-capture.md), Reflection; [plan](../signal-loss-and-artefacts-plan.md) Task 2.2 | calibrated (absent) | — |
| S13.sample_rate | Sample rate | 40 | exact | MHz | DdD hardware guide, ADC and FPGA | sourced | fixed |
| S13.adc_bits | ADC resolution | 10 (DdD); 16 (`ideal`) | — | bit | DdD schematic (ADS825); [S13](s13-rf-capture.md) | sourced | fixed |
| S13.adc_full_scale | ADC input range | 2.0 p-p, centred on 2.5 V | — | V | DdD hardware guide, ADC | sourced | fixed |
| S13.input_termination | Input load | 56 Ω ∥ 500 Ω = 50.36 | — | Ω | DdD schematic note | sourced | fixed |
| S13.ac_coupling | AC-coupling corner | 1/(2π · 500 Ω · 100 nF) = 3.18 | — | kHz | DdD schematic (C401, R402, R403) | derived | fixed |
| S13.filter_components | Anti-alias filter, nominal (comparison only; the model uses S13.filter_fit) | L401 680 nH, L402 560 nH, C403 330 pF, C404 33 pF, C405 470 pF, C406 100 pF, C407 270 pF, R410 = R411 = 47 Ω | capacitors 5 % | — | DdD schematic | sourced | fixed |
| S13.filter_fit | Anti-alias filter, effective values | C403 268.1 pF, L401 622.7 nH, C404 58.48 pF, C405 444.0 pF, L402 566.4 nH, C406 64.30 pF, C407 396.7 pF (R410, R411 nominal) | reproduces sheet 1 within 0.17 dB to 17.8 MHz and sheet 2 within 6° to 16 MHz | — | Weighted least squares to DdD spreadsheet sheets 1 and 2 ([S13](s13-rf-capture.md), `scripts/fit_ddd_filter.py`) | calibrated | fixed |
| S13.amplifier_bandwidth | OPA690 closed-loop bandwidth | single pole at 250 MHz / 8.5 = 29.4 | typical (no minimum given) | MHz | TI SBOS223H table 6.8 (OPA690ID, VS = 5 V, GBP for G ≥ 10); noise gain 1 + R406/R405 | sourced | fixed |
| S13.filter_topology | Filter connections | R410 → A; C403 A–gnd; L401 ∥ C404 A–B; C405 B–gnd; L402 ∥ C406 B–C; C407 C–gnd; R411 C → ADC (unloaded) | — | — | DdD board netlist (`Domesday Duplicator.kicad_pcb`); single termination confirmed by sheet 1 at 1 MHz | sourced | fixed |
| S13.amplifier_feedback | Amplifier feedback | R405 200 Ω, C402 100 nF, A = R406 1.5 kΩ (switch "1000"): shelf zero 936 Hz, pole 7.96 kHz, normalised to unity at high frequency | — | — | DdD schematic; sheet 1 conditions | sourced | fixed |
| S13.filter_realisation | Realisation at Fr | first-order sections by the bilinear transform; LC filter as an FIR from 2^15 response samples with a smooth step 36–40 MHz | sections within 1.2 × 10⁻⁴; FIR within 10⁻⁸ to 35.7 MHz | — | [S13](s13-rf-capture.md) | declared | fixed |
| S13.filter_truncation | FIR truncation | Σ\|h\| outside the kept taps ≤ 10⁻⁹ of the total (757 taps) | — | — | [S13](s13-rf-capture.md) | declared | fixed |
| S13.capture_mean | D9 mean and padding | 1 − m·G₀/2 (linear model), the mean of 50 %-duty trains at 802 pits/mm on every track read (phase-pit model); subtracted before the filters; also D9 before τ = 0 and after the run | — | — | [S13](s13-rf-capture.md) | declared | fixed |
| S13.level_reference | Level computation | two passes: the first measures the extremes of the filtered D9 at the converter's samples, outside the FIR's padding, without the disc's defects; the second scales their peak-to-peak to 2·level_fraction | exact at the samples | — | [S13](s13-rf-capture.md) | declared | fixed |
| S13.filter_measured | Measured front-end response | sheet 1 (magnitude) and sheet 2 (phase) tables | — | dB | DdD gain and filter spreadsheet | sourced | — |
| S13.quantiser | Quantiser | round(512 + 512u), clamped to 0–1023 | ±0.5 LSB | code | [S13](s13-rf-capture.md) | declared | fixed |
| S13.ideal_quantiser | `ideal` profile quantiser | round(32768u), clamped to −32768…32767 | ±0.5 LSB | code | [S13](s13-rf-capture.md) | declared | fixed |
| S13.ideal_filter | `ideal` profile anti-alias filter | passband 0–15 MHz, ripple < 0.01 dB; ≥ 98 dB down from 20 MHz; realised as a 105-tap zero-phase Kaiser sinc, cut-off 17.5 MHz, designed for A = 100 dB | — | — | [S13](s13-rf-capture.md); Kaiser 1974 | declared | fixed |
| S13.sample_origin | First sample instant | τ = 0 | — | s | [S13](s13-rf-capture.md) | declared | fixed |

## S14 — RF sample writer

| ID | Name | Value | Tolerance | Unit | Source | Status | Project key |
|----|------|-------|-----------|------|--------|--------|-------------|
| S14.ddd_word | 16-bit word of a 10-bit code | (c − 512) × 64 | exact | — | DdD `capture-files.md`; `test_sample_format.cpp` | sourced | fixed |
| S14.format | File format | `ddd_flac`: the DdD capture file `.ddd.flac` (native FLAC, mono, 16-bit, level 8, rate field 40 000 Hz, Vorbis comments `ENCODER`, `DDD_SAMPLE_RATE_HZ`, `DDD_DECIMATION`); `s16`: signed 16-bit little-endian mono, no header. Same words in both | — | — | DdD `ddd-gui/src/capture/flac_writer.cpp`, `capture_format.h`, `capture_provenance.h`; ld-decode input interface (`.flac`, `.s16`); `lddecode/compress.py` `SAMPLE_RATE` | declared | `output.format` (D8b); `output.rf_path` must end in `.ddd.flac` or `.s16` to match |
| S14.video_standard | Video standard of the run | `NTSC` or `PAL`, from the input `.meta` preset; a project cannot override it | — | — | CVBS spec `preset`; [S14](s14-rf-sample-writer.md#pal-iec-60856); plan Task 2.6 | declared | output only: written to the resolved project as `resolved.video_standard`; a project that sets `video_standard` is a validation error |

## Unsourced and open rows

| Row | What would resolve it |
|-----|-----------------------|
| S8.cutting_spot, S8.exposure_threshold | Implemented with sourced defaults; the spot is an "effective" size read as FWHM, and the recorder's resist constants at 457.9 nm are missing (Jacobs 1978 gives 60 mJ/cm² at 350 nm only; Pasman et al., SPIE 529, 1985, is not obtained). Bouwhuis et al. (1985), Mastering chapter, gives recording NA 0.6–0.8 at 457.9 nm, resist 100–170 nm and an exposure tolerance of about ±10 %, but no resist constants ([secondary sources](secondary-sources.md#bouwhuis-et-al-principles-of-optical-disc-systems-1985)). Legierse & Pasman (1989) give the mechanism (development rate ∝ exposure², depth capped by the resist, then lateral widening; development stopped at a set first-order intensity) but no constants, and their NA 0.6 spot at ½ cuts 0.38 µm, narrower than the replica's 0.53 µm: spot, threshold and NA are not separately sourced. Dil & Wesdorp (1979) give the production optics (457 nm, NA 0.7) and the master they cut, 625 ± 15 nm wide at the top, but no threshold. The duty cycle is typically 55:45 (Bögels 1976), without its sign. Recorder documentation, or a disc of known mastering parameters, would resolve it |
| S9.copy, S9.depth_transfer, S9.wall_angle, S9.pit_width | Mechanisms sourced (Isailović 1985 §2.3, §6.2: edge blur by metallization, bump shape); Bouwhuis et al. (1985) gives production pits about 0.6 µm wide (pp. 189–190), video-disc widths usually 0.5–0.7 µm (p. 51), master resist about 0.12 µm and wall slopes of 20–60° set by the exposure (Fig. 3.17), all for masters. Legierse & Pasman (1989) confirm 0.12 µm master depth and give an SEM of a LaserVision replica (apparent top width 0.53 ± 0.05 µm, measured from the micrograph), but no transfer, shrinkage or wall angle; Dil & Wesdorp (1979) measured masters: top width 625 ± 15 nm, depth 130 nm, walls about 45° (0.495 µm at half depth). Bögels (1976) and Bouwhuis & Braat (1978) state without data that pressing leaves the pits unchanged. Values for pressed discs need Legierse (Trans. IMF 1987) or measurement of a pressed disc. The linear readout cannot meet Figure 18 below about 0.69 µm width; the phase-pit readout can |
| S10.profile (all players) | No profile holds across discs and clampings: δ holds on one disc's clampings but not across discs, and the 2nd harmonic changes with the clamping as the eccentricity does. Where the rotation-rate speed error comes from is not settled (its disc angle holds over clampings on one player but differs by player). The same disc on two players, each clamped several times, would separate the player's part from the disc's |
| S9.noise_cnr, S9.noise_model | The level comes from one source with an inferred bandwidth, which Heemskerk (1978: about 60 dB in 30 kHz, "as is customary") supports; captures put it at 60.9–69.2 dB. A phase-only part on GGV1069 is not modelled (accepted by the user; outliers plan, accepted deviations). The density's shape is measured (Bögels 1976 Fig. 14): within 1 dB of the model at 145 mm, but at 55 mm it falls more slowly and stands 9 dB above the outer radius's at 2 MHz, against the model's 3.5 dB ([S9](s09-disc-replicator.md#open-items)). A capture's noise floor against frequency at several radii, and a captured player's detector noise, would resolve it |
| S11.adjacent_tracks | Captures bound it below −45 dB at 100–111 mm (CLV) but do not detect it; CAV still runs cannot measure it with a per-line regression (the time-base wander between reads sets a −14 to −18 dB floor). Bögels (1976) measured −39.4 dB at 1.667 µm and about 3 dB per µm of defocus, at unstated radius, pit width and tracking error; the model gives −45 to −79 dB on track and reaches it with a 0.2 µm offset ([S11](s11-optical-readout.md#calibration-against-measured-data)). His conditions (perhaps in SMPTE J. 86(2), 1977), or a time-base-corrected run-mate fit, would resolve it |
| S11.phase_pit_walls, S11.model (noise) | The walls' even part and the corners need a non-separable pit model; the surface noise is read through the linear transfer. Bouwhuis et al. (1985) eqs. 2.41–2.42 confirm the detector-field form; its frequency-response figures are not reproduced, and its vector results for wide pits (Fig. 3.28) depart from the scalar model (S11 note, "Calibration against measured data"). Hopkins (1979) confirms the bilinear form with one pupil weighting, and his Figs. 13 and 14 are reproduced within 0.0035 and, for duty cycles of 0.45–0.62, 0.015 |
| S12.vlp830_fit | Fig. 8 gives the magnitude only; a measured phase, or the LD-V4300D pickup's response |
| S13.sample_rate (oscillator tolerance) | The DE0-Nano's 50 MHz oscillator (Y1) is unidentified; about ±50 ppm is typical ([S13](s13-rf-capture.md#open-items)). Its marking on a board, or CLOCK_50 counted against a reference, would source it (outliers plan Task 5.4; no board available) |
| S13 quantiser transition points | The ADS825 datasheet (TI SBAS069B) gives no per-code transitions, only DNL and INL bounds, so the declared `Q` stands; a measured ADC (code histogram) would resolve it |
| S13.filter_fit (one board) | Fitted to one board's measurement; the physical cause of the nominal model's 0.5–2.9 dB gap is unknown. A network-analyser measurement of a second board would show whether the fit is typical; requested in outliers plan Task 5.4, no second board available |
| S8.corrector_delay (PAL) | A declared scaling of the NTSC patent value; no PAL recorder's corrector is documented. With the 0.6 µm spot the corrector is refused below 8.482 m/s (k ≥ ½), so on the slowest PAL CLV discs. A PAL recorder's documentation would resolve it |
| S9.noise_cnr (PAL discs) | One PAL disc measured. GGV1011's additive CNR is 57.2–65.2 dB in 30 kHz of its own carrier, about 60.5–63 dB in the key's terms, with a phase-only part 2–6 dB above it. Its video SNR at 55.5 mm (30.9 dB) meets §12.2.2 where the S9 prediction at that key gives 3–6 dB less, so the prediction of video SNR, not the disc's smoothness, is in question (outliers PAL-P4; [PAL metrics](../pal-round-trip-metrics.md#ggv1011-plan-task-93)). The shape of the noise against RF frequency would resolve it |
| S10.time_base_error (PAL) | Measured on one PAL disc and player (GGV1011). PAL-R5: the 2nd harmonic's rise with radius is seen on NTSC players too and has no geometric cause found; a disc whose warp or strain is measured, or GGV1011 on a second player, would resolve it |
| S11.player_readout_fit (PAL) | Fitted on one PAL player, not recorded; whether c is the readout's or the player's RF path is not separated (G3). A second PAL disc on that player, or its identity, would resolve it |

The candidate sources are described in
[secondary-sources.md](secondary-sources.md).
