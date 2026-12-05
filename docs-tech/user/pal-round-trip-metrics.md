# PAL round-trip metrics

How a PAL round trip (videosynth → ld-creator → `ld-decode --PAL`) is
aligned, measured and judged. Designed, not implemented: the comparator,
runner and baselines are [PAL plan](pal-parity-plan.md) Phase 7
(Tasks 7.2–7.5), and the comparator is written from this document alone.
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
which `flake.lock` now pins. That revision gives line 20 the type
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

From the pinned ld-decode (`8.0.0pre1`, flake pin
`d6055b303f67869d005a23619e886453ff73130d`; `lddecode/cvbs.py`,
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

`scripts/cvbs_compare.py` today reads NTSC only: it reshapes each frame into
525 rows of 910 samples, maps µs to samples with the 57/90 origin, and pairs
frames by picture number. For PAL, no fixed row length exists, so those
three steps change as below.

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
| L4i | 19 | Step inequality | (largest − smallest step height) / mean step height, decoded minus truth | reported | Figure 7d gives < 0.5 % for the inserted signal without saying of what (open item 3) |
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
| F1 | 20 | Multiburst C3, 0.5–4.8 MHz (as built: 0.5, 1.0, 2.0, 4.0, 4.8 MHz) | Least-squares sinusoid amplitude per packet at its own frequency; ratio in dB | ±0.14 dB | Figure 8c: 420 mV p-p ± 7 mV is +0.144 / −0.146 dB. The packet frequencies depart from Figure 8 (Test material) |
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
output, CX0 reads the status code (`8DC…` on, `8BA…` off) from line 16 or
329, CX1 checks that ld-decode applies no expansion (±0.1 dB, AU1's), and
AV1 compares the video with A2 on and off. The runs follow plan Task 4.3.

## Impairments and tolerances

Plan Phase 8. Every run is an A/B against the same programme without the one
change, judged as on NTSC
([NTSC: impairments with audio and EFM](ntsc-round-trip-metrics.md#impairments-and-tolerances-with-audio-and-efm)).
Impairment predictions (surface noise, time base, pits, crosstalk) come from
the PAL sections of the stage notes and `scripts/rf_analysis.py` once it is
parameterised (plan Task 6.1); they are open item 6.

**Tolerance sweep (plan Task 8.3)**, each key at both edges of its IEC 60856
tolerance on the inner CAV disc, against the nominal settings. Predictions
derived from the tolerance, with results empty:

| Key (tolerance) | Edges | Prediction | Result |
|-----------------|-------|------------|--------|
| Blanking carrier (§9.2.2, 7.1 MHz ± 50 kHz) | 7.05, 7.15 MHz | A decoder that takes blanking at 7.1 MHz: every level moves by ∓43.75 mV (50 kHz at 8/7 kHz/mV). One that clamps to the back porch: no change | — |
| Deviation (§9.2.3, 800 ± 20 kHz) | 780, 820 kHz | A decoder at the nominal 8/7 kHz/mV: levels from blanking scale by −2.5 / +2.5 % (B2 ∓17.5 mV), chroma ratios by the same. One that scales by the VITS white bar: L3 unchanged | — |
| Video pre-emphasis (Figure 12, t₁ 400 ± 8 ns, t₂ 100 ± 2 ns) | each corner | Read with the nominal de-emphasis, re 0.5 MHz: F1 ±0.11 dB at 1.3 MHz, ±0.16 dB at 2.3 MHz, ±0.20 dB at 4.2 MHz, ±0.21 dB at 4.8 MHz; C1 −3.7 … +3.8 % at fsc (re DC); F3d ±2.3 ns at 4.43 MHz re 0.5 MHz | — |
| Group-delay pre-distortion (§9.1.6, Figure 11) | −135 ± 20 ns at 4.43 MHz | F3d moves by ±20 ns | — |
| Audio pre-emphasis (§8.3, Figure 5, t₁ 75 ± 1.5 µs) | 73.5, 76.5 µs | AU1 −0.031 / +0.032 dB; AU2 re 1 kHz −0.141 / +0.137 dB at 15 kHz and −0.142 / +0.138 dB at 20 kHz | — |
| Analogue level (§7.2.2, −26 ± 1 dB) | −27, −25 dB | AU1, AU2 unchanged (FM). Where the AU4 floor is additive interference, it moves by minus the level change | — |
| EFM level (Amendment 2 §13.1.5, −27 ± 1 dB) | −28, −26 dB | BLER within 3 × 10⁻²; EF3 identical | — |

The figures for Figure 12 and Figure 5 were computed from the transfer
functions at the corner values; the worst corner is t₁ and t₂ moving in
opposite directions.

## Results

Empty until plan Task 7.5. As on NTSC, the comparator writes, for each
baseline and measurement, the minimum, mean and maximum over the scored
frames, the number of frames outside the threshold and the verdict, with the
tool versions, pins, resolved projects and RF hashes.

## Open items

1. **videosynth's SC/H** (0° assumed by T2) is still to be confirmed. Its
   line 20 and pilot departures (plan Task 1.6) are fixed in the pinned
   `657aff5`.
2. **Window table** (plan Task 7.2): the µs positions of every window, from
   the pinned videosynth's definitions, cited per figure.
3. **L4i**: Figure 7d's "step inequality < 0.5 %" does not say relative to
   what; reported until it is settled.
4. **F2k prediction**: the reference demodulator's video band (plan
   Task 6.3) and ld-decode's PAL low-pass set the 2T peak change; the
   threshold is judged once the prediction is written.
5. **Chroma and F1 at 55 mm and on CLV**: the upper chroma sideband lies
   above the optical cut-off there; the S11 PAL section predicts the
   decoded chroma level and response (plan Task 7.5). Plan Task 6.2
   measured the demodulated multiburst gain at 55 mm within 0.07 dB of
   that prediction (S11 PAL, Verification).
   The reference demodulator without the readout inverse reads C1
   −49.7 % and F1 −6 dB at 4.2–5.8 MHz there, which is one sideband.
6. **N1 and the impairment predictions**: the ideal-disc floor and the noise
   runs' SNR from the S9, S11 and S12 PAL sections and the parameterised
   `rf_analysis.py` (plan Tasks 6.1, 8.1). `rf_analysis.py` is
   parameterised (Task 6.1). Its PAL video-SNR prediction matches the S9
   table and the measured 30.31 dB at 55 mm with a 63 dB key (30.41 dB
   predicted). The Phase 8 predictions remain.
7. **CLV baseline speed**: a speed inside §4.7.2's 8.4–9.5 m/s for
   `pal_round_trip_clv.yaml` (plan Task 7.3).
8. **ld-decode's VITS servos**: resolved. Each baseline is decoded with
   the defaults and with the servos off (Servo-referenced measurements).
9. **The model's share**: resolved. 2.6 ps per edge, from the S7 PAL
   section (above).
10. **decode-orc and PAL subcode**: that the pinned decode-orc decodes the
    PAL `.efm`, with Q in mode 4 and the P frame 22/23 TOC (plan Task 7.3).
11. **AU6**: the A4 PAL section's polarity choice under §8.2.
12. **AU5**: the S6 PAL section's PWM products of 43.75 fH and 68.25 fH.
