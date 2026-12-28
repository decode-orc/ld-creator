# PAL round-trip metrics

How a PAL round trip (videosynth → ld-creator → `ld-decode --PAL`) is
aligned, measured and judged, and what the runs found. The comparator
(`scripts/cvbs_compare_pal.py`), the runner (`scripts/round_trip.py
--standard pal`) and the baselines are implemented, written from this
document alone ([PAL plan](pal-parity-plan.md) Phase 7); the results are
under [Results](#results).
It mirrors [ntsc-round-trip-metrics.md](ntsc-round-trip-metrics.md); where
a method is the same, this document says so and gives only what differs.

The comparator reads both files through their CVBS metadata and decodes the
VBI itself, from IEC 60856 §10. It uses nothing from ld-decode except its
output files.

Levels are in mV (plan Task 1.5, decision 1): blanking 0 mV, white
700 mV, sync tip −300 mV. A 10-bit code c is `(c − 256) · 25/21` mV, from
the EBU Tech 3280-E levels of the
[CVBS PAL preset](../cvbs-file-format-specification/docs/video-standard-presets.md#preset-pal)
(blanking 256, white 844).

## Hypothesis

For the ideal disc ([disc-model](disc-model/README.md), every stage at its
ideal setting), a decoder that follows IEC 60856 recovers the input:

- every level within ±7 mV, the PAL equivalent of NTSC's ±1 IRE;
- every chroma, response and pulse measurement within the tolerance to
  which IEC 60856 Figures 7–10 or §9.1.6 specify it (a decoded element
  outside it is no longer the signal the standard defines);
- every VBI code exactly.

The thresholds are new (plan Task 1.5, decision 5), not NTSC's rescaled.
Each is derived below from the ±7 mV level threshold or an IEC 60856
tolerance, or marked as reported
with the open item that would set it. Each measurement is reported as a
number and each threshold marked **confirmed** or **refuted** (Task 7.5).
A refuted prediction is triaged with the
[NTSC triage classes](ntsc-round-trip-metrics.md#triage-classes), IEC 60856
standing for IEC 60857; it is never fixed by moving the disc model towards
the decoder.

## Test material

The videosynth project of plan Task 7.1, `pal_round_trip_videosynth.yaml`
(to be written): 100 PAL CAV frames, `CVBS_S16_4FSC`, with the §9.1.2 pilot
burst, the §10 VBI codes and the §9.1.3 VITS, and no `laserdisc.channel`
impairments. The frame split follows NTSC's, set in Task 7.1:

| Frames | Content | VBI (IEC 60856) |
|--------|---------|-----------------|
| 0–49 | Lead-in: flat field | Lead-in code `88FFFF` on lines 17, 18, 330 and 331 (§10.1.1) |
| 50–99 | Programme: the NTSC programme's sections at 720 × 576 | CAV picture numbers 1–50 on lines 17 and 18 or 330 and 331 (§10.1.3); programme status code on lines 16 and 329 (§10.1.8, Appendix C as replaced by Amendment 2) |

IEC 60856 has no counterpart of IEC 60857 §10.2 (the FM picture code and
the white flag): the PAL VBI is the 24-bit biphase code only.

Every frame carries the VITS on lines 19, 20, 332 and 333 (§9.1.3; CCIR
Rec. 473-3 Annex I), and lines 22 and 335 are blank (§9.1.3, "to enable
disk noise measurements"):

| Line | Figure | Elements (CCIR labels) |
|------|--------|------------------------|
| 19 | 7 | White bar B2 (700 mV ± 0.5 %); 2T pulse B1 (200 ± 6 ns, K ≤ 0.25 %); 20T composite pulse F (2000 ± 60 ns, ±1 % of B2); 6-level staircase D1 (±1 % of B2, step inequality < 0.5 %) |
| 20 | 8 | White bar C1 (80 %, 560 mV) and black bar C2 (20 %, 140 mV), each ±1 %; multiburst C3 at 0.5, 1.3, 2.3, 4.2, 4.8 and 5.8 MHz ± 2 %, 60 % (420 mV p-p) ± 1 % |
| 332 | 9 | B2 and B1 as line 19; composite staircase D2: D1 with a superimposed subcarrier of 280 mV p-p ± 5 % at 60 ± 5° (burst 135°/225°), DG ≤ 0.5 %, DP ≤ 0.2° |
| 333 | 10 | Three-level chrominance bar G1 (20, 60 and 100 %: 140, 420 and 700 mV p-p, ±1 % of B2) on a 350 mV grey; DC content ≤ 0.5 %; chrominance reference E (60 %, 420 mV p-p) on 350 mV grey |

Amendment 2 replaces §9.1.3: ITU-R Rec. 473-5, on lines 19, 13 or 20, 332
and 326 or 333. The round trip uses lines 19, 20, 332 and 333 (decision 5).

**The truth as first checked** (videosynth `2241123`, `placement: laserdisc`;
[plan Task 1.6](pal-parity-plan.md#task-16--videosynths-pal-output)):
`vits17` on line 19, `itu-multiburst` on 20, `itu-composite` on 332 and
`itu-combination` on 333, with lines 22 and 335 blank. Two departures from
IEC 60856 were measured:

- **Line 20's packets** are at 0.5, 1.0, 2.0, 4.0, 4.8 and 5.8 MHz (419 mV
  p-p on a 350 mV pedestal), against Figure 8's 0.5, 1.3, 2.3, 4.2, 4.8 and
  5.8 MHz ± 2 %. F1 is measured at videosynth's frequencies.
- **The pilot burst** is a 600 mV p-p 3.75 MHz triangle centred on −300 mV
  that starts about 0.25 µs after the sync edge's mid-point (t₁ ≈ 3.85 µs),
  against Figure 6's p = 0.5 ± 0.1 µs and t₁ = 4.1 ± 0.1 µs.

Both departures are fixed in videosynth `657aff5`
([decode-orc/videosynth#38](https://github.com/decode-orc/videosynth/issues/38)),
and stay fixed in the pinned `5d5e5a6`. `657aff5` gives line 20 the type
`laserdisc-multiburst`, with packets measured at 1.300, 2.300, 4.200, 4.800
and 5.800 MHz, and measures the pilot at p = 0.50–0.54 µs and
t₁ = 4.11–4.13 µs. The round trip's line 20 is `laserdisc-multiburst`, and
F1 is measured at Figure 8's frequencies.

Line 332's subcarrier is about 270 mV p-p, inside Figure 9's 280 mV ± 5 %
(266–294 mV). The truth files are `CVBS_S16_4FSC`, because the pilot's
trough lies below code 4; S1 accepts PAL input as `CVBS_U10_4FSC` or
`CVBS_S16_4FSC` only.

**Reading "within ±x % of B2" (declared).** Figures 7–10 give an element's
amplitude "within ±1 % of B2". This document reads it as ±1 % of B2's
nominal 700 mV, ±7 mV, whatever the element's own amplitude.

**Truth conformance.** The Figures 7–10 tolerances (B2 700 mV ± 0.5 %, the
other elements ±1 % of B2, DG ≤ 0.5 %, DP ≤ 0.2°, and so on) are tolerances
on the inserted signal. The comparator checks them on videosynth's truth
before any decode is judged, and reports each element in or out. They are
not, by themselves, decoder thresholds: the level thresholds below are
±7 mV, the PAL equivalent of NTSC's ±1 IRE (plan Task 1.5, decision 5 as
refined by the user).

**Lead-in length (declared).** §10.1.1 requires at least 1.5 mm of lead-in.
As on NTSC, the project uses 50 frames, and a decoder that has not settled
by the first programme frame is a lead-in shortfall.

## Alignment

### The PAL frame

From the [CVBS PAL preset](../cvbs-file-format-specification/docs/video-standard-presets.md#preset-pal)
and EBU Tech 3280-E, as restated by the plan's ground rules:

| Quantity | Value | Source |
|----------|-------|--------|
| fsc | (1135/4 + 1/625) fH = 4 433 618.75 Hz | ITU-R BT.1700 Part B |
| 4fsc | 17 734 475 Hz | 4 · fsc |
| Samples per frame | 709 379 = 625 · 1135 + 4 | 4fsc / 25 Hz |
| Samples per line | 709 379/625 = 1135.0064 on average | non-orthogonal |
| Sample origin | sample n of a frame at `t = (n + ½)/4fsc` after 0H of line 1 | CVBS PAL preset: 0H midway between EBU 3280-E samples 957 and 958 |
| Sampling phase | 45°, 135°, 225° and 315° to +U | EBU 3280-E §1.1.1 |
| Colour sequence | 4 frames, 8 fields | BT.1700 Table 1 note 1 |

**The 25 Hz offset.** The 1/625 fH (25 Hz) term in fsc does three things to
the frame, all exact:

- **0H drifts against the lattice.** 0H of frame line L (1-based) falls at
  sample position `x_L = (L − 1) · 709 379/625 − ½`. Each line's 0H lies
  0.0064 samples (0.361 ns) later against the lattice than the line before.
  Line 1's first sample is 0.5 samples after its 0H; the offset falls by
  0.0064 a line and wraps from 0 to 1 four times a frame. So lines 79, 235,
  391 and 547 hold 1136 samples and the other 621 hold 1135 (checked with
  exact rationals: 621 · 1135 + 4 · 1136 = 709 379).
- **The subcarrier is fixed against the lattice.** 4fsc sampling puts every
  sample at a fixed subcarrier phase, so a fit at fsc uses the sample index
  n directly: the subcarrier phasor at sample n is `e^(−jπn/2)` times a
  constant for the whole frame. What changes from line to line is the
  subcarrier phase at 0H: 270° + 0.576° per line (283.75 + 1/625 cycles).
- **The sequence is four frames.** 709 379 ≡ 3 (mod 4), so the subcarrier
  phase at 0H of line 1 moves by 270° from one frame to the next. With the
  line-alternating V component (625 lines, odd), this is the 8-field
  sequence; frame 1 is the frame whose +U phase at 0H of line 1 lies in
  [−90°, 90°) (BT.1700 Table 1 note 1).

### What `ld-decode --PAL` writes

From ld-decode `8.0.0pre1` at revision
`d6055b303f67869d005a23619e886453ff73130d` (`flake.lock` pins a later one; `lddecode/cvbs.py`,
`lddecode/params.py`, `lddecode/main.py`):

- **CVBS (the default).** `<out>.cvbs` and `<out>.meta` (the spec's SQLite
  core schema), preset `PAL`, 709 379 samples per frame, frames 0H-aligned
  as the spec requires (`zero_h_sample` −0.5). Each frame is one field pair
  resampled onto the frame lattice: the first field gives 354 690 samples
  (frame time [0, 312.5) lines), the second 354 689.
  - **Burst lock.** The lattice is anchored to the burst at 45° (mod 90°)
    to +U. On the first frame the origin is moved by whole samples so that
    0H falls in the sample before sample 0 (0H measured as the median over
    lines 40–199); after that each frame applies 0.75 of its measured phase
    residual, clamped to ±0.05 samples a frame.
  - **Levels.** Remapped to blanking 256 and white 844 from the decoder's
    own 7.1 MHz and 100 % points.
  - **Encoding.** `CVBS_U10_4FSC` by default for PAL (s16le, 10-bit codes
    with headroom above 1023), because the pilot burst is a non-standard
    value. Nothing is written below code 4, −300 mV
    (`CVBS_CLAMP_LO10`): the pilot burst's half below the sync tip is cut
    off in the decode.
- **`--tbc` (legacy).** 1135 samples per line and 313 lines per field,
  each 64 µs line resampled to 1135 samples (1135 fH = 17 734 375 Hz, while
  the metadata records 4fsc, 17 734 475 Hz). It is line-locked, not on the
  4fsc lattice, and the CVBS spec notes that it starts at the midpoint of
  frame 1 of the EBU sequence. The comparator does not read it.

`scripts/cvbs_compare.py`'s own reader is NTSC's: it reshapes each frame
into 525 rows of 910 samples, maps µs to samples with the 57/90 origin, and
pairs frames by picture number. For PAL, no fixed row length exists, so
`scripts/cvbs_compare_pal.py`, to which `cvbs_compare.py` hands a PAL truth,
does those three steps as below.

### Frames

1. Decode the CAV picture number of every frame of both files: the 24-bit
   biphase code `FX₁X₂X₃X₄X₅` on lines 17 and 18 or 330 and 331, depending
   on which field is the first of the picture (§10.1.3).
2. Pair programme frames by picture number, and lead-in frames by their
   position before the first programme frame.
3. Find each frame's position in the 4-frame sequence from the bursts: the
   mean of each pair of adjacent lines' burst phasors cancels the V-switch
   (BT.1700 Figure 2: 135° and 225°) and gives the −U axis; extrapolated to
   0H of line 1, it gives the +U phase there and so the position. Paired
   frames must agree.
4. Report any decoded frame without a valid picture number, any repeated or
   missing number, any change of field order and any disagreement of
   sequence position. Each is a discontinuity and a finding.

No frame is discarded silently. Lead-in frames are scored for their VBI
codes only (§10.1.1); programme frames on every metric.

### Within a frame

Both files are on the same lattice, so frames are compared sample index for
sample index over all 709 379 samples, with no resampling. Lines are not
rows of a fixed length:

- A window `[t_b, t_e]` µs from line L's 0H is the samples
  `ceil(x_L + t_b · 4fsc)` to `floor(x_L + t_e · 4fsc)`, in exact rational
  arithmetic. The same window therefore starts on a different sub-sample
  phase on each line.
- A level window is cut to a multiple of 4 samples, a whole number of
  subcarrier cycles, so its mean holds no chroma.
- Chroma phase is measured against the same line's burst. Truth and decode
  share each line's V-switch state, so it cancels in the difference.
- The 2T pulse is 3.5 samples wide at half amplitude, and its sampled crest
  moves with the line's sub-sample phase (above). Its amplitude comes from
  a fitted sin² model, never from the largest sample.

A sub-sample 0H offset between the files is measured (T1), not corrected.

## Measurements

All measurements are differences or ratios between the decoded file and the
truth over the same window, in mV from each file's own `.meta` levels.

Window positions come from the IEC 60856 Figures 7–10 elements as
implemented by the pinned videosynth; the comparator holds the window table
and cites the figure for each window. Every window is kept at least 0.4 µs
plus the transition time away from a transition (BT.1700 Table 2: sync
edges 200 ± 100 ns, blanking edges 300 ± 100 ns; Figures 7–10: bar edges
100–200 ns, chroma envelopes 1 µs).

Normal-sync lines are 6–310 and 319–622 (BT.1700 Figures 3 and 4). Active
lines scored by P1 are 24–310 and 336–622, clear of the VITS and the half
lines.

| # | Line(s) | Measurement | Method | Threshold | Derivation |
|---|---------|-------------|--------|-----------|------------|
| L1 | normal-sync | Blanking level | Mean of the back porch after the burst (burst 5.6 + 2.25 µs, active line from 10.5 µs; BT.1700 Table 2) | ±7 mV | The level threshold: 1 % of 700 mV, NTSC's ±1 IRE in PAL units. Figure 7a's ±0.5 % on B2 is checked on the truth (Truth conformance) |
| L2 | normal-sync | Sync tip level | Least-squares fit of a constant plus a scaled copy of the truth's own pilot waveform (a 240 fH triangle, as built) over the pilot's whole cycles, using only samples above −290 mV in both files (ld-decode clamps at −300 mV, above); the constant is the tip | reported | No tolerance on the sync level in IEC 60856 or BT.1700 Table 2 (item 3: −300 mV). No pilot-free window meets the 0.4 µs rule: the pilot runs to 4.1 ± 0.1 µs (3.85 µs as built) and sync ends at 4.7 ± 0.2 µs (Figure 6a) |
| PB1 | normal-sync | Pilot burst | L2's fit: scale decoded / truth; fundamental frequency | reported; flagged outside ±10 % | §9.1.2: p-p 6/7 of blanking to white (600 mV) ± 10 %. Only the half above sync survives ld-decode's clamp |
| L3 | 19, 332 | White bar B2 | Window mean | ±7 mV | As L1. Figure 7a's 700 mV ± 0.5 % is checked on the truth |
| L4 | 19 | Staircase D1, 6 levels (0–700 mV in 140 mV steps) | Each tread's mean | ±7 mV | Figure 7d: within ±1 % of B2 |
| L4i | 19 | Step inequality | (largest − smallest step height) / mean step height, decoded minus truth | reported | Figure 7d gives < 0.5 % for the inserted signal without saying of what; read as of the mean step (open item 3) |
| L5 | 20 | Bars C1 (560 mV) and C2 (140 mV) | Window means | ±7 mV | Figure 8a, b: ±1 % |
| L6 | 333 | Grey level (350 mV) between the chroma elements | Window mean | ±7 mV | Figure 10a, b: 50 % ± 1 % |
| L7 | 333 | DC content under G1's three levels | Mean over whole cycles under each level minus L6, decoded minus truth | ±7 mV | As L1. Figure 10a's DC content ≤ 0.5 % is checked on the truth |
| L8 | 332 | D2 luminance treads | Mean over whole cycles of each tread | ±7 mV | Figure 9c: as D1 |
| C1 | 333 | Chrominance reference E amplitude (420 mV p-p) | Least-squares sinusoid at fsc; ratio decoded / truth | ±1.67 % | Figure 10b: ±7 mV on 420 mV |
| C1b | 333 | E relative to the line's burst | C1's amplitude over B1's; ratio decoded / truth | reported | As NTSC C1b: for comparing a burst-referred decoder with one that is not |
| C2 | 332 | D2 subcarrier phase | Phase relative to the line's burst, mean over the treads; difference | ±5° | Figure 9: 60 ± 5°. A PAL-D receiver turns a phase error φ into a saturation loss 1 − cos φ: 0.38 % at 5°, inside C1's ±1.67 % |
| C2e | 333 | E phase | As C2 | reported | Figure 10 gives E no phase |
| C3a | 332 | Differential gain | Per-tread D2 amplitude ratio decoded / truth; spread (max − min) over the 6 treads | ≤ 0.5 % | Figure 9: DG ≤ 0.5 % (definition: BT.1439 Part 1 §3.3.1.3) |
| C3p | 332 | Differential phase | Per-tread phase difference (as C2); spread | ≤ 0.2° | Figure 9: DP ≤ 0.2° |
| C3m | 332 | D2 subcarrier amplitude (280 mV p-p) | Mean of C3a's ratios | ±5 % | Figure 9: 0.28 V p-p ± 5 % |
| C4 | 333 | G1 amplitudes (140, 420, 700 mV p-p) | As C1, per level | ±5 %, ±1.67 %, ±1 % | Figure 10a: ±7 mV on each |
| C4n | 333 | Chrominance non-linear gain | G1's 20 % and 100 % ratios over its 60 % ratio | reported | Not toleranced in Figure 10 |
| B1 | all | Burst amplitude (300 mV p-p) | Least-squares sinusoid at fsc over the burst; ratio decoded / truth | reported | As NTSC B1. BT.1700 Table 2 item 5: 300 ± 30 mV |
| F1 | 20 | Multiburst C3, 0.5, 1.3, 2.3, 4.2 and 4.8 MHz | Least-squares sinusoid amplitude per packet at its own frequency; ratio in dB | ±0.14 dB | Figure 8c: 420 mV p-p ± 7 mV is +0.144 / −0.146 dB. The pinned videosynth's packets are at Figure 8's frequencies (Test material) |
| F1h | 20 | Multiburst C3, 5.8 MHz | As F1 | reported | Outside the PAL video band, 5.5 MHz (decision 3) |
| F2k | 19, 332 | 2T pulse K-factor change | P from a fitted sin² (HAD free), B from L3; `K = ¼ \|B/P − 1\|` (BT.1439 Annex 4 §2.2) on each file; decoded minus truth | ≤ 0.25 % | Figure 7b: K ≤ 0.25 %. The prediction depends on the decoder's video band (Predictions; open item 4) |
| F2d | 19, 332 | 2T half-amplitude duration | From the fit; difference | ±6 ns | Figure 7b: 200 ± 6 ns |
| F3g | 19 | 20T pulse F: chroma-to-luma gain | Least-squares fit of the modulated-pulse model (NTSC F3's, with HAD 2 µs at fsc); ratio decoded / truth | ±2 % | Figure 7c: F within ±1 % of B2. F's peak is half luma and half chroma, so a chroma gain error g moves it by g/2: \|g\| ≤ 2 % |
| F3d | 19 | 20T pulse F: chroma-to-luma delay | From the fit; difference | ±20 ns | §9.1.6: the pre-distortion at 4.43 MHz is −135 ± 20 ns, so a decoder with the matching playback equalisation leaves a residual within ±20 ns |
| T1 | normal-sync | 0H position | 50 % point of the leading sync edge between L2's tip and L1's blanking, sub-sample interpolated; difference | reported | As NTSC T1. Also reported: the slope of the difference against line number, which is 0 when both files carry the 0.0064 sample/line drift |
| T2 | normal-sync | SC/H | +U phase at 0H from the burst (V-switch cancelled as in Frames, step 3), referred to line 1 by the exact advance; difference | reported | As NTSC T2 |
| V3 | 16–18, 329–331 | 24-bit biphase codes | Decode per §10.1 (Figure 14: 2 µs cells) | 100 % correct | Codes are digital. V1 and V2 have no PAL counterpart |
| N1 | 22, 335 | Video SNR | 700 mV over the rms of 12–61 µs, low-passed to 5.5 MHz, unweighted (BT.1439 Part 1 §3.2.1) | reported; flagged below 30 dB | Lines blank by §9.1.3; §12.2.2: ≥ 30 dB unweighted at blanking. Band: decision 3. ld-decode measures its own black SNR on line 22 too (`blacksnr_slice`) |
| P1 | active | Composite picture difference | RMS over each active line, per frame | reported | As NTSC P1: for triage only |

**The model's own share.** Derived as on NTSC
([S7](disc-model/s07-recording-limiter.md), PAL section): a tenth of the
±7 mV level threshold is 0.7 mV, 800 Hz at 8/7 kHz/mV, and an edge error
δt moves the frequency read from one half-cycle by `δf = 2f²·δt`. At
12.357 MHz, the largest pre-emphasised carrier (a step to white from the
pilot's trough), `δt = 800 Hz / (2 · (12.357 MHz)²)` = 2.62 ps. The PAL
S2 + S5 + S7 budget is therefore **2.6 ps** per edge, at Fm = 6 × 4fsc
(S2 uses 1.49 ps of it). 2.6 ps is 0.004° at fsc, against C3p's 0.2°.

### Servo-referenced measurements

The pinned ld-decode adapts parts of its PAL decode to the very VITS that
these measurements read (`lddecode/main.py`, `metrics.py`, `decoder.py`):

| Servo | Default | Reads | Measurements it holds |
|-------|---------|-------|-----------------------|
| MTF level servo | on (`--no_mtf_servo` to stop), reference `2t` | 2T pulse-to-bar ratio, line 19 of both fields (19 and 332) | F2k |
| Chroma DG/DP servo | on (`--no_chroma_dg`) | Modulated staircase on line 19 of second fields (332), D2 | C3a, C3p |
| Auto chroma | on (`--no_auto_chroma`) | Burst level, bounded by the line 20 multiburst | C1, C4, F1 at 4.0–4.8 MHz |
| VITS white level | off (`--vits_white_level`) | B2 on line 19 | (L3, if enabled) |

With the defaults, F2k, C3a, C3p and the chroma levels test the servo's
hold on its own target as well as the decode. So **each PAL baseline is
decoded twice** (user decision):

- **defaults:** `ld-decode --PAL` (with `-m 0` where the RF has no MTF);
- **servos off:** the same plus `--no_mtf_servo --no_chroma_dg
  --no_auto_chroma`.

F2k, C3a, C3p and the chroma-level rows (C1, C1b, C3m, C4, and F1 at
4.0–4.8 MHz) are judged on both decodes and reported separately. Every
other measurement is judged on the defaults decode and reported for the
servos-off decode.

### Readout MTF and decoder settings

The method is NTSC's
([NTSC: readout MTF](ntsc-round-trip-metrics.md#readout-mtf-and-decoder-settings)):
the RF keeps the S11 readout MTF, and at the inner radius and on CLV the
chroma and F1 results test the decoder's MTF compensation against
[S11](disc-model/s11-optical-readout.md). The PAL numbers differ. The
temporal cut-off is `fc = 2·NA/λ · v` (S11; NA 0.40, λ 632.8 nm, §11.1),
and the equaliser is the exact inverse only below 0.833·fc
([S12](disc-model/s12-player-front-end.md)):

| Disc | v | fc | 0.833·fc |
|------|---|----|----------|
| CAV, 55 mm (25 rev/s, §4.7.1) | 8.64 m/s | 10.92 MHz | 9.10 MHz |
| CAV, 145 mm | 22.78 m/s | 28.80 MHz | 23.99 MHz |
| CLV, 8.4 m/s (§4.7.2 lower limit) | 8.40 m/s | 10.62 MHz | 8.85 MHz |
| CLV, 9.5 m/s (§4.7.2 upper limit) | 9.50 m/s | 12.01 MHz | 10.00 MHz |

The chroma's first upper FM sideband is the carrier plus fsc: 11.53 MHz at
blanking (7.1 MHz), 11.93 MHz on the 350 mV grey of line 333 and
12.33 MHz at white. That lies **above fc** on the 55 mm CAV disc and on
every CLV disc (fc reaches 12.33 MHz only at 9.76 m/s, above §4.7.2's
range). On CAV it clears fc from a radius of 58.1 mm at blanking and
62.1 mm at white, and 0.833·fc from 74.6 mm at white. So:

- at 55 mm and on CLV the RF carries no upper chroma sideband for the
  decoder to compensate, and the chroma level after compensation is a
  prediction of the S11 PAL section, not 0 (open item 5);
- the same holds for F1 packets above about fc − 7.5 MHz on line 20's
  350 mV pedestal: 3.4 MHz at 55 mm, so the 4.0 and 4.8 MHz packets;
- the equaliser bisection run cannot test chroma below 74.6 mm. For chroma
  at the inner radius and on CLV, the bisection is the carrier diagnostic,
  which has no MTF, as on NTSC.

**ld-decode settings.** Every baseline is decoded with `ld-decode --PAL`
and its defaults, and again with the servos off (Servo-referenced
measurements), both with the default CVBS output. RF that carries no MTF (the carrier
diagnostic, the equaliser run) needs `-m 0`, as on NTSC; the carrier
diagnostic checks that `-m 0` gives a flat channel before any disc baseline
is judged. The command line is recorded with each result.

## Predictions

The ideal disc's prediction is the truth, within the model's share
(above), unless a row says otherwise. "Ref" is the PAL reference
demodulator (plan Task 6.3), written from IEC 60856 alone, with the
§9.1.6 playback equalisation and Figure 12's de-emphasis. The baselines are
plan Task 7.3's: the carrier diagnostic, CAV at 55 mm, CAV at 145 mm and
CLV (speed: open item 7). "Ref, carrier" is from plan Task 6.3
(`verify_stages.py --standard pal`, 2026-12-05), on the measurements it
scores so far, worst window; the other results are filled in by Task 7.5.
For F2k,
C3a, C3p and the chroma-level rows each ld-decode cell holds two results,
defaults / servos off.

| # | Prediction | Basis | Ref, carrier | Carrier | CAV 55 mm | CAV 145 mm | CLV |
|---|------------|-------|---|---|---|---|---|
| L1, L3–L8 | 0 mV, within 0.7 mV | Model's share | L1 −0.50 mV; L3–L6 within 0.05 mV (L7, L8 not scored) | — | — | — | — |
| L2, PB1 | 0 mV; PB1 ratio 1 on the reference, the upper half only from ld-decode | Model's share; ld-decode's clamp | — | — | — | — | — |
| C1, C4 | 0 % on the carrier diagnostic and at 145 mm. At 55 mm and on CLV: open | MTF (open item 5) | C1 −0.32 %; C4 −0.12 to −0.61 % | — | — | — | — |
| C2, C3p | 0°, within 0.004° | Model's share | — | — | — | — | — |
| C3a, C3m | 0 % | Model's share | — | — | — | — | — |
| F1 | 0 dB on the carrier diagnostic and at 145 mm. At 55 mm and on CLV, the 4.0 and 4.8 MHz packets: open | MTF (open item 5) | within 0.059 dB, 0.5–5.8 MHz | — | — | — | — |
| F2k | Band-dependent: an ideal low-pass at 5.5 MHz raises the fitted 2T peak by 1.02 % (ΔK 0.26 %), at 6 MHz by 0.50 % (0.13 %), at 2fsc by −0.03 % | sin² pulse, HAD 200 ns, through an ideal low-pass; the reference's band sets its row (open item 4) | — | — | — | — | — |
| F2d | 0 ns within the band effect of F2k | as F2k | — | — | — | — | — |
| F3g, F3d | 0 %, 0 ns | §9.1.6 pre-distortion and its equalisation are complementary | — | — | — | — | — |
| T1, T2 | 0 on the reference | Same lattice | — | — | — | — | — |
| V3 | every code exact | — | — | — | — | — | — |
| N1 | Ideal disc: no disc noise; the floor is the capture's quantisation. With surface noise: the S9 PAL prediction. The noise key is standard-neutral (CNR in 30 kHz at 802 pits/mm, referred to 10.1 m/s), so at 55 mm a key of about 63 dB (62.6 dB) is needed to clear 30 dB (S9 PAL section) | S9; open item 6 | — | — | — | — | — |

## Audio and EFM

The method of the NTSC document's
[Audio and EFM](ntsc-round-trip-metrics.md#audio-and-efm) section, run by
`scripts/round_trip.py` with `--standard pal` (plan Task 7.3), through
`scripts/audio_compare.py` (AU1–AU7) and `scripts/efm_compare.py`
(EF1–EF5) once they read PAL.

**A PAL run has analogue audio or EFM, never both.** On a PAL disc with
EFM "the analogue audio subcarriers shall not be recorded" (IEC 60856
Amendment 2 §13.4; programme status code mode 2, `0010`, Amendment 2
Appendix C). So the analogue programme and the EFM programmes are separate
discs, and every analogue level is −26 ± 1 dB (§7.2.2), every EFM level
−27 ± 1 dB (Amendment 2 §13.1.5). NTSC's −30 dB analogue level with EFM has
no PAL counterpart.

### Test material

The videosynth projects of plan Task 7.1, each PAL CAV with the round
trip's VITS and VBI and no `laserdisc.channel` impairments, with the NTSC
programmes' sections frame for frame (set in Task 7.1):

| Disc | Content | Status code (Appendix C, Amendment 2) | Used by |
|------|---------|---------------------------------------|---------|
| Analogue audio | Pair 0: Silence, ToneI, ToneII, Sweep, Multitone, as NTSC; 1920 samples per frame (CVBS audio data) | mode 0, stereo | AU1–AU7 |
| EFM audio | Lead-in TOC (P frame 22, digital stereo; Amendment 2 §13.5.2), digital silence, tones, sweep, lead-out | mode 2 | EF1–EF3, EF5 |
| EFM data | A sector image with a gap, as NTSC's DataA, DataGap and DataB | mode 2 | EF1, EF2, EF4 |

### Alignment

- **Analogue.** As NTSC. ld-decode's CVBS writer gives `<out>_audio_0.wav`,
  48 kHz, 24-bit, synchronous to its frames at exactly 1920 samples per PAL
  frame (`lddecode/cvbs.py`), the same grid as the truth.
- **EFM.** As NTSC. There are 7350/25 = 294 EFM frames per PAL frame
  (Fs = 1764/625 fH, Amendment 2 §13.2).
- **PCM and sectors.** As NTSC, through decode-orc with `zero_pad`. PAL
  subcode Q is ADR 4, mode 4 (Amendment 2 §13.5.1); whether the pinned
  decode-orc reads it is open item 10.

### Measurements

| # | Measurement | Prediction | Threshold | Derivation |
|---|-------------|------------|-----------|------------|
| AU1 | Level | −11.39 dB: ld-decode's full scale is 371 081 Hz of deviation for both standards (`lddecode/dsp.py`, `dsa_rescale_and_clip`), against 100 kHz at 100 % (§8.1) | ±0.1 dB | §8.3 and Figure 5: t₁ = 75 ± 1.5 µs, as NTSC; it moves the 1 kHz gain by −0.031 / +0.032 dB, and ±0.1 dB is three times that |
| AU2 | Frequency response | 0 dB re 1 kHz | ±0.5 dB to 15 kHz; reported to 20 kHz | As NTSC: t₁ ± 1.5 µs gives −0.141 / +0.137 dB at 15 kHz |
| AU3 | THD+N | ≤ −100 dB from the disc (A4 budget) | reported; flagged above −60 dB | As NTSC |
| AU4 | Signal-to-noise ratio | ≤ −100 dB from the ideal disc | reported; flagged above −60 dB | As NTSC |
| AU5 | Crosstalk | ≤ −100 dB from the disc; the PWM products at 43.75 fH and 68.25 fH are open item 12 | reported; flagged above −60 dB | As NTSC |
| AU6 | Polarity | Set by A4's PAL choice: §8.2 allows either polarity, the same for both channels (open item 11). ld-decode negates its output, as on NTSC | reported | Polarity is a convention |
| AU7 | Delay | — | reported | As NTSC |
| EF1 | t-value error rate | 0 on the ideal disc | reported; judged through EF2 | As NTSC |
| EF2 | BLER | 0 on the ideal disc | ≤ 3 × 10⁻² (recommended); ≤ 8 × 10⁻² (limit) | Amendment 2 §13.1.6, the same values as NTSC. Method as NTSC; the run-in after a restart is one PAL video frame, 294 EFM frames (NTSC: 246, one NTSC frame), which still covers twice the worst relock (21) plus CIRC's 109 |
| EF3 | Digital audio | identical | identical | As NTSC |
| EF4 | Data sectors | identical | identical | As NTSC |
| EF5 | Subcode | identical | 100 % | As NTSC, Q blocks in mode 4 |
| AV1 | Video with analogue audio | L1–P1 as an A/B against the same disc without audio: no change beyond each threshold | each video threshold | The subcarriers move the carrier's edges symmetrically (S6), which an FM demodulator ignores to first order |
| AV2 | Video with EFM | As AV1, against the same disc without EFM | each video threshold | As AV1 |

Comparator checks, as NTSC, before any disc: the truth WAV against itself
confirmed and at +0.5 dB refuted; the truth `.efm` with no erroneous block,
and with one t-value in 10³ changed, BLER above zero.

### CX

PAL has CX (§8.4, Appendix B; Amendment 2 replaces Figure B.3, the
bilingual encoder). The method is NTSC's
([CX](ntsc-round-trip-metrics.md#cx)): the truth of a CX run is A2's
output, read from its `audio_compressor` tap; CX0 reads the programme
status code (`8DC…` on, `8BA…` off; Amendment 2 C.1) from line 16 of
frame 100; CX1 checks that ld-decode applies no expansion (±0.1 dB,
AU1's); and AV1 compares the video with A2 on and off.

**Test material.** `tests/functional/projects/pal_cx_round_trip_videosynth.yaml`
(330 frames) is the analogue programme's disc, frame for frame, with the
status code saying CX on (`8DC000`) on every programme-area frame and the
NTSC CX programme's levels: the tones at −30 dBFS, the sweep at −40 dBFS,
and the multitone 20 dB down (`audio_cx_multitone.wav`). It has no EFM: a
PAL disc with analogue audio carries none (§13.4).

**Runs.** As NTSC's: `cx_carrier` and `cx_cav_inner` record it with A2
on, at −26 dB; `cx_off_carrier` and `cx_off_cav_inner` record the same
programme with A2 off, where the status code disagrees with the audio by
design. Each is decoded once, with ld-decode's defaults
(`--audio cx_off_carrier cx_carrier cx_off_cav_inner cx_cav_inner`).

**Predictions.** CX0: CX on, agreeing with `audio_compressor.enabled` on
the A2-on runs. CX1: 0 dB, ld-decode's output following the recorded
programme, within ±0.1 dB. AU2 and AU3 as the analogue disc reads them
(PAL-A1, PAL-A2), AU3 with A2 on being the recorded programme's own (the
tones still settling on A2's 2 s integrator). AV1: the analogue disc's
pattern, noise at the comparator's floor on the carrier diagnostic and
the disc effect at 55 mm, because A2 changes the subcarriers' frequencies
and not their amplitude.

## Impairments and tolerances

Plan Phase 8. Every run is an A/B against the same disc or programme without
the one change, judged as on NTSC
([NTSC: disc impairments](ntsc-round-trip-metrics.md#disc-impairments-plan-task-85),
[NTSC: impairments with audio and EFM](ntsc-round-trip-metrics.md#impairments-and-tolerances-with-audio-and-efm)).

**Video (plan Tasks 8.1 and 8.3).** `scripts/round_trip.py --standard pal
--variants --sweep`. Each run is decoded twice, with ld-decode's defaults
and with its servos off (Servo-referenced measurements). Each decode is
judged against the same decode of its reference, frame by frame: an A/B is
**confirmed** when every paired frame changes by no more than the
measurement's threshold, so the baseline's own discrepancies (PAL-U1 to
PAL-U4) cancel. Reported measurements give their mean change. The
reference demodulator is not run on the A/B runs, as on NTSC (plan Task
8.5 there).

**The settings.** The disc effects are properties of the disc in space and
of the optics, so their settings are NTSC's (S8, S9, S11 and S12 notes,
PAL). IEC 60856 sets these:

| Effect | PAL setting | Basis |
|--------|-------------|-------|
| Eccentricity at the time-base limit | 51.8 µm at 55 mm (11.99 µs p-p), 52.3 µm at 145 mm (4.60 µs) | §4.19.1, S10 PAL: 51.84 and 52.39 µm |
| Eccentricity beyond it | 80 µm at 55 and 145 mm | §4.18.1: 160 µm of radial deviation per revolution |
| Time-base error | 11.9 µs p-p at 25 Hz and 0.74 µs at 100 Hz (55 mm); 4.5 µs at 25 Hz (145 mm) | §4.19.1: 12 µs and 4.6 µs at the 25 Hz corner, 12 dB/octave above it (12 × (25/100)² = 0.75 µs) |
| Surface noise at the §12.2.2 limit | 62.6 dB at 55 mm, 50.3 dB at 145 mm, 63.5 dB on CLV 8.4 m/s | ld-creator's validator, to 0.1 dB (S9 PAL: 62.6, 50.3 and 63.5 dB) |
| Surface noise, typical disc | 63 dB (NTSC: 60 dB) | NTSC's 60 dB gives 27.4 dB at 55 mm, outside §12.2.2; 63 dB is the upper end of Badger & Allen's 58–63 dB |
| Surface noise with 0.8 µm pits, crosstalk and the player | 66 dB | The pits lower the carrier by 3.25 dB, so §12.2.2 needs 65.9 dB (63 dB gives 27.2 dB) |
| Aperture corrector thresholds | 0.49, 0.51 at 55 mm (NTSC 0.45, 0.55) | S8: at PAL's 8.64 m/s the corrector's strength is k = 0.482, and the threshold must lie in k … 1 − k |
| Outer CAV start of the 145 mm sweep points | 144.8333 mm, the committed baseline's | NTSC's sweep points start at 144.83 mm, 3.3 µm inside their baseline |

`cav_inner_equalised` is NTSC's MTF bisection baseline on PAL
(`pal_round_trip_cav_inner_equalised.yaml`, S12's inverse equaliser,
decoded with `-m 0`).

**What the RF carries** (derived before the runs by
`scripts/impairment_predictions.py`, from the stage notes' models through
`rf_analysis.py`; not fitted to the runs). The readout columns use the S11
note's narrow-band estimate at the 7.1 MHz blanking carrier, against the
ideal disc at the same speed, for a decoder that compensates the nominal
readout only. At CAV 55 mm and on CLV the chroma's upper sideband lies
beyond the optical cut-off, so chroma is read on its lower sideband and
the estimate is an estimate only (S11 note, PAL). The aberration and
crosstalk rows reproduce the S11 PAL tables.

| Effect | Setting | RF level at the carrier | Chroma (4.43 MHz) | F1 at 1.3 / 2.3 / 4.2 / 4.8 MHz | Chroma–luma delay |
|--------|---------|-------------------------|-------------------|---------------------------------|-------------------|
| Pit geometry | 0.8 µm, 45°, 55 mm | −3.25 dB | +0.85 dB (+10.3 %) | +0.20 / +0.50 / +0.85 / +0.84 dB | 0 |
| Pit geometry | 0.6 / 0.7 / 1.0 µm, vertical walls | −5.19 / −4.08 / −1.85 dB | +0.99 / +0.90 / +0.59 dB | 4.2 MHz +0.99 / +0.90 / +0.59 dB | 0 |
| Focus | 1.3 µm, 55 mm | −0.41 dB | +0.17 dB (+2.0 %) | −0.02 / −0.03 / +0.14 / +0.22 dB | 0 |
| Focus | 0.65 µm, 55 mm | −0.10 dB | +0.04 dB | within 0.05 dB | 0 |
| Focus | 2.49 µm, 145 mm | −0.92 dB | +0.24 dB (+2.8 %) | +0.02 / +0.08 / +0.22 / +0.28 dB | 0 |
| Focus | 1.3 µm, CLV 8.4 m/s | −0.39 dB | +0.14 dB | −0.04 / −0.06 / +0.11 / +0.19 dB | 0 |
| Tilt | 7.07 + 7.07 mrad, 55 mm | −0.22 dB | −0.07 dB (−0.8 %) | −0.06 / −0.15 / −0.09 / −0.03 dB | +17.2 ns |
| Tilt | 10 mrad tangential | −0.30 dB | −0.13 dB (−1.4 %) | −0.09 / −0.24 / −0.16 / −0.07 dB | +23.9 ns |
| Tilt | 10 mrad radial | −0.15 dB | −0.01 dB | within 0.07 dB | 0 |
| Player `bbc_vlp830` | 55 mm | −0.19 dB | +0.15 dB (+1.7 %) | +0.03 / +0.07 / +0.14 / +0.16 dB | −1.1 ns (and a common delay of about 22 ns) |
| Phase-pit readout | 0.8 µm, against the same pits read linearly | +3.53 dB | −2.90 dB (−28 %) | −0.61 / −1.55 / −2.83 / −3.00 dB | 0 |
| Phase-pit readout | 0.4 µm, 55 mm / 145 mm / CLV | −0.22 / −0.17 / −0.26 dB | +0.04 / −0.10 / +0.09 dB | within 0.12 dB | 0 |
| Cutting exposure | 0.6 µm spot, θ = 0.5; the corrector at θ = 0.5 | Edges move only where neighbouring pits differ | No change | No change | 0 |
| Cutting exposure | θ = 0.4 … 0.6 | Duty cycle 60 … 40 %, so a carrier 2nd harmonic at 14.2 MHz: beyond the 10.92 MHz cut-off at 55 mm, passed at 145 mm | No change in the video band: the zero-crossing midpoints, which carry the FM, do not move | — | — |

The phase-pit rows read each sideband through the fundamental of a 50 %
pit train at that spatial frequency, a further approximation for a
non-linear readout. On NTSC the full-chain prediction
(`chroma_prediction.py`) replaced the narrow-band one for the phase pits
(finding U8); its PAL port is not made (Departures, plan Phase 8 result).

Time base (S10). δ is the relative frequency modulation, e/r or π·f·A:

| Effect | Setting | In the RF | A decoder with no time-base correction |
|--------|---------|-----------|----------------------------------------|
| Eccentricity | 51.8 µm, 55 mm | δ = 9.42 × 10⁻⁴, ±6.69 kHz at blanking | With fixed constants ±5.85 mV at blanking; clamped to each line's blanking ±0.66 mV at white; with each line aligned at its sync, chroma drifts by 96° along the line |
| Eccentricity | 52.3 µm, 145 mm | 3.61 × 10⁻⁴, ±2.56 kHz | ±2.24 mV; ±0.25 mV; 37° |
| Eccentricity | 80 µm, 55 / 145 mm | 1.46 × 10⁻³ / 5.52 × 10⁻⁴ | ±9.04 / ±3.43 mV; ±1.02 / ±0.39 mV; 149° / 56° |
| Time-base error | 11.9 µs at 25 Hz; 0.74 µs at 100 Hz; 4.5 µs at 25 Hz, 145 mm | 9.35 × 10⁻⁴; 2.33 × 10⁻⁴; 3.53 × 10⁻⁴ | ±5.81 / ±1.44 / ±2.20 mV; ±0.65 / ±0.16 / ±0.25 mV; 95° / 24° / 36° |

Noise (S9, S12), the video SNR at blanking at the run's slower end, for a
flat receiver: surface noise 70 / 65 / 63 dB at 55 mm gives 37.4 / 32.4 /
30.4 dB; each §12.2.2 limit gives 30.0 dB; detector noise 70 / 60 dB gives
45.9 / 35.9 dB; the 0.8 µm pits with surface noise at 66 dB, detector noise
at 70 dB and the player give 29.7 dB (the validator, which leaves out the
detector noise and the player, gives 30.0 dB). Each adds random changes to
every frame's measurements, with no mean change. Crosstalk (S11), each
neighbour at the blanking carrier with 0.8 µm pits: −60.8 dB at 55 mm,
−52.8 dB at 145 mm and −69.7 dB on CLV at the 1.6667 µm pitch; −43.9 and
−56.3 dB at 1.4 and 2.0 µm at 55 mm. In CAV the neighbours are the frames
before and after, so they add a faint copy of them; no judged measurement
is expected to change.

**Hypothesis.** For a disc inside its IEC 60856 tolerances, a decoder that
meets the standard recovers the same picture as from the ideal disc: every
judged measurement's A/B change is within its threshold. Where a row above
predicts a change beyond a threshold, a decoder that does not measure and
correct the response will show it.

**Audio and EFM (plan Task 8.2).** `--audio-impairments`, on the inner CAV
disc unless named, each effect on the analogue disc (`analogue_<…>`, −26 dB)
and separately on the EFM audio disc (`efm_audio_<…>`, −27 dB), against the
same disc without it. AU1 and AU2 are judged by their change, AU3–AU5 are
reported, EF2 is judged against Amendment 2 §13.1.6 with EF3 and EF5 as on
the baselines, and the video A/B is reported:

| Effect | Setting | Against | Prediction |
|--------|---------|---------|------------|
| Surface noise | 62.6 dB at 55 mm; 63.5 dB on CLV (§12.2.2 limits) | the ideal disc | AU4 added −68.6 / −68.6 dB (I / II) at 55 mm, −69.4 / −69.3 dB on CLV (`rf_analysis.predicted_audio_noise_db`, as NTSC). Lower than NTSC's −57.4 dB: the PAL subcarriers lie at 0.68 and 1.07 MHz, where the readout passes more and the noise density is lower. BLER within 3 × 10⁻² |
| Time-base error | 11.9 µs p-p at 25 Hz | the ideal disc | A decoder on the nominal clock: a 25 Hz tone of fa·π·f·A = 639 Hz (I) and 997 Hz (II) of deviation, AU4 −43.9 and −40.0 dB (at the edge of the 20 Hz–20 kHz band). One that follows the time base: no change. BLER unchanged |
| Time-base error | 0.74 µs p-p at 100 Hz | the ideal disc | As above: 159 and 248 Hz, AU4 −56.0 and −52.1 dB, or no change |
| Pit geometry | 0.8 µm, 45°, linear readout | the ideal disc | No change beyond the thresholds: the subcarriers are FM and the EFM is sliced, and the pits change only their read level |
| Crosstalk | as above, adjacent tracks recorded | the pit-geometry disc | No change: the neighbours carry the same programme one frame earlier and later |
| Phase-pit readout | 0.8 µm against the linear 0.8 µm; 0.4 µm against the ideal disc | as named | The phase-pit readout's replica of the video below the carrier (NTSC finding U8) falls in the subcarrier and EFM bands: AU4 and BLER may rise; reported |

**Tolerance sweep (plan Task 8.3)**, each key at both edges of its IEC 60856
tolerance on the inner CAV disc, against the nominal settings: the video
keys by `--sweep sweep_tolerance_*`, the audio and EFM keys by
`--audio-tolerance`. Predictions derived from the tolerance (results under
Results):

| Key (tolerance) | Edges | Prediction |
|-----------------|-------|------------|
| Blanking carrier (§9.2.2, 7.1 MHz ± 50 kHz) | 7.05, 7.15 MHz | A decoder that takes blanking at 7.1 MHz: every level moves by ∓43.75 mV (50 kHz at 8/7 kHz/mV). One that clamps to the back porch: no change |
| Deviation (§9.2.3, 800 ± 20 kHz) | 780, 820 kHz | A decoder at the nominal 8/7 kHz/mV: levels from blanking scale by −2.5 / +2.5 % (B2 ∓17.5 mV), chroma ratios by the same. One that scales by the VITS white bar: L3 unchanged |
| Video pre-emphasis (Figure 12, t₁ 400 ± 8 ns, t₂ 100 ± 2 ns) | t₁ 392, 408 ns; t₂ 98, 102 ns | Read with the nominal de-emphasis, re 0.5 MHz: F1 ±0.11 dB at 1.3 MHz, ±0.16 dB at 2.3 MHz, ±0.20 dB at 4.2 MHz, ±0.21 dB at 4.8 MHz; C1 −3.7 … +3.8 % at fsc (re DC); F3d ±2.3 ns at 4.43 MHz re 0.5 MHz. These are the worst corner, t₁ and t₂ moving in opposite directions; one key at a time moves about half as much |
| Group-delay pre-distortion (§9.1.6, Figure 11) | every point at its early edge (+5 ns at 2 MHz … −150 ns at 4.8 MHz) or late edge (−25 … −250 ns) | F3d moves by +20 / −20 ns, the tolerance at 4.43 MHz |
| Audio pre-emphasis (§8.3, Figure 5, t₁ 75 ± 1.5 µs) | 73.5, 76.5 µs | AU1 −0.031 / +0.032 dB; AU2 re 1 kHz −0.141 / +0.137 dB at 15 kHz and −0.142 / +0.138 dB at 20 kHz |
| Analogue level (§7.2.2, −26 ± 1 dB) | −27, −25 dB | AU1, AU2 unchanged (FM). Where the AU4 floor is additive interference, it moves by minus the level change |
| Deviation at full scale (§8.1, peak ±150 kHz) | 119.5 kHz (one edge: the round-trip programme peaks at ±125.42 kHz at 100 kHz) | ld-decode reads full scale at a fixed 371 kHz: AU1 +1.55 dB (20·log₁₀ 1.195), refuted by AU1's ±0.1 dB by design; AU2 unchanged |
| EFM level (Amendment 2 §13.1.5, −27 ± 1 dB) | −28, −26 dB | BLER within 3 × 10⁻²; EF3 identical |
| EFM high-pass and pre-emphasis (Amendment 2 Figure 25: t₁, t₂, t₃) | 70, 80 µs; 4.9, 5.1 µs; 312, 324 ns | BLER within 3 × 10⁻²; EF3 identical (Figure 25's values equal NTSC's Figure 24) |
| EFM low-pass cutoff (Amendment 2 §13.1.2, derived) | 1.7497, 1.7578 MHz | As above: the network is NTSC's (Figure 24 equals NTSC's Figure 23), and so is the derived tolerance (E2 note, "Cutoff tolerance") |

The figures for Figure 12 and Figure 5 were computed from the transfer
functions at the corner values.

## Dropouts

The NTSC document's [Dropouts](ntsc-round-trip-metrics.md#dropouts)
applies unchanged: the same comparator (`scripts/dropout_compare.py`),
alignment, measurements DO1–DO6 and A/B over untouched frames (HLD
open-points plan Task 3.1). Each decode of a PAL run, with ld-decode's
defaults and with its servos off, is scored against the same decode of
its reference. What PAL changes:

- **Test material.**
  - The committed pair is `pal_round_trip_cav_inner_dropouts.yaml`, with
    spots at 10 per cm² and the S9 defaults otherwise.
  - The sweep is NTSC's, with one exception. The size point near the
    bound is `size_800` (800–840 µm, 97 µs at 8.64 m/s), since §12.2.1's
    100 µs is 0.864 mm at PAL's slower track.
  - IEC 60856 Amendment 2 §13.4 puts analogue audio and EFM on separate
    discs, so the audio runs are those of the NTSC table on each disc in
    turn: `analogue_<…>_dropouts*` and `efm_audio_<…>_dropouts*`. The CLV
    run is at 8.4 m/s.
- **The tolerance.** The spot's edge is 0.22 µs at 8.64 m/s.
- **DO4.** The active line is 11–62 µs, and the threshold is L1's
  ±7 mV.
- **The frames.** Truth and decode index 709 379-sample frames. A sample's
  line is the last line whose 0H (`cvbs_compare_pal.zero_h`) is at or
  before it.

### Predictions

Written 2026-12-07, before the runs. NTSC's predictions 1–9 hold as
written. The edges are 20 % slower at PAL's speeds, which changes nothing
in them. In addition:

- **False alarms at 145 mm.** ld-decode marks about 9 dropouts a frame
  (2 715 rows over 294 frames) on the ideal EFM audio disc at 145 mm, a
  disc without defects. So the reference's decode at 145 mm is expected
  to show false alarms, and `sweep_dropouts_145mm` the same number per
  frame.
- **P3 on PAL.** No PAL capture with EFM is catalogued (PAL-G1), so the
  model's BLER against the dropout rate is reported without a real disc to
  compare.

## Playback events

The NTSC document's [Playback events](ntsc-round-trip-metrics.md#playback-events)
applies: the same comparator (`scripts/playback_compare.py`), runs,
alignment, measurements J1–J6, comparator check and predictions
(playback-events plan, Task 2.1). `round_trip.py --standard pal --playback`
runs them. What PAL changes:

- **Test material.** The runs and their frames are NTSC's. The lead-in and
  lead-out programmes are `scripts/projects/pal_{cav,clv}_lead_in_out_videosynth.yaml`,
  with the same frames (the picture stop at frame 39 on CAV), the IEC 60856
  §10.1 codes and the round trip's test signals on lines 19, 20, 332 and
  333 (§9.1.3), on which J2 and the reference demodulator measure. The CLV
  disc is at 8.4 m/s. IEC 60856
  Amendment 2 §13.4 puts analogue audio and EFM on separate discs, so J5
  runs on the analogue disc (`analogue_skips`, against `analogue_forward`)
  and J6 on the EFM audio disc (`efm_audio_skips`, against
  `efm_audio_forward`), each with NTSC's `audio_skips` play.
- **The decodes.** Each run and its reference are decoded with ld-decode's
  defaults. Its servos (MTF, chroma DG, chroma level) settle during its
  calibration, in the first 6 frames of the baselines' logs, before the
  first event.
- **The fields.** A frame's fields are lines 1–312 and 314–625 (line 313 is
  shared and left out). A read's identity is its biphase codes on lines
  16–18 or 329–331. Its parity is from line 19 (field 1's B2, D1, 2T and
  20T signals) and line 332 (field 2's), 313 lines apart. A frame whose
  two lines are the same (one without test signals) gives no parity of its
  own, and a decoded field's slot stands for it.
- **J2** is L1–P1 on the field's own lines: lines 19 and 20 on field 1,
  332 and 333 on field 2, and T2 (from field 1's bursts) on field 1.
- **J3.** A line is within the threshold when its rms over 11–62 µs is
  within L1's ±7 mV.
- **J4** is V3: PAL has no FM code or white flag.
- **J6.** The run-in after a splice is one PAL video frame, 294 EFM
  frames.

### Predictions

Written 2026-12-10, before the runs. NTSC's predictions 1–9 hold as
written, with these PAL differences:

- **The 4-frame sequence.** A still frame, a step and every jump by an
  odd number of tracks break PAL's 4-frame (8-field) sequence. The
  chroma measurements refer to the same line's burst, and ld-decode's
  CVBS output keeps each line's own subcarrier, so J2 is unaffected.
- **The decoder's start.** ld-decode leaves out the first 4 frames
  (8 fields) of a run, as on every PAL baseline.

## Signal loss and artefacts

The NTSC document's [Signal loss and artefacts](ntsc-round-trip-metrics.md#signal-loss-and-artefacts)
applies: the same runs, alignment, measurements J7, J8, R1, R2 and A1–A3,
comparators' checks and predictions (signal-loss plan, Phase 3).
`round_trip.py --standard pal --signal-loss` runs them. What PAL changes:

- **Test material.**
  - `crossing_still` crosses each track in 1500 µs, within PAL's field
    blanking (1612 µs): the first 23 lines of the field after the jump.
  - `crossing_scan`'s 1873 µs reach about line 29.
  - `open_loop`'s 45 ms are 1.13 revolutions at 25 Hz: the loop closes
    one track back, 0.13 pitch off, settling over about 90 ms. On the
    8.4 m/s CLV disc they are 1.1 revolutions.
  - `start_up` has the same keys. The loop closes 25 tracks back, on
    frame 3 again, and the run is 226 fields.
  - There is no `spurs_v2600` run: the CLD-V2600 is an NTSC player.
- **The decodes** are ld-decode's defaults, as for the playback events.

### Predictions

Written 2026-12-12, before the runs. NTSC's predictions 1–8 and 10 hold
as written, with these PAL differences:

- **Prediction 1.** The codes on lines 16–18 are read in the middle of
  the crossing's last third, 0.2–0.3 pitch from the new track, where the
  RF is down a few dB: the partial read's codes may not decode, but it is
  not judged.
- **Prediction 8.** PAL's deviation is 1.14 MHz per volt and its carrier
  lower, so LD-V4300D's 8.4682 MHz line beats 0.6 MHz (white) to 1.4 MHz
  (black) from it, at 6–14 mV peak before the de-emphasis. The window
  means average the beat, so the judged measurements stay within their
  thresholds; P1 rises by up to 7 mV rms.
- **Prediction 9 (A2).** `--V4300D_coherent_subtract` removes most of the
  8.4682 MHz line's P1: A2's P1 within 1 mV of the clean decode's. The
  option is built for this player's 8.4672 MHz clock; the measured line is
  100 ppm above that, a crystal's tolerance.

## Results

For each baseline and measurement, the comparator writes the minimum, mean
and maximum over the scored frames, the number of frames outside the
threshold and the verdict, with the tool versions and pins.
`scripts/round_trip.py --standard pal` regenerates them
(`build/round_trip_pal/results.md`, with the full tables).

### Baseline results (plan Task 7.5)

**Tools.** ld-creator `9edbb48` with the working tree (Phase 7 changed only
`scripts/`, tests and documents, so the binary is Phase 6's); videosynth
`657aff5` (flake pin `657aff5bd60ca76007febc86f1a33abecbbcd68e`); ld-decode
`8.0.0pre1+git.d6055b3` (flake pin
`d6055b303f67869d005a23619e886453ff73130d`); decode-orc flake pin
`2004e5c41b2d64a78254b02a5c0bd934c7133ea0`.

**Resolved projects.** Each baseline's committed project
([`tests/functional/projects/`](../../tests/functional/projects/)) with
every other key at its PAL ideal default: S3 on with the Figure 11 table;
pre-emphasis 400/100 ns; 7.1 MHz blanking carrier, 0.8 MHz deviation; pitch
1.6667 µm; NA 0.40, rim intensity 0.23, HFMI 0.2714; `iec_reference` front
end with no equaliser; `domesday_duplicator` capture at 0.75 of full scale.
The truth's SHA-256 is
`7259898bcc6ec8b30ea05d5f52cd69c6b89daa5261f99a50796e9582ead80e24`, and the
RF's:

| Baseline | Project | ld-decode | RF SHA-256 |
|----------|---------|-----------|------------|
| Carrier diagnostic | `pal_round_trip_carrier.yaml` | `ld-decode --PAL -m 0` | `415a460dff1c49d99aae9e85a6eb8c7e86ab6bb789c8dbb15af59d241fd24842` |
| Ideal disc, CAV, 55 mm | `pal_round_trip_cav_inner.yaml` | `ld-decode --PAL` | `b647f3937586c45c258a0ca5b5a2ad589632ed61f284c42120625c070a6ba2b0` |
| Ideal disc, CAV, 144.83–145 mm | `pal_round_trip_cav_outer.yaml` | `ld-decode --PAL` | `38942effccf30d6f82247e9796abae1fad80015631133775f2ba0272f2ef1451` |
| Ideal disc, CLV, 8.4 m/s from 55 mm | `pal_round_trip_clv.yaml` | `ld-decode --PAL` | `953a6068bdc51a7a8c57f856a5c9c7bee74fa5c969e212c863e2c9a774fffca4` |

Each RF is decoded with ld-decode's defaults and again with its servos off
(the same command plus `--no_mtf_servo --no_chroma_dg --no_auto_chroma`;
Servo-referenced measurements), and by the reference demodulator with
`--playback-equaliser`, plus `--mtf <resolved project>` on the disc
baselines. As on NTSC, the reference decoder divides out the S11 readout
transfer but not the DdD capture filter.

**Comparator check.** The truth against itself is confirmed; the truth
+ 2 % (14 mV) is refuted on L1, L3, L4, L5, L6 and L8. The comparator's
floor, the truth requantised to whole 10-bit codes after a 0.1 % gain and a
fraction of a code of offset, is C3a 0.522 %, C3p 0.237°, C4n 0.272 %, F2d
0.111 ns, F3g 0.079 % and F3d 0.031 ns, the same over all 50 programme
frames as over one 4-frame sequence. **C3a's and C3p's thresholds (0.5 %,
0.2°) lie inside this floor**: a decode written as 10-bit codes cannot be
judged against them to better than about 0.5 % and 0.24°.

**Frames.** ld-decode writes 95 of the 100 frames for every baseline and
both decodes: it leaves out lead-in frames 0–3 and the last programme frame
(picture 50). All 95 pair with the truth, 46 lead-in frames by position and
49 programme frames (pictures 1–49) by picture number. "Frames outside"
counts out of 49. The reference decoder writes all 100.

**Truth conformance** (videosynth `657aff5`, first programme frame). Every
Figure 7–10 element is in tolerance except:

| Element | Truth | Figure | Effect on the comparison |
|---------|-------|--------|--------------------------|
| B1 2T half-amplitude duration, lines 19 and 332 | 149.8, 149.9 ns | 7b: 200 ± 6 ns | F2d and F2k compare a narrower pulse than the standard's, so a band-limited decoder moves them further than a 200 ns pulse would. The reference decoder still reads F2k −0.12 % and F2d +1.1 ns on the carrier diagnostic |
| B1 2T K-factor, lines 19 and 332 | 0.96 % | 7b: ≤ 0.25 % | As above: the pulse is not the band-limited 2T of the figure |
| D1 step inequality, line 19 | 0.85 % | 7d: < 0.5 % (open item 3) | L4i is reported |
| D2 differential phase, line 332 | 0.30° | 9: ≤ 0.2° | C3p is a difference, so the truth's own DP cancels |
| 4-frame sequence | Shifts two positions at frames 50 (the first programme frame) and 63 | Continuous through one recording | videosynth keys the sequence on PN − 1 in a section whose picture number has a `start_value` and on the schedule position elsewhere; only Bars75 (frames 50–62) gives one, and the 50-frame lead-in is not a multiple of 4 (outliers PAL-M1, [videosynth#40](https://github.com/decode-orc/videosynth/issues/40)). Each paired frame is measured against its own truth frame, and the decodes follow the truth's sequence; noted, not scored |

At `a7c0467` ([videosynth#39](https://github.com/decode-orc/videosynth/issues/39)) the 2T pulse is in tolerance (199.9 and
199.8 ns, K 0.014 % and 0.009 %) and field 1's line 6 starts with a
normal sync; the other rows are unchanged. At the pinned `5d5e5a6`
([videosynth#40](https://github.com/decode-orc/videosynth/issues/40)) the 4-frame sequence is continuous through all 100
frames, with the first programme frame (picture number 1) at position 1:
videosynth keys it on PN − 1 of every frame that carries a picture number
and counts the lead-in back from the first. The D1 and D2 rows are exact
levels quantised to 10 bits, inside the comparator's floor above. The
results below were measured at `657aff5`; [Baselines at videosynth
`a7c0467`](#baselines-at-videosynth-a7c0467) gives them at the pin.

The truth's SC/H is 0°: its +U phase at 0H of line 1 is an exact multiple
of 90° in every frame (open item 1).

**Summary, ld-decode with its defaults** (verdict, with the mean in the
measurement's unit), with the reference decoder on the carrier diagnostic
and on the 145 mm disc with the `ideal` capture (a bisection run, below):

| # | Threshold | Carrier | CAV 55 mm | CAV 145 mm | CLV | Reference, carrier | Reference, CAV 145 mm (`ideal`) |
|---|---|---|---|---|---|---|---|
| L1 | ±7 | confirmed (+0.01) | confirmed (+0.04) | confirmed (+0.03) | confirmed (+0.03) | confirmed (+0.02) | confirmed (−0.00) |
| L2 | reported | +3.70 | +8.45 | +7.31 | +7.34 | +3.56 | +6.46 |
| PB1 | reported | −4.77 | −6.30 | −4.18 | −9.85 | −3.04 | −4.51 |
| L3 | ±7 | confirmed (−0.02) | confirmed (+0.11) | confirmed (+0.12) | confirmed (+0.08) | confirmed (−0.03) | confirmed (−0.01) |
| L4 | ±7 | confirmed (+0.00) | confirmed (+0.01) | confirmed (+0.01) | confirmed (+0.01) | confirmed (+0.00) | confirmed (+0.00) |
| L4i | reported | +0.09 | +0.08 | +0.08 | +0.10 | +0.10 | +0.00 |
| L5 | ±7 | confirmed (+0.00) | confirmed (+0.16) | confirmed (+0.17) | confirmed (+0.16) | confirmed (−0.00) | confirmed (+0.00) |
| L6 | ±7 | confirmed (−0.00) | confirmed (+0.01) | confirmed (+0.02) | confirmed (+0.01) | confirmed (−0.01) | confirmed (+0.00) |
| L7 | ±7 | confirmed (+0.00) | confirmed (+0.04) | confirmed (−0.03) | confirmed (+0.07) | confirmed (+0.01) | confirmed (+0.01) |
| L8 | ±7 | confirmed (+0.00) | confirmed (+0.01) | confirmed (+0.01) | confirmed (+0.02) | confirmed (+0.00) | confirmed (+0.00) |
| C1 | ±1.67 | confirmed (−0.86) | refuted (+5.83) | refuted (−2.48) | refuted (−2.67) | confirmed (−0.28) | confirmed (−0.33) |
| C1b | reported | +2.81 | +2.39 | +1.09 | +1.72 | −0.24 | −0.58 |
| C2 | ±5 | confirmed (−0.14) | confirmed (−1.57) | confirmed (−0.34) | confirmed (−1.57) | confirmed (−0.11) | confirmed (−0.06) |
| C2e | reported | −0.10 | −1.34 | −0.17 | −1.34 | −0.12 | −0.11 |
| C3a | ±0.5 | refuted (+4.10) | refuted (+4.41) | refuted (+1.63) | refuted (+3.66) | refuted (+0.35) | refuted (+0.64) |
| C3p | ±0.2 | refuted (+0.18) | refuted (+3.36) | refuted (+1.25) | refuted (+3.35) | refuted (+0.18) | refuted (+0.41) |
| C3m | ±5 | confirmed (−1.11) | refuted (+5.46) | confirmed (−2.79) | confirmed (−2.81) | confirmed (−0.11) | confirmed (−0.14) |
| C4 20 % | ±5 | confirmed (−0.56) | refuted (+5.36) | confirmed (−2.40) | confirmed (−3.16) | confirmed (+0.08) | confirmed (−0.04) |
| C4 60 % | ±1.67 | confirmed (−0.88) | refuted (+5.76) | refuted (−2.65) | refuted (−2.79) | confirmed (−0.36) | refuted (−0.64) |
| C4 100 % | ±1 | refuted (−1.39) | refuted (+6.75) | refuted (−2.37) | refuted (−1.85) | confirmed (−0.88) | refuted (−1.00) |
| C4n | reported | −0.09 | +0.28 | +0.27 | +0.29 | −0.03 | +0.12 |
| B1 | reported | −3.64 | +3.20 | −3.77 | −4.48 | −0.15 | −0.16 |
| F1 0.5 | ±0.14 | confirmed (−0.01) | confirmed (−0.06) | confirmed (−0.02) | confirmed (−0.05) | confirmed (−0.00) | confirmed (+0.00) |
| F1 1.3 | ±0.14 | confirmed (−0.06) | refuted (−0.37) | refuted (−0.17) | refuted (−0.30) | confirmed (+0.00) | confirmed (−0.00) |
| F1 2.3 | ±0.14 | confirmed (−0.06) | refuted (−0.47) | refuted (−0.42) | refuted (−0.56) | confirmed (+0.00) | confirmed (+0.00) |
| F1 4.2 | ±0.14 | confirmed (+0.01) | refuted (+0.43) | refuted (−0.23) | refuted (−0.13) | confirmed (−0.03) | confirmed (−0.02) |
| F1 4.8 | ±0.14 | refuted (−0.33) | refuted (+0.34) | refuted (−0.30) | refuted (−0.67) | confirmed (−0.03) | confirmed (−0.03) |
| F1h 5.8 | reported | −2.55 | −3.18 | −2.28 | −5.09 | −0.01 | −0.01 |
| F2k | ±0.25 | refuted (−0.29) | refuted (+1.05) | refuted (−0.79) | refuted (+1.14) | confirmed (−0.12) | confirmed (−0.12) |
| F2d | ±6 | confirmed (+1.57) | refuted (−12.16) | confirmed (+1.90) | refuted (−10.67) | confirmed (+1.12) | confirmed (+1.13) |
| F3g | ±2 | confirmed (−1.41) | refuted (+6.96) | refuted (−2.43) | confirmed (−1.55) | confirmed (−0.73) | confirmed (−0.82) |
| F3d | ±20 | confirmed (−3.02) | refuted (−19.41) | confirmed (−13.25) | refuted (−20.67) | confirmed (−0.58) | confirmed (−0.42) |
| T1 | reported | −1.96 | −0.78 | −3.45 | −0.61 | −0.75 | −1.62 |
| T1s | reported | −0.00 | +0.00 | +0.00 | +0.00 | +0.00 | +0.00 |
| T2 | reported | −0.12 | −0.10 | +0.01 | −0.16 | −2.96 | −2.96 |
| V3 | ±0 | confirmed (+0.00) | confirmed (+0.00) | confirmed (+0.00) | confirmed (+0.00) | confirmed (+0.00) | confirmed (+0.00) |
| N1 | reported | +63.95 | +58.53 | +62.06 | +59.17 | +63.17 | +120.00 |

ld-decode recovers the levels (L1, L3–L8) and the VBI codes (V3) on every
baseline with both decodes: every mean within 0.2 mV, every frame within
0.7 mV, every code exact. On the carrier diagnostic its chroma level and
phase (C1, C2, C3m, C4 at 20 and 60 %) and its response to 4.2 MHz are
confirmed. C3a, C3p, C4 100 %, F1 4.8 MHz and F2k are refuted. On the disc
baselines the chroma level, the response from 1.3 MHz and the pulses are
refuted. The reference decoder confirms every judged row on the carrier
diagnostic except C3a and C3p, which are the comparator's floor and the
RF's noise (below). So the FM signal carries the truth by IEC 60856.

**Summary, ld-decode with its servos off**, with the reference decoder on
the disc baselines through the DdD capture:

| # | Threshold | Carrier | CAV 55 mm | CAV 145 mm | CLV | Reference, CAV 55 mm | Reference, CAV 145 mm (DdD) | Reference, CLV |
|---|---|---|---|---|---|---|---|---|
| L1 | ±7 | confirmed (+0.01) | confirmed (+0.04) | confirmed (+0.05) | confirmed (+0.03) | confirmed (+0.30) | confirmed (+0.03) | confirmed (−0.06) |
| L2 | reported | +3.46 | +7.77 | +5.22 | +8.73 | +205.87 | +284.51 | +146.04 |
| PB1 | reported | −11.77 | −15.57 | −17.29 | −9.89 | −146.15 | −170.35 | −127.96 |
| L3 | ±7 | confirmed (−0.03) | confirmed (+0.10) | confirmed (+0.11) | confirmed (+0.07) | confirmed (+0.09) | confirmed (+0.14) | confirmed (+0.10) |
| L4 | ±7 | confirmed (+0.00) | confirmed (+0.01) | confirmed (+0.01) | confirmed (+0.01) | confirmed (+0.02) | confirmed (+0.00) | confirmed (−0.01) |
| L4i | reported | +0.08 | +0.08 | +0.07 | +0.10 | +0.15 | +0.09 | +0.20 |
| L5 | ±7 | confirmed (+0.00) | confirmed (+0.15) | confirmed (+0.17) | confirmed (+0.15) | confirmed (+0.15) | confirmed (+0.19) | confirmed (+0.11) |
| L6 | ±7 | confirmed (+0.00) | confirmed (+0.01) | confirmed (+0.01) | confirmed (+0.01) | confirmed (−0.04) | confirmed (+0.00) | confirmed (−0.00) |
| L7 | ±7 | confirmed (+0.00) | confirmed (+0.04) | confirmed (−0.02) | confirmed (+0.06) | confirmed (+0.00) | confirmed (−0.02) | confirmed (+0.02) |
| L8 | ±7 | confirmed (+0.00) | confirmed (+0.01) | confirmed (+0.01) | confirmed (+0.01) | confirmed (−0.02) | confirmed (+0.00) | confirmed (−0.00) |
| C1 | ±1.67 | refuted (−11.32) | refuted (+5.83) | refuted (−22.14) | refuted (+18.55) | refuted (−48.71) | refuted (−12.00) | refuted (−48.70) |
| C1b | reported | +2.83 | +13.44 | +1.13 | +15.23 | −3.43 | −4.25 | −4.41 |
| C2 | ±5 | confirmed (−0.14) | confirmed (−1.58) | confirmed (−0.34) | confirmed (−1.56) | confirmed (−1.66) | confirmed (−1.09) | confirmed (−1.73) |
| C2e | reported | −0.09 | −1.33 | −0.16 | −1.35 | −1.38 | −0.94 | −1.47 |
| C3a | ±0.5 | refuted (+3.68) | refuted (+24.95) | refuted (+1.31) | refuted (+32.33) | refuted (+4.38) | refuted (+5.57) | refuted (+4.43) |
| C3p | ±0.2 | refuted (+0.19) | refuted (+3.37) | refuted (+1.25) | refuted (+3.36) | refuted (+3.42) | refuted (+2.38) | refuted (+3.41) |
| C3m | ±5 | refuted (−11.54) | refuted (+5.55) | refuted (−22.39) | refuted (+18.49) | refuted (−48.78) | refuted (−11.59) | refuted (−48.79) |
| C4 20 % | ±5 | refuted (−11.04) | refuted (+5.36) | refuted (−22.10) | refuted (+17.93) | refuted (−49.26) | refuted (−12.29) | refuted (−49.14) |
| C4 60 % | ±1.67 | refuted (−11.34) | refuted (+5.76) | refuted (−22.23) | refuted (+18.40) | refuted (−48.76) | refuted (−12.27) | refuted (−48.81) |
| C4 100 % | ±1 | refuted (−11.79) | refuted (+6.75) | refuted (−22.05) | refuted (+19.53) | refuted (−48.18) | refuted (−12.16) | refuted (−48.18) |
| C4n | reported | −0.09 | +0.28 | +0.20 | +0.28 | +0.08 | +0.06 | +0.28 |
| B1 | reported | −13.80 | −6.84 | −23.17 | +2.70 | −46.80 | −8.37 | −46.45 |
| F1 0.5 | ±0.14 | confirmed (−0.01) | confirmed (−0.06) | confirmed (−0.02) | confirmed (−0.05) | confirmed (−0.00) | confirmed (−0.01) | confirmed (+0.00) |
| F1 1.3 | ±0.14 | confirmed (−0.06) | refuted (−0.37) | refuted (−0.17) | refuted (−0.29) | confirmed (−0.05) | confirmed (−0.06) | confirmed (−0.09) |
| F1 2.3 | ±0.14 | refuted (−0.17) | refuted (−0.45) | refuted (−0.26) | refuted (−0.38) | refuted (−0.40) | refuted (−0.36) | refuted (−0.35) |
| F1 4.2 | ±0.14 | refuted (−0.85) | refuted (+0.43) | refuted (−1.97) | refuted (+1.39) | refuted (−5.92) | refuted (−1.13) | refuted (−5.95) |
| F1 4.8 | ±0.14 | refuted (−1.48) | refuted (+0.34) | refuted (−2.62) | refuted (+1.36) | refuted (−5.58) | refuted (−1.01) | refuted (−5.58) |
| F1h 5.8 | reported | −4.24 | −3.18 | −5.69 | −2.10 | −4.99 | −0.20 | −4.99 |
| F2k | ±0.25 | refuted (−0.92) | refuted (+0.84) | refuted (+0.25) | refuted (+2.44) | refuted (+4.21) | refuted (−0.20) | refuted (+5.33) |
| F2d | ±6 | refuted (+5.92) | refuted (−10.50) | refuted (+10.90) | refuted (−19.70) | refuted (+44.17) | refuted (+8.34) | refuted (+51.14) |
| F3g | ±2 | refuted (−11.82) | refuted (+6.38) | refuted (−22.10) | refuted (+19.19) | refuted (−48.24) | refuted (−11.90) | refuted (−48.26) |
| F3d | ±20 | confirmed (−2.97) | refuted (−18.78) | confirmed (−13.24) | refuted (−19.61) | confirmed (−7.32) | confirmed (−9.46) | confirmed (−7.41) |
| T1 | reported | −1.96 | +0.18 | −3.35 | −0.21 | −27.06 | −78.80 | −2.37 |
| T1s | reported | −0.00 | +0.00 | +0.00 | +0.00 | +0.00 | +0.01 | +0.00 |
| T2 | reported | −0.16 | −0.10 | −0.06 | −0.10 | −71.73 | −86.88 | −71.60 |
| V3 | ±0 | confirmed (+0.00) | confirmed (+0.00) | confirmed (+0.00) | confirmed (+0.00) | confirmed (+0.00) | confirmed (+0.00) | confirmed (+0.00) |
| N1 | reported | +65.16 | +59.09 | +63.82 | +58.80 | +43.44 | +61.24 | +46.18 |

With its servos off, ld-decode's chroma level moves on every baseline: C1
−11.3 % on the carrier diagnostic, −22.1 % at 145 mm, +18.5 % on CLV. The
levels and codes do not move. Through the DdD capture the
reference decoder reads chroma 12 % low at 145 mm, and 48.7 % low at 55 mm
and on CLV, where the RF carries one chroma sideband. The reference decoder
that fits the FM reads −11.2 % and +2.0 % ([The fitted reference demodulator](#the-fitted-reference-demodulator-hld-open-points-plan-task-57)),
and with the capture filter divided out +0.23 % and +0.06 %
([The capture filter's inverse](#the-capture-filters-inverse-hld-open-points-plan-task-52)).

### Bisection runs (plan Task 7.5)

Each is a single change to a baseline, scored against the same truth.

| Run | Change | Result |
|-----|--------|--------|
| Ideal capture, 145 mm | `pal_round_trip_cav_outer.yaml` with `rf_capture: {profile: ideal}`; the reference decoder with `--playback-equaliser --mtf` | C1 −0.33 %, F1 within 0.14 dB at every packet, F3g −0.82 %, levels within 0.93 mV (against C1 −12.0 % and F1 4.2 MHz −1.13 dB through the DdD). C4 60 % (−0.64 %, ±1.7 % frame to frame), C4 100 % (−1.00 %), C3a (0.64 %) and C3p (0.41°) are refuted, with no noise in the RF (N1 at the 120 dB cap) |
| Square-wave carrier | The carrier diagnostic's FM phase, from its analytic signal upsampled 4× by FFT, turned into the binary pattern a perfect-step cutter records at θ = 0.5 (its 1st, 3rd and 5th harmonics), then the `ideal` capture's band (flat to 15 MHz, zero from 20 MHz); the reference decoder | C3a 0.76 %, C3p 0.43°, C4 60 % −0.68 % (±1.8 %), C4 100 % −1.06 %, C1 −0.35 %: the 145 mm `ideal` run's values. The carrier diagnostic itself reads C4 100 % −0.88 % and C3a 0.35 % |
| ld-decode's RF band in the reference decoder | The carrier diagnostic, decoded by the reference decoder with its RF band replaced by ld-decode's PAL RF band-pass: the magnitude of a 2.3 MHz order-2 high-pass and a 14 MHz order-3 low-pass, digital Butterworth at 40 MHz, zero-phase (`lddecode/params.py`, `video_bpf_*`, `video_rf_zero_phase`) | C1 −8.73 %, F1 −0.62 dB at 4.2 MHz and −1.19 dB at 4.8 MHz, F2k −0.67 %, B1 −11.3 %. ld-decode with its servos off reads −11.32 %, −0.85 dB, −1.48 dB, −0.92 % and −13.8 % |
| Noise and requantisation | The truth plus Gaussian noise shaped as the reference decode's own (its spectrum on lines 22 and 335 rises 7.5 dB from below 1 MHz to 5.5 MHz), scaled to N1 ≈ 62 dB, then requantised to 10-bit codes; 50 frames | C3a mean 0.31 %, max 0.70 %, 4 frames outside; C3p mean 0.18°, 20 frames outside. The reference decoder on the carrier diagnostic: C3a mean 0.35 %, 5 outside; C3p mean 0.18°, 15 outside. Flat noise at the same N1 gives C3p but less C3a |

What they show:

- **The DdD capture** costs 12 % of the chroma at 145 mm: the reference
  decoder reads −12.0 % through it and −0.33 % without it. The DdD's
  fitted response is −1.1 to −3.0 dB from 8 to 13 MHz
  ([S13](disc-model/s13-rf-capture.md)), where PAL's upper chroma sideband
  lies (11.5–12.3 MHz). ld-decode with its servos off reads −22.1 % there:
  the carrier diagnostic's −11.3 % times the DdD's −12.0 % is −21.9 %.
  Phase 6 found the same (Task 6.3), and NTSC's reference reads −15 % at
  145 mm for the same reason.
- **The binary pit pattern** passes part of its 3rd harmonic. Figure 12's
  pre-emphasis lifts 4.43 MHz by 3.78, so G1's 100 % chroma deviates the
  carrier by ±1.5 MHz about the grey's 7.5 MHz, and the 3rd harmonic
  dips to about 18 MHz. That is inside the capture's 15–20 MHz roll-off and near any
  RF band's upper edge. They beat with the upper chroma sideband at a
  carrier phase that drifts from frame to frame, so C4 and C3a scatter
  with no noise and no 4-frame pattern. At 145 mm the optics (fc
  28.8 MHz) pass the harmonic; at 55 mm and on CLV they do not. This is
  the disc's RF, but the chroma error is the decoder's reading of it: the
  reference decoder that fits the FM with the pit train's 3rd and 5th
  harmonics reads C4 60 % +0.18 % and C4 100 % +0.45 % on the same RF
  ([The fitted reference demodulator](#the-fitted-reference-demodulator-hld-open-points-plan-task-57)).
- **ld-decode's RF band-pass** accounts for about three quarters of its
  servos-off chroma and response loss on the carrier diagnostic, not all
  of it.
- **C3a and C3p on the carrier diagnostic's reference decode** are the
  comparator's floor and the RF's noise: the shaped-noise run reproduces
  their means and the number of frames outside.

### Triage (plan Task 7.5)

Every refuted prediction is classified with the
[NTSC triage classes](ntsc-round-trip-metrics.md#triage-classes). The
evidence for each unattributed discrepancy, and what would settle it, are in
[ld-decode-findings.md](ld-decode-findings.md#pal) (PAL-U1 to PAL-U4).

| Refuted | Baselines and decodes | Class | Evidence |
|---------|-----------------------|-------|----------|
| C3a, C3p | reference decoder, carrier diagnostic; ld-decode's C3p there (mean 0.18°, both decodes) | Noise, at the comparator's floor | The thresholds (0.5 %, 0.2°) lie inside the floor (0.52 %, 0.24°). The truth plus the reference decode's own noise, requantised, reproduces the means and the frames outside (Noise and requantisation run). Not a discrepancy |
| C3a, C4 60 %, C4 100 % | reference decoder, CAV 145 mm, `ideal` capture | Measurement (corrected) | The square-wave carrier reproduces C3a, C3p, C4's scatter and C4 100 %'s −1.0 % without a disc. The 3rd harmonic's sidebands lie inside the capture's band at 145 mm and beyond the optics at 55 mm. The reference decoder that fits them confirms C4 60 % (+0.18 %) and reads C4 100 % +0.45 %, C3a 0.52 % and C3p 0.11° ([The fitted reference demodulator](#the-fitted-reference-demodulator-hld-open-points-plan-task-57)) |
| Every chroma and response row | reference decoder, disc baselines through the DdD | Measurement (the run's design) | The reference decoder does not compensate the DdD capture (−12.0 % at 145 mm, none with the `ideal` capture). At 55 mm and on CLV it reads one sideband: C1 −48.7 %, against −50 % for one of two equal sidebands (Phase 6 read −49.7 % without the readout inverse; open item 5). The reference decoder that fits the FM restores C1 to +2.0 % there, with DG (C3a) 8.9 % |
| C3a (defaults), C3p (both decodes) | ld-decode, CAV 55 mm and CLV | Disc effect (one sideband, S11) | The reference decoder reads the same DG and DP from the same RF (CAV 55 mm: C3a 4.38 % against ld-decode's 4.41 %, C3p 3.42° against 3.36°; CLV alike). Above the optical cut-off the RF carries one chroma sideband, whose level and phase follow the carrier, so the DG and DP are in the RF |
| C3a | ld-decode, carrier diagnostic, both decodes | Unattributed (PAL-U1) | C3a 4.10 % (servos off 3.68 %) against the reference decoder's 0.35 % on the same RF. The chroma DG servo reads line 332's D2 itself and does not remove it |
| C4 100 %, F1 4.8 MHz, F2k; with the servos off also C1, C3m, C4, F1 2.3–4.8 MHz, F2d, F3g | ld-decode, carrier diagnostic | Unattributed (PAL-U2) | The reference decoder confirms all of them on the same RF. ld-decode's RF band-pass, put into the reference decoder, accounts for about three quarters of the servos-off loss. With the defaults the servos recover the chroma level to within 1.4 % |
| C1, C3a, C3p, C4 60 % and 100 %, F1 1.3–4.8 MHz, F2k, F3g; with the servos off also C3m, C4 20 %, F2d | ld-decode, CAV 145 mm | Unattributed (PAL-U3) | The RF carries the DdD capture's −12 % (bisection). ld-decode's defaults recover all but 2.5 % of it (−22.1 % with the servos off), and its DG and DP (1.6 %, 1.25°) lie between the `ideal` capture's (0.64 %, 0.41°) and the DdD's (5.6 %, 2.4°) through the reference decoder |
| C1, C3m, C4, F1 1.3–4.8 MHz, F2k, F2d, F3g, F3d; with the servos off also C3a (25–32 %) | ld-decode, CAV 55 mm and CLV | Unattributed (PAL-U4) | The RF carries one chroma sideband, as S11 predicts (reference decoder C1 −48.7 %; one of two equal sidebands is −50 %), so the chroma level a decoder restores there is its own compensation, not the RF's. ld-decode restores C1 to +5.8 % on CAV 55 mm with either decode, and to −2.7 % on CLV with the defaults and +18.5 % without them. The reference decoder that fits the FM restores +2.0 % on both, from the carrier and the lower sideband |

No discrepancy is a model finding: S1–S14 PAL conform to their notes
(Phase 6), and through the `ideal` capture at 145 mm the reference decoder
recovers the truth within the noise-free disc effect above. None is a
lead-in shortfall: no failure is confined to the first programme frames.
None is a decoder finding. On videosynth `a7c0467` F2k is
confirmed on the carrier diagnostic and at 55 mm, and F2d on the
carrier diagnostic with the servos off; no class changes
([Baselines at videosynth `a7c0467`](#baselines-at-videosynth-a7c0467)).
The one PAL capture compared, GGV1011
(Phase 9), documents no recorded values and carries no chroma reference E
(line 333), so it attributes none of them ([GGV1011](#ggv1011-plan-task-93)).

### Audio and EFM results (plan Task 7.5)

```bash
nix develop "git+file://$PWD" --command python3 -E -B scripts/round_trip.py \
    --standard pal --reuse --audio
```

Tools and pins as for the baselines. The twelve runs and their
video-only twins took about 3 h. The comparator checks pass: the truth
WAV against itself is confirmed and at +0.5 dB refuted, and the truth
`.efm` has no erroneous block. The CAV 55 mm runs are the committed
fixtures (`tests/functional/projects/pal_*_round_trip.yaml`); the others
are built by the runner in `build/round_trip_pal/audio/`. Each run is
scored against its own programme's truth (330 frames, 235 for the data
programme). ld-decode writes from truth frame 4 (296 or 201 pairs), and
from truth frame 8 at 145 mm with EFM (292 or 197). The runner labels each video A/B AV1; for the
EFM discs that is this document's AV2.

**Analogue audio** (ld-decode; channel I, then channel II where it
differs):

| Disc | AU1 | AU2 at 10 / 15 / 20 kHz | AU3 THD+N | AU4 noise | AU5 crosstalk | AU7 | Reference AU3 / AU4 |
|------|-----|--------------------------|-----------|-----------|---------------|-----|---------------------|
| Carrier | −0.005 dB | −0.20 / −0.60 / −1.81 dB | −60.2, −61.3 dB | −77.5, −87.6 dB | −103, −116 dB | +173.5 µs | −65.7 / −77.4 dB |
| CAV 55 mm | −0.003 dB | −0.20 / −0.60 / −1.81 dB | −57.1, −59.8 dB | −71.8, −81.2 dB | −97, −129 dB | +173.6 µs | −59.7 / −71.4 dB |
| CAV 145 mm | −0.003 dB | −0.20 / −0.60 / −1.82 dB | −56.7, −56.8 dB | −74.4, −68.6 dB | −93, −118 dB | +173.6 µs | −59.7 / −71.4 dB |
| CLV | −0.003 dB | −0.20 / −0.60 / −1.81 dB | −57.1, −59.8 dB | −71.6, −81.9 dB | −97, −129 dB | +173.6 µs | −59.7 / −71.4 dB |

AU6 is negative on every disc, as predicted from ld-decode's sign. The
reference demodulator's AU1 and AU2 are confirmed on every disc (within
0.001 dB, and 0.01 dB at 20 kHz).

**EFM** (ld-decode's `.efm`; decode-orc for EF3 and EF4):

| Disc | EF1 | EF2 BLER | EF5 | EF3 / EF4 |
|------|-----|----------|-----|-----------|
| Carrier, EFM audio | 0 errors in 10 472 466 runs | 0 of 87 611 | 893 sections, all equal | 320 969 samples identical |
| CAV 55 mm, EFM audio | 61 substituted, 3 deleted | 29 of 87 611 (3.3 × 10⁻⁴) | 892 equal, 1 CRC failure | identical |
| CAV 145 mm, EFM audio | 51 substituted, 3 deleted | 24 of 86 435 (2.8 × 10⁻⁴) | 880 equal, 1 CRC failure | identical |
| CLV, EFM audio | 61 substituted, 3 deleted | 29 of 87 611 (3.3 × 10⁻⁴) | 892 equal, 1 CRC failure | identical |
| Carrier, EFM data | 0 errors in 6 833 064 runs | 0 of 54 976 | 560, all equal | 355 of 355 sectors; run-out 331 |
| CAV 55 mm, EFM data | 46 substituted, 2 deleted | 23 of 54 976 (4.2 × 10⁻⁴) | 560, all equal | 355 of 355; run-out 331 |
| CAV 145 mm, EFM data | 44 substituted, 1 deleted | 22 of 53 800 (4.1 × 10⁻⁴) | 548, all equal | 355 of 355; run-out 331 |
| CLV, EFM data | 44 substituted, 2 deleted | 22 of 54 976 (4.0 × 10⁻⁴) | 560, all equal | 355 of 355; run-out 331 |

Sectors 332–377 (the gap) are not recovered from the truth either and are
not scored. At 145 mm with EFM ld-decode starts four video frames later,
so its stream is 1176 EFM frames (12 sections) shorter. On the data discs at 55 mm and on CLV,
ld-decode's EFM demodulator finds false syncs in the gap, where the RF has
no EFM: up to 2207 frame slots in seven short segments, which EF2 counts
apart as run-in and run-out. The relock after the gap takes 408 to 3119
t-values (about 3 to 24 EFM frames), as on NTSC (E1).

**Video with audio and EFM** (AV1 with analogue audio, AV2 with EFM),
the largest single-frame change of each refuted measurement, and the
mean change in N1 and P1:

| Disc | Analogue audio (AV1) | EFM audio (AV2) | EFM data (AV2) |
|------|----------------------|-----------------|----------------|
| Carrier | C3a +0.65 %, C3p +0.53°; N1 −2.2 dB, P1 +0.6 mV | C3a +2.0 %, C3p +1.5°, F2k +0.62 %, F2d −6.7 ns; N1 −24.5 dB, P1 +9.0 mV | C3a +1.8 %, C3p +1.6°, C4 20 % +5.3 %, F2k, F2d; N1 −21.6 dB, P1 +5.4 mV |
| CAV 55 mm | C3a −3.7 %, C3p −0.9°, F1 2.3 MHz +0.24 dB, F2k; N1 −5.4 dB, P1 +1.2 mV | C3a, C3p −3.0°, C4, F1 0.5–2.3 MHz, F2k +1.4 %, F2d −12.7 ns; N1 −22.1 dB, P1 +12.1 mV | as EFM audio, and F3g +2.4 %; N1 −19.6 dB, P1 +7.0 mV |
| CAV 145 mm | C1 −6.5 %, C2 +6.3°, C3a +7.1 %, C3p +5.4°, C4, F1 4.2 MHz −0.74 dB, F2d −21 ns, F3g −8.6 %, F3d +24 ns; N1 −10.1 dB, P1 +25.0 mV | L1 +7.4 mV and every chroma and response row (C3a +9.7 %, F2d +60 ns); N1 −26.3 dB, P1 +35.7 mV | every chroma and response row; C1 mean +1.4 %; N1 −22.9 dB, P1 +22.1 mV |
| CLV | C3a −3.5 %, C3p +3.5° (means −2.3 %, +2.8°), F1 2.3 MHz +0.32 dB, F2k; N1 −6.6 dB, P1 +1.1 mV | as CAV 55 mm; N1 −21.5 dB, P1 +9.5 mV | as CAV 55 mm; N1 −19.3 dB, P1 +5.0 mV |

The levels and the VBI codes do not move (L1 once, by 7.4 mV, at 145 mm
with EFM audio), and V3 is confirmed on every run.

**AV1 and AV2 triage.** Each carrier diagnostic was decoded again with the
reference decoder (its first 80 frames, 20 of them paired programme
frames), with its own video-only twin, at two RF bands: its declared band,
flat from 1.5 MHz and zero below 0.5 MHz, and the same with the lower edge
at 2.5 MHz (zero below 1.5 MHz).

| Run | Decoder and RF band | N1 change | P1 change | Refuted in the A/B |
|-----|---------------------|-----------|-----------|--------------------|
| EFM audio | reference, from 1.5 MHz | −30.3 dB (63.2 → 32.9) | +30.3 mV | C3a, C3p, F2k, F2d |
| EFM audio | reference, from 2.5 MHz | −13.6 dB (64.2 → 50.6) | +1.6 mV | C3a (+1.1 %), C3p (+0.51°) |
| EFM audio | ld-decode | −24.5 dB (64.2 → 39.7) | +9.0 mV | C3a, C3p, F2k, F2d |
| Analogue audio | reference, from 1.5 MHz | −16.2 dB | +57.5 mV | C3a, C3p, C4 20 %, F1 4.2 MHz, F2k, F2d |
| Analogue audio | reference, from 2.5 MHz | −1.9 dB | +0.1 mV | C3p (+0.22°, one frame) |
| Analogue audio | ld-decode | −2.2 dB | +0.6 mV | C3a (+0.65 %), C3p (+0.53°), single frames |

What they show:

- **The EFM is in the RF's video band.** PAL's EFM spectrum runs to about
  1.75 MHz (Amendment 2 §13.1.2), and the video carrier's lower sideband
  reaches 6.757 − 5.5 ≈ 1.3 MHz from the sync tip. The products of the two
  fall at f_c − f_EFM, 5–6.4 MHz, inside the 5.5 MHz video band. Every
  decoder sees them, by an amount set by its RF band's lower edge: −30 dB
  of N1 through the reference's declared band, −13.6 dB with the edge
  raised by 1 MHz, and −24.5 dB through ld-decode's 2.3 MHz order-2
  high-pass. No edge removes them without cutting the video's lower
  sideband. On NTSC the carrier lies higher (7.6–9.3 MHz) and the video
  band is 4.2 MHz, so the products fall outside it, and the NTSC carrier
  diagnostic's A/B holds. AV2's derivation ("an FM demodulator ignores
  them to first order") left this out. ld-decode's N1 with EFM, 39.7 dB
  on the carrier diagnostic, stays above §12.2.2's 30 dB.
- **The analogue subcarriers lie below it.** Through a band that keeps them
  out, both decoders lose 2 dB of N1, and their single-frame C3a and C3p
  changes lie inside the comparator's floor (0.52 %, 0.24°), with mean
  changes of 0.008 % and 0.04° (ld-decode). The reference's declared band
  lets channel II (1.066 MHz) in, as NTSC's did.
- **The pit pattern adds the disc effect of NTSC's Task 6.4.** P1 rises
  from +1.2 mV at 55 mm and on CLV to +25 mV at 145 mm with analogue
  audio. The second harmonic's subcarrier sidebands (2f_c − f_II ≈ 13 MHz)
  pass the readout at 145 mm (cut-off 28.8 MHz) and not at 55 mm or on CLV
  (10.92, 10.62 MHz). That is NTSC's signature (S6 note); the PAL disc RF
  was not decoded again by the reference decoder.
- **ld-decode's calibration moves with them**, as on NTSC: its chroma
  strength settles at −0.728 on CLV with analogue audio against −0.492
  without, with its video equaliser on (+0.28 dB at 2.25 MHz), and at
  0.594 at 145 mm with EFM data against 0.561. That shifts every frame's
  chroma: on CLV C3a by −2.3 % and C3p by +2.8° on average, and at
  145 mm C1 by +1.4 %.

**EF5 and EF4.**

- **EF5's CRC failure** on each EFM-audio disc is one symbol: the subcode
  symbol of truth frame 40 of section 73 892 (counted from the stream's
  start) reads 0 where the truth has 192 (P and Q set). It is the same
  frame at 55 mm, at 145 mm and on CLV, and the carrier diagnostic reads
  it correctly. C1 does not cover the subcode symbol, so the error passes
  the C1 check, and its section's Q block is also the one counted missing.
  EF2's erroneous blocks fall at the same truth frames across the discs
  as well (CLV's 53 564 and 55 169 are 145 mm's 52 388 and 53 993, 1176
  slots apart). The errors follow the programme and the pit pattern, as
  NTSC's EF2 blocks do (the video's sidebands in the EFM band, E2 note).
  On PAL the two bands overlap more (above), and BLER is about four times
  NTSC's.
- **EF4's run-out.** EF4 lists, and does not score, every sector whose
  section ends within the CIRC interleave's reach of a stop of the truth's
  stream, 2 + 27 × 4 + 1 = 111 EFM frames (NTSC metrics, EF4; IEC 60908
  §16, ECMA-130 Annex C): part of its data is recorded after the stop, so
  the de-interleave has it only through C2's erasure correction. Of the
  sectors in reach (331 and 332 before the data gap, 646 and 647 before
  the stream's end), only 331 is recovered from the truth, so only 331 is
  listed. It is the last sector before the gap. Every truth frame before
  the stop is in the decoded stream, unchanged: the truth's last frame
  there is decoded slot 37 045 on the carrier diagnostic. After it
  ld-decode runs on into the gap for five slots, the run-out that EF2
  already counts apart. These slots spoil the C1 words of the last frames
  (C1 interleaves each frame with the next), and with part of its data
  already past the stop, decode-orc loses the sector on every data disc,
  the carrier diagnostic included, whose decode has no other error.

**Predictions** (each verdict over the discs that carry the channel):

| # | Prediction | Verdict | Triage |
|---|------------|---------|--------|
| AU1 | ±0.1 dB | **confirmed** on all 4 (within 0.005 dB) | — |
| AU2 | ±0.5 dB to 15 kHz | **refuted** on all 4 (−0.60 dB at 15 kHz) | ld-decode's audio filters ([PAL-A1](ld-decode-findings.md#pal-a1-analogue-audio-response-above-10-khz)): the reference demodulator is flat on the same RF |
| AU3 | flagged above −60 dB | flagged at 55 mm, 145 mm and on CLV (−56.7 to −59.8 dB); −60.2 dB on the carrier | Unattributed ([PAL-A2](ld-decode-findings.md#pal-a2-analogue-audio-distortion)): the reference reads −59.7 to −65.7 dB on channel I and −71 to −77 dB on channel II |
| AU4, AU5 | flagged above −60 dB | not flagged | — |
| AU6 | reported | negative | — |
| AU7 | reported | +173.5 µs on every disc (NTSC +28.3 µs) | — |
| EF2 | BLER ≤ 3 × 10⁻² | **confirmed** on all 8 (worst 4.2 × 10⁻⁴) | The errors on disc RF follow the programme and the pit pattern; the carrier diagnostic has none |
| EF3 | identical PCM | **confirmed** on all 4 | — |
| EF5 | 100 % | confirmed on the carrier diagnostic and the 4 data discs; **refuted** on the 3 disc EFM-audio runs (1 section each) | Disc effect: one subcode symbol, at the same truth frame on every disc and not on the carrier diagnostic (above) |
| EF4 | identical sectors | confirmed on all 4 (355 of 355; run-out 331) | — |
| AV1 | no change beyond each threshold | **refuted** on all 4 | Carrier diagnostic: noise at the comparator's floor (both decoders, 2 dB of N1). Discs: disc effect, as NTSC's, with ld-decode's calibration moving |
| AV2 | no change beyond each threshold | **refuted** on all 8 | Disc effect, in the RF itself: the EFM's products fall in the video band, and the reference decoder reads them too (open item 14). On the discs the pit pattern and the calibration add to them |

### Disc impairments and tolerances (plan Tasks 8.1 and 8.3)

**Run.** `scripts/round_trip.py --standard pal --no-reference --baselines
carrier cav_inner cav_outer clv cav_inner_equalised --variants --sweep`,
ld-creator `c9833d7` with the working tree (Phase 8 changed `scripts/`,
the test projects, tests and documents; the binary is Phase 6's).
videosynth `657aff5`, ld-decode `8.0.0pre1+git.d6055b3`. The four Phase 7
baselines reproduce their recorded RF hashes (`415a460d…`, `b647f393…`,
`38942eff…`, `953a6068…`), so each A/B is against the recorded baseline.
Every run pairs 95 decoded frames with the truth, as the baselines do,
except the 7.05 MHz blanking edge, where ld-decode decodes no frame (below).
The first run stopped there, because the comparator could not map the empty
decode. The comparator now reads an empty decode as no frames, which every
measurement scores as no data, and the run was completed with `--reuse`,
which rescored the decodes already made.

**The equalised baseline** (`cav_inner_equalised`, S12's inverse equaliser,
`-m 0`). As predicted for 55 mm (Readout MTF and decoder settings), it
cannot test chroma: the equaliser cannot restore a sideband the optics
never delivered. With the servos off C1 is −56.2 % and F1 −7.0 dB at
4.2 MHz (one of two equal sidebands is −50 %); with the defaults the auto
chroma servo restores C1 to −18.6 %. Below the chroma band it flattens the
response: F1 −0.15 / −0.19 dB at 1.3 / 2.3 MHz, against −0.37 / −0.47 dB
without it.

**Results.** Mean change over the 95 paired frames, in the measurement's
unit, and the largest single-frame change. Each run is judged on each
decode against the same decode of its reference (Impairments and
tolerances). C3a and C3p are given apart: their thresholds lie inside the
comparator's own floor (0.52 %, 0.24°; Baseline results), so a
single-frame change of about 1 % or 1° in them is not resolved, and every
run except the 0.3 µm cutting spot is refuted on them. "Servos off" lists
the rows that decode is judged on (F2k and the chroma levels: C1, C3m, C4,
F1 4.2 and 4.8 MHz; Servo-referenced measurements); every other row there is
reported. C1 and F1 4.2 MHz are given for both decodes (defaults /
servos off). With the defaults every level (L1–L8) changed by at most
0.56 mV on average in every run that decoded (0.9 mV with the servos off),
except under the three cutting exposures that move the chroma most
(θ 0.4 and 0.6, the 0.8 µm spot), where the DC under the chroma (L7, L8)
moves by up to −7.4 mV with the servos off. Single frames reach +10.5 mV
on L7 (0.8 µm spot) and +7.5 mV on L1 (surface noise at 145 mm). Every VBI
code (V3) is unchanged.

| Run | Against | Refuted, defaults, beside C3a and C3p (mean / largest frame change) | Servos off, of its judged rows | C3a / C3p largest, defaults | C1 % | F1 4.2 dB | F3g % | F3d ns | RF SHA-256 (first 16) |
|---|---|---|---|---|---|---|---|---|---|
| `cav_inner_exposure` | cav_inner | C1 -7.72 / -7.88; C3m -7.95 / -8.14; C4 20 % -8.71 / -10.06; C4 60 % -7.70 / -8.45; C4 100 % -5.80 / -6.04; F1 1.3 +0.22 / +0.24; F1 2.3 +0.13 / +0.16; F1 4.2 -0.50 / -0.52; F1 4.8 -0.95 / -1.00; F2k +1.18 / +1.34; F3g -6.15 / -6.61 | C1, C3m, C4 20 %, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | -1.39 / +0.76 | -7.72 / +26.06 | -0.50 / +1.79 | -6.15 | -3.6 | `2f755abe829da08b` |
| `cav_inner_corrector` | cav_inner_exposure | C1 -2.72 / -5.11; C2 +1.81 / +5.13; C3m -2.13 / -5.59; C4 20 % -2.37 / -6.16; C4 60 % -2.52 / -6.82; C4 100 % -6.67 / -9.09; F1 1.3 -0.31 / -0.42; F1 2.3 -0.61 / -0.84; F1 4.2 -0.30 / -0.72; F1 4.8 -0.12 / -0.43; F2k +1.78 / +5.75; F2d -6.48 / +58.13; F3g -5.38 / -9.20 | C1, C3m, C4 20 %, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | +9.19 / +2.21 | -2.72 / -39.93 | -0.30 / -2.86 | -5.38 | -4.7 | `74dc221cfde7609f` |
| `cav_inner_pit_geometry` | cav_inner | C1 -8.75 / -8.90; C3m -8.45 / -8.67; C4 20 % -8.72 / -10.30; C4 60 % -8.74 / -9.11; C4 100 % -8.83 / -9.01; F1 4.2 -0.56 / -0.58; F1 4.8 -1.08 / -1.10; F2k +0.36 / +0.47; F3g -8.71 / -9.02 | C1, C3m, C4 20 %, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | -1.78 / +0.62 | -8.75 / +13.63 | -0.56 / +1.05 | -8.71 | -1.7 | `cf8328e8f138bd48` |
| `cav_inner_crosstalk` | cav_inner_pit_geometry | — | — | +1.30 / -2.92 | -0.58 / +0.01 | -0.05 / -0.00 | -0.60 | +0.1 | `725eb02e89435f73` |
| `cav_inner_detector_noise` | cav_inner | C4 20 % -0.64 / -5.95; F2k -0.00 / +0.41 | C4 20 %, F2k | +2.71 / -3.03 | -0.02 / -0.02 | -0.00 / -0.00 | -0.00 | +0.4 | `5493e0926ffe5d58` |
| `cav_inner_eccentric` | cav_inner | — | — | +0.74 / +0.80 | +0.15 / +0.15 | -0.01 / -0.01 | -0.12 | +0.7 | `57f00301cd356be7` |
| `cav_inner_focus` | cav_inner | C4 100 % +0.94 / +1.19; F1 4.8 +0.13 / +0.15; F2k -0.22 / -0.33 | C4 100 %, F1 4.8, F2k | +1.13 / +0.69 | +0.95 / +0.95 | +0.05 / +0.05 | +0.92 | +1.0 | `76cba70fc36bd72e` |
| `cav_inner_impaired` | cav_inner | C1 -6.73 / -6.93; C3m -6.75 / -6.91; C4 20 % -7.84 / -9.16; C4 60 % -6.65 / -7.11; C4 100 % -4.59 / -5.00; F1 1.3 +0.30 / +0.32; F1 2.3 +0.29 / +0.32; F1 4.2 -0.38 / -0.40; F1 4.8 -1.02 / -1.07; F2k +1.60 / +2.12; F2d -2.71 / -6.47; F3g -5.48 / -5.89 | C1, C3m, C4 20 %, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | -1.68 / -1.03 | -6.73 / +41.78 | -0.38 / +2.71 | -5.48 | +15.4 | `78d47ed54b56a8d9` |
| `cav_inner_noise` | cav_inner | C1 +0.17 / -1.70; C2 +0.15 / -7.19; C4 20 % -0.68 / +19.21; C4 60 % -0.14 / +6.44; C4 100 % +0.09 / +3.13; F1 0.5 -0.01 / -0.14; F1 2.3 +0.00 / +0.14; F1 4.2 +0.02 / +0.35; F1 4.8 -0.01 / -0.43; F2k -0.09 / -1.43; F2d +0.55 / +10.92; F3g +0.40 / -3.82; F3d -0.65 / +46.61 | C1, C4 20 %, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | +13.33 / +4.82 | +0.17 / +0.17 | +0.02 / +0.02 | +0.40 | -0.6 | `166fbae03512264c` |
| `cav_inner_noisy` | cav_inner_pit_geometry | C2 +2.05 / +7.33; C4 20 % -1.34 / -18.72; C4 60 % -0.13 / +5.76; C4 100 % +0.19 / +2.59; F1 0.5 +0.00 / -0.18; F1 1.3 +0.04 / +0.19; F1 2.3 +0.03 / +0.20; F1 4.2 +0.02 / +0.26; F1 4.8 -0.00 / +0.40; F2k -0.33 / -1.36; F2d +2.60 / +10.38; F3g +0.23 / -3.47; F3d -1.79 / -37.78 | C1, C4 20 %, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | +13.41 / +3.57 | +0.05 / +2.32 | +0.02 / +0.17 | +0.23 | -1.8 | `5fee4aeecb8e577b` |
| `cav_inner_phase_pit` | cav_inner_pit_geometry | C1 -5.29 / -5.55; C2 +1.39 / -10.24; C3m -5.10 / -6.88; C4 20 % -4.34 / -8.12; C4 60 % -4.94 / -8.65; C4 100 % -6.65 / -7.47; F1 1.3 -0.32 / -0.41; F1 2.3 -0.91 / -1.08; F1 4.2 -0.63 / -1.03; F1 4.8 -0.22 / -0.37; F2k +0.68 / +3.25; F2d +2.38 / +49.31; F3g -6.58 / -7.69 | C1, C3m, C4 20 %, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | +8.17 / +6.28 | -5.29 / -28.31 | -0.63 / -2.28 | -6.58 | +1.5 | `3bd247ee303f4deb` |
| `cav_inner_production_pits` | cav_inner | C1 +1.84 / +2.00; C4 60 % +1.92 / +3.04; C4 100 % +1.72 / +2.05; F1 2.3 -0.24 / -0.30; F1 4.2 +0.17 / +0.29; F1 4.8 +0.12 / +0.17; F2k +0.49 / +2.22; F2d -3.47 / -17.71; F3g +1.87 / +2.28 | C1, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | +2.82 / -2.73 | +1.84 / +1.84 | +0.17 / +0.17 | +1.87 | -0.9 | `b6987a74e7bbedbd` |
| `cav_inner_phase_pit_crosstalk` | cav_inner_production_pits | C4 60 % +1.46 / +1.99; C4 100 % +1.45 / +1.81; F1 4.8 +0.12 / +0.15; F2k +0.21 / +0.41; F3g +1.51 / +2.02 | C4 60 %, C4 100 %, F1 4.8, F2k | -1.73 / +3.85 | +1.47 / +1.47 | +0.11 / +0.11 | +1.51 | +0.1 | `9d936106c134ec24` |
| `cav_inner_player` | cav_inner | C1 +1.91 / +2.02; C4 60 % +2.00 / +2.50; C4 100 % +2.15 / +2.50; F1 2.3 -0.16 / -0.25; F1 4.2 +0.15 / +0.17; F1 4.8 +0.20 / +0.23; F3g +1.90 / +2.53 | C1, C4 60 %, C4 100 %, F1 4.2, F1 4.8 | -1.18 / -3.32 | +1.91 / +1.90 | +0.15 / +0.15 | +1.90 | -1.6 | `0ddf8dbab1a289b0` |
| `cav_inner_tilt` | cav_inner | C1 -1.59 / -1.77; C4 60 % -1.57 / -2.05; C4 100 % -1.47 / -1.95; F1 4.2 -0.15 / -0.19; F2k -0.49 / -0.62; F3g -1.64 / -2.21; F3d +18.91 / +22.51 | C1, C4 60 %, C4 100 %, F1 4.2, F2k | -1.91 / -1.12 | -1.59 / -1.59 | -0.15 / -0.15 | -1.64 | +18.9 | `730c634d601416df` |
| `sweep_eccentricity_10` | cav_inner | — | — | +1.07 / -0.64 | +0.04 / +0.04 | -0.00 / -0.00 | -0.06 | +0.1 | `61b7f915870078b2` |
| `sweep_eccentricity_25` | cav_inner | F2k -0.08 / -0.31 | F2k | -0.88 / +0.58 | +0.07 / +0.07 | -0.01 / -0.01 | -0.04 | +0.1 | `fd32eee8f6022382` |
| `sweep_eccentricity_40` | cav_inner | F2k -0.08 / -0.26 | F2k | -1.23 / +0.86 | +0.11 / +0.11 | -0.01 / -0.01 | -0.09 | +0.4 | `c0c9eea2796f8ae5` |
| `sweep_eccentricity_145mm` | cav_outer | — | — | +0.50 / -0.56 | -0.04 / +0.02 | -0.00 / -0.00 | -0.03 | +0.0 | `196cc4482bbc944a` |
| `sweep_eccentricity_80` | cav_inner | — | — | +1.06 / -0.71 | +0.23 / +0.23 | -0.02 / -0.02 | -0.18 | +0.8 | `42b39d6a4e6256d5` |
| `sweep_eccentricity_80_145mm` | cav_outer | — | — | -0.52 / -0.64 | -0.10 / +0.02 | -0.01 / -0.00 | -0.08 | +0.3 | `7d74c2060026b7ed` |
| `sweep_time_base_25hz` | cav_inner | — | — | -0.70 / +0.59 | +0.15 / +0.15 | -0.01 / -0.01 | -0.04 | +0.8 | `f4712d7f9f39ee9e` |
| `sweep_time_base_100hz` | cav_inner | — | — | -1.06 / -3.27 | -0.02 / -0.02 | +0.00 / +0.00 | +0.04 | +0.3 | `6b67ac6f2a299633` |
| `sweep_time_base_145mm` | cav_outer | — | — | +0.48 / +0.55 | +0.11 / +0.01 | +0.01 / +0.00 | +0.12 | +0.2 | `c6c361b457b90692` |
| `sweep_exposure_threshold_0p4` | cav_inner | C1 -3.88 / -5.57; C2 +1.94 / +5.25; C3m -4.14 / -6.99; C4 20 % -5.62 / -9.46; C4 60 % -3.60 / -8.12; C4 100 % +0.37 / -2.26; F1 1.3 +0.46 / +0.51; F1 2.3 +0.47 / +0.59; F1 4.2 -0.08 / -0.45; F1 4.8 -0.77 / -1.08; F2k +1.99 / +5.82; F2d -8.07 / -36.62; F3g -0.34 / -3.97 | C1, C3m, C4 20 %, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | +9.00 / +2.20 | -3.88 / +49.20 | -0.08 / +3.16 | -0.34 | -5.7 | `ec7f6cc4348fac6a` |
| `sweep_exposure_threshold_0p45` | cav_inner | C1 -7.47 / -7.76; C3m -7.73 / -8.60; C4 20 % -8.60 / -10.74; C4 60 % -7.36 / -9.05; C4 100 % -5.17 / -5.74; F1 1.3 +0.27 / +0.30; F1 2.3 +0.27 / +0.33; F1 4.2 -0.45 / -0.61; F1 4.8 -0.98 / -1.07; F2k +1.60 / +4.53; F2d -3.81 / -22.33; F3g -5.58 / -6.28 | C1, C3m, C4 20 %, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | +3.71 / -2.81 | -7.47 / +31.00 | -0.45 / +2.10 | -5.58 | -4.4 | `b3d694658f5d4629` |
| `sweep_exposure_threshold_0p55` | cav_inner | C1 -6.74 / -6.96; C3m -6.90 / -7.84; C4 20 % -7.88 / -9.60; C4 60 % -6.79 / -8.08; C4 100 % -4.38 / -4.85; F1 1.3 +0.28 / +0.31; F1 2.3 +0.29 / +0.35; F1 4.2 -0.39 / -0.53; F1 4.8 -0.90 / -0.98; F2k +1.66 / +4.52; F2d -4.14 / -22.01; F3g -4.85 / -5.42 | C1, C3m, C4 20 %, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | +3.44 / -2.70 | -6.74 / +31.01 | -0.39 / +2.10 | -4.85 | -4.8 | `bc4fa66c23432f3a` |
| `sweep_exposure_threshold_0p6` | cav_inner | C1 -2.78 / -3.11; C4 20 % -4.87 / -7.54; C4 60 % -2.91 / -5.62; C4 100 % +1.60 / +2.51; F1 1.3 +0.46 / +0.52; F1 2.3 +0.47 / +0.59; F1 4.2 +0.00 / +0.29; F1 4.8 -0.66 / -0.82; F2k +2.11 / +5.88; F2d -7.98 / -36.90; F3g +0.64 / +2.60 | C1, C3m, C4 20 %, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | +8.66 / +1.71 | -2.78 / +49.23 | +0.00 / +3.15 | +0.64 | -7.8 | `7a6a75e3269c871b` |
| `sweep_cutting_spot_0p3` | cav_inner | — | — | -0.38 / -0.16 | +0.01 / +0.01 | +0.00 / -0.00 | +0.03 | +0.0 | `19d3689f934e6190` |
| `sweep_cutting_spot_0p8` | cav_inner | L7 +0.91 / +10.47; C1 +21.13 / +21.49; C3m +18.24 / +18.55; C4 20 % +14.91 / +15.99; C4 60 % +21.10 / +21.79; C4 100 % +35.78 / +37.99; F1 0.5 +0.16 / +0.18; F1 1.3 +0.98 / +1.00; F1 2.3 +0.98 / +1.01; F1 4.2 +1.81 / +1.84; F1 4.8 +1.08 / +1.22; F2k +4.02 / +4.81; F2d -25.82 / -28.99; F3g +33.82 / +40.73; F3d -6.83 / -37.70 | C1, C3m, C4 20 %, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | +1.65 / -3.11 | +21.13 / +130.33 | +1.81 / +6.60 | +33.82 | -6.8 | `b1a7090f29faeb1a` |
| `sweep_corrector_threshold_0p4_145mm` | cav_outer | F2k +0.51 / +1.06; F2d -0.13 / -12.20 | F2k | -1.29 / -0.89 | -0.47 / -0.13 | -0.04 / -0.01 | -0.48 | +0.6 | `837f337560d22528` |
| `sweep_corrector_spot_0p3` | cav_inner | C1 -2.39 / -2.58; C4 60 % -2.37 / -2.79; C4 100 % -2.69 / -2.87; F1 4.2 -0.18 / -0.23; F1 4.8 -0.22 / -0.25; F2k -0.36 / -1.02; F2d +2.35 / +7.43; F3g -2.67 / -3.12 | C1, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | -1.36 / +1.09 | -2.39 / -2.39 | -0.18 / -0.18 | -2.67 | +0.8 | `3a02d76855a8e458` |
| `sweep_exposure_threshold_0p4_145mm` | cav_outer | F2k +0.51 / +1.07; F2d -0.26 / -12.32 | F2k | -1.30 / -0.99 | -0.49 / +0.03 | -0.04 / +0.01 | -0.44 | +0.5 | `ba70ee94ade45fc1` |
| `sweep_pit_width_0p6` | cav_inner | C1 -8.40 / -8.56; C3m -8.12 / -8.31; C4 20 % -8.40 / -9.74; C4 60 % -8.42 / -8.97; C4 100 % -8.48 / -8.72; F1 1.3 +0.15 / +0.16; F1 2.3 +0.11 / +0.14; F1 4.2 -0.51 / -0.54; F1 4.8 -1.07 / -1.10; F2k +0.52 / +0.63; F3g -8.36 / -8.74 | C1, C3m, C4 20 %, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | -1.40 / +0.74 | -8.40 / +15.87 | -0.51 / +1.20 | -8.36 | -1.9 | `b63a76177e28890e` |
| `sweep_pit_width_0p7` | cav_inner | C1 -8.62 / -8.74; C3m -8.34 / -8.59; C4 20 % -8.71 / -10.27; C4 60 % -8.60 / -9.00; C4 100 % -8.70 / -8.91; F1 1.3 +0.13 / +0.15; F1 4.2 -0.54 / -0.58; F1 4.8 -1.08 / -1.09; F2k +0.42 / +0.55; F3g -8.56 / -9.05 | C1, C3m, C4 20 %, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | -1.69 / -0.66 | -8.62 / +14.46 | -0.54 / +1.10 | -8.56 | -1.7 | `8b937f072254c365` |
| `sweep_pit_width_1` | cav_inner | C1 -9.49 / -9.63; C3m -9.26 / -9.45; C4 20 % -9.49 / -10.99; C4 60 % -9.51 / -10.05; C4 100 % -9.59 / -9.77; F1 2.3 -0.10 / -0.15; F1 4.2 -0.64 / -0.66; F1 4.8 -1.11 / -1.14; F3g -9.48 / -9.88 | C1, C3m, C4 20 %, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | -1.78 / +0.56 | -9.49 / +9.63 | -0.64 / +0.76 | -9.48 | -1.7 | `d0aa23974d643540` |
| `sweep_pit_depth_0p8` | cav_inner | C1 -8.99 / -9.22; C3m -8.72 / -8.94; C4 20 % -8.96 / -10.11; C4 60 % -9.03 / -9.57; C4 100 % -9.08 / -9.28; F1 4.2 -0.58 / -0.60; F1 4.8 -1.10 / -1.12; F2k +0.28 / +0.39; F3g -8.98 / -9.35 | C1, C3m, C4 20 %, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | -1.51 / -3.28 | -8.99 / +12.93 | -0.58 / +1.00 | -8.98 | -2.1 | `e02ba07e45d67670` |
| `sweep_focus_m1p3` | cav_inner | C4 100 % +0.94 / +1.19; F1 4.8 +0.13 / +0.15; F2k -0.22 / -0.33 | C4 100 %, F1 4.8, F2k | +1.13 / +0.69 | +0.95 / +0.95 | +0.05 / +0.05 | +0.92 | +1.0 | `76cba70fc36bd72e` |
| `sweep_focus_0p65` | cav_inner | — | — | -0.75 / +0.44 | +0.23 / +0.23 | +0.01 / +0.01 | +0.21 | +0.3 | `98f6cc06fca828f5` |
| `sweep_focus_145mm` | cav_outer | — | C1, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | +1.70 / +0.69 | +0.14 / +3.14 | +0.02 / +0.31 | +0.10 | -1.2 | `cfd25a3d6aacc600` |
| `sweep_focus_clv` | clv | F1 2.3 +0.17 / +0.20; F2k -0.25 / -0.38 | F2k | +1.06 / +0.58 | -0.51 / +0.52 | -0.07 / +0.01 | -0.59 | +0.9 | `8076b0cd412a8d0c` |
| `sweep_radial_tilt_10` | cav_inner | C4 100 % -0.72 / -1.02; F2k -0.23 / -0.38 | C4 100 %, F2k | -1.39 / -0.85 | -0.72 / -0.72 | -0.07 / -0.07 | -0.72 | +0.6 | `7767024d51efe2b5` |
| `sweep_tangential_tilt_10` | cav_inner | C1 -2.54 / -2.69; C4 60 % -2.45 / -3.00; C4 100 % -2.34 / -2.72; F1 4.2 -0.23 / -0.26; F1 4.8 -0.13 / -0.19; F2k -0.50 / -0.66; F3g -2.53 / -3.13; F3d +26.38 / +30.11 | C1, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | -1.75 / -3.35 | -2.54 / -2.54 | -0.23 / -0.23 | -2.53 | +26.4 | `ef868d05f51cc5f8` |
| `sweep_detector_noise_60` | cav_inner | C2 +1.33 / +6.47; C4 20 % -1.78 / -19.23; C4 60 % -0.04 / +3.38; C4 100 % -0.04 / +1.92; F1 0.5 +0.01 / +0.18; F1 1.3 +0.02 / +0.22; F1 2.3 -0.02 / -0.30; F1 4.2 +0.00 / -0.39; F1 4.8 +0.01 / -0.29; F2k -0.02 / +1.27; F2d +0.11 / +7.30; F3g -0.03 / -4.87; F3d +1.48 / +28.03 | C4 20 %, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | +9.53 / +5.11 | -0.08 / -0.08 | +0.00 / +0.00 | -0.03 | +1.5 | `6d9b7ccab4165f82` |
| `sweep_pits_pitch_1p4` | cav_inner | C1 -8.69 / -8.83; C3m -8.41 / -8.63; C4 20 % -8.68 / -10.39; C4 60 % -8.67 / -9.17; C4 100 % -8.79 / -8.97; F1 1.3 +0.12 / +0.14; F1 4.2 -0.55 / -0.58; F1 4.8 -1.08 / -1.11; F2k +0.37 / +0.50; F3g -8.69 / -9.14 | C1, C3m, C4 20 %, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | -1.46 / +0.62 | -8.69 / +13.81 | -0.55 / +1.06 | -8.69 | -1.8 | `d1ec60311f12162e` |
| `sweep_crosstalk_pitch_1p4` | sweep_pits_pitch_1p4 | C1 -0.86 / -1.78; C4 60 % -0.88 / -1.78; C4 100 % -0.84 / -1.66; F1 2.3 -0.02 / -0.19; F1 4.2 -0.07 / -0.19; F1 4.8 -0.10 / -0.28; F2k -0.07 / -0.30 | C4 100 %, F1 4.8 | -1.73 / -0.79 | -0.86 / -0.07 | -0.07 / -0.01 | -0.83 | +0.1 | `85cd0d5d169d4a0f` |
| `sweep_pits_pitch_2` | cav_inner | C1 -8.98 / -9.21; C3m -8.68 / -8.88; C4 20 % -8.95 / -10.33; C4 60 % -8.97 / -9.47; C4 100 % -9.04 / -9.27; F1 4.2 -0.58 / -0.61; F1 4.8 -1.10 / -1.14; F2k +0.32 / +0.45; F3g -8.95 / -9.20 | C1, C3m, C4 20 %, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | -1.55 / +0.44 | -8.98 / +13.40 | -0.58 / +1.03 | -8.95 | -2.0 | `6673bc6279ec65e8` |
| `sweep_crosstalk_pitch_2` | sweep_pits_pitch_2 | — | — | +1.45 / -3.22 | +0.05 / +0.03 | +0.00 / +0.00 | +0.05 | +0.2 | `216ec00eb9d994eb` |
| `sweep_pits_145mm` | cav_outer | — | C4 100 %, F1 4.8 | +0.63 / -0.60 | -0.04 / -1.04 | -0.00 / -0.10 | +0.02 | +0.1 | `2da01b7e35ad0b8c` |
| `sweep_crosstalk_145mm` | sweep_pits_145mm | — | — | +0.58 / -0.58 | -0.24 / +0.03 | -0.03 / -0.00 | -0.31 | +0.0 | `8034cde25824f963` |
| `sweep_pits_clv` | clv | C1 +2.37 / +2.51; C4 60 % +2.42 / +2.74; C4 100 % +2.37 / +2.58; F1 1.3 +0.18 / +0.21; F1 2.3 +0.18 / +0.21; F1 4.2 +0.31 / +0.33; F2k +1.35 / +1.45; F2d -5.39 / -6.03; F3g +2.52 / +2.89 | C1, C3m, C4 20 %, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | +1.09 / -3.44 | +2.37 / +17.47 | +0.31 / +1.19 | +2.52 | -2.2 | `42a0f35989424218` |
| `sweep_crosstalk_clv` | sweep_pits_clv | — | — | +0.72 / +0.56 | +0.16 / -0.01 | +0.01 / +0.00 | +0.15 | -0.4 | `581593411dd60514` |
| `sweep_phase_pit_width_0p5` | cav_inner | C1 -4.16 / -4.32; C4 20 % -4.00 / -6.53; C4 60 % -4.05 / -5.75; C4 100 % -4.45 / -4.79; F1 2.3 -0.09 / -0.17; F1 4.2 -0.32 / -0.49; F1 4.8 -0.39 / -0.45; F2k +0.01 / +2.24; F2d +0.10 / +21.12; F3g -4.32 / -4.85 | C1, C4 20 %, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | +3.06 / +2.41 | -4.16 / -4.16 | -0.32 / -0.32 | -4.32 | -0.4 | `bd01359a62c609f8` |
| `sweep_phase_pit_width_0p6` | cav_inner | C1 -10.51 / -10.75; C2 +0.06 / -6.29; C3m -10.27 / -11.13; C4 20 % -10.07 / -12.67; C4 60 % -10.36 / -12.45; C4 100 % -11.04 / -11.44; F1 1.3 -0.17 / -0.22; F1 2.3 -0.29 / -0.40; F1 4.2 -0.86 / -1.09; F1 4.8 -0.97 / -1.08; F2k -0.05 / +2.29; F2d +3.16 / +30.14; F3g -10.91 / -11.62 | C1, C3m, C4 20 %, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | +4.03 / +4.23 | -10.51 / -10.52 | -0.86 / -0.86 | -10.91 | -0.1 | `373f31c68713041c` |
| `sweep_phase_pit_width_1` | cav_inner | C1 -7.34 / -7.77; C2 +1.38 / +15.70; C3m -6.01 / -9.24; C4 20 % -4.77 / -11.44; C4 60 % -6.59 / -13.97; C4 100 % -11.41 / -12.97; F1 1.3 -0.22 / -0.42; F1 2.3 -0.87 / -1.24; F1 4.2 -0.69 / -1.36; F1 4.8 -0.48 / -0.76; F2k +3.95 / +8.93; F2d -10.86 / +80.45; F3g -10.92 / -12.72 | C1, C3m, C4 20 %, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | +15.08 / +9.57 | -7.34 / -20.68 | -0.69 / -1.81 | -10.92 | -1.6 | `0b02ed110f92a8f3` |
| `sweep_phase_pit_145mm` | cav_outer | F2k +0.99 / +2.41; F2d -4.00 / -28.30 | C4 100 %, F1 4.2, F1 4.8, F2k | +0.95 / -0.93 | +0.01 / -1.09 | +0.00 / -0.11 | +0.10 | +0.6 | `0aace43b042383ec` |
| `sweep_phase_pit_clv` | clv | F1 2.3 +0.11 / +0.16; F1 4.2 +0.05 / +0.16; F2k +0.61 / +2.04; F2d -2.83 / -15.08 | C1, C4 20 %, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | +3.16 / -2.85 | +0.03 / +3.07 | +0.05 / +0.24 | +0.01 | -1.1 | `9c4fa60e78fffef8` |
| `sweep_crosstalk_offset_0p1` | cav_inner_pit_geometry | C4 60 % -0.76 / -1.74; C4 100 % -0.78 / -1.49; F1 4.2 -0.07 / -0.16; F1 4.8 -0.08 / -0.17; F2k -0.13 / -0.33 | C1, C4 60 %, C4 100 %, F1 4.2, F2k | -1.36 / -3.02 | -0.76 / -0.76 | -0.07 / -0.06 | -0.82 | -0.1 | `07b4e8b938f9af9f` |
| `sweep_crosstalk_offset_0p2` | cav_inner_pit_geometry | C1 -1.04 / -2.30; C4 60 % -1.03 / -2.36; C4 100 % -1.05 / -2.32; F1 2.3 -0.12 / -0.28; F1 4.2 -0.11 / -0.23; F1 4.8 -0.08 / -0.21; F2k -0.33 / -0.63; F3g -1.11 / -2.52 | C1, C4 20 %, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | -1.29 / -3.16 | -1.04 / -3.08 | -0.11 / -0.23 | -1.11 | +0.3 | `2bfa891d1ac8091c` |
| `sweep_corrector_threshold_0p49` | cav_inner | C1 -10.81 / -11.45; C2 +1.72 / +5.10; C3m -10.41 / -12.32; C4 20 % -11.42 / -15.02; C4 60 % -10.59 / -13.64; C4 100 % -12.73 / -13.61; F1 1.3 -0.06 / -0.17; F1 2.3 -0.40 / -0.62; F1 4.2 -0.81 / -1.14; F1 4.8 -1.14 / -1.29; F2k +3.08 / +7.01; F2d -10.27 / +54.62; F3g -11.87 / -14.05 | C1, C3m, C4 20 %, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | +8.79 / +2.18 | -10.81 / -11.48 | -0.81 / -0.86 | -11.87 | -8.3 | `0a20099e17fb845b` |
| `sweep_corrector_threshold_0p51` | cav_inner | C1 -10.59 / -12.15; C2 +1.79 / +5.21; C3m -10.27 / -12.94; C4 20 % -11.17 / -15.64; C4 60 % -10.38 / -14.18; C4 100 % -12.71 / -14.59; F1 1.3 -0.13 / -0.24; F1 2.3 -0.56 / -0.76; F1 4.2 -0.82 / -1.19; F1 4.8 -1.05 / -1.29; F2k +2.84 / +6.90; F2d -9.54 / +53.27; F3g -11.76 / -14.76 | C1, C3m, C4 20 %, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | +8.33 / -2.08 | -10.59 / -16.05 | -0.82 / -1.28 | -11.76 | -7.9 | `acd95473afd313a4` |
| `sweep_surface_noise_70` | cav_inner | C4 20 % -0.51 / +8.16; C4 60 % -0.10 / +2.53; C4 100 % +0.05 / +1.49; F1 4.2 +0.01 / +0.17; F1 4.8 -0.00 / -0.19; F2k -0.05 / -0.61; F3d -0.30 / +20.98 | C4 20 %, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | +5.62 / +1.89 | +0.08 / +0.08 | +0.01 / +0.01 | +0.17 | -0.3 | `9e392f4f0426a25e` |
| `sweep_surface_noise_65` | cav_inner | C2 +0.12 / -5.29; C4 20 % -0.78 / +15.07; C4 60 % -0.10 / +4.93; C4 100 % +0.07 / +2.35; F1 4.2 +0.02 / +0.27; F1 4.8 -0.01 / -0.33; F2k -0.08 / -1.13; F2d +0.50 / +8.50; F3g +0.36 / -2.96; F3d -0.25 / +34.89 | C4 20 %, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | +11.06 / +3.94 | +0.14 / +0.13 | +0.02 / +0.02 | +0.36 | -0.2 | `99f58f1d6f455b93` |
| `sweep_surface_noise_62p6` | cav_inner | C1 +0.19 / -1.82; C2 +0.18 / -7.43; C4 20 % -0.76 / +19.34; C4 60 % -0.12 / +6.60; C4 100 % +0.11 / +3.20; F1 0.5 -0.01 / -0.15; F1 2.3 -0.01 / -0.16; F1 4.2 +0.02 / +0.36; F1 4.8 -0.01 / -0.45; F2k -0.09 / -1.42; F2d +0.52 / +10.94; F3g +0.48 / -3.98; F3d -0.64 / +45.48 | C1, C4 20 %, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | +14.35 / +5.51 | +0.19 / +0.19 | +0.02 / +0.02 | +0.48 | -0.6 | `b70ba0ba41202e99` |
| `sweep_surface_noise_145mm` | cav_outer | L1 +0.02 / +7.49; C1 -0.19 / +2.87; C2 -0.26 / -14.08; C3m -0.18 / -5.81; C4 20 % -0.46 / +43.98; C4 60 % +0.30 / -11.82; C4 100 % -0.03 / +6.93; F1 0.5 +0.00 / -0.23; F1 1.3 +0.01 / +0.37; F1 2.3 +0.31 / +0.79; F1 4.2 -0.07 / -0.92; F1 4.8 -0.04 / -0.92; F2k +0.51 / +2.08; F2d +0.94 / +18.32; F3g -0.20 / +8.58; F3d -0.84 / -56.56 | C1, C4 20 %, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | +26.66 / +16.53 | -0.19 / -0.09 | -0.07 / -0.05 | -0.20 | -0.8 | `52e0dcd8535f945e` |
| `sweep_surface_noise_clv` | clv | C1 +0.79 / +2.12; C2 +1.25 / +6.19; C4 20 % +0.60 / +17.35; C4 60 % +0.94 / +6.29; C4 100 % +1.05 / +2.98; F1 1.3 +0.01 / +0.16; F1 2.3 +0.27 / +0.53; F1 4.2 +0.06 / -0.35; F1 4.8 +0.08 / +0.45; F2k +0.17 / +1.86; F2d +0.18 / -12.43; F3g +0.88 / +4.67; F3d -1.36 / -34.90 | C1, C4 20 %, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | +13.74 / +6.73 | +0.79 / -0.04 | +0.06 / -0.01 | +0.88 | -1.4 | `3a9e6e975a45ea43` |
| `sweep_tolerance_delay_early` | cav_inner | F2k -0.21 / -0.44; F3d +23.72 / +27.96 | F2k | -1.82 / +0.76 | +0.00 / +0.00 | +0.00 / +0.00 | -0.00 | +23.7 | `c8dc3255387e9600` |
| `sweep_tolerance_delay_late` | cav_inner | F2k -0.20 / -0.53; F3d -23.75 / -26.63 | F2k | +1.36 / +0.84 | +0.03 / +0.02 | +0.00 / +0.00 | +0.07 | -23.7 | `8586be839c827c73` |
| `sweep_tolerance_t1_392` | cav_inner | C1 -2.12 / -2.24; C4 60 % -2.10 / -2.65; C4 100 % -2.17 / -2.37; F1 1.3 -0.16 / -0.18; F1 2.3 -0.16 / -0.19; F1 4.2 -0.17 / -0.23; F1 4.8 -0.17 / -0.20; F2k -0.48 / -0.61; F3g -1.75 / -2.08 | C1, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | +0.90 / -0.68 | -2.12 / -2.12 | -0.17 / -0.17 | -1.75 | -5.9 | `0919093f2a767acf` |
| `sweep_tolerance_t1_408` | cav_inner | C1 +2.12 / +2.26; C4 60 % +2.11 / +2.63; C4 100 % +2.17 / +2.47; F1 1.3 +0.16 / +0.18; F1 2.3 +0.17 / +0.20; F1 4.2 +0.18 / +0.20; F1 4.8 +0.17 / +0.21; F2k +0.48 / +0.61; F3g +1.78 / +2.12 | C1, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | -1.42 / +0.70 | +2.12 / +2.12 | +0.18 / +0.18 | +1.78 | +6.2 | `852925de7d3e1806` |
| `sweep_tolerance_t2_98` | cav_inner | C1 +1.92 / +2.05; C4 60 % +1.90 / +2.37; C4 100 % +1.97 / +2.25; F1 2.3 -0.16 / -0.19; F1 4.2 +0.16 / +0.18; F1 4.8 +0.16 / +0.18; F2k +0.18 / +0.31; F3g +1.97 / +2.39 | C1, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | -1.33 / -0.86 | +1.92 / +1.92 | +0.16 / +0.16 | +1.97 | +2.5 | `1112243ff08e420c` |
| `sweep_tolerance_t2_102` | cav_inner | C1 -1.86 / -2.09; C4 60 % -1.88 / -2.37; C4 100 % -1.92 / -2.14; F1 4.2 -0.15 / -0.18; F1 4.8 -0.16 / -0.18; F2k -0.29 / -0.40; F3g -1.86 / -2.35 | C1, C4 60 %, C4 100 %, F1 4.2, F1 4.8, F2k | +0.85 / +1.15 | -1.86 / -1.86 | -0.15 / -0.15 | -1.86 | -2.0 | `6894f1023e8b4d6b` |
| `sweep_tolerance_blanking_7p05` | cav_inner | no frames | no frames | — / — | — / — | — / — | — | — | `a7b647b98eaef076` |
| `sweep_tolerance_blanking_7p15` | cav_inner | C4 60 % +1.45 / +2.07; C4 100 % +1.42 / +1.77; F1 4.8 +0.16 / +0.23; F2k +0.14 / +0.34; F3g +1.50 / +2.32 | C4 60 %, C4 100 %, F1 4.8, F2k | -2.03 / +0.98 | +1.43 / +1.42 | +0.10 / +0.10 | +1.50 | -0.6 | `6968b756dbd96b6f` |
| `sweep_tolerance_deviation_0p78` | cav_inner | F1 4.8 -0.04 / -0.15; F2k -0.09 / -0.35 | F1 4.8, F2k | -1.37 / -0.70 | -0.38 / -0.39 | -0.03 / -0.03 | -0.36 | +0.4 | `44d0bcabcd052b71` |
| `sweep_tolerance_deviation_0p82` | cav_inner | F2k +0.13 / +0.39 | F2k | -1.58 / +0.87 | +0.24 / +0.24 | +0.02 / +0.02 | +0.46 | -0.7 | `6e16293efe4e1cca` |

**Against the predictions.** The narrow-band chroma estimates are for a
decoder that compensates the nominal readout only. The servos-off decode
is nearest to one; the defaults decode adds ld-decode's auto chroma, which
sets the chroma gain from the burst.

- **Eccentricity and time-base error.** Nothing changes beyond 0.25 % or
  0.9 ns on average, at any setting up to §4.19.1's limit and to §4.18.1's
  80 µm, at 55 and 145 mm, with either decode; levels within 0.05 mV. So
  ld-decode removes both the ±5.85 mV frequency swing and the 12 µs timing
  swing, as on NTSC. Confirmed, apart from C3a and C3p at the floor and
  single frames of F2k at 25 and 40 µm (−0.31, −0.26 % against 0.25 %).
- **Chroma through the readout** (pit geometry, focus, tilt, the player,
  phase pits). With the servos off, ld-decode's chroma change follows the
  estimate in sign and roughly in size:

  | Effect | Estimate | Servos off | Defaults |
  |---|---|---|---|
  | Pit geometry 0.8 µm, 45° | +10.3 % | +13.6 % | −8.8 % |
  | Pit width 0.6 / 0.7 / 1.0 µm | +12.1 / +10.9 / +7.0 % | +15.9 / +14.5 / +9.6 % | −8.4 / −8.6 / −9.5 % |
  | Phase pits 0.8 µm, against linear 0.8 µm | −28.4 % | −28.3 % | −5.3 % |
  | Phase pits 0.4 µm, 55 mm / 145 mm / CLV | +0.5 / −1.2 / +1.0 % | +1.8 / −1.1 / +3.1 % | +1.8 / +0.0 / +0.0 % |
  | Focus 1.3 µm / 0.65 µm, 55 mm | +2.0 / +0.5 % | +1.0 / +0.2 % | +1.0 / +0.2 % |
  | Focus 2.49 µm, 145 mm / 1.3 µm, CLV | +2.8 / +1.6 % | +3.1 / +0.5 % | +0.1 / −0.5 % |
  | Tilt 7.07 + 7.07 mrad / 10 mrad tangential / 10 mrad radial | −0.8 / −1.4 / −0.1 % | −1.6 / −2.5 / −0.7 % | −1.6 / −2.5 / −0.7 % |
  | Player `bbc_vlp830` | +1.7 % | +1.9 % | +1.9 % |

  F1 follows likewise: the pit geometry's +0.85 dB at 4.2 MHz reads +1.05
  with the servos off, and the phase pits' −2.83 dB reads −2.28. For
  changes within about 2 % the defaults read what the servos-off decode
  reads. For larger changes at 55 mm they depart: every rise of 9 % or
  more with the servos off reads as a fall of 2.8–9.5 % with the defaults
  (pit geometry and widths, the cutting exposures, `cav_inner_impaired`),
  except the 0.8 µm spot's +130 %, which reads +21 %. Falls are reduced
  (phase pits 0.8 µm −28.3 → −5.3 %, 1 µm −20.7 → −7.3 %) or kept (0.5,
  0.6 µm). At 145 mm and on CLV the defaults hold the chroma within 0.1 %
  where the servos-off decode moves by 1–3 %. NTSC's pit-geometry sign
  disagreement (U6) had no servos-off decode to compare; on PAL it lies in
  the servos.
- **Chroma–luma delay** (tilt). F3d +18.9 ns (7.07 + 7.07 mrad) and
  +26.4 ns (10 mrad tangential), against the narrow-band +17.2 and
  +23.9 ns. The PAL full-readout derivation reads +17.3 and +24.2 ns on
  the same pictures, where ld-decode reads +19.8 and +26.9 ns: the RF
  carries the delay, as on NTSC (+21, +29 ns; open item 16). The 10 mrad
  tangential tilt refutes F3d's ±20 ns.
- **Cutting exposure.** No change was predicted at θ ½. The 0.6 µm spot
  moves C1 by −7.7 % (defaults) and +26.1 % (servos off), and the 0.8 µm
  spot by +21.1 % and +130 %; the 0.3 µm spot changes nothing. θ 0.45 and
  0.55 give −7.5 / −6.7 % and +31.0 / +31.0 %, θ 0.4 and 0.6 −3.9 / −2.8 %
  and +49 / +49 %. At 145 mm θ 0.4 changes C1 by −0.5 %. As on NTSC (U5),
  the prediction missed the cutting spot's own MTF, which at 55 mm weights
  the one chroma sideband the optics deliver. The aperture corrector at θ ½
  moves C1 by a further −2.7 % (defaults) and −39.9 % (servos off) against
  the uncorrected cut; θ 0.49 gives −10.8 % (defaults) and −11.5 % (servos
  off) against the ideal disc, and θ 0.51 −10.6 and −16.1 %; at 145 mm (θ 0.4) and with the
  0.3 µm spot it changes C1 by −0.5 and −2.4 %. The reference demodulator,
  which settled the RF's share on NTSC, is not run on the A/B runs.
- **Crosstalk.** No judged change was predicted. At the 1.6667 and 2.0 µm
  pitches, and at 145 mm and on CLV, none occurs beyond C3a and C3p. At
  1.4 µm (−43.9 dB neighbours) and with a tracking offset of 0.1 and
  0.2 µm, C1 falls by 0.76–1.04 % on average (−3.1 % with the servos off at
  0.2 µm) and single frames refute C4 and F1. With the phase pits the
  neighbours change C1 by +1.5 %.
- **Noise.** Predicted: random changes, no mean change. Every noise run's
  mean change is within every judged threshold except C3a and C3p, which
  are spreads and so rise with any noise, and except: F1 at 2.3 MHz
  (+0.31 dB at 145 mm, +0.27 dB on CLV), F2k at 145 mm (+0.51 %), C4 100 %
  on CLV (+1.05 %), and `cav_inner_noisy` with the servos off (C1 +2.3 %,
  the player's +1.9 % with the 0.8 µm pits). Single frames refute nearly
  every row, as noise must. The video SNR (N1, reported) matches the
  prediction for the white detector noise (45.9 and 36.2 dB against 45.9
  and 35.9 dB) and for surface noise at 145 mm (30.1 against 30.0 dB). At
  55 mm and on CLV ld-decode reads 5.9 and 7.0 dB more than the flat
  receiver of the prediction (36.3 dB at 63 dB, 35.9 dB at the 62.6 dB
  limit, 37.0 dB at CLV's 63.5 dB limit, against 30.4, 30.0 and 30.0 dB),
  with the RF's noise verified within 0.1 dB of the same prediction (S9
  note, PAL). So ld-decode rejects part of the surface noise at the
  slower speeds, where its density is highest at low RF frequencies; not
  derived (open item 6). §12.2.2 is met in every run by ld-decode's
  reading.
- **Figure 12 pre-emphasis.** The prediction table above gave F1 re
  0.5 MHz at the worst corner. F1 is measured against the truth, so its
  reference is DC. Re DC, one key at a time (worked out after the runs):

  | Edge | Predicted F1 0.5 / 1.3 / 2.3 / 4.2 / 4.8 MHz (dB) | Measured (defaults) | C1 predicted / measured | F3d predicted / measured |
  |---|---|---|---|---|
  | t₁ 392 ns | −0.11 / −0.16 / −0.17 / −0.17 / −0.17 | −0.11 / −0.16 / −0.16 / −0.18 / −0.17 | −1.98 / −2.12 % | −8.1 / −5.9 ns |
  | t₁ 408 ns | +0.11 / +0.16 / +0.17 / +0.17 / +0.17 | +0.11 / +0.16 / +0.17 / +0.18 / +0.17 | +1.98 / +2.13 % | +8.1 / +6.2 ns |
  | t₂ 98 ns | +0.02 / +0.07 / +0.12 / +0.15 / +0.16 | +0.02 / +0.07 / **−0.16** / +0.16 / +0.16 | +1.80 / +1.93 % | +2.2 / +2.5 ns |
  | t₂ 102 ns | −0.02 / −0.07 / −0.12 / −0.15 / −0.16 | −0.02 / −0.07 / −0.07 / −0.15 / −0.16 | −1.74 / −1.86 % | −2.2 / −2.0 ns |

  ld-decode reads each edge as the transfer function gives it, within
  0.01 dB and 0.15 % of C1, except F1 at 2.3 MHz under t₂ (−0.28 and
  +0.05 dB from the prediction, both decodes; open item 17). Each edge is
  refuted by design: one key at its edge moves F1 by more than ±0.14 dB at
  1.3–4.8 MHz and C1 by more than ±1.67 %.
- **Figure 11 group delay.** F3d +23.7 ns at the early edge and −23.8 ns
  at the late edge, against ±20 ns at 4.43 MHz. The 20T pulse's chroma
  spans 4.43 ± 0.5 MHz, where the edges' delay rises more steeply above
  4.43 MHz (+50 ns at 4.8 MHz) than below (+20 ns at 4 MHz). The edge sits
  on the threshold by construction, so it refutes F3d as predicted; the
  3.7 ns beyond follows from the table's slope. Nothing else changes
  beyond single frames of F2k (−0.44 and −0.53 %, means −0.21 %).
- **Blanking carrier (§9.2.2).** At 7.15 MHz every level moves by at most
  −0.53 mV, so ld-decode clamps to the signal, as the prediction allows.
  C1 rises 1.4 % and F1 0.10 / 0.16 dB at 4.2 / 4.8 MHz. The readout
  explains it (worked out after the run): the narrow-band estimate at a
  carrier 50 kHz higher gives C1 +1.7 % and F1 +0.14 / +0.15 dB, because the
  sidebands move up the readout transfer. At 7.05 MHz **ld-decode decodes
  no frame**, with either decode: "Unable to find any sync pulses" for the
  whole RF. The RF carries its carrier at 7.056 MHz (spectrum peak, against
  7.106 MHz on the nominal run) at the same level. Shorter runs (25 frames)
  locate the edge: ld-decode decodes at 7.06, 7.07, 7.08, 7.09 and
  7.10 MHz and nothing at 7.055 and 7.05 MHz. So it loses lock between 40
  and 45 kHz below the nominal carrier, inside §9.2.2's ±50 kHz
  ([PAL-U5](ld-decode-findings.md#pal-u5-no-lock-at-the-lower-blanking-carrier-edge)).
- **Deviation (§9.2.3).** At 780 and 820 kHz the levels move by −0.53 and
  −0.56 mV (L3), against ∓17.5 mV for fixed constants, so ld-decode scales
  by a reference within the signal. C1 moves by −0.4 and +0.2 %. Confirmed
  apart from single frames of F2k (−0.35, +0.39 %) and, at 780 kHz, F1 at
  4.8 MHz (−0.15 dB).

**Triage.**

| Refuted (A/B) | Runs | Class | Evidence |
|---------------|------|-------|----------|
| C3a, C3p | every run but the 0.3 µm spot | Noise, at the comparator's floor | Single frames of about 1 % and 1° against a floor of 0.52 % and 0.24° (Baseline results); means below 0.3 % and 0.1° where nothing else changes |
| Every row (single frames) | surface and detector noise | Noise | Mean changes within every threshold but the exceptions above; the RF's noise matches its prediction (S9 PAL) |
| C1, C3m, C4, F1 4.2–4.8 MHz, F3g, F2k; C2 and F2d in single frames (phase pits) | pit geometry and widths, phase pits, focus at 1.3 µm, tilt, the player, the 0.4 µm phase pits on CLV | Disc effect (servos off); Unattributed (PAL-U4, defaults) | With the servos off ld-decode reads the narrow-band estimate's sign and size (table above). With the defaults the 55 mm chroma is ld-decode's own compensation of one sideband (PAL-U4), and its auto chroma reverses changes beyond about 2 % |
| F3d | tangential tilt 10 mrad | Disc effect | The RF carries the delay: the PAL full-readout derivation reads +24.2 ns against ld-decode's +26.9 ns on pictures 1–10, and the reference decoder within 0.2 ns of ld-decode (open item 16) |
| C1, C3m, C4, F1, F2k, F2d, F3g, L7, L8 | cutting exposure, the aperture corrector, `cav_inner_impaired` | Unattributed (as NTSC U5) | No change was predicted; the cutting spot's MTF moves the chroma, and the RF's share is not measured on the A/B runs |
| C1, C4, F1, F2k | crosstalk at 1.4 µm and with tracking offsets | Disc effect | Neighbours at −44 dB and the offsets' added crosstalk (S11); no prediction of the decoded size was made |
| F1, C1, C4, F3g, F2k, F3d | Figure 11 and Figure 12 edges, blanking 7.15 MHz | Disc effect | Read as the transfer functions predict (above), except F1 2.3 MHz under t₂ (open item 17) |
| Every row (no frames) | blanking 7.05 MHz | Unattributed ([PAL-U5](ld-decode-findings.md#pal-u5-no-lock-at-the-lower-blanking-carrier-edge)) | The RF carries a 7.05 MHz carrier, inside §9.2.2; ld-decode finds no sync at 7.055 MHz and below, and locks at 7.06 MHz |
| F2k (single frames) | eccentricity 25, 40 µm; deviation edges | Noise | −0.26 to +0.39 % in single frames, means within 0.13 % |

No A/B discrepancy is a model finding: every impaired stage conforms to its
PAL note (Phase 6). None is a decoder finding: GGV1011, the one PAL
capture compared (Phase 9), attributes none of them
([GGV1011](#ggv1011-plan-task-93)).

### Impairments and tolerances with audio and EFM (plan Tasks 8.2 and 8.3)

**Run.** `scripts/round_trip.py --standard pal --baselines
--audio-impairments --audio-tolerance`, with the same tools as the video
runs. The inner CAV and CLV discs carry the analogue programme (−26 dB) or
the EFM audio programme (−27 dB). Each run is judged against the same disc
without the change. Every run pairs 296 of the 330 truth frames, as the
Phase 7 discs do. The video A/B of each run is reported. It changes as the
video runs do, plus the EFM's products in the video on the EFM discs (AV2),
and is not repeated here. AU4 "added" is the power difference.

| Run | AU1, AU2 change (I, II) | AU4 added: ld-decode / reference / predicted (I, II) | AU3 (I) | EF2 (BLER, worst 10 s) | EF3; EF5 | Verdict |
|-----|-------------------------|-------------------------------------------------------|---------|------------------------|----------|---------|
| Noise 62.6 dB CNR, CAV 55 mm | 0.000; ≤ 0.002 dB | −68.4, −67.6 / −68.6, −68.5 / −68.6, −68.6 dB | −57.1 → −54.7 dB | 1.27 × 10⁻³, 1.51 × 10⁻³ | identical PCM; Q as the baseline | confirmed (analogue); EF5 refuted (EFM) |
| Noise 63.5 dB CNR, CLV | 0.000; ≤ 0.002 dB | −69.2, −68.4 / −69.4, −69.3 / −69.4, −69.3 dB | −57.1 → −55.0 dB | 1.03 × 10⁻³, 1.22 × 10⁻³ | identical PCM; Q loses one more section | confirmed; EF5 refuted |
| Time-base error 11.9 µs p-p, 25 Hz | +0.002; ≤ 0.004 dB | −77.9, −74.2 / −43.9, −40.0 / −43.9, −40.0 dB (nominal clock) | −57.1 → −54.9 dB | 3.42 × 10⁻⁴ | identical PCM; Q as the baseline | confirmed; EF5 refuted |
| Time-base error 0.74 µs p-p, 100 Hz | +0.002; ≤ 0.081 dB | −77.9, −74.2 / −56.0, −52.1 / −56.0, −52.1 dB (nominal clock) | −57.1 → −55.3 dB | 3.42 × 10⁻⁴ | identical PCM; Q as the baseline | confirmed; EF5 refuted |
| 0.8 µm pits, linear | 0.000; 0.000 dB | −85.4, none / none, −114 dB | unchanged | 2.74 × 10⁻⁴ | identical PCM; Q as the baseline | confirmed; EF5 refuted |
| Crosstalk (against 0.8 µm pits) | 0.000; 0.000 dB | none, −97.2 / none, none | unchanged | 3.20 × 10⁻⁴ | identical PCM; Q as the baseline | confirmed; EF5 refuted |
| 0.8 µm phase pits (against the same pits, linear) | 0.000; ≤ 0.006 dB | −62.0, −61.1 / −25.5, −73.8 dB | −57.1 → −50.5 dB | **0.573**, 0.635: beyond the 8 × 10⁻² limit | **PCM differs** (176 567 of 320 969 samples); Q loses 607 sections | confirmed (analogue); refuted (EFM) |
| 0.4 µm phase pits | 0.000; ≤ 0.001 dB | −73.6, −73.2 / −78.6, −85.3 dB | −57.1 → −56.2 dB | 1.04 × 10⁻³ | identical PCM; Q loses one more section | confirmed; EF5 refuted |

The EFM baseline (CAV 55 mm and CLV alike) reads BLER 3.31 × 10⁻⁴ and loses
one subcode section, the Phase 7 disc effect (Audio and EFM results). EF5
is judged absolutely, as on the baselines, so every EFM run is refuted on
it. Every EFM run but the 0.8 µm phase pits loses that same section
(absolute time 00:08:30), and two runs lose one more (below).

**Tolerance sweep with audio and EFM**, on the inner CAV disc:

| Key | Edge | AU1 change | AU2 change at 15 / 20 kHz | AU4 (ld-decode; reference) | EF2 | Verdict |
|-----|------|------------|---------------------------|----------------------------|-----|---------|
| `analogue_level_db` | −27 | 0.000 dB | 0.000 / 0.00 dB | −71.8 → −70.8; −71.4 → −70.4 dB | — | confirmed |
| | −25 | 0.000 dB | 0.000 / 0.00 dB | −71.8 → −72.9; −71.4 → −72.5 dB | — | confirmed |
| `audio_pre_emphasis.t1_us` | 73.5 | −0.031 dB | −0.138 / −0.14 dB | unchanged | — | confirmed |
| | 76.5 | +0.032 dB | +0.135 / +0.14 dB | unchanged | — | confirmed |
| `deviation_khz_at_full_scale` (§8.1) | 119.5 | **+1.547 dB** (reference +1.547) | I −0.019, **II −0.881 dB** (worst, at 20 Hz) / −0.00, −0.06 dB | unchanged | — | refuted |
| `efm_level_db` | −28 | — | — | — | 1.31 × 10⁻³ | EF2, EF3 confirmed; EF5 as the baseline |
| | −26 | — | — | — | 6.85 × 10⁻⁵ | as above |
| `high_pass_t1_us` | 70, 80 | — | — | — | 3.08, 3.20 × 10⁻⁴ | as above |
| `pre_emphasis_t2_us` | 4.9, 5.1 | — | — | — | 2.05, 4.11 × 10⁻⁴ | as above |
| `pre_emphasis_t3_ns` | 312, 324 | — | — | — | 3.77, 2.28 × 10⁻⁴ | as above |
| `low_pass_cutoff_mhz` | 1.7497, 1.7578 | — | — | — | 3.08, 3.20 × 10⁻⁴ | as above |

Every EFM edge gives decode-orc's PCM identical to the truth's and loses
only the baseline's subcode section.

**Against the predictions.**

- **Noise: confirmed.** The added noise in the reference demodulator is
  the noise model's within 0.1 dB, and ld-decode's within 1.0 dB of it. On
  NTSC ld-decode added 4–5 dB more than the reference (A2); on PAL it does
  not. BLER at the §12.2.2 limits is 1.27 and 1.03 × 10⁻³, inside the
  recommended 3 × 10⁻² (NTSC 7.0 and 4.75 × 10⁻²): the PAL EFM band lies
  lower, where the readout passes more and the noise density is lower.
  The CLV run loses one more subcode section to a CRC failure at that BLER.
- **Time-base error: the decoder follows the time base**, as on NTSC. The
  reference demodulator, on the RF's nominal clock, reads exactly the
  predicted tones (−43.9 / −40.0 dB at 25 Hz, −56.0 / −52.1 dB at
  100 Hz). ld-decode adds −77.9 / −74.2 dB at either rate. EFM is
  unaffected.
- **Pits and crosstalk: no change**, as predicted.
- **Phase pits.** At 0.4 µm the audio is unchanged, BLER rises to
  1.0 × 10⁻³ and one more subcode section is lost. At 0.8 µm the replica
  of the video below the carrier (NTSC finding U8) overwhelms the EFM:
  BLER 0.57, decode-orc's PCM differs, 607 sections lost. In the analogue
  audio the reference demodulator adds −25.5 dB on channel I (0.68 MHz,
  nearer the replica) and −73.8 dB on channel II, and ld-decode −62.0 /
  −61.1 dB; THD+N rises to −50.5 dB. AU1 and AU2 hold, where NTSC's
  ld-decode response moved by up to 2.5 dB. As on NTSC, this is the
  model's prediction for pits wider than production discs' (0.4–0.6 µm),
  read by its least certain part (S11 note), not a decoder finding.
- **Levels.** The audio is unchanged, as predicted for FM. On the
  analogue disc without EFM, the AU4 floor moves by +1.0 and −1.1 dB for
  the −1 and +1 dB level edges, in both decoders: minus the level change,
  as predicted for additive interference.
- **§8.3's t₁: confirmed to 0.003 dB.** AU1 −0.031 / +0.032 dB and AU2 at
  15 kHz −0.138 / +0.135 dB, against −0.031 / +0.032 and −0.141 /
  +0.137 dB predicted.
- **§8.1: AU1 as predicted, AU2 not.** At 119.5 kHz at full scale the
  programme peaks at §8.1's ±150 kHz, and both decoders read AU1 +1.547 dB
  against the predicted +1.55 dB, refuting AU1's ±0.1 dB by design.
  AU2 was predicted unchanged. The reference demodulator reads it within
  0.004 dB on both channels. ld-decode's channel I is unchanged, but its
  channel II moves by −0.88 dB at 20 Hz and +0.22 dB at 100 Hz (within
  0.03 dB from 200 Hz to 15 kHz), so the change is ld-decode's
  ([PAL-A3](ld-decode-findings.md#pal-a3-channel-ii-low-frequency-response-at-the-81-deviation)).
- **EFM level and filters: confirmed.** BLER stays within 1.3 × 10⁻³ at
  every edge (−28 dB EFM is the highest), decode-orc's PCM is identical
  and the subcode loses only the baseline's section.

**Triage.**

| Refuted | Runs | Class | Evidence |
|---------|------|-------|----------|
| EF5 (the baseline's section) | every EFM run | Disc effect | The Phase 7 baseline loses the same subcode section at 00:08:30 to one subcode symbol, on every disc; EF5 is judged absolutely |
| EF5 (one more section) | noise on CLV, 0.4 µm phase pits | Noise | A subcode CRC failure at BLER about 1 × 10⁻³; PCM identical |
| EF2, EF3, EF5 | 0.8 µm phase pits, EFM | Disc effect | The phase-pit readout's replica of the video falls in the EFM band, as on NTSC (U8); the model's prediction for wide pits |
| AU1 | §8.1 edge | Disc effect | Predicted +1.55 dB, read +1.547 dB by both decoders: the RF carries more deviation for the same programme, which §8.1 allows, and both decoders read full scale at a fixed deviation |
| AU2 | §8.1 edge | Unattributed ([PAL-A3](ld-decode-findings.md#pal-a3-channel-ii-low-frequency-response-at-the-81-deviation)) | Channel II only, at 20 and 100 Hz, in ld-decode only; the reference demodulator reads the same RF flat |
| AU2 (absolute) | every analogue run | Decoder characteristic (PAL-A1) | As the baselines: AU2 is judged by its change here, and every change but §8.1's is within 0.1 dB |

### CX results

```bash
nix develop "git+file://$PWD" --command python3 -E -B scripts/round_trip.py \
    --standard pal --baselines --audio cx_off_carrier cx_carrier cx_off_cav_inner cx_cav_inner
```

ld-creator `4454db0` with the working tree (the binary is Phase 6's),
videosynth `a7c0467`, ld-decode `8.0.0pre1+git.d6055b3`. The four runs
took 20 min.

| Run | RF SHA-256 |
|-----|------------|
| `cx_off_carrier` | `e39cf80b63072c885b7c02d8cc731c72e6126aa1ec9005e08316a253aa0098fb` |
| `cx_carrier` | `4a1ee48abe71197d95c32306f60a7b866fe364bec8d59f11de3a2d44ef0c8257` |
| `cx_off_cav_inner` | `0a1ec819614c1f966a8abd2c66f8ffe9c0d315fbed44ee139b6cf11ab91a791d` |
| `cx_cav_inner` | `5d78a7401cfb4fa4e122e35e16073fe20f80150aedc2d92c5ccba9ade86507b4` |

**A2's effect on the programme**, from the taps: at the end of the tones
it adds +16.29 dB (channel I) and +15.30 dB (channel II). NTSC's taps read
+16.42 and +15.43 dB: PAL's 30-frame tones last 1.2 s against NTSC's
1.001 s, so they settle further towards the +15 dB of the steady state.
ld-creator's §8.1 scan accepted the compressed programme on both discs.

| # | Carrier, A2 off | Carrier, A2 on | CAV 55 mm, A2 off | CAV 55 mm, A2 on |
|---|-----------------|----------------|-------------------|------------------|
| CX0 | CX on; disagrees (control) | CX on; agrees | CX on; disagrees (control) | CX on; agrees |
| AU1 | −0.005 dB, confirmed | −0.005 dB, confirmed | −0.003 dB, confirmed | −0.003 dB, confirmed |
| CX1 | — | +16.288 / +15.296 dB against A2's +16.293 / +15.301: **confirmed** | — | +16.290 / +15.298 dB: **confirmed** |
| AU2 at 10 / 15 / 20 kHz | −0.18 / −0.50 / −1.62 dB | −0.19 / −0.58 / −1.80 dB | −0.18 / −0.51 / −1.62 dB | −0.19 / −0.58 / −1.80 dB |
| AU2 at 20 / 50 Hz | within 0.02 dB | within 0.02 dB | within 0.02 dB | within 0.02 dB |
| AU2 verdict | refuted | refuted | refuted | refuted |
| AU3 (recorded programme's own) | −46.2, −56.2 dB (−116 dB) | −25.6, −38.1 dB (−25.6, −38.1 dB) | −40.4, −51.4 dB (−116 dB) | −25.6, −38.1 dB (−25.6, −38.1 dB) |
| AU4 | −77.5, −87.7 dB | −77.5, −87.7 dB | −71.8, −81.3 dB | −71.8, −81.3 dB |
| AU7 | +173.5 µs | +173.5 µs | +173.6 µs | +173.6 µs |
| AV1 (A2 on against off) | — | **refuted**: C3a +0.66 %, C3p +0.28° | — | **refuted**: C3a −4.1 %, C3p +0.74°, F2k −0.26 % |

The reference demodulator gives AU1 within 0.001 dB and AU2 confirmed on
all four discs, and the same AU3 as the recorded programme with A2 on.

**Triage.**

- **CX0 and CX1, confirmed.** The comparator reads PAL's CX status code,
  and ld-decode `--PAL` applies no CX expansion: its output follows the
  recorded programme to 0.005 dB, and its level against the uncompressed
  programme is A2's own gain. That is the prediction, so there is no
  finding.
- **AU2 at 10–20 kHz.** ld-decode's audio filters
  ([PAL-A1](ld-decode-findings.md#pal-a1-analogue-audio-response-above-10-khz)),
  as on the analogue disc. With A2 on, the response at 15 kHz is 0.08 dB
  lower on both discs (NTSC: 0.01 dB). The reference demodulator is flat
  on the same RF, so the difference is ld-decode's; it is reported within
  PAL-A1. NTSC's low-frequency error on the quiet sweep with A2 off
  (−1.4 dB at 20 Hz) does not appear on PAL.
- **AU3.** With A2 on it is the method, as on NTSC: the recorded
  programme's own value. With A2 off, ld-decode's −40.4 to −56.2 dB on
  −30 dBFS tones is PAL-A2.
- **AV1.** The analogue disc's pattern (Audio and EFM results): on the
  carrier diagnostic noise at the comparator's floor (the analogue disc's
  A/B read C3a +0.65 %, C3p +0.53°), and at 55 mm the disc effect (there
  C3a −3.7 %, C3p −0.9°, F2k). NTSC's carrier diagnostic held here; PAL's
  analogue carrier diagnostic did not either.

### GGV1011 (plan Task 9.3)

The real-disc plan's Phase 3 measurements, repeated on the one PAL disc,
GGV1011, both sides ([real-disc plan, PAL](real-disc-validation-plan.md#pal-ggv1011)).
The player is not recorded. Each side was cut at pictures 300, 3000, 6000,
9000, 12 000, 15 000, 18 000, 21 000 and 23 500 (55.5–94.2 mm), 15 frames
each, by `capture_survey.py excerpt --standard pal`. The tools are NTSC's,
with their PAL modes (plan Task 9.2).

The model is ld-creator's PAL defaults at each excerpt's radius:

- stripes at NA 0.40;
- the `iec_reference` front end and the DdD capture;
- no noise;
- the PAL round trip's programme (its frames 50–63), with and without
  analogue audio.

Phase-pit runs (0.4 and 0.5 µm) at 55.5 and 94.2 mm give the replica's
prediction. Runs with surface noise give the noise key's scale. Reproduce
with the commands in `scripts/README.md` ("Catalogue, excerpts, line lock
and readout against radius").

**Predictions.** They are the NTSC rows and the model, carried to PAL
unchanged: no value was fitted to GGV1011 before its measurement. They
were written into this document after the runs, so they are stated only as
those rows give them.

| Effect | Prediction | From |
|---|---|---|
| Readout against radius | One NTSC player's `S11.player_readout_fit` values (NA 0.430–0.449, c +0.59 to +1.53 dB, the gain recentred on 7.1 MHz at ±4.43 MHz) describe the PAL player within the row's held-out residual, 0.23–0.28 dB rms and 0.64 dB worst. `S12.vlp830_fit`, a front end flat within 0.3 dB to 10 MHz, changes the response by less than 0.1 dB | Register; NTSC metrics Task 4.1 |
| Subcarrier levels | Capture minus model −1.2 to −4.3 dB, as on NTSC (R1; tolerance ±1.5 dB), the readout's share rising with radius | Outliers R1 |
| Video replica | Carried with the model's sign, 2.8–12.6 dB below 0.4 µm phase pits, falling with radius at a fifth to a half of the model's rate | Outliers P8 |
| Crosstalk | Not measurable on CAV still runs: their method floor is −14 to −18 dB, and the model's neighbours are −44 to −65 dB | NTSC metrics Task 4.3 |
| Surface noise | Additive CNR 60.9–69.2 dB in 30 kHz, rising with radius, and a phase-only part on some discs. §12.2.2's 30 dB video SNR at 55 mm needs a key of about 62.6 dB (the validator: 24.7 dB at 57 dB; 30.41 dB predicted and 30.31 dB measured at 63 dB, Phase 6) | `S9.noise_cnr`; S9 PAL |
| Time base | Inside IEC 60856 §4.19.1. The eccentric part lies within `S10.eccentricity_captured`'s 17.6–69.5 µm. The 2nd harmonic is 0.07–0.72 µs p-p, the 3rd–10th ≤ 0.52 µs, and the wander 24–710 ns rms in 0.5–30 Hz | Register; NTSC metrics Task 4.4 |

**Frame locking.** The model's frames first locked a field late. The PAL
round trip's truth (videosynth `657aff5`, on which the model RF was made) has a sixth post-equalising
pulse in field 1, on line 6, where a 625-line signal has a normal sync.
GGV1011 has none. Its field 1 therefore starts its normal sync on line 7,
and the rule that told the fields apart by the normal-sync lines alone
took field 2 for field 1. `line_lock.frame_starts` now finds field 1 from
the vertical interval's half-line phase: field 1's broad pulses start on
0H of line 1, field 2's in the middle of line 313. On both GGV1011 sides
it gives the frames the old rule gave, with the VBI's field 1 first. The
truth's sixth pulse is outliers PAL-M1.

**The disc.** GGV1011's blanking carrier reads 7.0905–7.0919 MHz on every
excerpt, 8–10 kHz below 7.1 MHz. The sync tip is 287 mV below blanking.

#### The readout against radius

Capture minus model in dB, through the IEC chain with the playback
equaliser. The quantities are:

- the burst on the blanking carrier;
- line 332's D2 subcarrier, the mean of its six treads (carriers 7.1 to
  7.9 MHz);
- the carrier envelope from sync tip to blanking (6.757 → 7.1 MHz);
- the envelope from blanking to line 19's white bar (7.1 → 7.9 MHz).

GGV1011 has no line 20 or 333, so no multiburst. Side 2 reads within
0.17 dB of side 1 at every radius.

| Radius (mm) | Burst | D2 | Blanking / sync tip | White / blanking |
|---|---|---|---|---|
| 55.5 | −0.80 | −0.69 | +0.64 | +0.82 |
| 65.0 | +0.59 | +0.93 | +0.33 | +0.54 |
| 75.0 | +1.52 | +1.88 | +0.25 | +0.36 |
| 85.0 | +1.92 | +2.28 | +0.16 | +0.28 |
| 94.2 | +2.17 | +2.70 | +0.09 | +0.07 |

Fitted on 55.5, 65, 75, 85 and 94.2 mm, held out on 60, 70, 80 and 90 mm:

| Readout | NA_eff | c (dB at ±4.43 MHz) | Held-out rms (dB) | Held-out worst (dB) |
|---|---|---|---|---|
| Model (NA 0.40, flat) | 0.400 | 0 | 1.20–1.21 | 2.56–2.58 |
| NA, stripes | 0.397 | 0 | 1.18–1.19 | 2.53–2.55 |
| NA and player gain, fitted | 0.452–0.454 | +2.47 to +2.51 | 0.35–0.39 | 0.71–0.75 |
| LD-V4300D unit 1 (0.445, +1.52 dB), held fixed | 0.445 | +1.52 | 0.68–0.69 | 1.46–1.48 |
| LD-V4400 (0.430, +1.25 dB), held fixed | 0.430 | +1.25 | 0.73–0.74 | 1.64–1.66 |
| CLD-V2800 (0.437, +0.59 dB), held fixed | 0.437 | +0.59 | 1.18 | 2.26–2.28 |
| `S12.vlp830_fit` front end, NA fitted | 0.399 | 0 | 1.15–1.16 | 2.49–2.51 |

- **The row's form holds on PAL.** NA and a symmetric gain about the
  carrier fit GGV1011's player as they fit NTSC's: 0.35–0.39 dB held out,
  against 0.23–0.28 dB on NTSC.
- **Its values do not transfer.** Each NTSC player's values, held fixed,
  leave 0.68–1.18 dB rms. The PAL fit lies beyond all three (NA 0.453
  against 0.430–0.449, c +2.5 dB against +0.6 to +1.5 dB). The PAL
  player's model is not known, so this is a fourth player, not a
  held-out check of one already fitted.
- **What is left is a disc term, not a radius term.** The fit leaves the
  burst −0.17 to −0.75 dB and D2 +0.36 to +0.63 dB at every radius, so
  GGV1011 records D2 0.8–1.1 dB higher against its burst than the truth's
  280 mV against 300 mV.
- **`S12.vlp830_fit` does not describe this player.** Its response is flat
  within 0.3 dB below 10 MHz, so it leaves the model's 1.16 dB. The
  readout's +2.5 dB at ±4.43 MHz is not a VLP830-like roll-off. As on NTSC
  (outliers R7, G3), readout and player are not separated.

#### Subcarrier levels

Channel I and II re the carrier at blanking (`audio_efm_levels.py
--standard pal`), capture minus model, dB. Side 2 reads within 0.07 dB of
side 1.

| Radius (mm) | 55.5 | 60 | 65 | 70 | 75 | 80 | 85 | 90 | 94.2 |
|---|---|---|---|---|---|---|---|---|---|
| Channel I | −2.74 | −2.03 | −1.30 | −0.85 | −0.54 | −0.21 | +0.00 | +0.19 | +0.25 |
| Channel II | −2.49 | −1.73 | −0.99 | −0.53 | −0.22 | +0.13 | +0.34 | +0.52 | +0.57 |

- **Inside R1's range at the inner radii, above it outside.** The capture
  is −2.7 to +0.6 dB against the model, within ±1.5 dB beyond 60 mm.
- **The PAL readout accounts for most of the slope.** With NA 0.453 the
  carrier rises 2.2 dB more than the model's from 94.2 to 55.5 mm. That
  leaves a constant +1.0 dB and 0.33–0.34 dB rms, still running from
  −0.70 to +0.16 dB with radius.
- **The player gain is not extrapolated.** Extending the fit's quadratic
  gain down to the subcarriers, outside the 2.7–11.5 MHz it was fitted
  over, leaves 0.54 dB rms about −3.9 dB.
- **The recorded level is not separated.** The carrier's AM reads it at
  −27.3 to −28.8 dB on the capture and −26.0 dB on the model, so it moves
  with the readout here. So R1's test, whether `S11.player_readout_fit`
  explains the levels, is partly met on PAL: the NA part explains most of
  the slope, and the gain part cannot be carried below 2.7 MHz.

#### The video replica

`baseband_replica.py --standard pal`, gain in dB re carrier per MHz of
deviation, 0.1–0.5 MHz (the band below channel I):

| | 55.5 mm | 60 mm | 75 mm | 94.2 mm |
|---|---|---|---|---|
| GGV1011 side 1 / side 2 | −23.9 / −24.4 | −23.5 / −23.7 | −27.5 / −27.2 | −32.6 / −32.7 |
| Phase pits 0.4 µm / 0.5 µm | −16.8 / −14.0 | | | −26.7 / −23.7 |
| Stripes (the default) | none | none | none | none |

- **The replica is the model's**, with its sign (phase −171° to −176°
  against −178°), coherent at γ² 0.07–0.15.
- **It is 5.9–7.6 dB below 0.4 µm phase pits** and 8.9–10.4 dB below
  0.5 µm, inside P8's 2.8–12.6 dB.
- **It falls at nearly the model's rate**, 8.3–8.7 dB from 55.5 to
  94.2 mm against 9.7–9.9 dB, where GGV1069 fell at a fifth to a half of it. The
  0.8–0.95 and 1.2–1.75 MHz bands agree within their coherence.

#### Crosstalk

Side 1 at pictures 2240–2263 crosses a chapter boundary, from a white
field to a black one, at picture 2251 (58.7 mm). `crosstalk_noise.py
stills --standard pal` finds the two runs and fits the boundary frame on
its run-mate four frames back, PAL's colour sequence. ε reads −16.5 dB
(outer) and −15.9 dB (inner), against the null's −17.8 dB. That is the
method floor NTSC found (−14 to −18 dB), set by the time-base wander
between two reads of a track. As predicted, the crosstalk is not
measurable this way.

#### Surface noise

`crosstalk_noise.py noise --standard pal` on blank lines 8–12 and
320–325, 13 frames averaged in four-frame colour sequences. Side 2's CNR
reads within 0.5 dB of side 1's.

| Radius (mm) | 55.5 | 60 | 65 | 70 | 75 | 80 | 85 | 90 | 94.2 |
|---|---|---|---|---|---|---|---|---|---|
| CNR, additive part (dB in 30 kHz) | 57.2 | 59.2 | 60.8 | 61.7 | 63.0 | 63.7 | 64.2 | 65.1 | 65.2 |
| Phase part over amplitude part, low / high offsets (dB) | +2.9 / +0.3 | +3.2 / +0.7 | +5.3 / +0.9 | +3.7 / +1.3 | +3.9 / +1.6 | +3.6 / +1.6 | +3.3 / +1.8 | +2.7 / +2.3 | +2.1 / +2.2 |
| Video SNR, IEC chain, lines 8–15 and 320–327 (dB) | 30.9 | 32.6 | 34.2 | 35.3 | 36.2 | 37.1 | 37.7 | 38.3 | 38.5 |

Noisy model runs give the tool's scale. A key of 57 dB at 55.5 mm reads
50.5 dB. 65 dB at 94.2 mm reads 66.0 dB, with video SNR 41.4 dB. The CNR
is read against the carrier the readout leaves; the key's reference
carrier is the readout's ideal.

- **The CNR rises 8 dB with radius, below `S9.noise_cnr`'s 60.9–69.2 dB at
  the inner radii.** In the key's terms, with the PAL readout's carrier
  (3.2 dB above the model's at 55.5 mm, 1.0 dB at 94.2 mm), GGV1011 carries
  about 60.5 dB at 55.5 mm and 63 dB at 94.2 mm. Without that correction
  it is 63.6–64.2 dB.
- **The noise is not purely additive.** On every excerpt a phase-only part
  stands 2–6 dB above the additive part at low offsets and 0.3–2.5 dB at
  high ones, more than GGV1069's +1.2 to +2.8 dB. That is the accepted S9
  deviation, now seen on a second disc.
- **It matches the video SNR at 94.2 mm.** The model at 66 dB reads
  41.4 dB and the capture at 64.7–65.2 dB reads 38.0–38.5 dB. 1 dB of
  that is the CNR, and the phase part's 2.2 dB, which an FM demodulator
  reads, accounts for the rest.
- **At 55.5 mm GGV1011 meets §12.2.2**, 30.9 dB in the IEC chain's
  unweighted 5.5 MHz. At the key its CNR implies (60.5–63.6 dB) the S9
  PAL prediction is 28–31 dB before the phase part and about 3 dB less
  with it, so there the prediction is 3–6 dB pessimistic. The noise
  model at 55.5 mm could not be read for video SNR (`audio_efm_levels.py`
  found no blank lines in it), so the share is not measured on model RF.
  Open item 6 (ld-decode 5.9 dB better than the prediction for surface
  noise at 55 mm) points the same way.

#### Time base

`timebase_spectrum.py --standard pal`, 0.6 s per excerpt. Every excerpt
turns at 25.000 Hz and lies inside §4.19.1, the worst at 0.88 of its limit
(7.73 against 8.78 µs at 94.2 mm, side 2).

| Side | Once-around, 55.5 / 94.2 mm (µs p-p) | Eccentric part | Radius-independent part | 2nd harmonic (µs p-p) | 3rd–5th (µs p-p) | 0.5–30 Hz (ns rms) | Above 1 kHz (ns rms) | Period offset (ppm) |
|---|---|---|---|---|---|---|---|---|
| 1 | 7.81 / 5.72 | 22.8 µm | 2.63 µs p-p | 0.50 → 0.88 | ≤ 0.39 | 28–39 | 1.3–8.9 | −2.3 to −0.2 |
| 2 | 8.74 / 7.32 | 15.4 µm | 5.20 µs p-p | 0.93 → 1.47 | ≤ 0.29 | 24–38 | 1.3–2.0 | −0.2 to +0.7 |

The fundamental is fitted as e/(π f r) plus a constant over the nine radii,
leaving 26 and 29 ns rms.

- **`S10.eccentricity_captured` holds as a range.** Side 1's 22.8 µm lies
  inside 17.6–69.5 µm and side 2's 15.4 µm 2.2 µm below it. The two sides
  are two clampings, as GGV1069's three were on one player.
- **The radius-independent part is larger than NTSC's.** Side 2's 5.2 µs
  p-p is twice the ±2.6 µs that NTSC's captures left. A fixed-rate term
  at the rotation rate is a spindle or servo term, not eccentricity.
- **The 2nd harmonic rises with radius** to 1.47 µs p-p on side 2, twice
  the NTSC range's top (G9).
- **The wander is low**, 24–39 ns rms, at the bottom of the NTSC range.

#### Calibrated rows on PAL

| Row | On PAL |
|---|---|
| `S11.player_readout_fit` | **Fails as values, holds as a form.** No NTSC player's values fit GGV1011's player (0.68–1.18 dB rms against 0.23–0.28 dB). Refitted, the form leaves 0.35–0.39 dB held out (`S11.player_readout_fit (PAL)`) |
| `S12.vlp830_fit` | **Fails as a description of this player**: it leaves the model's 1.16 dB. Its fit to BBC Fig. 8 is not tested by this |
| `S10.eccentricity_captured` | **Holds**: 15.4 and 22.8 µm, one 2.2 µm below the NTSC range |


### Dropouts on GGV1011 (HLD open-points plan Task 1.1)

`scripts/dropout_survey.py`, as on NTSC ([NTSC metrics](ntsc-round-trip-metrics.md#dropouts-on-real-discs-hld-open-points-plan-task-11)),
with PAL's carrier band (3.5–10.5 MHz) and line timing. Neither side of
GGV1011 shows an event in 93 revolutions at 55, 75 and 95 mm, so the PAL
captures give no dropout statistics. A full PAL loss shorter than
0.10 µs is not detected.

| Capture | Format | Radii (mm) | Revolutions | Quiet | Events per frame | Spots per cm² | Scratches | Defocused per cm² | Longest (µs) | §12.2.1 100 µs |
|---|---|---|---|---|---|---|---|---|---|---|
| GGV1011 side 1 (PAL test disc), player not recorded | CAV | 55 / 75 / 95 | 93 | 99% | 0 | 0 | 0 | 0 | 0.0 | met |
| GGV1011 side 2 (PAL test disc), player not recorded | CAV | 55 / 75 / 95 | 93 | 99% | 0 | 0 | 0 | 0 | 0.0 | met |

| Capture | Spot along (µm) median / p90 / max | Spot across (µm) median / max | Depth δ p10 / median | Edge (µs) median / p90 | Defocused along (µm) / from layer (mm), medians | Split k p25 / median / p75 (n) | Best law (n) |
|---|---|---|---|---|---|---|---|
| GGV1011 side 1 (PAL test disc), player not recorded | — / — / — | — / — | — / — | — / — | — / — | — / — / — (0) | too few spots |
| GGV1011 side 2 (PAL test disc), player not recorded | — / — / — | — / — | — / — | — / — | — / — | — / — / — (0) | too few spots |

### Baselines at videosynth `a7c0467`

**Tools.** ld-creator `1586d23` with the working tree (the binary is
`c9833d7`'s); videosynth `a7c0467` (flake pin
`a7c04671c766a1a812f470077b6c25d0ce0c6fee`), which has the fix for
[videosynth#39](https://github.com/decode-orc/videosynth/issues/39); ld-decode `8.0.0pre1+git.d6055b3`; decode-orc flake pin
`2004e5c41b2d64a78254b02a5c0bd934c7133ea0`. Regenerated by
`scripts/round_trip.py --standard pal` (`build/round_trip_pal/results.md`).
The other sections of these results were run at `657aff5`.

**The truth** changes only where videosynth's fix does: field 1's line 6
starts with a normal sync, and the 2T pulse on lines 19 and 332 is
Figure 7b's (199.9 and 199.8 ns, K 0.014 % and 0.009 %). Every Figure 7–10
element is in tolerance except D1's step inequality (0.85 %) and D2's
differential phase (0.30°), which are exact levels quantised to 10 bits and
lie inside the comparator's floor ("Comparator check" above). The 4-frame
sequence still shifts at frames 50 and 63. Its SHA-256 is
`c1d9db9341190faa1bf31327f29f27c9106570ce5b309be141171b15cc8a9fa4`, and the
RF's:

| Baseline | RF SHA-256 |
|----------|------------|
| Carrier diagnostic | `3b0a6589653c8bef2d4fca111c9f154ea6b894396453ce318ec5328ae1b85c19` |
| Ideal disc, CAV, 55 mm | `4624f51db79a1fc5372b5c5b2a276ca897d3b70e44c71920d32b1a215e272ce6` |
| Ideal disc, CAV, 144.83–145 mm | `e32f1ca2b5062b65f9874857aed47d2e6394b9aaeb4e6d3a5d3bf8c7e56f9d12` |
| Ideal disc, CLV, 8.4 m/s from 55 mm | `838df8bf18ced0e102d29023a726262171364789c1f4cbcc594333bd3a81e123` |

The comparator checks pass as before, and ld-decode writes 95 of the 100
frames on every baseline with both decodes, all paired.

**Verdicts.** Four change, all from refuted to confirmed, all on the 2T
pulse:

| Decode | Row | At `657aff5` | At `a7c0467` |
|--------|-----|--------------|--------------|
| Defaults, carrier diagnostic | F2k | −0.29 %, refuted | +0.11 %, confirmed |
| Defaults, CAV 55 mm | F2k | +1.05 %, refuted | +0.07 %, confirmed |
| Servos off, CAV 55 mm | F2k | +0.84 %, refuted | +0.04 %, confirmed |
| Servos off, carrier diagnostic | F2d | +5.92 ns, refuted | +2.89 ns, confirmed |

The 2T rows on every decode:

| Decode | F2k (%) | F2d (ns) |
|--------|---------|----------|
| Defaults: carrier, CAV 55 mm, CAV 145 mm, CLV | +0.11, +0.07, +0.58, +0.40 | −0.06, −9.62, −0.73, −11.15 |
| Servos off: carrier, CAV 55 mm, CAV 145 mm, CLV | +0.38, +0.04, +1.28, +0.99 | +2.89, −9.02, +7.83, −16.72 |
| Reference decoder: carrier, CAV 55 mm, CAV 145 mm (DdD), CLV | +0.00, +3.31, +1.09, +4.14 | +0.11, +33.94, +6.87, +41.87 |

On the carrier diagnostic the reference decoder now reads the 2T pulse
exactly (F2k +0.001 %, F2d +0.1 ns, against −0.12 % and +1.1 ns), so most
of what it read before was the narrow pulse, not the decoder's band.
ld-decode's F2d at 55 mm and on CLV (−9.6 and −11.2 ns) is about what it
was (−12.2 and −10.7 ns), so that part of PAL-U4 does not come from the
truth.

**Every other row** moves by no more than 0.3 % in the chroma and pulse
rows (C1b 0.6 %), 0.02 dB in F1 and 0.09 mV in the levels, and no other
verdict changes, with one exception.

**The 145 mm disc with ld-decode's defaults.** Its chroma moves although
the RF differs only on line 6 and the test lines:

| Row | At `657aff5` | At `a7c0467` | Servos off, at `a7c0467` |
|-----|--------------|--------------|--------------------------|
| C1 (%) | −2.48 | −1.92 | −22.12 (−22.14) |
| C1b (%) | +1.09 | +4.56 | +1.39 (+1.13) |
| C3a (%) | 1.63 | 7.16 | 1.25 (1.31) |
| C3p (°) | 1.25 | 1.80 | 1.15 (1.25) |
| B1 (%) | −3.77 | −6.17 | −23.17 (−23.17) |
| PB1 (%) | −4.18 | −7.94 | −17.33 (−17.29) |

With its servos off ld-decode reads this RF as before (in brackets, at
`657aff5`). Its defaults' servos take their settings from the test lines,
so they set the chroma differently now that the 2T pulse has Figure 7b's
shape. The verdicts stay as they were; the finding is PAL-U3's.

**Not rerun.** The bisection runs, including the reference decoder through
the `ideal` capture at 145 mm, and every other run above.

### The fitted reference demodulator (HLD open-points plan Task 5.7)

**What is new.** The reference decoder fits the FM's phase and amplitude
to the RF band, with the FM image and, from a disc, the pit train's 3rd
and 5th harmonics in the prediction it fits (NTSC metrics, "The fitted
reference demodulator"). On PAL both terms are large: at G1 100 % the
image's second lower sideband lies near −1.4 MHz, and the 3rd harmonic's
lower sidebands at 13–15 MHz. On synthetic FM the old decode read G1 100 %
0.91 % low with ±0.3 % over the carrier's phase, and the fit reads it
within 0.007 %.

**Tools.** ld-creator `cb3cfed` with the working tree; the RFs and truths
of "Baselines at videosynth `a7c0467`" and of the bisection's `ideal`
capture at 145 mm, unchanged; only the reference decode is new.

**What moves** (the reference decoder's mean, before → fitted; "c"
confirmed, "r" refuted):

| # | Carrier | CAV 55 mm (DdD) | CAV 145 mm (DdD) | CLV (DdD) | CAV 145 mm, `ideal` |
|---|---|---|---|---|---|
| C1 (%) | −0.28 → +0.06 | −48.69 → +2.02 (r) | −11.98 → −11.16 (r) | −48.69 → +2.02 (r) | −0.33 → +0.15 |
| C3a (%) | — | +4.46 → +8.87 (r) | +5.67 → +5.56 (r) | +4.46 → +8.90 (r) | +0.64 → +0.52 (r) |
| C3p (°) | — | — | +2.32 → +2.16 (r) | — | +0.41 → +0.11 (r) |
| C3m (%) | −0.10 → +0.06 | −48.79 → +2.16, r → **c** | −11.57 → −11.09 (r) | −48.79 → +2.17, r → **c** | −0.14 → +0.27 |
| C4 20 % (%) | — | −49.20 → +1.60, r → **c** | — | −49.12 → +1.72, r → **c** | −0.04 → +0.35 |
| C4 60 % (%) | −0.24 → +0.09 | −48.63 → +2.09 (r) | −11.87 → −11.11 (r) | −48.67 → +2.05 (r) | −0.64 → +0.18, r → **c** |
| C4 100 % (%) | −0.87 → +0.06 | −48.17 → +1.93 (r) | −12.14 → −9.83 (r) | −48.15 → +1.93 (r) | −1.00 → +0.45 (r) |
| B1 (%) | −0.14 → +0.01 | −46.80 → +6.62 | −8.37 → −8.06 | −46.45 → +6.73 | −0.16 → +0.08 |
| C1b (%) | −0.12 → +0.05 | −2.80 → −4.14 | −3.83 → −3.38 | −4.24 → −4.40 | −0.58 → +0.05 |
| F1 4.2 (dB) | — | −5.92 → +0.04, r → **c** | −1.12 → −0.81 (r) | −5.95 → +0.04, r → **c** | — |
| F1 4.8 (dB) | — | −5.58 → +0.39 (r) | — | −5.58 → +0.39 (r) | — |
| F2k (%) | — | +3.31 → +0.86 (r) | — | +4.14 → +0.80 (r) | — |
| F2d (ns) | — | +33.94 → +5.01 (r) | +6.87 → +6.23 (r) | +41.87 → +5.07 (r) | −48.81 → −49.63 (r) |
| F3g (%) | −0.76 → +0.05 | −48.23 → +1.97 (r) | −11.87 → −9.64 (r) | −48.26 → +1.98 (r) | −0.99 → −0.04 |
| F3d (ns) | −0.60 → −0.71 | −7.27 → −7.73 | −9.45 → −15.11 | −7.13 → −7.63 | −0.61 → −0.73 |

"—": moved by less than 0.1. Every verdict not marked is unchanged. The
levels, L4i and the codes move by less than 0.1 except L1 at 55 mm
(+0.30 → −0.23 mV) and L5 on CLV (+0.08 → +0.21 mV); F1h at 5.8 MHz
moves from −4.99 to +1.00 dB at 55 mm and on CLV, and C2e by up to
0.73°. The player profile's runs
(`build/round_trip_pal_profiles`) decode the same RFs and read the same.

- **The carrier diagnostic** reads every chroma row within 0.1 % (C4
  100 % −0.87 → +0.06 %): the old decode's loss there was the FM image.
- **At 55 mm and on CLV** the optics cut the upper chroma sideband off
  (10.9 and 10.6 MHz), so the RF carries one sideband (open item 5). The
  fit restores the chroma from the carrier and the lower sideband, which
  determine the FM's phase: C1 +2.0 %, against −48.7 % for the old decode
  of one sideband of two, and F1 at 4.2 MHz +0.04 dB. The restoration
  depends on the chroma's level: C3a, the staircase's DG, rises from 4.4
  to 8.9 %, and C4 reads +1.6 % at 20 % and +1.9 % at 100 %. The 2T
  pulse's F2d falls from +34 and +42 ns to +5.0 ns.
- **Through the `ideal` capture at 145 mm** the old decode's C4 scatter
  (±1.7 % frame to frame at 60 %) and C4 100 % −1.00 % were its reading
  of the pit train's 3rd harmonic: with the harmonics in the fit, C4 60 %
  is confirmed (+0.18 %) and C4 100 % reads +0.45 %. C3a (0.52 %) and C3p
  (0.11°) stay refuted against thresholds (0.5 %, 0.2°) inside the
  comparator's floor (0.52 %, 0.24°). The square-wave carrier run is not
  repeated.
- **Through the DdD at 145 mm** the chroma stays about 11 % low (C1
  −11.16 %), the DdD capture's loss on the upper sideband.
- **L2, PB1 and T1 through the DdD.** The pilot burst in the sync tip,
  which L2 and PB1 fit, reads PB1 −159 to −172 % on the three DdD disc
  runs (−128 to −171 % before), and L2 +290 to +295 mV; T1, which takes
  the sync tip from L2, moves to −95 and −74 ns at 55 mm and on CLV (−27
  and −2 ns before). On the carrier diagnostic and through the `ideal`
  capture PB1 is −0.7 and −1.8 % and T1 +1.0 and +0.3 ns. All are
  reported.

### The capture filter's inverse (HLD open-points plan Task 5.2)

**What is new.** For an RF captured through the Domesday Duplicator the
reference's inverse readout divides by the DdD's anti-alias filter and
amplifier as well as by the readout's H, over the fit band (to 14 MHz;
held at its value there above), with the floor on H at 0.02 (NTSC
metrics, "The capture filter's inverse"). The carrier diagnostic and the
`ideal` capture have no capture filter and are not decoded again.

**Tools.** ld-creator `80c37d2` with the working tree; the RFs and truths
of "Baselines at videosynth `a7c0467`", unchanged; only the reference
decode is new.

**What moves** (the reference decoder's mean, fitted → with the capture
filter's inverse; "c" confirmed, "r" refuted):

| # | CAV 55 mm | CAV 145 mm | CLV |
|---|---|---|---|
| L1 (mV) | −0.23 → +0.04 (c) | — | — |
| L2 (mV) | +295.17 → +5.67 | +291.40 → +2.15 | +290.01 → +5.77 |
| PB1 (%) | −167.13 → −3.99 | −172.28 → −1.81 | −158.84 → −4.09 |
| L3 (mV) | +0.16 → −0.03 (c) | +0.14 → −0.03 (c) | +0.17 → −0.02 (c) |
| L5 (mV) | +0.17 → −0.01 (c) | +0.18 → −0.03 (c) | +0.21 → −0.01 (c) |
| C1 (%) | +2.02 → +0.06, r → **c** | −11.16 → +0.23, r → **c** | +2.02 → +0.06, r → **c** |
| C1b (%) | −4.14 → +0.14 | −3.38 → +0.12 | −4.40 → +0.11 |
| C2 (°) | −1.81 → −0.16 (c) | −1.24 → −0.19 (c) | −1.79 → −0.16 (c) |
| C2e (°) | −1.49 → −0.15 | −1.91 → −0.13 | −1.48 → −0.13 |
| C3a (%) | +8.87 → +0.28 (r) | +5.56 → +0.57 (r) | +8.90 → +0.24, r → **c** |
| C3p (°) | +3.43 → +0.15 (r) | +2.16 → +0.44 (r) | +3.42 → +0.15 (r) |
| C3m (%) | +2.16 → +0.04 (c) | −11.09 → +0.13, r → **c** | +2.17 → +0.04 (c) |
| C4 20 % (%) | +1.60 → +0.09 (c) | −12.09 → +0.17, r → **c** | +1.72 → +0.07 (c) |
| C4 60 % (%) | +2.09 → +0.07, r → **c** | −11.11 → +0.28, r → **c** | +2.05 → +0.08, r → **c** |
| C4 100 % (%) | +1.93 → +0.04, r → **c** | −9.83 → +0.46 (r) | +1.93 → +0.05, r → **c** |
| C4n (%) | −0.32 → −0.01 | +0.18 → +0.03 | −0.22 → −0.02 |
| B1 (%) | +6.62 → −0.05 | −8.06 → +0.01 | +6.73 → −0.05 |
| F1 2.3 (dB) | −0.35 → −0.01, r → **c** | −0.36 → +0.00, r → **c** | −0.36 → −0.03, r → **c** |
| F1 4.2 (dB) | — | −0.81 → +0.01, r → **c** | — |
| F1 4.8 (dB) | +0.39 → +0.01, r → **c** | −0.96 → +0.00, r → **c** | +0.39 → +0.01, r → **c** |
| F1h 5.8 (dB) | +1.00 → +0.02 | −0.15 → +0.00 | +1.00 → +0.02 |
| F2k (%) | +0.86 → +0.02, r → **c** | +1.06 → +0.01, r → **c** | +0.80 → +0.04, r → **c** |
| F2d (ns) | +5.01 → +0.22, r → **c** | +6.23 → +0.15, r → **c** | +5.07 → +0.37, r → **c** |
| F3g (%) | +1.97 → +0.06, r → **c** | −9.64 → +0.17, r → **c** | +1.98 → +0.03, r → **c** |
| F3d (ns) | −7.73 → −0.65 (c) | −15.11 → −1.19 (c) | −7.63 → −0.44 (c) |
| T1 (ns) | −95.11 → −2.68 | −78.06 → +0.39 | −73.63 → −2.57 |
| T2 (ns) | −71.52 → −2.94 | −87.24 → −2.98 | −71.58 → −2.94 |
| N1 (dB) | +45.12 → +56.26 | — | +46.40 → +57.13 |

"—": moved by less than 0.1. Every verdict not marked is unchanged; the
codes do not move. The player profile's runs
(`build/round_trip_pal_profiles`) decode the same RFs and read the same.

- **The chroma is confirmed on every DdD run:** C1 within 0.23 %, C4
  within 0.3 % but 100 % at 145 mm, F1 within 0.03 dB, the 2T pulse and
  F3g. At 55 mm and on CLV the fit's +2.0 % and DG 8.9 % were the
  capture filter's weighting of the one sideband the optics pass (open
  item 5), not the restoration's: the chroma level is fixed by the
  carrier and the lower sideband to within 0.1 %.
- **Still refuted:** C3a and C3p against thresholds (0.5 %, 0.2°) inside
  the comparator's floor (0.52 %, 0.24°), and C4 100 % at 145 mm (+0.46 %,
  12 of 50 frames outside ±1 %), where the `ideal` capture reads +0.45 %
  ("The fitted reference demodulator").
- **L2, PB1 and T1** were the capture filter's: the pilot burst in the
  sync tip reads PB1 −1.8 to −4.1 % (−159 to −172 % before), L2 +2 to
  +6 mV, and T1 −2.7 to +0.4 ns. All are reported.
- **N1** rises by 11 dB at 55 mm and on CLV, to 56–57 dB, against 61 dB
  at 145 mm.

### Dropouts (HLD open-points plan Task 3.2)

The runs of [Dropouts](#dropouts), against the predictions written before
them, scored as on NTSC ([NTSC metrics](ntsc-round-trip-metrics.md#dropouts-hld-open-points-plan-task-32)).
The commands are in `scripts/README.md` ("Dropouts"); the full tables are in
`build/round_trip_pal/results.md`. The capture's level is measured without
the defects, as on NTSC. ld-decode writes 95 frames of each video run and
296 of each audio run, all paired.

**The video runs.** Each against the ideal disc at the same radius. The
columns are NTSC's. *DO4* is in mV, against ±7 mV. The reference's decode
marks no dropouts on any baseline.

| Run | Truth | Hits | Misses | FA | Ends | DO2 | DO4 | A/B |
|---|---|---|---|---|---|---|---|---|
| The pair (10 per cm²) | 0.07 | 7 | 0 | 0 | 10 of 14 | — | 0.000 / 1.58 / 0 | confirmed |
| `depth_0p5` | 0.91 | 79 | 7 | 0 | 152 of 158 | — | 0.000 / 1.79 / 0 | confirmed |
| `depth_0p75` | 0.91 | 86 | 0 | 0 | 110 of 172 | — | 0.000 / 1.73 / 0 | confirmed |
| `depth_0p9` | 0.91 | 86 | 0 | 0 | 111 of 172 | — | 0.000 / 1.70 / 0 | confirmed |
| `depth_1` | 0.91 | 86 | 0 | 0 | 112 of 172 | **confirmed** | 0.000 / 1.69 / 0 | confirmed |
| `modulation` | 0.91 | 86 | 0 | 0 | 111 of 172 | **confirmed** | 0.000 / 1.76 / 0 | confirmed |
| `size_20` | 1.87 | 178 | 0 | 0 | 183 of 356 | — | 0.000 / 1.72 / 0 | confirmed |
| `size_200` | 3.18 | 302 | 0 | 0.09 | 343 of 604 | — | 0.040 / 3.55 / 0 | no frames |
| `size_800` | 1.91 | 181 | 0 | 0.03 | 182 of 362 | — | 0.040 / 2.01 / 0 | no frames |
| `beyond_bound` | 4.00 | 220 | 160 | 0 | 257 of 440 | — | 0.056 / 2.15 / 0 | no frames |
| `density_1p3` | 0 | — | — | 0 | — | — | 0.000 / 0.00 / 0 | confirmed |
| `density_70` | 0.53 | 50 | 0 | 0 | 66 of 100 | — | 0.000 / 1.75 / 0 | confirmed |
| `density_1400` | 15.1 | 1 426 | 9 | 0 | 1 953 of 2 852 | — | 0.056 / 2.09 / 0 | no frames |
| `density_4600` | 51.4 | 4 834 | 50 | 0 | 6 734 of 9 668 | — | 0.163 / 2.58 / 0 | no frames |
| `scratches_across` | 12.4 | 1 176 | 0 | 0 | 1 203 of 2 352 | — | 0.056 / 2.00 / 0 | no frames |
| `scratches_along` | 2.16 | 205 | 0 | 0.02 | 259 of 410 | — | 0.079 / 1.93 / 0 | no frames |
| `145mm` | 2.86 | 244 | 28 | 0 | 296 of 488 | — | 0.000 / 0.92 / 0 | confirmed |
| `clv` | 0.89 | 85 | 0 | 0 | 110 of 170 | — | 0.000 / 1.84 / 0 | confirmed |

With ld-decode's servos off the figures are the same within a few ends,
except at 145 mm (239 hits, 33 misses).

**The analogue audio and EFM discs.** Each against the same disc without
defects. DO5 is as on NTSC: the worst residual peak at a defect over the
floor, per channel, and the number of clicks (20 dB or more). The
reference's decode, measured at the same times, is in brackets.

| Run | Truth | Hits / misses | DO4 | Video A/B | DO5 (I, II) | Clicks (I, II) |
|---|---|---|---|---|---|---|
| Analogue, median, 10 per cm² | 0.11 | 34 / 0 | confirmed | confirmed | +21.3, +16.3 dB (+3.7, +8.5) | 1, 0 (0, 0) |
| Analogue, Dragon's Lair, 160 per cm² | 1.74 | 510 / 6 | confirmed | confirmed | +23.0, +24.4 dB (+18.9, —) | 23, 13 (0, 0) |
| Analogue, MACH3 rot, 3 800 per cm² | 43.0 | 12 587 / 154 | **refuted** (38 lines) | no frames | no floor | — |
| Analogue, Bambi, CLV | 0.28 | 52 / 30 | confirmed | confirmed | +23.5, +22.8 dB (+20.2, +18.4) | 3, 3 (1, 0) |

| Run | Truth | Hits / misses | DO4 | Video A/B | Added blocks (bound) | BLER | EF3 | EF5 (sections failed) |
|---|---|---|---|---|---|---|---|---|
| EFM, median, 10 per cm² | 0.11 | 34 / 0 | confirmed | confirmed | 28 (78) | 6.2 × 10⁻⁴ | confirmed | **refuted** (9) |
| EFM, Dragon's Lair, 160 per cm² | 1.74 | 510 / 6 | confirmed | confirmed | 442 (1 174) | 5.3 × 10⁻³ | confirmed | **refuted** (11) |
| EFM, MACH3 rot, 3 800 per cm² | 43.0 | 12 588 / 153 | confirmed | no frames | 11 013 (28 258) | 0.13 | **refuted** | **refuted** (160) |
| EFM, Bambi, CLV | 0.28 | 21 / 61 | confirmed | confirmed | 121 (196) | 1.7 × 10⁻³ | confirmed | **refuted** (12) |

The references' BLER is 3.0 × 10⁻⁴, and no subcode section of theirs
fails its CRC. On the analogue discs the defects raise the noise on
silence (AU3): at 160 per cm² from −57.1 to −42.7 dB on channel I and from
−59.8 to −45.9 dB on channel II, with AU1 and AU2 confirmed. On the rot
disc AU2 is refuted (+13.9 and +17.7 dB at worst) and the noise rises to
−30.2 and −32.1 dB.

**The predictions.** NTSC's, then PAL's two:

1. **Confirmed.** Every one of the 86 full losses is hit on `depth_1` and
   `modulation`.
2. **Partly refuted.**
   - Unlike NTSC, PAL detects most spots of depth 0.5: 79 of 86, against
     37 of 95.
   - The middle of a long spot is not marked: on `size_800` ends are late
     by a median 11.5 µs, the 12 µs cap (D3).
   - At 145 mm, 28 of 272 spots are missed (NTSC 127 of 279).
3. **Refuted for large defocused defects.** On `beyond_bound`, 160 of the
   380 are missed. Every miss is a defocused defect of depth 0.80–0.89;
   the 220 hits are marked from about their start (median 4.3 µs late,
   within the defocused edge's 13.8 µs) and end a median 38 µs early.
   On Bambi's 30–120 µm defocused defects, 30 of 82 are missed on the
   analogue disc and 61 of 82 on the EFM disc, with the same defects.
4. **Partly refuted.**
   - Starts are early by a median 0.39–0.45 µs on every run but
     `depth_0p5` (0.06 µs).
   - The worst start is beyond the tolerance at `depth_0p5` (1.35 µs late,
     against 0.74), at 1 400 and 4 600 per cm² (4.7 and 5.7 µs early,
     against 0.99 and 1.05), and by one or two samples on `depth_1`,
     `modulation` and `145mm`.
   - Ends are late, by a median 0.7–2.1 µs on spots under 2 µs, 2.2–3.7 µs
     at 2–10 µs, and 11.5 µs on `size_800`.
5. **Confirmed on every video run,** with 1 400 and 4 600 per cm²
   (worst 2.1 and 2.6 mV), where NTSC is refuted (D1), and on the EFM rot
   disc (5.2 mV). **Refuted on the analogue rot disc:** 38 lines of frames
   268–269, most of one field, change by 16–18 mV rms with no change of
   mean. The change is a component at 6.4 MHz, above the video band, and
   the EFM rot disc, with the same defects, does not show it. Not
   attributed.
6. **Refuted at `size_200`, `size_800` and `scratches_along`:** 9, 3 and
   2 false alarms, the reference's decode none.
7. **Confirmed.** The A/B over untouched frames holds on every run that has
   such frames. A dropout touches every frame of `size_200`, `size_800`,
   `beyond_bound`, `density_1400`, `density_4600`, both scratch runs and
   the rot discs.
8. **Partly confirmed,** unlike NTSC. At 160 per cm² there are 23 and 13
   clicks, at up to +24.4 dB, where the reference's decode has none; the
   median disc has one (+21.3 dB on channel I) and Bambi three a channel.
   The noise on silence rises by about 14 dB at 160 per cm².
9. **Mostly confirmed.**
   - The added blocks are within DO6's bound on every disc. Each defect
     adds 0.72–0.78 blocks on CAV and 1.2 on Bambi.
   - BLER is 6.2 × 10⁻⁴ at the median density, 5.3 × 10⁻³ at 160 per cm²
     and 0.13 at 3 800 per cm², beyond §13.1.6, with EF3 refuted there.
   - EF3 holds at 160 per cm², unlike NTSC.
   - EF5 is refuted on every EFM disc, from the median up (NTSC from
     Bambi up): 9–12 sections fail their CRC, 160 on the rot disc.
10. **Reported,** as on NTSC: each dropout adds under one block, so the
    model's BLER is about 3 × 10⁻³ per dropout a frame on CAV (294 blocks
    a frame) and 5 × 10⁻³ on Bambi's defocused defects.

- **False alarms at 145 mm: refuted.** The reference's decode at 145 mm
  marks none, and `sweep_dropouts_145mm` none. The 9 a frame were on the
  EFM audio disc at 145 mm; the video disc at the same radius has none.
- **P3 on PAL: as predicted.** With no PAL capture with EFM catalogued
  (PAL-G1), the model's 3 × 10⁻³ per dropout a frame has no real disc to
  compare against.

The discrepancies are in [ld-decode findings](ld-decode-findings.md#dropouts).

### The time-base spectrum (HLD open-points plan Task 4.1)

`timebase_spectrum.py --standard pal` with each harmonic's phase from
frame line 1 (a fixed angle of the disc on CAV) and the residual's
spectral density. The method and the NTSC players are in the
[NTSC metrics](ntsc-round-trip-metrics.md#the-time-base-spectrum-hld-open-points-plan-task-41).

| Side | e | Fixed-rate part (µs p-p, δ) | Fit residual: e alone → e and fixed-rate (µs) | 2nd harmonic, 55.5 → 94.2 mm (µs p-p) | 2nd: φ₂ − 2φ₁ | 2nd: fit residual, constant → linear in r (µs) | 3rd–10th (µs p-p) | 0.5–30 Hz (ns rms) | α |
|---|---|---|---|---|---|---|---|---|---|
| 1 | 22.9 µm at 22° | 2.63 at 15° (2.1 × 10⁻⁴) | 0.46 → 0.070 | 0.50 → 0.88 | −16° → −36° | 0.159 → 0.021 | ≤ 0.39 | 28–39 | 1.3 |
| 2 | 19.4 µm at −19° | 5.62 at 41° (4.4 × 10⁻⁴) | 0.97 → 0.036 | 0.93 → 1.47 | 54° → 48° | 0.190 → 0.021 | ≤ 0.29 | 24–38 | 1.0 |

The period offset is −2.3 to +0.7 ppm and the drift ≤ 1.4 ppm/s.

- **The fixed-rate part is the speed error of R9.** δ = 2.1 and
  4.4 × 10⁻⁴ lies in the NTSC range of 0.25–5.9 × 10⁻⁴ (LD-V4300D unit 1:
  3.6–4.0 × 10⁻⁴).
- **PAL-R5: the 2nd harmonic's rise is not PAL's.** It rises with radius
  on CAV in four of GGV1069's five NTSC captures as well (two of its three
  players), linear in r to 0.017–0.030 µs. GGV1011's rise, 0.0124 and 0.0149 µs per mm, is above
  NTSC's 0.004–0.009 µs per mm.
- **No geometric cause explains it.**
  - An elliptic track (a uniform strain ε of the disc) gives a 2nd
    harmonic of r·ε/(2v) p-p, which on CAV does not depend on radius.
  - A saddle warp read through the 1.2 mm substrate shifts the spot by
    about 0.4 mm × the tangential slope. The slope grows as r, so on CAV
    this too does not depend on radius. It would need a 0.7 mm saddle at
    96 mm, near §4.16's 100 m/s² at 2·f_rot.
  - A strain or warp growing faster than r would fit, but no source gives
    one.

  PAL-R5 stays open. Its next candidate is a disc whose warp or strain is
  measured, or GGV1011 on a second player. D6a's per-order radius slope
  expresses the rise either way.

### Player profile (HLD open-points plan Task 4.4)

GGV1011's player, with the method and criteria of the
[NTSC metrics](ntsc-round-trip-metrics.md#player-profiles-hld-open-points-plan-task-44).
The profile is fitted on side 1 (nine radii) and held out on side 2 (nine
radii). Side 2 is another surface, so its harmonic phases from frame line 1
are not comparable with side 1's. δ and the 2nd harmonic are compared by
magnitude.

**Expectation (written before the check).**
- δ fails: side 1's fixed-rate part is 2.63 µs p-p, side 2's 5.62 µs
  (×2.1).
- The 2nd harmonic's magnitude fails: side 1 has 0.50–0.88 µs, side 2
  0.93–1.47 µs.
- The wander, orders 3–5 and the offset pass.

**Profile** (keys at 25 rev/s, phases from side 1's frame line 1; e = 22.9 µm):
- order 1: 2.63 µs p-p at −75° (δ = 2.07 × 10⁻⁴);
- order 2: 0.435 µs p-p + 0.0108 µs per mm at −83°. The fixed-phase form
  leaves 0.083 µs rms on side 1, against 0.021 µs for the complex fit;
- orders 3–6: 0.274, 0.084, 0.072 and 0.020 µs p-p;
- wander 35 ns rms with α = 1.25, and offset −1.0 ppm.

**Result on side 2.**

| δ | 2nd harmonic (magnitude, µs rms) | Orders 3–10 | Wander (ns) | α | Offset (ppm) |
|---|----------------------------------|-------------|-------------|---|--------------|
| +113 % ✗ | 0.560 ✗ | ×0.88 ✓ | 33 (×0.93) ✓ | 0.95 ✓ | +0.4 ✓ |

As expected. The wander, orders 3–10, α and the offset hold from one side
to the other; δ and the 2nd harmonic do not. On one player and disc the
NTSC captures show the same pattern (GGV1069's clampings in the
[NTSC metrics](ntsc-round-trip-metrics.md#player-profiles-hld-open-points-plan-task-44)):
these two belong to the disc or its clamping as much as to the player. The
profile is `declared`.

### Round trip with the profile (HLD open-points plan Task 4.5)

GGV1011's profile, with the eccentricity at 0, is run at 55 mm, at 145 mm
and on CLV (8.4 m/s, order 1 in its CLV form). It is also run with
GGV1011's 22.9 µm eccentricity at 55 mm, inside §4.19.1, so no
`allow_out_of_tolerance` is needed. Phase 3's `density_70` is rerun with
the profile (`sweep_time_base_profile_dropouts`), judged against the
profile run without defects (`ggv1011`). The method and the NTSC runs are in
the [NTSC metrics](ntsc-round-trip-metrics.md#round-trip-with-player-profiles-hld-open-points-plan-task-45).

**Prediction (written before the runs).** As the 25 Hz and 100 Hz
sinusoid sweeps (11.9 and 0.74 µs p-p), which refute nothing beside C3a and
C3p:
- **No row beside C3a and C3p is refuted, on either decode.**
- **The means barely move.** C1 changes by at most 0.25 %, F1 4.2 MHz by
  at most 0.02 dB, F3g by at most 0.2 % and F3d by at most 1 ns.
- **C3a and C3p stay in the comparator's floor.** Their largest
  single-frame changes are within the sweeps' (≤ 3.3 % and ≤ 1.1°).
- **Dropout detection matches `density_70`.** Hits, misses and false alarms
  are unchanged (50, 0, 0); ends within the tolerance change by at most 5
  of 100.

**Results** (`build/round_trip_pal_profiles`; commands in
`scripts/README.md`, "Time-base profiles"). Each run is decoded with
ld-decode's defaults and with its servos off (`_servos_off`). The columns
are as in the NTSC table; "C2" is the mean change in degrees. Run names drop
the `sweep_time_base_profile_` prefix.

| Run | Against | A/B verdict | Refuted (mean / largest frame change) | C1 % | F1 4.2 dB | F3g % | F3d ns | C2 ° | RF SHA-256 (first 16) |
|---|---|---|---|---|---|---|---|---|---|
| `ggv1011` | cav_inner | refuted | C3a +0.05 / +0.76; C3p -0.07 / -0.75 | +0.01 | -0.00 | -0.05 | -0.2 | +0.06 | `ce10221e065a983a` |
| `ggv1011_servos_off` | cav_inner_servos_off | refuted | C3a +0.01 / -0.78; C3p -0.03 / -0.68 | +0.01 | -0.00 | -0.05 | -0.2 | +0.06 | `ce10221e065a983a` |
| `ggv1011_145mm` | cav_outer | refuted | C3a -0.02 / -0.90; C3p -0.06 / -0.69 | -0.01 | +0.00 | +0.00 | +0.1 | +0.04 | `a9f9ef4a5114c304` |
| `ggv1011_145mm_servos_off` | cav_outer_servos_off | refuted | C3p -0.02 / -0.64 | -0.01 | -0.00 | -0.03 | +0.1 | -0.02 | `a9f9ef4a5114c304` |
| `ggv1011_clv` | clv | refuted | C3a +0.11 / +1.42; C3p -0.01 / -0.88 | -0.06 | -0.01 | -0.11 | -0.4 | -0.00 | `41decfb12cef938f` |
| `ggv1011_clv_servos_off` | clv_servos_off | refuted | C3a +0.07 / +1.61; C3p -0.02 / -0.87 | +0.00 | +0.00 | -0.04 | -0.6 | +0.01 | `41decfb12cef938f` |
| `ggv1011_eccentric` | cav_inner | refuted | C3a -0.44 / -1.14; C3p +0.02 / -0.86 | +0.07 | -0.01 | -0.10 | +0.4 | -0.05 | `1da94b0c00613aa5` |
| `ggv1011_eccentric_servos_off` | cav_inner_servos_off | refuted | C3a +0.07 / +0.90; C3p +0.04 / -0.67 | +0.07 | -0.01 | -0.12 | +0.5 | -0.04 | `1da94b0c00613aa5` |
| `dropouts` | ggv1011 | confirmed | — | +0.00 | +0.00 | -0.00 | +0.0 | -0.00 | `171ff6e46c865af1` |
| `dropouts_servos_off` | ggv1011_servos_off | confirmed | — | +0.00 | +0.00 | +0.00 | -0.0 | -0.00 | `171ff6e46c865af1` |

**Against the predictions.**
- **Confirmed: no A/B row beside C3a and C3p is refuted, on either
  decode.** Every VBI code is unchanged.
- **Confirmed: the means barely move.** C1 changes by at most 0.07 %, F1
  4.2 MHz by at most 0.01 dB, F3g by at most 0.12 % and F3d by at most
  0.6 ns, all on average.
- **Confirmed: C3a and C3p stay in the comparator's floor.** Their largest
  single-frame changes are 1.61 % and 0.88°, within the sweeps'.
- **Dropout detection: confirmed, but DO4 is refuted.**
  - Hits, misses and false alarms are 50, 0 and 0 on both decodes, as in
    `density_70`.
  - 63 of 100 ends are within the tolerance, against 66.
  - DO4, which the prediction did not cover, is refuted on both decodes.
    Five or six of 54 392 untouched lines differ from the ideal disc's
    decode by more than 7 mV (worst 7.15 mV, frame 56, line 512; median
    1.33 mV, where `density_70` gave 0.00 and worst 1.75 mV).
  - The profile run without dropouts (`ggv1011`), compared with the ideal
    disc in the same way on the same lines, gives the same worst at the
    same line, and 6 (defaults) and 5 (servos off) lines over the
    threshold. So the profile causes DO4's failure, not the dropouts, as
    on NTSC: ld-decode resamples each line at a slightly different phase.
  - Against the profile run instead of the ideal disc, the dropout run's
    worst untouched line is 1.70 mV (frame 61, line 450), with a median of
    0.00 mV and none over 7 mV. That is `density_70`'s worst line, within
    0.05 mV.
  - DO4 compares a run with its reference line by line. With a time-base
    error in the run only, it measures the time-base error's resampling as
    well as the dropouts. That is a limit of the control, not of the
    detection.
  - The run is therefore judged against `ggv1011`, for the A/B and DO4.
    Both decodes are confirmed: every A/B mean over the untouched frames
    is within 0.01 of zero, and DO4's worst is 1.71 mV (defaults) and
    1.70 mV (servos off), none over 7 mV.

### Playback events (playback-events plan Task 2.2)

`round_trip.py --standard pal --baselines cav_inner clv --playback` on the
ideal discs (`build/round_trip_playback_pal/results.md`), with the method
of the [NTSC metrics](ntsc-round-trip-metrics.md#playback-events) and the
predictions of [Playback events](#playback-events).

**Time.** A trial with the baselines and `still` took 26 min 53 s (peak
1.8 GB); its comparator check failed (below). All 24 runs, with the
baselines reused, took 1 h 20 min 22 s (peak 2.14 GB). Re-rendering the
seven runs of the lead-in and lead-out programmes and re-judging the
rest took 16 min 20 s (peak 1.72 GB).

| Run | J1 paired | J2 outside | J3 (lines) | Verdict |
|-----|-----------|------------|-----------|---------|
| `still` | 84 of 84 | C3a 4, C3p 25 fields | 0 | refuted |
| `step_forward` | 82 of 82 | C3a 20, C3p 24 | 0 | refuted |
| `step_back` | 82 of 82 | C3a 19, C3p 22 | 0 | refuted |
| `slow_half` | 82 of 82 | C3a 20, C3p 22 | 0 | refuted |
| `fast_3` | 62 of 62 | C3a 1, C3p 4 | 0 | refuted |
| `reverse_1` | 88 of 88 | C3a 21, C3p 21 | 0 | refuted |
| `random_start` | 60 of 60 | not judged (no splice) | — | confirmed |
| `picture_stop` | 56 of 56 | C3a 10, C3p 2 | 0 | refuted |
| `skip_forward` | 81 of 81 | C3p 9 | 0 | refuted |
| `skip_back` | 81 of 81 | C3a 17, C3p 22 | 0 | refuted |
| `sticking` | 72 of 72 | C3a 13, C3p 15 | 0 | refuted |
| `clv_skip_forward` | 83 of 83 | C3a 21, C3p 26 (+2.98 to +3.97°) | 194 | refuted |
| `clv_skip_back` | 81 of 81 | C3a 20, C3p 23 | 196 | refuted |
| `clv_sticking` | 72 of 72 | C3a 19, C3p 25 | 196 at each | refuted |
| `lead_in`, `lead_out` | 42 of 42 | not judged | — | confirmed |
| `clv_lead_in`, `clv_lead_out` | 38 of 38 | not judged | — | confirmed |
| `analogue_skips` | 88 of 88 | none | 0 | confirmed |
| `efm_audio_skips` | 88 of 88 | C3p 5 | 0 | refuted |

J4 is confirmed on every run, and no run invents a field. Outside
`clv_skip_forward`, C3a reaches +1.37 % and C3p +0.93°.

**J5** (`analogue_skips`): every segment's gain is −0.003 dB from AU1's.
The residual is −55.0 to −53.5 dB, flagged against −60 dB, as on the
forward read (PAL-A2).

**J6** (`efm_audio_skips`): all 6 segments are found. BLER is
1.70 × 10⁻⁴ over 11 753 blocks, its errors in the run-in and run-out.
decode-orc's PCM is identical in 32 835 samples, with 48 sections left
out. EF5 (reported) is refuted, as on NTSC.

**The predictions** (NTSC's 1–9 with the PAL differences):

1. J1 on CAV: **confirmed**. 2. On CLV: **confirmed**.
3. J2: **refuted** on every run with a splice but `analogue_skips`, by
   C3a and C3p (Noise, as NTSC's), and on `clv_skip_forward` by ld-decode's
   servo (below).
4. J3: **confirmed** on CAV, 0 lines after every commanded and unintended
   jump (NTSC's line 1 does not occur). On CLV, **refuted**: no line of
   the spliced field matches (below).
5. J4: **confirmed**.
6. The decoder's start (4 frames left out): **confirmed** on 15 runs. On
   `reverse_1`, `random_start`, `lead_in` and `lead_out` 4 reads are left
   out, and on `picture_stop` 6.
7. J5: gain **confirmed**; residual flagged as on the forward read.
8. J6: **confirmed**.
9. The reference demodulator: **refuted** on C3a and C3p, as on its own
   forward baselines.
- The 4-frame sequence: **confirmed**. Breaking it moves no chroma
  measurement beyond the scatter that `random_start`'s forward read also
  has.

**Triage.**

- **J2's C3a and C3p (Noise)**, as NTSC's: single fields scattered about
  0, by a few tenths beyond ±0.5 % and ±0.2°.
- **`clv_skip_forward` (Decoder characteristic).** ld-decode's own C3p
  against the truth falls from about 3.4° to about 0.5° at frame 53,
  before the splice, and stays there; its forward reference stays at
  3.4°. Its log shows its chroma DG servo making a second change, a phase
  term of −0.0352°/IRE (+3.5° at 100 IRE), which neither the reference
  nor `clv_skip_back` and `clv_sticking` make. J2 therefore compares two
  servo states, not the splice.
  [ld-decode findings](ld-decode-findings.md#p3-a-second-chroma-dg-servo-change).
- **CLV recovery (Decoder characteristic).** ld-decode carries the lines
  after a CLV jump on in sequence, with their luma within 3.6 mV of the
  reference's, but on the output's sampling grid the subcarrier is
  rotated by the line shift times PAL's 0.7516 cycles a line.
  [ld-decode findings](ld-decode-findings.md#p1-lines-after-a-jump-on-clv).
- **The reference demodulator on `slow_half` (Measurement, corrected).**
  The first decodes, by the demodulator's Python implementation, gave
  noise between the output's limits on frame 34 (reads 68 and 69), where
  the RF's level is as its neighbours' and ld-decode decodes those reads
  within J2. The C++ `reference-demod` decodes the frame like its
  neighbours, with or without its shorter PAL fit window, and matches
  the Python decodes byte for byte on frames 33 and 35. Every run's
  reference decode was redone with it: `slow_half` is now outside only
  on C3a (2 fields) and C3p (4), as the other runs are, and no other
  run's verdict or ld-decode result changed. Open item 18.

**Measurement fixes**, besides NTSC's:

- The lead-in and lead-out programmes had no test signals, so J2 on
  `picture_stop` measured blank lines (C3p +305°, F3d −16 µs) and the
  reference demodulator had nothing to measure on the lead runs. They
  carry the round trip's test lines now.
- J6's decode-orc comparison included the decode's last sections, which
  the de-interleaver fills from EFM frames after the decode's end (486
  samples differed); they are left out now, as the metrics say.
- The comparator's check failed on PAL until the parity used means of 4
  samples, and until J2's exactness allowed floating-point rounding
  (10⁻⁹) and left out the reported measurements (N1's reported SNR is
  capped at 120 dB).

### Signal loss and artefacts (signal-loss plan Task 3.2)

`round_trip.py --standard pal --signal-loss` on the ideal discs
(`build/round_trip_signal_loss_pal/results.md`), with the method of the
[NTSC metrics](ntsc-round-trip-metrics.md#signal-loss-and-artefacts) and
the predictions of [Signal loss and artefacts](#signal-loss-and-artefacts).

**Time.** A first run was stopped partway and restarted with `--reuse`,
which took 15 min 13 s and
stopped on a comparator error (below). Re-judging after the fixes took
8 min 32 s, which includes remaking one reference demodulator decode.

**Loss of tracking.**

| Run | J1 paired | In a disturbance | J2 outside | J3 (lines) | J7 (fields) | Verdict |
|-----|-----------|------------------|-----------|-----------|-------------|---------|
| `crossing_still` | 64 of 64 | 0 (20 disturbed reads) | C3a 2, C3p 23 fields (up to +3.64°) | 48 at the first crossing, 0 at the other 19 | 1, 0, 0, then 17 counting down to 1 | refuted |
| `crossing_scan` | 56 of 56 | 0 (2) | C3a 8, C3p 12 | 0, 0 | 1, 1 | refuted |
| `open_loop` | 74 of 74 | 8 (9) | C3a 9, C3p 17 | 0 | 0 | refuted |
| `clv_open_loop` | 75 of 75 | 7 (8) | C3a 17, C3p 20 | 312 | 1 | refuted |
| `start_up` | 120 of 120 | 0 (57) | C3a 48, C3p 60 fields (up to +3.97°) | the splice's field is not decoded | 8 | refuted |

No run invents a field, and J4 is confirmed on every run.

**J8** (`start_up`):

- The first read on the track is read 57 (frame 6 field 1), 8 fields
  before the first programme read, read 65 (frame 10 field 1).
- ld-decode's first field pairs with read 65. As on NTSC, its log shows
  "Unable to find any sync pulses, skipping one second" twice.
- `ld-find-start --PAL` reports a CAV run at file frame 52 (`--start
  52`), with its first decoded field at sample 83 180 576. That sample is
  in read 63 (frame 9 field 1), 1.08 fields before the first programme
  read.
- J7's 8 fields are the 8 lead-in reads that the decode leaves out.

**Rot** (A/B against the disc without it):

| Run | Outside the thresholds (largest change) | P1 mean / largest (mV) | Verdict |
|-----|------------------------------------------|------------------------|---------|
| `rot_55mm` | C3a +4.66 %, C3p −2.04°, C4 at all three levels, F1 2.3–4.8 MHz (up to −0.26 dB), F2k +0.52 %, F3g +2.68 %, F3d +24.6 ns | +2.69 / +5.09 | refuted |
| `rot_145mm` | L1 +8.1 mV, C1 +6.1 %, C2 +16.9°, C3a +33.9 %, C3p +15.9°, C3m, C4, F1 (up to +1.30 dB), F2k, F2d −26.9 ns, F3g +9.1 %, F3d +78 ns | +18.3 / +23.9 | refuted |
| `rot_145mm_patchy` | as `rot_145mm`, but C2, C3m, F2d and F3d within | +12.4 / +17.2 | refuted |

**R1.**

- No run marks rot: 0.000 % of the samples in the rot spans on the three
  rot runs, and 0.000 % of the rest on `rot_145mm_patchy`.
- On `rot_145mm_spots` the decode marks 0.002 % of the rot, at 1.84
  events per frame, against 1.79 without rot. An event counts when any
  of it lies beyond DO1's tolerance of a loss. These events are the ends
  of the marks on the spots' losses that reach past that tolerance (DO1:
  316 of 494 ends within it), as on the disc without rot.

**R2** (`rot_145mm_spots`). With rot and without it: 247 hits, 28 misses
and no false alarm.

**Artefacts.**

| Run | Outside the thresholds (largest change) | P1 mean / largest (mV) | Verdict |
|-----|------------------------------------------|------------------------|---------|
| `spurs_v4300d` (A1) | C3a +1.67 %, C3p −1.05°, F2k +0.33 %; means +0.01 %, −0.07° and +0.07 % | +3.36 / +6.28 | refuted |
| `spurs_v4300d_subtract` (A2) | P1 and N1 brought back by most of A1's change; C3a, C3p and F2k still outside on their worst fields | +0.39 / +1.07 | — |
| `cav_inner_v4300d_subtract` (A3) | none: every change 0.000 | 0.000 | confirmed |
| `cav_inner_echo_cancel` (A3) | L4 +17 mV, L5 −12 mV, L8 +18 mV, C1 +20 %, C2 +8.7°, C3a +74 %, C3p +33°, C4, F1 (up to +2.0 dB), F2k, F2d +19 ns, F3g −13 %, F3d −182 ns | +15.6 / +125 | refuted |

A2 in full: the option makes 20 of A1's 38 changes smaller. It makes
P1's mean smaller by 88 % (+3.36 to +0.39 mV) and N1's by 41 % (−18.8 to
−11.0 dB). ld-decode's log on `cav_inner_echo_cancel` reads "RF echo
detected - cancelling taps 20:-0.164": an echo of about −16 dB at 0.5 µs.

**The predictions** (NTSC's, with the PAL differences):

1. `crossing_still`:
   - J1 **confirmed**, with no field in a disturbance.
   - J3 **refuted** at the first crossing (48 lines) and confirmed at the
     other 19 (0 lines).
   - J7 **refuted**, for a reason below.
   - J2 refuted, as `still`'s was.
2. `crossing_scan`: J1 and J3 **confirmed**. J7 **refuted**, by 1 field at
   each crossing.
3. `open_loop` and `clv_open_loop`:
   - J1 **confirmed**. 8 of the 9 disturbed reads (7 of 8 on CLV) have a
     decoded field beside them.
   - J7 **confirmed** on CAV (0 fields) and refuted on CLV (1).
   - The CLV landing takes 312 lines, PAL's CLV recovery
     ([P1](ld-decode-findings.md#p1-lines-after-a-jump-on-clv)).
4. `start_up`: J1 and J8 **confirmed**, as on NTSC. J2 **refuted**
   (below).
5. Rot: **confirmed** in kind, with these differences:
   - At 55 mm the levels are within and C3a, C3p and F3d are refuted, as
     predicted. C2 stays within (+3.7° against ±5°). C4, F1, F2k and F3g
     are refuted too.
   - At 145 mm L1 and the chroma are refuted, as predicted, and so are
     F1 and F2.
6. R1: **confirmed**.
7. R2: **confirmed**: the same hits, misses and false alarms.
8. Spurs:
   - P1 **confirmed**: +3.4 mV mean and +6.3 mV largest, within 7 mV.
   - Every judged measurement within: **refuted**, by C3a, C3p and F2k
     on their worst fields.
9. A2: **confirmed** on the mean: P1 is +0.39 mV from the clean
   decode's. Its largest field, +1.07 mV, is just outside 1 mV.
10. A3: `--V4300D_coherent_subtract` **confirmed**, unchanged.
    `--rf_echo_cancel` **refuted**, as on NTSC.

**Triage.**

- **J2 and J7 on the playback runs (Decoder characteristic,
  [P3](ld-decode-findings.md#p3-a-second-chroma-dg-servo-change)).**
  - The logs show ld-decode's second chroma DG servo change, which sets
    a phase term of −0.0354°/IRE and rotates 100 IRE by +3.5°. It occurs
    on every playback decode of this run but one: `tracking_lead_forward`,
    the reference of `start_up`.
  - So `start_up`'s measured fields are about 3.4° (median) apart from
    the reference's, from frame 15 on. Every field 2 is outside C3p,
    with the first frames at 0.26–0.67°.
  - Where both decodes have the change but at different disc frames,
    the fields between the two changes differ by 3.5°. This is the
    likely cause of `crossing_still`'s J7 counting down from 17: from
    its fourth crossing on, no field is right until read 102. The
    fields were not checked one by one against the two changes.
  - The 1-field J7 counts and the remaining C3a and C3p fields are the
    Noise class, as on the
    [Playback events](#playback-events-playback-events-plan-task-22)
    runs: single fields, a few tenths beyond ±0.5 % and ±0.2°.
- **`crossing_still`'s 48 lines (Unattributed).** These are at the first
  crossing only. The other 19 take 0 lines, as on NTSC. Not examined
  further. [ld-decode findings](ld-decode-findings.md#s3-pals-first-crossing).
- **Rot, A/B.** This is rot's noise, as on NTSC. PAL's tighter chroma
  thresholds refute more measurements.
- **Spurs, A1 (Noise).** The C3a, C3p and F2k values are single fields,
  and their means are within their thresholds.
- **`--rf_echo_cancel` on model RF**: as on NTSC
  ([S1](ld-decode-findings.md#s1-echo-cancel-on-noiseless-rf)).

**Measurement fixes**, besides NTSC's: J7's test of whether a read is
right read V1 and V2, which PAL's tables do not have, and stopped with a
`KeyError`. It reads only the measurements a table has.

### Rerun with ld-decode `f17aa94`

**Tools.** ld-creator `3efc526` with the working tree; videosynth `5d5e5a6`;
ld-decode `8.0.0pre1+git.f17aa94` (flake pin
`f17aa94e22048a3b4b1cf75455ad7f3cac06f9ab`); decode-orc flake pin
`f3b9adde39f804d82db75382b6e479f27cd68a85`. The runs are
those of the [NTSC rerun](ntsc-round-trip-metrics.md#rerun-with-ld-decode-f17aa94)
(`build/rerun_ld_decode_f17aa94/rt_pal*.md`, `sw_pal_*.md`).

| Runs | RF against the last recorded run | Verdicts |
|------|----------------------------------|----------|
| Video baselines | the same | one change (456 rows): the reference demodulator's C3a at 55 mm, confirmed → refuted (largest +0.512 % against ±0.5 %, inside the comparator's 0.52 % floor) |
| CX | — | no change |
| Playback | the same on all 24 | no change (371 rows) |
| Signal loss | the same on all 18 | no change (1246 rows) |
| Audio and EFM | — | EF5, below |
| Audio and EFM impairments and tolerances | the same on 16 of 47, dropouts included | EF5, below: 11 EFM runs refuted → confirmed |
| Variants and sweeps | the same on 2 of 198 | 103 of 9869 rows change, nearly all a worst frame that crosses a threshold |

**EF5** moves by one section either way. The EFM-audio discs at 55 mm,
145 mm and on CLV are confirmed (893 of 893 sections, where one failed
before). The EFM data discs there are refuted (565 of 566, where none
failed). BLER is 3.0 × 10⁻⁴ to 3.4 × 10⁻⁴, and the PCM and the scored
sectors are identical. C1 does not cover the subcode symbol, so where the
few errors fall decides EF5.

**Variants and sweeps.** The recorded RF was made from an earlier
videosynth truth, so the rows are not a comparison of ld-decode versions.
Six of the discs were decoded again with `d6055b3` from RF with the same
SHA-256 (`build/rerun_ld_decode_f17aa94/old_p1.md`): the exposure and
corrector variants, corrector θ 0.49, 10 mrad of tangential tilt, and
0.8 µm pits at 1.4 µm pitch with and without crosstalk. Their means agree
within 0.01 % in C1 except on the corrector variant with ld-decode's
defaults (−1.12 against −0.92 %).

## Open items

1. **videosynth's SC/H**: resolved. The truth's +U phase at 0H of line 1
   is an exact multiple of 90° in every frame, so its SC/H is 0°, as T2
   assumes (Results, Truth conformance). Its line 20 and pilot departures
   (plan Task 1.6) are fixed from `657aff5` on.
2. **Window table**: resolved. `scripts/cvbs_compare_pal.py` holds the µs
   position of every window, each cited to its figure and to the pinned
   videosynth's signal (plan Task 7.2).
3. **L4i**: resolved. Figure 7d's "step inequality < 0.5 %" does not say
   relative to what. It is read as the spread of the step heights relative
   to the mean step, (largest − smallest) / mean, the conventional
   luminance non-linearity measure; relative to the largest step it is the
   same to within 0.01 %. On the truth, quantised to 10 bits, the steps
   alternate between 140.476 and 139.286 mV, so it reads 0.85 %, outside
   the tolerance (Truth conformance). L4i, decoded minus truth, is
   reported, not judged.
4. **F2k prediction**: resolved. A decoder of IEC 60856's video band moves
   K by −0.12 % (the reference decoder, on the carrier diagnostic and at
   145 mm with the `ideal` capture), inside the 0.25 % threshold, so F2k is
   judged. ld-decode's RF band alone moves it by −0.67 % (Bisection runs).
5. **Chroma and F1 at 55 mm and on CLV**: the upper chroma sideband lies
   above the optical cut-off there; the S11 PAL section predicts the
   decoded chroma level and response (plan Task 7.5). Plan Task 6.2
   measured the demodulated multiburst gain at 55 mm within 0.07 dB of
   that prediction (S11 PAL, Verification).
   The reference demodulator without the readout inverse reads C1
   −49.7 % and F1 −6 dB at 4.2–5.8 MHz there, which is one sideband.
   Resolved for the RF: in the round trip the reference decoder reads C1
   −48.7 %, and the DG and DP that ld-decode reads (Triage). The chroma
   level a decoder restores there is PAL-U4. The reference decoder that
   fits the FM restores C1 to +2.0 % and F1 at 4.2 MHz to +0.04 dB from
   the carrier and the lower sideband, with DG 8.9 % ([The fitted reference demodulator](#the-fitted-reference-demodulator-hld-open-points-plan-task-57)).
   With the capture filter divided out it reads C1 +0.06 %, DG 0.28 and
   0.24 % and F1 at 4.2 MHz −0.01 dB: the +2.0 % and the DG were the
   capture filter's ([The capture filter's inverse](#the-capture-filters-inverse-hld-open-points-plan-task-52)).
6. **N1 and the impairment predictions**: the ideal-disc floor and the noise
   runs' SNR from the S9, S11 and S12 PAL sections and the parameterised
   `rf_analysis.py` (plan Tasks 6.1, 8.1). `rf_analysis.py` is
   parameterised (Task 6.1). Its PAL video-SNR prediction matches the S9
   table and the measured 30.31 dB at 55 mm with a 63 dB key (30.41 dB
   predicted). The Phase 8 predictions were made before the runs
   (Impairments and tolerances). In the runs ld-decode's video SNR matches
   them for the white detector noise and for surface noise at 145 mm, and
   is 5.9 dB (CAV 55 mm) and 7.0 dB (CLV) higher for surface noise
   (Disc impairments and tolerances). The RF carries the predicted noise
   (S9 PAL). The gap is the decoders': S9's formula is a receiver's that
   reads both sidebands from the raw RF, while ld-decode and the reference
   divide by the readout's transfer and, at the slower speeds, read only
   the lower sideband above about 3.5 MHz of video. A one-sideband model
   gives the reference's SNR within 0.1 dB on all four runs. ld-decode
   reads the same gap, so its 2.3 MHz RF high-pass (PAL-U2) is not the
   cause ([HLD open-points plan](hld-open-points-plan.md), Task 5.3). On GGV1011 (Phase 9) the prediction is 3–6 dB pessimistic
   at 55.5 mm in the IEC chain too, and right at 94.2 mm once the disc's
   phase-only noise is counted ([GGV1011](#ggv1011-plan-task-93), Surface
   noise).
7. **CLV baseline speed**: resolved. `pal_round_trip_clv.yaml` runs at
   8.4 m/s, §4.7.2's lower limit, the PAL counterpart of NTSC's 10.1 m/s
   (plan Task 7.3).
8. **ld-decode's VITS servos**: resolved. Each baseline is decoded with
   the defaults and with the servos off (Servo-referenced measurements).
9. **The model's share**: resolved. 2.6 ps per edge, from the S7 PAL
   section (above).
10. **decode-orc and PAL subcode**: resolved. The pinned decode-orc decodes
    the PAL `.efm`: its PCM, aligned by `zero_pad` on the Q absolute time,
    is identical to the truth's on all four EFM-audio discs (EF3), and its
    sectors on all four data discs (EF4; Audio and EFM results).
11. **AU6**: the A4 PAL section's polarity choice under §8.2.
12. **AU5**: the S6 PAL section's PWM products of 43.75 fH and 68.25 fH.
13. **The truth's departures** (Results, Truth conformance): the D1
    step inequality (0.85 %) and the D2 differential phase (0.30°), which
    are exact levels quantised to 10 bits, inside the comparator's floor,
    and the 4-frame sequence's shifts at frames 50 and 63, the starts of
    the Bars75 and LumaRamp sections (outliers PAL-M1). The 2T pulse
    (150 ns, K 0.96 %) and the sixth post-equalising pulse in field 1, on
    line 6, are fixed in `a7c0467`
    ([videosynth#39](https://github.com/decode-orc/videosynth/issues/39)), and the sequence's shifts in the pinned `5d5e5a6`
    ([videosynth#40](https://github.com/decode-orc/videosynth/issues/40)); the results were
    measured at `657aff5`, which has all three. None moves a verdict: the
    comparator measures each decode against its own truth frame, and the
    reference decoder confirms F2k and F2d against the narrow pulse. The
    sixth pulse misled only the frame locking of the model's RF, which now
    finds field 1 from the broad pulses.
14. **AV2's derivation**: resolved. The EFM's top (1.6–2.3 MHz) lies in
    every decoder's RF band as an unbalanced lower sideband of 4.8–5.5 MHz
    video. From the EFM in the RF (−26.9 dB in 30 kHz at 450 kHz against
    the carrier, Amendment 2's −27 dB) and each decoder's band and
    weighing of the sidebands, the derivation gives N1 with EFM within
    1.2 dB for the fitted reference (32.9 dB from 1.5 MHz, 55.7 dB from
    2.5 MHz; predicted 33.0 and 56.8 dB) and within 0.6 dB of
    ld-decode's change (−24.5 dB). Every decoder stays above §12.2.2's
    30 dB, and Amendment 2 sets no other video requirement with EFM
    ([HLD open-points plan](hld-open-points-plan.md) Task 5.4).
15. **EF4 and the run-out**: resolved. EF4 lists, and does not score, the
    sectors within the CIRC interleave's reach of a stop, 111 EFM frames
    (Audio and EFM results). NTSC's counts are unchanged: its sectors in
    reach are not recovered from the truth either.
16. **The tilt's chroma–luma delay through the full readout**: resolved.
    ld-decode reads F3d +18.9 and +26.4 ns under 7.07 + 7.07 and 10 mrad
    tangential tilt. The PAL full-readout derivation (the model RF's
    20T pulse through `demodulate`, pictures 1–10) reads +17.3 and
    +24.2 ns at 55 mm against ld-decode's +19.8 and +26.9 ns on the same
    pictures, so the RF carries all but 2.5–2.7 ns of it. At 145 mm it is
    about −1 ns:
    the chroma's sidebands lie at low spatial frequencies there, where the
    tilt is close to a pure displacement. The reference's frame decode
    reads within 0.2 ns of ld-decode at 55 mm, so the remaining 2.6 ns
    lies between the periodic-line derivation and a frame decode, not in
    either decoder (HLD open-points plan Task 5.2; outliers P6).
17. **F1 at 2.3 MHz**: resolved, ld-decode's. Under t₂ 98 ns ld-decode
    reads −0.16 dB against +0.12 dB, and surface noise at 145 mm and on
    CLV raises its mean by 0.31 and 0.27 dB, where every other packet's
    mean stays within 0.1 dB. The reference decoder on the same RFs at
    145 mm reads +0.114 dB under t₂ 98 ns, S4's prediction, and moves by
    −0.007 dB under surface noise: the RF carries S4's response and no
    rise (HLD open-points plan Task 5.3).
18. **The reference demodulator's fit on one frame**: resolved, the
    Python implementation's. On the playback run `slow_half` its frame 34
    was noise (Results, Playback events). The C++ `reference-demod`, the
    same method, decodes that frame like its neighbours, before and after
    its PAL fit window was shortened, and is byte-identical to the Python
    decodes on the frames either side. The Python implementation is no
    longer used, and why its fit left the carrier on that frame was not
    traced.
