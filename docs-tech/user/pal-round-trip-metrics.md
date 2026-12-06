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
Servo-referenced measurements), and by `scripts/reference_demod.py` with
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
| 4-frame sequence | Restarts at frames 50 (the first programme frame) and 63 | Continuous through one recording | Each paired frame is measured against its own truth frame, and the decodes follow the truth's sequence; noted, not scored |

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
and on CLV, where the RF carries one chroma sideband.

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
  the disc, not the decoder: any decoder of a real disc sees the same RF.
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
| C3a, C4 60 %, C4 100 % | reference decoder, CAV 145 mm, `ideal` capture | Disc effect (the binary pit pattern) | The square-wave carrier reproduces C3a, C3p, C4's scatter and C4 100 %'s −1.0 % without a disc. The 3rd harmonic's sidebands lie inside the capture's band at 145 mm and beyond the optics at 55 mm |
| Every chroma and response row | reference decoder, disc baselines through the DdD | Measurement (the run's design) | The reference decoder does not compensate the DdD capture (−12.0 % at 145 mm, none with the `ideal` capture). At 55 mm and on CLV it reads one sideband: C1 −48.7 %, against −50 % for one of two equal sidebands (Phase 6 read −49.7 % without the readout inverse; open item 5) |
| C3a (defaults), C3p (both decodes) | ld-decode, CAV 55 mm and CLV | Disc effect (one sideband, S11) | The reference decoder reads the same DG and DP from the same RF (CAV 55 mm: C3a 4.38 % against ld-decode's 4.41 %, C3p 3.42° against 3.36°; CLV alike). Above the optical cut-off the RF carries one chroma sideband, whose level and phase follow the carrier, so the DG and DP are in the RF |
| C3a | ld-decode, carrier diagnostic, both decodes | Unattributed (PAL-U1) | C3a 4.10 % (servos off 3.68 %) against the reference decoder's 0.35 % on the same RF. The chroma DG servo reads line 332's D2 itself and does not remove it |
| C4 100 %, F1 4.8 MHz, F2k; with the servos off also C1, C3m, C4, F1 2.3–4.8 MHz, F2d, F3g | ld-decode, carrier diagnostic | Unattributed (PAL-U2) | The reference decoder confirms all of them on the same RF. ld-decode's RF band-pass, put into the reference decoder, accounts for about three quarters of the servos-off loss. With the defaults the servos recover the chroma level to within 1.4 % |
| C1, C3a, C3p, C4 60 % and 100 %, F1 1.3–4.8 MHz, F2k, F3g; with the servos off also C3m, C4 20 %, F2d | ld-decode, CAV 145 mm | Unattributed (PAL-U3) | The RF carries the DdD capture's −12 % (bisection). ld-decode's defaults recover all but 2.5 % of it (−22.1 % with the servos off), and its DG and DP (1.6 %, 1.25°) lie between the `ideal` capture's (0.64 %, 0.41°) and the DdD's (5.6 %, 2.4°) through the reference decoder |
| C1, C3m, C4, F1 1.3–4.8 MHz, F2k, F2d, F3g, F3d; with the servos off also C3a (25–32 %) | ld-decode, CAV 55 mm and CLV | Unattributed (PAL-U4) | The RF carries one chroma sideband, as S11 predicts (reference decoder C1 −48.7 %; one of two equal sidebands is −50 %), so the chroma level a decoder restores there is its own compensation, not the RF's. ld-decode restores C1 to +5.8 % on CAV 55 mm with either decode, and to −2.7 % on CLV with the defaults and +18.5 % without them |

No discrepancy is a model finding: S1–S14 PAL conform to their notes
(Phase 6), and through the `ideal` capture at 145 mm the reference decoder
recovers the truth within the noise-free disc effect above. None is a
lead-in shortfall: no failure is confined to the first programme frames.
None is a decoder finding: no PAL capture has been compared yet (Phase 9).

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
| Carrier, EFM data | 0 errors in 6 833 064 runs | 0 of 54 976 | 560, all equal | 355 of 356 sectors; 331 missing |
| CAV 55 mm, EFM data | 46 substituted, 2 deleted | 23 of 54 976 (4.2 × 10⁻⁴) | 560, all equal | 355 of 356; 331 missing |
| CAV 145 mm, EFM data | 44 substituted, 1 deleted | 22 of 53 800 (4.1 × 10⁻⁴) | 548, all equal | 355 of 356; 331 missing |
| CLV, EFM data | 44 substituted, 2 deleted | 22 of 54 976 (4.0 × 10⁻⁴) | 560, all equal | 355 of 356; 331 missing |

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
- **EF4's sector 331** is the last sector before the data gap. Every truth
  frame before the stop is in the decoded stream, unchanged: the truth's
  last frame there is decoded slot 37 045 on the carrier diagnostic. After
  it ld-decode runs on into the gap for five slots, the run-out that EF2
  already counts apart. The run-out spoils the C1 words of the last frames
  (C1 interleaves each frame with the next), and decode-orc loses the
  sector. On NTSC the truth does not recover the last sector before the
  gap either, so the run-out cost no sector there. On PAL the truth
  recovers sector 331, so the run-out costs it. It is lost on every data
  disc, the carrier diagnostic included, whose decode has no other error.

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
| EF4 | identical sectors | **refuted** on all 4 (sector 331) | Measurement (the run's design): the run-out before the gap. Every truth frame is decoded unchanged; open item 15 |
| AV1 | no change beyond each threshold | **refuted** on all 4 | Carrier diagnostic: noise at the comparator's floor (both decoders, 2 dB of N1). Discs: disc effect, as NTSC's, with ld-decode's calibration moving |
| AV2 | no change beyond each threshold | **refuted** on all 8 | Disc effect, in the RF itself: the EFM's products fall in the video band, and the reference decoder reads them too (open item 14). On the discs the pit pattern and the calibration add to them |

## Open items

1. **videosynth's SC/H**: resolved. The truth's +U phase at 0H of line 1
   is an exact multiple of 90° in every frame, so its SC/H is 0°, as T2
   assumes (Results, Truth conformance). Its line 20 and pilot departures
   (plan Task 1.6) are fixed in the pinned `657aff5`.
2. **Window table**: resolved. `scripts/cvbs_compare_pal.py` holds the µs
   position of every window, each cited to its figure and to the pinned
   videosynth's signal (plan Task 7.2).
3. **L4i**: Figure 7d's "step inequality < 0.5 %" does not say relative to
   what; reported until it is settled.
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
   level a decoder restores there is PAL-U4.
6. **N1 and the impairment predictions**: the ideal-disc floor and the noise
   runs' SNR from the S9, S11 and S12 PAL sections and the parameterised
   `rf_analysis.py` (plan Tasks 6.1, 8.1). `rf_analysis.py` is
   parameterised (Task 6.1). Its PAL video-SNR prediction matches the S9
   table and the measured 30.31 dB at 55 mm with a 63 dB key (30.41 dB
   predicted). The Phase 8 predictions remain.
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
    sectors on all four data discs but the run-out's (EF4; Audio and EFM
    results).
11. **AU6**: the A4 PAL section's polarity choice under §8.2.
12. **AU5**: the S6 PAL section's PWM products of 43.75 fH and 68.25 fH.
13. **The truth's departures** (Results, Truth conformance): the 2T pulse
    on lines 19 and 332 (half-amplitude duration 150 ns, K 0.96 %), the D1
    step inequality (0.85 %), the D2 differential phase (0.30°) and the
    4-frame sequence's restarts at frames 50 and 63. They are to be
    reported against videosynth. None moves a verdict: the comparator
    measures each decode against its own truth frame, and the reference
    decoder confirms F2k and F2d against the narrow pulse.
14. **AV2's derivation**: PAL's EFM band (to about 1.75 MHz) meets the
    video carrier's lower sideband, so the EFM's products with the carrier
    fall in the 5.5 MHz video band, by an amount set by the decoder's RF
    band (Audio and EFM results). The prediction is to be derived from the
    EFM spectrum, the carrier's deviation and a decoder's band, as the S6
    note derives NTSC's pit-pattern products, and checked against
    Amendment 2's video requirements with EFM.
15. **EF4 and the run-out**: the run-out before the data gap costs the last
    sector there, 331, which the truth recovers. EF4 leaves out the run-in's
    sectors after a restart but not the run-out's before a stop. Leaving
    them out would change NTSC's EF4 counts (its truth's last sector before
    the gap is not recovered, so the rule would drop sector 300 instead),
    so the comparator is unchanged and the sector is classified here.
