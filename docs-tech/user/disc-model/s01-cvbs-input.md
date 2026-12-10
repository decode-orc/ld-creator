# S1 — CVBS input (`cvbs_input`)

## Physical process

The programme source: the composite video handed to the mastering facility.
Here it is the exact, synthetic recording from videosynth, so it is the
**truth** that the round trip compares against.

## Sources

- CVBS file format specification:
  [index.md](../../cvbs-file-format-specification/docs/index.md) (metadata,
  stored frame and line origin),
  [video-standard-presets.md](../../cvbs-file-format-specification/docs/video-standard-presets.md)
  (`NTSC` preset), and
  [sample-encoding-presets.md](../../cvbs-file-format-specification/docs/sample-encoding-presets.md).
- [SMPTE 244M-2003](../../analogue-video-specifications/docs/video_formats/SMPTE-244M-2003/SMPTE-244M-2003.md)
  §4.2.1: blanking = 240, white = 800 (10-bit).
- [SMPTE 170M-2004](../../analogue-video-specifications/docs/video_formats/SMPTE-170M-2004/SMPTE-170M-2004.md):
  IRE scale, fH = 4.5 MHz / 286, fsc = 455/2 · fH.
- IEC 60857-1986 §9.1.6 note: 100 IRE is the amplitude from blanking to
  white.

## Model and equations

**Decoding to the 10-bit domain.** Each sample encoding defines how a stored
word maps back to the 10-bit value `v` (sample-encoding presets):

| Encoding | `v` from stored word `w` |
|----------|--------------------------|
| `CVBS_U10_4FSC` | `v = w` (signed 16-bit container) |
| `CVBS_U16_4FSC` | `v = w / 64` |
| `CVBS_S16_4FSC` | `v = w / 32 + blanking` |
| `CVBS_TPG21_4FSC` | `v = w / 64 + 508` |

`v` is kept as a `double`. `CVBS_S16_4FSC` and `CVBS_U10_4FSC` can carry
values outside 0–1023, which the LaserVision VBI burst needs (it dips below
sync tip). Those values are carried through, not clamped.

**Conversion to IRE.** By the IEC 60857 §9.1.6 note, 100 IRE is the
blanking-to-white amplitude, so

```
IRE = 100 · (v − blanking) / (white − blanking)
```

With the preset levels (blanking 240, white 800) this is `(v − 240) / 5.6`.
Black is not used: it is a picture level (+7.5 IRE setup), not a reference of
the scale. The only level override the CVBS spec's metadata defines is
`black_level`, so no override affects the conversion.

**Accepted input.** The `.meta` must declare `preset` `NTSC`, `signal_type`
`composite`, a time-base-stable 4fsc signal state (`STANDARD_STABLE_LOCKED`
or `STANDARD_STABLE_UNLOCKED`, so that the 910-sample line and the stored
origin below hold), and one of the four encodings above. The `.cvbs` must
hold whole 477 750-sample frames, matching `number_of_sequential_frames`
when it is given.

Check values: sync tip 16 → −40 IRE; black 282 → +7.5 IRE; white 800 → 100
IRE; peak 1019 → 139.1 IRE.

**Time origin.** By the CVBS spec's stored-origin rule (NTSC preset, "Stored
line alignment"), sample 0 of each stored line is the first sampling instant
at or after that line's 0H, and 0H falls 57/90 of a sample period before it.
Lines are 910 samples and frames 525 lines, with no gaps. So stored sample *n*
of the file (counting from the first frame read) is at

```
t_n = (n + 57/90) / 4fsc,   4fsc = 4 · 455/2 · 4.5 MHz / 286 = 14 318 181.818… Hz
```

with `t = 0` at 0H of frame line 1 of the first frame read.

## Parameters

| Register row | Value |
|--------------|-------|
| `S1.fh` | 4.5 MHz / 286 |
| `S1.fsc` | 455/2 · fH |
| `S1.sample_rate` | 4 fsc |
| `S1.blanking_code`, `S1.white_code` | 240, 800 (fixed; no `.meta` key overrides them) |
| `S1.ire_scale` | 100 IRE = white − blanking |
| `S1.h_origin` | 57/90 sample after 0H |

## Assumptions and approximations

- The input is NTSC with orthogonal 4fsc sampling, or PAL with its
  non-orthogonal 4fsc ([PAL](#pal-iec-60856)). `PAL_M` and `SECAM` are
  rejected, so no approximation arises.
- Composite (`.cvbs`) only. Y/C input is rejected: a LaserVision disc records
  composite (HLD §2.1).
- The conversion is exact in `double` precision: the error is below 10⁻¹² IRE.

## Input/output contract

- **In:** `<base>.cvbs` and `<base>.meta`, as named by `input.video_path`.
- **Out:** D1 — IRE samples at 4fsc, time origin as above.
- A short final frame is an error naming the frame, not a silent pad.

## Project YAML block

`input` (see [docs/reference/project-file.md](../../../docs/reference/project-file.md#input)):
`video_path` (required), `first_frame` (default 0) and `frame_count`
(default: every frame from `first_frame`).

## Ideal setting

Not applicable: S1 is a conversion with no physical impairment.

## Verification

Unit tests, per encoding: sync tip, blanking, black and white map to −40, 0,
7.5 and 100 IRE within 10⁻⁹. A below-sync value from `CVBS_S16_4FSC` keeps
its sign. A truncated frame is reported.

## Diagnostic tap

`cvbs_input`: D1 as raw little-endian `float64` IRE samples with a descriptor
(rate, time of sample 0, frame count).

## Open items

None.

## PAL (IEC 60856)

Implemented ([PAL plan](../pal-parity-plan.md) Tasks 2.3, 2.5 and 3.1).
The decoding table is the same; the preset, the levels, the unit, the
origin, the frame and the block contract change. PAL is accepted in
`CVBS_U10_4FSC` and `CVBS_S16_4FSC` only. A PAL run takes video only,
video with `input.audio_pair` (A1, Phase 4) or video with `input.efm_path`
(E1, Phase 5), never both (Amendment 2 §13.4; S6).
Unit tests decode codes 4, 256, 844, 1019 and −248 in both encodings, place
sample 0 half a sample after 0H, and give the same samples for blocks of 1,
1135, 1136, 709 379 and 709 380 samples.

### Physical process

As NTSC. On a PAL LaserVision disc the programme video also carries the
§9.1.2 pilot burst on every sync pulse; it is part of the input (below).

### Sources

- CVBS file format specification, `PAL` preset
  ([video-standard-presets.md](../../cvbs-file-format-specification/docs/video-standard-presets.md)):
  4fsc = 17 734 475 Hz, 709 379 samples per frame, non-orthogonal
  sampling, 0H midway between two samples, levels from EBU Tech. 3280-E
  (sync tip 4, blanking 256, black 256, white 844, peak 1019); "Non-Standard
  Value Signaling" and `has_nonstandard_values`
  ([index.md](../../cvbs-file-format-specification/docs/index.md)), whose
  example is the LaserDisc PAL pilot burst.
- [sample-encoding-presets.md](../../cvbs-file-format-specification/docs/sample-encoding-presets.md):
  the range each encoding can store.
- IEC 60856 §9.1.1: the recorded video is a 625-line PAL signal "and
  additions as specified in Sub-clause 9.1.2".
- IEC 60856 §9.1.2, Figures 6 and 6a: a 240 fH = 3.75 MHz pilot burst
  superimposed on the sync level, peak-to-peak 6/7 of blanking-to-white
  ± 10 % (Figure 6a: (200 ± 20) % of the sync amplitude); it starts
  p = 0.5 ± 0.1 µs after the sync edge and lasts q = 13.5 ± 1 periods
  (3.6 µs) in line sync, r = 6 ± 1 periods in equalising pulses.
- IEC 60856 §9.2.2 and §9.2.3: levels as a % scale with sync tip 0 %,
  blanking 30 % and white 100 %.
- Plan Task 1.5, decision 1: PAL video inside the model is in mV.

### Model and equations

**Conversion to mV.** Blanking is 0 mV and white 700 mV, so

```
mV = 700 · (v − 256) / (844 − 256) = (v − 256) · 25/21
```

The IEC 60856 % scale is `% = 30 + mV/10`. Black is blanking (no setup)
and is not a reference of the scale.

| Level | Code `v` | mV |
|-------|----------|----|
| Sync tip | 4 | −300 |
| Blanking, black | 256 | 0 |
| White | 844 | 700 |
| Peak (with chroma) | 1019 | 908.333… |
| Pilot trough, nominal (600 mV p-p about −300) | −248 | −600 |
| Pilot trough, §9.1.2 range (540–660 mV p-p) | −222.8 to −273.2 | −570 to −630 |
| Pilot crest | 256 | 0 |

**The pilot burst is input.** §9.1.1 makes the pilot part of the recorded
video signal, so it reaches S1 from videosynth and passes S2–S4 as any
video does. ld-creator does not add it. Its trough lies below code 0, so
it is stored only by an encoding with negative headroom:

| Encoding | Lowest storable `v` | Lowest mV | Pilot trough |
|----------|---------------------|-----------|--------------|
| `CVBS_U10_4FSC` | −32 768 | −39 314 | stored |
| `CVBS_S16_4FSC` | −768 (w = −32 768) | −1219 | stored (−248 is w = −16 128) |
| `CVBS_U16_4FSC` | 0 | −304.8 | clipped at sync |
| `CVBS_TPG21_4FSC` | −4 | −309.5 | clipped at sync |

A clipped pilot is not the §9.1.2 signal. The design therefore accepts
PAL in `CVBS_U10_4FSC` and `CVBS_S16_4FSC` only (open item 2).

**Accepted input.** The `.meta` must declare `preset` `PAL`, `signal_type`
`composite`, `STANDARD_STABLE_LOCKED` or `STANDARD_STABLE_UNLOCKED` (so
that the 709 379-sample frame and the origin below hold), and one of the
two encodings above. The `.cvbs` must hold whole 709 379-sample
(1 418 758-byte) frames, matching `number_of_sequential_frames` when
given. `PAL_M` and `SECAM` are rejected. The standard comes from the
preset; a project cannot override it (plan, ground rules).

**Time origin.** The CVBS spec's stored-origin rule is defined for PAL at
the frame only: the first stored sample of each frame is the first
sampling instant after 0H of frame line 1, and 0H falls midway between two
samples. A frame is 709 379 samples, exactly 1/25 s, so every frame starts
in the same way and stored sample *n* (counting from the first frame read)
is at

```
t_n = (n + ½) / 4fsc,   4fsc = 4 · (1135/4 + 1/625) · fH = 709 379/625 · fH = 17 734 475 Hz,   fH = 15 625 Hz
```

with `t = 0` at 0H of frame line 1 of the first frame read. Lines are not
whole samples: 0H of frame line L (1-based) of frame k is at
`t = k/25 + (L − 1)/fH`, sample position `709 379·k + (L − 1)·709 379/625 − ½`.
Each line is 1135.0064 samples, so the sync edge moves 4/625 of a sample
(0.361 ns) later in the sample grid per line and returns to midway between
samples at the next frame.

**Blocks by sample count.** With no whole-sample line, S1 reads blocks of
a fixed number of samples, with the index of the first, independent of
line and frame boundaries (plan Task 2.5). NTSC's 35-line blocks become
31 850-sample blocks, so NTSC's D1 is unchanged. Frame k starts at sample
709 379·k.

### Parameters

| Register row | NTSC | PAL |
|--------------|------|-----|
| `S1.fh` | 4.5 MHz / 286 | 15 625 Hz |
| `S1.fsc` | 455/2 · fH | (1135/4 + 1/625) · fH = 4 433 618.75 Hz |
| `S1.sample_rate` | 4 fsc | 4 fsc = 17 734 475 Hz |
| `S1.frame_samples` | 477 750 (525 × 910) | 709 379 |
| `S1.blanking_code`, `S1.white_code` | 240, 800 | 256, 844 |
| `S1.level_unit` | IRE, 100 = white − blanking | mV, 700 = white − blanking |
| `S1.h_origin` | 57/90 sample after 0H, every line | ½ sample after 0H of frame line 1 |

### Assumptions and approximations

- PAL with the non-orthogonal 4fsc lattice of the preset; anything else is
  rejected.
- The pilot burst is in the input as videosynth wrote it; S1 neither adds,
  checks nor repairs it.
- The conversion is exact to rounding: 25/21 is not a binary fraction, so
  an mV value is within 2 × 10⁻¹³ mV of exact for |mV| < 1024.

### Input/output contract

- **In:** `<base>.cvbs` and `<base>.meta`, as named by `input.video_path`.
- **Out:** D1 — mV samples at 4fsc, sample n at `t = (n + ½)/4fsc`. The D1
  representation carries its unit and standard as run data; no stage
  converts between IRE and mV.
- A short final frame (fewer than 709 379 samples) is an error naming the
  frame.

### Project YAML block

As NTSC. `first_frame` and `frame_count` count 709 379-sample frames.

### Ideal setting

Not applicable, as NTSC.

### Verification

Unit tests, per accepted encoding: codes 4, 256, 844 and 1019 map to −300,
0, 700 and 908.333… mV within 10⁻⁹ mV; code −248 maps to −600 mV with its
sign. A PAL `.meta` with `CVBS_U16_4FSC` or `CVBS_TPG21_4FSC`, `PAL_M` or
`SECAM` is rejected with a message citing IEC 60856 §9.1.2 or the preset.
A file that is not a whole number of 709 379-sample frames is reported.
D1 is identical for block sizes 1, 1135, 1136, 709 379 and 709 380
(blocks that split lines and frames). Sample 0's time is ½/4fsc.

Independent check (plan Task 6.2): on the `cvbs_input` tap of a videosynth
PAL frame, the pilot burst's frequency (240 fH) and peak-to-peak
(600 mV ± 10 %) on line sync, by least-squares sinusoid fit.
Result (`verify_stages.py --standard pal`, 2026-12-05): on 18 blank lines, 1.6–3.6 µs after 0H, the
240 fH fundamental is 242.96 mV about −300.17 mV. The pinned videosynth's
pilot is a triangle, whose fundamental is 8/π² of its half peak-to-peak,
so this is 599.5 mV p-p. The fit includes the triangle's odd harmonics,
which alias at 4fsc to 6.48, 1.02 and 8.52 MHz.

### Diagnostic tap

`cvbs_input`: D1 as raw little-endian `float64` mV samples. The descriptor
has NTSC's fields (rate, time of sample 0, frame count) and `unit: "mV"`;
the standard is the run's, in the resolved project's
`resolved.video_standard`.

### Open items

None open. Settled in Phase 1:

- The pinned videosynth carries the §9.1.2 pilot in line, broad and
  equalising pulses, written in `CVBS_S16_4FSC` (plan Task 1.6). Its timing
  departs from Figure 6 (it starts about 0.25 µs after 0H, against
  0.5 ± 0.1 µs). That departure is in the truth input, not in S1. It is
  fixed from videosynth `657aff5` on (p = 0.50–0.54 µs measured).
- PAL is accepted in `CVBS_U10_4FSC` and `CVBS_S16_4FSC` only;
  `CVBS_U16_4FSC` and `CVBS_TPG21_4FSC` are rejected, citing §9.1.2
  (decided with the user; plan Task 1.5).
- S1 does not require `has_nonstandard_values` on PAL. The flag declares
  presence only, so it cannot detect a missing pilot; the independent check
  above does.

Settled in the [HLD open-points plan](../hld-open-points-plan.md) Task 5.5
(outliers PAL-M1), both in the truth input, not in S1:

- videosynth up to `a7c0467` broke the PAL 4-frame sequence at the
  round-trip programme's frames 50 and 63, where its colour sequence fell
  back to a section's own picture number. The pinned `5d5e5a6` keys it on
  the picture number of every frame, so the truth's sequence is continuous.
- Quantising exact levels to 10 bits gives the truth a D1 step inequality
  of 0.85 % and a D2 differential phase of 0.30°, inside the comparator's
  quantisation floor; videosynth keeps them.
