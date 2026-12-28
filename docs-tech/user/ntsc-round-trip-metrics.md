# NTSC round-trip metrics

How a round trip (videosynth → ld-creator → ld-decode) is aligned, measured
and judged. The plan's Phase 7 comparator is written from this document alone
([ntsc-video-modulation-plan.md](ntsc-video-modulation-plan.md), Tasks 7.2
and 7.4).

The comparator reads both files through their CVBS metadata and decodes the
VBI itself, from IEC 60857 §10. It uses nothing from ld-decode except its
output files.

## Hypothesis

For the ideal disc ([disc-model](disc-model/README.md), every stage at its
ideal setting), a decoder that follows IEC 60857 recovers the input:

- every level, frequency response and timing measurement below equals the
  truth within its threshold;
- every VBI code decodes exactly.

Each measurement is reported as a number, and each threshold is marked
**confirmed** or **refuted** in Task 7.4. A refuted prediction is triaged
(Task 7.5); it is never fixed by adjusting the disc model towards the decoder.

## Test material

The videosynth project of plan Task 7.1,
[`tests/functional/projects/ntsc_round_trip_videosynth.yaml`](../../tests/functional/projects/ntsc_round_trip_videosynth.yaml):
100 NTSC CAV frames, `CVBS_S16_4FSC`, with `laserdisc.vbi_burst` and no
`laserdisc.channel` impairments.

| Frames | Content | VBI |
|--------|---------|-----|
| 0–49 | Lead-in: flat field | Lead-in code `88FFFF` on lines 17, 18, 280 and 281 (§10.1.1); white flag on line 11 (§10.2.1) |
| 50–99 | Programme: 75 % colour bars (13 frames), luma ramp (13), multiburst (12), flat field (12) | CAV picture numbers 1–50 on lines 17 and 18 (§10.1.3); FM picture numbers on lines 10 and 273 (§10.2.3); first-field white flag on line 11 (§10.2.4) |

Every frame carries VIRS on lines 19 and 282 (§9.1.3), the NTC-7 composite
signal on line 20, and the NTC-7 combination signal on line 283 (§9.1.4).

Three points about the material as built (declared):

- **Legal range only.** The pictures are legal-range sources. 100 % bars and
  full-range ramps are not used: no programme carries them.
- **Flat field.** The bundled sources have no flat grey field, so the flat
  field is `BLACK.exr` (setup, 7.5 IRE). Its role here, a steady level for
  the decoder to settle on and a baseline for P1, does not depend on the
  level.
- **FM code in the lead-in.** §10.2.3 puts FM picture number 0 on lines 10
  and 273 during the lead-in, and the lead-in section carries it (videosynth
  has generated it there since
  [videosynth#31](https://github.com/decode-orc/videosynth/issues/31) was
  fixed). V1 scores the lead-in frames too, so it checks the decoded code
  there.

**Lead-in length (declared).** §10.1.1 requires at least 1.5 mm of lead-in,
about 900 tracks at the example pitch. A 900-frame lead-in is out of
proportion to the test, so the project uses 50 lead-in frames. If ld-decode
has not settled by the first programme frame, that is classified as a
lead-in shortfall (below), and the remedy is a longer lead-in in the project,
not discarding frames.

## Alignment

### Frames

1. Decode the CAV picture number of every frame of both files: the 24-bit
   biphase code `FX₁X₂X₃X₄X₅` on lines 17/18 or 280/281 (§10.1.3), and the
   40-bit FM code on lines 10 and 273 (§10.2.3, Figure 13).
2. Pair programme frames by picture number.
3. Pair lead-in frames by their position before the first programme frame
   (lead-in frames have no number to pair them by).
4. Report any decoded frame without a valid picture number, any repeated or
   missing number, and any change of field order. These are discontinuities,
   and each is a finding.

**No frame is discarded silently.** Lead-in frames are scored for their VBI
codes only, because §10.1.1 defines them as preceding the active programme.
Programme frames are scored on every metric.

### Within a frame

Both files follow the CVBS stored-origin rule: sample 0 of every line is the
first sampling instant at or after 0H. Lines are therefore compared sample
index for sample index, with no resampling.

A sub-sample 0H offset between the files is **measured**, not corrected
(timing metrics below). The level and response metrics are insensitive to it:
level windows are taken away from transitions, and chroma phase is measured
against the same line's own burst.

## Measurements

All measurements are differences or ratios between the decoded file and the
truth over the same window, converted to IRE with each file's own `.meta`
levels ([S1](disc-model/s01-cvbs-input.md)).

The window positions within each VITS line come from the signal definitions
(VIRS: FCC 73-699; NTC-7: NTC Report No. 7; IEC 60857 Figures 6b and 7), as
implemented by the pinned videosynth. The comparator,
[`scripts/cvbs_compare.py`](../../scripts/README.md), holds the window table
and cites the definition for each window. Every window is kept at least
0.4 µs plus the transition time away from a transition, and a level window
spans a whole number of subcarrier cycles, so its mean holds no chroma.

| # | Line(s) | Measurement | Method | Threshold | Reason for the threshold |
|---|---------|-------------|--------|-----------|--------------------------|
| L1 | all | Blanking level | mean of the back porch after the burst | ±1 IRE | Plan Task 1.5. Ten times the 0.1 IRE the model's own error budget allows (S7) |
| L2 | all | Sync tip level | mean of the sync tip centre | ±1 IRE | as L1 |
| L3 | 19, 282 (VIRS) | Black reference (48–60 µs, 7.5 IRE) and luminance reference (36–48 µs, 50 IRE), after a 70 IRE chroma-reference pedestal (12–36 µs; IEC 60857 Figure 6b) | window means | ±1 IRE | as L1 |
| L4 | 20 (NTC-7 composite) | White bar (100 IRE) | window mean | ±1 IRE | as L1 |
| L5 | 20 | Staircase steps | each step's mean | ±1 IRE | as L1 |
| C1 | 19, 282 | VIRS chroma reference amplitude | least-squares sinusoid at fsc; ratio decoded / truth | ±2 % | Plan Task 1.5 |
| C2 | 19, 282 | VIRS chroma phase | phase relative to the line's burst; difference | ±1° | Plan Task 1.5 |
| B1 | 19, 282 | Burst amplitude | least-squares sinusoid at fsc over the burst; ratio decoded / truth | reported | A decoder that scales chroma by the burst (ld-decode) holds it near 0; one that does not (the reference demodulator) shows the RF's burst level (outliers plan Task 2.4) |
| C1b | 19, 282 | VIRS chroma amplitude relative to the line's burst | C1's amplitude over B1's; ratio decoded / truth | reported | C1 as a burst-referred decoder reads it, for comparing the two decoders (outliers plan Task 2.4) |
| C3 | 20 | Staircase chroma amplitude and phase (differential gain and phase) | as C1/C2, per step | ±2 %, ±1° | as C1/C2 |
| F1 | 283 (NTC-7 combination) | Multiburst packets, 0.5–4.2 MHz | least-squares sinusoid amplitude per packet; ratio in dB | ±0.5 dB to 3.58 MHz; reported at 4.2 MHz | The disc's pre-emphasis and the decoder's de-emphasis are complementary, and the decoder compensates the readout MTF that the RF carries (see below) |
| F2 | 20 | 2T pulse | peak amplitude ratio; half-amplitude duration difference | ±2 %; reported | Amplitude as C1. Before [videosynth#39](https://github.com/decode-orc/videosynth/issues/39) videosynth's rise-time gate narrowed the 2T pulse, the reference decoder, flat to 4.6 MHz, read its peak +4.7 % high (Task 7.5), and F2a was reported. On the pinned truth it reads +0.06 % on the carrier diagnostic, so F2a is judged ([Baselines at videosynth `a7c0467`](#baselines-at-videosynth-a7c0467)). Duration is reported |
| F3 | 20 | 12.5T pulse | least-squares fit of the modulated-pulse model (a sin² luma pulse plus a sin²-modulated subcarrier, each with its own amplitude, centre and duration); chroma-to-luma gain ratio and delay difference | ±2 %; ±15 ns | Delay: the §9.1.7 tolerance at 3.58 MHz. The disc's pre-distortion is specified to ±15 ns there, so a decoder that applies the matching playback equalisation leaves a residual within it |
| T1 | all | 0H position | 50 % point of the leading sync edge, sub-sample interpolated; difference | reported | No derivable threshold yet; set from the carrier-diagnostic baseline in Task 7.4 |
| T2 | all | Burst phase relative to 0H (SC/H) | sinusoid fit on the burst | reported | as T1 |
| V1 | 10, 273 | FM picture number | decode per §10.2 | 100 % correct | Codes are digital; any error is a failure |
| V2 | 11, 274 | White flag presence | §10.2.4 | 100 % correct | as V1 |
| V3 | 16–18, 279–281 | 24-bit biphase codes | decode per §10.1 | 100 % correct | as V1 |
| P1 | active lines | Composite picture difference | RMS over each active line, per frame | reported | Combines all the above; used for triage, not judged on its own |

### Readout MTF and decoder settings

The RF keeps the S11 readout MTF, as a capture from a player's test point
does. At the inner CAV radius, that MTF attenuates the upper FM sideband far
more than the lower one. Uncompensated, chroma would demodulate about
+2.7 dB high at 3.58 MHz at 55 mm (estimate in the
[S11 note](disc-model/s11-optical-readout.md#open-items)), and under 0.2 dB
at 145 mm. ld-decode compensates the MTF itself (`-m/--MTF`). So at 55 mm
and on CLV, F1, C1, C3 and the F3 gain ratio test **the decoder's MTF
compensation against the S11 model**, not just the disc.

A failure there has two candidate causes. One is the decoder's MTF model.
The other is S11's linear readout model, an approximation that plan
Task 10.1 replaces. The bisection is a diagnostic run:

- RF with `player_front_end.mtf_equaliser: inverse` (the S11 MTF removed up
  to the optical cut-off), decoded with `-m 0`
  ([`ntsc_round_trip_cav_inner_equalised.yaml`](../../tests/functional/projects/ntsc_round_trip_cav_inner_equalised.yaml)).

If that run passes and the normal run fails, the disagreement is between the
decoder's MTF compensation and S11. It is recorded as a decoder finding only
if S11 is also supported by the Figure 18 HFMI check and its sources.
Otherwise it is a model finding for Task 10.1.

**Limit of the bisection run (found in Task 7.5).** The equaliser is the
exact inverse only below 0.833·fc and tapers to zero by fc
([S12](disc-model/s12-player-front-end.md)). At 55 mm that is 10.9 to
13.09 MHz, which holds the FM upper sideband of the chroma (carrier plus
3.58 MHz: 11.7–12.5 MHz on the VITS). So at the inner radius the equalised
RF has lost the upper chroma sideband, and the run cannot test chroma.
Where every sideband lies below 0.833·fc·v the run is valid. For chroma at
55 mm the bisection is instead the carrier diagnostic, which has no MTF at
all: a failure that the carrier diagnostic reproduces is not caused by S11.

**ld-decode settings.** Disc baselines use `ld-decode --NTSC` with its
defaults. RF that carries no MTF needs `-m 0`: the carrier-diagnostic
baseline (no disc stages) and the diagnostic equaliser run. The carrier
diagnostic also checks that `-m 0` gives a flat channel; if F1 fails there,
the decoder settings are triaged before any disc baseline is judged. The
ld-decode command line is recorded with each result.

## Audio and EFM

The method of the [audio and EFM plan](ntsc-audio-and-efm-plan.md)'s
Phase 6. The comparators of plan Task 6.1 are written from this section:
[`scripts/audio_compare.py`](../../scripts/README.md) (AU1–AU7) and
`scripts/efm_compare.py` (EF1–EF5), run by `scripts/round_trip.py --audio`.
As for video, a refuted prediction is triaged, never fixed by moving the
disc model towards the decoder.

### Test material

The videosynth projects of plan Task 5.1, each NTSC CAV with the round
trip's VITS and VBI codes and no `laserdisc.channel` impairments. Their
media are generated into the build tree; the multitone WAV and the sector
image come from the seeded `scripts/audio_efm_test_media.py`.

`tests/functional/projects/ntsc_audio_efm_round_trip_videosynth.yaml`
(330 frames; ld-creator project `ntsc_audio_efm_round_trip.yaml`):

| Section | Frames | Analogue pair 0 (A1) | EFM audio, pair 1 (E1) | Used by |
|---------|--------|----------------------|------------------------|---------|
| LeadIn | 0–59 | silence | table of contents | — |
| Silence | 60–119 | both channels digital zero | digital silence (track 1's 2 s pause) | AU4, EF1–EF3 |
| ToneI | 120–149 | channel I: 1 kHz at −10 dBFS; channel II silent | 440 Hz and 3 kHz | AU1, AU3, AU5, AU6 |
| ToneII | 150–179 | the same with the channels swapped | 3 kHz and 440 Hz | AU1, AU3, AU5 |
| Sweep | 180–269 | 20 Hz–20 kHz linear sweep at −20 dBFS on both channels (videosynth sweeps linearly, which gives a flat spectrum) | a 20 kHz–20 Hz sweep and 1 kHz | AU2 |
| Multitone | 270–299 | the seeded multitone: 15 whole-hertz tones per channel, 31 Hz–19 kHz, interleaved between I and II, 100 kHz peak deviation | 250 Hz triangle and 7 kHz | AU2, AU5, AU7 |
| LeadOut | 300–329 | silence | lead-out subcode | — |

All of it is recorded at the run's levels with EFM: analogue −30 dB, EFM
−27 dB. The same video and WAV without `input.efm_path` gives the
analogue-only disc at −26 dB.

`tests/functional/projects/ntsc_efm_data_round_trip_videosynth.yaml`
(235 frames; ld-creator project `ntsc_efm_data_round_trip.yaml`): no
analogue audio, so the EFM-only level. `efm_data` with a 338-sector image,
addresses 152–489, each sector holding its own address in bytes 0–3:

| Section | Frames | EFM | Used by |
|---------|--------|-----|---------|
| LeadIn | 0–69 | table of contents, then Mode 0 sectors from address 0 | — |
| DataA | 70–129 | image sectors 152–301 | EF1, EF2, EF4 |
| DataGap | 130–144 | none (the stream stops and restarts) | the gap's sectors are listed, not scored |
| DataB | 145–204 | image sectors 340–489 (302–339 fall in the gap). Its first video frame of EFM (246 EFM frames) is the run-in after the restart, as the lead-in is for the start: EF2 counts its blocks apart, and EF5 and EF4 leave out its sections and its first three sectors, 340–342 | EF1, EF2, EF4 |
| LeadOut | 205–234 | lead-out | — |

### Alignment

- **Analogue.** With its CVBS output (the default), ld-decode writes the
  analogue audio as `<out>_audio_0.wav`: 48 kHz, 24-bit, synchronous to its
  video frames, as the CVBS specification requires. Truth and decode are
  then on the same sample grid, apart from a delay. Its whole-sample part
  is the peak of |cross-correlation| of the two files (whose sign is the
  polarity); its fraction is the slope of the multitone's phase to 15 kHz,
  and the decode is moved by it with an exact FFT shift. The delay is
  reported (AU7) beyond the decode's first frame, which the video pairing
  gives. No measurement depends on it.
- **EFM.** The decoded and truth t-value streams are aligned by a window
  of 1000 run lengths of the decode that matches the truth exactly and
  only once (digital silence repeats frame for frame apart from the
  subcode, so a window can match in more than one section), and extended
  back while the runs still match: the decoded runs before that are the
  decoder settling, reported. From there both are walked forward; where
  they differ, a banded edit distance (band ±8) over the next 64 runs
  finds the cheapest path to 32 runs that match again, so a slip (an
  inserted or lost run) costs one edit and does not misalign the rest.
  Where no such path exists, the next 1000-run window of the decode is
  found in the truth; the runs skipped are errors, unless the truth's
  stream restarts there (a data gap), when they are reported and not
  scored.
- **PCM and sectors.** decode-orc writes PCM with `zero_pad`, which
  anchors it to subcode Q absolute time 00:00:00, so the truth's and the
  decode's sample *n* are the same instant. It writes sectors at the
  position of their address. Neither is aligned by file offset.

### Measurements

The truth level is the WAV's. 100 % modulation is digital full scale at
low frequency ([A4](disc-model/a04-audio-subcarrier-modulator.md),
decision 1).

| # | Measurement | Method | Prediction | Threshold | Reason |
|---|-------------|--------|------------|-----------|--------|
| AU1 | Level | 1 kHz least-squares sinusoid, ratio decoded / truth per channel | −11.39 dB: ld-decode's full scale is 371 081 Hz of deviation (`lddecode/dsp.py`, `dsa_rescale_and_clip`), against 100 kHz for the truth | ±0.1 dB | The §8.3 t₁ tolerance (±1.5 µs) moves the 1 kHz gain by 0.03 dB; ±0.1 dB is three times that. The model's own error is ≤ −100 dB |
| AU2 | Frequency response | Sweep, decoded / truth, relative to 1 kHz | 0 dB | ±0.5 dB to 15 kHz; reported to 20 kHz | t₁ ± 1.5 µs gives ±0.17 dB at 15 kHz; a decoder's audio low-pass may act above 15 kHz |
| AU3 | THD+N | 1 kHz at −10 dBFS, residual after removing the fitted tone, 20 Hz–20 kHz | ≤ −100 dB from the disc (A4 budget; the S6 intermodulation lies outside the audio band after demodulation) | reported; flagged above −60 dB | 60 dB is the system's audio S/N (Isailović §1.9.1) |
| AU4 | Signal-to-noise ratio | Silence, rms 20 Hz–20 kHz unweighted, relative to 100 % | ≤ −100 dB from the ideal disc | reported; flagged above −60 dB | as AU3 |
| AU5 | Crosstalk | Tone on one channel, level in the other | No third-order PWM product falls in the other channel's ±150 kHz band (S6); ≤ −100 dB from the disc | reported; flagged above −60 dB | as AU3 |
| AU6 | Polarity | Sign of the AU1 fit | Positive (§8.2, decision 3). ld-decode negates its output in `_downscale_audio_to_output` | reported | Polarity is a convention; a sign error is reported, not failed |
| AU7 | Delay | Cross-correlation | — | reported | The truth is synchronous; ld-decode places audio by its line timing |
| EF1 | t-value error rate | (substitutions + insertions + deletions) / truth runs, over the aligned stream | 0 on the ideal disc | reported; judged through EF2 | The standard specifies BLER, not a run error rate |
| EF2 | BLER | `scripts/efm_compare.py`: the channel bits split into frames at the 24-bit sync (§14, two T11 runs), the 33 symbols 14-to-8 demodulated by the Figure 7 table, and an independent C1 (32, 28) syndrome check written from IEC 60908 §16 (each codeword the odd bytes of one frame and the even bytes of the next, ECMA-130 Figure C.4; parity un-inverted). A block is erroneous when its frame is missing, a symbol is not an EFM code, or a syndrome is not zero (§11.1.1). Erroneous blocks / blocks, in every 10 s (73 500 blocks) and over the run. The stream is split where video frames carry no t-values, and a run of more than 196 consecutive erroneous blocks (two sections) is reported as a span without EFM, not counted. The 246 frames after a restart (the truth's new stretch, or the decode's regained sync) are the run-in, counted apart (`RESTART_RUN_IN_FRAMES`: one video frame, about twice the worst relock, 21 frames, plus CIRC's 109). Before a stop (a data gap, or the stream's end), the erroneous blocks that run up to the decode's last frame slot are the run-out, counted apart: the decoder's slots run on past the truth's last frame (outliers plan Task 6.1) | 0 on the ideal disc | ≤ 3 × 10⁻² (recommended); ≤ 8 × 10⁻² (limit) | Amendment 2 §13.1.6 |
| EF3 | Digital audio | decode-orc on the decoded `.efm` against decode-orc on the truth `.efm`; every PCM sample, aligned by Q time (above) | identical | identical (every sample) | C2 corrects all errors at a BLER within §13.1.6. Both sides go through the same decoder, so a difference comes from the disc and ld-decode, not decode-orc |
| EF4 | Data sectors | As EF3, by sector address; each sector's user data against the image. A sector that decode-orc does not recover from the truth `.efm` either is listed, not scored: those the gap cuts. So is every sector whose section ends within the CIRC interleave's reach of a stop of the truth's stream (a data gap, or its end), the run-out (`INTERLEAVE_REACH_FRAMES`). The reach is 2 + 27 × 4 + 1 = 111 EFM frames: the encoder's first delay section delays one group of words by 2 frames, the second delays the 28 symbols by 0 to 27 × D frames with D = 4, and the third every alternate byte by 1 (IEC 60908 §16, ECMA-130 Annex C). Part of such a sector's data is recorded after the stop, so the de-interleave has it only through C2's erasure correction, in the truth's decode as in any other. On this run the sectors in reach (301 before the gap, 563 and 564 at the end) are not recovered from the truth either. So are the run-in's three sectors, the first the truth recovers after the gap | identical | identical | as EF3 |
| EF5 | Subcode | Each decoded section's Q block (bit Q of symbols 2–97, CRC x¹⁶ + x¹² + x⁵ + 1 checked, §17.5) against the truth's, in order: none may fail its CRC, differ, or be missing between the first and last matched. The run-in's sections (the truth's Q blocks there), and a decoded CRC failure just before them, are left out | identical | 100 % | Codes are digital |
| AV1 | Video with audio and EFM | L1–P1 as an A/B against the same disc without audio and EFM | no change beyond each measurement's threshold | each video threshold | The subcarriers and EFM move the carrier's edges symmetrically (S6), which an FM demodulator ignores to first order |

A decode-orc failure (EF3, EF4) is triaged separately from ld-decode's
(decision 6): the same `.efm` through the independent C1 check (EF2)
shows which tool is responsible. decode-orc is pinned in `flake.lock` and
its `orc-cli` is on the dev shell's `PATH`; EF3 and EF4 are skipped when it
is absent.

**Comparator checks** (plan Task 6.1), run before any disc: the truth WAV
against itself is confirmed and at +0.5 dB refuted (AU1); the truth `.efm`
has no erroneous block, and with one t-value in 10³ changed (at seeded
random places, so that clean 1000-run windows remain to align on) BLER is
above zero and EF1 counts every change.

### CX

The method of the audio and EFM plan's Task 7.2. CX compression (A2) is
the programme maker's option (§8.4). A decoding player expands it, and
ld-decode does not: its analogue audio is the recorded signal. So the truth
of a CX run is **A2's output**, the compressed programme, read from the
run's `audio_compressor` tap. The uncompressed WAV is the reference for
the expansion check.

**Test material.** `tests/functional/projects/ntsc_cx_round_trip_videosynth.yaml`
(330 frames) has the audio programme's sections, frame for frame, on
pair 0. It has no EFM, and a programme status code that says CX on (8DC…,
Appendix C) on every programme-area frame. Its levels sit 10–30 dB below
the audio programme's, so that the compressed programme stays inside the
§8.1 ±150 kHz:

| Section | Analogue pair 0 | Recorded after A2 |
|---------|-----------------|-------------------|
| ToneI, ToneII | 1 kHz at −30 dBFS | about −15 dB once settled; the 1 s tones are still settling on the 2 s integrator |
| Sweep | 20 Hz–20 kHz at −40 dBFS | about −22 dB |
| Multitone | the seeded multitone, 20 dB down (`audio_cx_multitone.wav`) | about +18 dB of gain |

**Runs.** `cx_carrier` and `cx_cav_inner` record it with A2 on, at
−26 dB. `cx_off_carrier` and `cx_off_cav_inner` record the same programme
with A2 off; there the status code disagrees with the audio, by design.
AU1–AU7 are measured against each run's own recorded programme. For the
A2-off runs that is the WAV itself, since the tap then holds A1's samples.
AU3 fits a tone of constant amplitude. A compressed tone that is still
settling on A2's 2 s integrator leaves its envelope in the residual, so
the CX section reports the recorded programme's own AU3 beside the
decode's.

| # | Measurement | Method | Prediction | Threshold | Reason |
|---|-------------|--------|------------|-----------|--------|
| CX0 | Programme status code | The truth video's biphase code on line 16 of frame 100: "DC" in bits 19–12 is CX on, "BA" off | CX on; agrees with `audio_compressor.enabled` on the A2-on runs | reported | It comes from videosynth, so it is a consistency check of the inputs (A2 note, open items) |
| CX1 | No expansion | The ToneI/II level of ld-decode's output against the uncompressed WAV, minus A2's own gain there (the tap against the WAV) | 0 dB: ld-decode applies no CX expansion, so its output follows the recorded programme. Together with AU1 against the recorded programme | ±0.1 dB (AU1's) | Plan Task 7.2: any expansion ld-decode applies is a finding |
| AV1 | Video with A2 on | L1–P1 of the A2-on disc as an A/B against the A2-off disc | no change beyond each threshold | each video threshold | A2 changes only the subcarriers' modulation |

### Impairments and tolerances with audio and EFM

The method of the audio and EFM plan's Tasks 8.1 and 8.2
(`scripts/round_trip.py --audio-impairments --audio-tolerance`). Every run
records the audio programme (analogue audio at −30 dB with EFM audio at
−27 dB, unless named) and is an A/B against the same programme without the
one change, so ld-decode's own offsets on the ideal disc (findings A1, A2)
cancel:

- **AU1** is judged by its change (±0.1 dB) and **AU2** by its change at
  each point to 15 kHz (±0.5 dB);
- **AU3–AU5** are reported, before and after. For AU4 the noise **added**
  is the power difference;
- **EF2** is judged absolutely, against the recommended 3 × 10⁻² of
  Amendment 2 §13.1.6, and compared with its 8 × 10⁻² limit; **EF3** and
  **EF5** as on the baselines;
- the **video** A/B is reported, not judged: the video plan judges the
  impairments' effect on the video (Phases 8–10).

**Impairments (Task 8.1)**, at the settings of the video plan's sweep
points, on the inner CAV disc unless named:

| Run | Setting | Against | Prediction |
|-----|---------|---------|------------|
| `audio_efm_cav_inner_noise` | surface noise 54.8 dB CNR, the §12.2.2 limit of the video SNR at 55 mm | the ideal disc | AU4 added −57.4 dB on I and II (below). BLER reported |
| `audio_efm_clv_noise` | CLV 10.1 m/s, surface noise 55.4 dB CNR (its §12.2.2 limit) | the ideal CLV disc | AU4 added −57.9 dB on I and II |
| `audio_efm_cav_inner_time_base_30hz` | time-base error 9.9 µs p-p at 30 Hz (the §4.19.1 limit, video plan Task 8.1) | the ideal disc | A decoder on the nominal clock: a 30 Hz tone of fa·π·f·(p-p) = 2147 Hz (I) and 2624 Hz (II) of deviation, AU4 −33.4 and −31.6 dB. A decoder that follows the time base: no change |
| `audio_efm_cav_inner_time_base_120hz` | 0.62 µs p-p at 120 Hz | the ideal disc | As above: 538 and 657 Hz, AU4 −45.4 and −43.6 dB, or no change |
| `audio_efm_cav_inner_pits` | 0.8 µm pits, 45° walls, linear readout | the ideal disc | No change in the audio beyond the thresholds: the subcarriers are FM, and the pit geometry changes only their read level |
| `audio_efm_cav_inner_crosstalk` | as `_pits`, adjacent tracks recorded | `_pits` | No change: the neighbours carry the same programme one frame earlier and later, so on silence and on the tones their subcarriers sit at the same frequencies as the followed track's |
| `audio_efm_cav_inner_phase_pit_0p8` | 0.8 µm pits, phase-pit readout | `_pits` | The phase-pit readout's replica of the video below the carrier ([U8](ld-decode-findings.md#u8-chroma-level-with-phase-pits-plan-task-101)) falls in the subcarrier and EFM bands: AU4 and BLER may rise; reported |
| `audio_efm_cav_inner_phase_pit_0p4` | 0.4 µm production pits, phase-pit readout | the ideal disc | As above |

The noise prediction is `rf_analysis.predicted_audio_noise_db`: the
subcarrier's amplitude in the read RF, (2/π)·10^(L/20)·H(fa/v) with L the
recorded level and H the reference readout (as the video SNR prediction
reads the carrier); the surface noise's density at fa ± f
(`surface_noise_density`); the frequency noise f²·[S(fa + f) + S(fa − f)]/A²
de-emphasised by 1/|1 + jωt₁|² and integrated over 20 Hz–20 kHz; against a
100 % sine's rms, (100 kHz)/√2. It holds while the subcarrier's CNR in its
±150 kHz band is above the FM threshold (about 15 dB here). The disc speed
is the speed in the middle of the Silence section. The reference
demodulator, which has no floor of its own at this level, should read the
prediction; ld-decode should read it too where its own floor is well below.

**Tolerance sweep (Task 8.2)**, each key at both edges of its IEC
tolerance on the inner CAV disc, against the nominal settings:

| Key | Edges | Prediction |
|-----|-------|------------|
| `recording_signal_combiner.analogue_level_db`, with EFM (§13.4) | −31, −29 | AU1, AU2 unchanged (FM). Where the AU4 floor is additive interference at the subcarrier, it moves by minus the level change: +1 dB at −31 |
| `recording_signal_combiner.analogue_level_db`, without EFM (§7.2.2) | −27, −25 | As above, against the analogue-only disc |
| `recording_signal_combiner.efm_level_db` (§13.1.5) | −28, −26 | Audio: AU4 follows the EFM where EFM sets the floor (S6 note). BLER within 3 × 10⁻²; EF3 identical |
| `audio_pre_emphasis.t1_us` (§8.3, Figure 5: ±1.5 µs) | 73.5, 76.5 | ld-decode de-emphasises at 75 µs, so AU1 moves by −0.031 / +0.032 dB and AU2 (re 1 kHz) by −0.141 / +0.137 dB at 15 kHz and −0.142 / +0.138 dB at 20 kHz |
| `efm_signal_shaper.high_pass_t1_us` (Figure 24) | 70, 80 | Audio unchanged. BLER within 3 × 10⁻²; EF3 identical |
| `efm_signal_shaper.pre_emphasis_t2_us` (Figure 24) | 4.9, 5.1 | As above |
| `efm_signal_shaper.pre_emphasis_t3_ns` (Figure 24) | 312, 324 | As above |
| `efm_signal_shaper.low_pass_cutoff_mhz` (§13.1.2, derived) | 1.7497, 1.7578 | As above. At the edges 1.75 MHz reads −3.02 and −2.50 dB, and 2 MHz −28.00 and −26.93 dB; every §13.1.2 point the nominal network meets stays inside its limit (E2 note, "Cutoff tolerance") |

S6 sets the EFM gain from the reference digital silence through the
nominal filters, so a Figure 24 or cutoff edge also moves the recorded EFM
level slightly; that is part of the edge.

### Audio and EFM levels on real captures

The method of the audio and EFM plan's Task 8.3, under the real-disc
plan's rule that the prediction comes first. `scripts/audio_efm_levels.py`
measures any 40 MSPS RF the same way: the carrier's envelope at blanking,
line-locked as `vits_measure.py rf` does; each subcarrier's power within
±150 kHz, less the background between them, relative to it; the EFM's
density over 400–500 kHz in 30 kHz (Figure 25); the background between the
subcarriers; and the two products of the subcarriers that do not move with
the video carrier, 2f_I − f_II (1.789 MHz) and 2f_II − f_I (3.324 MHz). The
levels are of the RF as read, so they include the readout's and the
player's transfer at the subcarrier against the carrier.

**Captures** (catalogue labels; 40 frames each, cut with `ld-cut`, paths in
the untracked `build/captures/manifest.yaml`):

| Excerpt | Player | File frames | Radius | Carries | SHA-256 (first 12) |
|---------|--------|-------------|--------|---------|--------------------|
| GGV1069 side 1, 2019, inner | LD-V4300D unit 1 | 300–339 | 55 mm | analogue audio, no EFM | `f9393e52a427` |
| GGV1069 side 1, 2019, middle | LD-V4300D unit 1 | 12000–12039 | 74.6 mm | as above | `435b4c8e8383` |
| GGV1069 side 1, 2019, outer | LD-V4300D unit 1 | 25000–25039 | 96.3 mm | as above | `d6b8257a2083` |
| GGV1069 side 1, 2019, inner | LD-V4400 | 300–339 | 55 mm | as above | `8f6b74775c4f` |
| Checking Dolby Surround side 1 (CAV) | LD-V4300D unit 1 | 1000–1039 | about 56.7 mm | analogue audio and EFM | `bb3eb65e4e6a` |
| Bambi side 1 (CLV) | LD-V4300D unit 1 | 1000–1039 | about 56.6 mm | analogue audio and EFM | `142ec5bac9e9` |
| Cinderella side 1 (CLV) | LD-V4300D unit 1 | 1000–1039 | about 56.6 mm | analogue audio and EFM | `d7ff8cec5e24` |

Whether each carries EFM was confirmed from the spectrum before anything
was measured: on GGV1069 the 0.3–1.2 MHz band is within 5 dB of the gap
between the subcarriers, on the other three 25 dB above it. So GGV1069
records its subcarriers at −26 dB (§7.2.2) and the other three at −30 dB
with EFM at −27 dB (§13.4, §13.1.5). The radii of the last three assume a
programme area starting near 55 mm, one track of 1.6667 µm per frame (CAV)
and 10.1 m/s (CLV).

**Prediction.** ld-creator's RF of the audio programme's Silence section
(frames 62–101) at each excerpt's radius and format, through the IEC
reference readout and front end and the Domesday Duplicator profile
(`build/audio_levels_model/`), measured by the same script:

| Quantity | CAV 55 mm, −26 dB | CAV 74.6 mm, −26 dB | CAV 96.3 mm, −26 dB | CAV 56.7 mm, with EFM | CLV 56.6 mm, with EFM |
|---|---|---|---|---|---|
| Subcarrier I re carrier | −14.38 dB | −19.55 dB | −21.82 dB | −19.09 dB | −17.72 dB |
| Subcarrier II re carrier | −15.20 dB | −20.17 dB | −22.34 dB | −19.89 dB | −18.57 dB |
| EFM, 400–500 kHz in 30 kHz, re carrier | — | — | — | −17.73 dB | −16.25 dB |
| Product 2f_I − f_II re carrier | −70.7 dB | −76.0 dB | −78.4 dB | under the EFM | under the EFM |
| Product 2f_II − f_I re carrier | below −69 dB | below −74 dB | below −76 dB | −59.1 dB | −57.9 dB |

The read level is the recorded level plus the readout's transfer ratio
H(fa/v)/H(8.1 MHz/v) (+11.24 dB for I at 55 mm, +6.06 dB at 74.6 mm,
+3.78 dB at 96.3 mm, `rf_analysis.readout_transfer_spatial`) plus 0.4 dB
from the Domesday Duplicator's response at 2.3 MHz against 8.1 MHz, the
same at every radius. With EFM the 2f_II − f_I line is EFM's own product
with the subcarriers.

**What a difference can come from.** The recorded levels have a ±1 dB
tolerance. The real player's readout differs from the reference optics:
through the IEC chain GGV1069 matched 0.5–0.6 µm phase pits within about
0.3 dB ([findings](ld-decode-findings.md#through-the-iec-chain-without-compensation)).
A radius error of 1 mm moves the I prediction by about 0.25 dB near 55 mm.
A difference within ±1.5 dB is therefore within the standard; a larger one
needs an explanation or a `calibrated` register row naming the excerpt and
the fit. The products and the background are recorded as data (the
background on a real disc is its noise, which the model's ideal disc does
not carry).

## Dropouts

How a round trip of a disc with defects ([S9 note, "Disc defects"](disc-model/s09-disc-replicator.md))
is judged (HLD open-points plan Task 3.1). There are three parts:

- the decoder's dropout list against the truth ld-creator writes;
- the effect of the defects on the measurements above;
- their effect on the audio and EFM.

The comparator is
[`scripts/dropout_compare.py`](../../scripts/README.md). `round_trip.py`
runs it on every run whose RF has a truth file beside it.

### Test material

- **The committed pair** `ntsc_round_trip_cav_inner_dropouts.yaml`. This is
  the CAV 55 mm baseline with the defects of the survey's median capture.
  Spots are at 10 per cm²; every other key is the S9 default: a
  reflectivity loss of depth 0.75–1, with sizes of 1–50 µm on the
  exponential law with b = 0.25 per µm.
- **The sweep** (`--sweep`, the `sweep_dropouts_*` points). Each point is
  judged against the ideal disc at the same radius. Spots are at 100 per
  cm², about one dropout a frame at 55 mm, unless a row says otherwise.

  | Points | What changes |
  |---|---|
  | `depth_0p5`, `_0p75`, `_0p9`, `_1` | Every spot of depth 0.5, 0.75, 0.9 or 1 (a reflectivity loss) |
  | `modulation` | Every spot a modulation loss (`modulation_share` 1) |
  | `size_20`, `_200`, `_950` | Spots of 20–21, 200–210 and 950–998 µm, at 50, 5 and 1 per cm² (about one dropout a frame). 998 µm is 96 µs at 10.36 m/s, the run's slowest speed: just inside §12.2.1's 100 µs |
  | `beyond_bound` | No spots. Defocused defects of 1.5–1.6 mm at 1 per cm², 0.2–0.3 mm from the layer: over 150 µs, with `allow_out_of_tolerance` |
  | `density_1p3`, `_70`, `_1400`, `_4600` | Spots at the survey's cleanest capture with spots (1.3 per cm²), its 90th percentile (70), and the densities that give about 15 and 50 dropouts a frame at 55 mm, US 4,500,392's two figures |
  | `scratches_across`, `_along` | No spots. 1 000 scratches 1–5 mm long at 80–90° and at 5–10° to the track |
  | `145mm`, `clv` | Spots at 100 per cm² on the CAV 145 mm and CLV baselines |

- **The audio and EFM disc** (`--audio-dropouts`). This is the audio
  programme with analogue audio and EFM. Each run is judged against the
  same disc without defects:

  | Run | Defects | The capture it stands for |
  |---|---|---|
  | `audio_efm_cav_inner_dropouts` | Spots at 10 per cm² | The survey's median |
  | `audio_efm_cav_inner_dropouts_dense` | Spots at 160 per cm² | Dragon's Lair 1983 disc A |
  | `audio_efm_cav_inner_dropouts_rot` | Spots at 3 800 per cm² | MACH3 disc E (rot) |
  | `audio_efm_clv_dropouts_defocused` | Spots at 7.4 per cm². Defocused defects of 30–120 µm, 0.05–0.15 mm from the layer, at 3.5 per cm² | Bambi side 1: its spots, and its 0.92 dropouts a frame |

  Bambi's defocused defects are set from its rate of dropouts, not from
  the survey's 200 per cm². The survey counts each defect once over the
  band of tracks it scanned, about 50 µm (30 revolutions). For defects much
  wider than that band, that count overstates the density on the disc.

### Alignment

- **The truth.** `<rf name>.dropouts.meta` holds rows of the input CVBS's
  frames and 4fsc samples, in cutting time (S9 note, "The truth").
- **The decode.** ld-decode writes `<decode>.dropouts.meta` in the same
  schema, on its own frames. Its samples are on the same 4fsc grid after
  its time-base correction. Each decoded frame is carried to the truth
  frame the comparator paired it with ([Frames](#frames)).
- **Merging.** Rows that touch are merged into one dropout. The truth
  splits a dropout at frame boundaries, and ld-decode splits one at line
  boundaries.
- **What is scored.** Only truth dropouts in paired frames are scored.
- **The tolerance on a dropout's ends** has three parts:
  - **0.5 µs** covers the truth's rounding to whole samples, the response
    of the FM demodulator and video filters (the 4.2 MHz low-pass alone
    takes about 0.25 µs from 10 % to 90 %), and the decoder's line-locking.
  - **The defects' edge** at the run's slowest speed. For spots and
    scratches this is the §11 spot's first-zero diameter, 1.22·λ/NA =
    1.9 µm (0.19 µs at 55 mm). For defocused defects it is 1.374 footprint
    radii at the largest distance.
  - **The decode's worst 0H error** against the truth (T1). This is what the
    run's time-base error leaves after the decoder's line-locking. The truth
    is in cutting time, and the decoder's time-base correction takes the
    decode there too.

### Measurements

| # | Measurement | Method | Threshold | Reason for the threshold |
|---|-------------|--------|-----------|--------------------------|
| DO1 | Hits, misses and false alarms, by depth and by length | A truth dropout is hit when a decoded dropout overlaps it widened by the tolerance. A decoded dropout that overlaps no widened truth dropout is a false alarm. The rate is also given for the reference's decode, the same disc without defects | reported | The model sets no detection threshold for a loss that leaves part of the carrier. Whether a decoder should mark it is its own choice |
| DO2 | A carrier lost whole is detected | DO1 on dropouts of 0.5 µs or more, on runs whose every defect removes the carrier: every one a modulation loss, or of depth 1 | every one hit | With no carrier, the FM demodulator has nothing to follow, so a decoder that marks dropouts must mark these. Below 0.5 µs the 1.9 µm spot leaves part of the carrier |
| DO3 | Start and end error | The first matched decoded start minus the truth's start, and the last matched decoded end minus the truth's end, by depth and by length, with the share within the tolerance | reported | How far a decoder widens a dropout, for its concealment, is its own choice |
| DO4 | The line control | The rms of the decode minus the reference's decode over each active line's picture (11–61.5 µs). Lines that a truth dropout touches, and one line either side, are kept apart from the rest | Untouched lines within ±1 IRE (L1's threshold); touched lines reported | Away from its defects, the RF is the reference's except for the capture's gain, which follows each run's extremes. An FM demodulator does not see gain |
| AB | The measurements above (L1–T2) | The A/B of the other runs, over the frames no dropout touches (with DO4's margin). Touched frames are reported | As each metric | As DO4 |
| DO5 | Analogue audio clicks | Each channel of the decode is scaled to the truth by least squares. The residual's peak within ±2 ms of each defect is compared with its rms more than 5 ms from every defect. A click is a peak 20 dB or more above that rms. Where no sample is 5 ms from every defect there is no floor: the peaks are given and no click is counted. The reference's decode is measured at the same times | reported | The model gives no level for the subcarriers' disturbance (below) |
| DO6 | EFM against the defects | The errored blocks the defects add (EF2 of the run minus EF2 of its reference), against the bound Σ(1 + ⌈ℓ/T⌉). T = 136 µs is one C1 block, 588 channel bits at 4.3218 Mbit/s. BLER is judged against §13.1.6, and EF3 and EF5 as on every EFM run | As [Impairments and tolerances with audio and EFM](#impairments-and-tolerances-with-audio-and-efm) | — |

A defect can flatten a decoded line where a measurement needs a signal,
such as a burst clipped to one code. A paired frame whose measurements
cannot be made is recorded as unmeasured, with the error, and adds no
values. An unmeasured frame refutes a baseline and any A/B that compares
it; touched frames are only reported.

The comparator's own check (Task 3.1 acceptance) is a decode that marks
exactly the truth's runs: it scores every dropout a hit, with no misses,
no false alarms and zero errors. The truth moved by more than twice the
tolerance, with each dropout clear of its neighbours, scores every dropout
a miss.

### Predictions

Written 2026-12-07, before the runs.

The RF is noise-free. A reflectivity loss scales the whole readout by g:
the mean photocurrent and the carrier both. Its consequences:

- **Within the defect, the carrier keeps 1 − δ of its amplitude.** An FM
  demodulator does not see amplitude, so the picture there is recovered
  whatever δ is below 1.
- **At each edge, the mean photocurrent steps by δ of its level.** That is
  larger than the carrier. At a spot's speed the edge takes about 0.19 µs,
  so the step has energy in the carrier band and disturbs the demodulator
  for about the edge's length.
- **ld-decode marks a sample when its demodulator leaves the video range,
  or its RF high-pass leaves ±3σ.** It widens each run it finds by
  8 samples before and 4 after (0.2 and 0.1 µs at 40 MHz), and its end by
  a further 0.7 of the run's length, up to 12 µs
  (`field.py`, `build_errlist`).

The predictions:

1. **DO2 confirmed** on `sweep_dropouts_modulation` and
   `sweep_dropouts_depth_1`. The carrier is gone, so the demodulator
   leaves its range.
2. **Spots and scratches of depth below 1:**
   - each edge is detected, as a short run there;
   - a spot short against the widening is detected whole;
   - the middle of a long one is not detected;
   - hits fall with depth across `depth_0p5` to `_0p9`, and with length
     beyond a few µs;
   - on touched lines, the picture changes only at the edges.
3. **Defocused defects:** their edges take 10 µs or more, which puts no
   energy in the carrier band. They are missed, and their lines' picture
   is unchanged: DO4's touched lines are within ±1 IRE too.
4. **DO3:**
   - starts lie within the tolerance, early by up to 0.2 µs;
   - ends are late by 0.1 µs plus up to 0.7 of the length detected, so
     ends beyond the tolerance are ld-decode's widening, not an error of
     place.
5. **DO4 confirmed on every run,** with untouched lines' rms below
   0.1 IRE.
6. **False alarms per frame equal the reference's decode's.** ld-decode
   marks none on the CAV 55 mm baseline.
7. **The A/B over untouched frames is confirmed.** At 4 600 per cm² every
   frame is touched, so it has no frames and is not judged; DO4 still is.
8. **Audio (DO5):**
   - the subcarriers are FM too, so a loss of depth below 1 leaves them
     readable;
   - each edge's step passes the 2.3 and 2.8 MHz band-passes as a burst;
   - clicks are expected at some defects, more often the deeper the loss.
     The model gives no figure, so the count is reported;
   - the reference's decode has none at those times.
9. **EFM (DO6):**
   - each defect's step, δ of the mean level, lands in the EFM band (below
     1.75 MHz) far above the EFM's −27 dB. The slicer errs for the step's
     settling, so every defect met during the EFM errs one block or more,
     and the added blocks are at most DO6's bound;
   - the median density (about 0.11 dropouts a frame at 55 mm) adds a BLER
     of about 10⁻³;
   - 160 per cm² (about 1.8 a frame) adds about 1 × 10⁻²;
   - 3 800 per cm² (about 42 a frame) adds 0.2–0.3. That is beyond
     §13.1.6's 8 × 10⁻², and decode-orc's PCM differs (EF3 refuted);
   - the Bambi run (0.9 a frame, defocused ones up to about 20 µs long)
     adds about 5 × 10⁻³.
10. **P3:**
    - the captures' BLER is 3.1 × 10⁻⁴ to 7.0 × 10⁻² at 0.011–0.92
      dropouts a frame
      ([Levels, BLER and products on real discs](#results-outliers-plan-phase-3)).
      At those rates the model adds 10⁻⁴ to 10⁻²;
    - that covers Cinderella (2.5 × 10⁻³ at 0.011 a frame, its first
      minute) only partly. It covers Bambi (1.0–14 × 10⁻³ at 0.92 a
      frame);
    - it does not cover Dolby's 1.1–1.8 × 10⁻² at 0.23 a frame, or the
      Highlander opening's 7.0 × 10⁻² at 0.032 a frame. Their errors then
      come from something else: the player, or defects the survey does not
      see (shallower than its 0.2 threshold).

## Playback events

How a round trip of a disc read with track jumps, a still frame, a start
at any angle, or across the lead-in and lead-out is judged
([playback-events plan](playback-events-plan.md), Task 2.1, decision D6).
The decode is judged against what the player read, not against the
input's order. The comparator is
[`scripts/playback_compare.py`](../../scripts/README.md), run by
`round_trip.py --playback`. Like the rest of the round trip, it reads
ld-decode's output files only.

### Test material

`round_trip.py` writes each mode of play as a list of jumps in
`playback_mechanics.playback` (D1; `playback_block`). Every run with
events plays 40 fields forward from its start before them, so that the
decoder has settled. ld-decode leaves out the first 2 frames of every
baseline. Its chroma DG servo makes its one change about 15 frames after
its start, its log shows; before it, the chroma phase differs by 2.5–3°
(the trial run, in [Results](#playback-events-playback-events-plan-task-22)).
Fields are counted from the playback's start, and each run's length is a
whole number of frames. *T* is the field period.

| Run | Disc | Programme | What the player does |
|-----|------|-----------|----------------------|
| `still` | CAV 55 mm | round trip | from frame 38; still on frame 58 for 42 fields (a jump back 1 at field 42, then every 2 fields); then forward. 94 fields |
| `step_forward` | CAV 55 mm | round trip | from frame 38; frames 58–62 held 8 fields each, stepping forward; then forward. 92 fields |
| `step_back` | CAV 55 mm | round trip | from frame 38; frames 58 down to 54 held 8 fields each, stepping back (a jump back 2 at each step); then forward. 92 fields |
| `slow_half` | CAV 55 mm | round trip | from frame 38; ×½: a jump back 1 every 4 fields from field 42, 10 times; then forward. 92 fields |
| `fast_3` | CAV 55 mm | round trip | from frame 38; ×3: a jump of 2 every 2 fields from field 40, 10 times; then forward. 72 fields |
| `reverse_1` | CAV 55 mm | round trip | from frame 56; ×1 reverse: a jump back 2 every 2 fields from field 42, 20 times, frames 75 down to 56; then forward. 94 fields |
| `picture_stop` | CAV 55 mm | lead-in and lead-out (CAV) | from frame 19; forward to the picture stop frame (39, §10.1.4) and still on it from field 40 to the end. 64 fields |
| `skip_forward`, `clv_skip_forward` | CAV 55 mm; CLV | round trip | from frame 38; an unintended jump of 3 tracks at 40.37 *T* (line 97 of field 1, frame 58), mid-field. 92 fields |
| `skip_back`, `clv_skip_back` | CAV 55 mm; CLV | round trip | as above, back 3 tracks |
| `sticking`, `clv_sticking` | CAV 55 mm; CLV | round trip | from frame 38; an unintended jump back 1 track at 40.37 *T*, then every revolution, 10 times in all. 92 fields |
| `random_start` | CAV 55 mm | round trip | from a seeded random frame (52–60), field (1 or 2) and offset (0 to *T*): the spot lands at any angle. No jump. 64 fields |
| `lead_in`, `clv_lead_in` | CAV; CLV | lead-in and lead-out | from frame 0: 10 frames of lead-in, then 14 of programme. No jump. 48 fields |
| `lead_out`, `clv_lead_out` | CAV; CLV | lead-in and lead-out | from frame 56: 14 frames of programme, then 10 of lead-out. No jump. 48 fields |
| `audio_skips` (reference `audio_forward`, frames 104–155 read forward) | CAV 55 mm | audio, with analogue audio and EFM | from frame 108; a jump of 3 at 40.37 *T* (frame 128 to 131, the 1 kHz tone on channel I); still on frame 140 for 8 fields from field 58; a jump back 5 at 78.37 *T*; forward into the tone on channel II. 100 fields |

- **The programmes.** The round trip is this document's
  [Test material](#test-material). The lead-in and lead-out programmes
  are `scripts/projects/ntsc_{cav,clv}_lead_in_out_videosynth.yaml`
  (playback-events plan Task 1.8): 10 frames of lead-in, 60 of programme
  (frames 10–69) in two chapters with a picture stop at frame 39 (CAV),
  and 10 of lead-out, each area with its §10.1 and §10.2 codes. Their
  programme starts at 55 mm. The audio programme is
  [Audio and EFM](#audio-and-efm)'s.
- **The discs** are the baselines' ideal discs. The lead-in and lead-out
  discs start 10 tracks inside 55 mm, so that the programme starts there
  (`disc_cutter.first_programme_frame` 10, `last_programme_frame` 69; the
  ten frames of lead-out are allowed out of §4.14's tolerance).
- **The references.** Each run's reference is a forward read of the same
  programme on the same disc: the baseline (`cav_inner`, `clv`), the
  lead-in and lead-out disc without `playback` (`lead_cav_forward`,
  `lead_clv_forward`), or `audio_forward`.

### Alignment

- **The truth.** `<rf name>.playback.json` lists the fields the spot read,
  in order, each with its input frame, its field and whether it was read
  whole ([RF output](../../docs/reference/rf-output.md#the-playback-truth)).
  A field a jump cuts appears twice, as two partial reads. Each read's
  identity is the input truth's VBI on that field's lines: the biphase
  codes on lines 16–18 (field 1) or 279–281 (field 2), and the FM code on
  line 10 or 273. Reads of frames with the same codes (the lead-in's, the
  lead-out's) share an identity.
- **The decode's fields.** Each decoded frame holds two fields in its
  order: lines 1–262 and 264–525 (line 263 is shared and left out). A
  decoded field's identity is its codes, read as the truth's. A code that
  does not decode matches any value, but at least one code must match.
  Its parity is the field whose test signals it carries. Line 20 of the
  field (the NTC-7 composite signal of field 1) and the line 263 lines
  later (the combination signal of field 2) are compared with both of the
  truth's, and the nearer gives the parity. A decoded field whose codes
  match no read of the truth is unidentified.
- **Pairing.** The two sequences are aligned by the edit distance in which:
  - a whole read is paired with a decoded field of the same identity and
    parity at no cost;
  - a whole read left out costs 1 (a missing field), and so does a decoded
    field left out (an invented field);
  - a partial read is paired with any decoded field, or left out, at no
    cost.

  The judged span runs from the first whole read paired to the last. The
  reads before it and after it are the decoder's start and end, reported,
  as the lead-in frames before the first decoded frame are on a forward
  read ([Frames](#frames)).
- **The reference decode.** Each paired programme read is compared with
  the same field of the reference's decode, paired with the truth as on a
  forward read.

### Measurements

| # | Measurement | Method | Threshold | Reason for the threshold |
|---|-------------|--------|-----------|--------------------------|
| J1 | Field sequence | Within the judged span: the whole reads paired, over the whole reads; and the decoded fields left out (invented). Each missing and invented field is listed with its place. The reads before and after the span are reported | 100 % paired; none invented | Every whole field the player read is a complete field on the RF, with its sync and codes. A decoder that keeps the fields it finds must output each one |
| J2 | Whole-field content | L1–P1 on each paired whole programme read from the first splice on, against the same field of the reference's decode, on the field's own lines (field 1: lines 19 and 20; field 2: 282 and 283; the normal-sync and active lines of the field). The reads before the first splice are a forward read, which the baselines judge; on a run without a splice J2 is not judged. A measurement whose line no read carries is not judged | Each measurement's own threshold | Away from a splice, the RF of a whole field is the forward read's, apart from the state the readout's and decoder's filters carry across the splice |
| J3 | Recovery | For each splice, the lines from the splice (its `to` line; line 1 of the field after a commanded jump) until 10 lines in a row are each within 1 IRE rms of the reference's decode over the active line (11–61.5 µs, DO4's test). Each decoded line *L* is compared with line *L* + (`to.line` − `from.line`) of the field read after the splice, the lines carried on in sequence, and with line *L*, each line placed at its own number in the picture; it is recovered if it matches either, and the placement is reported. The two differ only on CLV, where a jump makes the field shorter or longer. The search runs to the end of the next whole field | reported | No source says how fast a decoder should recover from a splice |
| J4 | VBI | V1–V3 on each paired whole read, against the input truth, on the field's own lines: picture numbers, picture stop, chapter numbers, lead-in and lead-out codes, the FM code and the white flag | 100 % correct | Codes are digital (V1–V3) |
| J5 | Analogue audio | The decode's `<decode>_audio_0.wav` against `<rf name>.played.wav`. The decode's audio is synchronous to its frames, so it has one delay: the peak of the cross-correlation summed over the segments, within ±2 ms of where the first decoded field's read places the decode. A tone repeats, so of the peaks within 1 % of the highest, the nearest to that place is taken. Each segment is then placed within ±2 samples of that delay. Within each segment, away from its ends by 5 ms (DO5's distance), each channel with signal (rms above −40 dBFS) is fitted to the played audio by least squares. The fitted gain is judged against AU1's, and the residual is reported. Within 5 ms of each splice, the residual's peak is reported against the segment's residual rms | AU1's: ±0.1 dB of −11.39 dB; the residual flagged above −60 dB (AU3) | Away from the splices, a segment's audio is a forward read's |
| J6 | EFM | The decoded `.efm` against `<rf name>.played.efm`. Each segment's t-values are found in the decode by a window of 1000 runs, searching onwards from the previous segment's, and the decode is cut there. EF2 is counted over the cut stream. As at a data gap, the run-in after each splice (one video frame of EFM frames, `RESTART_RUN_IN_FRAMES`) and the run-out of erroneous blocks before it are counted apart; this covers the CIRC interleave's reach, 111 frames (HLD open-points plan, D7). EF1 and EF5 are reported. decode-orc decodes the decoded `.efm`, and the played EFM placed beside a CVBS file of the same frames, to PCM. The two are compared sample for sample by Q address, except about each segment's first and last complete section in the played EFM: from the interleave's reach (2 sections) and the partial section before the first to the run-in after it, and from the reach before the last to the reach after it, where decode-orc's output follows on at the next addresses until a Q block places it again. The decode's start and end are left out the same way | BLER within §13.1.6 (EF2's); PCM identical outside the windows | EF2 and EF3. Away from the splices a segment's EFM is a forward read's; the run-in covers the decoder's relock (21 EFM frames at most, [E1](ld-decode-findings.md#e1-relock-after-the-data-gap)) and the interleave |

A whole read in the lead-in or lead-out is scored on J1 and J4 alone, as
lead-in frames are on a forward read. A read with no reference field (one
the reference's decode does not have) is scored on J1 and J4, and so is a
run without a splice. A partial read is reported, not judged: its decoded
field (if any) and J3. A frame is of the programme when it carries a
biphase code and no lead-in or lead-out code; field 2 of a CAV frame
carries no biphase code of its own, only its FM code.

The reference demodulator decodes the runs whose fields all start on the
RF's field periods: every CAV run but `random_start`, and the CLV reads
without jumps. RF frame *k* holds the reads of playback fields 2*k* and
2*k* + 1. Each whole read is scored against the input truth, with L1–P1
and V1–V3 on its own lines, and reported, as for the A/B runs.

**The comparator's own check**, before any disc: a decode built from the
truth (the input's fields in the order the playback truth lists them)
pairs every whole read, invents none, and scores J2 and J4 exactly. With
one whole field removed, J1 finds it missing. With one field doubled, J1
finds it invented. With field 1 and field 2 swapped in one frame, J1
finds the parity wrong.

### Predictions

Written 2026-12-10, before the runs.

1. **J1 confirmed on every CAV run.**
   - A commanded jump lands at the start of a field, in its blanking,
     at the same disc angle, so the sync, line timing and field order go
     on as on a forward read.
   - An unintended jump on CAV also keeps the angle, so the line timing
     goes on; only the field's picture changes mid-field.
   - The FM demodulator follows the carrier's phase step at the splice
     within a microsecond.
2. **On CLV, a jump moves the line and its time** (the `to` position differs
   from the `from` one). The field containing the splice is shorter or
   longer than a field, and the field order after it may repeat or skip a
   parity. The prediction is that every whole field after it is still
   output (J1 confirmed), and that the spliced field gives at most one
   decoded field. This is the least certain prediction: a decoder that
   keeps the field order by dropping or repeating a field refutes it.
3. **J2 confirmed** on every paired whole programme read, within each
   threshold. A whole field after a splice is the forward read's RF from
   its first line, apart from the state the decoder's filters carry
   across. NTSC's 4-field sequence breaks at a still frame (field 2 of
   frame *n* is followed by field 1 of frame *n* again, whose subcarrier
   is 180° off). The chroma measurements refer to the same line's burst,
   so that changes nothing in them.
4. **J3.**
   - Commanded jumps: 0 lines (the splice is in the blanking).
   - Unintended jumps on CAV: the splice line itself at most, 1 line.
   - CLV: the lines the decoder takes to find the new line timing, a few
     lines.
5. **J4 confirmed** on every whole read, including the lead-in, lead-out
   and picture stop codes.
6. **The decoder's start.** ld-decode leaves out the first 2 frames
   (4 fields) of a run, as on every baseline. `random_start` begins
   mid-field: its first partial field adds at most one more.
7. **J5.**
   - Every segment's gain within ±0.1 dB of −11.39 dB, residual below
     −60 dB.
   - At each splice, the subcarriers' phase steps, and the residual's peak
     there stands above the segment's residual rms: a click, reported.
8. **J6.**
   - BLER 0 outside the windows: away from a splice, the EFM is a forward
     read's, which the ideal disc's decode reads with no error.
   - ld-decode relocks within the run-in, as after the data gap (E1).
   - decode-orc's PCM identical outside the windows.
9. **The reference demodulator** recovers every whole field within the
   thresholds, as on the baseline. It decodes fixed periods of the RF, so
   it has no recovery to make.

## Signal loss and artefacts

How a decode is judged on the conditions of the
[signal-loss plan](signal-loss-and-artefacts-plan.md) (Phase 3): a jump
that takes time to cross the tracks, the tracking loop open, a player's
start, laser rot, and a player's or capture's spurs. As before, the decode
is judged from the truth alone, through ld-decode's output files and its
command line. `round_trip.py --signal-loss` runs them.

### Test material

**Loss of tracking.** These runs need the readout to see the tracks the spot
crosses, so their disc has pit geometry (0.8 µm wide, 45° walls), the
linear readout and recorded neighbours (`optical_readout.adjacent_tracks:
recorded`; S10 note, "What the validator checks"). Their references are
forward reads of the same disc, so that J2 compares like with like. *T* is
the field period.

| Run | Disc | Programme | What the player does |
|-----|------|-----------|----------------------|
| `tracking_forward`, `tracking_clv_forward` | CAV 55 mm; CLV | round trip | read forward (references) |
| `tracking_lead_forward` | CAV, the programme from 55 mm | lead-in and lead-out (CAV) | read forward (reference) |
| `crossing_still` | CAV 55 mm | round trip | `still`'s jumps, each crossing one track in 1200 µs: within the field blanking (1272.6 µs), so over the first 19 lines of the field after the jump. 94 fields |
| `crossing_scan` | CAV 55 mm | round trip | from frame 38; a jump of +10 tracks at field 42 and at field 50, each crossing in 1873 µs, the captures' law for 10 tracks (1.278 ms + 59.5 µs per track): about 29 lines into the next field. 68 fields |
| `open_loop` | CAV 55 mm | round trip | from frame 38; the tracking loop open for 45 ms from 40.37 *T*. The spot holds its radius for 1.35 revolutions, so it drifts 1.35 pitches inward against the track. It passes the half pitch, where the RF dips about 12 dB, and the loop closes one track back, 0.35 pitch off, settling over about 100 ms. 92 fields |
| `clv_open_loop` | CLV | round trip | as `open_loop` (1.3 revolutions at 55 mm) |
| `start_up` | CAV, the programme from 55 mm | lead-in and lead-out (CAV) | a start at frame 3: the disc turns at 0.05 of its speed while focus pulls in from 30 µm at 1 µm/ms (no signal for the first 20 ms, beyond the 10 µm focus limit), then runs up over 1800 ms (the captures' 10th percentile, the fastest players). With the loop open the spot holds its radius, so the loop closes 30 tracks back, on frame 3 again, and settles. The player then reads the rest of the lead-in (frames 3–9) and the programme. 244 fields, 4.07 s |

**Laser rot.** A/B runs on the ideal disc, decoded with ld-decode's
defaults, with `disc_replicator.defects.rot` at the calibrated defaults
(the surveyed disc, rotted throughout) and no spots unless named:

| Run | Disc | Rot | Judged against |
|-----|------|-----|----------------|
| `rot_55mm` | `cav_inner` | defaults: noise key 68.5 dB, no loss | `cav_inner` |
| `rot_145mm` | `cav_outer` | defaults: key 50.1 dB, loss 2.9 dB | `cav_outer` |
| `rot_145mm_patchy` | `cav_outer` | `coverage` 0.5, so that rotted and sound stretches alternate along the track | `cav_outer` |
| `rot_145mm_spots` | `cav_outer` | defaults, with spots at 100 per cm² (`sweep_dropouts_145mm`'s, the same seed) | `sweep_dropouts_145mm` |

**Artefacts.** A/B runs on `cav_inner`. Each spur set is a player's
measured lines (S12 note, "Spurs") with the capture's own 10 MHz line
(S13 note, "Spurs"). The decoder's option for the artefact runs on the
disc with the artefact and on the disc without it:

| Run | RF | ld-decode | Judged against |
|-----|----|-----------|----------------|
| `spurs_v4300d` | LD-V4300D unit 1's seven lines, and 10 MHz at −55.5 dB (the most common set-up) | defaults | `cav_inner` |
| `spurs_v4300d_subtract` | `spurs_v4300d`'s | `--V4300D_coherent_subtract` | `cav_inner` |
| `cav_inner_v4300d_subtract` | `cav_inner`'s | `--V4300D_coherent_subtract` | `cav_inner` |
| `spurs_v2600` | CLD-V2600's three lines, and 10 MHz at −69.5 dB (its set-up) | defaults | `cav_inner` |
| `cav_inner_echo_cancel` | `cav_inner`'s | `--rf_echo_cancel` | `cav_inner` |

No capture shows a reflection, so no run has one (S13 note, "Reflection:
not observed"). `cav_inner_echo_cancel` checks only that the option does
nothing without one. ld-decode's help gives `--V4300D_coherent_subtract`
as PAL only; it accepts it on NTSC, and the runs show what it does there.

### Alignment

[Playback events](#playback-events)' alignment, with one change. A read
whose `on_track` is false (the truth's
[disturbances](../../docs/reference/rf-output.md#the-playback-truth)) is
**disturbed**: like a partial read, it pairs with any decoded field, or
none, at no cost. A decoded field that the alignment places beside a
disturbed read, paired with no read, lies in a disturbance: it costs 1,
less than an invented field's 3 but more than a pair, so that a field that
can pair does. Such fields are counted apart, and are not invented. J2 and
J4 judge only reads on the track.

The rot spans are the truth's `ld_creator_truth_span` rows of class
`rot` ([RF output](../../docs/reference/rf-output.md#dropout-truth)), on
the truth's time axis as its dropouts are ([Dropouts](#dropouts)).

### Measurements

J1–J6 as in [Playback events](#playback-events), and the A/B and DO1–DO3
as in their sections, with:

| # | Measurement | Method | Threshold | Reason for the threshold |
|---|-------------|--------|-----------|--------------------------|
| J1 | No invented fields | J1, with disturbed reads as above: every decoded field pairs with a whole read on the track, or lies in a disturbance. The fields in disturbances are reported, with the field periods of the disturbances | none invented | A decoder that outputs a field the player never read whole has invented it |
| J7 | Recovery after a disturbance | The disturbances, overlapping ones merged, each with its kinds (`crossing`, `open_loop`, `settling`, `focus`, `no_signal`, `run_up`). From the end of each, the whole reads on the track in order: their count up to the first that is paired and correct. A programme read with a reference field is correct when every judged J2 measurement on it is within its threshold; another read, when its V1–V3 codes are | reported, by kind | No source says how fast a decoder should recover. J3 still gives the lines from each splice |
| J8 | The start | On a start-up: the truth's first whole read on the track and its first programme read, against ld-decode's first decoded field (the read it pairs with, or the read beside it) and `ld-find-start`'s result (its first decoded field's sample, placed in the truth's reads), each in fields from the first programme read | reported | `ld-find-start` looks for a clean start before the programme ("clean pre-roll"), so where it should land is the tool's choice |
| R1 | Rot marked as dropout | The decode's dropouts on paired frames that lie outside every loss of the truth (widened by DO1's tolerance): their samples inside the rot spans over the rot samples scored, and outside them over the rest, and their events per frame. The same disc without rot gives the decode's own rate | reported | Rot is not a dropout: it adds noise and takes a little signal, so a decoder need not mark it. How it does is what a decode of a rotted disc needs to know |
| R2 | Losses beside rot | DO1–DO3 on the spots of `rot_145mm_spots`, against the same spots without rot | reported | As R1 |
| A1 | The artefact's effect | The A/B of the decode with the artefact, defaults, against the disc without it | each measurement's threshold | The artefact is the only difference |
| A2 | The option's correction | The A/B of the decode with the option, against the disc without the artefact; for each measurement A1 moves, whether the change is smaller | reported | The option should bring the decode back towards the clean one |
| A3 | The option without the artefact | The A/B of the clean disc decoded with the option, against its decode with the defaults | each measurement's threshold; P1 reported | An option that changes a clean decode costs every disc it is used on |

**The comparators' own checks**, before any disc. On a run with
disturbances, the truth-built decode with a field doubled beside a disturbed
read scores it in a disturbance, not invented, and with a field doubled
away from one, invented. A decode that marks exactly the rot spans scores
R1 inside the rot at 1 and outside at 0; one that marks nothing, 0.

### Predictions

Written 2026-12-12, before the runs, except where said. One trial decode
of `start_up` (with this table's settings) was made while setting the run
up. ld-decode left out the run-up and the lead-in, and started at the
first programme frame; `ld-find-start` found a "CAV run" at the RF's
frame 61. Prediction 4 is written knowing that.

1. **`crossing_still`.** J1 confirmed, none invented and none in a
   disturbance beyond one per crossing. Each crossing ends in the field
   blanking (line 19), so the read after the jump is a partial field read
   from there, and the decoder outputs one field for it. The codes on
   lines 16–18 are read in the last fifth of the crossing, within 0.2
   pitch of the new track. J3: 0–1 lines from the landing, as for a
   commanded jump. J7: 0 fields. J2 and J4 as for `still`.
2. **`crossing_scan`.** J1 confirmed. The crossing reaches about line 29,
   past the blanking, and the RF dips by about 12 dB at each of the ten
   half pitches it crosses. That is far less than a dropout, so the
   demodulator keeps the carrier, and the decoder still finds the field's
   sync: one decoded field for the partial read. J3: the lines from the
   landing until the decode is back within 1 IRE, at most 2. J7: 0 fields.
3. **`open_loop` and `clv_open_loop`.** J1 confirmed: one decoded field
   for each field period of the open loop and the settling. Each pairs with
   a disturbed read, as the readout never loses more than about 12 dB of
   carrier, at the half pitch. J7: 0 fields after the settling. On CLV the
   loop closes on another line timing; a jump back on CLV takes ld-decode 2
   lines ([Playback events results](#playback-events-playback-events-plan-task-22)).
4. **`start_up`.**
   - J1 confirmed: no field from the run-up or the focus path. Below
     about half speed the carrier is below the decoder's band and its
     sync is too slow, so ld-decode finds no field.
   - J8: ld-decode's first field is the first programme read, as in the
     trial, so it leaves out the lead-in read after the settling. The
     trial's log shows it skipping a second of RF twice when it finds no
     sync, and starting where that lands. Its reads before the first pair
     are the decoder's start, as the 4 fields every run leaves out are.
   - `ld-find-start` lands within the lead-in or at the first programme
     field: at or after the settling, never in the run-up.
   - J7 reported, from the end of the settling.
5. **Rot, A/B.**
   - `rot_55mm` (key 68.5 dB, a video SNR of about 44 dB by the noise
     model) moves the chroma phase and gain measurements as the surface
     noise sweep at 70 and 65 dB does: C2, C3a and C3p, and F3d, refuted
     on their worst fields; the level measurements within their
     thresholds.
   - `rot_145mm` (key 50.1 dB, about 34 dB, with 2.9 dB less carrier, about
     31 dB) moves them as `sweep_surface_noise_145mm` does: L1, L2 and the
     chroma refuted on their worst fields.
6. **R1.** No rot is marked: ld-decode's dropout detector looks for a loss
   of the RF envelope, and rot takes at most 2.9 dB, smoothly at coverage 1.
   On `rot_145mm_patchy` its edges are steps of up to 2.9 dB, still far
   from a dropout, so the share marked inside the rot spans equals the
   share outside them, and the rate equals the disc's without rot, to
   within one event.
7. **R2.** The spots' hits, misses and false alarms with rot equal those
   without it, to within one event: rot's noise is 50 dB below the
   carrier, and the spots' losses are 75 % deep or more.
8. **Spurs, A1.** An interfering line of relative amplitude ρ, Δf from the
   instantaneous carrier, moves the demodulated frequency by up to ρ·Δf.
   - LD-V4300D's 8.4682 MHz line reads about −38.6 dB below the RF
     (ρ ≈ 0.012). Δf runs from 0.3 MHz at black to 0.8 MHz at white, so
     the line beats in the picture at 0.2–0.8 IRE peak (NTSC: 12.1 kHz per
     IRE).
     - Its other lines are 19–30 dB weaker and lie 3.2 MHz or more below
       the carrier, where the de-emphasis and the 4.2 MHz low-pass take
       most of their beats.
     - The 10 MHz line, at about −58 dB, beats 0.7–2.4 MHz from the
       carrier, at 0.25 IRE or less.
   - So every judged measurement stays within its threshold: the window
     means average a beat of 0.3 MHz and more. P1 rises by up to 0.6 IRE
     rms, in quadrature.
   - CLD-V2600's lines (0.70, 0.82 and 2.05 MHz) lie 5 MHz or more below
     the carrier, and its 10 MHz line is at −72 dB. P1 changes by less
     than 0.05 IRE.
9. **A2.** On NTSC, where ld-decode gives the option as PAL only, it
   changes nothing: A2 equals A1.
10. **A3.** Neither option changes a clean decode: every judged measurement
    within its threshold, and P1 within 0.05 IRE. `--V4300D_coherent_subtract`
    is "self-disabling on captures without the spur" (its help).
    `--rf_echo_cancel` applies its correction "only when it measurably
    reduces the echo" (its help), and the clean disc has none.

## Results

For each baseline (carrier diagnostic; CAV at 55 mm; CAV at 145 mm; CLV), the
comparator writes one table with, for every measurement:

- minimum, mean and maximum over the scored frames;
- the number of frames outside the threshold;
- the verdict (confirmed or refuted).

Task 7.4 copies these tables below, with the tool versions and the resolved
projects. `scripts/round_trip.py` regenerates them (`build/round_trip/results.md`).

### Baseline results (plan Task 7.4)

These baselines are rerun at the pinned videosynth in
[Baselines at videosynth `a7c0467`](#baselines-at-videosynth-a7c0467): no
verdict changes, and F2a, reported here, is judged there. The reference
decoder's results are restated with its fit of the FM in
[The fitted reference demodulator](#the-fitted-reference-demodulator-hld-open-points-plan-task-57),
and with the capture filter divided out in
[The capture filter's inverse](#the-capture-filters-inverse-hld-open-points-plan-task-52).

**Tools.** ld-creator `cea9361` with the working tree, its DdD filter
fitted to the measured board (S13 note, "The fit"); videosynth `cd9e698`
(flake pin `cd9e698b08965f0d6dd2195c456e121f1dbdc53b`), which has the fixes
for [videosynth#31](https://github.com/decode-orc/videosynth/issues/31),
[#32](https://github.com/decode-orc/videosynth/issues/32) and
[#33](https://github.com/decode-orc/videosynth/issues/33); ld-decode
`8.0.0pre1+git.d6055b3` (flake pin
`d6055b303f67869d005a23619e886453ff73130d`).

**Resolved projects.** Each baseline's committed project
([`tests/functional/projects/`](../../tests/functional/projects/)) with
every other key at its ideal default: S3 on with the §9.1.7 table;
pre-emphasis 320/120 ns; 8.1 MHz blanking carrier, 1.7 MHz deviation; pitch
1.6667 µm; NA 0.40, rim intensity 0.23, HFMI 0.2714; `iec_reference` front
end with no equaliser; `domesday_duplicator` capture at 0.75 of full scale.
The truth's SHA-256 is
`89fcdf01493ae2d2f1fcebf2f2b3db0acc8f18057b28774a810bfb225193cc24`, and the
RF's:

| Baseline | Project | ld-decode | RF SHA-256 |
|----------|---------|-----------|------------|
| Carrier diagnostic | `ntsc_round_trip_carrier.yaml` | `ld-decode --NTSC -m 0` | `f248fa3b120356a353b7c42dc3a047c603342dfe50b81dbff0c7a10662afc54d` |
| Ideal disc, CAV, 55 mm | `ntsc_round_trip_cav_inner.yaml` | `ld-decode --NTSC` | `ebb415c9a894cc33ff228e63da12f73522f2c44d5d5e77a0b275f075169ab1a4` |
| Ideal disc, CAV, 144.83–145 mm | `ntsc_round_trip_cav_outer.yaml` | `ld-decode --NTSC` | `8378714ef4424fcc979b8860ad261f45ef8eb5d7d1106f01e98b75be7cd4f06b` |
| Ideal disc, CLV, 10.1 m/s from 55 mm | `ntsc_round_trip_clv.yaml` | `ld-decode --NTSC` | `c136539ed6911383fbcba52888261d98a9e5d5f8292720f73ea2ac92915eaa1e` |

**Two decoders.** Every RF is decoded by the pinned ld-decode and by
the reference demodulator (`tools/reference_demod`), written from IEC 60857
alone. The reference decoder applies the §9.1.7 playback equaliser and, for disc
RF, divides out the S11 readout transfer. It does not compensate the DdD
capture filter, so on the disc baselines it shows that filter's effect
rather than a decode of the disc.

**Frames.** ld-decode writes 97 of the 100 frames for every baseline: it
leaves out lead-in frames 0 and 1 and the last programme frame (picture 50).
All 97 pair with the truth: 48 lead-in frames by position and 49 programme
frames (pictures 1–49) by picture number. No frame lacks a valid number,
repeats one or changes field order. Lead-in frames are scored on V1–V3 only,
and programme frames on everything, so "frames outside" counts out of 49.
The reference decoder writes all 100 frames.

**Capture level.** Each disc run measures its captured RF in a first pass
and scales the peak-to-peak to 75 % of the converter's range, as the DdD
guide sets a capture up ([S13](disc-model/s13-rf-capture.md), "Level"). No
run clips.

**Summary** (verdict, with the mean in the measurement's unit):

| # | Threshold | ld-decode, Carrier | ld-decode, CAV 55 mm | ld-decode, CAV 145 mm | ld-decode, CLV | Reference, carrier | Reference, CAV 145 mm (DdD) |
|---|-----------|---|---|---|---|---|---|
| L1 | ±1 IRE | confirmed (+0.06) | confirmed (+0.06) | confirmed (+0.06) | confirmed (+0.06) | confirmed (−0.00) | confirmed (+0.01) |
| L2 | ±1 IRE | confirmed (+0.04) | confirmed (+0.05) | confirmed (+0.04) | confirmed (+0.05) | confirmed (−0.00) | confirmed (−0.00) |
| L3b | ±1 IRE | confirmed (+0.04) | confirmed (+0.06) | confirmed (+0.05) | confirmed (+0.06) | confirmed (−0.00) | confirmed (+0.00) |
| L3l | ±1 IRE | confirmed (+0.05) | confirmed (+0.06) | confirmed (+0.06) | confirmed (+0.06) | confirmed (+0.00) | confirmed (+0.00) |
| L4 | ±1 IRE | confirmed (+0.05) | confirmed (+0.07) | confirmed (+0.06) | confirmed (+0.07) | confirmed (+0.00) | confirmed (+0.00) |
| L5 | ±1 IRE | confirmed (+0.07) | confirmed (+0.07) | confirmed (+0.07) | confirmed (+0.07) | confirmed (+0.01) | confirmed (−0.00) |
| C1 | ±2 % | refuted (+4.45) | confirmed (−1.24) | confirmed (+0.68) | refuted (−3.84) | confirmed (+0.16) | refuted (−15.06) |
| C2 | ±1 deg | refuted (+2.22) | refuted (+1.02) | confirmed (+0.58) | refuted (+1.11) | confirmed (+0.05) | refuted (−3.06) |
| C3a | ±2 % | refuted (+3.91) | refuted (+0.27) | refuted (+1.20) | refuted (−1.43) | confirmed (+0.12) | refuted (−15.22) |
| C3p | ±1 deg | refuted (+1.52) | refuted (+0.94) | refuted (+0.61) | refuted (+1.01) | confirmed (+0.07) | refuted (−1.92) |
| F1 0.5 | ±0.5 dB | confirmed (+0.09) | confirmed (+0.02) | confirmed (+0.02) | confirmed (+0.02) | confirmed (+0.00) | confirmed (−0.07) |
| F1 1 | ±0.5 dB | confirmed (+0.16) | confirmed (−0.07) | confirmed (−0.07) | confirmed (−0.07) | confirmed (+0.01) | confirmed (−0.27) |
| F1 2 | ±0.5 dB | confirmed (+0.12) | confirmed (−0.18) | confirmed (−0.20) | confirmed (−0.18) | confirmed (+0.01) | refuted (−0.90) |
| F1 3 | ±0.5 dB | confirmed (+0.47) | confirmed (−0.22) | confirmed (−0.31) | confirmed (−0.27) | confirmed (+0.01) | refuted (−1.45) |
| F1 3.58 | ±0.5 dB | confirmed (+0.39) | confirmed (−0.05) | confirmed (+0.02) | confirmed (−0.32) | confirmed (+0.03) | refuted (−1.49) |
| F1 4.2 | reported | −1.05 | −0.63 | −0.43 | −0.65 | +0.04 | −1.21 |
| F2a | reported | +5.37 | +5.55 | +2.86 | +4.81 | +4.70 | −3.01 |
| F2d | reported | −10.01 | −16.18 | −9.41 | −14.91 | −12.18 | −2.34 |
| F3g | ±2 % | refuted (+2.35) | confirmed (−0.70) | confirmed (−1.23) | refuted (−2.97) | confirmed (−0.04) | refuted (−15.74) |
| F3d | ±15 ns | refuted (+35.46) | refuted (+12.52) | refuted (+17.62) | refuted (+13.36) | confirmed (+2.78) | refuted (−16.41) |
| T1 | reported | −7.74 | −4.32 | −5.25 | −4.31 | +0.57 | +59.42 |
| T2 | reported | −9.28 | −4.97 | −6.12 | −4.91 | −1.62 | +1.82 |
| V1 | ±0 lines | confirmed (0) | confirmed (0) | confirmed (0) | confirmed (0) | confirmed (0) | confirmed (0) |
| V2 | ±0 lines | confirmed (0) | confirmed (0) | confirmed (0) | confirmed (0) | confirmed (0) | confirmed (0) |
| V3 | ±0 lines | confirmed (0) | confirmed (0) | confirmed (0) | confirmed (0) | confirmed (0) | confirmed (0) |

ld-decode recovers the levels (L1–L5) and the VBI codes (V1–V3) on every
baseline: every mean within 0.08 IRE, every frame within 0.3 IRE, and every
code exact. On the CAV disc baselines its chroma level and response (C1,
F1 3.58 MHz, F3g) are confirmed. They are refuted on the carrier diagnostic
and, for C1 and F3g, on CLV. Chroma phase (C2, C3p), the staircase gain
spread (C3a) and the chroma-to-luma delay (F3d) are refuted on all four
baselines except C2 at 145 mm. The reference decoder
confirms every judged measurement on the carrier diagnostic, so the FM
signal carries the truth by the standard. 0H (T1) and SC/H (T2) are
reported.

#### Carrier diagnostic

ld-decode command: `ld-decode --NTSC -m 0 carrier.s16 carrier_decoded`. Verdict: **refuted**.

| # | Measurement | Unit | Threshold | Min | Mean | Max | Frames outside | Verdict |
|---|-------------|------|-----------|-----|------|-----|----------------|---------|
| L1 | Blanking level (back porch), all normal-sync lines | IRE | ±1 | -0.030 | +0.055 | +0.134 | 0 | confirmed |
| L2 | Sync tip level, all normal-sync lines | IRE | ±1 | +0.005 | +0.036 | +0.069 | 0 | confirmed |
| L3b | VIRS black reference, lines 19/282 | IRE | ±1 | +0.033 | +0.044 | +0.055 | 0 | confirmed |
| L3l | VIRS luminance reference, lines 19/282 | IRE | ±1 | +0.040 | +0.052 | +0.066 | 0 | confirmed |
| L4 | NTC-7 white bar, line 20 | IRE | ±1 | +0.042 | +0.054 | +0.068 | 0 | confirmed |
| L5 | NTC-7 staircase treads, line 20 | IRE | ±1 | +0.000 | +0.072 | +0.134 | 0 | confirmed |
| C1 | VIRS chroma amplitude, decoded/truth − 1 | % | ±2 | +4.358 | +4.448 | +4.552 | 49 | refuted |
| C2 | VIRS chroma phase relative to burst | deg | ±1 | +1.985 | +2.216 | +2.388 | 49 | refuted |
| C3a | Staircase chroma amplitude (DG), decoded/truth − 1 | % | ±2 | +2.488 | +3.911 | +5.260 | 49 | refuted |
| C3p | Staircase chroma phase (DP) relative to burst | deg | ±1 | -0.054 | +1.517 | +2.408 | 49 | refuted |
| F1 0.5 | Multiburst 0.5 MHz, line 283 | dB | ±0.5 | +0.081 | +0.091 | +0.099 | 0 | confirmed |
| F1 1 | Multiburst 1 MHz, line 283 | dB | ±0.5 | +0.147 | +0.157 | +0.167 | 0 | confirmed |
| F1 2 | Multiburst 2 MHz, line 283 | dB | ±0.5 | +0.108 | +0.120 | +0.132 | 0 | confirmed |
| F1 3 | Multiburst 3 MHz, line 283 | dB | ±0.5 | +0.459 | +0.475 | +0.498 | 0 | confirmed |
| F1 3.58 | Multiburst 3.58 MHz, line 283 | dB | ±0.5 | +0.367 | +0.386 | +0.405 | 0 | confirmed |
| F1 4.2 | Multiburst 4.2 MHz, line 283 | dB | reported | -1.067 | -1.051 | -1.030 | — | reported |
| F2a | 2T pulse amplitude, decoded/truth − 1 | % | reported | +5.292 | +5.367 | +5.500 | — | reported |
| F2d | 2T pulse half-amplitude duration difference | ns | reported | -10.375 | -10.006 | -9.699 | — | reported |
| F3g | 12.5T chroma-to-luma gain, decoded/truth − 1 | % | ±2 | +2.107 | +2.351 | +2.496 | 49 | refuted |
| F3d | 12.5T chroma-to-luma delay difference | ns | ±15 | +34.197 | +35.462 | +37.188 | 49 | refuted |
| T1 | 0H position difference, all normal-sync lines | ns | reported | -8.553 | -7.737 | -6.785 | — | reported |
| T2 | Burst phase at 0H (SC/H) difference | deg | reported | -10.318 | -9.280 | -8.430 | — | reported |
| V1 | FM codes, lines 10/273: lines wrong | lines | ±0 | 0 | 0 | 0 | 0 | confirmed |
| V2 | White flags, lines 11/274: lines wrong | lines | ±0 | 0 | 0 | 0 | 0 | confirmed |
| V3 | Biphase codes, lines 16-18/279-281: lines wrong | lines | ±0 | 0 | 0 | 0 | 0 | confirmed |
| P1 | Active picture RMS difference | IRE | reported | +0.090 | +1.649 | +4.831 | — | reported |
| # | Measurement | Unit | Threshold | Min | Mean | Max | Frames outside | Verdict |
|---|-------------|------|-----------|-----|------|-----|----------------|---------|
| L1 | Blanking level (back porch), all normal-sync lines | IRE | ±1 | -0.074 | -0.001 | +0.074 | 0 | confirmed |
| L2 | Sync tip level, all normal-sync lines | IRE | ±1 | -0.030 | -0.002 | +0.025 | 0 | confirmed |
| L3b | VIRS black reference, lines 19/282 | IRE | ±1 | -0.009 | -0.001 | +0.007 | 0 | confirmed |
| L3l | VIRS luminance reference, lines 19/282 | IRE | ±1 | -0.006 | +0.001 | +0.008 | 0 | confirmed |
| L4 | NTC-7 white bar, line 20 | IRE | ±1 | -0.005 | +0.000 | +0.006 | 0 | confirmed |
| L5 | NTC-7 staircase treads, line 20 | IRE | ±1 | -0.022 | +0.011 | +0.051 | 0 | confirmed |
| C1 | VIRS chroma amplitude, decoded/truth − 1 | % | ±2 | +0.048 | +0.157 | +0.256 | 0 | confirmed |
| C2 | VIRS chroma phase relative to burst | deg | ±1 | -0.208 | +0.050 | +0.221 | 0 | confirmed |
| C3a | Staircase chroma amplitude (DG), decoded/truth − 1 | % | ±2 | -0.447 | +0.125 | +0.702 | 0 | confirmed |
| C3p | Staircase chroma phase (DP) relative to burst | deg | ±1 | -0.316 | +0.069 | +0.459 | 0 | confirmed |
| F1 0.5 | Multiburst 0.5 MHz, line 283 | dB | ±0.5 | -0.006 | +0.001 | +0.010 | 0 | confirmed |
| F1 1 | Multiburst 1 MHz, line 283 | dB | ±0.5 | -0.003 | +0.007 | +0.020 | 0 | confirmed |
| F1 2 | Multiburst 2 MHz, line 283 | dB | ±0.5 | -0.007 | +0.005 | +0.017 | 0 | confirmed |
| F1 3 | Multiburst 3 MHz, line 283 | dB | ±0.5 | -0.011 | +0.008 | +0.031 | 0 | confirmed |
| F1 3.58 | Multiburst 3.58 MHz, line 283 | dB | ±0.5 | +0.012 | +0.030 | +0.048 | 0 | confirmed |
| F1 4.2 | Multiburst 4.2 MHz, line 283 | dB | reported | +0.022 | +0.036 | +0.061 | — | reported |
| F2a | 2T pulse amplitude, decoded/truth − 1 | % | reported | +4.637 | +4.695 | +4.844 | — | reported |
| F2d | 2T pulse half-amplitude duration difference | ns | reported | -12.606 | -12.183 | -11.866 | — | reported |
| F3g | 12.5T chroma-to-luma gain, decoded/truth − 1 | % | ±2 | -0.247 | -0.041 | +0.108 | 0 | confirmed |
| F3d | 12.5T chroma-to-luma delay difference | ns | ±15 | +1.227 | +2.778 | +4.055 | 0 | confirmed |
| T1 | 0H position difference, all normal-sync lines | ns | reported | +0.026 | +0.570 | +1.172 | — | reported |
| T2 | Burst phase at 0H (SC/H) difference | deg | reported | -2.482 | -1.618 | -0.737 | — | reported |
| V1 | FM codes, lines 10/273: lines wrong | lines | ±0 | 0 | 0 | 0 | 0 | confirmed |
| V2 | White flags, lines 11/274: lines wrong | lines | ±0 | 0 | 0 | 0 | 0 | confirmed |
| V3 | Biphase codes, lines 16-18/279-281: lines wrong | lines | ±0 | 0 | 0 | 0 | 0 | confirmed |
| P1 | Active picture RMS difference | IRE | reported | +0.053 | +0.803 | +2.151 | — | reported |

Discontinuities: lead-in frames 0-1 not decoded (before the first decoded frame); pictures 50-50 not decoded (after the last decoded frame).

#### Ideal disc, CAV, 55 mm

ld-decode command: `ld-decode --NTSC cav_inner.s16 cav_inner_decoded`. Verdict: **refuted**.

| # | Measurement | Unit | Threshold | Min | Mean | Max | Frames outside | Verdict |
|---|-------------|------|-----------|-----|------|-----|----------------|---------|
| L1 | Blanking level (back porch), all normal-sync lines | IRE | ±1 | -0.089 | +0.058 | +0.193 | 0 | confirmed |
| L2 | Sync tip level, all normal-sync lines | IRE | ±1 | +0.005 | +0.046 | +0.079 | 0 | confirmed |
| L3b | VIRS black reference, lines 19/282 | IRE | ±1 | +0.046 | +0.058 | +0.072 | 0 | confirmed |
| L3l | VIRS luminance reference, lines 19/282 | IRE | ±1 | +0.053 | +0.063 | +0.074 | 0 | confirmed |
| L4 | NTC-7 white bar, line 20 | IRE | ±1 | +0.055 | +0.067 | +0.079 | 0 | confirmed |
| L5 | NTC-7 staircase treads, line 20 | IRE | ±1 | +0.025 | +0.074 | +0.121 | 0 | confirmed |
| C1 | VIRS chroma amplitude, decoded/truth − 1 | % | ±2 | -1.593 | -1.242 | -0.924 | 0 | confirmed |
| C2 | VIRS chroma phase relative to burst | deg | ±1 | +0.648 | +1.025 | +1.363 | 41 | refuted |
| C3a | Staircase chroma amplitude (DG), decoded/truth − 1 | % | ±2 | -1.860 | +0.271 | +3.236 | 47 | refuted |
| C3p | Staircase chroma phase (DP) relative to burst | deg | ±1 | -0.592 | +0.945 | +2.195 | 49 | refuted |
| F1 0.5 | Multiburst 0.5 MHz, line 283 | dB | ±0.5 | +0.009 | +0.021 | +0.029 | 0 | confirmed |
| F1 1 | Multiburst 1 MHz, line 283 | dB | ±0.5 | -0.079 | -0.066 | -0.053 | 0 | confirmed |
| F1 2 | Multiburst 2 MHz, line 283 | dB | ±0.5 | -0.212 | -0.180 | -0.157 | 0 | confirmed |
| F1 3 | Multiburst 3 MHz, line 283 | dB | ±0.5 | -0.249 | -0.219 | -0.182 | 0 | confirmed |
| F1 3.58 | Multiburst 3.58 MHz, line 283 | dB | ±0.5 | -0.108 | -0.047 | -0.002 | 0 | confirmed |
| F1 4.2 | Multiburst 4.2 MHz, line 283 | dB | reported | -0.662 | -0.633 | -0.605 | — | reported |
| F2a | 2T pulse amplitude, decoded/truth − 1 | % | reported | +5.307 | +5.549 | +5.859 | — | reported |
| F2d | 2T pulse half-amplitude duration difference | ns | reported | -16.787 | -16.185 | -15.643 | — | reported |
| F3g | 12.5T chroma-to-luma gain, decoded/truth − 1 | % | ±2 | -1.179 | -0.704 | -0.282 | 0 | confirmed |
| F3d | 12.5T chroma-to-luma delay difference | ns | ±15 | +8.691 | +12.517 | +15.159 | 1 | refuted |
| T1 | 0H position difference, all normal-sync lines | ns | reported | -5.988 | -4.317 | -2.134 | — | reported |
| T2 | Burst phase at 0H (SC/H) difference | deg | reported | -7.013 | -4.973 | -1.964 | — | reported |
| V1 | FM codes, lines 10/273: lines wrong | lines | ±0 | 0 | 0 | 0 | 0 | confirmed |
| V2 | White flags, lines 11/274: lines wrong | lines | ±0 | 0 | 0 | 0 | 0 | confirmed |
| V3 | Biphase codes, lines 16-18/279-281: lines wrong | lines | ±0 | 0 | 0 | 0 | 0 | confirmed |
| P1 | Active picture RMS difference | IRE | reported | +0.136 | +1.169 | +3.461 | — | reported |
| # | Measurement | Unit | Threshold | Min | Mean | Max | Frames outside | Verdict |
|---|-------------|------|-----------|-----|------|-----|----------------|---------|
| L1 | Blanking level (back porch), all normal-sync lines | IRE | ±1 | -0.253 | +0.018 | +0.327 | 0 | confirmed |
| L2 | Sync tip level, all normal-sync lines | IRE | ±1 | -0.084 | +0.001 | +0.238 | 0 | confirmed |
| L3b | VIRS black reference, lines 19/282 | IRE | ±1 | -0.014 | +0.000 | +0.016 | 0 | confirmed |
| L3l | VIRS luminance reference, lines 19/282 | IRE | ±1 | -0.012 | +0.001 | +0.016 | 0 | confirmed |
| L4 | NTC-7 white bar, line 20 | IRE | ±1 | -0.009 | +0.002 | +0.014 | 0 | confirmed |
| L5 | NTC-7 staircase treads, line 20 | IRE | ±1 | -0.156 | +0.005 | +0.185 | 0 | confirmed |
| C1 | VIRS chroma amplitude, decoded/truth − 1 | % | ±2 | -20.515 | -16.458 | -12.529 | 50 | refuted |
| C2 | VIRS chroma phase relative to burst | deg | ±1 | -5.805 | -2.840 | +0.199 | 50 | refuted |
| C3a | Staircase chroma amplitude (DG), decoded/truth − 1 | % | ±2 | -59.852 | -24.435 | -5.802 | 50 | refuted |
| C3p | Staircase chroma phase (DP) relative to burst | deg | ±1 | -7.028 | -0.417 | +7.473 | 50 | refuted |
| F1 0.5 | Multiburst 0.5 MHz, line 283 | dB | ±0.5 | -0.082 | -0.067 | -0.043 | 0 | confirmed |
| F1 1 | Multiburst 1 MHz, line 283 | dB | ±0.5 | -0.316 | -0.270 | -0.232 | 0 | confirmed |
| F1 2 | Multiburst 2 MHz, line 283 | dB | ±0.5 | -0.976 | -0.913 | -0.854 | 50 | refuted |
| F1 3 | Multiburst 3 MHz, line 283 | dB | ±0.5 | -1.604 | -1.441 | -1.276 | 50 | refuted |
| F1 3.58 | Multiburst 3.58 MHz, line 283 | dB | ±0.5 | -2.162 | -1.554 | -1.052 | 50 | refuted |
| F1 4.2 | Multiburst 4.2 MHz, line 283 | dB | reported | -6.897 | -6.638 | -6.378 | — | reported |
| F2a | 2T pulse amplitude, decoded/truth − 1 | % | reported | -10.121 | -8.164 | -6.102 | — | reported |
| F2d | 2T pulse half-amplitude duration difference | ns | reported | +9.054 | +15.171 | +21.670 | — | reported |
| F3g | 12.5T chroma-to-luma gain, decoded/truth − 1 | % | ±2 | -21.872 | -19.344 | -16.532 | 50 | refuted |
| F3d | 12.5T chroma-to-luma delay difference | ns | ±15 | -51.108 | -20.844 | +8.228 | 33 | refuted |
| T1 | 0H position difference, all normal-sync lines | ns | reported | +47.824 | +59.177 | +66.899 | — | reported |
| T2 | Burst phase at 0H (SC/H) difference | deg | reported | -12.773 | +1.140 | +11.288 | — | reported |
| V1 | FM codes, lines 10/273: lines wrong | lines | ±0 | 0 | 0 | 0 | 0 | confirmed |
| V2 | White flags, lines 11/274: lines wrong | lines | ±0 | 0 | 0 | 0 | 0 | confirmed |
| V3 | Biphase codes, lines 16-18/279-281: lines wrong | lines | ±0 | 0 | 0 | 0 | 0 | confirmed |
| P1 | Active picture RMS difference | IRE | reported | +0.631 | +12.166 | +27.154 | — | reported |

Discontinuities: lead-in frames 0-1 not decoded (before the first decoded frame); pictures 50-50 not decoded (after the last decoded frame).

#### Ideal disc, CAV, 144.83–145 mm

ld-decode command: `ld-decode --NTSC cav_outer.s16 cav_outer_decoded`. Verdict: **refuted**.

| # | Measurement | Unit | Threshold | Min | Mean | Max | Frames outside | Verdict |
|---|-------------|------|-----------|-----|------|-----|----------------|---------|
| L1 | Blanking level (back porch), all normal-sync lines | IRE | ±1 | -0.060 | +0.061 | +0.164 | 0 | confirmed |
| L2 | Sync tip level, all normal-sync lines | IRE | ±1 | +0.005 | +0.042 | +0.079 | 0 | confirmed |
| L3b | VIRS black reference, lines 19/282 | IRE | ±1 | +0.040 | +0.051 | +0.063 | 0 | confirmed |
| L3l | VIRS luminance reference, lines 19/282 | IRE | ±1 | +0.048 | +0.060 | +0.070 | 0 | confirmed |
| L4 | NTC-7 white bar, line 20 | IRE | ±1 | +0.051 | +0.064 | +0.076 | 0 | confirmed |
| L5 | NTC-7 staircase treads, line 20 | IRE | ±1 | +0.022 | +0.073 | +0.123 | 0 | confirmed |
| C1 | VIRS chroma amplitude, decoded/truth − 1 | % | ±2 | +0.520 | +0.676 | +0.797 | 0 | confirmed |
| C2 | VIRS chroma phase relative to burst | deg | ±1 | +0.353 | +0.579 | +0.750 | 0 | confirmed |
| C3a | Staircase chroma amplitude (DG), decoded/truth − 1 | % | ±2 | -0.433 | +1.202 | +3.251 | 49 | refuted |
| C3p | Staircase chroma phase (DP) relative to burst | deg | ±1 | -0.846 | +0.611 | +1.605 | 48 | refuted |
| F1 0.5 | Multiburst 0.5 MHz, line 283 | dB | ±0.5 | +0.016 | +0.023 | +0.032 | 0 | confirmed |
| F1 1 | Multiburst 1 MHz, line 283 | dB | ±0.5 | -0.079 | -0.067 | -0.057 | 0 | confirmed |
| F1 2 | Multiburst 2 MHz, line 283 | dB | ±0.5 | -0.210 | -0.197 | -0.182 | 0 | confirmed |
| F1 3 | Multiburst 3 MHz, line 283 | dB | ±0.5 | -0.331 | -0.313 | -0.295 | 0 | confirmed |
| F1 3.58 | Multiburst 3.58 MHz, line 283 | dB | ±0.5 | +0.002 | +0.019 | +0.038 | 0 | confirmed |
| F1 4.2 | Multiburst 4.2 MHz, line 283 | dB | reported | -0.446 | -0.426 | -0.396 | — | reported |
| F2a | 2T pulse amplitude, decoded/truth − 1 | % | reported | +2.628 | +2.857 | +3.008 | — | reported |
| F2d | 2T pulse half-amplitude duration difference | ns | reported | -9.920 | -9.412 | -8.757 | — | reported |
| F3g | 12.5T chroma-to-luma gain, decoded/truth − 1 | % | ±2 | -1.597 | -1.231 | -0.716 | 0 | confirmed |
| F3d | 12.5T chroma-to-luma delay difference | ns | ±15 | +16.182 | +17.618 | +19.848 | 49 | refuted |
| T1 | 0H position difference, all normal-sync lines | ns | reported | -6.204 | -5.253 | -4.308 | — | reported |
| T2 | Burst phase at 0H (SC/H) difference | deg | reported | -7.332 | -6.123 | -5.006 | — | reported |
| V1 | FM codes, lines 10/273: lines wrong | lines | ±0 | 0 | 0 | 0 | 0 | confirmed |
| V2 | White flags, lines 11/274: lines wrong | lines | ±0 | 0 | 0 | 0 | 0 | confirmed |
| V3 | Biphase codes, lines 16-18/279-281: lines wrong | lines | ±0 | 0 | 0 | 0 | 0 | confirmed |
| P1 | Active picture RMS difference | IRE | reported | +0.098 | +1.201 | +3.766 | — | reported |
| # | Measurement | Unit | Threshold | Min | Mean | Max | Frames outside | Verdict |
|---|-------------|------|-----------|-----|------|-----|----------------|---------|
| L1 | Blanking level (back porch), all normal-sync lines | IRE | ±1 | -0.074 | +0.006 | +0.089 | 0 | confirmed |
| L2 | Sync tip level, all normal-sync lines | IRE | ±1 | -0.035 | -0.002 | +0.030 | 0 | confirmed |
| L3b | VIRS black reference, lines 19/282 | IRE | ±1 | -0.008 | +0.000 | +0.008 | 0 | confirmed |
| L3l | VIRS luminance reference, lines 19/282 | IRE | ±1 | -0.007 | +0.001 | +0.011 | 0 | confirmed |
| L4 | NTC-7 white bar, line 20 | IRE | ±1 | -0.007 | +0.000 | +0.008 | 0 | confirmed |
| L5 | NTC-7 staircase treads, line 20 | IRE | ±1 | -0.056 | -0.004 | +0.045 | 0 | confirmed |
| C1 | VIRS chroma amplitude, decoded/truth − 1 | % | ±2 | -15.173 | -15.061 | -14.927 | 50 | refuted |
| C2 | VIRS chroma phase relative to burst | deg | ±1 | -3.319 | -3.062 | -2.819 | 50 | refuted |
| C3a | Staircase chroma amplitude (DG), decoded/truth − 1 | % | ±2 | -16.578 | -15.222 | -12.650 | 50 | refuted |
| C3p | Staircase chroma phase (DP) relative to burst | deg | ±1 | -4.491 | -1.923 | +0.255 | 50 | refuted |
| F1 0.5 | Multiburst 0.5 MHz, line 283 | dB | ±0.5 | -0.075 | -0.069 | -0.059 | 0 | confirmed |
| F1 1 | Multiburst 1 MHz, line 283 | dB | ±0.5 | -0.283 | -0.270 | -0.255 | 0 | confirmed |
| F1 2 | Multiburst 2 MHz, line 283 | dB | ±0.5 | -0.919 | -0.895 | -0.878 | 50 | refuted |
| F1 3 | Multiburst 3 MHz, line 283 | dB | ±0.5 | -1.473 | -1.452 | -1.422 | 50 | refuted |
| F1 3.58 | Multiburst 3.58 MHz, line 283 | dB | ±0.5 | -1.519 | -1.494 | -1.461 | 50 | refuted |
| F1 4.2 | Multiburst 4.2 MHz, line 283 | dB | reported | -1.236 | -1.210 | -1.178 | — | reported |
| F2a | 2T pulse amplitude, decoded/truth − 1 | % | reported | -3.122 | -3.009 | -2.892 | — | reported |
| F2d | 2T pulse half-amplitude duration difference | ns | reported | -2.873 | -2.344 | -1.873 | — | reported |
| F3g | 12.5T chroma-to-luma gain, decoded/truth − 1 | % | ±2 | -16.223 | -15.739 | -15.188 | 50 | refuted |
| F3d | 12.5T chroma-to-luma delay difference | ns | ±15 | -18.375 | -16.413 | -14.116 | 45 | refuted |
| T1 | 0H position difference, all normal-sync lines | ns | reported | +58.772 | +59.424 | +60.212 | — | reported |
| T2 | Burst phase at 0H (SC/H) difference | deg | reported | +0.840 | +1.822 | +2.880 | — | reported |
| V1 | FM codes, lines 10/273: lines wrong | lines | ±0 | 0 | 0 | 0 | 0 | confirmed |
| V2 | White flags, lines 11/274: lines wrong | lines | ±0 | 0 | 0 | 0 | 0 | confirmed |
| V3 | Biphase codes, lines 16-18/279-281: lines wrong | lines | ±0 | 0 | 0 | 0 | 0 | confirmed |
| P1 | Active picture RMS difference | IRE | reported | +0.064 | +12.533 | +27.382 | — | reported |

Discontinuities: lead-in frames 0-1 not decoded (before the first decoded frame); pictures 50-50 not decoded (after the last decoded frame).

#### Ideal disc, CLV, 10.1 m/s from 55 mm

ld-decode command: `ld-decode --NTSC clv.s16 clv_decoded`. Verdict: **refuted**.

| # | Measurement | Unit | Threshold | Min | Mean | Max | Frames outside | Verdict |
|---|-------------|------|-----------|-----|------|-----|----------------|---------|
| L1 | Blanking level (back porch), all normal-sync lines | IRE | ±1 | -0.089 | +0.058 | +0.298 | 0 | confirmed |
| L2 | Sync tip level, all normal-sync lines | IRE | ±1 | -0.010 | +0.047 | +0.084 | 0 | confirmed |
| L3b | VIRS black reference, lines 19/282 | IRE | ±1 | +0.048 | +0.059 | +0.070 | 0 | confirmed |
| L3l | VIRS luminance reference, lines 19/282 | IRE | ±1 | +0.041 | +0.063 | +0.080 | 0 | confirmed |
| L4 | NTC-7 white bar, line 20 | IRE | ±1 | +0.056 | +0.068 | +0.079 | 0 | confirmed |
| L5 | NTC-7 staircase treads, line 20 | IRE | ±1 | +0.022 | +0.075 | +0.145 | 0 | confirmed |
| C1 | VIRS chroma amplitude, decoded/truth − 1 | % | ±2 | -3.946 | -3.844 | -3.745 | 49 | refuted |
| C2 | VIRS chroma phase relative to burst | deg | ±1 | +0.528 | +1.115 | +1.545 | 46 | refuted |
| C3a | Staircase chroma amplitude (DG), decoded/truth − 1 | % | ±2 | -5.516 | -1.426 | +3.772 | 49 | refuted |
| C3p | Staircase chroma phase (DP) relative to burst | deg | ±1 | -0.531 | +1.010 | +2.678 | 49 | refuted |
| F1 0.5 | Multiburst 0.5 MHz, line 283 | dB | ±0.5 | -0.000 | +0.021 | +0.030 | 0 | confirmed |
| F1 1 | Multiburst 1 MHz, line 283 | dB | ±0.5 | -0.079 | -0.066 | -0.052 | 0 | confirmed |
| F1 2 | Multiburst 2 MHz, line 283 | dB | ±0.5 | -0.213 | -0.182 | -0.152 | 0 | confirmed |
| F1 3 | Multiburst 3 MHz, line 283 | dB | ±0.5 | -0.337 | -0.267 | -0.193 | 0 | confirmed |
| F1 3.58 | Multiburst 3.58 MHz, line 283 | dB | ±0.5 | -0.353 | -0.316 | -0.277 | 0 | confirmed |
| F1 4.2 | Multiburst 4.2 MHz, line 283 | dB | reported | -0.680 | -0.653 | -0.633 | — | reported |
| F2a | 2T pulse amplitude, decoded/truth − 1 | % | reported | +4.431 | +4.813 | +5.162 | — | reported |
| F2d | 2T pulse half-amplitude duration difference | ns | reported | -15.429 | -14.913 | -14.459 | — | reported |
| F3g | 12.5T chroma-to-luma gain, decoded/truth − 1 | % | ±2 | -3.380 | -2.972 | -2.599 | 49 | refuted |
| F3d | 12.5T chroma-to-luma delay difference | ns | ±15 | +10.286 | +13.361 | +16.111 | 7 | refuted |
| T1 | 0H position difference, all normal-sync lines | ns | reported | -8.655 | -4.308 | -2.675 | — | reported |
| T2 | Burst phase at 0H (SC/H) difference | deg | reported | -10.376 | -4.914 | -2.841 | — | reported |
| V1 | FM codes, lines 10/273: lines wrong | lines | ±0 | 0 | 0 | 0 | 0 | confirmed |
| V2 | White flags, lines 11/274: lines wrong | lines | ±0 | 0 | 0 | 0 | 0 | confirmed |
| V3 | Biphase codes, lines 16-18/279-281: lines wrong | lines | ±0 | 0 | 0 | 0 | 0 | confirmed |
| P1 | Active picture RMS difference | IRE | reported | +0.163 | +1.244 | +3.488 | — | reported |
| # | Measurement | Unit | Threshold | Min | Mean | Max | Frames outside | Verdict |
|---|-------------|------|-----------|-----|------|-----|----------------|---------|
| L1 | Blanking level (back porch), all normal-sync lines | IRE | ±1 | -0.268 | +0.019 | +0.298 | 0 | confirmed |
| L2 | Sync tip level, all normal-sync lines | IRE | ±1 | -0.089 | -0.002 | +0.213 | 0 | confirmed |
| L3b | VIRS black reference, lines 19/282 | IRE | ±1 | -0.016 | -0.000 | +0.012 | 0 | confirmed |
| L3l | VIRS luminance reference, lines 19/282 | IRE | ±1 | -0.015 | +0.001 | +0.016 | 0 | confirmed |
| L4 | NTC-7 white bar, line 20 | IRE | ±1 | -0.006 | +0.003 | +0.016 | 0 | confirmed |
| L5 | NTC-7 staircase treads, line 20 | IRE | ±1 | -0.141 | +0.001 | +0.140 | 0 | confirmed |
| C1 | VIRS chroma amplitude, decoded/truth − 1 | % | ±2 | -54.740 | -54.557 | -54.427 | 50 | refuted |
| C2 | VIRS chroma phase relative to burst | deg | ±1 | +0.203 | +3.454 | +6.147 | 50 | refuted |
| C3a | Staircase chroma amplitude (DG), decoded/truth − 1 | % | ±2 | -54.467 | -34.340 | -11.014 | 50 | refuted |
| C3p | Staircase chroma phase (DP) relative to burst | deg | ±1 | -10.328 | +0.881 | +12.585 | 50 | refuted |
| F1 0.5 | Multiburst 0.5 MHz, line 283 | dB | ±0.5 | -0.092 | -0.073 | -0.049 | 0 | confirmed |
| F1 1 | Multiburst 1 MHz, line 283 | dB | ±0.5 | -0.300 | -0.270 | -0.241 | 0 | confirmed |
| F1 2 | Multiburst 2 MHz, line 283 | dB | ±0.5 | -0.987 | -0.924 | -0.872 | 50 | refuted |
| F1 3 | Multiburst 3 MHz, line 283 | dB | ±0.5 | -1.777 | -1.479 | -1.184 | 50 | refuted |
| F1 3.58 | Multiburst 3.58 MHz, line 283 | dB | ±0.5 | -5.379 | -4.772 | -4.250 | 50 | refuted |
| F1 4.2 | Multiburst 4.2 MHz, line 283 | dB | reported | -7.066 | -6.737 | -6.465 | — | reported |
| F2a | 2T pulse amplitude, decoded/truth − 1 | % | reported | -12.913 | -10.601 | -8.268 | — | reported |
| F2d | 2T pulse half-amplitude duration difference | ns | reported | +16.497 | +23.068 | +29.411 | — | reported |
| F3g | 12.5T chroma-to-luma gain, decoded/truth − 1 | % | ±2 | -39.511 | -37.177 | -34.614 | 50 | refuted |
| F3d | 12.5T chroma-to-luma delay difference | ns | ±15 | -84.762 | -41.112 | -12.629 | 49 | refuted |
| T1 | 0H position difference, all normal-sync lines | ns | reported | +47.991 | +58.953 | +66.804 | — | reported |
| T2 | Burst phase at 0H (SC/H) difference | deg | reported | -14.302 | +0.903 | +12.626 | — | reported |
| V1 | FM codes, lines 10/273: lines wrong | lines | ±0 | 0 | 0 | 0 | 0 | confirmed |
| V2 | White flags, lines 11/274: lines wrong | lines | ±0 | 0 | 0 | 0 | 0 | confirmed |
| V3 | Biphase codes, lines 16-18/279-281: lines wrong | lines | ±0 | 0 | 0 | 0 | 0 | confirmed |
| P1 | Active picture RMS difference | IRE | reported | +0.541 | +11.385 | +25.061 | — | reported |

Discontinuities: lead-in frames 0-1 not decoded (before the first decoded frame); pictures 50-50 not decoded (after the last decoded frame).

### Triage (plan Task 7.5)

Every refuted prediction is classified below. The evidence, and what would
settle each unattributed discrepancy, are in
[ld-decode-findings.md](ld-decode-findings.md).

| Refuted | Baselines | Class | Evidence |
|---------|-----------|-------|----------|
| C1, C3a, F1 3.58 MHz, F3g (chroma level and response), before the pin update | disc baselines | Measurement (corrected) | The truth's colour burst lasted 7.25 cycles from 5.63 µs, short of the 9 ± 1 cycles from 5.3 µs that IEC 60857 §9.1.2 and BT.470-6 require (videosynth#32). ld-decode measured it low and over-corrected chroma (C1 +9.5, +11.3 and +6.9 %). videosynth `cd9e698` renders the standard burst (5.34 µs, 9.0 cycles), and C1, F1 3.58 MHz and F3g now confirm at 55 and 145 mm (ld-decode-findings.md, "The colour burst") |
| C1, F3g (chroma level) | CLV | Unattributed (U1) | C1 −3.8 %, F3g −3.0 %; F1 3.58 MHz confirms. At 55 mm on CLV the upper chroma sidebands lie near the optical cut-off, where the RF cannot be checked against the truth (ld-decode-findings.md, reason 2) |
| C1, C3a, F3g (chroma level) | carrier only | Unattributed (U1) | The reference decoder recovers chroma on the carrier diagnostic within 0.2 %, so the FM signal is right. ld-decode reads C1 +4.4 % there with its burst-driven correction (−9.3 % without). ld-decode is not built for MTF-free RF |
| F3d (chroma-to-luma delay) | all four (ld-decode) | Unattributed (U2) | The reference decoder with the §9.1.7 playback equaliser reads +2.8 ns on the carrier diagnostic; ld-decode adds about 116 ns against the 80 ns the pre-distortion presumes. At 55 mm the mean is +12.5 ns, with one frame outside. ld-decode shifts six real discs' timing by the same +34 to +42 ns as ld-creator's RF, but the discs fall into two groups about 30 ns apart, and their own VITS timing is unknown |
| C2, C3p, and C3a's spread (chroma phase, differential phase and gain) | all (C2: not at 145 mm) | Unattributed (U4) | The reference decoder reads +0.05° and within ±0.5° on the carrier diagnostic. Every real disc compared decodes with two to four times ld-creator's differential phase and gain, but through the IEC chain the two do not differ |
| F2a (2T amplitude), before the pin update | — | Measurement (corrected) | The truth's 2T was narrowed by videosynth's rise-time gate ([videosynth#39](https://github.com/decode-orc/videosynth/issues/39)), so the reference decoder read +4.7 % and F2a was reported. On the pinned truth the reference decoder reads +0.06 %, and F2a is judged ([Baselines at videosynth `a7c0467`](#baselines-at-videosynth-a7c0467)) |
| F2a (2T amplitude) | carrier only (ld-decode) | Unattributed (U3) | +1.96 %, 12 of 49 frames outside ±2 %, at `a7c0467`; the reference decoder reads +0.06 % on the same RF, and ld-decode confirms F2a on every disc baseline. Its defaults lift the carrier diagnostic's multiburst (+0.48 dB at 3 MHz, −1.05 dB at 4.2 MHz), which raises a 2T pulse's peak |
| Every chroma row of the MTF bisection run | `cav_inner_equalised` (diagnostic) | Measurement (the run's design) | At 55 mm the S12 equaliser tapers to zero over 10.9–13.09 MHz, where the upper chroma sideband lies |

No discrepancy is a model finding: S2–S5 decode to the truth through the
reference decoder, and S6–S13 do too at 145 mm with the `ideal` capture.
None is a lead-in shortfall: no failure is confined to the first programme
frames. None is a decoder finding:
ld-decode is calibrated on real discs, and the real captures compared (six
discs, one player) differ from each other by about 3 dB in recorded chroma
and 30 ns in chroma timing. None of the discs' own VITS are known, so they
show where ld-creator's RF sits among real discs, not which is right (see
"Triage classes" and ld-decode-findings.md, "The real capture" and "Other
discs").

### Disc impairments (plan Task 8.5)

Each deterministic impairment of Phase 8 is judged by an A/B round trip.
The impaired project differs from its baseline only in the impairment's
keys. Both RFs are decoded by `ld-decode --NTSC` with its defaults, and both
decodes are scored against the truth. For each measurement, the change of
every paired frame from the baseline's value is compared with the
measurement's threshold. The A/B verdict is **confirmed** when every frame
changed by no more than the threshold, so the baseline's own unattributed
offsets (U1–U4) cancel. Reported measurements give their mean change only.

**Hypothesis.** For a disc inside its IEC 60857 tolerances, a decoder that
meets the standard recovers the same picture as from the ideal disc: every
judged measurement's A/B change is within its threshold. A refuted A/B
prediction is triaged as in Task 7.5.

**What the RF carries** (derived in the stage notes before the runs; not
fitted to them):

| Effect | Setting | Change in the RF | Expected in the decode, if not corrected |
|--------|---------|------------------|------------------------------------------|
| Eccentricity ([S10](disc-model/s10-playback-mechanics.md)) | 51.7 µm at 55 mm | All frequencies scaled by 1 ± 9.4·10⁻⁴ at 30 Hz (±7.6 kHz, ±0.63 IRE at blanking); time base 9.98 µs p-p | A decoder that converts frequency to IRE with fixed constants reads levels up to ±0.61 IRE off, with the sign set by the line's place in the frame (line 20 +0.61, line 282 −0.61 IRE). A time-base correction that aligns each line at its sync only lets chroma phase drift by up to 77° by the end of the line |
| Time-base error ([S10](disc-model/s10-playback-mechanics.md)) | 9.9 µs p-p at 30 Hz; 0.62 µs at 120 Hz | Rate modulation 9.3·10⁻⁴; 2.3·10⁻⁴ | As eccentricity, scaled |
| Cutting exposure ([S8](disc-model/s08-disc-cutter.md)) | 0.6 µm, θ = 0.5 | Edges move only where neighbouring pits differ | No change |
| Cutting exposure | θ = 0.4–0.6 | Duty cycle 61–39 % at 55 mm, so a carrier 2nd harmonic; above the readout cut-off at 55 mm, passed at 145 mm | No change in the video band: the zero-crossing midpoints, which carry the FM, do not move |
| Pit geometry ([S9](disc-model/s09-disc-replicator.md)) | 0.8 µm, 45° | RF level −3.3 dB; MTF shape tilted | Chroma +0.72 dB (+8.6 %), F1 at 2/3/4.2 MHz +0.33/+0.59/+0.83 dB |
| Pit geometry | 0.6 / 0.7 / 1.0 µm | | Chroma +0.84 / +0.76 / +0.51 dB |
| Focus ([S11](disc-model/s11-optical-readout.md)) | ±1.3 µm at 55 mm | RF level −0.41 dB | Chroma −0.01 dB; within 0.04 dB at every F1 frequency |
| Focus | 2.49 µm at 145 mm; 1.3 µm CLV | | Chroma +0.12 dB; −0.04 dB |
| Tilt ([S11](disc-model/s11-optical-readout.md)) | 7.07 + 7.07 mrad | RF level −0.22 dB; spot asymmetric | Chroma −0.18 dB (−2.1 %); chroma–luma delay −7.9 ns (corrected after the runs: +16.6 ns) |
| Tilt | 10 mrad tangential | RF level −0.29 dB | Chroma −0.27 dB (−3.1 %); chroma–luma delay −11.0 ns (corrected after the runs: +23.2 ns) |
| Tilt | 10 mrad radial | RF level −0.14 dB | Chroma −0.08 dB (−0.9 %) |

The decode columns use the narrow-band estimate `(b + ā)/2` at the 40 IRE
carrier (8.59 MHz, 55 mm) against the ideal disc's, and assume ld-decode
compensates the nominal readout MTF only. On that assumption the
predictions are:

- the pit-geometry settings refute C1 (beyond ±2 %) and F1 at 3.58 MHz
  (beyond ±0.5 dB);
- the 10 mrad tangential tilt refutes C1, just beyond ±2 %;
- no setting moves F3d beyond ±15 ns.

A decoder that measures and corrects the response would show none of
these.

**Run.** `scripts/round_trip.py --baselines cav_inner cav_outer clv
--variants --sweep --no-reference`, ld-creator `21548e4` with the working
tree. The tools are the Phase 7 baselines' (videosynth `cd9e698`,
ld-decode `8.0.0pre1+git.d6055b3`). The three baselines reproduce their
Phase 7 RF hashes (`ebb415c9…`, `8378714e…`, `c136539e…`), so the A/B
reference is the recorded baseline. Every run pairs 97 decoded frames with
the truth.

**Results.** Mean change over the paired frames, in the measurement's unit;
"largest" is the largest single-frame change. Every level (L1–L5) changed by
at most 0.25 IRE in any frame of any run, and every VBI code (V1–V3) is
unchanged.

| Run | Against | A/B verdict | Refuted (mean / largest frame change) | C1 % | F1 3.58 dB | F3g % | F3d ns | RF SHA-256 (first 16) |
|---|---|---|---|---|---|---|---|---|
| `cav_inner_eccentric` | cav_inner | refuted | C3p +0.01 / +1.08 | +0.03 | +0.01 | -0.19 | +0.5 | `5129de3dc4c8f019` |
| `cav_inner_exposure` | cav_inner | refuted | C1 +4.29 / +4.68; C3a +2.72 / +6.63; F3g +3.88 / +4.30 | +4.29 | +0.26 | +3.88 | -1.7 | `7c5c428c437412a7` |
| `cav_inner_focus` | cav_inner | refuted | C3a -1.12 / -3.09; C3p -0.02 / -1.23 | -1.73 | -0.11 | -1.21 | +1.0 | `f544ee0b28c91d59` |
| `cav_inner_impaired` | cav_inner | refuted | C3a +0.68 / +4.67; C3p -0.15 / +1.84; F3d +22.02 / +29.00 | +1.14 | +0.03 | +1.37 | +22.0 | `2403887fb4b675e1` |
| `cav_inner_pit_geometry` | cav_inner | refuted | C3a -1.08 / -3.79; C3p +0.11 / +1.56; F3g -1.62 / -2.08 | -1.72 | -0.20 | -1.62 | +0.2 | `ee88367c6f3e7dba` |
| `cav_inner_tilt` | cav_inner | refuted | C3p +0.02 / +1.17; F3d +20.88 / +24.94 | -0.73 | -0.05 | -0.39 | +20.9 | `23808dace29a6e58` |
| `sweep_eccentricity_10` | cav_inner | confirmed | — | +0.03 | -0.00 | -0.04 | +0.1 | `865089439df4b061` |
| `sweep_eccentricity_25` | cav_inner | refuted | C3p +0.00 / +1.53 | +0.03 | +0.00 | -0.01 | +0.2 | `7a6adc4798ffbd32` |
| `sweep_eccentricity_40` | cav_inner | refuted | C3p +0.00 / -1.16 | +0.01 | +0.00 | -0.11 | +0.5 | `463dc75e1e405096` |
| `sweep_eccentricity_145mm` | cav_outer | confirmed | — | -0.01 | -0.00 | +0.03 | +0.2 | `6ca46a39d5d5955f` |
| `sweep_eccentricity_90` ¹ | cav_inner | refuted | C3p +0.00 / +1.02 | +0.03 | +0.02 | -0.24 | +0.4 | `ee7b851a11b40819` |
| `sweep_eccentricity_90_145mm` ¹ | cav_outer | confirmed | — | -0.01 | -0.00 | +0.01 | +0.2 | `6cc1b082fdca0ff5` |
| `sweep_time_base_30hz` | cav_inner | refuted | C3p +0.04 / +1.44 | +0.00 | +0.01 | -0.13 | +0.4 | `37692a7eeb3f4da8` |
| `sweep_time_base_120hz` | cav_inner | refuted | C3p +0.05 / +1.29 | +0.10 | -0.00 | +0.09 | -0.0 | `b1e3ff53f6f5754c` |
| `sweep_exposure_threshold_0p4` | cav_inner | refuted | C1 +8.09 / +8.54; C2 +0.12 / +2.16; C3a +7.48 / +12.97; C3p +0.16 / -4.45; F1 3 +0.60 / +0.73; F1 3.58 +0.62 / +0.73; F3g +9.28 / +11.04 | +8.09 | +0.62 | +9.28 | -2.5 | `2fcf12a5e4f49673` |
| `sweep_exposure_threshold_0p45` | cav_inner | refuted | C1 +5.15 / +5.50; C2 +0.01 / +1.42; C3a +3.10 / +9.02; C3p +0.01 / +2.44; F3g +4.39 / +5.36 | +5.15 | +0.30 | +4.39 | -1.4 | `3d4a8a666796e535` |
| `sweep_exposure_threshold_0p55` | cav_inner | refuted | C1 -4.03 / -30.88; C2 +0.22 / +1.51; C3a -6.42 / -36.83; C3p +0.03 / -2.10; F1 3 -0.21 / -1.96; F1 3.58 -0.61 / -3.49; F3g -5.07 / -31.58 | -4.03 | -0.61 | -5.07 | -1.6 | `f60bcffb2ccbfb3f` |
| `sweep_exposure_threshold_0p6` | cav_inner | refuted | C1 -25.95 / -26.19; C2 +0.20 / +2.19; C3a -26.86 / -30.24; C3p -0.06 / -3.70; F1 3 -1.41 / -1.53; F1 3.58 -2.75 / -2.89; F3g -25.21 / -26.34 | -25.95 | -2.75 | -25.21 | -1.5 | `32975ce3ef1e36af` |
| `sweep_cutting_spot_0p3` | cav_inner | confirmed | — | +0.01 | +0.00 | +0.01 | +0.0 | `257a87ffe06c7af6` |
| `sweep_cutting_spot_0p8` | cav_inner | refuted | C1 +5.10 / +5.75; C3a +4.34 / +7.06; C3p -0.07 / -1.02; F1 3 +0.84 / +0.90; F1 3.58 +0.40 / +0.53; F3g +8.98 / +9.93 | +5.10 | +0.40 | +8.98 | -3.3 | `3bd308a418354d6e` |
| `sweep_exposure_threshold_0p4_145mm` | cav_outer | confirmed | — | -0.04 | -0.00 | -0.01 | +0.2 | `7c304781b0f4ad0a` |
| `sweep_pit_width_0p6` | cav_inner | refuted | C1 -1.98 / -2.23; C3a -1.37 / -4.11; C3p +0.09 / +1.53; F3g -1.99 / -2.59 | -1.98 | -0.25 | -1.99 | +0.9 | `1d034bcb1688d1cb` |
| `sweep_pit_width_0p7` | cav_inner | refuted | C1 -1.85 / -2.03; C3a -1.22 / -3.68; C3p +0.10 / -1.28; F3g -1.77 / -2.12 | -1.85 | -0.22 | -1.77 | +0.4 | `679883bd89777e8b` |
| `sweep_pit_width_1` | cav_inner | refuted | C1 -2.35 / -2.57; C3a -1.38 / -3.93; C3p +0.05 / +1.25; F3g -1.97 / -2.44 | -2.35 | -0.23 | -1.97 | +0.2 | `5bd40305196cd935` |
| `sweep_pit_depth_0p8` | cav_inner | refuted | C3a -1.00 / -3.26; C3p +0.12 / +1.71 | -1.59 | -0.19 | -1.47 | +0.2 | `5c0bff44b2d6bddb` |
| `sweep_focus_m1p3` | cav_inner | refuted | C3a -1.12 / -3.09; C3p -0.02 / -1.23 | -1.73 | -0.11 | -1.21 | +1.0 | `f544ee0b28c91d59` |
| `sweep_focus_0p65` | cav_inner | confirmed | — | -0.43 | -0.03 | -0.27 | +0.6 | `4bcdee14e7224f26` |
| `sweep_focus_145mm` | cav_outer | confirmed | — | +0.01 | -0.00 | -0.05 | -0.2 | `5da065076a717ea2` |
| `sweep_focus_clv` | clv | refuted | C3a -0.81 / -2.54; C3p +0.03 / -1.63 | -1.35 | -0.07 | -0.92 | +0.5 | `891d7ef6d7d9aa59` |
| `sweep_radial_tilt_10` | cav_inner | refuted | C3p -0.01 / -1.02 | -0.86 | -0.06 | -0.58 | +0.5 | `c70ff9aca34274cc` |
| `sweep_tangential_tilt_10` | cav_inner | refuted | C3p +0.04 / -1.16; F3d +29.24 / +35.97 | -0.36 | -0.03 | -0.12 | +29.2 | `67b63415c3ccf451` |

¹ Added by the outliers plan's Task 6.3 (R10), beyond §4.19.1 with
`allow_out_of_tolerance`; see ["Rerun (outliers plan Task
6.3)"](#rerun-outliers-plan-task-63).

**Against the predictions.**

- **Eccentricity and time-base error.** No measurement changes beyond
  0.2 % or 0.5 ns on average, at any setting up to the §4.19.1 limit, at 55
  and 145 mm. Levels are unchanged (L4 within 0.03 IRE). So ld-decode
  removes both the ±0.63 IRE frequency swing and the 10 µs timing swing;
  neither raw effect of the table above appears. Confirmed, apart from the
  C3p scatter below.
- **Cutting exposure at its sourced default** (0.6 µm, θ = ½): refuted.
  C1 is +4.3 % and F3g +3.9 %, where no change was predicted. The 0.3 µm
  spot changes nothing; the 0.8 µm spot gives C1 +5.1 %. The edges are as
  the model gives them (S8 note, independent check, 10⁻¹⁵ m). The
  prediction missed the cutting spot's own MTF. Blurring the binary FM
  pattern before the threshold weights its sidebands unequally, as the
  readout MTF does, and the threshold keeps the result in the cut
  (Isailović §2.6 describes an aperture corrector in the recorder that equalises the cut's amplitude across the carrier band). The narrow-band
  estimate with the Gaussian spot's transfer, `exp(−2π²σ²ν²)`, gives
  +10 % at 3.58 MHz. The sign agrees and the size does not; this was worked
  out after the runs.
- **Cutting threshold away from ½.** θ = 0.4 and 0.45 raise C1 by 8.1 % and
  5.2 %; θ = 0.55 and 0.6 lower it by 4.0 % (up to 31 % in single frames)
  and 26 %. No edge is lost (D5 has every D4 edge at 0.55 and 0.6). The
  reference demodulator also sees the chroma change on the 0.55 and 0.6
  RF (C1 +10.7 % and +11.4 %, A/B against its own decode of the baseline),
  so the change is in the RF. The two decoders move in opposite directions.
  At 145 mm θ = 0.4 changes nothing.
- **Pit geometry**: C1 −1.6 to −2.35 % and F3g −1.5 to −2.0 % for widths of
  0.6–1.0 µm, roughly independent of width. The prediction was +8.6 %
  without burst normalisation and, worked out after the runs with chroma
  referred to the burst's carrier as ld-decode's correction does, +1.9 to
  +2.5 %. The sign disagrees. The RF carries the modelled geometry: the
  photocurrent's harmonics equal an independent integration of `H_eff`
  within 2·10⁻⁸ (S9 note, independent check).
- **Focus**: ±1.3 µm gives C1 −1.7 % (predicted −1.0 %, burst-referred), and
  0.65 µm gives −0.4 %. At 145 mm (2.49 µm) nothing changes, and on CLV
  1.3 µm gives −1.35 %.
- **Tilt**: radial 10 mrad gives C1 −0.9 %. Tangential tilt moves F3d by
  +29.2 ns (10 mrad) and +20.9 ns (7.07 + 7.07 mrad), beyond ±15 ns. The
  pre-run prediction had the wrong sign and size (−11, −7.9 ns) because of
  two errors in the prediction script. It took the phase of the
  narrow-band gain instead of its slope (phase delay instead of group
  delay). It also applied H, where the spot delivers a spatial frequency in
  time through H* (S11 note: the spot at x_s sees the pattern through
  LSF(x − x_s)). Corrected after the runs, the prediction is +23.2 and
  +16.6 ns, so the decode follows the RF within about 6 ns. The video's
  common delay (predicted −39 ns) disappears in ld-decode's line
  alignment: T1 changes by −1.8 ns.
- **Together**: F3d +22.0 ns (the tilt), C1 +1.1 % (exposure and geometry
  partly cancelling).
- **C3p and C3a scatter.** Every run except four (eccentricity 10 µm,
  0.3 µm spot, 0.65 µm focus and the 145 mm points) has single frames whose
  C3p changes by 1.0–1.8° (up to 4.4° with an off-centre threshold) or
  whose C3a changes by 2–5 %, with mean changes below 0.2° and 1.4 %. The
  changes come in single frames, not as offsets: ld-decode's
  differential-phase reading responds frame by frame to RF changes that
  leave every other measurement unchanged.

**Triage.**

| Refuted (A/B) | Runs | Class | Evidence |
|---------------|------|-------|----------|
| F3d | tangential tilt | Disc effect | The RF carries the delay. The fitted reference reads the tilt's change +26.0 ns (10 mrad) and +19.3 ns (7.07 + 7.07 mrad) through the full-readout derivation with S13's filter, and +29.4 ns (10 mrad) fed ld-creator's own edges; ld-decode reads +29 and +21 ns. The fit reads a known delay through the tilt within 0.01 ns. The +2.3 ns once read here was the instantaneous frequency's, with the capture filter left in ([HLD open-points plan](hld-open-points-plan.md) Task 5.2) |
| C1, C3a, F1 3.58 MHz, F3g | cutting exposure (0.6–0.8 µm spot; θ ≠ ½) | Unattributed (U5) | The edges are the model's. The chroma change at θ = ½ follows in sign from the cutting spot's MTF. Away from ½ the reference demodulator and ld-decode disagree in sign. Whether real recorders leave this in the cut (or correct it with an aperture corrector, Isailović §2.6) is not known |
| C1, C3a, F3g | pit geometry; focus ±1.3 µm (C3a) | Unattributed (U6) | The RF carries the modelled geometry, but ld-decode's chroma change has the opposite sign to the narrow-band estimate. The geometry is itself the linear model's least certain part (S11 note, Assumptions; plan Task 10.1) |
| C3p, C3a (single frames) | most | Unattributed (U4) | Frame-by-frame scatter of ld-decode's differential phase and gain under small RF changes, with means below 0.2° and 1.4 % |

No A/B discrepancy is a model finding: every impaired stage matches its
note by the unit tests and the independent checks. None is a decoder
finding: no real capture has been compared for these effects.

### Disc impairments through the full readout (outliers plan Task 2.4)

The Phase 8 predictions above used the narrow-band estimate, which holds
only for a small modulation index. The VIRS chroma and the 12.5T pulse
deviate the carrier by several hundred kilohertz at 3.58 MHz, so this
prediction carries the actual lines through the whole disc instead
(`scripts/chroma_prediction.py`, nothing from ld-creator):

1. the truth's line 19 (VIRS) and line 20 (NTC-7 composite), frame 10,
   each periodic in its line;
2. §9.1.7 pre-distortion, §9.2.4 pre-emphasis and FM at §9.2.1–9.2.3;
3. the ideal limiter (S7), then the Gaussian-spot exposure (S8);
4. the pit train's exact Fourier series times the readout transfer of the
   run, at its track speed, through H* (`rf_analysis.py`'s independent
   quadratures for stripes, pit geometry and the aberrated spot);
5. the capture's mean removed (S13): with the linear readout the mean is
   the duty cycle times G₀, which never reaches the FM band, so it changes
   nothing here;
6. the reference demodulator's decode (FM band, nominal H divided out,
   de-emphasis, video low-pass, playback equaliser);
7. the comparator's C1, B1 (burst on line 19), C1b (C1 against B1), F3g and
   F3d.

Each case is against the same chain on the ideal disc at its speed. It is
written before the reference demodulator was run on these RFs. The
reference demodulator does not scale chroma by the burst, so it is
compared on C1; ld-decode scales by the burst, so it is compared on C1b.
The capture's DdD filter (S13) is common to A and B and left out.

| Case | C1 % | B1 % | C1b % | F3g % | F3d ns |
|---|---|---|---|---|---|
| Exposure 0.6 µm, θ ½ (`cav_inner_exposure`) | +12.32 | +7.62 | +4.37 | +10.48 | −1.6 |
| Exposure θ 0.4 | +13.13 | +7.09 | +5.64 | +10.47 | +1.4 |
| Exposure θ 0.45 | +12.34 | +7.33 | +4.67 | +10.21 | +0.2 |
| Exposure θ 0.55 | +12.89 | +7.97 | +4.56 | +11.14 | −4.1 |
| Exposure θ 0.6 | +14.31 | +8.51 | +5.34 | +12.46 | −7.7 |
| Exposure θ 0.4, CAV 145 mm | +0.20 | +0.25 | −0.05 | +0.15 | −0.0 |
| Cutting spot 0.3 µm | +0.01 | +0.00 | +0.01 | +0.00 | −0.0 |
| Cutting spot 0.8 µm | +57.87 | +41.05 | +11.92 | +50.16 | −4.9 |
| Pit 0.8 µm, 45° (`cav_inner_pit_geometry`) | −16.79 | −11.03 | −6.47 | −14.08 | −0.5 |
| Pit 0.6 µm, vertical | −16.62 | −11.36 | −5.94 | −14.12 | −0.8 |
| Pit 0.7 µm, vertical | −16.78 | −11.22 | −6.26 | −14.16 | −0.6 |
| Pit 1.0 µm, vertical | −17.11 | −10.52 | −7.36 | −14.06 | +0.1 |
| Focus ±1.3 µm (`cav_inner_focus`, `sweep_focus_m1p3`) | +1.46 | +2.46 | −0.97 | +1.79 | +0.4 |
| Focus 0.65 µm | +0.36 | +0.60 | −0.24 | +0.44 | +0.1 |
| Focus 2.49 µm, CAV 145 mm | +0.40 | +0.13 | +0.27 | +0.32 | −0.1 |
| Focus 1.3 µm, CLV | −1.17 | +2.44 | −3.52 | +0.96 | +0.8 |
| Radial tilt 10 mrad | −0.05 | +0.60 | −0.65 | +0.19 | +0.3 |
| Tangential tilt 10 mrad | −8.93 | −2.55 | −6.54 | −5.83 | +1.0 |
| Tilt 7.07 + 7.07 mrad (`cav_inner_tilt`) | −4.54 | −0.18 | −4.37 | −2.69 | +0.8 |

Against the truth, the same chain on the ideal disc gives C1 −8.87 % at
55 mm, −0.01 % at 145 mm and −49.9 % on CLV at 10.1 m/s. The reference
demodulator zeroes the band where the nominal H is below 0.005, and at the
inner speeds that removes the VIRS chroma's upper sideband (the 70 IRE
carrier plus 3.58 MHz is 12.5 MHz, against a cut-off of 13.1 MHz at 55 mm
and 12.8 MHz at 10.1 m/s). These offsets are common to A and B.

**Against the narrow-band predictions.** The full readout changes three of
them:

- the 0.6 µm cutting spot gives C1b +4.37 %, not +10 %;
- pit geometry gives −5.9 to −7.4 %, the sign ld-decode measured, where
  the narrow-band estimate gave +1.9 to +2.5 %;
- tangential tilt gives a chroma–luma delay of +1.0 ns, not +23.2 ns
  (10 mrad), but C1b −6.5 %.

The last is checked on the RF in the results below.

**Results.** These are restated, with the prediction and the reference
both fitting the FM and compared as ratios, in
[The fitted reference demodulator](#the-fitted-reference-demodulator-hld-open-points-plan-task-57),
and with the capture filter divided out in
[The capture filter's inverse](#the-capture-filters-inverse-hld-open-points-plan-task-52).
`scripts/round_trip.py --reuse` decoded each Phase 8 RF with
the reference demodulator. Its change from its own decode of the baseline
is reported beside ld-decode's. The eccentric disc is left out: the
reference demodulator has no time-base correction.

The prediction above leaves out the capture's DdD filter, and the RFs
carry it. Including it (`--capture-filter`: `fit_ddd_filter.py`'s netlist
at the register's fitted values, added after these results were seen)
reproduces the reference demodulator's absolute offset at 145 mm: the
chain gives C1 −15.14 % on the ideal disc against the truth, and the
reference demodulator reads −15.06 % (baseline results above). So the
table compares that version.

| Run | Prediction C1 % | Reference C1 % | Prediction C1b % | Reference C1b % | ld-decode C1 % | Prediction F3d ns | Reference F3d ns | ld-decode F3d ns |
|---|---|---|---|---|---|---|---|---|
| Exposure 0.6 µm, θ ½ | +12.39 | +10.37 | +4.40 | +4.47 | +4.29 | −1.8 | −0.5 | −1.7 |
| θ 0.4 | +14.22 | +11.36 | +5.04 | +4.67 | +8.09 | −3.0 | −4.3 | −2.5 |
| θ 0.45 | +12.64 | +10.39 | +4.32 | +4.39 | +5.15 | −1.6 | +0.7 | −1.4 |
| θ 0.55 | +13.14 | +10.74 | +5.02 | +4.72 | −4.03 | −3.2 | −1.6 | −1.6 |
| θ 0.6 | +15.27 | +11.40 | +6.30 | +5.24 | −25.95 | −6.1 | +0.6 | −1.5 |
| θ 0.4, CAV 145 mm | −0.07 | −0.09 | −1.14 | −0.05 | −0.04 | −0.0 | −0.1 | +0.2 |
| Spot 0.3 µm | +0.01 | +0.01 | +0.01 | +0.03 | +0.01 | −0.0 | +0.1 | +0.0 |
| Spot 0.8 µm | +58.39 | +48.41 | +11.98 | +11.69 | +5.10 | −5.8 | −3.6 | −3.3 |
| Pit 0.8 µm, 45° | −14.80 | −14.36 | −6.14 | −8.04 | −1.72 | −6.9 | −4.3 | +0.2 |
| Pit 0.6 µm | −14.52 | −14.13 | −5.65 | −7.45 | −1.98 | −7.3 | −2.5 | +0.9 |
| Pit 0.7 µm | −14.74 | −13.92 | −5.94 | −7.14 | −1.85 | −7.1 | −1.5 | +0.4 |
| Pit 1.0 µm | −15.32 | −14.06 | −6.96 | −7.99 | −2.35 | −6.2 | −1.8 | +0.2 |
| Focus ±1.3 µm | +1.30 | +1.40 | −0.99 | −0.56 | −1.73 | +0.5 | +1.3 | +1.0 |
| Focus 0.65 µm | +0.32 | +0.56 | −0.25 | +0.25 | −0.43 | +0.1 | +1.2 | +0.6 |
| Focus 2.49 µm, 145 mm | +0.78 | +0.66 | +0.19 | +0.18 | +0.01 | −0.8 | −0.9 | −0.2 |
| Focus 1.3 µm, CLV | −1.17 | −0.53 | −3.38 | −1.77 | −1.35 | +0.6 | +2.7 | +0.5 |
| Radial tilt 10 mrad | −0.14 | +0.23 | −0.64 | −0.38 | −0.86 | +0.3 | +0.1 | +0.5 |
| Tangential tilt 10 mrad | −4.16 | −3.02 | −7.05 | −4.96 | −0.36 | +2.0 | +2.3 | +29.2 |
| Tilt 7.07 + 7.07 mrad | −1.10 | −0.45 | −4.19 | −2.83 | −0.73 | +1.7 | +0.1 | +20.9 |

Against the outliers plan's acceptance (the reference demodulator's change
predicted within 0.5 % in chroma and 2 ns in delay):

- **Tilt (P6), the delay: met by this decode, which does not read it.**
  The instantaneous-frequency decode here read +2.3 ns (10 mrad
  tangential) and +0.1 ns (7.07 + 7.07 mrad), predicted +2.0 and +1.7 ns.
  The fitted reference, dividing by S13's filter, reads the same RFs'
  change as +26.0 and +19.3 ns through this derivation, and +29.4 ns from
  ld-creator's own edges, where ld-decode reads +29.2 and +20.9 ns: the
  RF carries the delay ([HLD open-points plan](hld-open-points-plan.md)
  Task 5.2).
- **Focus at 55 and 145 mm, radial tilt, the 0.3 µm spot, θ 0.4 at 145 mm
  and pits of 0.6 and 0.8 µm: met in C1** (within 0.44 %).
- **Not met.** Five cases are outside 0.5 % in C1:
  - the exposure threshold away from 0.3 µm: C1 too large by 2.0–3.9 %,
    and the 0.8 µm spot by 10 %, though C1b, which is what a
    burst-referred decoder reads, is within 0.4 % at θ ½ and 0.45 and
    within 1.1 % elsewhere;
  - pits of 0.7 and 1.0 µm: 0.8 and 1.3 %;
  - tangential tilt: 1.1 %;
  - the combined tilt: 0.65 %;
  - focus on CLV: 0.64 %.

  The pits' delay is also predicted 2.6–5.6 ns more negative than read.
  The derivation takes one line as periodic and a single frame, and the
  RF is rendered by S8–S13 with their own discretisations. The next step
  is the plan's bisection: synthesise the exposure case's pit train from
  the derivation, render it, and compare it with the RF sample by sample.

**ld-decode against the RF.**

- *Exposure.* At θ ½ and 0.45, ld-decode's C1 follows the RF's
  burst-referred chroma (+4.29 against +4.47 %, +5.15 against +4.39 %). At
  0.4, 0.55 and 0.6 it departs by +3.4, −8.8 and −31.2 %, where the RF's
  C1b stays at +4.7 to +5.2 %. Away from ½ the duty cycle adds a carrier
  second harmonic, and ld-decode's response to it is the difference.
- *Pit geometry.* The RF's burst-referred chroma falls 7.1–8.0 %, and
  ld-decode's 1.6–2.4 %.
- *Tilt.* The RF's burst-referred chroma falls 5.0 % (tangential), and
  ld-decode's 0.4 %.

ld-decode's chroma servo (its inverse-MTF strength, set from the burst
level; finding U7) re-equalises the response, so it is not expected to
follow C1b where the change is a change of MTF shape.

### Noise, crosstalk and the player (plan Task 9.4)

Each Phase 9 effect is judged by an A/B round trip, as in Task 8.5.
Crosstalk and tracking offset need the S9 pit geometry, so they are judged
against the same pits without them (`cav_inner_pit_geometry`, or a sweep
reference at the same pitch, radius or format); the rest against the ideal
baseline.

**What the RF carries** (S9, S11 and S12 notes, checked independently
before the runs by `scripts/verify_stages.py`):

| Effect | Setting | Change in the RF | Expected in the decode |
|--------|---------|------------------|------------------------|
| Surface noise ([S9](disc-model/s09-disc-replicator.md)) | 60 dB (typical) to the §12.2.2 limit | Noise shaped by the readout MTF, fixed to the disc | Video SNR at blanking for a flat receiver: 35.2 dB at 55 mm for 60 dB; 30 dB at the limit. Random changes in every frame's measurements, no mean change |
| Detector noise ([S12](disc-model/s12-player-front-end.md)) | 70 and 60 dB | White noise to 40 MHz | As above, smaller |
| Player profile `bbc_vlp830` | Fig. 8 | −0.23 dB at the carrier, −0.62 dB at 12 MHz, 22–27 ns delay | A small chroma change and a common delay, which line alignment removes |
| Crosstalk ([S11](disc-model/s11-optical-readout.md)) | 0.8 µm pits, 1.4–2.0 µm pitch, 55 and 145 mm, CLV | Each neighbour −46 to −72 dB | A faint copy of the neighbouring frames (CAV); no judged measurement changes |
| Tracking offset | 0.1, 0.2 µm, with crosstalk | Signal −0.19 / −0.75 dB; crosstalk changes | As crosstalk |

**Run.** `scripts/round_trip.py --baselines cav_inner cav_outer clv
--no-reference --variants cav_inner_noise cav_inner_detector_noise
cav_inner_player cav_inner_crosstalk cav_inner_noisy --sweep <the Phase 9
points>`, ld-creator `eccd260` with the working tree, videosynth `cd9e698`,
ld-decode `8.0.0pre1+git.d6055b3`. The three baselines and
`cav_inner_pit_geometry` reproduce their Phase 8 RF hashes (`ebb415c9…`,
`8378714e…`, `c136539e…`, `ee88367c…`), so the Phase 9 code leaves the
ideal and Phase 8 discs unchanged. Every run pairs 97 decoded frames with
the truth, and every VBI code (V1–V3) is unchanged in every run.

**Results.** Mean / largest single-frame change, as in Task 8.5; "L" is the
largest change of any level (L1–L5) in any frame, in IRE.

| Run | Against | A/B verdict | Refuted (mean / largest frame change) | L (IRE) | C1 % | F1 3.58 dB | F3g % | F3d ns | RF SHA-256 (first 16) |
|---|---|---|---|---|---|---|---|---|---|
| `cav_inner_noise` | cav_inner | refuted | C1 -0.50 / -3.05; C2 +0.20 / +4.06; C3a -0.48 / -13.71; C3p +0.19 / -7.16; F3g -1.12 / -6.00; F3d +0.31 / -43.47 | 0.68 | -0.50 | -0.08 | -1.12 | +0.3 | `583e96667f3dab86` |
| `cav_inner_detector_noise` | cav_inner | refuted | C2 +0.01 / +1.72; C3a +0.04 / -3.57; C3p -0.05 / +2.41; F3d -0.15 / -16.88 | 0.22 | +0.06 | -0.00 | +0.03 | -0.1 | `07162dae166cdcad` |
| `cav_inner_player` | cav_inner | confirmed | — | 0.10 | +0.66 | +0.03 | +0.41 | -2.4 | `4717d5c78000ac86` |
| `cav_inner_pit_geometry` | cav_inner | refuted | C3a -1.08 / -3.79; C3p +0.11 / +1.56; F3g -1.62 / -2.08 | 0.19 | -1.72 | -0.20 | -1.62 | +0.2 | `ee88367c6f3e7dba` |
| `cav_inner_crosstalk` | cav_inner_pit_geometry | refuted | C3a -0.01 / -2.19; C3p +0.02 / +1.58 | 0.10 | -0.30 | -0.02 | -0.15 | +0.0 | `b4ed23873e39f2ca` |
| `cav_inner_noisy` | cav_inner_pit_geometry | refuted | L1 +0.00 / -1.01; C1 -1.19 / -4.77; C2 +0.48 / +6.97; C3a -1.01 / -18.93; C3p +0.43 / +12.67; F1 3 -0.03 / -0.66; F1 3.58 -0.15 / -0.84; F3g -2.00 / -10.57; F3d -4.63 / -84.02 | 1.01 | -1.19 | -0.15 | -2.00 | -4.6 | `24f5ddbb99d5cf33` |
| `sweep_surface_noise_70` | cav_inner | refuted | C2 +0.07 / +1.46; C3a -0.06 / +4.58; C3p -0.00 / +2.41; F3d +0.06 / -15.95 | 0.24 | -0.03 | -0.02 | -0.24 | +0.1 | `e9d3fd5ac442962a` |
| `sweep_surface_noise_65` | cav_inner | refuted | C2 +0.19 / +2.25; C3a -0.24 / -8.05; C3p +0.17 / +4.72; F3g -0.59 / -3.61; F3d -0.03 / -25.11 | 0.45 | -0.24 | -0.04 | -0.59 | -0.0 | `c1ce477ae8cfd505` |
| `sweep_surface_noise_57` | cav_inner | refuted | C1 -0.97 / -4.71; C2 +0.11 / +5.30; C3a -0.95 / -19.64; C3p +0.13 / -10.83; F1 3 -0.02 / -0.62; F1 3.58 -0.13 / -0.66; F3g -1.82 / -8.80; F3d -0.04 / -61.24 | 0.95 | -0.97 | -0.13 | -1.82 | -0.0 | `46e4a5fe5f61b88d` |
| `sweep_surface_noise_54p8` | cav_inner | refuted | L1 +0.00 / -1.24; L2 +0.23 / +1.21; C1 -1.51 / -6.44; C2 +0.05 / -6.83; C3a -1.47 / -25.32; C3p +0.07 / -13.72; F1 2 -0.02 / -0.54; F1 3 -0.03 / -0.79; F1 3.58 -0.19 / -0.87; F3g -2.51 / -11.55; F3d -0.45 / -85.60 | 1.24 | -1.51 | -0.19 | -2.51 | -0.4 | `b4d219d4bd775238` |
| `sweep_surface_noise_145mm` | cav_outer | refuted | L1 +0.01 / -2.08; L2 +0.60 / +1.71; C1 -3.33 / -8.27; C2 +0.27 / -12.35; C3a -2.62 / -29.52; C3p -0.14 / -21.21; F1 1 -0.02 / -0.52; F1 2 -0.11 / -1.13; F1 3 -0.25 / -1.38; F1 3.58 -0.40 / -1.29; F3g -1.85 / -9.38; F3d -0.71 / -76.38 | 2.08 | -3.33 | -0.40 | -1.85 | -0.7 | `e25e3d899d1dd707` |
| `sweep_surface_noise_clv` | clv | refuted | L1 -0.00 / +1.18; C1 -1.80 / -6.12; C2 +0.49 / +7.90; C3a -1.28 / -22.45; C3p +0.27 / +13.62; F1 2 -0.02 / +0.65; F1 3 -0.06 / -0.73; F1 3.58 -0.12 / -0.90; F3g -0.88 / -8.26; F3d +4.74 / -64.52 | 1.18 | -1.80 | -0.12 | -0.88 | +4.7 | `83bb6f572eb180db` |
| `sweep_detector_noise_60` | cav_inner | refuted | C1 -0.41 / -2.89; C2 +0.23 / +6.00; C3a -0.34 / -10.96; C3p +0.07 / -9.02; F1 2 +0.27 / +0.65; F1 3 -0.03 / -0.80; F1 3.58 -0.04 / -0.65; F3g -0.44 / -4.84; F3d -0.94 / -50.28 | 0.74 | -0.41 | -0.04 | -0.44 | -0.9 | `98eac8413c58e5ba` |
| `sweep_pits_pitch_1p4` | cav_inner | refuted | C3a -0.97 / -3.62; C3p +0.18 / +1.62 | 0.19 | -1.56 | -0.20 | -1.46 | +0.2 | `f9dcb41de59a3dec` |
| `sweep_crosstalk_pitch_1p4` | sweep_pits_pitch_1p4 | refuted | C3a +0.02 / +2.63; C3p +0.08 / +1.45 | 0.12 | -0.56 | -0.02 | -0.28 | +0.1 | `6dd6e33ea9c42f59` |
| `sweep_pits_pitch_2` | cav_inner | refuted | C1 -1.82 / -2.15; C3a -1.14 / -3.30; C3p +0.03 / +1.22; F3g -1.67 / -2.38 | 0.21 | -1.82 | -0.20 | -1.67 | +0.0 | `03aee790870b6e3c` |
| `sweep_crosstalk_pitch_2` | sweep_pits_pitch_2 | refuted | C3p +0.09 / +1.29 | 0.12 | +0.35 | +0.02 | +0.21 | -0.1 | `f8832898790513a1` |
| `sweep_pits_145mm` | cav_outer | confirmed | — | 0.09 | +0.10 | +0.01 | +0.07 | +0.2 | `8729973d267f4c75` |
| `sweep_crosstalk_145mm` | sweep_pits_145mm | refuted | C3a +0.72 / +2.30 | 0.09 | +0.69 | +0.05 | +0.72 | -0.1 | `921f3b7980c2cb9f` |
| `sweep_pits_clv` | clv | refuted | C1 +2.96 / +3.09; C2 +0.17 / +1.01; C3a +0.79 / +3.79; C3p +0.17 / +1.79 | 0.43 | +2.96 | +0.05 | +0.75 | +0.8 | `c4a44de629cc8309` |
| `sweep_crosstalk_clv` | sweep_pits_clv | refuted | C3a +0.06 / -2.31; C3p +0.04 / +1.68 | 0.15 | +0.07 | +0.00 | +0.05 | -0.3 | `7c8d16589d726155` |
| `sweep_crosstalk_offset_0p1` | cav_inner_pit_geometry | refuted | C2 -0.20 / -1.11; C3p -0.13 / -1.39 | 0.12 | -0.28 | -0.01 | -0.07 | +0.6 | `ded5d65d3027114f` |
| `sweep_crosstalk_offset_0p2` | cav_inner_pit_geometry | refuted | C3a +0.35 / +2.55; C3p -0.04 / -1.37 | 0.12 | +0.14 | +0.05 | +0.47 | +0.0 | `141974889bf7589b` |

**Against the predictions.**

- **Reading the verdicts under noise.** The A/B rule refutes a measurement
  when any single frame moves beyond its threshold. Noise moves every
  frame's measurements at random, so with noise the rule judges the noise
  itself: the refutations of the noise runs are single-frame changes (F3d
  up to −86 ns, C3a up to −25 % at the 55 mm limit) whose means stay small.
  The mean change is the measure of a systematic effect there.
- **Surface noise.** Levels stay within 1.24 IRE in any frame down to the
  §12.2.2 limit at 55 mm (2.08 IRE at the 145 mm limit), and the VBI codes
  decode in every frame. One systematic change: the mean chroma level falls
  as the noise rises, C1 −0.50 % at 60 dB and −1.51 % at the 55 mm limit,
  −3.33 % at the 145 mm limit and −1.80 % on CLV, with F3g following.
  No mean change was predicted: the noise is zero-mean and independent of
  the picture. Unattributed (U7).
- **Detector noise.** At 70 dB, 10 dB below a typical disc's noise, only
  single-frame scatter (means within 0.15 %); at 60 dB, C1 −0.41 %, as the
  surface noise at a similar level.
- **Player profile.** Confirmed: C1 +0.66 %, F3g +0.41 %; the 22 ns delay
  disappears in line alignment (F3d −2.4 ns, within ±15 ns).
- **Crosstalk.** At every pitch, radius and format the mean changes are
  within 0.7 % (C1) and 0.6 ns (F3d); the refutations are the C3a/C3p
  single-frame scatter of U4. A tracking offset of 0.1–0.2 µm adds nothing
  beyond it. The crosstalk at −46 to −72 dB is below what these
  measurements resolve, as predicted.
- **Pit-geometry references.** At pitch 1.4 and 2.0 µm and at 55 mm they
  reproduce Phase 8's U6 (C1 −1.6 to −1.8 %); at 145 mm nothing changes.
  On CLV the same pits raise C1 by 2.96 % (recorded under U6).
- **Together** (`cav_inner_noisy`, against the pits): the surface noise's
  pattern, C1 −1.19 %, with the scatter.

**Triage.**

| Refuted (A/B) | Runs | Class | Evidence |
|---------------|------|-------|----------|
| Every measurement, single frames | noise runs | Noise | The RF's noise matches its independent prediction; single-frame changes are the decoded noise. Not a discrepancy |
| C1, F3g (mean) | surface and detector noise | Unattributed (U7) | The RF's noise is right and zero-mean, yet the decoded chroma falls with it; where in the decode is not settled |
| C3a, C3p (single frames) | crosstalk, tracking offset, pit references | Unattributed (U4) | As Task 8.5: frame-by-frame scatter under small RF changes |
| C1, C3a, F3g | pit references (55 mm, CLV) | Unattributed (U6) | As Task 8.5; the sign on CLV is opposite to CAV 55 mm |

No A/B discrepancy is a model finding: each Phase 9 stage matches its note
by the unit tests and the independent checks. None is a decoder finding:
no real capture has been compared for these effects.

### Phase-pit readout (plan Task 10.1)

With pit geometry the readout is the phase-pit model ([S11 note](disc-model/s11-optical-readout.md),
"Phase-pit readout"). Its effect is judged two ways: the 0.8 µm, 45° pits of
Phase 8 against the same pits read by the linear model
(`cav_inner_pit_geometry`, which names `model: linear`), and pits of
0.4–1.0 µm against the ideal disc of their radius or format. Crosstalk with
phase pits is judged against the same pits without it.

**What the RF carries** (S11 note; `scripts/verify_stages.py` checks the
photocurrent against an independent pupil integration):

| Pits (45° walls) | HFMI | Mean photocurrent at 700 → 900 cycles/mm | Video replica, 0–1 / 3–4 MHz re 7–9.5 MHz | Expected in the decode |
|------------------|------|-------------------------------------------|---------------------------------------------|------------------------|
| 0.4 µm | 0.266 | 0.397 → 0.369 | −23.7 / −23.8 dB | A replica under the FM's lower sidebands, weakest for narrow pits; a changed MTF shape |
| 0.6 µm | 0.294 | 0.271 → 0.214 | −18.7 / −18.8 dB | As above, stronger |
| 0.8 µm | 0.277 | 0.222 → 0.136 | −14.5 / −14.5 dB | As above, strongest |

(The replica figures are band powers of the 100-frame RF at 55 mm; the
linear model's with 0.8 µm pits are −43.3 and −35.7 dB.)

**Run.** `scripts/round_trip.py --baselines cav_inner --variants
cav_inner_phase_pit cav_inner_production_pits cav_inner_phase_pit_crosstalk
--sweep sweep_phase_pit_width_0p5 sweep_phase_pit_width_0p6
sweep_phase_pit_width_1 sweep_phase_pit_145mm sweep_phase_pit_clv`,
ld-creator `ff48b6a` with the working tree, videosynth `1b2f5c0`, ld-decode
`8.0.0pre1+git.d6055b3`. `cav_inner` and `cav_inner_pit_geometry` reproduce
their Phase 8 RF hashes (`ebb415c9…`, `ee88367c…`), so the ideal disc and
the linear model are unchanged. Every run pairs 97 decoded frames with the
truth, and every VBI code (V1–V3) is unchanged in every run.

**Results.** Mean / largest single-frame change, as in Task 8.5; "L" is the
largest change of any level (L1–L5) in any frame, in IRE.

| Run | Against | A/B verdict | Refuted (mean / largest frame change) | L (IRE) | C1 % | F1 3.58 dB | F3g % | F3d ns | RF SHA-256 (first 16) |
|---|---|---|---|---|---|---|---|---|---|
| `cav_inner_phase_pit` (0.8 µm) | cav_inner_pit_geometry | refuted | C1 −33.90 / −34.15; C2 +2.55 / +7.40; C3a −36.05 / −43.07; C3p +1.89 / −9.80; F1 3 −2.70 / −2.84; F1 3.58 −3.85 / −4.04; F3g −35.54 / −36.81; F3d −0.93 / −21.25 | 0.25 | −33.90 | −3.85 | −35.54 | −0.9 | `7661a3a25fb45518` |
| `cav_inner_production_pits` (0.4 µm) | cav_inner | refuted | C1 +2.11 / +2.44; C2 +0.20 / +1.95; C3a +0.75 / +5.15; C3p +0.17 / +3.79 | 0.16 | +2.11 | +0.06 | +0.76 | −0.3 | `fe73cc70096b8eef` |
| `sweep_phase_pit_width_0p5` | cav_inner | refuted | C2 +0.13 / +2.62; C3a −1.33 / −5.52; C3p +0.13 / +5.10; F3g −1.47 / −2.62 | 0.19 | −0.56 | −0.13 | −1.47 | −0.1 | `1288134d8ccfe3a7` |
| `sweep_phase_pit_width_0p6` | cav_inner | refuted | C1 −4.17 / −4.50; C2 +0.20 / +3.43; C3a −4.28 / −8.65; C3p +0.22 / −6.26; F1 3.58 −0.41 / −0.53; F3g −4.58 / −5.72 | 0.22 | −4.17 | −0.41 | −4.58 | +0.1 | `c5c3260d8099c1b7` |
| `sweep_phase_pit_width_1` | cav_inner | refuted | C1 −19.38 / −19.84; C2 +0.58 / +9.42; C3a −21.23 / −33.46; C3p +0.85 / −18.29; F1 3 −1.51 / −1.72; F1 3.58 −2.11 / −2.46; F3g −22.69 / −25.76; F3d −2.69 / −43.41 | 0.50 | −19.38 | −2.11 | −22.69 | −2.7 | `ea21e50b57892698` |
| `sweep_phase_pit_145mm` (0.4 µm) | cav_outer | refuted | C3p −0.06 / −1.33 | 0.10 | −0.01 | −0.00 | +0.10 | +0.3 | `80449cd96aa5a387` |
| `sweep_phase_pit_clv` (0.4 µm) | clv | refuted | C1 +2.32 / +2.48; C2 +0.15 / +2.30; C3a +0.62 / −4.19; C3p +0.15 / +3.64 | 0.18 | +2.32 | +0.07 | +0.69 | +0.1 | `398ce4b111432515` |
| `cav_inner_phase_pit_crosstalk` (0.4 µm) | cav_inner_production_pits | refuted | C2 −0.03 / −1.10 | 0.10 | +0.31 | +0.02 | +0.24 | +0.3 | `51beb455dcb84a46` |

With the baselines' own values (C1 −1.24 % at 55 mm, +0.68 % at 145 mm,
−3.84 % on CLV), the absolute decoded chroma (C1) with phase pits is:

| Pits (45° walls) | CAV 55 mm | CAV 145 mm | CLV 10.1 m/s |
|------------------|-----------|------------|--------------|
| 0.4 µm | +0.9 % | +0.7 % | −1.5 % |
| 0.5 µm | −1.8 % | — | — |
| 0.6 µm | −5.4 % | — | — |
| 0.8 µm | −36.9 % | — | — |
| 1.0 µm | −20.6 % | — | — |

**Through the IEC chain** (`scripts/vits_measure.py rf --playback-equaliser`,
no readout or capture compensation, 20 frames), against GGV1069 at the same
radius ([findings](ld-decode-findings.md), "The real capture" and "Other
discs"):

| RF at 55 mm | Burst (IRE p-p) | VIRS chroma (IRE p-p) | Multiburst 2 MHz re 1 MHz | 3.58 MHz re 1 MHz | 12.5T chroma / luma |
|-------------|-----------------|------------------------|---------------------------|-------------------|---------------------|
| Ideal disc (linear, stripes) | 51.0 | 58.0 | +0.58 dB | +2.69 dB | 1.39 |
| 0.8 µm pits, linear | 54.5 | 64.3 | +0.85 dB | +3.36 dB | 1.52 |
| 0.4 µm phase pits | 51.1 ± 1.3 | 59.3 | +0.63 dB | +2.79 dB | 1.41 |
| 0.5 µm phase pits | 49.3 ± 1.8 | 56.8 | +0.50 dB | +2.47 dB | 1.36 |
| 0.6 µm phase pits | 47.4 ± 2.4 | 54.1 | +0.38 dB | +2.12 dB | 1.29 |
| 0.8 µm phase pits | 43.5 ± 4.0 | 48.4 | +0.09 dB | +1.31 dB | 1.16 |
| GGV1069, three captures | 47.9–48.9 | 52.7–53.5 | +0.33 to +0.39 dB | +2.13 to +2.41 dB | 1.38 (55 mm) |

(± is the burst's line-to-line standard deviation; the linear model's is
0.07 IRE.)

**Against the predictions.**

- **Levels and codes.** Every level within 0.5 IRE in any frame and every
  VBI code in every frame, at every width: the replica does not reach the
  sync and level measurements.
- **The replica scatters the burst.** Through the IEC chain the burst's
  amplitude varies from line to line by 1.3 IRE (0.4 µm) to 4.0 IRE
  (0.8 µm), and on 0.8 µm pits the measured burst is shortened to 5.5
  cycles: the replica's chroma lies under the FM's lower sidebands, as
  predicted. ld-decode's burst residual rises from 0.22° (ideal) to
  0.31–0.35° (0.4–0.6 µm) and 0.84° (0.8 µm), and 4.67° at 1.0 µm.
- **The chroma the RF carries follows the width.** Through the IEC chain
  the phase-pit RF's chroma boost falls as the pits widen: the MTF's shape
  changes. 0.5–0.6 µm phase pits reproduce GGV1069 within about 0.3 dB in
  burst, VIRS chroma and the 2 and 3.58 MHz multiburst, where the ideal disc
  carried 0.5–0.8 dB more.
- **ld-decode's decode.** For 0.4–0.5 µm pits the decoded chroma is within
  2 % of nominal at 55 mm, 145 mm and on CLV, where the CLV baseline read
  −3.8 % (U1). For 0.6 µm it is −5.4 %, while GGV1069, which carries the
  same chroma through the IEC chain, decodes at +0.5 to +2.5 %; ld-decode
  settles a chroma strength of 0.852 here against 0.52–0.61 on GGV1069.
  For 0.8 and 1.0 µm its calibration fails (chroma strength −1.312 and
  0.000) and chroma falls by a third and a fifth.
- **Crosstalk** on 0.4 µm phase pits changes no mean beyond 0.31 % (C1):
  the neighbouring frames differ, so the aligned-neighbour effect of the S11
  note appears only in still frames.

**Triage.**

| Refuted (A/B) | Runs | Class | Evidence |
|---------------|------|-------|----------|
| C1, C3a, F3g, F1 3.58 (mean) | phase pits 0.6–1.0 µm at 55 mm | Unattributed (U8) | The RF carries the phase-pit model by the independent check; through the IEC chain 0.5–0.6 µm pits resemble GGV1069, yet ld-decode decodes 0.6 µm pits 6–8 % lower than GGV1069; wider pits break its chroma calibration. Whether real discs carry the replica at this strength is not settled |
| C1 (mean) | phase pits 0.4 µm at 55 mm and on CLV | Unattributed (U8) | +2.1 and +2.3 %, against baselines of −1.2 and −3.8 %: the absolute decode is within 2 %, closer to nominal than the ideal disc |
| C2, C3a, C3p (single frames) | every run | Unattributed (U4) | As Task 8.5: frame-by-frame scatter, larger with the replica |

No A/B discrepancy is a model finding: the phase-pit stage matches its note
by the unit tests and the independent check. None is a decoder finding:
the one real spectrum compared so far, GGV1069's 400–500 kHz band (audio
and EFM plan Task 8.3, "The low band of a disc without EFM" below), is
consistent with a 0.5–0.6 µm phase-pit replica but does not prove its
strength.

### Tolerance sweep (plan Task 10.3)

Every IEC-toleranced video parameter is set to each edge of its tolerance
on the ideal disc at CAV 55 mm, through the whole pipeline, and judged
against `cav_inner` (sweep points `sweep_tolerance_*`, generated by
`scripts/round_trip.py --sweep`). Same tools as "Phase-pit readout"; 97
paired frames each, every VBI code unchanged.

**Predicted for a decoder that assumes the nominal values** (S3–S5 notes):

| Parameter | Edges | Effect at the edge |
|-----------|-------|--------------------|
| §9.1.7 group delay | every point at +tolerance (early) or −tolerance (late) | chroma–luma delay ±15 ns at 3.58 MHz |
| §9.2.4 t₁ | 312 / 328 ns | −0.22 / +0.21 dB at 3.58 MHz (C1 −2.5 / +2.5 %), −0.11 / +0.11 dB at 0.5 MHz |
| §9.2.4 t₂ | 118 / 122 ns | +0.13 / −0.13 dB at 3.58 MHz (C1 ±1.5 %) |
| §9.2.2 blanking carrier | 8.05 / 8.15 MHz | every level −4.1 / +4.1 IRE if read on fixed frequencies |
| §9.2.3 deviation | 1.665 / 1.735 MHz | white −2.1 / +2.1 IRE against blanking if read on a fixed scale |

**Results** (mean / largest single-frame change; L the largest level
change in any frame):

| Run | A/B verdict | Refuted (mean / largest) | L (IRE) | C1 % | F1 3.58 dB | F3g % | F3d ns |
|---|---|---|---|---|---|---|---|
| delay, early edge | refuted | C3p +0.06 / +1.17; F3d +16.97 / +20.49 | 0.12 | +0.04 | −0.00 | +0.07 | +17.0 |
| delay, late edge | refuted | C3p −0.05 / +1.46; F3d −16.36 / −19.93 | 0.12 | +0.07 | −0.01 | +0.06 | −16.4 |
| t₁ 312 ns | refuted | C3p +0.01 / +1.40 | 0.12 | +0.02 | −0.01 | +0.48 | −5.8 |
| t₁ 328 ns | refuted | C3p +0.02 / +1.24 | 0.10 | +0.07 | −0.00 | −0.40 | +6.6 |
| t₂ 118 ns | refuted | C3p +0.04 / −1.10 | 0.12 | +0.04 | −0.00 | −0.01 | +2.4 |
| t₂ 122 ns | refuted | C3p +0.08 / −1.14 | 0.10 | +0.02 | −0.01 | +0.02 | −1.8 |
| blanking 8.05 MHz | refuted | C3p +0.16 / +1.00 | 0.28 | −0.33 | −0.02 | −0.07 | +1.9 |
| blanking 8.15 MHz | confirmed | — | 0.22 | +0.46 | +0.02 | +0.48 | −1.3 |
| deviation 1.665 MHz | confirmed | — | 0.26 | +0.00 | +0.00 | +0.19 | +0.2 |
| deviation 1.735 MHz | refuted | C3p +0.03 / +1.34 | 0.22 | +0.08 | −0.01 | +0.19 | −0.1 |

**Against the predictions.**

- **Group delay.** The decoded chroma–luma delay moves by +17.0 and
  −16.4 ns, the tolerance's ±15 ns at 3.58 MHz plus the shape of the
  edges between table points: ld-decode undoes the nominal §9.1.7
  pre-distortion, so a disc at the edge of its tolerance decodes with that
  edge's delay. A disc effect, just beyond the ±15 ns threshold.
- **Pre-emphasis.** None of the predicted chroma change appears (C1 within
  0.07 %, F1 within 0.01 dB): ld-decode's burst-referred chroma
  correction and its levels absorb the gain change; only F3g (±0.5 %) and
  F3d (±6.6 ns at the t₁ edges) move slightly.
- **Carrier and deviation.** No level moves by more than 0.28 IRE where a
  fixed-frequency reading would move 2–4 IRE: ld-decode measures its levels
  from each disc's sync and blanking. Chroma moves by under 0.5 %.
- The single-frame C3p refutations (≤ 1.5°) are U4's scatter.

**Triage.** Group delay at either edge: disc effect (the decoder reproduces
the disc's delay as predicted). Every other refutation: U4. No tolerance
edge breaks a level, a VBI code or the chroma level.

### Audio and EFM baselines (audio and EFM plan Tasks 6.3–6.5)

**Tools.** ld-creator `72dd599` with the working tree; videosynth `2241123`
(flake pin `2241123925202c615db26548f83d4b05d1196ab5`); ld-decode
`8.0.0pre1+git.d6055b3`; decode-orc flake pin
`2004e5c41b2d64a78254b02a5c0bd934c7133ea0` (`orc-cli`). Regenerated by
`scripts/round_trip.py --audio` (`build/round_trip/results.md`, with every
disc's project, RF SHA-256 and ld-decode command).

**Discs.** The two programmes of "Audio and EFM" above, each on the four
baseline geometries, with the same ld-decode options as the baseline
(`-m 0` for the carrier diagnostic). The outer CAV discs end at the
§4.12 145 mm, so they start at 144.44 mm (330 frames) and 144.60 mm
(235 frames). ld-decode writes 300 of the 330 audio frames and 205 of the
235 data frames (it leaves out the first two and the lead-out); every one
pairs with the truth, and decoded frame 0 is truth frame 2 on every disc.

**Video baselines with audio off.** The four video baselines' RF is
byte-identical to the recorded RF above (same SHA-256 for all four), from
the same truth: the audio and EFM stages leave a video-only disc unchanged.

**Comparator checks** pass: the truth WAV against itself confirmed, at
+0.5 dB refuted; the truth `.efm` has 0 erroneous blocks in 80 929, and one
t-value in 10³ changed gives BLER 0.21 and an EF1 rate of 9.5 × 10⁻⁴.

**Analogue audio** (ld-decode, then the reference demodulator on the same
RF; channel I, channel II where they differ):

| Disc | AU1 | AU2 at 10 / 15 / 20 kHz | AU3 THD+N | AU4 noise | AU5 crosstalk | AU7 | Reference AU3 / AU4 |
|------|-----|--------------------------|-----------|-----------|---------------|-----|---------------------|
| Carrier, analogue | +0.003 dB | −0.19 / −0.54 / −1.67 dB | −57.2 dB | −81.3, −79.3 dB | −128 dB | +28.3 µs | −73.0 / −94.3 dB |
| Carrier, with EFM | +0.003 dB | −0.19 / −0.54 / −1.67 dB | −56.9 dB | −78.9, −76.8 dB | −128, −119 dB | +28.3 µs | −68.3 / −87.7 dB |
| CAV 55 mm, analogue | +0.004 dB | −0.19 / −0.54 / −1.67 dB | −56.2 dB | −76.5, −74.7 dB | −110, −119 dB | +28.3 µs | −67.0 / −88.9 dB |
| CAV 55 mm, with EFM | +0.004 dB | −0.19 / −0.53 / −1.67 dB | −53.1, −52.5 dB | −65.0, −63.5 dB | −101, −105 dB | +28.3 µs | −60.9 / −71.6 dB |
| CAV 145 mm, analogue | +0.004 dB | −0.19 / −0.54 / −1.67 dB | −56.2 dB | −76.6, −75.1 dB | −112, −114 dB | +28.3 µs | −66.9 / −88.2 dB |
| CAV 145 mm, with EFM | +0.004 dB | −0.19 / −0.53 / −1.67 dB | −50.9, −49.7 dB | −62.6, −61.1 dB | −101, −97 dB | +28.3 µs | −60.9 / −71.5 dB |
| CLV, analogue | +0.004 dB | −0.19 / −0.54 / −1.67 dB | −56.0, −55.7 dB | −74.4, −72.6 dB | −112 dB | +28.3 µs | −67.0 / −88.9 dB |
| CLV, with EFM | +0.004 dB | −0.19 / −0.53 / −1.67 dB | −52.8, −52.0 dB | −64.4, −62.9 dB | −104, −100 dB | +28.3 µs | −60.9 / −71.6 dB |

AU6: negative on every disc, as ld-decode's sign predicts. The reference
demodulator's AU1 and AU2 are confirmed on every disc (within 0.001 dB to
20 kHz).

**EFM** (ld-decode's `.efm`; decode-orc on both `.efm`):

| Disc | EF1 | EF2 BLER | EF5 | EF3 / EF4 |
|------|-----|----------|-----|-----------|
| Carrier, EFM audio | 0 errors in 8 791 525 runs | 0 of 73 572 | 750 sections, all equal | 267 872 samples identical |
| CAV 55 mm, EFM audio | 1 substitution, 1 insertion | 1 of 73 572 (1.4 × 10⁻⁵) | 750, all equal | identical |
| CAV 145 mm, EFM audio | 6 substitutions, 6 insertions | 6 of 73 572 (8.2 × 10⁻⁵) | 750, all equal | identical |
| CLV, EFM audio | 1 substitution, 1 insertion | 1 of 73 572 | 750, all equal | identical |
| Carrier, EFM data | 0 errors in 5 762 081 runs; 2641 runs to relock after the gap | 21 of 46 600 (4.5 × 10⁻⁴) | 475 equal, 1 CRC failure | 298 of 299 sectors; 340 missing |
| CAV 55 mm, EFM data | 6 substitutions, 6 insertions; 2356 to relock | 28 of 46 601 (6.0 × 10⁻⁴) | 474 equal, 1 CRC failure, 1 missing | 298 of 299; 340 missing |
| CAV 145 mm, EFM data | 24 substitutions, 24 insertions; 1410 to relock | 40 of 46 600 (8.6 × 10⁻⁴) | 475 equal, 1 CRC failure | 299 of 299 |
| CLV, EFM data | 4 substitutions, 4 insertions; 396 to relock | 12 of 46 601 (2.6 × 10⁻⁴) | 475 equal, 1 CRC failure | 299 of 299 |

Sectors 301–339 are not recovered from the truth either (the gap, and the
last sector before it) and are not scored.

**With the run-in after the restart (outliers plan Task 1.4).** The same
decodes, scored again with the run-in (the first 246 EFM frames after the
restart) left out of EF2, EF4 and EF5:

| Disc | EF2 BLER (run-in apart) | EF5 | EF4 |
|------|-------------------------|-----|-----|
| Carrier, EFM data | 6 of 46 354 (1.3 × 10⁻⁴); run-in 15 of 246 | 472 equal, 0 CRC failures; run-in 4 sections, 1 CRC failure | 296 of 296; run-in 340–342 |
| CAV 55 mm, EFM data | 13 of 46 355 (2.8 × 10⁻⁴); run-in 15 of 246 | 472 equal, 0 CRC failures; run-in 3 sections, 1 CRC failure | 296 of 296 |
| CAV 145 mm, EFM data | 28 of 46 354 (6.0 × 10⁻⁴); run-in 12 of 246 | 472 equal, 0 CRC failures; run-in 4 sections, 1 CRC failure | 296 of 296 |
| CLV, EFM data | 11 of 46 355 (2.4 × 10⁻⁴); run-in 1 of 246 | 472 equal, 0 CRC failures; run-in 4 sections, 1 CRC failure | 296 of 296 |

The sectors within the interleave's reach of a stop (301, 563 and 564)
are not recovered from the truth either, so EF4's run-out rule moves
none of these counts.

EF4 and EF5 are confirmed on all four: every CRC failure and every lost
sector lies in the run-in, and the relock (396–2641 runs, at most 21 EFM
frames) ends well inside it. Of the blocks left in EF2, 6 or 7 on each
disc are the last frame slots before the stream stops at the gap: the
decode's frame slots run on a few frames into the gap as missing frames,
where the truth's stretch simply ends. The rest, 0, 6, 22 and 4 blocks
(carrier, CAV 55 mm, CAV 145 mm, CLV), share slots across the three
discs (17 488, 18 623, 23 128 and 31 192 on each), which fits the video's sidebands in the EFM band (E2 note, open item 3).

**With the run-out before a stop (outliers plan Task 6.1).** EF2 now
counts those last slots apart, as it does the run-in. Scored again from
the same decodes, the run-out is 6, 7, 6 and 7 blocks, and EF2 reads 0, 6,
22 and 4 of 46 348 blocks (0, 1.3 × 10⁻⁴, 4.7 × 10⁻⁴ and 8.6 × 10⁻⁵):
only the blocks the video's sidebands spoil. A recorder's J2 compensation,
which the model leaves out (outliers plan, accepted deviations), would act
on those.

**Video with audio and EFM (AV1)**, the largest single-frame change of each
refuted measurement, and the mean change in P1:

| Disc | Analogue audio | Analogue audio and EFM audio | EFM data |
|------|----------------|------------------------------|----------|
| Carrier | confirmed; P1 +0.01 IRE | confirmed; P1 +0.02 | confirmed; P1 +0.00 |
| CAV 55 mm | C3p +1.43°; P1 +0.12 | L2 +1.06 IRE, C2 +3.4°, C3a +7.2 %, C3p −6.0°, F1 3 MHz +0.92 dB, F3g −2.5 %, F3d +25 ns; P1 +0.52 | C2 −1.4°, C3a +2.4 %, C3p −2.2°; P1 +0.04 |
| CAV 145 mm | C3a −4.7 %, C3p +2.8°, F1 3 MHz −0.53 dB, F3g −2.7 %; P1 +1.06 | C1 −2.1 %, C2 −4.0°, C3a −7.4 %, C3p −6.0°, F1 3 MHz −0.61 dB, F3g −4.4 %, F3d +29 ns; P1 +1.03 | C2 +3.8°, C3a −5.8 %, C3p −5.5°, F3g −3.7 %, F3d −21 ns; P1 +1.31 |
| CLV | C3a +2.3 %, C3p −2.3°; P1 +0.13 | L1 +1.01, L2 +1.09 IRE, C2 +3.0°, C3a −8.6 %, C3p −6.2°, F1 3 MHz +0.92 dB, F3g +3.7 %, F3d −25 ns; P1 +0.51 | C2 +1.9°, C3a −3.5 %, C3p −2.7°; P1 +0.07 |

The mean changes of the judged measurements are small (|C3a| ≤ 1 %, the
rest less), except where ld-decode's calibration moves (below).

**Predictions** (each verdict over the discs that carry the channel):

| # | Prediction | Verdict | Triage |
|---|------------|---------|--------|
| AU1 | −11.39 dB ± 0.1 dB | **confirmed** on all 8 (within 0.004 dB) | — |
| AU2 | ±0.5 dB to 15 kHz | **refuted** on all 8 (−0.54 dB at 15 kHz) | ld-decode's audio filters: the reference is flat on the same RF, and the response follows from ld-decode's de-emphasis, low-pass and decimation ([findings](ld-decode-findings.md#a1-analogue-audio-response-above-10-khz)) |
| AU3 | flagged above −60 dB | flagged on all 8 (−49.7 to −57.2 dB) | Unattributed: the reference reads −60.9 to −73.0 dB from the same RF ([findings](ld-decode-findings.md#a2-analogue-audio-distortion-and-noise)) |
| AU4, AU5 | flagged above −60 dB | not flagged | With EFM the floor rises in both decoders (EFM in the subcarrier band, S6 note) |
| AU6 | reported | negative, as predicted from ld-decode's sign | — |
| AU7 | reported | +28.3 µs on every disc | — |
| EF2 | BLER ≤ 3 × 10⁻² | **confirmed** on all 8 (worst 8.6 × 10⁻⁴) | The few errors on disc RF are the video's sidebands in the EFM band (E2 note, open item); the carrier diagnostic has none |
| EF3 | identical PCM | **confirmed** on all 4 | — |
| EF5 | 100 % | confirmed on the 4 audio discs; **refuted** on the 4 data discs (1 section each); confirmed on all 4 with the run-in after the restart (below) | Lead-in shortfall at the data gap's restart ([findings](ld-decode-findings.md#e1-relock-after-the-data-gap)), settled by the run-in |
| EF4 | identical sectors | confirmed at 145 mm and on CLV; **refuted** on the carrier and at 55 mm (sector 340, the first after the gap); confirmed on all 4 with the run-in | as EF5 |
| AV1 | no change beyond each threshold | confirmed on the carrier diagnostic; **refuted** on every disc | Disc effect (below) |

**AV1 triage (Task 6.4).** Each refuted disc was decoded again with
the reference demodulator (with a sharp RF high-pass at 3.3 MHz, above the
f_c − f_I − f_II line at 2.99 MHz, and without the inverse MTF, whose
gain near the cut-off would amplify the products there), and the same A/B
taken. ld-decode decodes a given RF bit-exactly (a second decode of a
video-only RF changes nothing), so every change is the RF's.

- **The carrier diagnostic has no effect** in either decoder (reference:
  every A/B confirmed, P1 +0.01 IRE). The video FM band of an FM carrier
  with the subcarriers added carries nothing of them; only a demodulator
  that lets the subcarriers in sees them (the reference with its 1.5 MHz
  band edge: C3p up to 3.6°).
- **The pit pattern adds the effect.** On disc RF the reference sees what
  ld-decode sees: at 55 mm with analogue audio, single-frame staircase
  changes (C3a 2.2 %, C3p 1.1°; P1 +0.22 IRE); at 145 mm, P1 +1.11 IRE
  against ld-decode's +1.06; at 55 mm with analogue audio and EFM,
  L1/L2 ±2.1 IRE, C3a −10.8 %, F3d +19 ns in single frames and P1
  +0.69 IRE. Two mechanisms of the S6 note's pit-pattern spectrum account
  for them:
  - *The second harmonic's sidebands.* With s ≠ 0 the pattern has a
    second harmonic, and on it the subcarriers at 2f_c ± f_I and
    2f_c ± f_II, −26.1 dB re the carrier (S6 lines table). The nearest,
    2f_c − f_I at 13.90 MHz, beats with the carrier at f(t) − f_I,
    5.3–7.0 MHz. At 55 mm and on CLV the readout cuts off at 13.09 and
    12.8 MHz and removes it; at 145 mm (34.5 MHz) it passes, and P1 rises
    tenfold (+1.06 against +0.12 and +0.13 IRE). EFM alone puts its own
    sidebands there (P1 +1.31 at 145 mm, +0.04 at 55 mm).
  - *Deep slice levels.* With analogue audio and programme EFM together,
    |s| reaches 0.988 (S6 note, "Bound on |s|"). The carrier line,
    (4/π)·√(1 − s²), then falls by up to 16 dB for an instant, and the
    pattern's other lines are no longer small beside it. This is where the
    level and timing changes come from (L1, L2, F3d), on every disc
    radius; neither mechanism alone gives them.
- **ld-decode's calibration moves with them.** It settles its chroma
  strength from the burst and the VITS: video only against with audio,
  0.690 → 0.685 (55 mm, audio and EFM), 0.764 → 0.739 (CLV), 0.878 →
  0.828 (145 mm, analogue) and 0.878 → 0.794 (145 mm, audio and EFM), and
  its MTF level from 0.454 to 0.469 at 145 mm. That shifts every frame's
  chroma: C3a and F3g by −0.95 % on average at 145 mm with analogue
  audio, where the reference's mean change is 0.0 %.

So AV1 is classified as a **disc effect**: the RF carries the change, by
the S6 note's spectrum, and an independent decoder reads it as ld-decode
does. The prediction "the subcarriers and EFM move the carrier's edges
symmetrically, which an FM demodulator ignores" holds for the carrier
alone (the carrier diagnostic) and is refuted for the pit pattern, whose
harmonics and deep slice levels it left out. Raised as an open item in the
S6 note. The real-disc plan's Task 3.5 has no recorded data yet, so the
products cannot yet be compared with a real disc.

### CX (audio and EFM plan Task 7.2)

```bash
nix develop "git+file://$PWD" --command python3 -E -B scripts/round_trip.py \
    --baselines --audio cx_carrier cx_cav_inner
```

ld-creator built from `3b25d1f` with the A2 changes uncommitted; the
pins are as for the audio and EFM baselines. The four runs took 19 min.

**A2 off changes nothing.** The Phase 6 disc `audio_carrier`, rendered
again with this build, has the same RF SHA-256 (`ce1866a8…`), and so do
the video baselines.

| Run | RF SHA-256 |
|-----|------------|
| `cx_off_carrier` | `ff2815549b863bea48eb33846027ba640ae34a3b6a8f438c7e4079c987a5ee44` |
| `cx_carrier` | `03a36ac9c719026193b2b16322015c94a54e5c471f5f9e8bafdec61d4a3f17a1` |
| `cx_off_cav_inner` | `67991d2b5cec17c7aa73e29da627ceed3b4472aba0344ce066dbe9f2aaac8d05` |
| `cx_cav_inner` | `f3adb991957761326ab4b098884c199ed8d48fa433c1eeb7673a1c57f8988735` |

**A2's effect on the programme**, from the taps: at the end of the 1 s
tones it adds +16.42 dB (channel I) and +15.43 dB (channel II), against
+15 dB once settled. Channel II starts with V_c already raised by
channel I's tone. A2 adds +17.7 dB on the sweep and +18.3 dB on the
multitone. The compressed programme peaks at 115 kHz (§8.1 scan), at
ToneI's onset from the silence before it.

| # | Carrier, A2 off | Carrier, A2 on | CAV 55 mm, A2 off | CAV 55 mm, A2 on |
|---|-----------------|----------------|-------------------|------------------|
| CX0 | CX on; disagrees (control) | CX on; agrees | CX on; disagrees (control) | CX on; agrees |
| AU1 | +0.003 dB, confirmed | +0.003 dB, confirmed | +0.004 dB, confirmed | +0.004 dB, confirmed |
| CX1 | — | +16.427 / +15.429 dB against A2's +16.424 / +15.426: **confirmed** | — | +16.428 / +15.430 dB: **confirmed** |
| AU2 at 10 / 15 / 20 kHz | −0.19 / −0.52 / −1.64 dB | −0.19 / −0.53 / −1.67 dB | −0.19 / −0.52 / −1.64 dB | −0.19 / −0.53 / −1.67 dB |
| AU2 at 20 / 50 Hz | −1.41 / +0.81 dB (I), −1.70 / +1.00 dB (II) | −0.25 / +0.13 dB | −1.43 / +0.82 dB, −1.72 / +1.01 dB | −0.28 / +0.14 dB |
| AU2 verdict | refuted | refuted | refuted | refuted |
| AU3 (recorded programme's own) | −48.7, −48.3 dB (−116 dB) | −26.6, −37.3 dB (−26.6, −37.3 dB) | −43.8, −43.0 dB (−116 dB) | −26.6, −37.2 dB (−26.6, −37.3 dB) |
| AU4 | −81.4, −79.4 dB | −81.4, −79.4 dB | −76.5, −74.6 dB | −76.5, −74.6 dB |
| AU7 | +28.3 µs | +28.3 µs | +28.3 µs | +28.3 µs |
| AV1 (A2 on against off) | — | **confirmed** | — | **refuted**: C3p −1.54° (43 frame values beyond ±1°, mean −0.03°) |

The reference demodulator gives AU1 +0.000 dB and AU2 flat to 0.011 dB on
all four discs, and the same AU3 as the recorded programme with A2 on.

**Triage.**

- **CX1, confirmed.** ld-decode applies no CX expansion. Its output follows
  the recorded programme to 0.004 dB, and its level against the
  uncompressed programme is A2's own gain. That is the plan's prediction,
  so there is no finding. ld-decode ships an optional expander
  (`lddecode/cx.py`, run by its `scripts/pcm_to_wav.py --cx`) that its
  decode does not apply. The round trip does not exercise it
  ([findings](ld-decode-findings.md#cx)).
- **AU2 at 10–20 kHz.** As in Phase 6: ld-decode's audio filters
  (finding A1, a decoder characteristic).
- **AU2 at 20–50 Hz with A2 off.** This is new here because the sweep is
  20 dB quieter than Phase 6's. Each band's error grows as the level falls:
  −0.16 dB at 20 Hz at −20 dBFS (Phase 6), −1.41 dB at −40 dBFS (A2 off),
  and −0.25 dB with A2's +18 dB. The reference demodulator is flat there,
  so the error is additive content in ld-decode's output that a quiet
  sweep's narrow low-frequency bands do not swamp. On silence ld-decode
  shows field-rate harmonics (59.94, 119.9, 179.8 Hz…) at about −123 dB
  of 100 %, too small to account for it alone. It is unattributed and
  joins finding A2 (distortion and noise).
- **AU3 with A2 on** is the method, not the decoder. The fit assumes a
  constant amplitude, and the compressed tone is still settling on A2's
  2 s integrator. The recorded programme's own AU3 is the same value, and
  so is the reference demodulator's. With A2 off, ld-decode's −43.8 to
  −48.7 dB on −30 dBFS tones (−50 to −57 dB on Phase 6's −10 dBFS tones)
  is finding A2.
- **AV1 on the inner disc** is the disc effect of Phase 6 (above). A2
  changes only the subcarriers' frequencies, not their amplitude, so the
  pattern's intermodulation products move and single frames change.
  Their size is that of Phase 6's 55 mm analogue A/B (C3p +1.43°). On the
  carrier diagnostic, which has no pit pattern, the A/B holds.

### Impairments with audio and EFM (audio and EFM plan Task 8.1)

The method and the predictions are above ("Impairments and tolerances with
audio and EFM"). ld-creator built from `dfe5305` with the Phase 8 changes
uncommitted; the pins are as for the audio and EFM baselines. The runs
were split over seven runners (`--reuse`, one output directory each),
which changes nothing in the RF. Before → after against each run's
reference; AU4 "added" is the power difference.

| Run | AU1, AU2 change | AU4 added: ld-decode / reference / predicted | AU3 | EF2 (BLER, worst 10 s) | EF3, EF5 | Verdict |
|-----|-----------------|----------------------------------------------|-----|------------------------|----------|---------|
| Noise 54.8 dB CNR, CAV 55 mm | 0.000; ≤ 0.013 dB | −52.8, −51.5 / −57.0, −56.9 / −57.4, −57.4 dB | −53 → −42 dB | **7.0 × 10⁻²**, within the 8 × 10⁻² limit | identical PCM; Q refuted | refuted (EF2 > 3 × 10⁻²) |
| Noise 55.4 dB CNR, CLV | 0.000; ≤ 0.014 dB | −53.2, −52.0 / −57.5, −57.5 / −57.9, −57.9 dB | −53 → −43 dB | **4.75 × 10⁻²**, within the limit | identical PCM; Q refuted | refuted (EF2) |
| Time-base error 9.9 µs p-p, 30 Hz | −0.005; ≤ 0.060 dB | −66.5, −64.8 / −33.4, −31.6 / −33.4, −31.6 dB (nominal clock) | −53 → −51 dB | 1.4 × 10⁻⁵ | confirmed | confirmed |
| Time-base error 0.62 µs p-p, 120 Hz | −0.005; ≤ 0.014 dB | −66.5, −64.8 / −45.4, −43.7 / −45.4, −43.6 dB (nominal clock) | −53 → −52 dB | 2.7 × 10⁻⁵ | confirmed | confirmed |
| 0.8 µm pits, linear | 0.000; ≤ 0.003 dB | −72.6, −70.8 / none, −98 dB | unchanged | 4.1 × 10⁻⁵ | confirmed | confirmed |
| Crosstalk (against 0.8 µm pits) | 0.000; ≤ 0.002 dB | −82.0, −82.1 / −96, −99 dB | unchanged | 4.1 × 10⁻⁵ (unchanged) | confirmed | confirmed |
| 0.8 µm phase pits (against the same pits, linear) | −0.001; **+0.72, −2.49 dB** | −59.8, −51.7 / −39.4, −44.2 dB | −53 → −43 dB | **0.71**, beyond the limit | PCM differs; Q refuted | refuted |
| 0.4 µm phase pits | 0.000; ≤ 0.004 dB | −71.5, −70.6 / −78, −84 dB | −53 → −52 dB | 8.5 × 10⁻³ | identical PCM; Q refuted | refuted (EF5) |

AU5 (crosstalk between the channels) stays at −94 dB or below on every run
except the 0.8 µm phase pits, where channel II leaks into I at −70.9 dB.

**Against the predictions.**

- **Noise: confirmed.** The reference demodulator's added noise is
  −57.0 dB at 55 mm and −57.5 dB on CLV, against −57.4 and −57.9 dB from
  the noise model: within 0.4 dB, on both channels. ld-decode adds 4.2 and
  5.4 dB more (−52.8 / −51.5 dB): it is that much noisier than an IEC FM
  demodulator on the same RF, which joins finding A2. At the video's
  §12.2.2 limit the audio's SNR is 57 dB through the reference and 52 dB
  through ld-decode, both below the system's 60 dB (Isailović §1.9.1). The **EFM** is the more
  sensitive channel: BLER passes the recommended 3 × 10⁻² of §13.1.6 at
  both noise limits (7.0 and 4.75 × 10⁻²) but stays within its
  8 × 10⁻² limit, and C2 still corrects every error (decode-orc's PCM is
  identical). The subcode loses sections to CRC failures (EF5), as it must
  at that BLER. A disc at the video SNR limit is therefore at the edge of
  the EFM limit; typical discs (58–63 dB CNR) are well inside.
- **Time-base error: the decoder follows the time base.** The reference
  demodulator, which demodulates on the RF's nominal clock, shows exactly
  the predicted tones: fa·π·f·(p-p) of deviation, −33.4 and −31.6 dB at
  30 Hz, −45.4 and −43.7 dB at 120 Hz. ld-decode adds only −66.5 dB
  however large the error: it corrects the audio by its own measured time
  base, as the plan allowed. EFM is unaffected (a clock-recovering
  decoder).
- **Pits and crosstalk: no change**, as predicted.
- **Phase pits.** At 0.4 µm (the production width) the audio is unchanged
  and BLER rises to 8.5 × 10⁻³, inside §13.1.6; the subcode loses a few
  sections. At 0.8 µm the replica of the video below the carrier (U8)
  overwhelms the EFM (BLER 0.71, decode-orc's PCM differs) and adds
  −39 to −44 dB of noise to the audio in the reference demodulator, and a
  response error of up to 2.5 dB in ld-decode. 0.8 µm phase pits are
  wider than the production discs' (0.4–0.6 µm) and their readout is the
  model's least certain (S11 note), so this is recorded as the model's
  prediction for wide pits, not as a decoder finding. It is the first
  measurement of the replica in the audio and EFM bands; the real
  captures' low band (Task 8.3, below) is consistent with it at 0.5–0.6 µm.

### Tolerance sweep with audio and EFM (audio and EFM plan Task 8.2)

Each key at both edges of its IEC tolerance on the inner CAV disc, as an
A/B against the nominal settings:

| Key | Edge | AU1 change | AU2 change at 15 / 20 kHz | AU4 (ld-decode; reference) | EF2 | Verdict |
|-----|------|------------|---------------------------|----------------------------|-----|---------|
| `analogue_level_db`, with EFM | −31 | 0.000 dB | −0.002 / 0.00 dB | −65.0 → −65.5; −71.6 → −71.5 dB | 1.4 × 10⁻⁵ | confirmed |
| | −29 | 0.000 dB | −0.002 / 0.00 dB | −65.0 → −64.4; −71.6 → −71.6 dB | 1.4 × 10⁻⁵ | confirmed; 2 pits and 1 land vanished |
| `analogue_level_db`, without EFM | −27 | 0.000 dB | +0.001 / 0.00 dB | −76.5 → −76.5; −88.9 → −88.6 dB | — | confirmed |
| | −25 | 0.000 dB | −0.000 / 0.00 dB | −76.5 → −76.2; −88.9 → −88.9 dB | — | confirmed |
| `efm_level_db` | −28 | 0.000 dB | −0.002 / 0.00 dB | −65.0 → −66.2; −71.6 → −73.5 dB | 1.2 × 10⁻⁴ | confirmed |
| | −26 | 0.000 dB | −0.002 / 0.00 dB | −65.0 → −63.6; −71.6 → −69.6 dB | 0 | confirmed; 67 pits and 64 lands vanished |
| `audio_pre_emphasis.t1_us` | 73.5 | −0.031 dB | −0.140 / −0.14 dB | unchanged | 1.4 × 10⁻⁵ | confirmed |
| | 76.5 | +0.032 dB | +0.136 / +0.14 dB | unchanged | 1.4 × 10⁻⁵ | confirmed |
| `high_pass_t1_us` | 70 | 0.000 dB | −0.001 / 0.00 dB | unchanged | 1.4 × 10⁻⁵ | confirmed |
| | 80 | 0.000 dB | −0.002 / 0.00 dB | unchanged | 1.4 × 10⁻⁵ | confirmed; none vanished |
| `pre_emphasis_t2_us` | 4.9 | 0.000 dB | −0.001 / 0.00 dB | −65.0 → −64.8; −71.6 → −71.3 dB | 1.4 × 10⁻⁵ | confirmed; 1 pit vanished |
| | 5.1 | 0.000 dB | −0.002 / 0.00 dB | −65.0 → −65.2; −71.6 → −71.9 dB | 1.4 × 10⁻⁵ | confirmed |
| `pre_emphasis_t3_ns` | 312 | 0.000 dB | −0.003 / 0.00 dB | unchanged | 0 | confirmed |
| | 324 | 0.000 dB | −0.001 / 0.00 dB | −65.0 → −64.9; −71.6 → −71.5 dB | 1.4 × 10⁻⁵ | confirmed; none vanished |
| `low_pass_cutoff_mhz` | 1.7497 | 0.000 dB | −0.001 / 0.00 dB | unchanged | 1.4 × 10⁻⁵ | confirmed |
| | 1.7578 | 0.000 dB | −0.002 / 0.00 dB | unchanged | 2.7 × 10⁻⁵ | confirmed; none vanished |
| | 1.743 (out of tolerance, below) | 0.000 dB | −0.001 / 0.00 dB | unchanged | 0 | confirmed |

EF3 and EF5 are confirmed on every edge, and the video A/B (reported)
changes no more than the AV1 disc effect. The six edges past 0.999 and the
cutoff's corrected edges were run after outliers plan Tasks 1.1 and 1.2;
the vanished pits and lands are from the run summary. The 1.743 MHz run
was made with the first derivation of the cutoff tolerance, from the
1.75 MHz point alone; at 1.743 MHz the 2 MHz point reads −28.93 dB,
outside §13.1.2, so that run tested an out-of-tolerance setting (E2 note,
"Cutoff tolerance"). It is kept for the record.

- **t₁: confirmed to 0.001 dB.** AU1 moves by −0.031 / +0.032 dB and AU2
  at 15 kHz by −0.140 / +0.136 dB, against −0.031 / +0.032 and −0.141 /
  +0.137 dB predicted: ld-decode de-emphasises at 75 µs whatever the disc
  used, so a disc at the edge of the PAL tolerance reads 0.14 dB off at
  high frequencies.
- **Levels.** The audio is unchanged, as predicted for FM. The prediction
  that the AU4 floor follows the subcarrier level is refuted; the S6 note
  ("The audio floor with EFM") derives why. The floor is the other
  subcarrier's amplitude modulation by 1/√(1 − x_E²). Digital silence's
  frame-rate lines near f_II − f_I become tones at 4.2, 3.1, 11.6, 10.5 and
  18.9 kHz. Against the subcarrier, this does not depend on a_A. The
  derivation predicts −71.47 / −71.03 dB at nominal, +0.07 dB at −31 dB
  analogue and −1.93 dB at −28 dB EFM. The reference demodulator measured
  −71.57 / −71.15 dB, +0.04 dB and −1.92 dB: within 0.13 dB everywhere.
  ld-decode's floor moves by 1.2 dB for the 1 dB of EFM.
- **EFM filters and cutoff.** No change in the audio, and BLER at its
  baseline value or below, as predicted.
- **Past the carrier's peak.** Six edges raise the EFM's peaks (more
  level, more of the shelf's high band, a wider low-pass, or relatively
  more subcarrier), and on the programme EFM the slice level then passes
  0.999, reaching 0.9996–1.023 (at the nominal settings it reaches 0.988).
  These were first refused at a 0.999 limit; S7 now cuts them as a
  recorder would (outliers plan Task 1.2). Three of them vanish features:
  `efm_level_db` −26 (67 pits and 64 lands, 262 edges merged in 11 s),
  `analogue_level_db` −29 (2 pits, 1 land) and `pre_emphasis_t2_us` 4.9
  (1 pit). At the other three |s| passes 0.999 but never reaches the
  vanishing threshold √(1 − r²) at a turn (S7 note). Even the 262 merged
  edges change nothing measurable: the audio is unchanged, AU4 rises by
  the EFM's level as at the other EFM edges, and BLER is 0. That is as
  expected: a pit or land shrinks continuously as |s| approaches the
  peak, so the one that vanishes was already far shorter than a carrier
  period, and removing it changes the pit pattern by little.

### Audio and EFM levels on real captures (audio and EFM plan Task 8.3)

The method and the predictions are above ("Audio and EFM levels on real
captures"), written before the captures were measured.
`scripts/audio_efm_levels.py` on the seven excerpts:

| Quantity | GGV1069 55 mm | 74.6 mm | 96.3 mm | GGV1069 55 mm, LD-V4400 | Checking Dolby Surround (CAV) | Bambi (CLV) | Cinderella (CLV) |
|---|---|---|---|---|---|---|---|
| Subcarrier I re carrier | −17.89 dB | −21.29 dB | −23.01 dB | −18.50 dB | −21.52 dB | −20.23 dB | −20.85 dB |
| Subcarrier II re carrier | −18.92 dB | −22.15 dB | −23.78 dB | −19.52 dB | −22.29 dB | −21.22 dB | −21.69 dB |
| EFM, 400–500 kHz in 30 kHz, re carrier | (−50.09 dB, no EFM) | (−54.60 dB) | (−56.91 dB) | (−49.13 dB) | −22.06 dB | −22.39 dB | −22.96 dB |
| Background 2.45–2.66 MHz in 30 kHz | −53.35 dB | −57.78 dB | −61.87 dB | −54.02 dB | −52.17 dB | −53.20 dB | −53.04 dB |
| Product 2f_I − f_II | below −57.9 dB | below −63.0 dB | below −66.2 dB | below −58.4 dB | below −50.9 dB | below −51.6 dB | below −51.6 dB |
| Product 2f_II − f_I | below −59.8 dB | below −59.6 dB | below −64.9 dB | below −60.1 dB | below −58.9 dB | below −59.6 dB | below −59.4 dB |

**Against the prediction** (capture minus model):

| | GGV1069 55 mm | 74.6 mm | 96.3 mm | LD-V4400 55 mm | Dolby (CAV) | Bambi (CLV) | Cinderella (CLV) |
|---|---|---|---|---|---|---|---|
| Subcarrier I | **−3.51 dB** | **−1.74 dB** | −1.19 dB | **−4.12 dB** | **−2.43 dB** | **−2.51 dB** | **−3.13 dB** |
| Subcarrier II | **−3.72 dB** | **−1.98 dB** | −1.44 dB | **−4.32 dB** | **−2.40 dB** | **−2.65 dB** | **−3.12 dB** |
| EFM | — | — | — | — | **−4.33 dB** | **−6.14 dB** | **−6.71 dB** |

(bold: beyond the ±1.5 dB that the IEC tolerance and the readout allow.)

- **The subcarriers read 2.4–4.3 dB low near 55 mm, 1.2–2.0 dB low at
  74.6 and 96.3 mm.** On all four discs and both players. The difference
  shrinks with radius, as the readout's own transfer ratio
  H(fa/v)/H(8.1 MHz/v) does, so it is the readout of the subcarriers
  against the carrier rather than the recorded level (which would be the
  same at every radius). The model was then varied, one setting at a time,
  at 55 mm (and 96.3 mm where noted); the levels are I, II re carrier
  against the capture's −17.89 / −18.92 dB, and the chroma through the IEC
  chain against GGV1069's burst 48.8 IRE and multiburst 3.58 MHz
  +2.40 dB:

  | Model at 55 mm | Subcarriers | Burst, IRE | Multiburst 3.58 MHz |
  |----------------|-------------|------------|---------------------|
  | Ideal disc (the prediction) | −14.38 / −15.20 dB | 51.0 | +2.68 dB |
  | 0.5 µm phase pits | −14.90 / −15.66 dB | 49.2 | +2.48 dB |
  | 0.6 µm phase pits | −15.38 / −16.13 dB | — | — |
  | 0.5 µm, pit depth 80 or 130 nm | −14.94 / −15.70, −14.82 / −15.59 dB | 49.1, 49.5 | +2.45, +2.54 dB |
  | 0.5 µm, cutting exposure model | −13.53 / −14.42 dB | — | — |
  | 0.5 µm, uniform pupil (rim intensity 1) | −16.98 / −17.72 dB | 40.9 | +0.74 dB |
  | Ideal disc, NA 0.48 | −17.92 / −18.60 dB (96.3 mm: −22.85 / −23.31) | 40.4 | +0.42 dB |

  Only a flatter readout transfer, a larger NA or a uniform pupil,
  reaches the capture's subcarrier levels. An effective NA of 0.48 fits
  all six GGV1069 levels within 0.5 dB, with the recorded level at
  −26 dB. But the same change takes the chroma in the FM band 8 IRE and
  2 dB away from GGV1069's, which 0.5–0.6 µm phase pits at NA 0.40 match
  within 0.3 dB (plan Task 10.1). No single readout in the model matches
  both, so no `calibrated` row is added. The difference is **unexplained**.
  It is held for the real-disc plan's Task 3.5, which measures the audio
  levels on more discs (outliers plan Phase 3, "Levels, BLER and products
  on real discs" below: the readout on the discs with EFM, and a recorded
  level about 2.2 dB low on GGV1069). It does not touch ld-decode, which demodulates the
  subcarriers' frequency, not their level.
- **The EFM reads 4.3–6.7 dB low** on the three discs with EFM, 1.9–3.6 dB
  more than their subcarriers. Its 400–500 kHz band is read with almost no
  loss (H at 0.045 cycles/µm), so the readout cannot explain the extra.
  Either these discs record EFM below the −27 ± 1 dB of §13.1.5, or the
  player's RF output falls by 2–4 dB from 2.3 MHz down to 0.45 MHz. The
  captures cannot tell which. **Unexplained**, recorded as data (outliers
  plan Phase 3 below: a peak or quasi-peak Figure 25 detector accounts for
  2.2–2.5 dB of it).
- **The products are not seen.** No 2f_I − f_II or 2f_II − f_I line rises
  3 dB above its background on any excerpt. The model's lines (−70.7 to
  −78.4 dB without EFM) lie below the captures' backgrounds, so the
  captures are consistent with them. With EFM, the model's 2f_II − f_I
  line (−59.1, −57.9 dB) is at the captures' bound (below −58.9 to −59.6
  dB).
- **The low band of a disc without EFM.** GGV1069 has no EFM, yet its
  400–500 kHz band reads −50.1, −54.6 and −56.9 dB at the three radii,
  against −74.0, −79.1 and −81.1 dB on the ideal disc. The phase-pit
  readout puts its replica of the video there (finding U8): −49.9, −54.4
  and −58.6 dB with 0.5 µm pits, −47.5, −51.8 and −56.0 dB with 0.6 µm.
  The background between the subcarriers agrees as well: −53.4, −57.8
  and −61.9 dB, against −54.2, −59.1 and −61.6 dB with 0.5 µm pits. On
  the capture, the band carries lines at the harmonics of the line rate,
  +1.5 dB above the spectrum between them at 55 mm and +8.2 dB at
  96.3 mm, where the model's replica has +11.2 dB. So part of it is
  correlated with the video, as the replica is, and the rest is the disc's
  noise. The levels are consistent with the phase-pit replica, but they do
  not prove it.

### Levels, BLER and products on real discs (outliers plan Phase 3)

Outliers plan Tasks 3.1–3.4, for outliers R1, R2, P1, P2 and P3, under the
real-disc plan's rule that the prediction comes first. Everything below
this heading's "Prediction" was written before any new excerpt was
measured.

**What is measured.** `scripts/audio_efm_levels.py` as in Task 8.3, with
four more quantities, each checked on model RF first:

- the **sync tip → blanking** envelope ratio (7.6 → 8.1 MHz): the readout's
  and the player's transfer across the carrier's band, from the capture
  itself;
- the **recorded subcarrier level from the carrier's AM**. On D4 the
  carrier's amplitude is (4/π)·√(1 − s²) (S6 note), so the read envelope
  carries −a_A²·cos(θ_I − θ_II) at f_II − f_I = 511 kHz, where the
  readout's transfer is the carrier's own. Detected coherently against the
  subcarriers' phase difference, this gives a_A, and the D4 level, without
  the readout's transfer at 2.3–2.8 MHz. Checks: the ideal disc at 55 mm
  reads a_A 0.0996, −25.98 dB, against the 0.0994 and −26.00 dB it records.
  A synthetic pit train with EFM (a_A 0.05926, a_E 1.837, no readout)
  reads 0.0625, +0.47 dB, so on discs with EFM the capture is set against
  the model measured the same way. The phase-pit readout's carrier does not
  follow √(1 − s²) exactly: 0.5 µm phase pits read 0.7–1.3 dB lower
  without EFM, 4.9 dB lower with it;
- the **second-harmonic products** 2f_c − f_I and 2f_c − f_II, detected
  coherently over 12–18.5 MHz against 2φ_c − θ_a (φ_c the carrier band's
  phase), so the video's FM does not spread them, relative to the mean
  carrier envelope; the floor is the same detection against 2φ_c + θ_a,
  40–90 dB below the model's lines;
- the **carrier on EFM peaks**: the mean envelope² where the read EFM
  baseband is in its top 0.1 %, relative to its mean;
- the **video SNR**: 100 IRE over the rms noise of lines 11–15 of each field
  (blank on a LaserVision disc), 12–60 µs, unweighted in 4.2 MHz, as S9
  defines it.

BLER is `scripts/efm_compare.py --bler` on ld-decode's `.efm` of each
excerpt (40 frames, about 9 000 blocks).

**Captures** (catalogue labels; 40 frames each, cut with `ld-cut`, paths in
the untracked `build/captures/manifest.yaml`, SHA-256 in
`build/captures/phase3/sha256.txt` and `build/captures/phase3_efm/sha256.txt`):

- GGV1069 side 1 on five captures: LD-V4300D unit 1 (2019, 2020, 2025),
  LD-V4400 and CLD-V2800, each at pictures 300, 3000, 6000, 9000, 12000,
  15000, 18000, 21000 and 24700 (`ld-cut -S`, by picture number), that is
  55.5 to 96.2 mm with picture 1 at 55 mm and a 1.6667 µm pitch. The disc's
  pictures run from 4 to 25 200;
- Bambi and Cinderella side 1 (CLV, LD-V4300D unit 1) at file frames 1000,
  20000, 40000, 60000 and 66000 (Bambi) or 70000 (Cinderella), playing
  times 0:22 to 38:46;
- for BLER, every catalogued NTSC disc with EFM: Checking Dolby Surround
  (CAV, pictures 546, 14546, 29546 and 44546), Computer Graphics Special
  side 1 (CAV, NTSC-J, unit 1, pictures 1569, 23584 and 41866), and on the
  LD-V4300D "Banana1" The Great Pyramid (CLV, 0:22), Terminator 2 side 2
  (CLV, 0:23 and 2:03), the Highlander THX opening (CLV, 0:17), Airbus
  (CAV, picture 497) and cat-a-log (CAV, picture 660), with Bambi and
  Cinderella above. Whether each carries EFM is read from its spectrum
  first.

**Task 3.1, the readings of the level** (`scripts/audio_efm_derivations.py
level-readings`; the D4 level, and so every capture against the model,
under each reading, against decision 5):

| Reading of "in the recorded frequency spectrum" | Subcarriers | EFM |
|---|---|---|
| D4, the limited pit pattern (decision 5, the model) | 0 | 0 |
| The Figure 22 sum before the limiter | −6.00 dB (−26 dB), −6.01 dB (−30 dB) | −6.02 dB |
| The read signal, IEC reference readout, set at CAV 55 / 74.6 / 96.3 / 145 mm | −11.21 / −6.04 / −3.78 / −1.89 dB | as the subcarriers, less H(0.45 MHz)/H(2.3 MHz) |
| The read signal, set on CLV 10.1 / 11.4 m/s | −11.88 / −9.17 dB | as above |

The subcarrier lines are sinusoids, which every detector reads alike. The
EFM is not, and the Figure 25 detector is not stated. Through a
Gaussian 30 kHz RBW and a 30 kHz VBW, at the band's maximum in 400–500 kHz,
against the rms (power) detector that decision 6 declares:

| Detector | Digital silence (the §13.1.5 condition) | Programme |
|---|---|---|
| rms (power average) | 0 | 0 |
| Sample, log-averaged | −1.48 dB | −1.92 dB |
| Sample, median | +0.05 dB | −1.41 dB |
| Positive peak, max hold 10 / 100 sweeps | +2.36 / +2.48 dB | +4.57 / +6.48 dB |
| Quasi-peak (CISPR band B time constants) | +2.16 dB | +4.15 dB |

A detector that reads high puts less EFM on the disc by as much. Digital
silence repeats frame for frame, so its spectrum is lines 7350 Hz apart and
a peak reading is bounded (+2.5 dB). The **mean** density over 400–500 kHz
that Task 8.3 measures is the same on programme as on digital silence
(−0.04 dB), so the programme content of the captures does not bias the
comparison.

Sources ([secondary sources](disc-model/secondary-sources.md)):
Philips Technical Review 33 (1973) p. 182 states that brightness, colour
and sound "are combined in an amplitude ratio of 10 : 2 : 1" and that "the
amplitude ratio therefore becomes 20 : 2 : 1 after limiting"; US 4,683,502
sets the subcarriers "at around one tenth the video carrier level", "further
lowered by 6 dB by passage through the limiter", and the EFM "to about one
tenth the level of the video main carrier" before the adder. Both put the
recorders' setting before the limiter at −20 dB, and the recorded line at
−26 dB: the IEC figure is the limited spectrum, decision 5. No source names
the Figure 25 detector.

**Prediction.** ld-creator's RF at each excerpt's radius and format,
through the IEC reference readout and front end and the Domesday
Duplicator profile (`build/levels_radius_model/`, `build/bler_model/`). In
brackets, 0.5 µm phase pits with 45° walls, which matched GGV1069's chroma
(findings, U8). GGV1069 (analogue audio at −26 dB, no EFM; T the
readout's ratio H(f_I/v)/H(8.1 MHz/v)):

| Picture | Radius | Readout T, I | I / II re carrier | Sync tip → blanking | Recorded level from the AM (D4) | 2f_c − f_I, 2f_c − f_II |
|---|---|---|---|---|---|---|
| 300 | 55.5 mm | +11.00 dB | -14.60 / -15.41 (-15.12 / -15.87) dB | -1.31 (—) dB | -25.99 (-27.24) dB | -90.4, -77.7 (-89.8, -82.4) dB |
| 3000 | 60.0 mm | +9.32 dB | -16.27 / -17.02 (-16.79 / -17.49) dB | -1.05 (-1.04) dB | -26.00 (-27.27) dB | -66.8, -56.3 (-70.0, -59.0) dB |
| 6000 | 65.0 mm | +7.91 dB | -17.68 / -18.37 (-18.18 / -18.83) dB | -0.84 (-0.80) dB | -26.00 (-27.20) dB | -49.4, -46.5 (-50.9, -47.4) dB |
| 9000 | 70.0 mm | +6.83 dB | -18.76 / -19.41 (-19.24 / -19.84) dB | -0.68 (-0.64) dB | -26.01 (-27.10) dB | -43.0, -41.8 (-43.5, -42.1) dB |
| 12000 | 75.0 mm | +5.98 dB | -19.61 / -20.23 (-20.08 / -20.64) dB | -0.58 (-0.53) dB | -26.01 (-27.00) dB | -39.3, -38.8 (-39.4, -38.9) dB |
| 15000 | 80.0 mm | +5.30 dB | -20.30 / -20.88 (-20.74 / -21.28) dB | -0.49 (-0.45) dB | -26.01 (-26.93) dB | -36.8, -36.8 (-36.7, -36.7) dB |
| 18000 | 85.0 mm | +4.73 dB | -20.86 / -21.42 (-21.29 / -21.80) dB | -0.40 (-0.32) dB | -26.02 (-26.85) dB | -35.0, -35.2 (-34.8, -35.1) dB |
| 21000 | 90.0 mm | +4.26 dB | -21.33 / -21.87 (-21.74 / -22.23) dB | -0.34 (-0.18) dB | -26.01 (-26.77) dB | -33.6, -34.0 (-33.4, -33.8) dB |
| 24700 | 96.2 mm | +3.79 dB | -21.81 / -22.33 (-22.20 / -22.67) dB | -0.32 (-0.37) dB | -26.02 (-26.67) dB | -32.3, -32.9 (-32.0, -32.7) dB |

Discs with EFM (subcarriers at −30 dB, EFM at −27 dB). On CLV the levels
do not depend on radius, since the track speed and so every spatial
frequency is the same:

| Disc | I / II re carrier | EFM re carrier | Sync tip → blanking | Recorded level from the AM (D4) | Carrier on EFM peaks |
|---|---|---|---|---|---|
| CAV 56.7 mm, programme EFM | -19.17 / -19.96 dB | -17.86 dB | -1.23 dB | -30.70 dB | -2.69 dB |
| CLV 10.1 m/s, programme EFM | -17.80 / -18.64 dB | -16.39 dB | -1.45 dB | -30.78 dB | -2.69 dB |
| CLV 10.1 m/s, digital silence (56.6 and 121.8 mm alike) | -17.72 / -18.57 dB | -16.25 dB | -1.45 dB | -30.66 dB | -1.59 dB |
| as above, 0.5 µm phase pits | -18.21 / -19.00 dB | -17.05 dB | -1.51 dB | -35.52 dB | +0.84 dB |

BLER against the surface-noise key (S9) and the video SNR measured as
above, on the programme EFM (frames 180–219 of the audio and EFM
programme). On the ideal disc the SNR is 38.2 dB (CAV) and 36.9 dB (CLV),
not infinite: the audio and EFM's effect on the video (P1) sets that floor:

| Surface noise key | CAV 56.7 mm: video SNR, BLER | CLV 10.1 m/s: video SNR, BLER |
|---|---|---|
| 50 dB | 27.6 dB, 0.93 | —, 0.95 |
| 53 dB | 28.7 dB, 0.27 | 27.7 dB, 0.31 |
| 56 dB | 31.3 dB, 0.024 | 30.1 dB, 0.029 |
| 59 dB | 33.5 dB, 0.002 | 32.3 dB, 0.0023 |
| 62 dB | 35.2 dB, 0 | 34.0 dB, 0.00022 |

The predictions for each task:

- **Task 3.2.** If R1 is the readout, the capture's sync tip → blanking
  ratio departs from the model's as its subcarriers do, and the recorded
  level from the AM is the model's (−26 dB on GGV1069) at every radius. If
  it is the recording, the AM level is low by the same amount at every
  radius and on every player. The per-player term is compared with the
  0.6 dB of Task 8.3.
- **Task 3.3.** Typical discs (58–63 dB CNR, Badger & Allen) read a video
  SNR of 33–36 dB here and a BLER of 2 × 10⁻⁴ to 5 × 10⁻³. P2 (video
  sidebands in the EFM band) adds about 1 in 10⁴ at high CNR.
- **Task 3.4.** On GGV1069 the products rise from below −66 dB at
  55–60 mm to −32 to −33 dB at 96 mm, as the readout passes 13.4–13.9 MHz.
  On discs with EFM the carrier falls 2.7 dB on the top 0.1 % of programme
  EFM.

#### Results (outliers plan Phase 3)

Every excerpt was measured as the model was (`build/levels_radius_model/json/`).

**Task 3.2: GGV1069 against radius and player** (`scripts/level_decomposition.py`).
The rows are the LD-V4300D unit 1 2019 capture. The 2020 and 2025
captures agree with it within 0.1 dB in every column. The LD-V4400 capture
starts at picture 832, so it has no picture 300. Task 8.3's "LD-V4400
55 mm" excerpt (file frame 300) was therefore at about 56.4 mm, which by
itself moves its prediction by about 0.5 dB.

| Capture | Picture | Radius | Sync tip → blanking, capture / model | D I / II | ΔT I (from the ratio) | Recorded level from the AM, capture − model | Readout T I = read − recorded, capture / model |
|---|---|---|---|---|---|---|---|
| v4300d_2019 | 300 | 55.5 mm | -1.10 / -1.31 dB | -3.47 / -3.68 dB | -1.35 dB | -3.36 dB | +11.28 / +11.39 dB |
| v4300d_2019 | 3000 | 60.0 mm | -0.90 / -1.05 dB | -2.77 / -2.99 dB | -1.04 dB | -3.26 dB | +10.22 / +9.73 dB |
| v4300d_2019 | 6000 | 65.0 mm | -0.75 / -0.84 dB | -2.25 / -2.53 dB | -0.67 dB | -2.76 dB | +8.83 / +8.33 dB |
| v4300d_2019 | 9000 | 70.0 mm | -0.62 / -0.68 dB | -1.94 / -2.16 dB | -0.48 dB | -2.59 dB | +7.90 / +7.25 dB |
| v4300d_2019 | 12000 | 75.0 mm | -0.54 / -0.58 dB | -1.73 / -1.94 dB | -0.28 dB | -2.39 dB | +7.06 / +6.40 dB |
| v4300d_2019 | 15000 | 80.0 mm | -0.47 / -0.49 dB | -1.61 / -1.85 dB | -0.13 dB | -2.19 dB | +6.30 / +5.72 dB |
| v4300d_2019 | 18000 | 85.0 mm | -0.43 / -0.40 dB | -1.38 / -1.60 dB | +0.19 dB | -2.18 dB | +5.95 / +5.15 dB |
| v4300d_2019 | 21000 | 90.0 mm | -0.43 / -0.34 dB | -1.33 / -1.57 dB | +0.62 dB | -2.32 dB | +5.67 / +4.68 dB |
| v4300d_2019 | 24700 | 96.2 mm | -0.64 / -0.32 dB | -1.20 / -1.44 dB | +2.70 dB | -2.46 dB | +5.47 / +4.21 dB |

D is capture minus the ideal-disc model. ΔT is the readout term estimated
from the sync tip → blanking ratio. The recorded level from the AM is the
capture minus the ideal model, both measured the same way; against 0.5 µm
phase pits it is 0.65–1.27 dB less negative. The decomposition
D = C + k·ΔT + P_player, over all five captures:

Fit on pictures [300, 6000, 12000, 18000, 24700]: 48 values, rms residual 0.50 dB

| Term | Value | ±2σ |
|---|---|---|
| C (constant) | -2.18 | 0.32 |
| k (readout term) | +0.46 | 0.12 |
| P v4300d_2020 − v4300d_2019 | -0.10 | 0.45 |
| P v4300d_2025 − v4300d_2019 | -0.20 | 0.45 |
| P v4400 − v4300d_2019 | +0.53 | 0.48 |
| P v2800 − v4300d_2019 | -0.65 | 0.47 |

Held out (40 values, pictures [3000, 9000, 15000, 21000]): rms residual 0.43 dB, largest 0.93 dB

- **The constant is about −2.2 dB, and the carrier's AM places it on the
  disc.** C = −2.18 ± 0.32 dB. The recorded level from the AM leaves out
  the readout's and the player's response at 2.3–2.8 MHz. It is
  2.2–3.4 dB below the model on every capture, and 1.3–2.1 dB below
  against phase pits. GGV1069 records its subcarriers at about −28 to
  −29 dB, outside §7.2.2's −26 ± 1 dB.
- **The readout term is half what the sync tip → blanking ratio implies**
  (k = 0.46 ± 0.12). On GGV1069 the two readout estimates disagree by up
  to 1.3 dB. Read minus recorded matches the model at 55.5 mm (+11.28
  against +11.39 dB) and is 0.5–1.3 dB flatter beyond 60 mm.
- **Players.**
  - The three LD-V4300D unit 1 captures (2019, 2020, 2025) agree within
    0.2 dB. This is the repeatability floor.
  - LD-V4400: +0.53 ± 0.48 dB. CLD-V2800: −0.65 ± 0.47 dB.
  - Task 8.3's 0.6 dB difference (LD-V4400 lower) was mostly the radius
    error above.
  - The CLD-V2800's read-minus-recorded is 1.1–1.5 dB below the model's
    at 55–80 mm and within 0.6 dB of it beyond 85 mm. The other players'
    is flatter than the model's.
- **Held out:** on the four radii not fitted, rms 0.43 dB and largest
  0.93 dB.

**Discs with EFM.** The CLV discs are compared with the model at 10.1 m/s
and the CAV discs with the model at 56.7 mm. The model's recorded
subcarrier level from the AM is −30.70 dB (CAV) and −30.78 dB (CLV). Its
EFM re subcarrier I is +1.31 dB (CAV) and +1.41 dB (CLV).

| Excerpt | Video SNR | Background, 2.45–2.66 MHz | BLER | Carrier on EFM peaks | EFM re subcarrier I | Recorded subcarrier level (AM) | Sync tip → blanking |
|---|---|---|---|---|---|---|---|
| Checking Dolby Surround, picture 546 | 38.5 dB | −52.2 dB | 62 of 9808 (6.3 × 10⁻³) | +0.03 dB | −0.53 dB | −32.81 dB | −0.97 dB |
| as above, picture 14546 | 42.2 dB | −57.6 dB | 174 of 9808 (1.8 × 10⁻²) | −0.24 dB | −1.24 dB | −31.40 dB | −0.33 dB |
| picture 29546 | 44.0 dB | −61.8 dB | 155 of 9808 (1.6 × 10⁻²) | −0.39 dB | −1.60 dB | −30.80 dB | −0.28 dB |
| picture 44546 | 44.9 dB | −61.1 dB | 106 of 9808 (1.1 × 10⁻²) | −0.37 dB | −1.61 dB | −30.89 dB | −0.31 dB |
| Bambi, 0:22 | 38.9 dB | −53.2 dB | 133 of 9563 (1.4 × 10⁻²) | −0.30 dB | −2.16 dB | −30.75 dB | −1.03 dB |
| Bambi, 10:56 to 36:31 (four) | 39.8–39.9 dB | −54.9 to −55.1 dB | 10–19 of 9563 (1.0–2.0 × 10⁻³) | −0.30 to −0.37 dB | −2.21 to −2.40 dB | −30.59 to −30.72 dB | −0.88 to −0.89 dB |
| Cinderella, 0:23 | 39.5 dB | −53.0 dB | 24 of 9564 (2.5 × 10⁻³) | −0.08 dB | −2.12 dB | −31.85 dB | −0.91 dB |
| Cinderella, 10:57 to 38:45 (four) | 40.3–40.5 dB | −55.4 to −55.8 dB | 3–13 of 9564 (0.3–1.4 × 10⁻³) | −0.18 to −0.22 dB | −2.16 to −2.33 dB | −31.19 to −31.43 dB | −0.84 dB |
| The Great Pyramid (CLV, Banana1), 0:22 | 38.6 dB | −54.0 dB | 18 of 9807 (1.8 × 10⁻³) | −0.15 dB | −2.82 dB | −31.19 dB | −1.09 dB |
| Terminator 2 (CLV, Banana1), 0:23, 2:03 | 37.8 dB | −47.9 dB | 16, 20 of 9807 (1.6, 2.0 × 10⁻³) | −0.21, −0.20 dB | −2.29, −2.34 dB | −32.37, −32.28 dB | −1.07 dB |
| Highlander THX opening (CLV, Banana1), 0:17 | 38.2 dB | −47.8 dB | 684 of 9808 (7.0 × 10⁻²) | −0.01 dB | −2.73 dB | −34.12 dB | −0.97 dB |
| cat-a-log (CAV, Banana1), picture 660 | 35.8 dB | −50.4 dB | 20 of 9564 (2.1 × 10⁻³) | −0.41 dB | −0.40 dB | −30.24 dB | −1.10 dB |

Airbus and Computer Graphics Special carry no EFM. ld-decode finds no EFM
frame, and their 400–500 kHz band reads −52.7 dB and −46.6 to −58.2 dB.
They carry analogue audio only, recorded at −26.9 dB and −27.2 to
−27.6 dB by the AM.

- **On the discs with EFM the recording is at the standard and the
  readout is flatter.**
  - The recorded subcarrier level from the AM is within 0.1 dB of the
    model on Bambi.
  - It is 0.5–1.1 dB below on Cinderella, The Great Pyramid and Dolby
    beyond its first picture.
  - It is 1.6–3.3 dB below on Terminator 2, Dolby's picture 546 and the
    Highlander opening.
  - On CLV the model's readout ratio does not depend on radius, and
    neither does the captures': Bambi's and Cinderella's sync tip →
    blanking is −0.84 to −0.89 dB at every playing time, against the
    model's −1.45 dB.
  - On Bambi, read minus recorded is 2.5 dB below the model's (10.5
    against 13.0 dB). Through the model's own (ratio, T) pairs, the sync
    tip → blanking ratio implies about 3 dB. The two estimates agree
    within about 0.7 dB and account for Task 8.3's −2.4 to −3.1 dB.
- **EFM re subcarrier I is low on every disc.**
  - 3.5–4.2 dB below the model on every CLV disc: Bambi and Cinderella at
    every playing time, The Great Pyramid, Terminator 2 and the Highlander
    opening.
  - 1.7–1.8 dB below on the two CAV discs at their inner pictures (Dolby,
    cat-a-log).
  - The model's readout reads 0.45 and 2.3 MHz nearly alike, and a flatter
    readout would narrow the gap further. So either the EFM is recorded
    low against the subcarriers, or the player's response falls from 2.3
    to 0.45 MHz.
  - A peak or quasi-peak Figure 25 detector (Task 3.1) would record the
    EFM 2.2–2.5 dB below the rms reading. That leaves −1.0 to −1.8 dB on
    the CLV discs and +0.4 to +0.6 dB on the CAV ones.
- **The carrier hardly falls on EFM peaks.** Every disc reads −0.01 to
  −0.41 dB, against −2.69 dB on the model's ideal disc and +0.84 dB with
  0.5 µm phase pits. The measure depends on the readout model, so it
  bounds the slice level only through that model.

**Task 3.3: BLER against noise.**

- **The captures are at or past the model's noiseless floor.** Their video
  SNR is 35.8–44.9 dB, inside or above Badger & Allen's 38–43 dB. That is
  above the model's own ideal disc with EFM (38.2 dB CAV, 36.9 dB CLV),
  whose floor is the audio and EFM's effect on the video (P1). Their
  background between the subcarriers (−47.8 to −61.8 dB) is likewise at
  or below the model's ideal disc (−52.7 and −51.4 dB). So no capture's CNR
  can be read from the model's SNR or background; each is beyond 62 dB.
- **BLER against the prediction.** At that CNR the model reads 0 (CAV) and
  2.2 × 10⁻⁴ (CLV). The captures read 3.1 × 10⁻⁴ to 1.8 × 10⁻², and
  7.0 × 10⁻² on the Highlander opening.
  - Within the predicted 2 × 10⁻⁴ to 5 × 10⁻³: Cinderella, Bambi beyond
    its first minute, The Great Pyramid, Terminator 2 and cat-a-log.
  - Not within it: Dolby (1.1–1.8 × 10⁻² at 42–45 dB SNR) and the
    Highlander opening, at SNRs where the model's noise gives no errors.
    Their errors come from something the model does not carry: defects
    and dropouts (G11), or the player.
- **P3 stays untested,** because no capture is near the §12.2.2 noise
  limit.
- **P2 gets an upper bound only:** 3 errored blocks in 9564 on Cinderella,
  3.1 × 10⁻⁴, which is above the model's 0–1 × 10⁻⁴ from the video's
  sidebands.

**Task 3.4: the second-harmonic products** (2f_c − f_I, 2f_c − f_II re the
carrier envelope):

| Picture | Radius | Model, ideal / 0.5 µm phase pits | LD-V4300D 2019 | 2020 | 2025 | LD-V4400 | CLD-V2800 | Floor (2019) |
|---|---|---|---|---|---|---|---|---|
| 300 | 55.5 mm | -90.4, -77.7 / -89.8, -82.4 dB | -70.1, -77.1 | -69.8, -76.9 | -69.1, -76.1 | — | -82.7, -71.3 | -87, -92 dB |
| 3000 | 60.0 mm | -66.8, -56.3 / -70.0, -59.0 dB | -75.3, -61.4 | -75.3, -62.0 | -73.9, -62.3 | -79.9, -60.0 | -63.7, -55.6 | -82, -91 dB |
| 6000 | 65.0 mm | -49.4, -46.5 / -50.9, -47.4 dB | -56.8, -53.5 | -56.9, -53.6 | -57.1, -53.6 | -59.5, -53.2 | -54.4, -51.3 | -105, -113 dB |
| 9000 | 70.0 mm | -43.0, -41.8 / -43.5, -42.1 dB | -51.6, -46.7 | -51.8, -46.8 | -51.9, -46.8 | -54.7, -49.1 | -49.3, -44.5 | -94, -102 dB |
| 12000 | 75.0 mm | -39.3, -38.8 / -39.4, -38.9 dB | -47.6, -43.4 | -47.8, -43.5 | -48.0, -43.5 | -51.1, -46.2 | -45.3, -41.3 | -85, -93 dB |
| 15000 | 80.0 mm | -36.8, -36.8 / -36.7, -36.7 dB | -41.0, -40.7 | -41.1, -40.7 | -41.1, -40.7 | -43.8, -39.7 | -39.0, -38.7 | -95, -96 dB |
| 18000 | 85.0 mm | -35.0, -35.2 / -34.8, -35.1 dB | -45.6, -44.0 | -45.7, -44.1 | -45.8, -44.2 | -47.6, -44.5 | -44.3, -42.5 | -88, -92 dB |
| 21000 | 90.0 mm | -33.6, -34.0 / -33.4, -33.8 dB | -40.0, -40.7 | -40.0, -40.7 | -40.0, -40.7 | -42.0, -38.8 | -38.3, -39.2 | -84, -89 dB |
| 24700 | 96.2 mm | -32.3, -32.9 / -32.0, -32.7 dB | -39.2, -37.0 | -39.4, -37.1 | -39.6, -37.1 | -43.6, -39.2 | -37.0, -35.1 | -83, -89 dB |

- **The products are seen on real discs for the first time.**
  - Beyond 60 mm they stand 30–60 dB above the detection floor and rise
    with radius as the model's do.
  - Beyond 65 mm they are 2–11 dB below the model, for the ideal disc and
    phase pits alike. 2–3 dB of that is the subcarriers' recorded level
    (above). The rest is the readout near 13.4–13.9 MHz, which falls
    faster there than the IEC reference optics.
  - At 55.5 mm the reference readout cuts 13.9 MHz off (1.34 cycles/µm,
    against its 1.26 cycles/µm cut-off). There the captures' 2f_c − f_I
    reads −69 to −83 dB, 8–21 dB above the model: the real readout reaches
    past the reference NA. 2f_c − f_II is within 6 dB of the model.
  - On discs with EFM the products read −34 to −40 dB at the outer
    pictures of Dolby and Computer Graphics Special, and −66 to −95 dB on
    CLV near 56 mm.
- **Against P1.** The model's lines are the right size within the
  readout's uncertainty, but their effect on the video is not seen. No
  capture's blank lines are as noisy as the model's ideal disc with EFM,
  and the carrier does not fall on EFM peaks as it does on the model's
  ideal disc. Both point to one of two causes:
  - shallower slice levels on real discs (the EFM recorded low, above);
  - a readout of the carrier's duty cycle unlike the linear model's. Tested
    since: 0.4 µm phase pits read the captures' carrier on EFM peaks
    (−0.31 dB), but every phase-pit readout leaves the blank lines
    noisier than the stripes (34.1 dB at 0.4 µm), so this one does not
    explain the video ([HLD open-points plan](hld-open-points-plan.md)
    Task 5.4).

**Task 3.5: fit or explain.**

- **R1 is explained on the discs with EFM, but not on GGV1069.**
  - On Bambi and Cinderella the difference is the readout, measured twice
    from the capture (the two within 0.7 dB of each other). The recorded
    level is within 0.1–1.1 dB of the standard.
  - On GGV1069 the disc records about 2.2 dB low: the decomposition's
    constant and the AM agree. The readout term left over is not explained.
    The sync tip → blanking ratio predicts twice the radius dependence
    seen, and the AM's readout disagrees with it by up to 1.3 dB.
  - No single readout fits both. An effective NA fitted to the levels
    already failed GGV1069's chroma (Task 8.3), so no `calibrated` row is
    added. R1 stays open, narrowed to GGV1069's readout term.
- **R2 is explained in part.**
  - The EFM is 3.5–4.2 dB low on CLV and 1.7–1.8 dB low on CAV, measured
    against the subcarriers recorded on the same disc.
  - A peak or quasi-peak Figure 25 detector accounts for 2.2–2.5 dB of
    that on every disc. It is the only reading in Task 3.1 that does. It
    would change decision 6, so it was put to the user. The source paper,
    read since (S6 note, "The EFM's level in the source paper"), gives the
    EFM as "approximately -22 dB" before the limiter, nearer the rms
    reading's −21.5 dB than the peak reading's −23.7 to −24.0 dB, and the
    user kept rms. R2 stays open: the EFM recorded low, or a player
    roll-off (outliers plan Task 5.2).
  - These captures do not separate it from a player roll-off between 2.3
    and 0.45 MHz.

### Readout outliers on real discs (outliers plan Phase 4)

Outliers plan Tasks 4.1–4.4, for outliers R3, R4, R5, R7, P8, P11, G4,
G5, G7, G8 and G9. They run the real-disc plan's Phase 1 (Tasks 1.1–1.4)
and Tasks 3.1–3.4 and 3.6. Each prediction below was written before the
captures it names were measured. Captures are named by catalogue label;
paths stay in the untracked `build/captures/manifest.yaml`, and each
excerpt's SHA-256 is in `build/captures/excerpts/excerpts.json` or the
task's report under `build/phase4_reports/`.

#### The tools (real-disc plan Tasks 1.1–1.4)

**Catalogue** (`scripts/capture_catalogue.py`; `build/captures/catalogue/`).
Every capture in the real-disc plan's tables has a row: 99 captures, cut
at three places each (capture frame min(300, length/10), the middle, and
300 frames from the end). The standard comes from the demodulated sync,
the frame range from the VBI picture numbers or CLV time codes, and the
EFM and analogue carriers from the RF spectrum:

- **EFM** is the mean density in 0.3–1.5 MHz over that in 1.9–2.15 MHz,
  where neither EFM nor the video's lower sidebands are strong. Discs known
  to carry EFM read +20 to +28 dB; discs without it, and ld-creator's RF
  (which carries none), read −6 to +11 dB. The threshold is 14 dB. Checking
  Dolby Surround reads +26.3 dB, ld-creator's CAV 55 mm RF +6.0 dB.
- **An analogue carrier** is present when its line stands 15 dB above the
  local floor.
- An excerpt without a 525- or 625-line frame (the capture starts before
  the picture, the player spins up or seeks, a field-repeat still) is
  marked "not locked" and left out of the format and the levels.

Every capture is NTSC at 39.996–40.013 MHz, except the MIT Aspen map,
whose excerpts never show a 525-line frame (an interactive disc of stills
and jumps). The results that change the plan's tables are in the
[real-disc plan's catalogue](real-disc-validation-plan.md#capture-catalogue).

**Excerpts and radius** (`scripts/capture_survey.py excerpt`;
`build/captures/excerpts/`). CAV radius is 55 mm + (picture − 1) ×
1.6667 µm. CLV radius solves r² = r₀² + v·p·t/π together with
r = v/(2π·f_rot), with f_rot read from the line-timing series and v held to
§4.7.2's 10.1–11.4 m/s ± 3 %. The cross-check is the sync tip → blanking
envelope ratio, read against a table made from model RF at known radii.

| Check | Acceptance | Result |
|---|---|---|
| ld-creator RF made at 82.3 mm, envelope ratio | within 0.2 mm | 82.42 mm |
| GGV1069 (LD-V4300D 2019) pictures 18, 11715, 24715, against the findings' 55, 74.6, 96.3 mm | within 0.5 mm | 55.03, 74.52, 96.19 mm |
| The same, from the envelope ratio | — | +4.2, +1.7, −5.3 mm off: the readout differs from the model's (R1, R3) |
| Bambi CLV at 0:00:56, 0:18:17, 0:36:35 | — | 55.25, 96.40, 124.03 mm at v = 10.36, 10.77, 10.61 m/s; one v for the three leaves 0.9 mm |

The envelope ratio is not a radius gauge on real discs: on CAV it carries
the disc's readout, and on CLV it does not depend on radius at all.

**Line lock** (`scripts/line_lock.py`). Each line's 0H is the
half-amplitude sync edge, refined by the burst's phase. The subcarrier is
continuous over the field (227.5 cycles per line), so the burst measures
the time-base error modulo 1/fsc, and the sync edge resolves the cycle. The
burst-phase estimate is corrected for the slope and curvature of the error
over the 6.55 µs from 0H to the burst's centre. The vertical interval is
bridged by a degree-4 fit over 12 lines either side, and the RF is
resampled by a Kaiser-windowed sinc (β 8, 16 taps a side) to 2730 samples
per line (12 fsc).

| Check (ld-creator CAV 55 mm, 40 µm eccentricity and 0.3 µs p-p at 210 Hz, 8 µs p-p in all) | Acceptance | Result |
|---|---|---|
| Timing series against the S10 tap (D7 edges matched to recording time by arc length through D5) | 1 ns rms | 0.075 ns rms (0.063 ns on the unimpaired run) |
| Line-locked impaired RF against line-locked unimpaired RF | the model's quadrature error | −46.5 dB (0.088 ns phase-equivalent), against about −50 dB for the quantisation of two 10-bit captures |

**Spectral library** (`scripts/rf_analysis.py`): Welch PSD, cross-spectra,
coherence, H1 transfer function and residual spectrum, each with its
interval, per-line carrier power, and a dropout detector (envelope below
0.3 of its median) whose lines are masked. In a seeded Monte Carlo every
interval covers the truth within 3σ of its stated level. The detector found
40 of 40 dropouts inserted into ld-creator RF, with no false positives on 5
clean files.

#### Task 4.1: the readout response against radius (R3, R7, G4)

`scripts/vits_measure.py rf --playback-equaliser` (the IEC chain, no
readout compensation) on 10-frame excerpts of GGV1069 side 1 on five
captures at pictures 300 to 24700 (55.5–96.2 mm), and on GGV1069 side 2
(LD-V4400), Video Essentials and GGV1001 at four or five radii each. The
model RF is ld-creator at each radius with the IEC reference optics and
front end and the Domesday Duplicator profile (`build/readout_radius/`).
The multiburst of GGV1069's picture 18000 is another signal (its 1 MHz
packet is 26 IRE against 50), so its multiburst is left out
(`readout_radius.SAME_SIGNAL_DB`).

**Second-sideband test.** `vits_measure.py` now averages each sideband
coherently: referred to its carrier, with the modulation's phase removed
by the opposite first sideband (the k-th sideband carries e^{ikφ}). A
noise test recovers 2000 lines at noise 0.02 within 0.3 dB. On the
captures, the coherent **second lower** sideband is 13–18 dB below the
model's on the burst (0.94 MHz) and 3–19 dB below on the 3.58 MHz packet
(1.55 MHz), on every player and radius. Something below 2 MHz removes it:
a recorder's J2 compensation (accepted deviations), or the player. So the
second sidebands cannot separate deviation from curvature. The test used
instead is the first sidebands across the multiburst's five packets: more
deviation raises both sidebands of every packet alike (a constant a), a
readout curvature raises them as f² (d₂), and a tilt raises one and lowers
the other (d₁).

**Prediction** (model, IEC reference optics; `build/readout_radius/model_p*.md`):

| Picture | Radius | Burst | VIRS chroma | Multiburst 2 / 3.58 / 4.2 MHz re 1 MHz | Sync tip → blanking |
|---|---|---|---|---|---|
| 300 | 55.5 mm | 34.00 dB (50.1 IRE) | 35.07 dB | +0.53 / +2.52 / +3.59 dB | −1.31 dB |
| 6000 | 65.0 mm | 32.25 dB | 32.68 dB | −0.13 / +0.55 / +1.19 dB | −0.84 dB |
| 12000 | 75.0 mm | 31.44 dB | 31.62 dB | −0.40 / −0.35 / +0.07 dB | −0.57 dB |
| 18000 | 85.0 mm | 31.07 dB | 31.14 dB | −0.51 / −0.78 / −0.46 dB | −0.40 dB |
| 24700 | 96.2 mm | 30.86 dB (34.9 IRE) | 30.87 dB | −0.57 / −1.02 / −0.74 dB | −0.27 dB |

**Result: capture minus model** (dB; `scripts/readout_radius.py`,
`build/readout_radius/report.md`):

| Capture | Burst, 55.5 → 96.2 mm | VIRS chroma | 3.58 MHz re 1 MHz | 4.2 MHz re 1 MHz | Sync tip → blanking |
|---|---|---|---|---|---|
| LD-V4300D unit 1, 2019 / 2020 / 2025 | −0.31 → +1.13 (−0.21 → +1.14 on the others) | −0.43 → +1.47 | −0.36 → +1.54 | −0.29 → +1.93 | +0.24 → −0.05 |
| LD-V4400 (60.0 → 96.2 mm) | +0.07 → +1.17 | −0.23 → +1.26 | +0.21 → +1.27 | +0.27 → +1.36 | +0.28 → +0.07 |
| CLD-V2800 | −1.05 → +0.59 | −0.85 → +0.72 | −0.48 → +0.72 | −0.81 → +0.68 | +0.35 → +0.15 |

The three LD-V4300D captures agree within 0.15 dB at every picture.

**Deviation against curvature** (first sidebands, capture minus model, at
3.58 MHz; pictures 6000 to 24700, 65–96 mm; at 55.5 and 60 mm the fit
residual is 0.7–2.1 dB and the split is not used):

| Capture | a (deviation) | d₂f² (curvature) | d₁f (tilt) |
|---|---|---|---|
| LD-V4300D unit 1 (three captures) | +0.00 to +0.10 | +0.83 to +1.30 | +0.43 → −0.66 |
| LD-V4400 | +0.00 to +0.08 | +1.65 to +1.98 | +1.47 → +0.53 |
| CLD-V2800 | +0.08 to +0.17 | +1.05 to +1.25 | +1.49 → +0.84 |
| GGV1069 side 2, LD-V4400 (58–97 mm) | −0.07 to +0.06 | +1.54 to +1.90 | +2.07 → +0.54 |

GGV1069 is not recorded with more deviation than §9.2.4 gives: a is
0.0–0.17 dB. The extra chroma of R3 is a curvature of the response about
the carrier, of the readout or the player.

**Readout fits** per player, fitted on pictures 300, 6000, 12000, 18000 and
24700 (burst, the 2, 3.58 and 4.2 MHz multiburst, the envelope ratio) and
held out on 3000, 9000, 15000 and 21000 (VIRS chroma is neither fitted nor scored):

| Readout | LD-V4300D 2019 | 2020 | 2025 | LD-V4400 | CLD-V2800 |
|---|---|---|---|---|---|
| NA, constant width (best of 0.4–0.8 µm) | 0.409; 0.95 dB | 0.409; 0.97 | 0.406; 0.95 | 0.374; 0.82 | 0.425; 0.46 |
| NA, width 0.8 → 0.5 µm with radius (US 4,230,915) | 0.404; 0.94 | 0.404; 0.96 | 0.401; 0.95 | 0.374; 0.82 | 0.425; 0.46 |
| NA, stripes | 0.393; 0.89 | 0.393; 0.91 | 0.390; 0.89 | 0.363; 0.76 | 0.414; 0.41 |
| `S11.vlp830_equivalent_optics` (0.386, 0.4 µm), not fitted | 0.86 | 0.87 | 0.86 | 0.77 | 0.67 |
| **NA, stripes, and a player curvature** | **0.447, +1.50 dB; 0.28** | **0.449, +1.53; 0.28** | **0.440, +1.50; 0.28** | **0.430, +1.25; 0.23** | **0.437, +0.59; 0.23** |

Each cell is NA_eff (and the curvature) and the held-out rms. The player
curvature is a gain 10^(c·((f − 8.1 MHz)/3.58 MHz)²/20) about the
carrier, c dB at ±3.58 MHz from it. Held-out worst: 0.58 dB on every player
but the CLD-V2800 (0.45 dB).

- **A width against radius does not help.** The US 4,230,915 profile fits
  within 0.01 dB of a constant width. Pit width is not what makes R3.
- **NA alone meets 0.5 dB on the CLD-V2800 only** (0.41 dB held out), and
  fails on the LD-V4300D (0.89 dB) and LD-V4400 (0.76 dB).
- **NA with a player curvature meets 0.5 dB on every player**, held out on
  other radii: 0.23–0.28 dB rms.
- **Held out on another disc side.** The LD-V4400's side 1 values (0.430,
  +1.25 dB), applied unchanged to GGV1069 side 2 on the same player at
  58.3–96.7 mm, leave 0.22 dB rms (0.64 dB worst). Fitted on side 2 itself
  they would be 0.449, +1.38 dB.
- **They are the player's, not a disc's.** Applied to Video Essentials and
  GGV1001 (players unknown), the LD-V4400 values leave 1.55 and 2.19 dB.
  Video Essentials' own fit is NA 0.500 (the fit's bound) with −0.06 dB,
  0.27 dB rms; GGV1001's is 0.434 with −1.49 dB, 0.71 dB rms, 1.36 dB worst:
  no readout of this form explains GGV1001.
- **`S11.vlp830_equivalent_optics`, held out** (R7): 0.67–0.87 dB rms,
  1.39–1.81 dB worst. A VLP830 reading BBC's disc does not describe these
  players; it is no better than an NA fitted to them.

All fitted NA_eff (0.43–0.45) lie outside §11.1.2's 0.40 ± 0.01. NA_eff is
an effective aperture of the whole readout (spot, aberrations, detector),
and the curvature could be the readout's or the player's RF path (G3: the
cosine equaliser of real players is not modelled); these captures do not
separate the two. The fits are recorded as calibrated per-player readout
profiles ([parameter register](disc-model/parameter-register.md),
`S11.player_readout_fit`). The model does not implement the curvature.

#### Task 4.2: the video replica (R4, P8, G5)

`scripts/baseband_replica.py` (report: `build/phase4_reports/replica.md`).
x is the RF's instantaneous frequency in 4–18.5 MHz (the pre-emphasised
video), y the RF below 2 MHz in units of the carrier amplitude. The replica
gain G is the H1 transfer x → y, in dB re carrier per MHz of deviation,
with its 95 % interval, phase and coherence. The low band (400–500 kHz)
and the line-rate structure are Task 8.3's measures.

**Prediction** (model at GGV1069's radii, 12 frames, no noise): with
0.5 µm phase pits G is −16.8 / −17.2 / −17.7 dB in 0.1–0.5 / 0.5–1 /
1–1.5 MHz at 55.5 mm, phase −177°, γ² 0.86–0.97, falling about 2.3 dB per
10 mm. 0.4, 0.6 and 0.8 µm pits move it by −2.8, +2.5 and +7.1 dB. The
stripe readout carries none (−65 dB, γ² 0.002).

**Result** (20-frame excerpts, nine radii on the five GGV1069 captures and
three on each other disc, EFM-free discs only):

- **GGV1069 carries the replica, weaker than the model.** G is −26 to
  −33 dB/MHz at 55–96 mm on every player, flat over 0.1–1.5 MHz, with the
  model's sign (−167° to −175°). That is 5.6–15.4 dB below the 0.5 µm model
  and 2.8–12.6 dB below 0.4 µm, the narrowest source width. It falls 0.4–1.2
  dB per 10 mm, against the model's 2.3 dB.
- **It is coherent but small against the noise** (γ² 0.10–0.63). The low
  band's level, which matched the 0.5 µm replica in Task 8.3, is mostly the
  disc's incoherent noise: a weaker replica plus noise. The line-rate
  structure (+1.5 to +8.4 dB) follows γ².
- **Other discs** read −16 to −48 dB/MHz. Super Don Quix-ote, National
  Gallery of Art, Airbus and Dragon's Lair DS1 are also below the 0.4 µm
  model.
  Computer Graphics Special has the opposite sign (+1° to +6°). Dragon's
  Lair 1983 on the LD-V1000 matches 0.53 µm in level and slope, at +54°.
- **The players' low-frequency response** (from the noise floor's shape) is
  flat within ±1.5 dB from 20 kHz to 1.5 MHz, except the LD-V1000's. No
  high-pass removes the replica.

So U8 is settled the second of its three ways: real discs carry the replica,
weaker than the scalar phase-pit model at the source widths. The RCWA bound
(real-disc Task 2.5) puts the rigorous mean's slope 8–96 % above the scalar
one, the other way, so the vector departure does not explain it. It is
evidence against the phase-pit model with these pit shapes (45° walls,
λ/4n depth, depth transfer 1), not a width to fit. The end-to-end
projects' 0.6 µm phase pits carry a replica about 11 dB stronger than
GGV1069's.

#### Task 4.3: crosstalk and noise (G7, G8, R5)

`scripts/crosstalk_noise.py` (report: `build/phase4_reports/crosstalk_noise.md`).

**Prediction.** Each neighbour at one pitch reads −44 to −65 dB of the
carrier at 8.1 MHz, by pit width (0.5–0.8 µm) and radius; on CLV −45 to
−58 dB, nearly constant with radius. The noise is additive and independent
of the pits, at 58–63 dB CNR in 30 kHz (`S9.noise_cnr`), so on an
unmodulated carrier its phase part equals its amplitude part.

**Noise** (real-disc Task 3.4): the residual of VITS lines averaged
coherently over 100 frames, and the blank lines 11–15:

| Capture | Radius | CNR, additive part (30 kHz) | Phase part over amplitude part, blank lines |
|---|---|---|---|
| GGV1069, LD-V4300D 2019 | 55.5 / 74.5 / 96.2 mm | 62.7 / 67.1 / 69.2 dB | +1.2 to +2.8 dB |
| GGV1069, four players | 75 mm | 64.8–67.0 dB | +1.2 to +2.8 dB |
| Bambi (CLV) | 96 mm | 60.9 dB | none |
| Model, noiseless (the method's floor) | — | 85 dB | −0.1 ± 0.5 dB |

- The level is at or above the top of `S9.noise_cnr`'s range and rises
  6.5 dB from 55.5 to 96.2 mm on GGV1069.
- **The additive assumption is not confirmed on GGV1069.** Every capture
  carries a phase-only noise of 0.3–0.9 times the additive density on an
  unmodulated carrier, and 0.9–1.8 times on the VITS lines. Whether it is
  pit-edge jitter (signal-dependent) or player or recorder phase noise is
  not separated. The user accepted it as a deviation (outliers plan,
  accepted deviations).
- The detector noise (`S12.noise_cnr`) was not separated.

**Crosstalk on CLV** (Bambi and Cinderella, both sides; the residual of
blank lines regressed on the signal read one revolution earlier and later,
lag searched within ±0.5 % of a revolution, lags within ±8 lines of a
whole number of fields masked because the vertical intervals correlate
whatever the crosstalk): no neighbour is detected on 8 measurable excerpts
at 88–128 mm. The bounds per neighbour are −46.2 dB (Cinderella side 1,
100 mm), −45.3 dB (Cinderella side 2, 111 mm), and −26 to −35 dB on the
noisier Bambi excerpts. At 58 mm a CLV revolution is two fields, so every
lag lands on a vertical interval and nothing can be measured.

**Crosstalk on CAV still runs** (`crosstalk_noise.py scan`: National
Gallery of Art side 1, 23 still positions; side 2, 51; Voyager Gallery
side 2, 55). Three clean still boundaries on National Gallery side 2 at
65–67 mm were measured, with run-mates two frames apart (NTSC chroma
inverts each frame) and the run-mate factor fitted per 2 µs. ε at the
boundaries is −14 to −18 dB, equal to the interior's null, against −44 to
−65 dB predicted: the time-base wander between two reads of a track sets a
floor about 30 dB too high. This method cannot measure crosstalk.

- The model's crosstalk is not refuted: it lies at or below the tightest
  bound. 0.5 µm pits (−44.6 to −46.6 dB on CLV) are at the bound's edge.
- Bouwhuis's −29 dB (R5) is excluded for these discs.

#### Task 4.4: the time base, and the decoder-side items (G9, P11)

`scripts/timebase_spectrum.py` on the line-lock timing series of 25
excerpts (two radii each, 10 CAV captures on eight players, and Bambi CLV
at three); report `build/phase4_reports/timebase.md`.

**Prediction.** The S10 parameters in use (e = 0, no time-base error) explain
no player's spectrum. Every capture lies inside the §4.19.1 weighted limit,
and so inside the round trip's tested range.

**Result:**

| Player (disc) | Once-around, inner / outer (µs p-p) | e, inner / outer (µm) | 2nd harmonic (µs p-p) | 0.5–30 Hz wander (ns rms) | Over §4.19.1 |
|---|---|---|---|---|---|
| LD-V4300D unit 1 (GGV1069 2019, 2020, 2025) | 12.4 / 6.8, 10.6 / 7.0, 7.3 / 4.3 | 64.6 / 61.1, 60.1 / 63.1, 38.1 / 39.2 | 0.23–0.62 | 30–114 | 2019, 2020 at the inner radius |
| LD-V4400 (GGV1069) | 8.4 / 4.4 | 47.6 / 39.7 | 0.44–0.72 | 49–63 | no |
| CLD-V2800 (GGV1069) | 15.3 / 9.7 | 79.7 / 87.7 | 0.55–0.62 | 26–57 | both (15.51 against 10.0 µs) |
| LD-V4300D Banana1 (Super Don Quix-ote, Pyramid Patrol) | 8.8 / 3.6, 6.9 / 4.6 | 37–55 | 0.20–0.39 | 178–709 | no |
| CLD-V2600 (Super Don Quix-ote) | 12.2 / 6.6 | 66.3 / 75.1 | 0.21–0.50 | 136–333 | both |
| SolidSnake (Pyramid Patrol) | 3.1 / 1.3 | 16.9 / 16.0 | 0.07–0.12 | 157–172 | no |
| LD-V8000 (Time Traveler disc B) | 12.8 / 5.3 | 69.6 / 70.6 | 0.14–0.16 | 281–456 | both |
| LD-V1000 (Dragon's Lair 1983 copy 1) | 0.00 / 0.00 | 0 | 0 | 0.4 | no |
| LD-V4300D unit 1 (Bambi CLV, 58 / 96 / 124 mm) | 3.96 / 5.43 / 6.74 | 21.6 → 35.8 if read as e | 0.39–0.70 | 24–217 | no |

- **The first prediction is confirmed on every player but the LD-V1000.**
  Its RF has no rotation term (≤ 0.002 µs) and 5–7 ns rms of residual: the
  time base is corrected before the capture, in the player or the file's
  processing.
- **The eccentricity belongs to the clamping.** GGV1069 on one LD-V4300D
  reads 69.5, 55.1 and 36.6 µm (eccentric part, fitted across the two
  radii) in 2019, 2020 and 2025. Over 10 CAV captures the eccentric part is
  17.6–69.5 µm, median 56.6 µm.
- **Harmonics 3–10** are ≤ 0.52 µs. Above 1 kHz the residual is 0.6–7 ns
  rms, against the method's floor of 0.06 ns on noiseless RF; at 96 mm
  every GGV1069 capture carries 17–20 ns rms in 0.3–1 kHz, the disc's.
- **The period offset** is −6.8 to +6.1 ppm (spindle and capture clock
  together), the drift ≤ 2.3 ppm/s.
- **On CLV the once-around error rises with radius** (Bambi, 3.96 → 6.74 µs
  p-p from 58 to 124 mm). A fixed eccentricity on CLV gives 2e/v at every
  radius, so no single e explains it. One disc on one player.
- **The second prediction is refuted.** 8 of 25 excerpts exceed the weighted
  §4.19.1 limit, the worst by 1.55× (CLD-V2800, 15.51 µs against 10.0 µs at
  55.5 mm). The round trip's sweep (["Disc impairments (plan Task
  8.5)"](#disc-impairments-plan-task-85)) went to 51.7 µm (9.98 µs) at
  55 mm; the worst eccentric part measured is 88 µm. The outliers plan's
  Task 6.3 adds 90 µm at 55 and 145 mm (["Rerun (outliers plan Task
  6.3)"](#rerun-outliers-plan-task-63)).

**U1–U4.** Four catalogued test-signal discs carry NTC-7 composite and
combination signals and VIRS: GGV1001, Video Essentials, vidtuningfork2
(CLV) and GGV1069 side 2. Through the IEC chain each reads a different,
radius-dependent value (12.5T chroma − luma −18 to −51 ns, differential
phase 7–16°, VIRS chroma 34–50 IRE p-p), dominated by the readout. None
documents its recorded values, so none attributes U1–U4
([findings](ld-decode-findings.md#unattributed-discrepancies)).

### Recorder aperture corrector (outliers plan Task 5.3)

U5 (P4) asks whether a real recorder leaves the cutting spot's response in
the cut. US 4,616,356 (Optical Disc Corporation) gives an aperture corrector's
form. It is a linear-phase cosine equaliser on the laser drive whose gain is
the inverse of the recording lens's MTF, with a delay line of about 33 ns
for NTSC. The S8 note ("Aperture corrector") gives the model:

```
P_eq(x) = max(0, P(x) − k·(P(x − d) + P(x + d) − 1)),   d = τ·v,   k = 4π·σ²·f_c²/v²
```

with τ = 33 ns and f_c = 1/(4τ) = 7.58 MHz. Here k is the inverse Gaussian
MTF's log-slope at f_c. For the 0.6 µm spot it is 0.44 at 55 mm and 0.063
at 145 mm.

**Prediction** (written before the A/B run). `scripts/chroma_prediction.py`
applies the corrected pattern before the Gaussian exposure. The
`--capture-filter` version is the one Task 2.4 compared. Each row is against
the ideal disc at the same radius; the rows without the corrector are
Task 2.4's.

| Case | C1 % | B1 % | C1b % | F3g % | F3d ns |
|---|---|---|---|---|---|
| Exposure 0.6 µm, θ ½, no corrector | +12.39 | +7.66 | +4.40 | +10.88 | −1.8 |
| Corrector, 0.6 µm, θ ½ | −7.39 | −12.91 | +6.34 | −8.57 | −5.0 |
| Corrector, θ 0.45 | −5.31 | −10.73 | +6.07 | −6.91 | −5.8 |
| Corrector, θ 0.55 | −8.77 | −14.97 | +7.29 | −9.71 | −5.1 |
| Corrector, θ 0.4, CAV 145 mm | −0.20 | +1.05 | −1.24 | −0.30 | +0.0 |
| Corrector, spot 0.3 µm | −1.29 | −0.65 | −0.64 | −1.07 | +0.2 |

So the corrector does not remove U5. At 55 mm it reverses the burst and
chroma level changes (B1 +7.7 → −12.9 %, C1 +12.4 → −7.4 %), and it leaves
the burst-referred chroma, which ld-decode reads, at +6.3 % against
+4.4 %. In amplitude the cosine nearly inverts the spot: between the
3.58 MHz chroma's sidebands (4.5 and 11.7 MHz) the inverse Gaussian MTF
rises 4.0×, and the cosine (k = 0.44) 3.4×. The cut, however, is where the
exposure crosses the threshold, not the exposure's amplitude. The taps at
±d move each crossing by the lengths of the neighbouring runs, and a
linear inverse does not undo that. With the 0.3 µm spot, which alone leaves the cut
unchanged (C1 +0.01 %), the corrector adds −1.3 %. θ 0.4 and 0.6 are
outside the corrector's range at 55 mm: a long run reads k or 1 − k
(S8 note).

**Measured** (`round_trip.py` with the `cav_inner_corrector` variant and
the four `sweep_corrector_*` sweeps). The reference demodulator runs with
`--playback-equaliser`. Each A/B change is a difference in decoded/truth −
1, so it is converted to a ratio against the ideal disc at the same radius,
the prediction's form. The θ ½ variant is run against `cav_inner_exposure`
and chained through that variant's own A/B.

| Case | Decoder | C1 % | B1 % | C1b % | F3g % | F3d ns |
|---|---|---|---|---|---|---|
| Exposure 0.6 µm, θ ½, no corrector | reference | +12.41 | +7.53 | +4.54 | +10.75 | −0.5 |
| | ld-decode | +4.34 | −0.12 | +4.47 | +3.91 | −1.7 |
| Corrector, 0.6 µm, θ ½ | reference | −7.89 | −11.18 | +3.77 | −8.94 | −2.0 |
| | ld-decode | +4.25 | −2.87 | +7.47 | +2.56 | −2.7 |
| Corrector, θ 0.45 | reference | −6.77 | −9.40 | +2.96 | −6.66 | −0.9 |
| | ld-decode | −36.65 | −38.80 | +3.64 | −36.55 | −2.4 |
| Corrector, θ 0.55 | reference | −8.94 | −12.71 | +4.42 | −10.11 | −0.7 |
| | ld-decode | +2.64 | −1.91 | +4.74 | +1.70 | −2.0 |
| Corrector, θ 0.4, CAV 145 mm | reference | −0.24 | −0.08 | −0.15 | −0.20 | +0.2 |
| | ld-decode | −0.14 | +0.01 | −0.14 | −0.09 | +0.3 |
| Corrector, spot 0.3 µm | reference | −1.26 | −0.74 | −0.52 | −0.92 | +0.5 |
| | ld-decode | −0.68 | −0.00 | −0.68 | −0.57 | +0.6 |

The reference demodulator confirms the prediction's signs and sizes. C1 is
within 0.5 % at θ ½ and 0.55 and 1.5 % at 0.45, and F3g within 0.4 %
except at 0.45 (0.25 % better). B1 is 1.7–2.3 % less negative than
predicted at 55 mm, so C1b is 1.1–3.1 % lower (+3.0 to +4.4 % against
+6.1 to +7.3 %). F3d's means of −0.7 to −2.0 ns sit within the metric's
frame scatter, against a predicted −5 ns. At 145 mm and with the 0.3 µm
spot every figure is within 0.5 %. So the RF carries what the derivation
says. With the corrector the burst-referred chroma at 55 mm stays
+3 to +4 %, as it is without it (+4.5 %): the corrector does not remove
U5.

ld-decode reads the burst-referred chroma, not the RF's levels. Its C1b
(+3.6 to +7.5 %) stays near the RF's. At θ ½ and 0.55 it holds B1 within
3 %, as its servo of the inverse-MTF strength on the burst level does
(findings U7), so it reads C1 at +2.6 to +4.3 %, where the RF carries
−8 to −9 %. At θ 0.45 it reads B1 at −39 % and C1 at −37 %, where the RF
carries −9 and −7 %. The servo did not hold the burst there, and why is
not established (findings U5). The corrector cut also scatters single
frames more (C1b largest change +12.7 % against +10.1 % without it,
reference demodulator).

### Rerun (outliers plan Task 6.3)

**Tools.** ld-creator `ef0a0cd` with the working tree (the run-out before a
stop in `efm_compare.py`, the two 90 µm sweep points); videosynth
`2241123`; ld-decode `8.0.0pre1+git.d6055b3`; decode-orc flake pin
`2004e5c41b2d64a78254b02a5c0bd934c7133ea0`. Regenerated by
`scripts/round_trip.py` in five groups: `--baselines carrier cav_inner
cav_outer clv --variants`; `--baselines --sweep` (61 points, in two
groups);
`--baselines --audio`; `--baselines --audio-impairments
--audio-tolerance`.

**RF.** 128 discs. Each of the 126 already recorded reproduces its RF
SHA-256: the baselines of "Baseline results", every variant and sweep
point above, the audio and EFM baselines, CX, and the audio and EFM
impairment and tolerance sets. Phases 1–5 of the outliers plan changed no
RF that a recorded run depends on. The two new discs are the 90 µm points
below.

**Verdicts.** No recorded verdict changes. A measurement-by-measurement
comparison against the earlier `results.json` of each disc finds only rows
added since those runs: B1 and C1b (reported, outliers plan Task 2.4) and
the reference demodulator's A/B on the tolerance edges (reported, below).
EF2 now counts the run-out before a stop apart, as "With the run-out
before a stop" above gives: 6, 7, 6 and 7 blocks on the EFM data discs and
none on the audio discs; every EF2 verdict was and stays confirmed.

**Eccentricity beyond §4.19.1 (R10).** The captures' eccentric parts reach
88 µm, past the sweep's 51.7 µm (["Task 4.4"](#task-44-the-time-base-and-the-decoder-side-items-g9-p11)).
Two points at 90 µm, 1.74× and 1.65× the §4.19.1 limit's eccentricity at
55 and 145 mm (17.4 µs p-p at 55 mm), with `allow_out_of_tolerance`. No
prediction was written before these two runs beyond the 51.7 µm one
(["Disc impairments"](#disc-impairments-plan-task-85): ld-decode's
time-base correction removes it, and only C3p's single frames move).

| Run | A/B verdict | Refuted (mean / largest) | Largest level change (IRE) | C1 % | F3g % | F3d ns |
|---|---|---|---|---|---|---|
| 90 µm, CAV 55 mm | refuted | C3p +0.00 / +1.02 | 0.12 | +0.03 | −0.24 | +0.4 |
| 90 µm, CAV 145 mm | confirmed | — | 0.09 | −0.01 | +0.01 | +0.2 |

Every VBI code is unchanged and 97 frames pair at both radii. The 55 mm
refutation is one frame's C3p, U4's scatter, as at 25 and 40 µm. ld-decode
decodes the largest measured eccentricity as it does the limit's. R10 is
closed; what remains of the worst excerpt (15.51 µs weighted) is its
harmonics and wander, which the [HLD open-points plan](hld-open-points-plan.md)
models in Phase 4 (G9).

**The reference demodulator on the tolerance edges.** Not recorded in the
earlier run of "Tolerance sweep"; reported, not judged. Reading with the
nominal values, it shows what that section predicts for such a decoder,
mean change against `cav_inner`:

| Edge | Predicted | Reference demodulator |
|---|---|---|
| §9.2.2 blanking 8.05 / 8.15 MHz | every level −4.1 / +4.1 IRE | L4 −4.12 / +4.12 IRE |
| §9.2.3 deviation 1.665 / 1.735 MHz | white −2.1 / +2.1 IRE | L4 −2.06 / +2.06 IRE |
| §9.1.7 group delay, early / late | ±15 ns | F3d +18.0 / −15.8 ns |
| §9.2.4 t₁ 312 / 328 ns | C1 −2.5 / +2.5 % | C1 −1.77 / +2.25 % |
| §9.2.4 t₂ 118 / 122 ns | C1 ±1.5 % | C1 +1.33 / −0.98 % |

One result is not predicted: at the 8.15 MHz blanking edge the reference
demodulator's C1 falls by 26.3 % (−50 % against the truth in the first
frame, drifting to −42 % by frame 60, where the baseline holds −15 to
−20 %). Neither ld-decode (+0.46 %) nor the 8.05 MHz edge (+0.87 %) shows
it, and the output does not clip there. ld-decode reads the same RF
without it, so it arises in the reference demodulator. The VIRS chroma's
upper sideband crosses the floor of the reference's inverse readout
(a transfer of 0.005, 12.55 MHz at 55 mm) between 8.11 and 8.15 MHz. The
reference as it now is divides by S13's filter as well, with a floor of
0.02, and reads the 8.15 MHz edge within 0.05 % of 8.10 MHz
([HLD open-points plan](hld-open-points-plan.md) Tasks 5.1 and 5.2).

### Baselines at videosynth `a7c0467`

**Tools.** ld-creator `1586d23` with the working tree (the binary is
`c9833d7`'s); videosynth `a7c0467` (flake pin
`a7c04671c766a1a812f470077b6c25d0ce0c6fee`), which has the fix for
[videosynth#39](https://github.com/decode-orc/videosynth/issues/39); ld-decode `8.0.0pre1+git.d6055b3`. Regenerated by
`scripts/round_trip.py` (`build/round_trip/results.md`). The other sections
of these results were run at earlier videosynth revisions.

**The truth.** videosynth's fix evaluates the sin² and modulated pulses on
the continuous time axis without its 200 ns rise-time gate, which had
narrowed them, so the 2T and 12.5T pulses change and nothing else does. The truth's SHA-256 is
`4f72c788def7d40b79ecb8d7b57ba66a2f59057b28e3170fb513d0ce28f63a86`, and the
RF's:

| Baseline | RF SHA-256 |
|----------|------------|
| Carrier diagnostic | `b6df7a0374295fe49b1e66c355ace19e21298c5a753e2dfd4f68d0ad80d1aadb` |
| Ideal disc, CAV, 55 mm | `afab9060d3e04f8603e12a1459a447be5eca3757ec3c7622ef1fe387f8fa6c74` |
| Ideal disc, CAV, 144.83–145 mm | `7e459d3f701c7bb50a1ac6e84b12aaf244ed136e6718ae7633d729697273e6e2` |
| Ideal disc, CLV, 10.1 m/s from 55 mm | `35ba892210b4196cfcf5cd4aa8260cd06e5ddc449ecaa70af37b296d3f9ae948` |

The comparator check passes as before, and ld-decode writes 97 of the 100
frames on every baseline, all paired.

**Verdicts.** No verdict of "Baseline results" changes, for ld-decode or
the reference decoder. B1 and C1b are rows added since (reported, outliers
plan Task 2.4). F2a is judged again (±2 %, F2), rescored from the same
decodes with `--reuse`: confirmed on the three disc baselines, refuted on
the carrier diagnostic (+1.96 %, 12 of 49 frames outside; Triage, U3). The
reference decoder confirms it on the carrier diagnostic and refutes it on
the disc baselines, which it reads through the DdD capture.

**The 2T pulse.** F2a and F2d move on every decode:

| Decode | F2a (%) | F2d (ns) |
|--------|---------|----------|
| ld-decode: carrier, CAV 55 mm, CAV 145 mm, CLV | +1.96, +0.28, −0.58, −0.25 (+5.37, +5.55, +2.86, +4.81) | −4.19, −4.53, −1.58, −2.54 (−10.01, −16.18, −9.41, −14.91) |
| Reference decoder: carrier, CAV 55 mm, CAV 145 mm (DdD), CLV | +0.06, −7.66, −4.53, −8.93 (+4.70, −8.16, −3.01, −10.60) | −1.34, +18.73, +4.97, +24.78 (−12.18, +15.17, −2.34, +23.07) |

In brackets, "Baseline results". On the carrier diagnostic the reference
decoder now reads the 2T amplitude within 0.06 %, against +4.7 % before:
the gated pulse, not the decoder's band, caused most of that.

**Every other row** moves by no more than 0.33 % in chroma level, 0.23° in
chroma phase and 0.65 ns in F3d.

**Not rerun.** Every other run above.

### The fitted reference demodulator (HLD open-points plan Task 5.7)

**What is new.** The reference demodulator fits the FM's phase and
amplitude to the RF band instead of reading the band's instantaneous
frequency (scripts README). The fit predicts the FM image and, from a
disc, the pit train's 3rd and 5th harmonics, which bias the instantaneous
frequency at high chroma levels. It also restores the chroma's upper
sideband where the readout cuts it, from the rest of the FM signal.

**Tools.** ld-creator `cb3cfed` with the working tree. Every RF and truth
is the one on disk from the run that reports it above (the baselines
are those of "Baselines at videosynth `a7c0467`"); only the reference
decode is new. ld-decode's decodes are not rerun. 48 NTSC runs are
decoded again: the baselines, the Phase 8 impairments and their sweeps,
the Phase 9 noise runs and their sweeps, the Phase 10 runs and the player
profiles' baselines.

**Synthetic check** (`tests/unit/test_reference_demod.cpp`): the chroma gain of a 100 %
chroma bar does not depend on the carrier's phase (within ±0.05 % over
3.2 µs windows at eight phases), from the carrier and from a pit train
read through a known transfer.

**Baselines.** On the carrier diagnostic no row moves by 0.1 or more. At
145 mm (DdD) the chroma rows move by at most 0.8: C1 −15.06 → −14.95 %,
C3a −15.23 → −15.07 %, F3g −15.69 → −14.90 %, F3d −16.40 → −15.96 ns.
At 55 mm and on CLV the readout cuts the chroma's upper sideband (the
reference zeroes the band where the nominal H is below 0.005: 13.1 MHz at
55 mm, 12.8 MHz at 10.1 m/s), and the fit restores it:

| # | CAV 55 mm, before | CAV 55 mm, fitted | CLV, before | CLV, fitted |
|---|---|---|---|---|
| C1 (%) | −16.14 | −14.55 | −54.55 | −9.93 |
| C2 (°) | −2.99 | −2.78 | +3.50 | +3.29 |
| C3a (%) | −24.44 | −13.90 | −34.49 | −13.05 |
| C3p (°) | −0.42 | −0.62 | +0.65 | +1.14 |
| F1 3.58 (dB) | −1.59 | −1.46 | −4.83 | −1.06 |
| F1 4.2 (dB) | −6.63 | −0.71 | −6.73 | −0.69 |
| F2a (%) | −7.66 | −4.04 | −8.92 | −3.90 |
| F3g (%) | −19.15 | −14.27 | −37.02 | −11.03 |
| F3d (ns) | −20.52 | −22.93 | −41.76 | −62.06 |

No verdict changes on any baseline. The full-readout chain of "Disc
impairments through the full readout" (`chroma_prediction.py
--capture-filter`), which now decodes with the same fit, gives the
ideal disc against the truth C1 −14.11, −15.00 and −10.00 % and F3d −26.4,
−18.9 and −64.3 ns at 55 mm, 145 mm and on CLV, against the reference's
−14.55, −14.95 and −9.93 % and −22.9, −16.0 and −62.1 ns. The chroma
offset left is the DdD capture filter's on the upper sideband, as at
145 mm.

**Impairments through the full readout.** Each run's change from the
reference's decode of its baseline (A/B), both sides as ratios: C1 and C1b
as (case / ideal) − 1, F3d as the difference. The prediction is
`chroma_prediction.py --capture-filter` with the fitted decode.

| Run | Prediction C1 % | Reference C1 % | Prediction C1b % | Reference C1b % | Prediction F3d ns | Reference F3d ns |
|---|---|---|---|---|---|---|
| Exposure 0.6 µm, θ ½ | +12.41 | +12.44 | +4.27 | +4.51 | −2.5 | −0.7 |
| θ 0.4 | +15.07 | +13.59 | +6.52 | +4.81 | +3.5 | −3.1 |
| θ 0.45 | +12.84 | +12.47 | +4.79 | +4.47 | +0.8 | +0.8 |
| θ 0.55 | +13.39 | +12.88 | +4.58 | +4.75 | −6.8 | −2.0 |
| θ 0.6 | +16.25 | +13.64 | +5.76 | +5.28 | −12.9 | +0.6 |
| θ 0.4, CAV 145 mm | −0.05 | −0.07 | −1.19 | −0.04 | +0.3 | +0.1 |
| Spot 0.3 µm | +0.01 | +0.02 | +0.01 | +0.02 | −0.0 | +0.2 |
| Spot 0.8 µm | +58.51 | +58.19 | +11.53 | +11.74 | −8.1 | −4.0 |
| Pit 0.8 µm, 45° | −12.32 | −16.71 | −3.86 | −7.57 | −6.2 | −2.6 |
| Pit 0.6 µm | −11.90 | −16.40 | −3.26 | −6.95 | −6.5 | −0.4 |
| Pit 0.7 µm | −12.20 | −16.18 | −3.62 | −6.62 | −6.3 | −0.4 |
| Pit 1.0 µm | −13.08 | −16.41 | −4.88 | −7.61 | −5.6 | −0.7 |
| Focus ±1.3 µm | +1.11 | +1.64 | −1.13 | −0.59 | +0.6 | +1.6 |
| Focus 0.65 µm | +0.27 | +0.65 | −0.28 | +0.25 | +0.2 | +1.4 |
| Focus 2.49 µm, 145 mm | +0.79 | +0.78 | +0.20 | +0.19 | −0.8 | −0.8 |
| Focus 1.3 µm, CLV | −1.14 | −1.14 | −3.35 | −3.27 | −0.2 | +0.1 |
| Radial tilt 10 mrad | −0.24 | +0.25 | −0.71 | −0.44 | +0.4 | +0.1 |
| Tangential tilt 10 mrad | −4.43 | −3.77 | −7.70 | −5.33 | +16.6 | +12.3 |
| Tilt 7.07 + 7.07 mrad | −1.37 | −0.65 | −4.85 | −3.11 | +11.7 | +7.0 |

- **C1 is within 0.5 %** for the exposure at θ ½ and 0.45, both cutting
  spots, θ 0.4 at 145 mm, focus 0.65 µm, focus at 145 mm and on CLV, and
  radial tilt.
  The Task 2.4 table sets the reference's difference of means against the
  prediction's ratio; the two differ by the baseline's offset (about
  1/0.85), which accounts for most of the exposure cases' "C1 too large"
  there.
- **Not within 0.5 %:** the pits, by 3.3–4.5 % in C1 and 2.7–3.7 % in C1b
  (the reference reads the larger fall); the exposure at θ 0.4, 0.55 and
  0.6 (0.5–2.6 %); focus 1.3 µm at 55 mm (0.53 %); the tilts (0.66 and
  0.72 % in C1, 2.4 and 1.7 % in C1b).
- **Tilt's chroma–luma delay depends on the decoder.** With the fit, the
  reference reads +12.3 ns (10 mrad tangential) and +7.0 ns (7.07 + 7.07
  mrad), where it read +2.3 and +0.1 ns from the instantaneous frequency;
  the prediction moves the same way (+16.6 and +11.7 ns, from +2.0 and
  +1.7 ns). So the delay tilt puts on the decoded video is not a property
  of the RF alone: the two decoders weigh the chroma's sidebands, which
  tilt passes differently, in different ways. ld-decode reads +29.2 and
  +20.9 ns (U6). HLD open-points plan Task 5.2 (P6) takes this up.

**Other runs.** Every run at 55 mm and on CLV moves as its baseline does
(the Phase 9 noise runs and sweeps, the Phase 10 runs, the profiles'
baselines). One verdict changes: on `sweep_surface_noise_clv`, L1 and L2
are refuted (the worst frames 1.13 and 1.06 IRE, 3 and 7 frames outside
±1 IRE, against 0.94 and 0.90 IRE before), with no line diverging: the
spread of the surface noise through the inverse readout at 10.1 m/s.
HLD open-points plan Task 5.8 attributes both to the reference. L2's
offset is the clamp of the decoded CVBS at code 4, 2.1 IRE below the
sync tip: under this noise 16–23 % of the sync-tip samples are clamped,
and the mean rises by +0.16 to +0.35 IRE, as Gaussian noise cut there
predicts. ld-decode's output is clamped at the same level. L1's worst
line is about 4σ of the noise at the §12.2.2 limit CNR, near 1 IRE for
every decoder (ld-decode 1.18 IRE); the fit adds 11–16 % to σ, below
0.5 MHz of video.

### The capture filter's inverse (HLD open-points plan Task 5.2)

**What is new.** For an RF captured through the Domesday Duplicator
(`rf_capture.profile: domesday_duplicator`) the reference's inverse
readout divides by the DdD's anti-alias filter and amplifier as well as
by the readout's H, over the fit band (to 14 MHz; held at its value there
above). The floor on H is 0.02, not 0.005. The capture filter weighted
the chroma's upper sideband about 20 % below its lower, and was the
"ideal-disc offset" of the sections above (HLD open-points plan
Task 5.2).

**Tools.** ld-creator `80c37d2` with the working tree. Every RF and
truth is the one on disk from the run that reports it above; only the
reference decode is new. ld-decode's decodes are not rerun. 44 NTSC runs
are decoded again: those of "The fitted reference demodulator" but the
three carrier diagnostics, which have no capture filter and no readout
inverse.

**Baselines** (the reference's mean, fitted → with the capture filter's
inverse; "c" confirmed, "r" refuted; rows that move by 0.1 or more, or
change verdict):

| # | CAV 55 mm | CAV 145 mm | CLV |
|---|---|---|---|
| C1 (%) | −14.55 → −0.08, r → **c** | −14.95 → +0.12, r → **c** | −9.93 → +0.12, r → **c** |
| C2 (°) | −2.78 → −0.02 (r) | −3.08 → +0.03, r → **c** | +3.29 → +0.01, r → **c** |
| B1 (%) | −14.98 → −0.06 | −14.95 → +0.12 | −15.22 → +0.08 |
| C1b (%) | +0.53 → −0.01 | — | +6.27 → +0.04 |
| C3a (%) | −13.90 → −0.09, r → **c** | −15.07 → +0.11, r → **c** | −13.05 → +0.11, r → **c** |
| C3p (°) | −0.62 → −0.06 (r) | −1.96 → +0.05, r → **c** | +1.14 → +0.03 (r) |
| F1 1 (dB) | −0.27 → +0.01 (c) | −0.27 → +0.01 (c) | −0.27 → +0.01 (c) |
| F1 2 (dB) | −0.89 → +0.01, r → **c** | −0.90 → +0.00, r → **c** | −0.90 → +0.01, r → **c** |
| F1 3 (dB) | −1.43 → −0.02, r → **c** | −1.42 → +0.00, r → **c** | −1.39 → −0.03, r → **c** |
| F1 3.58 (dB) | −1.46 → +0.02, r → **c** | −1.47 → +0.03, r → **c** | −1.06 → +0.03, r → **c** |
| F1 4.2 (dB) | −0.71 → +0.06 | −1.18 → +0.06 | −0.69 → +0.06 |
| F2a (%) | −4.04 → +0.00, r → **c** | −4.32 → −0.05, r → **c** | −3.90 → −0.04, r → **c** |
| F2d (ns) | +3.14 → −1.13 | +4.17 → −0.90 | +2.49 → −1.01 |
| F3g (%) | −14.27 → −0.11, r → **c** | −14.90 → +0.03, r → **c** | −11.03 → −0.04, r → **c** |
| F3d (ns) | −22.93 → +2.75, r → **c** | −15.96 → +2.89, r → **c** | −62.06 → +2.73, r → **c** |
| T1 (ns) | +58.58 → +0.53 | +59.38 → +0.57 | +58.48 → +0.59 |
| T2 (ns) | +0.73 → −1.66 | +1.77 → −1.62 | +0.60 → −1.58 |
| P1 (dB) | +12.53 → +0.92 | +12.56 → +0.84 | +12.28 → +0.90 |

The 145 mm column is `build/round_trip_profiles`' `cav_outer`, the same RF
and truth as the baseline's.

- **The chroma, the frequency response, the 2T pulse and the
  chroma–luma delay are confirmed on every disc baseline.** C1, C3a and
  F3g read within 0.12 % of the truth, F1 within 0.06 dB, and F3d
  +2.7 to +2.9 ns. Their offset was the capture filter's, not the disc's.
- **T1 falls from about +59 ns to +0.5 ns**: the filter's group delay.
- **Still refuted:** C2 and C3p at 55 mm (means −0.02° and −0.06°; 12 and
  18 frames outside ±1° from frame-to-frame scatter of ±2°), and C3p on
  CLV (one frame).
- **The levels and codes** move by less than 0.1.

**Impairments through the full readout.** Each run's change from the
reference's decode of its baseline (A/B), as in "The fitted reference
demodulator": C1 and C1b as (case / ideal) − 1, F3d as the difference.
The prediction is `chroma_prediction.py --capture-filter`, which divides
the capture filter out as the reference does.

| Run | Prediction C1 % | Reference C1 % | Prediction C1b % | Reference C1b % | Prediction F3d ns | Reference F3d ns |
|---|---|---|---|---|---|---|
| Exposure 0.6 µm, θ ½ | +12.41 | +12.23 | +4.30 | +4.44 | −1.7 | −2.2 |
| θ 0.4 | +26.70 | +26.18 | +17.01 | +16.54 | −6.5 | −6.0 |
| θ 0.45 | +15.54 | +15.27 | +7.38 | +7.13 | −3.1 | −1.8 |
| θ 0.55 | +15.47 | +15.26 | +6.17 | +6.91 | −2.3 | −2.1 |
| θ 0.6 | +26.52 | +26.18 | +14.10 | +16.22 | −5.0 | −5.7 |
| θ 0.4, CAV 145 mm | −0.14 | −0.15 | −0.54 | −0.06 | +0.5 | −0.1 |
| Spot 0.3 µm | +0.01 | +0.01 | +0.01 | +0.00 | −0.0 | +0.0 |
| Spot 0.8 µm | +58.43 | +57.75 | +11.68 | +11.80 | −5.2 | −3.7 |
| Pit 0.8 µm, 45° | +11.16 | +11.04 | +19.67 | +20.77 | −9.0 | −6.9 |
| Pit 0.6 µm | +12.86 | +12.73 | +21.47 | +22.76 | −9.7 | −7.1 |
| Pit 0.7 µm | +11.81 | +11.69 | +20.43 | +21.80 | −9.3 | −7.4 |
| Pit 1.0 µm | +8.18 | +8.08 | +16.59 | +17.43 | −7.7 | −6.7 |
| Focus ±1.3 µm | −0.79 | −0.76 | −2.84 | −2.74 | +1.2 | +1.4 |
| Focus 0.65 µm | −0.20 | −0.19 | −0.71 | −0.57 | +0.3 | +1.0 |
| Focus 2.49 µm, 145 mm | +0.42 | +0.40 | +0.28 | +0.26 | −0.1 | −0.2 |
| Focus 1.3 µm, CLV | −1.13 | −1.12 | −1.82 | −1.67 | +0.8 | +1.0 |
| Radial tilt 10 mrad | −1.24 | −1.24 | −1.60 | −1.63 | +0.8 | +0.5 |
| Tangential tilt 10 mrad | −2.85 | −2.84 | +2.69 | +2.91 | +26.0 | +41.8 |
| Tilt 7.07 + 7.07 mrad | −2.02 | −2.01 | +0.56 | +0.65 | +19.3 | +31.3 |

- **C1 is within 0.7 %** on every run, and within 0.5 % on every run but
  θ 0.4 (0.52 %) and the 0.8 µm spot (0.68 %). Task 5.7's 3.3–4.5 % on
  the pits was the capture filter.
- **C1b** differs by more than 0.5 % on the pits (1.1–1.4 %), θ 0.55 and
  θ 0.6 (0.7 and 2.1 %), through the burst: the reference reads B1's
  change on the pits −8.1 to −8.2 % against the prediction's −7.1 %, and
  on θ 0.6 +8.9 % against +10.9 %.
- **F3d** is within 2.6 ns on every run but the tilts, which the
  reference reads 12–16 ns longer than the derivation (the outliers
  register's P6, HLD open-points plan Task 5.2).

**Other runs.** Every run at 55 mm and on CLV moves as its baseline does.
The Phase 8, 9 and 10 runs (`build/round_trip_ab`, `build/round_trip_p9`,
`build/round_trip_p10`) were made at an earlier videosynth, whose truth
has the gated 2T pulse: their F2a reads +4.4 to +4.7 % on every ideal
disc, refuted, as the
reference decoder read the carrier diagnostic before videosynth#39's fix
("Baselines at videosynth `a7c0467`"). On `sweep_surface_noise_clv` and
`sweep_surface_noise_145mm` L1 and L2 stay refuted (worst 1.26 and 1.30
IRE, and 1.95 and 2.00 IRE): the noise at the §12.2.2 limit and the clamp
(HLD open-points plan Task 5.8).

### Dropouts on real discs (HLD open-points plan Task 1.1)

**Method.** `scripts/dropout_survey.py` ([scripts README](../../scripts/README.md#dropout-survey))
on every catalogued capture: 30 frames at the catalogue's start, middle and
end. An event is a dip of the carrier envelope below 0.2 of its 256 µs
median, with a filled core and quiet guards; densities are over the quiet
part of the track. Each event's length and depth come from inverting the
envelope's calibrated response, and on CAV events at the same angle on
consecutive revolutions are one defect. Lengths along the track are µm on
the disc. The method's resolution: a full loss shorter than 0.14 µs (1.4 µm
at 10 m/s) is not detected, and below 0.5 µs a length is good to about
±20 % and a depth to ±0.1.

**Findings.**

- **Most discs have few dropouts; damaged ones many.** Of 97 NTSC
  captures, 9 show no event in up to 93 revolutions. The spot density's
  median is 10 per cm² (quartiles 2.1 and 28; 90th percentile 70). The
  arcade discs (Dragon's Lair, Space Ace, Thayer's Quest, MACH3) read
  15–160 per cm², and two rotted discs 1 600 (Albegas disc A) and 3 800
  (MACH3 disc E).
- **Spots are short, and mostly on one track.** Over 5 977 spots, the
  length along the track has a median of 3.9 µm (10th and 90th percentiles
  2.2 and 7.5 µm; 99th 26 µm): one to a few pit lengths, as Isailović
  §6.2.2 and §6.5.2 describe. 70 % are seen on one revolution only
  (under 1.7 µm across), 18 % on two and 12 % on three or more (90th
  percentile 5 µm across).
- **Depth.** Events are found only where the envelope falls below 0.2, so
  the measured depths, 0.73–1.0 (medians 0.8–0.95), are censored below
  about 0.75. All of them meet §12.2.1's level (V₃/V₁ ≤ 0.1, that is
  δ ≥ 0.73) if they are reflectivity losses. Shallower defects, if any,
  are hidden in the chroma ripple of the envelope.
- **Edges.** Spots' edges take 0.11–0.41 µs (medians per capture), at the
  method's 0.16 µs floor or a little above it: in focus at the
  information layer.
- **A second class: defocused defects.** 2 025 defects have edges over
  1 µs. Their lengths along the track are 130–680 µm (10th to 90th
  percentile), and they reach densities of 40–1 200 per cm² on Airbus,
  cat-a-log, Pyramid Patrol, Star Rider copy K and Firefox copy L. Read
  as an out-of-focus footprint with the §11 optics, their edges put them
  0.22–1.17 mm from the information layer (median 0.40 mm): inside the
  substrate, not on its surface (which would give edges of 0.46 mm, about
  40 µs). 8 % give more than the substrate's 1.225 mm. Those are gradual
  reflectivity changes, such as rot or delamination, rather than an
  out-of-focus edge. HLD D3 has spots and scratches only.
- **Scratches.** None that run for millimetres. Seven chains on six
  discs drift along the track at 20–31° to it, 1.6–2.4 µm wide and
  10–15 µm long. They are as likely elongated spots as short scratches.
- **§12.2.1's 100 µs bound** holds on 92 captures. It is exceeded on five
  damaged discs, by defocused defects of 107–186 µs: Dragon's Lair copy
  DS2, Star Rider copy K (both sides), Firefox disc A and Firefox copy L.
- **Size law.** On the 12 captures with at least 30 spots, the
  exponential `a·e^(−bx)` has the lowest AIC on 7 (b = 0.07–0.57 per µm,
  0.24–0.26 on the Dragon's Lair and Thayer's Quest copies), and
  `a·e^(−b√x)` on 5. `a/x²` is never best. None fits well
  (Kolmogorov–Smirnov distance 0.10–0.31). Pooled, the two rotted discs
  dominate and `a·e^(−b√x)` wins (b = 1.53).
- **The split (D2) is not measured.** k, the baseband loss per unit of
  carrier loss, falls into two groups of captures. One is 0.00 ± 0.03:
  players that pass no low frequencies (Dragon's Lair 1983 discs A–C,
  Space Ace 1983, Cliff Hanger, MACH3, Albegas, Cobra Command). The other
  is mostly −0.3 to −1.5 (median per capture), with +0.4 to +4.1 on the Dragon's
  Lair II discs. The S11 model predicts ∓3.7 for a pure reflectivity or
  modulation loss. The sign and size depend on the player's RF polarity
  and its gain below the carrier band, so the captures do not fix the
  split.

| Capture | Format | Radii (mm) | Revolutions | Quiet | Events per frame | Spots per cm² | Scratches | Defocused per cm² | Longest (µs) | §12.2.1 100 µs |
|---|---|---|---|---|---|---|---|---|---|---|
| GGV1069 side 1, LD-V4300D unit 1, 2019 | CAV | 55 / 76 / 97 | 93 | 99% | 0 | 0 | 0 | 0 | 0.0 | met |
| GGV1069 side 1, LD-V4400, 2019 | CAV | 56 / 76 | 62 | 98% | 0.24 | 4.7 | 0 | 0 | 1.3 | met |
| Checking Dolby Surround side 1 (CAV), LD-V4300D unit 1 | CAV | 94 / 133 | 62 | 100% | 0.23 | 5.4 | 0 | 0 | 0.7 | met |
| Bambi side 1 (CLV), LD-V4300D unit 1 | CLV | 55 / 96 / 124 | 40 | 99% | 0.92 | 7.4 | 0 | 2e+02 | 72.7 | met |
| Cinderella side 1 (CLV), LD-V4300D unit 1 | CLV | 55 / 100 / 130 | 62 | 99% | 0.011 | 1.8 | 0 | 0 | 0.3 | met |
| GGV1069 side 1, LD-V4300D unit 1, 2020 | CAV | 56 / 76 / 97 | 93 | 99% | 0.011 | 0 | 0 | 1.4 | 0.5 | met |
| GGV1069 side 1, LD-V4300D unit 1, 2025 | CAV | 55 / 76 / 97 | 93 | 98% | 0.011 | 1.4 | 0 | 0 | 0.2 | met |
| GGV1069 side 1, CLD-V2800 | CAV | 55 / 76 / 97 | 93 | 99% | 0.011 | 1.4 | 0 | 0 | 0.1 | met |
| Computer Graphics Special side 1 (CAV, NTSC-J), LD-V4300D unit 1 | CAV | 56 / 96 / 137 | 93 | 100% | 0 | 0 | 0 | 0 | 0.0 | met |
| The Great Pyramid side 1 (CLV, start of disc), LD-V4300D Banana1 | CLV | 59 / 63 | 56 | 99% | 0 | 0 | 0 | 0 | 0.0 | met |
| Terminator 2 side 2 (CAV, NTSC-J), LD-V4300D Banana1 | CLV | 55 / 62 / 68 | 84 | 98% | 0.011 | 1.9 | 0 | 0 | 0.2 | met |
| Highlander THX opening side 1 (CAV), LD-V4300D Banana1 | CLV | 56 / 58 / 60 | 89 | 95% | 0.032 | 5.9 | 0 | 0 | 0.4 | met |
| Airbus side 1 (CAV), LD-V4300D Banana1 | CAV | 55 / 100 / 145 | 93 | 100% | 0.55 | 0 | 0 | 41 | 58.1 | met |
| cat-a-log side 1 (CAV), LD-V4300D Banana1 | CAV | 56 / 60 / 64 | 93 | 90% | 0.28 | 0 | 0 | 46 | 44.6 | met |
| GGV1069 side 2, LD-V4400, 2019 | CAV | 56 / 76 | 62 | 98% | 0 | 0 | 0 | 0 | 0.0 | met |
| Super Don Quix-ote (CAV), LD-V4300D Banana1 | CAV | 89 / 124 | 62 | 100% | 0.081 | 2.9 | 0 | 4.3 | 0.4 | met |
| Super Don Quix-ote (CAV), CLD-V2600 | CAV | 89 / 124 | 62 | 100% | 0.081 | 7.2 | 0 | 0 | 0.2 | met |
| Pyramid Patrol side 1 (CAV, Mega-LD), LD-V4300D Banana1 | CAV | 93 / 131 | 62 | 100% | 0 | 0 | 0 | 0 | 0.0 | met |
| Pyramid Patrol side 1 (CAV, Mega-LD), SolidSnake, capture 1 | CAV | 55 / 93 / 131 | 93 | 100% | 0.26 | 3.3 | 0 | 13 | 64.0 | met |
| Pyramid Patrol side 1 (CAV, Mega-LD), SolidSnake, capture 2 | CAV | 55 / 93 / 131 | 93 | 100% | 1.7 | 0 | 0 | 78 | 74.0 | met |
| Time Traveler disc A (CAV), CLD-V2600 | CAV | 100 / 144 | 62 | 100% | 0.21 | 7.6 | 0 | 0 | 0.6 | met |
| Time Traveler disc B side 1 (CAV, US), LD-V8000 | CAV | 55 / 100 / 144 | 93 | 98% | 0.17 | 7.4 | 0 | 0 | 0.7 | met |
| Time Traveler disc B side 2 (CAV, US), LD-V8000 | CAV | 55 / 100 / 144 | 93 | 98% | 0.086 | 4.2 | 0 | 0 | 0.3 | met |
| Time Traveler side 1 (CAV, Japanese pressing), CLD-V2600 | CAV | 55 / 101 / 57 | 93 | 95% | 0.24 | 11 | 0 | 0 | 2.4 | met |
| Time Traveler side 2 (CAV, Japanese pressing), CLD-V2600 | CAV | 100 / 144 | 62 | 100% | 0.016 | 1.3 | 0 | 0 | 0.2 | met |
| Dragon's Lair 1983 copy 1 (CAV), LD-V1000 | CAV | 55 / 82 / 108 | 93 | 99% | 0.68 | 28 | 0 | 2.5 | 5.8 | met |
| Dragon's Lair 1983 copy 2 (CAV), LD-V1000 | CAV | 55 / 82 | 62 | 100% | 1.5 | 90 | 0 | 2.3 | 6.9 | met |
| Dragon's Lair 1983 copy 3 (CAV), LD-V1000 | CAV | 55 / 81 / 108 | 93 | 100% | 1.6 | 86 | 1 | 0 | 4.4 | met |
| Dragon's Lair 1983 copy 4 (CAV), player unknown | CAV | 81 / 108 | 62 | 100% | 1.1 | 52 | 0 | 4.9 | 4.0 | met |
| Dragon's Lair 1983 disc A (CAV), player unknown | CAV | 108 | 31 | 100% | 1.9 | 1.6e+02 | 0 | 0 | 1.3 | met |
| Dragon's Lair 1983 disc B (CAV, rot), player unknown | CAV | 81 | 31 | 99% | 0.9 | 84 | 0 | 0 | 1.3 | met |
| Dragon's Lair 1983 disc C (CAV), player unknown | CAV | 77 / 100 | 62 | 100% | 1.5 | 45 | 0 | 10 | 2.3 | met |
| Dragon's Lair copy DS1 (CAV), player unknown | CAV | 81 / 108 | 62 | 100% | 1.8 | 60 | 0 | 0 | 1.7 | met |
| Dragon's Lair copy DS2 (CAV), player unknown | CAV | 81 / 108 | 62 | 100% | 2.9 | 1e+02 | 0 | 3.3 | 160.7 | exceeded |
| Dragon's Lair copy DS3 (CAV), player unknown | CAV | 81 / 108 | 62 | 100% | 1.5 | 59 | 0 | 0 | 0.8 | met |
| Dragon's Lair copy DS4 (CAV), player unknown | CAV | 81 / 108 | 62 | 100% | 2 | 95 | 0 | 0 | 2.1 | met |
| Dragon's Lair copy DS5 (CAV), player unknown | CAV | 77 / 108 | 62 | 100% | 3.1 | 1.1e+02 | 0 | 0 | 2.6 | met |
| National Gallery of Art side 1 (CAV, 1983), LD-V4300D unit 1 | CAV | 88 / 122 | 62 | 100% | 0.35 | 23 | 0 | 0 | 0.5 | met |
| National Gallery of Art side 2 (CAV, 1983), LD-V4300D unit 1 | CAV | 99 / 142 | 62 | 100% | 0.5 | 7.7 | 0 | 0 | 3.7 | met |
| Voyager Gallery side 1 (CAV), LD-V4300D Banana1 | CAV | 91 / 133 | 62 | 100% | 0.048 | 4.1 | 0 | 0 | 0.6 | met |
| Voyager Gallery side 2 (CAV), LD-V4300D Banana1 | CAV | 85 / 116 | 62 | 100% | 0.048 | 4.6 | 0 | 0 | 0.1 | met |
| Space Ace 1983 disc A (CAV), player unknown | CAV | 86 / 118 | 62 | 100% | 1.3 | 39 | 0 | 0 | 1.5 | met |
| Space Ace 1983 disc B (CAV), player unknown | CAV | 86 / 118 | 62 | 100% | 1.1 | 39 | 0 | 0 | 2.2 | met |
| Space Ace arcade side 1 (CAV), player unknown | CAV | 86 / 118 | 62 | 100% | 1.3 | 32 | 1 | 1.5 | 1.8 | met |
| Star Rider disc A side X (CAV), player unknown | CAV | 81 / 108 | 62 | 100% | 0.016 | 1.6 | 0 | 0 | 0.2 | met |
| Star Rider disc A side Y (CAV), player unknown | CAV | 56 / 81 / 108 | 93 | 100% | 0.022 | 2.5 | 0 | 0 | 0.2 | met |
| Star Rider 2024 side 1 (CAV), player unknown | CAV | 55 / 81 / 108 | 93 | 99% | 0.022 | 2.5 | 0 | 0 | 0.2 | met |
| Star Rider 2024 side 2 (CAV), player unknown | CAV | 55 / 81 / 108 | 93 | 97% | 0.032 | 3.9 | 0 | 0 | 0.3 | met |
| Star Rider copy K side 1 (CAV), player unknown | CAV | 55 / 81 / 108 | 93 | 98% | 6.7 | 12 | 0 | 6.1e+02 | 130.8 | exceeded |
| Star Rider copy K side 2 (CAV), player unknown | CAV | 55 / 81 / 108 | 93 | 98% | 6.9 | 10 | 0 | 6.7e+02 | 107.0 | exceeded |
| Cliff Hanger disc A side X (CAV), player unknown | CAV | 97 / 139 | 62 | 100% | 1.9 | 25 | 0 | 3.9 | 28.3 | met |
| Cliff Hanger disc A side Y (CAV), player unknown | CAV | 56 / 97 / 139 | 93 | 100% | 0.62 | 20 | 0 | 1.1 | 2.9 | met |
| Cobra Command disc A (CAV), player unknown | CAV | 100 / 145 | 62 | 100% | 0.34 | 16 | 0 | 0 | 0.6 | met |
| Albegas disc A (CAV), player unknown | CAV | 57 / 93 / 131 | 93 | 99% | 33 | 1.6e+03 | 2 | 7.7 | 1.2 | met |
| Firefox disc A (CAV), player unknown | CAV | 56 / 101 / 145 | 93 | 100% | 0.36 | 17 | 0 | 1 | 186.0 | exceeded |
| Firefox arcade side 1 (CAV), copy L, player unknown | CAV | 55 / 126 | 62 | 99% | 16 | 12 | 1 | 1.2e+03 | 173.0 | exceeded |
| Firefox arcade side 1 (CAV), copy S, player unknown | CAV | 55 / 100 / 145 | 93 | 100% | 0.45 | 14 | 0 | 0 | 1.0 | met |
| MACH3 disc A (CAV, Pioneer, cracks), player unknown | CAV | 99 / 143 | 62 | 100% | 1.5 | 28 | 0 | 0 | 2.1 | met |
| MACH3 disc B (CAV, Pioneer), player unknown | CAV | 99 / 143 | 62 | 100% | 3.2 | 15 | 0 | 11 | 89.8 | met |
| MACH3 disc C (CAV, Pioneer), player unknown | CAV | 99 / 143 | 62 | 100% | 1.5 | 28 | 0 | 2.6 | 53.1 | met |
| MACH3 disc D (CAV, Pioneer), player unknown | CAV | 68 | 31 | 100% | 0.68 | 41 | 0 | 0 | 0.6 | met |
| MACH3 disc E (CAV, 3M, rot), player unknown | CAV | 56 / 94 / 134 | 93 | 97% | 41 | 3.8e+03 | 0 | 17 | 1.0 | met |
| Thayer's Quest arcade disc A (CAV), player unknown | CAV | 97 / 139 | 62 | 100% | 1.5 | 14 | 1 | 3.9 | 5.7 | met |
| Thayer's Quest arcade disc B (CAV), player unknown | CAV | 97 / 139 | 62 | 100% | 0.79 | 13 | 0 | 0 | 1.5 | met |
| Thayer's Quest arcade copy 1 (CAV), LD-V1000 | CAV | 55 / 99 | 62 | 99% | 0.87 | 32 | 0 | 0 | 1.7 | met |
| Thayer's Quest arcade copy 2 (CAV), LD-V1000 | CAV | 55 / 99 | 62 | 100% | 2.1 | 1.3e+02 | 1 | 0 | 1.7 | met |
| Thayer's Quest Halcyon disc A side 1 (CAV), CLD-V2600 | CAV | 127 | 31 | 100% | 0.23 | 12 | 0 | 0 | 0.5 | met |
| Thayer's Quest Halcyon disc A side 2 (CAV), CLD-V2600 | CAV | 85 / 114 | 62 | 100% | 1.3 | 31 | 0 | 1.5 | 14.5 | met |
| Thayer's Quest Halcyon disc B side 1 (CAV), CLD-V2600 | CAV | 91 / 127 | 62 | 100% | 1.1 | 18 | 0 | 1.4 | 34.9 | met |
| Thayer's Quest Halcyon disc B side 2 (CAV), CLD-V2600 | CAV | 85 / 114 | 62 | 100% | 0.63 | 25 | 0 | 0 | 1.9 | met |
| Thayer's Quest Halcyon disc C side 1 (CAV), CLD-V2600 | CAV | 127 | 31 | 99% | 2 | 15 | 0 | 0 | 1.2 | met |
| Thayer's Quest Halcyon disc C side 2 (CAV), CLD-V2600 | CAV | 114 | 31 | 100% | 0.065 | 5.4 | 0 | 0 | 0.3 | met |
| Dragon's Lair II rev 2 serial 24A96373 side 1 (CAV), player unknown | CAV | 55 / 94 / 133 | 93 | 99% | 0.054 | 2.2 | 0 | 0 | 0.4 | met |
| Dragon's Lair II rev 2 serial 24A96376 side 1 (CAV), player unknown | CAV | 55 / 94 / 133 | 93 | 99% | 0 | 0 | 0 | 0 | 0.0 | met |
| Dragon's Lair II rev 2 serial 24A96378 side 1 (CAV), player unknown | CAV | 55 / 94 / 133 | 93 | 99% | 0.054 | 2.2 | 0 | 0 | 0.5 | met |
| Dragon's Lair II rev 2 serial 24A96378 side 2 (CAV), player unknown | CAV | 55 / 62 / 70 | 93 | 100% | 0.34 | 28 | 0 | 0 | 0.6 | met |
| Dragon's Lair II rev 2 disc A (CAV), player unknown | CAV | 94 / 133 | 62 | 100% | 0.065 | 0 | 0 | 1.4 | 83.2 | met |
| Begas Battle (CAV), LD-V4300D Banana1 | CAV | 94 / 133 | 62 | 100% | 0.37 | 12 | 0 | 0 | 1.1 | met |
| Video Essentials test materials (CAV), player unknown | CAV | 104 / 118 / 132 | 93 | 99% | 0 | 0 | 0 | 0 | 0.0 | met |
| vidtuningfork2, player unknown | CLV | 55 / 101 / 131 | 62 | 96% | 0 | 0 | 0 | 0 | 0.0 | met |
| GGV1001, player unknown | CAV | 55 / 100 / 145 | 93 | 98% | 0.42 | 9.4 | 0 | 18 | 57.1 | met |
| Computer Graphics Special side 2 (CAV, NTSC-J), LD-V4300D unit 1 | CAV | 94 / 135 | 62 | 100% | 0 | 0 | 0 | 0 | 0.0 | met |
| Bambi side 2 (CLV), LD-V4300D unit 1 | CLV | 55 / 93 / 119 | 65 | 99% | 0.032 | 0 | 0 | 5.5 | 90.0 | met |
| Cinderella side 2 (CLV), LD-V4300D unit 1 | CLV | 55 / 94 / 121 | 64 | 97% | 0.032 | 0 | 0 | 5.7 | 68.6 | met |
| Apple Future Worlds side 1 (CAV), player unknown | CAV | 98 / 141 | 62 | 100% | 0.11 | 5.2 | 0 | 0 | 0.5 | met |
| Space Disc Planets side 1 (CAV, delamination), player unknown | CAV | 97 / 139 | 62 | 100% | 0.53 | 30 | 0 | 0 | 1.2 | met |
| MIT media side 1, player unknown | CAV | 55 / 100 / 145 | 93 | 100% | 0.13 | 4.1 | 0 | 0 | 0.6 | met |
| MIT media side 2, player unknown | CAV | 55 / 100 / 145 | 93 | 100% | 0.043 | 2.1 | 0 | 2.1 | 82.3 | met |
| HE010, player unknown | CAV | 55 / 96 / 137 | 93 | 99% | 0.12 | 1.1 | 0 | 7.5 | 82.4 | met |
| Squibnocket excerpt 01, player unknown | CLV | 58 / 58 / 57 | 93 | 99% | 0.27 | 40 | 0 | 5.4 | 3.0 | met |
| Squibnocket excerpt 02, player unknown | CLV | 61 / 61 / 61 | 92 | 100% | 0.16 | 21 | 0 | 5.2 | 0.4 | met |
| Squibnocket excerpt 03, player unknown | CLV | 64 / 64 / 64 | 88 | 100% | 0.12 | 19 | 0 | 0 | 0.3 | met |
| Squibnocket excerpt 04, player unknown | CLV | 66 / 67 / 66 | 84 | 100% | 0.14 | 22 | 0 | 0 | 0.4 | met |
| Squibnocket excerpt 05, player unknown | CLV | 69 / 69 / 69 | 81 | 100% | 0.17 | 27 | 0 | 0 | 0.6 | met |
| Squibnocket excerpt 09, player unknown | CLV | 79 / 79 / 79 | 72 | 100% | 0.011 | 1.7 | 0 | 0 | 0.2 | met |
| Squibnocket excerpt 13, player unknown | CLV | 88 / 88 / 88 | 65 | 100% | 0.086 | 12 | 0 | 1.7 | 0.9 | met |
| Squibnocket excerpt 20, player unknown | CLV | 102 / 102 / 102 | 56 | 100% | 0.065 | 10 | 0 | 0 | 0.4 | met |

| Capture | Spot along (µm) median / p90 / max | Spot across (µm) median / max | Depth δ p10 / median | Edge (µs) median / p90 | Defocused along (µm) / from layer (mm), medians | Split k p25 / median / p75 (n) | Best law (n) |
|---|---|---|---|---|---|---|---|
| GGV1069 side 1, LD-V4300D unit 1, 2019 | — / — / — | — / — | — / — | — / — | — / — | — / — / — (0) | too few spots |
| GGV1069 side 1, LD-V4400, 2019 | 11 / 18 / 20 | 13 / 23 | 0.9 / 0.95 | 0.3 / 0.35 | — / — | -1.4 / -1.3 / -1.3 (15) | too few spots |
| Checking Dolby Surround side 1 (CAV), LD-V4300D unit 1 | 13 / 13 / 14 | 5.8 / 6.7 | 0.77 / 0.8 | 0.24 / 0.37 | — / — | — / — / — (0) | too few spots |
| Bambi side 1 (CLV), LD-V4300D unit 1 | 3 / 4.2 / 4.5 | — / — | 0.77 / 0.85 | 0.19 / 0.26 | 60 / 0.096 | — / — / — (0) | too few spots |
| Cinderella side 1 (CLV), LD-V4300D unit 1 | 4.1 / 4.1 / 4.1 | — / — | 0.81 / 0.81 | 0.33 / 0.33 | — / — | — / — / — (0) | too few spots |
| GGV1069 side 1, LD-V4300D unit 1, 2020 | — / — / — | — / — | 0.75 / 0.75 | — / — | 2.4e+02 / 0.73 | — / — / — (0) | too few spots |
| GGV1069 side 1, LD-V4300D unit 1, 2025 | 1.6 / 1.6 / 1.6 | 1.7 / 1.7 | 0.88 / 0.88 | 0.19 / 0.19 | — / — | -3.1 / -3.1 / -3.1 (1) | too few spots |
| GGV1069 side 1, CLD-V2800 | 2.4 / 2.4 / 2.4 | 1.7 / 1.7 | 0.99 / 0.99 | 0.11 / 0.11 | — / — | -1.1 / -1.1 / -1.1 (1) | too few spots |
| Computer Graphics Special side 1 (CAV, NTSC-J), LD-V4300D unit 1 | — / — / — | — / — | — / — | — / — | — / — | — / — / — (0) | too few spots |
| The Great Pyramid side 1 (CLV, start of disc), LD-V4300D Banana1 | — / — / — | — / — | — / — | — / — | — / — | — / — / — (0) | too few spots |
| Terminator 2 side 2 (CAV, NTSC-J), LD-V4300D Banana1 | 1.2 / 1.2 / 1.2 | — / — | 1 / 1 | 0.14 / 0.14 | — / — | — / — / — (0) | too few spots |
| Highlander THX opening side 1 (CAV), LD-V4300D Banana1 | 3.8 / 3.8 / 3.8 | — / — | 0.86 / 0.9 | 0.2 / 0.2 | — / — | — / — / — (0) | too few spots |
| Airbus side 1 (CAV), LD-V4300D Banana1 | — / — / — | — / — | 0.77 / 0.83 | — / — | 2.2e+02 / 0.43 | — / — / — (0) | too few spots |
| cat-a-log side 1 (CAV), LD-V4300D Banana1 | — / — / — | — / — | 0.76 / 0.86 | — / — | 2e+02 / 0.39 | — / — / — (0) | too few spots |
| GGV1069 side 2, LD-V4400, 2019 | — / — / — | — / — | — / — | — / — | — / — | — / — / — (0) | too few spots |
| Super Don Quix-ote (CAV), LD-V4300D Banana1 | 3.5 / 5.5 / 6.1 | 1.7 / 1.7 | 0.76 / 0.87 | 0.13 / 0.15 | 14 / 2.3 | -0.91 / -0.7 / 0.074 (5) | too few spots |
| Super Don Quix-ote (CAV), CLD-V2600 | 3.2 / 4.8 / 5.8 | 1.7 / 1.7 | 0.84 / 1 | 0.11 / 0.13 | — / — | -0.91 / -0.87 / -0.67 (5) | too few spots |
| Pyramid Patrol side 1 (CAV, Mega-LD), LD-V4300D Banana1 | — / — / — | — / — | — / — | — / — | — / — | — / — / — (0) | too few spots |
| Pyramid Patrol side 1 (CAV, Mega-LD), SolidSnake, capture 1 | 7.7 / 12 / 14 | 5 / 13 | 0.76 / 0.87 | 0.2 / 0.24 | 6.2e+02 / 1.2 | — / — / — (0) | too few spots |
| Pyramid Patrol side 1 (CAV, Mega-LD), SolidSnake, capture 2 | — / — / — | — / — | 0.77 / 0.83 | — / — | 6.8e+02 / 1.3 | — / — / — (0) | too few spots |
| Time Traveler disc A (CAV), CLD-V2600 | 7 / 14 / 20 | 1.7 / 8.3 | 0.72 / 0.9 | 0.16 / 0.18 | — / — | — / — / — (0) | too few spots |
| Time Traveler disc B side 1 (CAV, US), LD-V8000 | 4.2 / 12 / 19 | 1.7 / 13 | 0.81 / 0.92 | 0.17 / 0.27 | — / — | — / — / — (0) | too few spots |
| Time Traveler disc B side 2 (CAV, US), LD-V8000 | 6.3 / 8 / 8.2 | 3.3 / 5 | 0.75 / 0.85 | 0.24 / 0.57 | — / — | — / — / — (0) | too few spots |
| Time Traveler side 1 (CAV, Japanese pressing), CLD-V2600 | 8.1 / 14 / 15 | 3.3 / 10 | 0.81 / 0.9 | 0.23 / 0.49 | — / — | — / — / — (0) | too few spots |
| Time Traveler side 2 (CAV, Japanese pressing), CLD-V2600 | 6.2 / 6.2 / 6.2 | 1.7 / 1.7 | 0.78 / 0.78 | 0.22 / 0.22 | — / — | — / — / — (0) | too few spots |
| Dragon's Lair 1983 copy 1 (CAV), LD-V1000 | 4.8 / 9.1 / 29 | 2.5 / 12 | 0.76 / 0.86 | 0.2 / 0.31 | 52 / 0.06 | -0.42 / -0.33 / -0.14 (42) | too few spots |
| Dragon's Lair 1983 copy 2 (CAV), LD-V1000 | 3.9 / 11 / 24 | 1.7 / 12 | 0.77 / 0.89 | 0.21 / 0.47 | 69 / 0.064 | -0.54 / -0.41 / -0.33 (82) | exponential (37) |
| Dragon's Lair 1983 copy 3 (CAV), LD-V1000 | 4.3 / 8.9 / 33 | 1.7 / 30 | 0.75 / 0.89 | 0.2 / 0.39 | — / — | -0.52 / -0.36 / -0.27 (133) | exponential (65) |
| Dragon's Lair 1983 copy 4 (CAV), player unknown | 5.8 / 34 / 54 | 1.7 / 8.3 | 0.76 / 0.84 | 0.24 / 0.72 | 63 / 0.075 | -1 / -0.69 / 0.066 (53) | exp sqrt (30) |
| Dragon's Lair 1983 disc A (CAV), player unknown | 16 / 25 / 26 | 1.7 / 3.3 | 0.84 / 0.96 | 0.24 / 0.33 | — / — | 0.00045 / 0.0053 / 0.011 (60) | exponential (57) |
| Dragon's Lair 1983 disc B (CAV, rot), player unknown | 3.3 / 5.3 / 20 | 1.7 / 6.7 | 0.78 / 0.92 | 0.16 / 0.22 | — / — | 0.0026 / 0.015 / 0.027 (28) | too few spots |
| Dragon's Lair 1983 disc C (CAV), player unknown | 4.8 / 1.2e+02 / 1.6e+02 | 3.3 / 17 | 0.76 / 0.85 | 0.19 / 0.48 | 1.4e+02 / 0.34 | -0.0065 / 0.0031 / 0.022 (56) | too few spots |
| Dragon's Lair copy DS1 (CAV), player unknown | 4.6 / 11 / 36 | 1.7 / 32 | 0.8 / 0.95 | 0.19 / 0.29 | — / — | -1.2 / -1.1 / -0.87 (114) | exp sqrt (31) |
| Dragon's Lair copy DS2 (CAV), player unknown | 5.1 / 9.7 / 54 | 1.7 / 50 | 0.75 / 0.9 | 0.2 / 0.43 | 2.9e+03 / 3.6 | -1.4 / -1.1 / -0.89 (140) | exp sqrt (52) |
| Dragon's Lair copy DS3 (CAV), player unknown | 6 / 8.9 / 17 | 3.3 / 20 | 0.74 / 0.85 | 0.17 / 0.22 | — / — | -1.3 / -1.1 / -0.22 (92) | exponential (36) |
| Dragon's Lair copy DS4 (CAV), player unknown | 4 / 7.2 / 37 | 1.7 / 40 | 0.73 / 0.89 | 0.17 / 0.36 | — / — | -1.2 / -0.99 / 0.19 (123) | exp sqrt (45) |
| Dragon's Lair copy DS5 (CAV), player unknown | 4.9 / 9.6 / 51 | 3.3 / 45 | 0.75 / 0.91 | 0.2 / 0.74 | — / — | -1.2 / -1.1 / -0.95 (164) | exp sqrt (60) |
| National Gallery of Art side 1 (CAV, 1983), LD-V4300D unit 1 | 5.9 / 8.1 / 8.8 | 1.7 / 5 | 0.74 / 0.85 | 0.17 / 0.25 | — / — | -1.3 / -1.1 / -0.93 (22) | too few spots |
| National Gallery of Art side 2 (CAV, 1983), LD-V4300D unit 1 | 8.7 / 43 / 58 | 4.2 / 25 | 0.78 / 0.84 | 0.36 / 1.5 | — / — | -0.94 / -0.36 / 0.17 (16) | too few spots |
| Voyager Gallery side 1 (CAV), LD-V4300D Banana1 | 5.2 / 17 / 20 | 1.7 / 1.7 | 0.75 / 0.77 | 0.15 / 0.43 | — / — | -0.74 / -0.72 / -0.044 (3) | too few spots |
| Voyager Gallery side 2 (CAV), LD-V4300D Banana1 | 1.6 / 2.2 / 2.4 | 1.7 / 1.7 | 1 / 1 | 0.11 / 0.14 | — / — | — / — / — (0) | too few spots |
| Space Ace 1983 disc A (CAV), player unknown | 5.6 / 14 / 32 | 2.5 / 22 | 0.75 / 0.86 | 0.16 / 0.45 | — / — | -0.0085 / 0.0016 / 0.01 (81) | too few spots |
| Space Ace 1983 disc B (CAV), player unknown | 5.5 / 9.2 / 36 | 3.3 / 28 | 0.82 / 0.94 | 0.19 / 0.28 | — / — | -0.0071 / 0.0029 / 0.014 (64) | too few spots |
| Space Ace arcade side 1 (CAV), player unknown | 5.9 / 17 / 37 | 1.7 / 50 | 0.74 / 0.89 | 0.18 / 0.35 | 27 / 0.62 | -1.4 / -1.1 / 0.63 (80) | too few spots |
| Star Rider disc A side X (CAV), player unknown | 4.3 / 4.3 / 4.3 | 1.7 / 1.7 | 0.93 / 0.93 | 0.15 / 0.15 | — / — | 0.015 / 0.015 / 0.015 (1) | too few spots |
| Star Rider disc A side Y (CAV), player unknown | 2.9 / 2.9 / 2.9 | 1.7 / 1.7 | 0.76 / 0.87 | 0.15 / 0.16 | — / — | 0.013 / 0.015 / 0.016 (2) | too few spots |
| Star Rider 2024 side 1 (CAV), player unknown | 3 / 3.3 / 3.3 | 1.7 / 1.7 | 0.78 / 0.88 | 0.13 / 0.14 | — / — | -2.6 / -2.4 / -2.2 (2) | too few spots |
| Star Rider 2024 side 2 (CAV), player unknown | 3.4 / 3.9 / 4 | 1.7 / 1.7 | 0.74 / 0.78 | 0.14 / 0.19 | — / — | -1.1 / -0.62 / -0.12 (3) | too few spots |
| Star Rider copy K side 1 (CAV), player unknown | 4.5 / 15 / 15 | 1.7 / 8.3 | 0.77 / 0.85 | 0.26 / 0.49 | 2.9e+02 / 0.53 | -1.5 / -1.4 / -1.2 (20) | too few spots |
| Star Rider copy K side 2 (CAV), player unknown | 4.6 / 12 / — | 1.7 / 6.7 | 0.77 / 0.84 | 0.19 / 0.41 | 2.4e+02 / 0.41 | -1.6 / -1.4 / -0.86 (11) | too few spots |
| Cliff Hanger disc A side X (CAV), player unknown | 8.1 / 23 / 45 | 3.3 / 38 | 0.78 / 0.86 | 0.2 / 0.34 | 56 / 0.1 | 0.0015 / 0.0078 / 0.018 (79) | too few spots |
| Cliff Hanger disc A side Y (CAV), player unknown | 6.8 / 23 / 60 | 3.3 / 15 | 0.8 / 0.86 | 0.21 / 0.78 | 38 / 0.073 | -0.0063 / 0.0046 / 0.016 (47) | too few spots |
| Cobra Command disc A (CAV), player unknown | 6.4 / 9.6 / 21 | 1.7 / 5 | 0.76 / 0.84 | 0.15 / 0.24 | — / — | -0.016 / -0.00026 / 0.0079 (21) | too few spots |
| Albegas disc A (CAV), player unknown | 5.6 / 8.3 / 17 | 3.3 / 10 | 0.76 / 0.89 | 0.18 / 0.26 | 12 / 0.35 | -0.0046 / 0.01 / 0.026 (3038) | exponential (1404) |
| Firefox disc A (CAV), player unknown | 52 / 5e+03 / 5.1e+03 | 1.7 / 17 | 0.71 / 0.83 | 0.25 / 0.3 | 4.6e+03 / 4.5 | -0.01 / -0.004 / 0.013 (17) | too few spots |
| Firefox arcade side 1 (CAV), copy L, player unknown | 6.3 / 6.5e+02 / 1.6e+03 | 1.7 / 1.7 | 0.78 / 0.86 | 0.16 / 0.21 | 2.4e+02 / 0.32 | -0.99 / -0.22 / -0.15 (9) | too few spots |
| Firefox arcade side 1 (CAV), copy S, player unknown | 8 / 17 / 22 | 1.7 / 35 | 0.77 / 0.91 | 0.19 / 0.22 | — / — | -1.2 / -1.1 / -0.59 (42) | too few spots |
| MACH3 disc A (CAV, Pioneer, cracks), player unknown | 7.9 / 19 / 57 | 3.3 / 52 | 0.77 / 0.85 | 0.24 / 0.48 | — / — | -0.0053 / 0.0013 / 0.0078 (84) | too few spots |
| MACH3 disc B (CAV, Pioneer), player unknown | 8.1 / 23 / 61 | 5 / 32 | 0.78 / 0.85 | 0.21 / 0.35 | 1.1e+03 / 2 | 0.0036 / 0.0099 / 0.018 (61) | too few spots |
| MACH3 disc C (CAV, Pioneer), player unknown | 6.3 / 20 / 34 | 1.7 / 25 | 0.79 / 0.87 | 0.23 / 0.4 | 7.3e+02 / 0.87 | -0.0051 / 0.0034 / 0.009 (59) | too few spots |
| MACH3 disc D (CAV, Pioneer), player unknown | 1.6 / 6.2 / 8.9 | 1.7 / 17 | 0.81 / 0.92 | 0.23 / 0.43 | — / — | -0.013 / 0.0037 / 0.021 (21) | too few spots |
| MACH3 disc E (CAV, 3M, rot), player unknown | 3.1 / 4.7 / 18 | 1.7 / 5 | 0.73 / 0.78 | 0.17 / 0.29 | 4.4 / 0.046 | -0.022 / 0.007 / 0.037 (3824) | exponential (3126) |
| Thayer's Quest arcade disc A (CAV), player unknown | 11 / 1.2e+02 / 1.4e+02 | 3.3 / 37 | 0.77 / 0.96 | 0.41 / 1 | 86 / 0.11 | -0.0035 / 0.0016 / 0.0057 (41) | too few spots |
| Thayer's Quest arcade disc B (CAV), player unknown | 6 / 25 / 39 | 3.3 / 35 | 0.77 / 0.95 | 0.21 / 0.32 | — / — | 0.0013 / 0.0055 / 0.011 (49) | too few spots |
| Thayer's Quest arcade copy 1 (CAV), LD-V1000 | 6.8 / 19 / 33 | 3.3 / 25 | 0.79 / 0.89 | 0.28 / 0.52 | — / — | -0.86 / -0.45 / -0.24 (48) | too few spots |
| Thayer's Quest arcade copy 2 (CAV), LD-V1000 | 4.4 / 9.8 / 18 | 1.7 / 27 | 0.74 / 0.86 | 0.19 / 0.31 | — / — | -0.85 / -0.5 / -0.39 (128) | exponential (60) |
| Thayer's Quest Halcyon disc A side 1 (CAV), CLD-V2600 | 7 / 12 / 13 | 1.7 / 3.3 | 0.77 / 0.87 | 0.18 / 0.27 | — / — | -1.3 / -1 / 3.2 (7) | too few spots |
| Thayer's Quest Halcyon disc A side 2 (CAV), CLD-V2600 | 5.6 / 9.7 / 66 | 1.7 / 23 | 0.8 / 1 | 0.19 / 0.27 | 2.2e+02 / 0.1 | -1.7 / -1.5 / -1.2 (42) | too few spots |
| Thayer's Quest Halcyon disc B side 1 (CAV), CLD-V2600 | 7 / 18 / 24 | 3.3 / 12 | 0.84 / 0.87 | 0.2 / 0.31 | 7.9e+02 / 1.3 | -1.6 / -1.1 / 0.3 (35) | too few spots |
| Thayer's Quest Halcyon disc B side 2 (CAV), CLD-V2600 | 5 / 15 / 29 | 1.7 / 18 | 0.78 / 0.95 | 0.17 / 0.5 | — / — | -1.7 / -1.4 / -1.3 (38) | too few spots |
| Thayer's Quest Halcyon disc C side 1 (CAV), CLD-V2600 | 8.5 / 22 / 29 | 3.3 / 52 | 0.89 / 0.95 | 0.21 / 0.27 | — / — | -1.6 / -1.5 / -1.4 (62) | too few spots |
| Thayer's Quest Halcyon disc C side 2 (CAV), CLD-V2600 | 4.4 / 6.2 / 6.7 | 1.7 / 1.7 | 0.97 / 0.98 | 0.16 / 0.19 | — / — | -1 / -0.77 / -0.5 (2) | too few spots |
| Dragon's Lair II rev 2 serial 24A96373 side 1 (CAV), player unknown | 7.3 / 7.9 / 8.1 | 4.2 / 6.7 | 0.75 / 0.8 | 0.25 / 0.29 | — / — | 0.42 / 0.48 / 0.51 (5) | too few spots |
| Dragon's Lair II rev 2 serial 24A96376 side 1 (CAV), player unknown | — / — / — | — / — | — / — | — / — | — / — | — / — / — (0) | too few spots |
| Dragon's Lair II rev 2 serial 24A96378 side 1 (CAV), player unknown | 6.8 / 8.1 / 8.4 | 4.2 / 6.7 | 0.74 / 0.81 | 0.25 / 0.29 | — / — | 0.22 / 0.39 / 0.4 (5) | too few spots |
| Dragon's Lair II rev 2 serial 24A96378 side 2 (CAV), player unknown | 3.9 / 4.8 / 5.8 | 3.3 / 5 | 0.74 / 0.87 | 0.16 / 0.2 | — / — | 2.8 / 4.1 / 5.5 (30) | too few spots |
| Dragon's Lair II rev 2 disc A (CAV), player unknown | — / — / — | — / — | 0.98 / 0.99 | — / — | 1.4e+03 / 2.6 | — / — / — (0) | too few spots |
| Begas Battle (CAV), LD-V4300D Banana1 | 7 / 11 / 21 | 3.3 / 12 | 0.73 / 0.81 | 0.2 / 0.49 | — / — | -1.5 / -1 / -0.49 (23) | too few spots |
| Video Essentials test materials (CAV), player unknown | — / — / — | — / — | — / — | — / — | — / — | — / — / — (0) | too few spots |
| vidtuningfork2, player unknown | — / — / — | — / — | — / — | — / — | — / — | — / — / — (0) | too few spots |
| GGV1001, player unknown | 5.6 / 15 / 16 | 1.7 / 12 | 0.75 / 0.81 | 0.19 / 0.22 | 4.5e+02 / 0.97 | -3 / -1.9 / 0.24 (18) | too few spots |
| Computer Graphics Special side 2 (CAV, NTSC-J), LD-V4300D unit 1 | — / — / — | — / — | — / — | — / — | — / — | — / — / — (0) | too few spots |
| Bambi side 2 (CLV), LD-V4300D unit 1 | — / — / — | — / — | 0.84 / 0.89 | — / — | 8.9e+02 / 1.6 | — / — / — (0) | too few spots |
| Cinderella side 2 (CLV), LD-V4300D unit 1 | — / — / — | — / — | 0.79 / 0.82 | — / — | 7.9e+02 / 1.4 | — / — / — (0) | too few spots |
| Apple Future Worlds side 1 (CAV), player unknown | 7 / 12 / 13 | 1.7 / 6.7 | 0.72 / 0.87 | 0.19 / 0.2 | — / — | -1.3 / -1.2 / -1 (7) | too few spots |
| Space Disc Planets side 1 (CAV, delamination), player unknown | 12 / 16 / 23 | 1.7 / 5 | 0.76 / 0.79 | 0.35 / 0.8 | — / — | -1.1 / -0.96 / -0.83 (33) | too few spots |
| MIT media side 1, player unknown | 10 / 14 / 15 | 4.2 / 10 | 0.76 / 0.87 | 0.18 / 0.22 | — / — | -0.061 / 0.027 / 0.36 (12) | too few spots |
| MIT media side 2, player unknown | 4.5 / 5 / 5.1 | 1.7 / 1.7 | 0.77 / 0.8 | 0.23 / 0.28 | 8.5e+02 / 1.8 | -0.88 / -0.57 / -0.26 (2) | too few spots |
| HE010, player unknown | 6.5 / 6.5 / 6.5 | 3.3 / 3.3 | 0.81 / 0.88 | 0.19 / 0.2 | 7.3e+02 / 1.4 | — / — / — (0) | too few spots |
| Squibnocket excerpt 01, player unknown | 8.2 / 32 / 33 | — / — | 0.77 / 0.97 | 0.26 / 0.55 | 8.7 / 0.065 | — / — / — (0) | too few spots |
| Squibnocket excerpt 02, player unknown | 3.3 / 4.7 / 5.4 | — / — | 0.74 / 0.8 | 0.21 / 0.26 | 8 / 0.26 | — / — / — (0) | too few spots |
| Squibnocket excerpt 03, player unknown | 3 / 4.6 / 4.6 | — / — | 0.77 / 0.79 | 0.17 / 0.39 | — / — | — / — / — (0) | too few spots |
| Squibnocket excerpt 04, player unknown | 3.2 / 5.4 / 6.5 | — / — | 0.74 / 0.81 | 0.2 / 0.36 | — / — | — / — / — (0) | too few spots |
| Squibnocket excerpt 05, player unknown | 3.3 / 5.2 / 7.2 | — / — | 0.73 / 0.77 | 0.19 / 0.27 | — / — | — / — / — (0) | too few spots |
| Squibnocket excerpt 09, player unknown | 2.9 / 2.9 / 2.9 | — / — | 0.75 / 0.75 | 0.14 / 0.14 | — / — | — / — / — (0) | too few spots |
| Squibnocket excerpt 13, player unknown | 9.1 / 11 / 11 | — / — | 0.77 / 0.9 | 0.22 / 0.33 | 5.5 / 0.17 | — / — / — (0) | too few spots |
| Squibnocket excerpt 20, player unknown | 3.6 / 4.6 / 5.3 | — / — | 0.73 / 0.88 | 0.16 / 0.19 | — / — | — / — / — (0) | too few spots |

| Capture | Scratch angle to the track (°) | Width (µm) | Length (µm) | Runs past the excerpt |
|---|---|---|---|---|
| Dragon's Lair 1983 copy 3 (CAV), LD-V1000 | 27.2 | 2.1 | 10.9 | no |
| Space Ace arcade side 1 (CAV), player unknown | 22.7 | 2.4 | 13 | yes |
| Albegas disc A (CAV), player unknown | 30.3 | 2 | 9.91 | no |
| Albegas disc A (CAV), player unknown | 20.1 | 1.6 | 14.6 | no |
| Firefox arcade side 1 (CAV), copy L, player unknown | 23.8 | 2.3 | 12.4 | no |
| Thayer's Quest arcade disc A (CAV), player unknown | 25.4 | 2.3 | 11.7 | no |
| Thayer's Quest arcade copy 2 (CAV), LD-V1000 | 30.6 | 2.2 | 9.82 | no |

| Capture | n | x_min (µm), per excerpt | a·e^(−bx): b, ΔAIC, KS | a/x²: ΔAIC, KS | a·e^(−b√x): b, ΔAIC, KS |
|---|---|---|---|---|---|
| Dragon's Lair 1983 copy 2 (CAV), LD-V1000 | 37 | 1.30–1.92 | 0.248, 0.0, 0.194 | 13.4, 0.351 | 1.38, 2.0, 0.260 |
| Dragon's Lair 1983 copy 3 (CAV), LD-V1000 | 65 | 1.30–2.54 | 0.239, 0.0, 0.174 | 20.2, 0.325 | 1.39, 1.1, 0.237 |
| Dragon's Lair 1983 copy 4 (CAV), player unknown | 30 | 1.91–2.53 | 0.0991, 3.0, 0.181 | 8.6, 0.332 | 0.858, 0.0, 0.102 |
| Dragon's Lair 1983 disc A (CAV), player unknown | 57 | 2.53–2.53 | 0.0738, 0.0, 0.262 | 92.3, 0.578 | 0.642, 19.7, 0.281 |
| Dragon's Lair copy DS1 (CAV), player unknown | 31 | 1.91–2.53 | 0.211, 1.4, 0.165 | 4.7, 0.201 | 1.35, 0.0, 0.131 |
| Dragon's Lair copy DS2 (CAV), player unknown | 52 | 1.91–2.53 | 0.169, 4.4, 0.202 | 11.9, 0.306 | 1.19, 0.0, 0.219 |
| Dragon's Lair copy DS3 (CAV), player unknown | 36 | 1.91–2.53 | 0.26, 0.0, 0.314 | 20.4, 0.363 | 1.45, 7.0, 0.338 |
| Dragon's Lair copy DS4 (CAV), player unknown | 45 | 1.91–2.53 | 0.264, 4.0, 0.205 | 6.8, 0.217 | 1.58, 0.0, 0.190 |
| Dragon's Lair copy DS5 (CAV), player unknown | 60 | 1.81–2.53 | 0.202, 6.8, 0.253 | 10.7, 0.335 | 1.33, 0.0, 0.246 |
| Albegas disc A (CAV), player unknown | 1404 | 1.33–3.07 | 0.283, 0.0, 0.285 | 1073.1, 0.331 | 1.48, 342.1, 0.310 |
| MACH3 disc E (CAV, 3M, rot), player unknown | 3126 | 1.33–3.15 | 0.573, 0.0, 0.305 | 2101.1, 0.285 | 2.29, 611.0, 0.334 |
| Thayer's Quest arcade copy 2 (CAV), LD-V1000 | 60 | 1.30–2.33 | 0.259, 0.0, 0.152 | 26.0, 0.345 | 1.41, 5.4, 0.210 |

Skipped: MIT Aspen map 4, player unknown (standard not locked, format CAV); NASA optics, player unknown (standard NTSC, format unknown).

### Dropouts (HLD open-points plan Task 3.2)

The runs of [Dropouts](#dropouts), against the predictions written before
them. The commands are in `scripts/README.md` ("Dropouts"); the full tables
are in `build/round_trip/results.md`. The comparator's self-check passes on
both standards.

**The capture's level, settled before the runs.** The first run of the pair
refuted the A/B on frames no dropout touches (C3p 1.35°), with untouched
lines changed by a median 0.245 IRE. The S13 first pass had measured the
run's peak-to-peak with its defects in. One deep defect's undershoot set the
gain of the whole run to 0.5409 (−5.3 dB), and the DdD converter's 10 bits
then quantised every line more coarsely. The ideal RF scaled by the same
gain and requantised to 10 bits reproduces it (0.202 IRE, C3p 1.25°);
requantised to 16 bits it gives 0.021 IRE, since ld-decode hardly sees gain.
The level is now measured without the defects (decided with the user; S13
note). A run's RF then differs from the ideal disc's only at its defects, and
a deep defect's transient may clip: 127 samples in the pair.

**The video runs.** Each against the ideal disc at the same radius. *Truth*
is the truth's dropouts a frame. *FA* is false alarms a frame (the
reference's decode marks none on any baseline). *Ends* are those within the
tolerance. *DO4* is the untouched lines' rms against the reference's decode:
median and worst (IRE), and the number over ±1 IRE. *A/B* is over the frames
no dropout touches; *no frames* where a dropout touches every frame, and the
run is judged on DO2 and DO4.

| Run | Truth | Hits | Misses | FA | Ends | DO2 | DO4 | A/B |
|---|---|---|---|---|---|---|---|---|
| The pair (10 per cm²) | 0.08 | 8 | 0 | 0 | 12 of 16 | — | 0.000 / 0.20 / 0 | confirmed |
| `depth_0p5` | 0.98 | 37 | 58 | 0 | 71 of 74 | — | 0.000 / 0.41 / 0 | confirmed |
| `depth_0p75` | 0.98 | 95 | 0 | 0 | 162 of 190 | — | 0.000 / 0.61 / 0 | confirmed |
| `depth_0p9` | 0.98 | 95 | 0 | 0 | 153 of 190 | — | 0.000 / 0.67 / 0 | confirmed |
| `depth_1` | 0.98 | 95 | 0 | 0 | 152 of 190 | **confirmed** | 0.000 / 0.65 / 0 | confirmed |
| `modulation` | 0.98 | 95 | 0 | 0 | 148 of 190 | **confirmed** | 0.000 / 0.69 / 0 | confirmed |
| `size_20` | 1.88 | 182 | 0 | 0 | 202 of 364 | — | 0.000 / 0.24 / 0 | confirmed |
| `size_200` | 3.24 | 314 | 0 | 0.20 | 396 of 628 | — | 0.000 / 0.87 / 0 | no frames |
| `size_950` | 2.00 | 194 | 0 | 0.07 | 194 of 388 | — | 0.000 / 0.42 / 0 | no frames |
| `beyond_bound` | 4.00 | 388 | 0 | 0 | 485 of 776 | — | 0.000 / 0.62 / 0 | no frames |
| `density_1p3` | 0 | — | — | 0 | — | — | 0.000 / 0.00 / 0 | confirmed |
| `density_70` | 0.58 | 56 | 0 | 0 | 85 of 112 | — | 0.000 / 0.23 / 0 | confirmed |
| `density_1400` | 15.2 | 1445 | 25 | 0 | 2515 of 2890 | — | 0.000 / 1.52 / **2** | no frames |
| `density_4600` | 51.7 | 4922 | 91 | 0 | 8604 of 9844 | — | 0.019 / 1.52 / **3** | no frames |
| `scratches_across` | 12.3 | 1133 | 0 | 0 | 1369 of 2266 | — | 0.000 / 0.32 / 0 | no frames |
| `scratches_along` | 2.15 | 209 | 0 | 0 | 209 of 418 | — | 0.000 / 0.60 / 0 | no frames |
| `145mm` | 2.88 | 152 | 127 | 0 | 287 of 304 | — | 0.007 / 0.35 / 0 | confirmed |
| `clv` | 0.96 | 93 | 0 | 0 | 143 of 186 | — | 0.000 / 0.37 / 0 | confirmed |

The cleanest capture's density, 1.3 per cm², put no defect on the 100
frames at 55 mm (about 0.6 cm² of track), so that point measures nothing.

**The audio and EFM disc.** Each against the same disc without defects
(fresh references from the same build). DO5 is the worst residual peak at a
defect over the floor more than 5 ms from every defect, per channel; a
click is 20 dB or more.

| Run | Truth | Hits / misses | DO4 | Video A/B | DO5 (I, II) | Added blocks (bound) | BLER | EF3 | EF5 |
|---|---|---|---|---|---|---|---|---|---|
| Median, 10 per cm² | 0.12 | 35 / 0 | confirmed | confirmed | +17.2, +19.4 dB; no click | 40 (78) | 5.7 × 10⁻⁴ | confirmed | confirmed |
| Dragon's Lair, 160 per cm² | 1.76 | 481 / 44 | confirmed | confirmed | +13.8, +17.8 dB; no click | 520 (1 174) | 7.1 × 10⁻³ | **refuted** | **refuted** |
| MACH3 rot, 3 800 per cm² | 43.1 | 11 607 / 1 244 | **refuted** (9 lines) | no frames | no floor | 11 804 (28 260) | 0.16 | **refuted** | **refuted** |
| Bambi, CLV | 0.29 | 22 / 63 | confirmed | confirmed | +19.4, +18.3 dB; no click | 118 (198) | 1.6 × 10⁻³ | confirmed | **refuted** |

At 3 800 per cm² no audio sample is 5 ms from every defect, so DO5 has no
floor; the worst peaks are −7.4 and −4.8 dBFS. The reference's decode,
measured at the same times, has peaks of up to +19 dB over its floor too.
On the 160 per cm² disc channel II loses 0.93 dB of level and its noise on
silence rises from −63.5 to −56.0 dB; channel I changes by 0.001 dB. On the
rot disc both channels change (AU1 −0.03 and −0.95 dB, AU2 refuted).

**The predictions:**

1. **Confirmed.** DO2 holds on `depth_1` and `modulation`: every one of the
   95 full losses is detected.
2. **Partly refuted.**
   - Hits fall with depth, in a step: every spot of depth 0.75 or more is
     hit, 37 of 95 at 0.5.
   - The middle of a long spot is not detected: ld-decode marks a median
     15 % of each 85 µs spot (`size_950`), its first 12 µs, and 81 % of
     each 16 µs one (`size_200`).
   - The picture does change between the edges. On the unmarked samples
     within a spot, each spot's worst change is a median 40 IRE at 950 µm
     and 16 IRE at 200 µm, with 1–16 % of the carrier left.
   - At 145 mm, 127 of 279 spots are missed. The misses are short
     (median 0.14 µs, against 0.28 µs for the hits) and mostly of depth
     0.7–0.89. ld-decode's picture moves at each (median worst 33 IRE) but
     stays within its −50 to 160 IRE range, so it does not mark them.
3. **Refuted for large defocused defects.** The 1.5–1.6 mm defects beyond
   the bound are 136 µs long (median) at 83–96 % depth, and all 388 are
   hit. ld-decode marks a median 7 % of each, at its start (end error
   −83 µs), and the picture moves under the rest (median worst 29 IRE,
   up to 124 IRE). Their lines' neighbours are unchanged (DO4 confirmed).
   On the Bambi disc's 30–120 µm defocused defects, 63 of 85 dropouts are
   missed, as predicted.
4. **Partly refuted.**
   - Starts are early by a median 0.35 µs on most runs (0.07–0.49 µs), not
     0.2 µs.
   - The worst start is beyond the tolerance at `size_20` (0.84 against
     0.73 µs), and at 1 400 and 4 600 per cm² (2.03 against 0.92 µs), where
     defects lie close together.
   - Ends are late as predicted: by a median 0.35–1.5 µs on spots under
     2 µs, up to 3.7 µs at 2–10 µs, and 11.2 µs on the 85 µs ones, the
     12 µs cap.
5. **Refuted at 1 400 and 4 600 per cm² and on the rot disc,** confirmed
   on every other run (untouched median 0.000–0.007 IRE, worst
   0.20–0.87 IRE).
   Each line over ±1 IRE (1.0–1.5 IRE, 2, 3 and 9 of them) is two or three
   lines from a defect on a sync pulse or burst. ld-decode takes a line's
   length from its neighbours' positions, so a defect that moves one line's
   position re-times the lines either side. DO4's one-line margin is
   narrower than that.
6. **Refuted at `size_200` and `size_950`:** 19 and 7 false alarms, the
   reference's decode none. Each starts 1–6 µs after the end of a defect
   12–20 µs long. On CAV a defect recurs at the same place in successive
   frames, so they come from a few defects.
7. **Confirmed.** The A/B over untouched frames holds on every run that has
   such frames. A dropout touches every frame of `size_200`, `size_950`,
   `beyond_bound`, `density_1400`, `density_4600`, both scratch runs and
   the rot disc.
8. **Refuted.** No defect gives a click at 20 dB, at any density. The worst
   peaks at defects are 14–19 dB over the floor, and the reference's
   decode reaches +19 dB at the same times. Instead, at 160 per cm²,
   channel II loses 0.93 dB and gains 7.5 dB of noise.
9. **Mostly confirmed.**
   - The added blocks are within DO6's bound on every disc. Each defect
     adds 0.84–1.2 blocks, so not every defect errs a block.
   - BLER is 5.7 × 10⁻⁴ at the median density (predicted about 10⁻³), and
     7.1 × 10⁻³ at 160 per cm² (about 10⁻²).
   - At 3 800 per cm² it is 0.16 (predicted 0.2–0.3), beyond §13.1.6, and
     EF3 is refuted, as predicted.
   - Not predicted: EF3 is also refuted at 160 per cm², where ld-decode's
     EFM inserts 2 448 and deletes 2 272 t-values (clock slips at defects),
     and EF5 is refuted from Bambi up. Subcode Q has only a CRC, so any
     errored block in a section's subcode fails it.
   - The Bambi run has 0.29 dropouts a frame in its truth, not the 0.92 it
     was set for: 1.6 × 10⁻³, against the predicted 5 × 10⁻³ at 0.92.
10. **Confirmed; P3 narrowed.** Across the four discs each dropout adds
    about one block, so the model's BLER is about 4 × 10⁻³ per dropout a
    frame (245 blocks a frame). At the captures' rates that gives:
    - Bambi (0.92 a frame): 4 × 10⁻³, inside its 1.0–14 × 10⁻³;
    - Dolby (0.23): 1 × 10⁻³, against its 1.1–1.8 × 10⁻²;
    - Cinderella (0.011): 4 × 10⁻⁵, against 2.5 × 10⁻³;
    - the Highlander opening (0.032): 1.3 × 10⁻⁴, against 7.0 × 10⁻².

    Defects at the survey's rates account for Bambi's BLER and not the
    others'. Their errors come from something else: the player, or defects
    shallower than the survey's 0.2 threshold.

The discrepancies are in [ld-decode findings](ld-decode-findings.md#dropouts).

### The time-base spectrum (HLD open-points plan Task 4.1)

`scripts/timebase_spectrum.py`, extended for this task with each
harmonic's phase and the residual's spectral density, on 96 NTSC
excerpts and GGV1011's 18 (in the [PAL metrics](pal-round-trip-metrics.md#the-time-base-spectrum-hld-open-points-plan-task-41)).
The excerpts are those of Task 4.4 of the outliers plan, GGV1069's
nine radii on five players, and new CLV excerpts:
- Bambi side 2 and Cinderella's two sides (LD-V4300D unit 1);
- The Great Pyramid (LD-V4300D Banana1);
- vidtuningfork2 and five Squibnocket excerpts (players unknown).

Three excerpts at the start of a disc did not lock (rotation found at
5 Hz or residual over 10 µs) and are left out. Reports are in
`build/timebase_spectrum/`.

On CAV each harmonic's phase is measured from frame line 1, a fixed angle
of the disc. The fundamental is fitted over the radii as a complex sum:
an eccentricity e, read as `2e/v`, plus a part that does not depend on
radius. On CLV, which has no fixed frame angle, its magnitude is fitted
against 1/f_rot.

**Prediction (the plan's, written before the runs).** R9: the CLV
once-around error is an eccentricity plus a spindle-speed error at the
rotation rate.
- A relative speed error δ at f_rot gives a time-base error of
  δ/(π·f_rot) p-p, so it does not depend on radius on CAV and grows with
  r on CLV (f_rot = v/2πr).
- An eccentricity gives 2e/v, which falls with r on CAV and is fixed on
  CLV.

**Result, CAV** (two or more radii; e and the fixed-rate part with their
angle from frame line 1):

| Capture | Radii (mm) | Once-around (µs p-p) | e | Fixed-rate part (µs p-p, δ) | 2nd harmonic (µs p-p) | 2nd: fit residual, constant → linear in r (µs) | 3rd–10th (µs p-p) | 0.5–30 Hz (ns rms) | α | Offset (ppm) |
|---|---|---|---|---|---|---|---|---|---|---|
| GGV1069, LD-V4300D unit 1, 2019 | 56–96 | 12.37 → 6.75 | 74.1 µm at −80° | 3.82 at 157° (3.6 × 10⁻⁴) | 0.25 → 0.62 | 0.122 → 0.020 | ≤ 0.25 | 68–113 | 1.9 | −3.8 to −2.9 |
| GGV1069, LD-V4300D unit 1, 2020 | 60–96 | 10.64 → 6.97 | 61.5 µm at −104° | 4.10 at 153° (3.9 × 10⁻⁴) | 0.32 → 0.44 | 0.049 → 0.017 | ≤ 0.22 | 26–42 | 1.6 | −5.3 to −4.4 |
| GGV1069, LD-V4300D unit 1, 2025 | 56–96 | 7.30 → 4.33 | 46.4 µm at −88° | 4.30 at 148° (4.0 × 10⁻⁴) | 0.23 → 0.42 | 0.077 → 0.023 | ≤ 0.25 | 37–58 | 1.4 | +2.8 to +3.1 |
| GGV1069, LD-V4400 | 60–96 | 8.42 → 4.39 | 64.7 µm at −93° | 3.75 at 119° (3.5 × 10⁻⁴) | 0.44 → 0.72 | 0.099 → 0.027 | ≤ 0.21 | 42–62 | 2.1 | +1.1 to +1.3 |
| GGV1069, CLD-V2800 | 56–96 | 15.25 → 9.69 | 71.3 µm at −99° | 2.28 at −128° (2.1 × 10⁻⁴) | 0.62 → 0.55 | 0.062 → 0.030 | ≤ 0.57 | 24–57 | 0.7 | +2.8 to +4.1 |
| National Gallery of Art side 1, LD-V4300D unit 1 | 58–88 | 7.54 → 5.81 | 34.5 µm at 177° | 3.98 at 88° (3.7 × 10⁻⁴) | 0.94 → 0.36 | — | ≤ 0.44 | 166–180 | 2.1 | −1.6 |
| Super Don Quix-ote, LD-V4300D Banana1 | 57–121 | 8.78 → 3.64 | 53.0 µm | 1.16 (1.1 × 10⁻⁴) | 0.20 → 0.38 | — | ≤ 0.19 | 194–709 | 2.4 | +6.0 |
| Super Don Quix-ote, CLD-V2600 | 57–121 | 12.24 → 6.60 | 58.9 µm | 1.88 (1.8 × 10⁻⁴) | 0.21 → 0.50 | — | ≤ 0.11 | 136–333 | 1.7 | +1.5 |
| Pyramid Patrol, LD-V4300D Banana1 | 57–127 | 6.92 → 4.55 | 24.5 µm | 2.79 (2.6 × 10⁻⁴) | 0.29 → 0.39 | — | ≤ 0.15 | 178–214 | 2.9 | +5.6 |
| Pyramid Patrol, SolidSnake | 58–128 | 3.10 → 1.33 | 17.7 µm | 0.33 (3 × 10⁻⁵) | 0.12 → 0.07 | — | ≤ 0.07 | 157–172 | 2.4 | −6.7 |
| Time Traveler disc B, LD-V8000 | 58–141 | 12.78 → 5.31 | 69.0 µm | 0.26 (2.5 × 10⁻⁵) | 0.16 → 0.14 | — | ≤ 0.08 | 281–456 | 2.6 | −6.1 to −3.1 |
| GGV1001, player unknown | 56–71 | 9.54 → 7.85 | 42.7 µm | 1.70 (1.6 × 10⁻⁴) | 0.83 → 0.74 | — | ≤ 0.38 | 68–226 | 1.4 | +1.2 |
| Video Essentials, player unknown | 105–119 | 3.12 → 3.40 | 39.3 µm | 6.24 (5.9 × 10⁻⁴) | 0.59 → 0.56 | — | ≤ 0.35 | 58–69 | 2.2 | +3.2 |

**Result, CLV** (the fundamental against 1/f_rot):

| Capture | Radii (mm) | Once-around (µs p-p) | e alone: residual (µs) | e and δ: residual (µs) | δ |
|---|---|---|---|---|---|
| Bambi side 1, LD-V4300D unit 1 | 58–124 (5) | 3.96 → 6.74 | 1.02 | 0.009 | 2.8 × 10⁻⁴ |
| Bambi side 2, LD-V4300D unit 1 | 58–111 (3) | 3.80 → 5.44 | 0.76 | 0.32 | 1.7 × 10⁻⁴ |
| Cinderella side 1, LD-V4300D unit 1 | 58–128 (3) | 9.40 → 16.33 | 2.84 | 0.000 | 6.7 × 10⁻⁴ |
| Cinderella side 2, LD-V4300D unit 1 | 58–111 (3) | 2.78 → 5.78 | 1.23 | 0.027 | 2.9 × 10⁻⁴ |
| The Great Pyramid, LD-V4300D Banana1 | 59–63 (2) | 8.58 → 8.85 | 0.13 | 0.000 | 3.9 × 10⁻⁴ |
| Squibnocket, player unknown | 58–102 (5) | 14.52 → 15.61 | 0.45 | 0.14 | ≥ 1.8 × 10⁻⁴ |
| vidtuningfork2, player unknown | 58–128 (5) | 7.40 → 6.92 | 0.22 | 0.22 | 0 |

δ is the speed error's amplitude, fitted with an angle between it and the
eccentricity. On Squibnocket the bound is the in-phase fit.

- **R9: confirmed on three of four players, as a speed error at the
  rotation rate.**
  - Eccentricity alone leaves 0.45–2.8 µs on every CLV disc read by
    LD-V4300D unit 1 and on Squibnocket. With the speed error added,
    Bambi side 1's five radii leave 0.009 µs.
  - On LD-V4300D unit 1 the four CLV sides give δ = 1.7–6.7 × 10⁻⁴.
  - On CAV the same term is the fixed-rate part, and on this player it is
    3.6–4.0 × 10⁻⁴ (GGV1069 three times, National Gallery of Art). So the
    CAV fixed-rate part of the outliers plan's Task 4.4 and R9 are one
    term.
  - vidtuningfork2's player has none (δ = 0 within 0.22 µs), so it is not
    a property of CLV.
- **Where the speed error comes from is not settled.**
  - On GGV1069 its angle on the disc is 148–157° in three clampings on one
    player, years apart. A spindle term would turn with each clamping.
  - It differs on other players: 119° on the LD-V4400, −128° on the
    CLD-V2800.
  - A once-around speed error cut into the disc, which each player's
    spindle servo follows in part, would give both observations. The next
    candidate is the same CLV disc on a second player.
- **The 2nd harmonic rises with radius on most CAV captures.**
  - On GGV1069's nine radii it rises in four of five captures (LD-V4300D
    unit 1 three times, LD-V4400) and is nearly flat on the CLD-V2800.
    Linear in r, its complex fit leaves 0.017–0.030 µs, against
    0.05–0.12 µs for a constant.
  - Of the eight two-radius captures it rises on three (Super Don Quix-ote
    twice, Pyramid Patrol on Banana1), holds on two and falls on three.
  - PAL-R5 is discussed in
    [the PAL metrics](pal-round-trip-metrics.md#the-time-base-spectrum-hld-open-points-plan-task-41).
- **Harmonics 3–10** are ≤ 0.69 µs p-p on every capture.
- **The wander's spectrum.**
  - The density in 1–32 Hz falls as f^−α, with α 0.7–3.3 (median 2.1).
  - It holds 24–1400 ns rms in 0.5–30 Hz.
  - Above 30 Hz the bands are as the outliers plan's Task 4.4 recorded
    them.
  - Two excerpts of one disc and player can differ by 10× (Bambi side 1
    f33000 and f33211: 264 and 28 ns rms), so the wander is a range per
    player, not a value.
- **Period offset and drift.**
  - Within one capture the offset is constant to 1.5 ppm. Across captures
    it is −6.8 to +8.0 ppm (spindle and capture clock together).
  - The drift over an excerpt is ≤ 1 ppm/s on all but four excerpts. Those
    are within 25 frames of a seek or of the disc's start: vidtuningfork2
    f10000 at 24.5 ppm/s, Video Essentials, GGV1001 and Time Traveler at
    2.3–5.0 ppm/s.

### Player profiles (HLD open-points plan Task 4.4)

A profile is the `playback_mechanics.time_base` block fitted to one
player's captures. It is checked on captures it was not fitted to. The
eccentricity belongs to a disc and its clamping, not to the player, so it
is fitted alongside the profile but is not part of it.

**What a profile holds, and how it is fitted.**
- **The speed error δ at the rotation rate.** On CAV it is the fixed-rate
  part of the fundamental's complex fit, δ = π·f_rot·B. On CLV it is the
  quadrature fit against 1/f_rot. The keys are order 1 with
  `us_pp` = δ/(π·f_rot) on CAV. On CLV they are `us_pp` = 2δ·55 mm/v and
  `us_pp_per_mm` = 2δ/v, linear through r = 0. The angle is kept only for
  the disc it was fitted on.
- **The 2nd harmonic.** An amplitude linear in r with a fixed phase,
  fitted to the complex values. This is the form the keys can carry.
- **Orders 3–10.** The mean amplitude per order over the fitted excerpts.
- **The wander.** The median 0.5–30 Hz rms and the median slope α.
- **The speed offset.** The mean period offset. The drift is left at 0,
  since away from seeks it is below 1 ppm/s.

**Held-out sets.**
- LD-V4300D unit 1: fitted on GGV1069 2019 (nine radii). Held out on
  three sets:
  - GGV1069 2020 and 2025, the same disc in other clampings and years;
  - National Gallery of Art sides 1 and 2, another CAV disc;
  - Bambi and Cinderella, two sides each, CLV.
- LD-V4400 and CLD-V2800: one GGV1069 capture each. Fitted on alternate
  radii (the 1st, 3rd, … in radius order) and held out on the rest.
- LD-V4300D Banana1: fitted on Super Don Quix-ote. Held out on Pyramid
  Patrol (CAV) and The Great Pyramid (CLV, the speed error not fitted:
  its two radii are 4 mm apart).
- GGV1011's player: in the
  [PAL metrics](pal-round-trip-metrics.md#player-profile-hld-open-points-plan-task-44).

The CLD-V2600, SolidSnake and LD-V8000 have one two-radius capture each,
too little to hold any out.

**Criteria (written before the checks).** A component is calibrated for a
player when it passes on every held-out set:
- δ within ±30 % of the profile's; on the same disc, its angle within
  ±20°;
- the 2nd harmonic:
  - on the same disc, the complex difference over the held-out radii is
    at most 0.10 µs p-p rms;
  - on another disc, where its phase is not comparable, the difference of
    magnitudes is at most 0.15 µs p-p rms;
- orders 3–10, their root sum of squares: the held-out median within a
  factor of 2;
- the wander: the 0.5–30 Hz rms within a factor of 2, and α within ±0.75
  (medians);
- the speed offset within ±2 ppm (mean).

**Expectation, from Task 4.1's tables.**
- The held-out radii on one capture pass every component.
- On LD-V4300D unit 1:
  - δ passes on GGV1069's other clampings and on National Gallery side 1.
    It fails on National Gallery side 2 (0.70 µs, against 3.8 µs) and on
    Cinderella side 1 (6.7 × 10⁻⁴).
  - The wander fails on some other discs, since one disc and player
    already spans 10×.
- On Banana1, δ fails: 1.16 µs on Super Don Quix-ote against 2.79 µs on
  Pyramid Patrol.

**Profiles.** In keys at NTSC CAV's rotation rate. Phases are from frame
line 1 of the fitted disc. Orders below 0.02 µs are left out. The
eccentricity is the fitted disc's.

| Player | Order 1 (µs p-p, δ) | Order 2 (µs p-p at 55 mm, per mm) | Orders 3–10 (µs p-p) | Wander (ns rms, α) | Offset (ppm) | e (µm) |
|--------|---------------------|-----------------------------------|----------------------|--------------------|--------------|--------|
| LD-V4300D unit 1 | 3.82 at 67° (3.60 × 10⁻⁴) | 0.273 + 0.0092 at −24° | 0.084, 0.100, 0.186, 0.038, 0.029 | 85, 1.95 | −3.4 | 74.1 |
| LD-V4400 | 3.50 at 29° (3.29 × 10⁻⁴) | 0.418 + 0.0088 at 225° | 0.034, 0.125, 0.143, —, 0.036, 0.022 | 49, 2.13 | +1.2 | 63.2 |
| CLD-V2800 | 2.41 at −215° (2.27 × 10⁻⁴) | 0.617 − 0.0021 at −6° | 0.456, 0.309, 0.096, 0.133, 0.104, 0.021 | 28, 0.59 | +3.3 | 69.6 |
| LD-V4300D Banana1 | 1.16 at −62° (1.09 × 10⁻⁴) | 0.153 + 0.0034 at −13° | 0.123, 0.031, 0.038, —, 0.020 | 452, 2.41 | +6.0 | 53.0 |

The 2nd harmonic's fixed-phase form leaves 0.023–0.061 µs rms on the
fitted radii, against 0.017–0.030 µs for the complex linear fit of
Task 4.1, whose phase turns with radius.

**Result** (✓ within the criterion, ✗ outside it):

| Player | Held out | δ | 2nd harmonic (µs rms) | Orders 3–10 | Wander (ns) | α | Offset (ppm) |
|--------|----------|---|-----------------------|-------------|-------------|---|--------------|
| LD-V4300D unit 1 | GGV1069 2020 | +7 %, −4° ✓ | 0.152 ✗ | ×1.18 ✓ | 34 (×0.40) ✗ | 1.58 ✓ | −4.8 ✓ |
| | GGV1069 2025 | +13 %, −9° ✓ | 0.179 ✗ | ×0.91 ✓ | 43 (×0.50) ✓ | 1.40 ✓ | +3.0 ✗ |
| | National Gallery side 1 | +4 % ✓ | 0.478 ✗ | ×1.67 ✓ | 173 (×2.03) ✗ | 2.11 ✓ | −1.5 ✓ |
| | National Gallery side 2 | −82 % ✗ | 0.069 ✓ | ×2.02 ✗ | 1214 (×14) ✗ | 0.70 ✗ | −1.3 ✗ |
| | Bambi side 1 | −23 % ✓ | 0.234 ✗ | ×1.15 ✓ | 217 (×2.6) ✗ | 3.32 ✗ | +3.9 ✗ |
| | Bambi side 2 | −54 % ✗ | 0.507 ✗ | ×0.95 ✓ | 251 (×2.9) ✗ | 3.10 ✗ | +3.9 ✗ |
| | Cinderella side 1 | +86 % ✗ | 0.255 ✗ | ×1.14 ✓ | 282 (×3.3) ✗ | 2.49 ✓ | +1.9 ✗ |
| | Cinderella side 2 | −19 % ✓ | 0.397 ✗ | ×0.99 ✓ | 235 (×2.8) ✗ | 2.97 ✗ | +3.6 ✗ |
| LD-V4400 | GGV1069, other radii | +17 %, 0° ✓ | 0.050 ✓ | ×1.03 ✓ | 47 (×0.98) ✓ | 2.10 ✓ | +1.2 ✓ |
| CLD-V2800 | GGV1069, other radii | −17 %, −14° ✓ | 0.040 ✓ | ×1.04 ✓ | 30 (×1.08) ✓ | 0.72 ✓ | +3.1 ✓ |
| LD-V4300D Banana1 | Pyramid Patrol | +141 % ✗ | 0.091 ✓ | ×1.05 ✓ | 196 (×0.43) ✗ | 2.90 ✓ | +5.6 ✓ |
| | The Great Pyramid | — | 0.058 ✓ | ×2.13 ✗ | 1337 (×3.0) ✗ | 1.82 ✓ | +7.8 ✓ |

Reports are in `build/timebase_spectrum/profiles/`.

- **On one capture, a profile holds over radius.** The LD-V4400's and
  CLD-V2800's profiles pass every component on the radii they were not
  fitted to. That is a check of the model's form in radius, not of the
  player: the disc and clamping are the same.
- **Across discs and clampings, no component holds on every set.** The
  results match the expectation, with three exceptions it did not
  foresee:
  - **The 2nd harmonic fails on GGV1069's other clampings** (0.15 and
    0.18 µs rms), as well as on the other discs. Task 4.1's complex fits
    show why: the slope per mm is 0.0039 in 2020 and 0.0057 in 2025,
    against 0.0092 in 2019. So the 2nd harmonic depends on the clamping,
    as the eccentricity does.
  - **δ also fails on Bambi side 2** (−54 %).
  - **The offset moves by 6.4 ppm between GGV1069's 2019 and 2025
    captures,** and the CLV captures sit 5–7 ppm from the profile. The
    offset includes the capture's 50 MHz clock (register
    `S13.sample_rate`), which is not the player's.
- **What does hold per player:**
  - On the same disc in other clampings, δ and its angle (LD-V4300D
    unit 1: +7 % and +13 %, within 9°).
  - Orders 3–10 to within ×2 on seven of LD-V4300D unit 1's eight sets and one
    of Banana1's two.
  - α on the CAV discs.

  So every profile is `declared`. LD-V4400's and CLD-V2800's pass only on
  their own capture, so they are not `calibrated` either. They are used in
  the round trip (Task 4.5) as examples of real players' spectra, not as
  models of those players.

### Round trip with player profiles (HLD open-points plan Task 4.5)

Each run adds one profile's `time_base` block to a baseline. The
eccentricity is left at 0, so the runs add only what the earlier sweeps did
not have. The runs:
- LD-V4300D unit 1 and the CLD-V2800 at 55 mm, at 145 mm and on CLV
  (10.1 m/s, order 1 in its CLV form);
- the LD-V4400 and Banana1 at 55 mm;
- the CLD-V2800 with its disc's 69.6 µm eccentricity at 55 mm. This is the
  worst NTSC excerpt of the outliers plan (15.51 µs weighted there; the
  validator's total is 16.17 µs, with `allow_out_of_tolerance`);
- LD-V4300D unit 1 at 145 mm, which also passes the limit (4.36 µs
  against 4.0 µs);
- Phase 3's `sweep_dropouts_density_70` with LD-V4300D unit 1's profile
  (`sweep_time_base_profile_dropouts`). It is judged against the profile
  run without defects (`v4300d`), so its A/B and DO4 measure the dropouts
  alone.

The names are `sweep_time_base_profile_<player>[_145mm|_clv|_eccentric]`.

**Prediction (written before the runs).** The sinusoid sweeps of
Task 8.5 put 9.9 µs p-p at 30 Hz and 0.62 µs at 120 Hz through ld-decode
with no mean change beyond 0.2 % or 0.5 ns. The profiles are smaller at
every frequency above the rotation rate, except the wander and the speed
offset. The wander is at most 452 ns rms (Banana1), below 30 Hz. The
offset is at most 6 ppm, 21 Hz on the colour subcarrier, which the burst
lock follows. So:
1. **Every profile run is confirmed on its means.**
   - C1 and F3g change by at most 0.2 %, F1 by at most 0.05 dB and F3d by
     at most 0.5 ns.
   - C2's mean changes by at most 0.2°, and the levels by at most
     0.05 IRE.
   - Every VBI code is unchanged.
   - The A/B verdict is refuted, if at all, only by single-frame C3p or
     C3a changes of U4's size (C3p ≤ 1.6°).
2. **U4 does not move.**
   - The single-frame C3p and C3a changes stay within the range of the
     sinusoid sweeps (C3p 1.0–1.5°).
   - The mean C3p change stays below 0.2°.
3. **The eccentric CLD-V2800 run is as `sweep_eccentricity_90`:** confirmed
   on its means, with C3p ≈ 1° in one frame.
4. **Dropout detection does not change.** The comparator's tolerance
   carries the time-base error, and the truth is in playback time. Against
   `density_70`:
   - hits, misses and false alarms are the same (56, 0, 0);
   - ends within the tolerance change by at most 5 of 112;
   - DO4's worst stays below 0.3 IRE.

**Results** (`build/round_trip_profiles`; commands in `scripts/README.md`,
"Time-base profiles"). Means and the largest single-frame change, as in
the A/B table above. "C2" and "C3p" are mean changes in degrees.

| Run | Against | A/B verdict | Refuted (mean / largest frame change) | C1 % | F1 3.58 dB | F3g % | F3d ns | C2 ° | C3p ° | RF SHA-256 (first 16) |
|---|---|---|---|---|---|---|---|---|---|---|
| `v4300d` | cav_inner | confirmed | — | +0.00 | +0.00 | -0.05 | +0.3 | +0.00 | -0.04 | `32050b3c05213481` |
| `v4300d_145mm` | cav_outer | confirmed | — | +0.03 | +0.00 | +0.05 | -0.0 | +0.02 | +0.07 | `0147b9cc0a7ec84e` |
| `v4300d_clv` | clv | refuted | C3p +0.03 / +1.30 | +0.01 | -0.00 | +0.09 | +0.1 | +0.00 | +0.03 | `3a85e5778d659e7e` |
| `v4400` | cav_inner | refuted | C3p -0.10 / -1.21 | -0.01 | +0.00 | -0.06 | +0.1 | -0.07 | -0.10 | `9f6fb5e0f426d4e3` |
| `v2800` | cav_inner | refuted | C3p +0.13 / +1.18 | -0.04 | -0.00 | -0.05 | -0.2 | +0.20 | +0.13 | `b525bbabea9d1a9b` |
| `v2800_145mm` | cav_outer | confirmed | — | +0.03 | -0.00 | +0.00 | -0.0 | +0.07 | +0.06 | `9f5c9def80b719a2` |
| `v2800_clv` | clv | refuted | C3a +0.02 / -2.94; C3p +0.01 / +1.14 | +0.01 | +0.00 | -0.01 | +0.0 | +0.05 | +0.01 | `0d423cc29251b976` |
| `banana1` | cav_inner | confirmed | — | +0.03 | +0.00 | +0.04 | +0.1 | -0.08 | -0.11 | `de078fa101b4cdb2` |
| `v2800_eccentric` | cav_inner | refuted | C3p +0.05 / -1.05 | -0.03 | +0.02 | -0.24 | +0.4 | +0.15 | +0.05 | `790958c722998928` |
| `dropouts` | v4300d | confirmed | — | +0.00 | +0.00 | +0.00 | +0.0 | +0.00 | +0.00 | `51c4af0ea7c129a2` |

Run names drop the `sweep_time_base_profile_` prefix. Every level changed by
at most 0.22 IRE in any frame, F1 by at most 0.03 dB on average at any
frequency, and every VBI code is unchanged.

**Against the predictions.**
1. **Confirmed, apart from one F3g mean.**
   - C1 changes by at most 0.04 %, F1 by at most 0.03 dB, F3d by at most
     0.4 ns, C2 by at most 0.20° and the levels by at most 0.01 IRE, all
     on average. VBI codes are unchanged.
   - F3g changes by at most 0.09 % on average in every run except the
     eccentric CLD-V2800, which gives −0.24 %. That run carries 69.6 µm of
     eccentricity beside the profile, and `sweep_eccentricity_90` gave the
     same −0.24 % alone. So the eccentricity explains the F3g change, not
     the profile, but the prediction's 0.2 % bound did not allow for it.
   - The five refuted verdicts all come from single frames of C3p
     (1.05–1.30°) and, in one run, C3a (−2.94 %). These are within U4's
     A/B scatter (up to 1.8° and 5 %).
2. **Confirmed: U4 does not move.** The largest single-frame C3p change is
   1.30°, within the sinusoid sweeps' 1.0–1.5°. The largest mean C3p
   change is 0.13°, below the 0.2° bound.
3. **Confirmed.** The eccentric CLD-V2800 run is confirmed on its means.
   Its only refuted row is C3p, at −1.05° in one frame, as in
   `sweep_eccentricity_90` (+1.02°).
4. **Refuted on DO4, confirmed otherwise.**
   - Hits, misses and false alarms are 56, 0 and 0, as in `density_70`.
   - 86 of 112 ends are within the tolerance, against 85.
   - DO4's worst untouched line is 0.363 IRE, above the predicted 0.3
     (`density_70`: 0.228). The median untouched line is 0.173 IRE, where
     `density_70` gave 0.000.
   - DO4 compares the run's decode with the ideal disc's. The profile run
     without dropouts (`v4300d`), compared in the same way on the same
     lines, gives the same median (0.173), the same worst (0.363) and the
     same worst line (frame 60, line 509). So the excess comes from the
     time-base profile, not from the dropouts: ld-decode resamples each
     line at a slightly different phase, which changes every line by about
     0.17 IRE rms while leaving the means unchanged.
   - Against the profile run instead of the ideal disc, the dropout run's
     worst untouched line is 0.250 IRE (frame 61, line 379), with a median
     of 0.000. That is within 0.03 IRE of `density_70`.
   - The prediction did not allow for the control's reference lacking the
     profile. DO4 stays confirmed against its 1 IRE threshold either way.
   - The run is therefore judged against `v4300d`, for the A/B and DO4:
     every A/B mean over the untouched frames is 0.00, and DO4's worst is
     the 0.250 IRE above.

### Playback events (playback-events plan Task 2.2)

`round_trip.py --baselines cav_inner clv --playback` on the ideal discs
(`build/round_trip_playback/results.md`), with the method and predictions
of [Playback events](#playback-events). Each run's reference is its
forward read; the J2 verdicts are against it.

**Time.** The plan estimated an hour or two for about 30 runs. All 23 runs
with the two baselines took 37 min 57 s (peak 1.21 GB). Re-judging from the
decodes (`--reuse`) takes 1 min 26 s.

**The trial run.** A first run, with the baselines and `still` only, took
12 min 1 s (peak 1.02 GB). Its comparator check failed: the field it
removed was inside the 40 fields every run reads before its events,
where J1 does not judge. The check now removes the middle frame. The
trial also showed ld-decode's chroma DG servo changing once, about 15
frames after the decode's start, with the chroma phase 2.5–3° apart
before it; the 40 fields cover it ([Test material](#test-material_2)).

| Run | J1 paired | J2 | J3 (lines) | J4 | Verdict |
|-----|-----------|----|-----------|----|---------|
| `still` | 88 of 88 | confirmed | 1 at each of 20 splices | confirmed | confirmed |
| `step_forward` | 86 of 86 | confirmed | 0–1 | confirmed | confirmed |
| `step_back` | 86 of 86 | C3p, 1 field (+1.08°) | 0–1 | confirmed | refuted |
| `slow_half` | 86 of 86 | C3p, 1 field (−1.20°) | 0–1 | confirmed | refuted |
| `fast_3` | 66 of 66 | confirmed | 0–5 | confirmed | confirmed |
| `reverse_1` | 88 of 88 | C3p, 1 field (−1.01°) | 0–1 | confirmed | refuted |
| `random_start` | 60 of 60 | not judged (no splice) | — | confirmed | confirmed |
| `picture_stop` | 60 of 60 | confirmed | 0 | confirmed | confirmed |
| `skip_forward` | 85 of 85 | C3p, 1 field (−1.39°) | 0 | confirmed | refuted |
| `skip_back` | 85 of 85 | C3p, 1 field (−1.39°) | 0 | confirmed | refuted |
| `sticking` | 76 of 76 | confirmed | 0 | confirmed | confirmed |
| `clv_skip_forward` | 87 of 87 | C3p, 3 fields (−1.30°) | 45, at its own number | confirmed | refuted |
| `clv_skip_back` | 85 of 85 | C3p, 2 fields (+1.30°) | 2, in sequence | confirmed | refuted |
| `clv_sticking` | 76 of 76 | C3p, 4 fields (±1.11°) | 2 at each, at its own number | confirmed | refuted |
| `lead_in`, `lead_out` | 42 of 42 | not judged | — | confirmed | confirmed |
| `clv_lead_in`, `clv_lead_out` | 42 of 42 | not judged | — | confirmed | confirmed |
| `audio_skips` | 92 of 92 | C2 3, C3a 7, C3p 14 fields (up to +3.32°) | 0 | confirmed | refuted |

No run invents a field, and every lead-in, lead-out, picture stop and
chapter code is read (J4).

**J5** (`audio_skips`): every segment's gain is within −0.008 to
+0.006 dB of AU1's. One delay of +0.9 to +1.7 samples fits every segment,
with ld-decode's negative polarity. The residual is −40.6 to −31.8 dB,
flagged against −60 dB; segment 0, a forward read, has the same, which is
A2's distortion and noise. The clicks at the splices stand 21.8–47.5 dB
above the residual.

**J6** (`audio_skips`): all 6 segments are found. BLER is 1.17 × 10⁻³
over 10 285 blocks, and all 12 erroneous blocks lie in the run-ins (7)
and run-outs (5). decode-orc's PCM is identical in 25 604 samples, with 44
sections left out. EF5 (reported) is refuted: 9 sections out of order,
at the still frame and the jumps back, and 12 missing, at the splices.

**The reference demodulator** is refuted on C2 and C3p, as on its own
forward baseline (P6), and confirmed on the CLV lead runs.

**The predictions.**

1. J1 on CAV: **confirmed**, every run.
2. J1 on CLV, and at most one decoded field per spliced field:
   **confirmed**.
3. J2: **refuted** on 7 runs and `audio_skips`, by C3p alone on 1–4
   fields of 50–90 (C2 and C3a also on `audio_skips`). Noise class (below).
4. J3: **refuted** for commanded jumps (0 lines predicted): line 1 of the
   field after the jump differs, so most splices take 1 line, and one of
   `fast_3`'s 5. Unintended jumps on CAV: **confirmed** (0 lines). CLV:
   2 lines back, as predicted, but 45 forward (below).
5. J4: **confirmed**, every run.
6. The decoder's start: **confirmed**. Every run's first 4 reads are not
   in the decode, `random_start`'s 3 (its first is partial).
7. J5: gains **confirmed**; the residual below −60 dB **refuted**, as on
   every forward read (A2). The clicks are as predicted.
8. J6: **confirmed**. BLER is 0 outside the run-ins and run-outs, and the
   PCM is identical.
9. The reference demodulator within every threshold: **refuted**, on its
   own forward baseline's C2 and C3p.

**Triage.**

- **J2's C3p (Noise).** The fields outside ±1° scatter about 0: every
  run's mean is within 0.26°. Reads of the same field at the same
  sampling-grid phase decode identically. A jump moves that phase by a
  fraction of a sample (a field is 667 333⅓ samples at 40 MHz), and the
  RF of the same field, shifted by that fraction, matches to −52 to
  −56 dB, the 10-bit quantisation. `random_start`, which has no jump but
  starts at another phase, scatters as much against the baseline: C3p
  rms 0.40°, against 0.32–0.50° on the runs with jumps. So these are
  the decode's noise at a new grid phase, not the splice. The threshold
  is kept and the verdicts stay refuted. On `audio_skips` the 3–4° fields
  of frames 120–123 come before the first splice and are not judged.
  They are where the two decodes' servo changes fall at different disc
  frames, 15 frames after each one's start. After the splice, one field
  reaches 3.3°.
- **Line 1 after a commanded jump (Unattributed).** On some frames
  (58 and 62 of `step_forward`) line 1 differs from the forward read's
  by 1.2–2.1 IRE rms, at its first samples, against 0.2 IRE on other
  lines. The splice is in the field blanking, so the RF of line 1 is the
  forward read's. [ld-decode findings](ld-decode-findings.md#p2-line-1-after-a-commanded-jump).
- **CLV recovery (Decoder characteristic).** After a jump forward on CLV,
  ld-decode places each line at its own number in the picture, filling
  about 47 lines, rather than carrying them on in sequence; after a jump
  back it carries them on. [ld-decode findings](ld-decode-findings.md#p1-lines-after-a-jump-on-clv).
- **`picture_stop`'s J3 "field not in the decode"**: the last splice's
  field is after the decode's end (2 reads after the last pair), not a
  recovery.

**Measurement fixes**, each found by these runs and checked by the
comparator's own check:

- J3 compared each line only in sequence; on CLV ld-decode also places
  lines at their own numbers, and both now count.
- J2 reported "no data" on a run without a splice; it is not judged
  there.
- The reference demodulator's programme test was per field, and NTSC's
  field 2 carries no biphase code, so every field 2 was left out. It is
  per frame.
- J5 found each segment's delay alone; the 1 kHz tone repeats every 48
  samples, so the delays and polarities were ambiguous. One delay for the
  decode, from the sum over segments, is found now.
- J6 compared decode-orc's PCM next to the splices, where 1 464 samples
  differed. The sections either side of each segment's first and last Q
  address, and the decode's end, are left out now.
- ld-decode stops at the first lead-out frame unless given
  `--ignoreleadout` (its `--help`), so the lead-out runs paired 28 of 42
  reads. The lead runs now pass it; they pair 42 of 42.
- The field parity compared the samples of the test-signal lines. The
  subcarrier's phase on a line changes from frame to frame (PAL's
  8-field sequence), which failed PAL's comparator check. Means of each 4
  samples, which cancel the subcarrier, are compared now.

### Signal loss and artefacts (signal-loss plan Task 3.2)

`round_trip.py --signal-loss` on the ideal discs
(`build/round_trip_signal_loss/results.md`), with the method and the
predictions of [Signal loss and artefacts](#signal-loss-and-artefacts).

**Time.** The first run, with the baselines, the 8 playback runs and the
9 A/B runs, took 21 min 19 s. Its playback comparator check failed
(below). Re-judging from the decodes (`--reuse`) after the fixes took
58 s.

**Loss of tracking.**

| Run | J1 paired | In a disturbance | J2 outside | J3 (lines) | J7 (fields) | Verdict |
|-----|-----------|------------------|-----------|-----------|-------------|---------|
| `crossing_still` | 68 of 68 | 0 (20 disturbed reads) | none | 0 at each of 20 crossings | 0 at each | confirmed |
| `crossing_scan` | 60 of 60 | 0 (2) | C2 2 fields (−1.13°), C3p 1 | 0, 0 | 0, 0 | refuted |
| `open_loop` | 76 of 76 | 10 (11) | C3p 1 field (−1.09°) | 0 | 0 | refuted |
| `clv_open_loop` | 77 of 77 | 9 (10) | C3p 6 fields (up to +1.35°) | 0 | 0 | refuted |
| `start_up` | 120 of 120 | 0 (68) | C2 19, C3a 3, C3p 19 fields (up to +5.07°) | the splice's field is not decoded | 8 | refuted |

No run invents a field, and J4 is confirmed on every run.

**J8** (`start_up`):

- The first read on the track is read 68 (frame 6 field 2), 7 fields
  before the first programme read, read 75 (frame 10 field 1).
- ld-decode's first field pairs with read 75, so the decode leaves out
  the 7 lead-in reads after the settling. Its log shows fields dropped
  for want of a field start, then "Unable to find any sync pulses,
  skipping one second" twice.
- `ld-find-start --NTSC` reports a CAV run at file frame 61 (`--start
  61`), with its first decoded field at sample 81 372 992. That sample is
  in read 73 (frame 9 field 1), 1.28 fields before the first programme
  read: in the lead-in, after the settling.
- J7's 8 fields are those 7 lead-in reads and read 75, which is outside
  J2.

**Rot** (A/B against the disc without it):

| Run | Outside the thresholds (largest change) | P1 mean / largest (IRE) | Verdict |
|-----|------------------------------------------|-------------------------|---------|
| `rot_55mm` | C2 +1.80°, C3a +4.13 %, C3p −3.51° | +0.29 / +0.47 | refuted |
| `rot_145mm` | L1 +1.19 IRE, C1 −6.0 %, C2 +8.45°, C3a −17.4 %, C3p −10.8°, F1 2 MHz +0.69 dB, F3g −11.6 %, F3d +47 ns | +1.76 / +2.22 | refuted |
| `rot_145mm_patchy` | as `rot_145mm`: L1 +1.35 IRE, C1 −4.9 %, C2 +6.7°, C3a +17.8 %, C3p −10.7°, F1 2 MHz −0.61 dB, F3g −10.6 %, F3d +48 ns | +1.17 / +1.58 | refuted |

**R1.**

- No run marks any rot: 0.000 % of the samples in the rot spans, and
  0.000 % of the rest on `rot_145mm_patchy`, where 49.6 % of the samples
  are rotted. There are 0 events per frame.
- On `rot_145mm_spots`, away from the spots' losses, the decode marks
  0.22 events per frame, against 0.18 without rot.

**R2** (`rot_145mm_spots`). With rot: 149 hits, 130 misses and no false
alarm. Without it: 152, 127 and none.

**Artefacts.**

| Run | Outside the thresholds (largest change) | P1 mean / largest (IRE) | Verdict |
|-----|------------------------------------------|-------------------------|---------|
| `spurs_v4300d` (A1) | C3a −2.56 %, C3p −1.86°, on single fields; means −0.08 % and −0.07° | +0.147 / +0.239 | refuted |
| `spurs_v4300d_subtract` (A2) | every row as A1's, to the third decimal | as A1 | — |
| `spurs_v2600` (A1) | C3p −1.17°, on one field | −0.004 / −0.025 | refuted |
| `cav_inner_v4300d_subtract` (A3) | none: every change 0.000 | 0.000 | confirmed |
| `cav_inner_echo_cancel` (A3) | L1 −7.2 IRE, L5 −4.2 IRE, C1 +71 %, C2 −25°, C3a +67 %, C3p −35°, F1 2 MHz +6.9 dB, F3g +32 %, F3d +88 ns, V1 2 lines | +2.26 / +9.58 | refuted |

ld-decode's log on `cav_inner_echo_cancel` reads "RF echo detected -
cancelling taps 12:-0.357, 25:0.083", then taps at 12 of about −0.28: an
echo of about −9 dB at 0.3 µs, on RF that has none. The V4300D option
logs nothing.

**The predictions.**

1. `crossing_still`: **confirmed**. No field lies in a disturbance, every
   landing takes 0 lines, J7 is 0, and J2 and J4 are within, as for
   `still`.
2. `crossing_scan`: J1, J3 and J7 **confirmed** (0 lines, 0 fields). J2
   **refuted** by C2 and C3p on 1–2 fields (Noise, below).
3. `open_loop` and `clv_open_loop`:
   - J1 **confirmed**. 10 of the 11 disturbed reads (9 of 10 on CLV) have
     a decoded field beside them, and none is invented.
   - J7 **confirmed**, 0 fields.
   - On CLV the landing takes 0 lines, not the 2 of a jump back.
4. `start_up`:
   - J1 **confirmed**: no field from the focus path or the run-up.
   - J8 **confirmed**. The decode starts at the first programme read,
     and `ld-find-start` lands in the lead-in after the settling.
   - J7: 8 fields (reported).
   - J2, not predicted, is **refuted** (below).
5. Rot:
   - `rot_55mm` **confirmed** but for F3d, which stays within (−13 ns
     against ±15 ns).
   - `rot_145mm` **confirmed**. F1, F3g and F3d are refuted too, which
     the prediction did not name.
6. R1: **confirmed**. No rot is marked, at either coverage.
7. R2: **refuted**. Rot gives 3 fewer hits; the prediction was within
   one.
8. Spurs:
   - P1 **confirmed**: +0.15 IRE mean, below 0.6, and CLD-V2600's
     −0.004, below 0.05.
   - Every judged measurement within: **refuted** on both, by C3a and
     C3p on single fields.
9. A2: **confirmed**. On NTSC the option changes nothing.
10. A3:
    - `--V4300D_coherent_subtract` **confirmed**: the decode is
      unchanged.
    - `--rf_echo_cancel` **refuted**. It finds an echo on the clean disc,
      and its correction moves nearly every measurement.

**Triage.**

- **J2 on the crossings and the open loop (Noise).** These are as
  [Playback events](#playback-events-playback-events-plan-task-22)' C3p:
  1–6 fields of 60–77, up to 0.35° beyond ±1°, scattered about 0.
- **J2 on `start_up` (Decoder characteristic).**
  - The fields outside are reads 87–105 (frames 16–25), together, then
    12 single fields.
  - ld-decode starts at frame 10 on this run and at frame 0 on its
    reference (`tracking_lead_forward`). So its chroma DG servo change,
    about 15 frames after the start, falls on judged programme fields.
    Before the change, the two decodes' chroma phases differ by 3.5–5°.
  - This is the servo change that the playback runs' 40 forward fields
    were added to cover ([Playback events](#playback-events-playback-events-plan-task-22),
    the trial run). A start-up cannot read 40 programme fields first.
- **`start_up`'s J3** is not a recovery. The loop closes during the
  run-up, which ld-decode does not decode.
- **Rot, A/B.** This is the noise that the calibrated rot adds, as
  predicted. R1 shows that it costs no dropout marks.
- **R2's 3 hits (Unattributed).** All 279 losses are the same on both
  discs, and rot's noise is 50 dB down. The 3 hits were not examined.
  [ld-decode findings](ld-decode-findings.md#s2-rots-noise-at-3-fewer-detections-ntsc).
- **Spurs, A1 (Noise).** The worst-field C3a and C3p values come from
  single fields. The means are within a tenth of their thresholds.
- **`--rf_echo_cancel` on model RF (Decoder characteristic).**
  - Its detector finds an echo on the noiseless ideal disc's RF.
  - On three real captures (`--length 8`) it finds only small taps
    (0.06–0.11). On the model disc with rot's noise it finds none.
  - The captures show no echo ([S13](disc-model/s13-rf-capture.md#reflection-not-observed)),
    so the A/B measures a false detection: the option needs RF with
    noise, which real captures have.
  - [ld-decode findings](ld-decode-findings.md#s1-echo-cancel-on-noiseless-rf).

**Measurement fixes**, found by these runs:

- The comparator's own check assembled the frame from field 2's read
  alone where a crossing had cut field 1's read, and then dropped it
  (`crossing_scan`'s check failed). Such a frame is now built from field
  2's source.
- J8 was computed on every run with a disturbance. It judges a start, so
  it is now computed only for focus, no-signal and run-up disturbances.
- Since `f0d7622`, `round_trip.py`'s variants with the reference
  demodulator stopped with a `NameError`. The line it lost is restored.

### Rerun with ld-decode `f17aa94`

**Tools.** ld-creator `3efc526` with the working tree; videosynth `5d5e5a6`;
ld-decode `8.0.0pre1+git.f17aa94` (flake pin
`f17aa94e22048a3b4b1cf75455ad7f3cac06f9ab`); decode-orc flake pin
`f3b9adde39f804d82db75382b6e479f27cd68a85`. Every run that
`scripts/round_trip.py` defines: the baselines, audio, EFM and CX, all
variants and sweeps, the audio and EFM impairments, tolerances and
dropouts, playback, and signal loss
(`build/rerun_ld_decode_f17aa94/rt_ntsc*.md`, `sw_ntsc_*.md`).

| Runs | RF against the last recorded run | Verdicts |
|------|----------------------------------|----------|
| Video baselines | the same truth | no change (224 rows) |
| CX | — | no change |
| Playback | the same on all 22 | no change (211 rows) |
| Signal loss | the same on all 18 | no change (854 rows) |
| Audio and EFM | — | EF5 at 145 mm, below |
| Audio and EFM impairments and tolerances | — | as recorded: refuted on both noise runs and both phase-pit runs, confirmed on the rest |
| Variants and sweeps | the same on 28 of 104 | below |

**EF5 on the EFM data disc at 145 mm** is refuted: 471 of 472 sections, one
CRC failure, where the earlier run had none. Its erroneous blocks fall from
22 to 16 of 46 348, and all 296 scored sectors are identical. C1 does not
cover the subcode symbol, so where the few errors fall decides EF5.

**Variants and sweeps.** Most of the recorded RF was made from earlier
videosynth truths, so the rows are not a comparison of ld-decode versions.
F2a, reported then, is judged now. Most other changed rows are worst single
frames that cross a threshold. The large changes are in the chroma: with
this truth ld-decode's chroma calibration fails on other discs than before.

| Disc (CAV 55 mm) | C1 change, recorded | C1 change, now |
|------------------|---------------------|----------------|
| Exposure θ 0.4 | +8.1 % | −26.0 % |
| Exposure θ 0.55 | −4.4 % | +5.2 % |
| Exposure θ 0.6 | −26.0 % | +8.2 % |
| Corrector, θ ½ (against `cav_inner_exposure`) | −0.1 % | −41.4 % |
| Corrector, θ 0.55 | +2.6 % | −37.7 % |
| 0.5 µm phase pits | −0.6 % | −36.9 % |
| 0.6 µm phase pits | −4.2 % | −37.3 % |

**Not ld-decode's version.** Twelve of these discs, all of the table's
included, were decoded again with `d6055b3` from RF with the same SHA-256
(`build/rerun_ld_decode_f17aa94/old_n*.md`). The two versions' mean C1
differ by at most 0.2 %, and one verdict differs, a single frame's F3d at
θ 0.4 (−15.2 against −14.8 ns). The findings give the calibration's state
on each ([U5](ld-decode-findings.md#u5-chroma-level-with-the-cutting-exposure-model-phase-8),
[U8](ld-decode-findings.md#u8-chroma-level-with-phase-pits-plan-task-101)).

## Triage classes

| Class | Meaning |
|-------|---------|
| Model | A stage does not conform to its note. Fix the stage, then rerun |
| Lead-in shortfall | Failures are confined to the first programme frames and stop once the decoder has settled. Lengthen the lead-in and rerun |
| Decoder finding | Every stage conforms to its note, the RF is shown to carry the right signal, and real-disc evidence shows that the RF resembles a real disc where the failure arises (a real capture decoded with the same settings settles the same way, or the decoder's behaviour is wrong on real discs too). Recorded with the evidence in `ld-decode-findings.md` |
| Decoder characteristic | The RF carries the right signal, and the difference follows exactly from a property of the decoder's design that holds for any RF and that the standard does not specify (audio and EFM plan Task 6.5: ld-decode's audio response). Recorded with the derivation in `ld-decode-findings.md`. The threshold, which assumed otherwise, is kept, so the verdict stays refuted |
| Unattributed | Every stage conforms to its note and the RF carries the IEC 60857 signal, but the decoder disagrees, and nothing yet shows whether ld-creator's IEC-nominal disc or the decoder's calibration departs from real discs. The decoder is calibrated on real discs, not on the standard, so conformance to the standard alone does not make the decoder wrong. Held open, with the evidence and what would settle it, in `ld-decode-findings.md` |
| Disc effect | (A/B runs, plan Phase 8.) The impaired RF carries the change by its stage notes, predicted from them, and the decoder reads it within the prediction's accuracy. The decoder reproduces the disc; the IEC tolerance allows a change beyond the measurement's threshold |
| Noise | (A/B runs with noise, plan Phase 9.) Single-frame changes beyond a threshold that come from the decoded noise, with the RF's noise shown to match its prediction. Not a discrepancy; such runs are judged by their mean changes |
| Measurement | The comparator, or the truth it compares against, is wrong. Fix the comparator, and check it against the truth-against-truth and +2 IRE tests (Task 7.2); a truth that departs from its standard is reported against videosynth and shown by a bisection run with the truth corrected |
