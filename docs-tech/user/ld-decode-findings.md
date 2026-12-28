# ld-decode findings

The discrepancies the NTSC round trip has found, their evidence, and how
they are attributed (plan Task 7.5). The PAL round trip's are in
[PAL](#pal). The measurements, thresholds and triage
classes are defined in [ntsc-round-trip-metrics.md](ntsc-round-trip-metrics.md),
and the baseline tables are in its "Results" section.

**No ld-decode finding is established.** The largest discrepancy,
ld-decode's high chroma level on disc RF, came from the round trip's truth:
videosynth's colour burst was shorter than the standard allows
([The colour burst](#the-colour-burst)). videosynth now renders the
standard burst, and with it ld-decode's chroma level and response are
confirmed on both CAV disc baselines. The remaining discrepancies are
**unattributed**. ld-creator's RF carries the IEC 60857 signal, and ld-decode
disagrees with the truth, but ld-decode is calibrated on real discs, not on
the standard. One real capture has been compared in detail
([The real capture](#the-real-capture)), and seven more for the same
quantities at one radius ([Other discs](#other-discs)). The eight captures
span six discs, all from one player. They show that real discs differ
from each other by about 3 dB in recorded chroma and by about 30 ns in
chroma timing. ld-creator's IEC-nominal disc lies at the high-chroma end
of that range, nearest GGV1069. None of these discs' own VITS are known, so
they show where ld-creator's RF sits among real discs, not which of them is
right.

The video findings take everything about ld-decode from its external
interface: its command line, its CVBS output, and the capture notes and log
it writes. Its source was not read for them. The audio and EFM round trip
needs three facts that its interface does not state, so they are taken from
its source at the pinned revision and cited where they are used: its
analogue audio full scale (371 081 Hz of deviation, `lddecode/dsp.py`) and
sign (`lddecode/audio.py`), which set the expected level and polarity
(metrics AU1, AU6); and, in triage, its audio filter chain
(`lddecode/rfdecode.py`), to account for a measured response
([A1](#a1-analogue-audio-response-above-10-khz)).

## Versions

| Tool or source | Version |
|----------------|---------|
| ld-decode | `8.0.0pre1+git.f17aa94` (flake pin `f17aa94e22048a3b4b1cf75455ad7f3cac06f9ab`) |
| videosynth | `5d5e5a6` (flake pin `5d5e5a64a18027e77fa22b70a6ba59a56d66716c`) |
| ld-creator | `3efc526` plus the working tree |
| decode-orc | flake pin `f3b9adde39f804d82db75382b6e479f27cd68a85` (`orc-cli`, the EFM decode of the audio and EFM round trip) |
| Real capture | Pioneer GGV1069 (NTSC CAV test disc), side 1, DomesdayDuplicator capture of 2019, 21.6 GB `.ldf`; not in the repository |
| Other captures | Seven DomesdayDuplicator captures of NTSC discs, all on the same Pioneer LD-V4300D as the GGV1069 capture ([Other discs](#other-discs)); not in the repository |

The findings were first measured with ld-decode `d6055b3` and earlier
videosynth pins, and their figures are from those runs unless a section
says otherwise. Every round trip was run again with the versions above
([NTSC](ntsc-round-trip-metrics.md#rerun-with-ld-decode-f17aa94),
[PAL](pal-round-trip-metrics.md#rerun-with-ld-decode-f17aa94)). ld-decode
source cited in this document is that of `d6055b3`.

The videosynth pin includes the fixes for three truth defects the round trip
found:
- the short colour burst
  ([videosynth#32](https://github.com/decode-orc/videosynth/issues/32));
- VIRS levels and layout that departed from IEC 60857 Figure 6b, and no FM
  picture number in the lead-in
  ([videosynth#31](https://github.com/decode-orc/videosynth/issues/31));
- VITS chroma whose phase flipped 180° from line to line
  ([videosynth#33](https://github.com/decode-orc/videosynth/issues/33)).

## What is established

### The RF carries the IEC 60857 signal

The reference demodulator (`tools/reference_demod`, [scripts/README.md](../../scripts/README.md)) is a demodulator
written from IEC 60857 alone. It shares no code with ld-creator or
ld-decode. Its chain:

- analytic-signal FM demodulation;
- the §9.2.1–§9.2.3 carrier frequencies;
- the exact inverse of the §9.2.4 pre-emphasis;
- the playback group delay that §9.1.7's pre-distortion is designed for;
- for disc RF, division by the readout transfer, computed independently by
  quadrature.

Its self-tests recover synthetic FM to 0.1 %. Its decodes of ld-creator's
RF, scored by the same comparator:

| RF | Levels | C1 | C2 | C3a | F1 3.58 MHz | F1 4.2 MHz | F3g | F3d | Verdict |
|----|--------|----|----|-----|-------------|------------|-----|-----|---------|
| Carrier diagnostic | ±0.08 IRE | +0.2 % | +0.1° | −0.4 to +0.7 % | +0.03 dB | +0.04 dB | −0.0 % | +2.8 ns | confirmed |
| Carrier diagnostic, no playback equaliser | ±0.17 IRE | +0.1 % | +0.1° | −2.7 to +1.0 % | +0.03 dB | −0.02 dB | −0.1 % | −82.2 ns | C3a, C3p, F3d refuted |
| CAV 145 mm, `ideal` capture | ±0.05 IRE | +0.5 % | +0.1° | −0.2 to +0.8 % | +0.03 dB | +0.03 dB | −0.0 % | +2.7 ns | confirmed |
| CAV 145 mm, DdD capture (not compensated) | ±0.09 IRE | −15.1 % | −3.1° | −16.6 to −12.7 % | −1.49 dB | −1.21 dB | −15.7 % | −16.4 ns | refuted |

So:

- **S2–S5 are right end to end.** The carrier diagnostic decodes to the
  truth within every judged threshold. With no playback equaliser, chroma
  arrives 82 ns early: that is S3's §9.1.7 pre-distortion, which a player is
  meant to cancel. The staircase chroma, which is short, then also misses
  its treads on some frames.
- **S6–S13 are right where the readout does not intervene.** At 145 mm the
  optical cut-off is 34.5 MHz, far above every sideband. There the disc RF
  with the `ideal` capture decodes to the truth as well.
- **The DdD capture filter alone moves chroma by about 15 %.** Any decoder
  of DdD captures has to compensate that response, and ld-decode's was set
  on real DdD captures. The filter is fitted to a real board's measured
  response, within 0.17 dB and 6° (S13 note, "The fit").

### Levels and VBI codes

ld-decode recovers every level and every VBI code on all four baselines.
Every level mean is within 0.08 IRE and every frame within 0.3 IRE, and
every code is exact, including the FM picture number 0 that the lead-in now
carries.

### Chroma level on CAV disc RF

With the standard burst, ld-decode's chroma level and response are confirmed
at 55 mm and at 145 mm:

| Baseline | C1 | F1 3.58 MHz | F3g |
|----------|----|-------------|-----|
| CAV 55 mm | −1.2 % | −0.05 dB | −0.7 % |
| CAV 145 mm | +0.7 % | +0.02 dB | −1.2 % |

### Real players' time-base spectra

ld-decode follows the time-base spectra fitted to real players (HLD
open-points plan Task 4.5). Each profile carries:
- the speed error at the rotation rate;
- the 2nd to 10th harmonics;
- 28–452 ns rms of servo wander;
- a speed offset of up to 6 ppm.

Four NTSC profiles and GGV1011's PAL profile were run at 55 mm, at 145 mm
and on CLV. One NTSC and the PAL profile were also run with their disc's
eccentricity. No mean measurement changed beyond:
- 0.07 % in C1;
- 0.03 dB in F1;
- 0.20° in C2;
- 0.6 ns in F3d;
- 0.12 % in F3g. The one exception is the eccentric CLD-V2800 run, at
  −0.24 %, the same as its eccentricity alone gives.

Every VBI code is unchanged. The only refuted rows are single frames of C3p
and C3a, within U4's scatter (NTSC) and the comparator's floor (PAL)
([NTSC metrics](ntsc-round-trip-metrics.md#round-trip-with-player-profiles-hld-open-points-plan-task-45),
[PAL metrics](pal-round-trip-metrics.md#round-trip-with-the-profile-hld-open-points-plan-task-45)).

### Errors on the round trip's side, corrected or attributed

- **The colour burst.** The truth's burst was about 7.3 cycles long, and
  ld-decode's chroma correction read it low and over-corrected. It has been
  corrected in videosynth. See the next section.
- **F2a, 2T pulse amplitude.** videosynth's 200 ns rise-time gate
  multiplied into the sin² pulse and narrowed it ([videosynth#39](https://github.com/decode-orc/videosynth/issues/39)). The reference
  decoder, flat to 4.6 MHz, read it +4.7 % high, and ld-decode, with its
  chroma correction off, +2.7 %, so F2a was made reported (Measurement
  class). On videosynth `a7c0467` the reference decoder reads
  +0.06 % on the carrier diagnostic, and F2a is judged again at ±2 %
  ([NTSC metrics](ntsc-round-trip-metrics.md#baselines-at-videosynth-a7c0467)).
  ld-decode's +1.96 % there is U3's.
- **The MTF bisection run** (S12 equaliser, decoded with `-m 0`) cannot test
  chroma at 55 mm. The equaliser tapers to zero between 0.833·fc and fc,
  10.9 to 13.09 MHz, where the upper chroma sideband lies (Measurement class;
  metrics document, "Readout MTF and decoder settings").
- **The playback comparator** (playback-events plan Task 2.2). The runs
  found seven errors in `playback_compare.py` and its use, each fixed
  before the results: J3's placement of lines on CLV, J2 on runs without
  a splice, the reference demodulator's programme test, J5's delay on a
  repeating tone, J6's PCM next to the splices and at the decode's end,
  the field parity on PAL, and PAL's lead-in and lead-out programmes
  without test signals (Measurement class; NTSC and PAL metrics, Results,
  "Playback events").

## The colour burst

IEC 60857 §9.1.2 calls for the "standard EIA recommended burst" (EIA
Television Systems Bulletin No. 4). ITU-R BT.470-6 Table 2 items 2.14g/h
give it for M/NTSC: it starts 5.3 µs after 0H (4.71–5.71 µs) and lasts
9 ± 1 cycles (2.23–3.11 µs), both at the envelope's 50 % points.
[`vits_measure.py`](../../scripts/README.md#real-captures) measures:

| Source | Burst start | Duration |
|--------|-------------|----------|
| Truth, videosynth `a995726` (before the fix) | 5.63 µs | 7.25 cycles |
| Truth, videosynth `cd9e698` (pinned) | 5.34–5.35 µs | 9.0 cycles |
| GGV1069, ld-decode's decode, all three excerpts | 5.33–5.35 µs | 8.91 cycles |
| BT.470-6 | 5.3 µs | 9 cycles (8–10) |

The earlier videosynth's burst gate was 5.3–7.97 µs, but its envelope's
ramps lay inside the gate, so the 50 % points fell inside it too
([videosynth#32](https://github.com/decode-orc/videosynth/issues/32)).

ld-decode sets its inverse-MTF chroma strength from the burst it measures.
On the short burst it measured too little burst. On the carrier diagnostic
its log reported the uncorrected burst at 15.65 IRE, where its own
uncorrected output (`--no_auto_chroma`) carried 17.4 IRE. With the standard
burst the two are 17.4 and 17.9 IRE. On the real disc they agree (17.3 and
17.2 IRE at the inner excerpt).

**Bisection, then the fix.** Before the fix,
[`standard_burst.py`](../../scripts/README.md#real-captures) copied the
truth with every burst replaced by the BT.470-6 burst, and nothing else
changed. That moved C1 on the disc baselines from +9.5, +11.3 and +6.9 % to
+0.7, +2.5 and −2.2 %. The fixed videosynth renders that burst itself, and
the round trip on its truth gives:

| Baseline | ld-decode's burst estimate | Chroma strength | C1 | C2 | C3a | F1 3.58 MHz | F3g | F3d |
|----------|----------------------------|-----------------|----|----|-----|-------------|-----|-----|
| Carrier diagnostic (`-m 0`) | 17.4 IRE | 0.735 | +4.4 % | +2.2° | +2.5 to +5.3 % | **+0.39 dB** | +2.4 % | +35.5 ns |
| CAV 55 mm | 17.5 IRE | 0.689 | **−1.2 %** | +1.0° | −1.9 to +3.2 % | **−0.05 dB** | **−0.7 %** | **+12.5 ns** (1 frame outside) |
| CAV 145 mm | 16.9 IRE | 0.878 | **+0.7 %** | **+0.6°** | −0.4 to +3.3 % | **+0.02 dB** | **−1.2 %** | +17.6 ns |
| CLV | 17.9, then 19.3 IRE | 0.764 | −3.8 % | +1.1° | −5.5 to +3.8 % | **−0.32 dB** | −3.0 % | +13.4 ns (7 frames outside) |

Bold values are within their thresholds (F3d by its mean). C1 differs
from the bisection's by 1.6–1.9 %. Unlike the bisection, the fixed truth
also changes the VIRS (a 70 IRE pedestal, 12–36 µs) and the VITS chroma
phase ([videosynth#31](https://github.com/decode-orc/videosynth/issues/31),
[#33](https://github.com/decode-orc/videosynth/issues/33)), and that
difference is not separated further.

ld-decode's estimate also depends on the burst's edges. A bisection copy
with faster edges (180 ns, 10–90 %) gave 17.3 IRE and chroma strength 0.752
at 55 mm, so its burst measurement integrates over a window that the
burst's edges reach into.

ld-decode's calibration at 55 mm is now close to the real disc's at its
inner radius (CAV frames 18–57): there it measures the uncorrected burst at
17.3 IRE and sets chroma strength 0.751.

**Class: Measurement** (the truth was wrong; reported and fixed in
videosynth). The pinned videosynth carries the fix, and the recorded results
use it.

## The real capture

### Excerpts

Cut from the capture with `ld-cut` (40 frames each, raw 16-bit RF at
40 MSPS, into the build directory):

| Excerpt | File frames | CAV frames | Radius (approximate) |
|---------|-------------|------------|----------------------|
| Inner | 300–339 | 18–57 | 55 mm |
| Middle | 12000–12039 | 11715–11754 | 74.6 mm |
| Outer | 25000–25039 | 24715–24754 | 96.3 mm |

The side ends near file frame 25,600. The radius is 55 mm plus 1.6667 µm
per frame, the round-trip projects' pitch. ld-creator RF made at those radii
(the round-trip CAV project with only `start_radius_mm` changed) matches
the excerpt's carrier envelope slope, blanking (8.1 MHz) against sync tip
(7.6 MHz), within 0.03: 0.856 against 0.882, 0.936 against 0.939, and
0.969 against 0.963. So the radii match.

GGV1069 carries the NTC-7 composite on line 13, the NTC-7 combination on
line 276 and VIRS on lines 19 and 282, with 7.5 IRE setup. Its VITS chroma
is locked to the burst (+2° to +5°). The truth's now is too, and its VIRS
has the same setup: ld-decode's decodes read the VIRS black reference at
7.29–7.36 IRE on GGV1069 and 7.55 IRE on ld-creator's RF.

### ld-decode's calibration

| RF | Uncorrected burst (log) | MTF level | Chroma strength |
|----|-------------------------|-----------|-----------------|
| GGV1069 inner | 17.3 IRE | 0.987 | 0.751 |
| GGV1069 middle | 18.8 IRE | 0.776 | 0.314 |
| GGV1069 outer | 18.9 IRE | 0.654 | 0.290 |
| ld-creator 55 mm | 17.5 IRE | 1.000 | 0.689 |
| ld-creator 74.6 mm | 17.3 IRE | 0.768 | 0.765 |
| ld-creator 96.3 mm | 17.1 IRE | 0.618 | 0.829 |

ld-decode's MTF level follows the radius on both alike. At 74.6 and
96.3 mm GGV1069's burst arrives 1.5–1.8 IRE stronger than ld-creator's, and
ld-decode sets a much weaker chroma correction for it. That matches the
chroma-band difference below.

### Through the IEC chain, without compensation

`vits_measure.py rf` demodulates the RF by IEC 60857 alone, with the
playback equaliser but no readout or capture compensation, so the readout
and capture chain stays in the result. ld-creator RF and GGV1069 at the
same radius:

| Quantity | 55 mm: ld-creator / GGV1069 | 74.6 mm | 96.3 mm |
|----------|-----------------------------|---------|---------|
| Burst (IRE p-p) | 51.0 / 48.9 | 37.5 / 41.9 | 34.9 / 39.7 |
| Multiburst 3.58 MHz re 1 MHz | +2.69 / +2.41 dB | −0.33 / +0.87 dB | −1.02 / +0.51 dB |
| Multiburst 4.2 MHz re 1 MHz | +3.81 / +3.60 dB | +0.11 / +1.60 dB | −0.74 / +1.23 dB |
| 12.5T chroma / luma | 1.39 / 1.38 | 0.94 / 1.09 | 0.86 / 1.02 |
| 12.5T chroma − luma delay | −24.9 / −12.0 ± 7 ns | −23.2 / −20.8 ± 8 ns | −20.8 / −21.1 ± 5 ns |
| Differential phase, max − min | 9.9° / 6.9° | 7.9° / 8.9° | 6.7° / 9.2° |

At 55 mm the two agree within 0.3 dB. At 74.6 and 96.3 mm GGV1069 carries
1.2–1.5 dB more chroma than ld-creator. A fit of the FM sidebands
(`--sidebands`) locates the difference. The difference between the lower
and upper sideband of a packet measures the chain's tilt, not the
modulation depth. It agrees within about ±0.4 dB at 74.6 mm, and at
96.3 mm GGV1069's chain is if anything steeper. The sidebands' sum, relative
to the carrier, is larger on GGV1069 by an amount that grows with the video
frequency and is the same at both radii: −0.3 dB at 1 MHz, +0.6 dB at 2 MHz,
+1.4 dB at 3 MHz and +1.2 to +1.8 dB at 3.58 and 4.2 MHz. So either
GGV1069's chroma band is recorded with more FM deviation than ld-creator's
IEC-nominal §9.2.4 pre-emphasis gives, or its readout's response differs in
curvature over 4.5–13 MHz. The outliers plan's Task 4.1 separates the two
([metrics](ntsc-round-trip-metrics.md#readout-outliers-on-real-discs-outliers-plan-phase-4)).
Across the multiburst's five packets at 65–96 mm, extra deviation (both
first sidebands raised alike) is 0.0–0.17 dB on all five captures, and a
curvature about the carrier is +0.8 to +2.0 dB at 3.58 MHz. So it is not
the disc's mastering but its reading: an effective NA of 0.43–0.45 with a
curvature of +0.6 to +1.5 dB at ±3.58 MHz from the carrier fits each player
within 0.23–0.28 dB rms on held-out radii, and the LD-V4400's values hold
on GGV1069 side 2 within 0.22 dB. (The coherent second sidebands could not
decide it: the captures' second lower sideband is 3–19 dB below the
model's on every player, removed below 2 MHz by the recorder or the
player.)
The sideband figures were fitted on RF made from the earlier truth. On the
current truth, ld-creator's first sidebands differ from that fit by
0.06 dB or less, except the 3.58 MHz packet's upper sideband (+0.43 dB at
74.6 mm, +0.26 dB at 96.3 mm). That sideband lies about 14 dB below the
lower one, so the sums above are unchanged within their precision.

With the defaults, ld-decode decodes both to nominal chroma at all three
radii, so its correction absorbs the difference:

| Decode (defaults) | 55 mm: ld-creator / GGV1069 | 74.6 mm | 96.3 mm |
|-------------------|-----------------------------|---------|---------|
| Staircase chroma (IRE p-p, nominal 40) | 40.2 / 40.5 | 40.0 / 42.3 | 40.3 / 42.6 |
| VIRS chroma (IRE p-p, nominal 40) | 39.7 / 40.2 | 39.8 / 41.5 | 40.0 / 42.0 |

## Other discs

Seven more NTSC captures show how far real discs differ from each other.
All were made on the same player as the GGV1069 capture, a Pioneer
LD-V4300D, so the differences between them come from the discs, not the
player.

`scripts/capture_survey.py` cut 40 frames from file frame 1000 of each,
near the inner radius, and measured them as above. It measured each excerpt
three ways: through the IEC chain, ld-decode's decode with its defaults,
and the decode with `--no_auto_chroma`. GGV1069 appears three times: the
2019 capture and two later captures of the same disc, from 2020 and 2025.
The 2019 column here is file frame 1000, not the inner excerpt above.
ld-creator's column is the 55 mm round-trip RF.

| Quantity | ld-creator 55 mm | GGV1069 2019 | GGV1069 2020 | GGV1069 2025 | Checking Dolby Surround (CAV) | National Gallery of Art (CAV) | Computer Graphics Special (CAV, NTSC-J) | Bambi (CLV) | Cinderella (CLV) |
|---|---|---|---|---|---|---|---|---|---|
| RF envelope, blanking / sync tip | 0.86 | 0.89 | 0.89 | 0.89 | 0.90 | 0.89 | 0.90 | 0.89 | 0.90 |
| ld-decode chroma strength | 0.689 | 0.609 | 0.522 | 0.600 | 1.821 | 1.844 | 1.025 | 0.696 | 1.023 |
| ld-decode burst residual, rms | 0.22° | 0.15° | 0.14° | 0.19° | 1.86° | 4.20° (unlocked) | 0.66° | 0.24° | 0.30° |
| **IEC chain:** burst (IRE p-p) | 51.0 | 47.9 | 48.5 | 48.3 | 36.6 | 39.4 | 45.7 | 47.9 | 45.9 |
| VIRS chroma (IRE p-p) | 58.0 | 52.7 | 53.4 | 53.5 | 37.9 | 39.3 | 52.3 | 51.6 | 48.9 |
| Multiburst 2 MHz re 1 MHz | +0.58 dB | +0.35 | +0.33 | +0.39 | −1.40 | −0.14 | −3.46 | +0.34 | −0.03 |
| Multiburst 3.58 MHz re 1 MHz | +2.69 dB | +2.19 | +2.13 | +2.35 | +0.06 | +1.00 | −0.09 | +2.00 | +1.51 |
| 12.5T chroma − luma delay | −24.9 ns | −8.4 | −13.2 | −12.0 | −42.5 | −39.6 | −14.8 | −8.9 | −9.9 |
| Staircase DP, max − min | 9.9° | 6.8 | 9.3 | 7.0 | 7.7 | 9.2 | 9.9 | 8.5 | 7.8 |
| **Decode, no auto chroma:** burst (IRE p-p) | 36.1 | 36.7 | 36.9 | 36.4 | 27.5 | 29.9 | 33.3 | 35.5 | 34.6 |
| **Decode, defaults:** staircase chroma (IRE p-p, nominal 40) | 40.2 | 41.0 | 41.4 | 40.4 | 37.8 | 40.6 | 42.3 | 39.3 | 40.4 |
| VIRS chroma (IRE p-p, nominal 40) | 39.7 | 41.0 | 40.5 | 40.6 | 38.0 | 37.4 | 41.4 | 38.3 | 39.3 |
| Multiburst 2 MHz re 1 MHz | −0.11 dB | −0.04 | −0.03 | −0.10 | −1.99 | +0.54 | −4.09 | +0.19 | +0.11 |
| Multiburst 3.58 MHz re 1 MHz | +0.01 dB | +0.06 | −0.04 | +0.19 | −0.13 | +2.85 | −1.03 | −0.12 | +0.27 |
| 12.5T chroma − luma delay | +12.9 ns | +30.6 | +22.0 | +29.1 | −8.4 | +0.3 | +21.9 | +32.9 | +29.4 |
| Staircase DP, max − min | 2.7° | 5.5 | 5.6 | 5.9 | 6.7 | 9.9 | 6.1 | 5.5 | 5.3 |
| Staircase DG, max − min | 3.7 % | 7.0 | 7.5 | 8.0 | 14.0 | 16.9 | 8.5 | 11.5 | 12.3 |
| VIRS black (IRE) | 7.56 | 7.26 | 7.29 | 7.20 | 7.59 | 5.20 | 6.63 | 7.38 | 7.59 |

The full survey, with more rows, is written to `survey.md` in the
survey's output directory.

- **Captures repeat.** GGV1069's three captures, six years apart, agree
  within 0.6 IRE in burst and 0.22 dB at 3.58 MHz through the IEC chain,
  and within 1 IRE in decoded staircase chroma.
- **Recorded chroma differs between discs by about 3 dB.** Through the IEC
  chain the burst runs from 36.6 to 48.5 IRE p-p (2.4 dB) and VIRS chroma
  from 37.9 to 53.5 IRE p-p (3.0 dB). The 3.58 MHz multiburst runs from
  −0.09 to +2.35 dB.
  - GGV1069 is the real disc with the most chroma. ld-creator's IEC-nominal
    RF lies above it: 0.4–0.5 dB in burst and 0.7–0.8 dB in VIRS chroma.
    With 0.5–0.6 µm phase pits (plan Task 10.1) it lies within about 0.3 dB
    of it (U8).
  - ld-creator's RF is slightly further in, though: its envelope ratio is
    0.86 against 0.89–0.90. At the inner radius the IEC chain reads chroma
    higher (on GGV1069, the burst falls from 48.9 IRE at 55 mm to 41.9 IRE
    at 74.6 mm), so at a matched radius the gap would be smaller.
  - The two CLV discs sit just below GGV1069. The Dolby Surround and
    National Gallery of Art discs carry 2.4 and 1.8 dB less burst.
- **ld-decode absorbs the spread.** Its chroma strength runs from 0.52 to
  1.84, and it decodes every staircase to within −5.5 to +5.8 % of nominal.
  ld-creator's RF decodes at +0.5 %, inside that range, with a strength
  (0.689) inside the real discs' range. Without the correction, ld-creator's
  decoded burst (36.1 IRE) is among the GGV1069 captures' (36.4–36.9 IRE).
- **Chroma timing falls into two groups.** Through the IEC chain, five discs
  read −8 to −15 ns, and Dolby Surround and National Gallery of Art read
  −40 to −43 ns. ld-decode's decode moves every disc by +34 to +42 ns, and
  ld-creator's RF by +38 ns, so the two groups decode at +22 to +33 ns and
  −8 to 0 ns. ld-creator's −24.9 ns lies between the groups ([U2](#u2-chroma-to-luma-delay)).
- **Differential phase and gain appear in the decode.** Through the IEC
  chain, ld-creator's staircase DP (9.9°) is within the real discs' range
  (6.8–9.9°). After ld-decode's decode, every real disc shows two to four
  times ld-creator's DP and DG ([U4](#u4-chroma-phase-that-varies-with-luminance-differential-phase)).
- **Departures particular to one disc:**
  - Computer Graphics Special and Dolby Surround dip at 2 MHz, by 3.5 and
    1.4 dB through the IEC chain.
  - National Gallery of Art decoded without subcarrier lock (burst residual
    4.2° rms), with an 8.3-cycle burst and VIRS black at 5.2 IRE, so its
    phase figures are unreliable.
  - Computer Graphics Special is an NTSC-J disc, so it may carry no setup.
    Its VIRS black reads 6.6 IRE.

Each disc is one 40-frame excerpt at the inner radius, and each disc's own
VITS are unknown.

## Why the remaining discrepancies are not attributed

1. **The carrier diagnostic is not an input ld-decode is built for.** Real RF
   always carries the readout MTF, and ld-decode's MTF compensation and
   burst-driven chroma correction presumably work as a system on real RF.
   Its behaviour on MTF-free RF decoded with `-m 0` may be outside its
   design envelope, not a defect.
2. **The disc baselines depend on models that are anchored only in part:**
   - the DdD capture filter, fitted to one board's measurement; other
     boards differ by their component tolerances;
   - S11's linear readout near the optical cut-off. At 55 mm and on CLV, the
     upper chroma sidebands of all but the darkest levels lie at or past
     0.833·fc. Not even the reference decoder recovers them (CLV: C1 −54.6 %,
     the loss of one sideband), so the RF there cannot be checked against
     the truth this way.
3. **The standard's nominal values are not real discs.** ld-creator follows
   the IEC 60857 nominals (pre-emphasis, pre-distortion), within their
   tolerances. A decoder tuned on real discs is entitled to match those
   discs, and real discs differ from each other: by about 3 dB in recorded
   chroma and about 30 ns in chroma timing among the six compared
   ([Other discs](#other-discs)).
4. **The real discs' truth is unknown.** Each disc's VITS were generated and
   mastered with their own errors, so a measurement on its decode is the
   disc and the decoder together. The discs can show that ld-decode behaves
   the same on ld-creator's RF as on theirs, but not which is right.

**The catalogue holds no disc that settles U1–U4** (outliers plan Task 4.4,
[metrics](ntsc-round-trip-metrics.md#task-44-the-time-base-and-the-decoder-side-items-g9-p11)).
GGV1001, Video Essentials, vidtuningfork2 (CLV) and GGV1069 side 2 carry
NTC-7 composite and combination signals and VIRS. Through the IEC chain
each reads its own radius-dependent values (12.5T chroma − luma −18 to
−51 ns, differential phase 7–16°, VIRS chroma 34–50 IRE p-p), dominated by
the readout, and none documents what was recorded. What would settle each:

- U1: a CLV disc with a documented recorded VIRS chroma level
  (vidtuningfork2 has VIRS, but its level is not documented). Its
  carrier-diagnostic part cannot be settled by any disc (reason 1);
- U2: a disc with a documented 12.5T chroma-luma delay, or one mastered
  from a known signal;
- U3: no disc, for the same reason as U1's first part;
- U4: a disc with a documented staircase differential phase, or the IEC
  chain with the readout compensated, applied to the model's RF and the
  capture alike. The per-player readout fits of Task 4.1 are a step to that.

## Unattributed discrepancies

### U1: Chroma level on MTF-free RF and on CLV

On the CAV disc baselines U1 is resolved: it came from the truth's burst
(above). Two cases remain:

- **CLV.** C1 is −3.8 % and F3g −3.0 %, with F1 3.58 MHz confirmed
  (−0.32 dB). With 0.4 µm phase pits instead of stripes it is −1.5 % (U8).
  That is within what reason 2 leaves uncertain: on CLV the
  upper chroma sidebands lie near the optical cut-off. ld-decode refines its
  burst estimate there in two steps (17.9, then 19.3 IRE), and settles on
  chroma strength 0.764. On the two real CLV discs ld-decode reads VIRS
  chroma at 38.3 and 39.3 IRE p-p (−4.3 and −1.8 % of nominal), but their
  recorded level is unknown (reason 4).
- **The carrier diagnostic.** ld-decode's chroma still reads high: C1
  +4.4 %, C3a +2.5 to +5.3 % and F3g +2.4 %, with F1 3.58 MHz now confirmed
  (+0.39 dB). With the short burst it read C1 +15.6 %. Without the automatic
  correction it reads C1 −9.3 %. So the correction, at chroma strength
  0.735, lifts chroma by about 15 % where 10 % would restore it.

- **Points towards the decoder:** the FM signal is shown correct (the
  reference decoder's chroma is within 0.2 %), and the correction overshoots
  on MTF-free RF.
- **Points away from it:** reason 1 for the carrier diagnostic, which no
  real capture can settle, since no real RF is MTF-free. Reason 2 for CLV.

### U2: Chroma-to-luma delay

| Run | F3d |
|-----|-----|
| ld-decode, carrier diagnostic, S3 on | +35.5 ns |
| ld-decode, carrier diagnostic, S3 off | +116.7 ns |
| Reference decoder, carrier diagnostic, with the §9.1.7 equaliser | +2.8 ns |
| ld-decode, disc baselines: 55 mm, 145 mm, CLV | +12.5, +17.6, +13.4 ns |

ld-decode delays chroma about 116 ns relative to luma, where the
pre-distortion presumes 80 ± 15 ns. On disc RF the delay is smaller. At
55 mm it is within the 15 ns threshold on all but one frame, and at 145 mm
it is outside on every frame.

The 12.5T chroma − luma delay in ld-decode's decode of GGV1069 is
+26 ± 9 ns (inner), +17 ± 7 ns (middle) and +13 ± 5 ns (outer), against
+12.9, +15.7 and +16.7 ns for ld-creator's RF at the same radii. Through
the IEC chain, GGV1069's RF and ld-creator's differ by 2.4 ns and 0.3 ns
at 74.6 and 96.3 mm (13 ns at 55 mm, within GGV1069's ±7 ns spread).

Across the six discs ([Other discs](#other-discs)) the RF timing through
the IEC chain is not one value. Five discs read −8 to −15 ns and two read
−40 to −43 ns. ld-decode's decode shifts every disc, and ld-creator's RF,
by a similar +34 to +42 ns, so ld-decode treats ld-creator's RF as it
treats real discs. The first group decodes at +22 to +33 ns, outside the
15 ns threshold, and the second at −8 to 0 ns. ld-creator's RF, at
−24.9 ns, lies between them.

- **Points towards the decoder:** the residual on the carrier diagnostic is
  outside §9.1.7's tolerance, and S3 is shown correct. On GGV1069, whose RF
  timing matches ld-creator's, ld-decode shows the same delay, and it
  shifts ld-creator's RF by the same amount as every real disc.
- **Points away from it:** the discs' own 12.5T timing is unknown (reason
  4). The two groups differ by about 30 ns, so discs do not agree on a
  timing that ld-decode could be checked against.
- **Would settle it:** a disc whose VITS chroma-luma timing is known.

### U3: Response at 3–4.2 MHz on MTF-free RF

With `--no_auto_chroma`, ld-decode's multiburst on the carrier diagnostic
reads −0.28, −0.84 and −2.77 dB at 3, 3.58 and 4.2 MHz. The reference
decoder reads +0.01, +0.03 and +0.04 dB on the same RF.

On disc RF, ld-decode's response with `--no_auto_chroma` falls the same way
on both. At the inner radius ld-creator's RF and GGV1069 agree (3.58 MHz:
−1.15 and −1.12 dB re 1 MHz; 4.2 MHz: −2.14 and −2.02 dB). At 74.6 and
96.3 mm ld-creator's falls about 1.2–1.4 dB further, the chroma-band
difference above. With its defaults, ld-decode's automatic correction lifts
both.

With its defaults on the carrier diagnostic, ld-decode's multiburst reads
+0.48 dB at 3 MHz and −1.05 dB at 4.2 MHz, and its 2T pulse amplitude F2a
+1.96 %, 12 of 49 frames outside ±2 % (videosynth `a7c0467`). The reference
decoder reads F2a +0.06 % on the same RF, and ld-decode confirms F2a on
every disc baseline
([NTSC metrics](ntsc-round-trip-metrics.md#baselines-at-videosynth-a7c0467)).

**Points away from the decoder:** reason 1. ld-decode's video filtering
presumably works together with its MTF compensation, which `-m 0` removes.

### U4: Chroma phase that varies with luminance (differential phase)

*Phase 8 addition:* in the A/B runs, single frames of ld-decode's C3p and
C3a change by up to 1.8° and 5 % under RF changes that move every other
measurement by less than 0.2 % (for example 25 µm eccentricity). The mean
changes are below 0.2° and 1.4 %.

| Run | C2 (VIRS) | C3p (staircase) |
|-----|-----------|-----------------|
| ld-decode, carrier diagnostic | +2.2° | −0.1° to +2.4° |
| Reference decoder, carrier diagnostic | +0.05° | −0.3° to +0.5° |
| ld-decode, disc baselines: 55 mm, 145 mm, CLV | +1.0°, +0.6°, +1.1° | −0.8° to +2.7° |

The staircase amplitude (C3a) also varies with luminance on disc RF, by
−1.9 to +3.2 % at 55 mm, −0.4 to +3.3 % at 145 mm and −5.5 to +3.8 % on
CLV.

ld-decode's chroma differential-gain servo stayed off ("chroma DG off") on
ld-creator's RF; on GGV1069's inner excerpt it settled at −0.00101/IRE.
ld-decode's decode of GGV1069 shows a staircase differential phase of
4.1–6.0° (max − min) and differential gain of 5.3–8.5 %, against 1.6–2.7°
and 2.8–3.7 % for ld-creator's RF at the same radii. GGV1069's decode is
noisy (±1–2° per frame) and its VITS truth is unknown (reason 4).

Every disc in the survey ([Other discs](#other-discs)) decodes with more
differential phase and gain than ld-creator's RF: DP 5.3–9.9° and DG
7.0–16.9 %, against 2.7° and 3.7 %. Through the IEC chain, without
compensation, the difference does not show: ld-creator's RF reads 9.9° of
DP and the discs 6.8–9.9°. That measurement is dominated by the
uncompensated readout, so it cannot show whether the discs carry
differential phase that ld-creator's ideal disc does not. The other
possibility is that ld-decode's compensation removes the chain's
differential phase from ld-creator's RF but not from real RF.

Real players' time-base spectra do not move U4 (HLD open-points plan
Task 4.5). With each NTSC player profile, the largest single-frame C3p
change is 1.05–1.30° and the largest mean change 0.13°, within the
sinusoid sweeps' range. So the servo wander and the rotation harmonics,
which the ideal disc lacks, do not explain the differential phase that
real discs decode with.

**Would settle it:** a disc whose staircase differential phase is known, or
an IEC-chain measurement with the readout compensated, applied to both.

### U5: Chroma level with the cutting exposure model (Phase 8)

**Observed** (A/B against the ideal CAV 55 mm disc;
[metrics](ntsc-round-trip-metrics.md), "Disc impairments"):

| Setting | C1 change |
|---------|-----------|
| Gaussian spot of 0.6 µm FWHM, threshold ½ (the sourced default) | +4.3 % |
| 0.8 µm spot | +5.1 % |
| 0.3 µm spot | no change |
| θ = 0.4 / 0.45 | +8.1 % / +5.2 % |
| θ = 0.55 / 0.6 | −4.0 % / −26 % |
| θ = 0.4 at 145 mm | no change |

With videosynth `5d5e5a6`'s truth the changes are +4.3 % at θ = ½, −26 % at
0.4, +5.2 % at 0.45 and 0.55, and +8.2 % at 0.6. The loss has moved from
θ = 0.6 to 0.4. It is the calibration failure of U8: ld-decode's chroma
strength settles at −1.998 at θ = 0.4. With the aperture corrector (below)
it settles at −1.3 to −1.6 at θ = 0.45, ½ and 0.55, and C1 reads −36 to
−41 %. ld-decode `d6055b3` and `f17aa94` agree on all of these RFs, so the
truth decides which discs fail, not the ld-decode version.

**Established.** The cut edges are those of the S8 model: an independent
NumPy recomputation agrees within 10⁻¹⁵ m, and no edge is lost at 0.55
or 0.6. At θ = ½ the sign follows from the cutting spot's own transfer
function. It attenuates the FM sidebands unequally before the threshold,
as the readout MTF does after it, and the narrow-band estimate gives
+10 %. Away from ½ the reference demodulator reads the same RF's chroma
+10.7 % (0.55) and +11.4 % (0.6) against its own decode of the ideal disc,
the opposite sign to ld-decode.

**Aperture corrector** (outliers plan Task 5.3;
[metrics](ntsc-round-trip-metrics.md), "Recorder aperture corrector").
US 4,616,356 gives a recorder's corrector as a cosine equaliser on the
laser drive with a 33 ns delay. S8 models it as `aperture_corrector:
cosine`. It does not remove U5. At 55 mm, θ ½, the reference demodulator
reads the RF's C1 at −7.9 % and C1b at +3.8 % against the ideal disc
(−7.4 % and +6.3 % predicted). Without the corrector the figures are +12.4 %
and +4.5 %. ld-decode reads C1 at +4.3 % and C1b at +7.5 %. At θ 0.45
with the corrector ld-decode reads B1 at −39 % and C1 at −37 %, where the
RF carries −9 % and −7 %. Its burst servo (U7) did not hold the burst
there, and why is not established.

**Not settled.** Whether a real recorder leaves the cutting aperture's
response in the cut, corrects it with the patent's corrector, or corrects
it some other way, and which decoder's response to a duty-cycle error is
right. The corrector's delay and gain on a mastered disc are not sourced
(Jacobs 1978 and Dil & Wesdorp 1979 do not mention a corrector). What would settle
it: a capture of a disc whose mastering parameters are known, or recorder
documentation of the corrector's response.

### U6: Chroma level with pit geometry and focus error (Phase 8)

**Observed.** Pits of 0.6–1.0 µm (vertical or 45° walls) lower C1 by 1.6–2.35 %
and F3g by 1.5–2.0 %, roughly independently of width. A focus error of
±1.3 µm lowers C1 by 1.7 %, and 0.65 µm by 0.4 %.

**Established.** The photocurrent carries the modelled transfer: for
0.8 µm, 45° pits its harmonics equal an independent integration of
`H_eff` within 2·10⁻⁸, and with focus error the aberrated transfer within
4·10⁻⁷ (S9 and S11 notes). The narrow-band estimate, with chroma referred to
the burst's carrier, gives −1.0 % for the focus error, the measured sign,
but +1.9 to +2.5 % for the pit widths, the opposite sign.

**Not settled.** The linear model's treatment of a pit narrower than the
spot is its least certain part. In the linear model the same widths cannot
reach the Figure 18 HFMI band (S9 note). The phase-pit model, the default
with pit geometry, reads the same pits very differently (U8); the Phase 8
runs named here keep the linear model. ld-decode's own response to a
changed MTF shape remains the question.

**Through the full readout** (outliers plan Task 2.4;
[metrics](ntsc-round-trip-metrics.md), "Disc impairments through the full
readout"). The reference demodulator, run on the same Phase 8 RFs, reads
the pit widths' burst-referred chroma (C1b) 7.1–8.0 % lower, where
ld-decode reads 1.6–2.4 % lower. So the sign ld-decode measured is the
RF's, and the narrow-band estimate of +1.9 to +2.5 % was wrong. The size
differs because ld-decode re-equalises the MTF from the burst level
(U7). A derivation that carries the lines through the actual pit train's
transfer predicts the RF's C1 within 0.44 % for 0.6 and 0.8 µm pits.

**Tilt.** The chroma–luma delay under tilt is the RF's, not
ld-decode's. ld-decode reads +29.2 ns (10 mrad tangential) and +20.9 ns
(7.07 + 7.07 mrad); the fitted reference demodulator reads +29.4 ns for
the first from ld-creator's own pit edges, and the full-readout
derivation +26.0 and +19.3 ns. The fit reads a known delay added to the
FM within 0.01 ns through the tilted transfer. An instantaneous-frequency
decode, which does not remove the pit train's harmonics, reads the tilt's
delay differently ([HLD open-points plan](hld-open-points-plan.md)
Task 5.2).

The frame-by-frame scatter of C3p and C3a under every small RF change
(up to 1.8° and 5 % in single frames, means below 0.2° and 1.4 %) is
recorded under U4.

On CLV at 10.1 m/s the same 0.8 µm, 45° pits raise C1 by 2.96 % (Phase 9
sweep), against −1.72 % at CAV 55 mm and +0.10 % at CAV 145 mm: the sign
changes with the track speed, which the narrow-band estimate does not
predict either.

### U7: Chroma level with noise (Phase 9)

**Observed** (A/B against the noiseless disc;
[metrics](ntsc-round-trip-metrics.md), "Noise, crosstalk and the player"):
the mean C1 falls as the noise rises, and F3g with it.

| Setting | C1 mean change | F3g mean change |
|---------|----------------|-----------------|
| Surface noise 70 / 65 / 60 / 57 dB, CAV 55 mm | −0.03 / −0.24 / −0.50 / −0.97 % | −0.24 / −0.59 / −1.12 / −1.82 % |
| Surface noise 54.8 dB, CAV 55 mm (§12.2.2 limit) | −1.51 % | −2.51 % |
| Surface noise 46 dB, CAV 145 mm (§12.2.2 limit) | −3.33 % | −1.85 % |
| Surface noise 55.4 dB, CLV 10.1 m/s (§12.2.2 limit) | −1.80 % | −0.88 % |
| Detector noise 70 / 60 dB, CAV 55 mm | +0.06 / −0.41 % | +0.03 / −0.44 % |

**Established.** The noise in the RF is the modelled noise: its density
matches the independent prediction within 0.05 dB in 1 MHz bands, and the
video SNR demodulated from it at blanking is the predicted one within
0.01 dB (S9 note). The noise is zero-mean and independent of the picture,
so it adds no chroma to the RF on average; a least-squares fit of a
sinusoid in additive white noise has no downward bias.

**Attributed: ld-decode's burst-referred chroma gain** (outliers plan
Task 2.5). ld-decode measures each line's burst as rms·√2 of the
demodulated burst area (5.5–7.9 µs from 0H, its mean removed;
`lddecode/field.py`, `get_burstlevel`). It then servos its inverse-MTF
strength until the median over the field reads the specified 20 IRE
(`decoder.py`, `_deemp_calibrate`). Noise of variance σ² in that window
reads the burst as √(A² + 2σ²), so the servo scales the true burst, and the
chroma with it, by 1/√(1 + 2σ²/A²). `scripts/burst_noise_bias.py` takes σ
from the decodes alone (each noisy decode minus the noiseless one, in the
burst window of every normal-sync line). Against the measured A/B:

| Run | σ in the burst window (IRE rms) | Predicted C1 % | ld-decode C1 % | ld-decode B1 % | Reference C1 % | Reference C1b % |
|-----|------|------|------|------|------|------|
| Surface noise 70 dB, CAV 55 mm | 0.47 | −0.05 | −0.03 | −0.18 | +0.16 | +0.30 |
| Surface noise 65 dB | 0.81 | −0.15 | −0.24 | −0.51 | −0.09 | +0.26 |
| Surface noise 60 dB | 1.41 | −0.47 | −0.50 | −0.82 | +0.10 | +0.17 |
| Surface noise 57 dB | 1.98 | −0.91 | −0.97 | −1.44 | +0.24 | +0.41 |
| Surface noise 54.8 dB (§12.2.2 limit) | 2.54 | −1.49 | −1.51 | −2.02 | +0.01 | +0.02 |
| Surface noise 46 dB, CAV 145 mm (§12.2.2 limit) | 3.57 | −2.86 | −3.33 | −3.46 | −0.22 | +0.65 |
| Surface noise 55.4 dB, CLV (§12.2.2 limit) | 2.40 | −1.33 | −1.80 | −1.69 | −0.10 | +0.04 |
| Detector noise 70 dB, CAV 55 mm | 0.47 | −0.05 | +0.06 | −0.01 | +0.96 | +1.30 |
| Detector noise 60 dB | 1.39 | −0.45 | −0.41 | −0.62 | +2.88 | +5.62 |

At CAV 55 mm the prediction from the noise alone matches ld-decode's fall
within 0.1 %, and at 145 mm and on CLV within 0.5 %. ld-decode's burst, as
the comparator measures it (B1), falls with its chroma, as a gain applied
to both would make it. Under surface noise the reference demodulator,
which scales nothing by the burst, keeps the chroma within 0.25 %, so the
RF carries no chroma loss. U7 is a property of ld-decode's burst
estimator: the rms of a noisy burst is not its amplitude. A phasor fit at
fsc over the same window would be biased by only about σ_b²/(4A²), with
σ_b the noise in the fitted phasor.

The reference demodulator's own rise under detector noise (+1.0 % and
+2.9 % C1) has a different cause. It divides the RF by the nominal H up to
where H is 0.005, so white detector noise near the cut-off is amplified up
to 200 times there. Surface noise, read through the spot, falls with H and
is not amplified.

### U8: Chroma level with phase pits (plan Task 10.1)

**Observed** ([metrics](ntsc-round-trip-metrics.md), "Phase-pit readout"):
the decoded chroma depends on the pit width. At CAV 55 mm, with 45° walls:

| Pits | C1 (absolute) | F1 3.58 MHz change | ld-decode chroma strength | Burst residual |
|------|---------------|--------------------|---------------------------|----------------|
| 0.4 µm | +0.9 % | +0.06 dB | 0.717 | 0.35° |
| 0.5 µm | −1.8 % | −0.13 dB | 0.800 | 0.35° |
| 0.6 µm | −5.4 % | −0.41 dB | 0.852 | 0.31° |
| 0.8 µm | −36.9 % | −3.85 dB | −1.312 | 0.84° |
| 1.0 µm | −20.6 % | −2.11 dB | 0.000 | 4.67° |

With 0.4 µm pits, C1 is +0.7 % at 145 mm and −1.5 % on CLV.

With videosynth `5d5e5a6`'s truth the calibration fails on the narrower pits
too. C1 is given here as the change against the ideal disc:

| Pits | C1 change | F1 3.58 MHz change | ld-decode chroma strength |
|------|-----------|--------------------|---------------------------|
| 0.4 µm | +2.1 % | +0.06 dB | 0.715 |
| 0.5 µm | −36.9 % | −4.16 dB | −1.658 |
| 0.6 µm | −37.3 % | −4.17 dB | −1.461 |
| 0.8 µm (against the same pits, linear) | −34.5 % | −3.94 dB | −1.392 |
| 1.0 µm | −19.4 % | −2.14 dB | 0.000 |

ld-decode `d6055b3` reads the same RF within 0.2 % of these C1 values. So
whether the calibration holds on 0.5 and 0.6 µm pits depends on the
programme's test lines, not only on the pits. What in the truth tips it is
not established.

**Established.** The RF carries the phase-pit model: the photocurrent
matches an independent pupil integration within 3·10⁻⁵ in its harmonics
(S11 note). The model's mean photocurrent falls with the pit frequency, so
the RF carries a replica of the video below the carrier, stronger for wider
pits, whose chroma lies under the FM's lower sidebands; through the IEC
chain the burst then varies from line to line by 1.3–4.0 IRE. Through the
same chain, 0.5–0.6 µm phase pits carry the chroma of the GGV1069 captures
within about 0.3 dB (burst, VIRS chroma, 2 and 3.58 MHz multiburst), yet
ld-decode decodes the 0.6 µm RF at −5.4 % and GGV1069 at +0.5 to +2.5 %,
with chroma strengths of 0.852 against 0.52–0.61. On 0.8 and 1.0 µm pits
its chroma calibration fails.

**Settled on real discs: the model overstates the replica** (outliers plan
Task 4.2, [metrics](ntsc-round-trip-metrics.md#task-42-the-video-replica-r4-p8-g5)).
GGV1069, on five captures and three players at 55–96 mm, carries a coherent
replica with the model's sign at −26 to −33 dB re carrier per MHz of
deviation: 5.6–15.4 dB below 0.5 µm phase pits and 2.8–12.6 dB below
0.4 µm, the narrowest source width, and falling with radius at a fifth to a
half of the model's rate. Other EFM-free discs read −16 to −48 dB/MHz, one
(Computer Graphics Special) with the opposite sign. The vector bound goes
the other way, so this is evidence against the scalar phase-pit model with
these pit shapes, not a width to fit. The GGV1069 decodes were therefore
made with a replica about 11 dB weaker than the 0.6 µm RF's, consistent
with ld-decode reading GGV1069 at +0.5 to +2.5 % and the 0.6 µm RF at
−5.4 %. U8 is a model finding: on 0.6 µm phase-pit RF, ld-decode decodes a
replica that real discs do not carry at that strength. It stays open until
the model's replica is brought to the measured level (outliers plan P8).

The combination matters. The end-to-end `domestic_player` disc (0.6 µm
phase pits with the Gaussian-spot exposure, 60 dB surface noise, crosstalk
and the `bbc_vlp830` player; `scripts/end_to_end.py`) decodes with C1
−36 %: ld-decode's chroma calibration fails there (strength −1.998, burst
residual 1.04° rms), where 0.6 µm pits alone decode at −5.4 %.

On CLV, 0.4 µm phase pits bring C1 from −3.8 % (U1) to −1.5 %, within the
±2 % threshold: part of U1 on CLV is the stripe readout of the ideal disc.

## Audio and EFM

The audio and EFM round trip (audio and EFM plan, Phase 6; results in the
metrics document, "Audio and EFM baselines"). ld-decode recovers the
analogue level within 0.004 dB and the EFM within the §13.1.6 BLER on
every disc, and decode-orc's PCM from its `.efm` is identical to the
truth's. The CX discs (Phase 7) add none: ld-decode does not expand CX,
as predicted. Three discrepancies remain. The video's change with audio and EFM
is a disc effect, classified in the metrics document, not here.

### A1: Analogue audio response above 10 kHz

**Class: decoder characteristic.** On every disc, ld-decode's analogue
audio is −0.19 dB at 10 kHz, −0.54 dB at 15 kHz and −1.67 dB at 20 kHz
re 1 kHz (AU2, threshold ±0.5 dB to 15 kHz: refuted). The reference
demodulator reads the same RF flat within 0.001 dB to 20 kHz, so the RF
carries the §8.3 signal.

The response follows from three stages of ld-decode's audio path at the
pinned revision (`lddecode/rfdecode.py`, stage-2 audio filters;
`lddecode/audio.py`, `_downscale_audio_to_output`):

- de-emphasis with a zero: (1 + jω·5.3 µs)/(1 + jω·75 µs), "a 30 kHz
  break frequency", where §8.3's pre-emphasis is 1 + jωt₁ alone;
- a 10th-order Butterworth low-pass from `buttord` with ≤ 1 dB at 20 kHz
  and 9 dB at 24 kHz, at 1.25 MHz;
- decimation to 48 kHz by averaging each output interval, a boxcar whose
  response is sinc(f / 48 kHz).

Together they predict −0.17, −0.48 and −2.05 dB at 10, 15 and 20 kHz,
within 0.06 dB of the measurement to 15 kHz. IEC 60857 specifies the
recorded pre-emphasis but no player audio response, so this is a property
of ld-decode's design, the same on any RF, and not a departure from the
standard. The ±0.5 dB threshold assumed a flat decoder.

### A2: Analogue audio distortion and noise

**Class: unattributed.** THD+N at 1 kHz, −10 dBFS (AU3) is −56 to −57 dB
on analogue-only discs and −50 to −53 dB on the discs with EFM, flagged
above −60 dB. The reference demodulator reads −67 to −73 dB, and −60.9 dB
on the discs with EFM, from the same RF (metrics document, "Audio and EFM
baselines"). The noise on silence (AU4) differs likewise: by 11.6 to
16.3 dB without EFM, and by 6.6 to 10.9 dB with it (6.6 to 8.9 dB on
channel I of the discs). So ld-decode adds about 10 dB. With EFM both rise, which
is the EFM's own spectrum beside the subcarriers (S6 note, "EFM in the
subcarrier band"). A candidate is A1's decimation: the low-pass is only
9 dB down at 24 kHz, and a boxcar average aliases what lies above it.
Not settled: no real capture with a known audio test signal has been
measured (real-disc plan, and audio and EFM plan Task 8.3).

The CX round trip (Phase 7) adds two observations, each with the A2-off
(uncompressed) programme, which is recorded 20–30 dB quieter than
Phase 6's:
- THD+N on −30 dBFS tones is −43.8 to −48.7 dB, against −46.8 to −55.1 dB
  from the reference demodulator.
- ld-decode's response in the sweep's 20 Hz and 50 Hz bands departs by up
  to 1.7 dB, where the reference is flat to 0.01 dB. The error grows as
  the level falls (−0.16 dB at 20 Hz at −20 dBFS, −1.41 dB at −40 dBFS),
  so it is additive content in ld-decode's output, not a gain error. On
  silence ld-decode shows field-rate harmonics (59.94, 119.9, 179.8 Hz…)
  at about −123 dB of 100 %, too small to explain it alone.

The audio and EFM plan's Phase 8 adds a third, with disc noise: at the
§12.2.2 limit of the video SNR, the reference demodulator's added noise
on silence matches the noise model's prediction within 0.4 dB (−57.0 dB
at 55 mm, −57.5 dB on CLV), and ld-decode's is 4.2–5.4 dB higher
(−52.8 to −51.5 dB). So on noise too ld-decode's audio path is noisier
than an IEC FM demodulator on the same RF, by less than on the ideal
disc's floor (metrics document, "Impairments with audio and EFM").

Phase 8 also shows what ld-decode does well: with a time-base error of
9.9 µs p-p at 30 Hz, an IEC demodulator on the nominal clock carries a
30 Hz tone of −33.4 dB, and ld-decode only −66.5 dB of added noise. It
corrects the audio by its own measured time base.

### E1: Relock after the data gap

**Class: lead-in shortfall, at the restart.** On every data disc the EFM
after the 15-frame data gap is lost until ld-decode's EFM demodulator
locks again: 396 to 2641 t-values (3 to 21 EFM frames), 12 to 40 blocks
in all. That costs one subcode section (EF5: 1 CRC failure on each disc)
and, on the carrier diagnostic and at 55 mm, the first sector after the
gap, 340 (EF4). Elsewhere the data discs' EFM is exact apart from the few
blocks every disc RF has (E2 note). The RF carries the EFM exactly across
the gap: Phase 5 recovered every t-value there with an ideal clock, from
the pit pattern and from the captured RF. The truth's stream restarts in
one frame, and a decoder must first find the bit clock and the frame
sync. The remedy, as for a lead-in, is in the project: a run-in of EFM
after a restart before the first scored sector.

**Settled by the run-in (outliers plan Task 1.4).** The round trip now
treats the first video frame of EFM after a restart (246 EFM frames) as a
run-in and does not score it (metrics document, "With the run-in after the
restart"). Scored so, EF4 and EF5 are confirmed on all four data discs:
each disc's one CRC failure and the lost sector 340 lie in the run-in,
and the longest relock, 21 EFM frames, ends well inside it.

### CX

**No discrepancy.** IEC 60857 Appendix B's CX encoder is optional, and a
decoding player expands it. The plan asked whether ld-decode applies any
expansion: it does not. On the CX discs its audio follows the recorded
(compressed) programme within 0.004 dB. Its level against the uncompressed
programme is the compressor's own gain (CX1, metrics document "CX").
`ld-decode --PAL` is the same: on the PAL CX discs its audio follows the
recorded programme within 0.005 dB
([PAL metrics, CX results](pal-round-trip-metrics.md#cx-results)).

ld-decode does ship an expander: `lddecode/cx.py` at the pinned
revision, applied by its `scripts/pcm_to_wav.py --cx` to the `.pcm` it
writes. That file's notes say it was written from Appendix B and
US 4 376 916, with two variants (`cx14`, the default for LaserDisc, and
`cx20`). Its stereo combination, slow-block thresholds and attack
compensator are options. The round trip does not exercise it. Running it
on the CX discs' output and comparing with the uncompressed programme
would measure its tracking against A2. Both are readings of the same
sources, so a difference would need a real CX disc to settle which is
right (Task 8.3).

## Dropouts

HLD open-points plan Task 3.2: ld-decode's dropout list and decode of discs
with defects, against the truth ld-creator writes beside the RF (metrics
document, "Dropouts"; results in its Results, "Dropouts"). A run's RF
differs from the ideal disc's only at its defects, so whatever changes away
from them is the decoder's. The triage takes four facts from ld-decode's
source at the pinned revision (`lddecode/field.py`), cited where used:
`build_errlist`'s margins and its 12 µs cap, `get_linelens`, and
`dropout_errlist_to_tbc`.

**What is confirmed.** Every carrier lost whole for 0.5 µs or more is
detected (DO2), on both runs where every defect removes the carrier. Away
from its defects, a disc with defects decodes as the ideal disc does
(the A/B over untouched frames), and ld-decode marks no dropout on any
ideal disc. Spots of depth 0.75 or more at 55 mm and on CLV are all
detected, with their ends where `build_errlist`'s margins put them. The
added EFM block errors are within the bound of the blocks the defects
touch.

**With a player's time-base profile** (HLD open-points plan Task 4.5),
detection is unchanged on both standards:
- the same hits, misses and false alarms as `density_70` (NTSC 56, 0, 0;
  PAL 50, 0, 0);
- ends within the tolerance 86 against 85 of 112 (NTSC) and 63 against
  66 of 100 (PAL).

DO4, which compares each untouched line with the ideal disc's decode,
then measures the time-base error as well as the dropouts. The profile
alone, without defects, moves the median untouched line by 0.17 IRE and
1.3 mV, and on PAL takes five or six lines past 7 mV. Against the
profile run without defects, the worst untouched line is within 0.05 mV
of `density_70`'s on PAL and 0.03 IRE on NTSC. That is a limit of DO4's
reference, not a decoder finding, so a run with a time-base error and
defects is judged against the same profile without defects.

### D1: The lines either side of a defect on sync or burst

**Class: decoder behaviour.** At 1 400 and 4 600 per cm², and on the
audio disc at 3 800 per cm², 2, 3 and 9 lines that no dropout touches
change by 1.0–1.5 IRE rms against the ideal disc's decode (DO4's
threshold is 1 IRE). Each is two or three lines from a defect on a sync
pulse or the burst: on line 199 at 8.9 µs, for example, lines 197–200 all
move, with chroma's line-to-line sign. ld-decode takes a line's length as
half the distance between its neighbours' positions (`get_linelens`), and
a line's output runs to the next line's position. A defect that moves one
line's position (by its sync or its burst phase) therefore re-times the
lines either side. The model's RF on those lines equals the ideal disc's.
DO4's margin of one line is narrower than this. PAL shows no such line at
1 400 or 4 600 per cm² (worst 2.6 mV, against 7 mV).

### D2: No dropout on the last line of each field

**Class: decoder discrepancy (dropout list).** ld-decode lists no dropout
on frame lines 263 and 525. At 4 600 per cm² the truth has 10 and 12
there, and the lines either side are listed as often as the truth has
them. The decode is disturbed at those defects (by 130–155 IRE), so the
loss is detected, but not reported. Where in the conversion it is lost is
not established; the per-field conversion covers 263 and 262 lines
(`dropout_errlist_to_tbc`).

### D3: Long losses marked for their first 12 µs

**Class: decoder behaviour.** `build_errlist` extends each run by 0.7 of
its length, up to 12 µs from its start. A loss longer than that is marked
for its first part only: a median 15 % of each 85 µs spot, and 7 % of each
136 µs defocused defect. The picture moves under the unmarked rest
(median worst 40 and 29 IRE). Ends of shorter losses are late by that
margin: a median 0.35–1.5 µs under 2 µs, 11.2 µs on the 85 µs spots.
On PAL the ends of the 97 µs spots are late by a median 11.5 µs.

### D4: Short partial losses at 145 mm not marked

**Class: decoder behaviour.** At 145 mm the track moves 2.6 times faster,
and 127 of 279 spots are missed: the shortest (median 0.14 µs) and
shallower ones (depth 0.7–0.89). The decode moves at each by a median
worst of 33 IRE, which stays inside ld-decode's −50 to 160 IRE range.
At 55 mm, spots of depth 0.75 or more are all detected, and of depth 0.5,
37 of 95. On PAL, 28 of 272 are missed at 145 mm, and 79 of 86 of depth
0.5 are detected at 55 mm.

### D5: Marks after long defects

**Class: decoder behaviour.** With spots of 200 and 950 µm, ld-decode
marks 19 and 7 runs that no truth dropout explains. Each starts 1–6 µs
after the end of a defect 12–20 µs long, beyond the 0.9 µs tolerance.
On the ideal disc it marks none. On PAL it marks 9, 3 and 2 such runs with
spots of 200 and 800 µm and scratches along the track; they have not been
examined further.

### D6: The EFM at 160 dropouts per cm²

**Class: unattributed.** At 1.76 dropouts a frame, BLER is 7.1 × 10⁻³,
within the bound, but decode-orc's PCM differs in 4 785 of 267 872 samples
(EF3). ld-decode's EFM inserts 2 448 and deletes 2 272 t-values (EF1),
so its bit clock slips at defects, and a slip errs a burst of blocks that
C2 cannot correct. At the median density (0.12 a frame) the PCM is exact.
No real disc's PCM at this density has been compared. On PAL's EFM disc
the PCM is exact at 160 per cm² (BLER 5.3 × 10⁻³), but 9–12 of 893
subcode sections fail their CRC from the median density up, where the
defect-free disc has none (EF5).

### D7: Channel II at 160 dropouts per cm²

**Class: unattributed.** At 1.76 dropouts a frame, ld-decode's channel II
loses 0.93 dB of level and its noise on silence rises from −63.5 to
−56.0 dB. Channel I changes by 0.001 dB and 0.2 dB. No defect gives a
click of 20 dB over the residual's floor, on either channel, at any
density. PAL's analogue disc differs: at 160 per cm² both channels keep
their level, their noise on silence rises by about 14 dB (to −42.7 and
−45.9 dB), and 23 and 13 defects give clicks of up to +24.4 dB, where the
reference's decode has none.

### D8: PAL misses defocused losses of depth 0.80–0.89

**Class: decoder behaviour.** Of PAL's 380 defocused defects beyond
§12.2.1's bound (1.5–1.6 mm), 160 are missed: every one of depth
0.80–0.89. NTSC detects all 388. The hits are marked from about their
start and, as in D3, for part of their length. On Bambi's 30–120 µm
defocused defects, ld-decode misses 30 of 82 on PAL's analogue disc and
61 of 82 on its EFM disc, with the same defects.

### D9: A 6.4 MHz component on one field of the PAL rot disc

**Class: unattributed.** On PAL's analogue disc at 3 800 per cm², 38 lines
no dropout touches, most of one field (frames 268–269), change by
16–18 mV rms against the ideal disc's decode (DO4's threshold is 7 mV).
Their mean does not change; the difference is a component at 6.4 MHz,
above the video band. The EFM disc with the same defects does not show it.

## Playback events

Playback-events plan Task 2.2: ld-decode's decode of discs read with
track jumps, a still frame, a start at any angle and across the lead-in
and lead-out, judged against what the player read (NTSC metrics
document, "Playback events"; results in its Results and the PAL
document's). Everything here is from ld-decode's output files and log.

**What is confirmed.** On both standards ld-decode outputs every whole
field the player read, in the order read, and invents none (J1). That
holds through still frames, steps, slow, fast and reverse play, picture
stops, unintended jumps forward and back on CAV and CLV, a repeating jump
back, a start at any angle, and reads into and out of the lead-in and
lead-out. Every code it decodes is right, including the lead-in,
lead-out and picture stop codes (J4). On CAV the line after a jump
matches the forward read's within J3's threshold at once (PAL) or after
line 1 (NTSC, P2). Away from the splices the analogue audio's level is
the forward read's, the EFM's errors stay in the run-in and run-out, and
decode-orc's PCM is identical.

ld-decode stops at the first lead-out frame unless given
`--ignoreleadout` (its `--help`). That is a setting, not a finding: the
lead runs pass it, as a capture of a whole disc side would need.

### P1: Lines after a jump on CLV

**Class: decoder characteristic.** A jump on CLV lands on another line of
the picture, so the field holding the splice is shorter (forward) or
longer (back) than a field.
- **NTSC.** After a jump forward of 3 tracks (from line 98 to 141, 43
  lines short), ld-decode places each line at its own number in the
  picture; the 45 lines from the splice match neither the lines read nor
  the forward read's. After a jump back (43 lines long) it carries the
  lines on in sequence, matching within 2 lines.
- **PAL.** After a jump back of 3 tracks (from line 116 to 59, landing
  62.5 µs into line 59) ld-decode carries the lines on in sequence: each
  one's luma, averaged over 4 samples, is within 3.6 mV of the forward
  read's line it holds. Its composite differs by about 98 mV rms, from
  the chroma: on the output's sampling grid the subcarrier is rotated
  by 33° or 57° (bursts at 57° and 147° against 0° and 90°). That is the
  line shift, 56 or 57 lines, times PAL's 0.7516 cycles of subcarrier a
  line beyond a whole number, as when the output grid carries on from the
  field's start. On lines of the same V-switch state the chroma's phase
  relative to its own burst agrees within 4° (28° against 32°). J3
  compares composite samples, so no line of the spliced field
  recovers by it (194–196 lines on every PAL CLV splice). The jump forward
  and the sticking run were not examined line by line.

NTSC's subcarrier is 227.5 cycles a line, so lines carried on by an odd
shift are inverted on the grid in the same way.

### P2: Line 1 after a commanded jump

**Class: unattributed.** On NTSC, line 1 of the field after a commanded
jump differs from the forward read's on some frames, by 1.2–2.1 IRE rms
(frames 58 and 62 of `step_forward`), against 0.2 IRE on other lines and
other frames. The difference is largest at the line's first samples. The
jump is in the field blanking, so the RF of line 1 is the forward read's
apart from the readout's state. J3 counts it as 1 line on most
commanded splices. PAL does not show it.

### P3: A second chroma DG servo change

**Class: decoder characteristic.** ld-decode's log shows its chroma DG
servo changing once on every playback decode but three (on NTSC about 15
frames after the start). On three PAL decodes it changes a second time, setting a phase term: `clv_skip_forward`, `efm_audio_forward` and
`efm_audio_skips` (−0.035 to −0.036°/IRE, 3.5–3.6° at 100 IRE). On
`clv_skip_forward` its C3p against the truth falls from about 3.4° to
about 0.5° at frame 53, before the jump, while its forward reference, and
`clv_skip_back` and `clv_sticking`, which start at the same frame, stay
at 3.4°. So ld-decode's output for a field depends on the servo's
history, not only on that field's RF, and two decodes of the same fields
can differ by its correction. What triggers the second change is not
known from the log.

## Signal loss and artefacts

Signal-loss plan Task 3.2: ld-decode's decode of discs read through a
slow track crossing, the tracking loop open, a player's start, laser
rot, and players' spurs, and the options that address them (NTSC
metrics document, "Signal loss and artefacts"; results in its Results
and the PAL document's). Everything here is from ld-decode's output
files and log, and from `ld-find-start`'s output.

**What is confirmed.** On both standards:

- **The loss of tracking.** ld-decode invents no field through a
  crossing that ends inside the field blanking or 29 lines past it, or
  through 45 ms with the loop open and the settling after it. It outputs
  a field beside most reads that the disturbance touches (J1). On CAV the
  field after each landing matches the forward read's at once (J3, J7),
  except for PAL's first crossing (below).
- **The start.** ld-decode outputs nothing from the focus path or the
  run-up. Its log shows it skipping one second of RF twice where it
  finds no sync. It starts at the first programme field and leaves out
  the 7–8 lead-in fields read after the settling.
- **`ld-find-start`** reports a CAV run with its first field in the
  lead-in, 1.1–1.3 fields before the programme, after the settling (J8).
- **Laser rot.** The calibrated rot is not marked as dropout at either
  coverage (R1). On PAL the losses beside it are detected exactly as
  without it (R2).
- **`--V4300D_coherent_subtract`** leaves a clean decode unchanged on
  both standards (A3). On PAL it removes 88 % of the picture noise that
  LD-V4300D unit 1's spurs add (P1 +3.36 to +0.39 mV). On NTSC it changes
  nothing, as its help ("PAL only") says.

### S1: Echo cancel on noiseless RF

**Class: decoder characteristic.** `--rf_echo_cancel` applies its
correction "only when it measurably reduces the echo" (its help). On the
ideal disc's RF, which has no echo, it reports one:

- NTSC: "cancelling taps 12:-0.357, 25:0.083", then 12 at about −0.28.
- PAL: "20:-0.164".

The correction moves nearly every measurement: chroma level by up to 71 %
(NTSC) and 20 % (PAL), chroma phase by up to 35°, and P1 by +2.3 IRE and
+15.6 mV on average.

On three real NTSC captures (`--length 8`) it reports only small taps
(0.06–0.11). On the model disc with rot's noise it reports none. The
captures show no echo ([S13](disc-model/s13-rf-capture.md#reflection-not-observed)),
so this is a false detection on noiseless FM, which no real capture is.
It says nothing about the option on real discs.

### S2: Rot's noise at 3 fewer detections (NTSC)

**Class: unattributed.** With the calibrated rot, NTSC's decode of the
spots at 145 mm has 149 hits and 130 misses, against 152 and 127 without
rot. PAL's are the same with and without. The 3 losses were not
examined.

### S3: PAL's first crossing

**Class: unattributed.** On PAL `crossing_still`, the field after the
first of 20 one-track crossings takes 48 lines to match the forward
read's. The other 19 take none, and NTSC's take none.

### The start and the chroma DG servo

ld-decode's chroma DG servo change ([P3](#p3-a-second-chroma-dg-servo-change))
falls about 15 frames after a decode's start. A decode that starts at
the programme, as a start-up's does, therefore has the change inside the
judged programme. On NTSC this puts frames 16–25 3.5–5° apart in chroma
phase from a decode that started at the lead-in. On PAL, the second
change occurs in every playback decode of the run but the lead-in
reference's. So the start-up decode's measured fields stand about 3.4°
from that reference's throughout. These are the servo's history, not
the RF.

## PAL

The PAL round trip's discrepancies (PAL plan Task 7.5). The measurements,
thresholds and baseline tables are in
[pal-round-trip-metrics.md](pal-round-trip-metrics.md#results), which
classifies every refuted prediction with the NTSC triage classes.

**No PAL ld-decode finding is established.** The one real PAL disc
compared, GGV1011 (PAL plan Phase 9), documents no recorded values and
carries no line 20 multiburst or line 333 chroma reference E, so it
attributes none of them ([PAL metrics](pal-round-trip-metrics.md#ggv1011-plan-task-93)). ld-decode, at the same pin
as for NTSC, recovers the levels within 0.7 mV and every VBI code on all four
baselines, with its defaults and with its servos off. Its chroma and
response discrepancies are **unattributed** (PAL-U1 to PAL-U4). The other
refutations are the comparator's floor and the RF's noise, the disc itself
(one chroma sideband at 55 mm and on CLV; the binary pit pattern at 145 mm),
or the reference decoder's design (it does not compensate the DdD capture).

The impairment and tolerance runs (PAL plan Phase 8) add two, both
unattributed. ld-decode finds no sync on a disc whose blanking carrier lies
at the lower edge of §9.2.2 (PAL-U5). At §8.1's peak deviation its
channel II audio departs at 20 and 100 Hz, where the reference demodulator
reads it flat (PAL-A3). Their other refutations are classified in the metrics
document
([Disc impairments and tolerances](pal-round-trip-metrics.md#disc-impairments-and-tolerances-plan-tasks-81-and-83)).
They also show where PAL-U4 lies. With the servos off, ld-decode's chroma
change under each disc effect follows the narrow-band estimate, and with
its defaults the auto chroma reverses rises of 9 % or more at 55 mm.

The audio and EFM discs add NTSC's two audio findings on PAL (PAL-A1, a
decoder characteristic; PAL-A2, unattributed). Their EFM is exact on the
carrier diagnostic, and within the §13.1.6 BLER on every disc, with
decode-orc's PCM identical to the truth's. The video's change with audio
and EFM, the EFM's few errors on disc RF and the sector lost to the
run-out before the data gap are classified in the metrics document
([Audio and EFM results](pal-round-trip-metrics.md#audio-and-efm-results-plan-task-75)),
not here: the reference decoder reads the EFM's products in the video as
ld-decode does.

ld-decode's PAL decode adapts to the VITS that the comparator reads (its
MTF, chroma DG/DP and auto-chroma servos). So every baseline is decoded with
the defaults and again with `--no_mtf_servo --no_chroma_dg
--no_auto_chroma` ([metrics](pal-round-trip-metrics.md#servo-referenced-measurements)).
As for NTSC, the findings take ld-decode from its interface, with one
exception: PAL-U2's bisection takes ld-decode's PAL RF band-pass from its
source at the pin (`lddecode/params.py`, `video_bpf_low`,
`video_bpf_low_order`, `video_bpf_high`, `video_bpf_high_order` and
`video_rf_zero_phase`; built in `lddecode/rfdecode.py`).

The reasons for not attributing them are NTSC's
([Why the remaining discrepancies are not attributed](#why-the-remaining-discrepancies-are-not-attributed)),
with IEC 60856 for IEC 60857, and one more: on PAL the only real capture,
GGV1011, carries no test line that settles them.

### PAL-U1: Differential gain on MTF-free RF

On the carrier diagnostic ld-decode reads C3a 4.10 % with its defaults and
3.68 % with its servos off, against Figure 9's 0.5 %. The reference decoder
reads 0.35 % on the same RF, which is the comparator's floor and the RF's
noise. The chroma DG servo reads line 332's D2, the staircase C3a measures,
and does not remove it. On the 145 mm disc ld-decode reads 1.6 %, and
7.2 % on videosynth `a7c0467`'s truth (PAL-U3). On the carrier diagnostic
that truth gives 4.04 % and 3.63 % ([rerun](pal-round-trip-metrics.md#baselines-at-videosynth-a7c0467)).

- **Points towards the decoder:** the FM signal is shown correct, and the
  DG appears with the decoder's own servo on its own target.
- **Points away from it:** NTSC reason 1: no real RF is MTF-free, and with
  `-m 0` the input is outside ld-decode's design envelope.
- **What would settle it:** nothing on MTF-free RF. On disc RF, a PAL disc
  with a documented D2 differential gain, or the IEC chain applied to the
  model's RF and a real capture alike.

### PAL-U2: Chroma level and response on MTF-free RF

With its defaults, on the carrier diagnostic: C4 100 % −1.39 %, F1 4.8 MHz
−0.33 dB and F2k −0.29 % (thresholds 1 %, 0.14 dB, 0.25 %). With its servos
off: C1 −11.3 %, F1 −0.85 dB at 4.2 MHz and −1.48 dB at 4.8 MHz, F2k
−0.92 %, F3g −11.8 %. The reference decoder confirms every one of these on
the same RF.

ld-decode's PAL RF band-pass, a 2.3 MHz order-2 high-pass and a 14 MHz
order-3 low-pass used as magnitude only, accounts for about three quarters
of the servos-off loss. Put in place of the reference decoder's RF band, it
gives C1 −8.73 %, F1 −0.62 and −1.19 dB, and F2k −0.67 %. The upper chroma
sideband (11.5–12.3 MHz) lies on the low-pass's skirt. The rest is not
accounted for. The servos then restore C1 to −0.86 %.

On videosynth `a7c0467`'s truth, whose 2T pulse is Figure 7b's, F2k with
the defaults is confirmed (+0.11 %), and so is F2d with the servos off
(+2.9 ns); F2k with the servos off stays refuted (+0.38 %). The narrow
pulse made part of these rows ([rerun](pal-round-trip-metrics.md#baselines-at-videosynth-a7c0467)).

- **Points towards the decoder:** the FM signal is shown correct, and most
  of the loss follows from a filter whose edge lies under a sideband the
  standard requires.
- **Points away from it:** NTSC reason 1. On disc RF, the auto-chroma servo
  exists to restore this loss.
- **What would settle it:** no disc, as NTSC's U3.

### PAL-U3: Chroma and response at 145 mm through the DdD capture

With its defaults, at 145 mm: C1 −2.48 %, C4 60 % −2.65 % and 100 %
−2.37 %, F3g −2.43 %, F1 −0.17 to −0.42 dB from 1.3 to 4.8 MHz, F2k
−0.79 %, and C3a 1.63 %, C3p 1.25°. With its servos off, C1 −22.1 %.

The RF carries the DdD capture's response. Through it the reference decoder
reads C1 −12.0 %, F1 −0.36 dB at 2.3 MHz and −1.1 dB at 4.2 MHz, DG 5.6 % and
DP 2.4°. Through the `ideal` capture it reads C1 −0.33 % and F1 within
0.14 dB. The DdD's fitted response is −1.1 to −3.0 dB from 8 to 13 MHz
([S13](disc-model/s13-rf-capture.md)), where the upper chroma sideband
lies. ld-decode's servos-off −22.1 % is the carrier diagnostic's −11.3 %
times the DdD's −12.0 % (−21.9 %). Its defaults recover all but 2.5 % of the
chroma. Its DG and DP lie between the `ideal` capture's (0.64 %, 0.41°,
which are the binary pit pattern's) and the DdD's.

**Its defaults depend on the test lines.** On videosynth `a7c0467`'s
truth, whose RF differs only on line 6 and the test lines, ld-decode's
defaults read this disc's chroma differently: C1 −1.92 %, C3a 7.16 %, C3p
1.80°, C1b +4.56 % and B1 −6.17 %, against −2.48 %, 1.63 %, 1.25°, +1.09 %
and −3.77 %. With its servos off it reads the same RF as before (C1
−22.12 %, C3a 1.25 %, C1b +1.39 %). Its servos take their settings from the
test lines, so a change to the 2T pulse alone moves the chroma they
restore. Which servo does it is not traced: it does not bear on the RF
([rerun](pal-round-trip-metrics.md#baselines-at-videosynth-a7c0467)).

- **Points towards the decoder:** ld-decode is tuned on DdD captures, and
  NTSC's chroma level is confirmed at 145 mm through the same model.
- **Points away from it:** NTSC reason 2: the DdD filter is fitted to one
  board's measurement, and other boards differ by their tolerances.
- **What would settle it:** a PAL capture at the outer radius of a disc
  with a documented chroma reference E (line 333), or the same capture
  through a measured DdD board. GGV1011 (Phase 9) has no line 333 and
  ends at 94 mm.

### PAL-U4: Chroma level and response at 55 mm and on CLV

At 55 mm and on CLV at 8.4 m/s the upper chroma sideband (11.5–12.3 MHz)
lies beyond the optical cut-off (10.92 and 10.62 MHz). The RF carries one
sideband, and the reference decoder reads C1 −48.7 %, where one of two
equal sidebands is −50 %. The chroma level any decoder restores there is
its own compensation's, not the RF's. The reference decoder and ld-decode
read the same DG and DP from this RF (CAV 55 mm: 4.38 % and 3.42° against
4.41 % and 3.36°), so those are the disc's, not a discrepancy.

ld-decode restores C1 to +5.8 % at 55 mm with either decode. On CLV it
restores C1 to −2.7 % with its defaults and to +18.5 % without them. The
reference decoder that fits the FM's phase and amplitude, with the
capture filter divided out, restores C1 to +0.06 % on both from the
carrier and the lower sideband, which determine the FM's phase, with DG
0.28 and 0.24 % and F1 at 4.2 MHz −0.01 dB
([PAL metrics, "The capture filter's inverse"](pal-round-trip-metrics.md#the-capture-filters-inverse-hld-open-points-plan-task-52)):
the FM signal alone fixes the level to within 0.1 %, so ld-decode's
+5.8 % at 55 mm is about 5.7 % above it. Its
other rows there: F1 −0.30 to −0.56 dB at 1.3 and 2.3 MHz; at 4.2 and
4.8 MHz F1 +0.43 and +0.34 dB at 55 mm, −0.13 and −0.67 dB on CLV; F2k +1.05 and +1.14 %, F2d −12.2
and −10.7 ns, F3d −19.4 and −20.7 ns. On videosynth `a7c0467`'s truth,
whose 2T pulse is Figure 7b's, F2k at 55 mm is confirmed with both decodes
(+0.07 and +0.04 %) and stays refuted on CLV (+0.40 %); F2d stays −9.6 and
−11.2 ns, so it is not the narrow pulse's. With the servos off its DG reaches
25 % (CAV 55 mm) and 32 % (CLV). The chroma DG servo brings that back to
the RF's own 4.4 %.

- **Points towards the decoder:** the CAV and CLV results differ by 8.5 %
  with the defaults at nearly the same speed (8.64 and 8.4 m/s), and by
  13 % without the servos.
- **Points away from it:** NTSC reason 2: the RF cannot be checked against
  the truth where it carries one sideband, and how much of that sideband a
  real disc carries depends on its pits and the player's optics.
- **What would settle it:** a PAL capture at the inner radius, CAV and
  CLV, of a disc with a documented chroma reference E. GGV1011 (Phase 9)
  is CAV only and has no line 333.

### PAL-A1: Analogue audio response above 10 kHz

**Class: decoder characteristic**, as [A1](#a1-analogue-audio-response-above-10-khz).
On every PAL analogue disc ld-decode's audio is −0.20 dB at 10 kHz,
−0.60 dB at 15 kHz and −1.81 dB at 20 kHz re 1 kHz (AU2, threshold
±0.5 dB to 15 kHz: refuted), the same on the carrier diagnostic and the
three discs within 0.006 dB. The reference demodulator reads the same RF
flat within 0.001 dB to 15 kHz and 0.01 dB at 20 kHz. The shape is A1's;
PAL's is 0.06 dB lower at 15 kHz and 0.14 dB lower at 20 kHz than NTSC's.
That difference is not derived: the findings read ld-decode's PAL source
only for PAL-U2's RF band.

### PAL-U5: No lock at the lower blanking-carrier edge

**Class: unattributed.** IEC 60856 §9.2.2 sets the blanking carrier at
7.1 MHz ± 50 kHz. On the inner CAV disc with the carrier at 7.05 MHz,
ld-decode decodes no frame, with its defaults and with its servos off. For
the whole 4 s of RF it reports "Unable to find any sync pulses", and it
writes an empty `.cvbs`. The disc differs from the inner CAV baseline only
in `fm_phase_modulator.blanking_hz` (PAL tolerance sweep,
[metrics](pal-round-trip-metrics.md#disc-impairments-and-tolerances-plan-tasks-81-and-83)).
Its RF has the baseline's level, and its spectrum peaks at 7.056 MHz,
against the baseline's 7.106 MHz: the carrier is where the key puts it.

Shorter RF (25 frames, the same programme and settings) locates the edge.
ld-decode decodes 23 frames at 7.06, 7.07, 7.08, 7.09 and 7.10 MHz and
none at 7.055 or 7.05 MHz. So it loses lock between 40 and 45 kHz below the
nominal carrier, inside the tolerance. At the upper edge, 7.15 MHz, it
decodes every frame, and its levels move by at most 0.53 mV.

- **Points towards the decoder:** the RF carries a carrier the standard
  allows, the edge is sharp, and nothing else changes between a disc that
  decodes and one that does not.
- **Points away from it:** a real disc's carrier sits where its recorder
  put it, and how near the edges of §9.2.2 real PAL discs lie is not known.
  ld-decode is tuned on real discs.
- **What would settle it:** a PAL capture whose blanking carrier is
  measured below 7.06 MHz, or ld-decode's sync detection read at the pin
  to show what sets the edge. GGV1011's carrier reads 7.0905–7.0919 MHz
  ([PAL metrics](pal-round-trip-metrics.md#ggv1011-plan-task-93)), 30 kHz above the edge.

### PAL-A2: Analogue audio distortion

**Class: unattributed**, as [A2](#a2-analogue-audio-distortion-and-noise).
THD+N at 1 kHz (AU3) is −56.7 to −57.1 dB on channel I of the three discs,
flagged above −60 dB, and −60.2 dB on the carrier diagnostic. The
reference demodulator reads −59.7 dB on channel I of the discs and
−65.7 dB on the carrier diagnostic, from the same RF. So ld-decode adds
2.6 to 5.5 dB, less than on NTSC. The noise on silence (AU4) on channel I is
the same in both decoders within 0.4 dB, except at 145 mm, where
ld-decode's is 3.0 dB lower (−74.4 dB against −71.4 dB). On channel II at
145 mm it is 13.2 dB higher in ld-decode (−68.6 dB against −81.8 dB). Not settled, for
A2's reasons.

### PAL-A3: Channel II low-frequency response at the §8.1 deviation

**Class: unattributed.** IEC 60856 §8.1 allows each audio subcarrier a
peak deviation of ±150 kHz. The PAL tolerance sweep raises the deviation
at full scale from 100 to 119.5 kHz, so that the test programme reaches
±150 kHz
([metrics](pal-round-trip-metrics.md#impairments-and-tolerances-with-audio-and-efm-plan-tasks-82-and-83)).
Both decoders read the level 1.547 dB higher, as predicted. The reference
demodulator reads the response of both channels within 0.004 dB of the
nominal disc's. ld-decode reads channel I within 0.02 dB, but channel II
moves by −0.88 dB at 20 Hz and +0.22 dB at 100 Hz, and stays within 0.03 dB
from 200 Hz to 15 kHz. At the nominal deviation ld-decode's channel II
response at 20 and 100 Hz is within 0.01 dB of channel I's.

- **Points towards the decoder:** the RF is within §8.1, the reference
  demodulator reads it flat, and only one of ld-decode's two channels moves.
- **Points away from it:** the change appears only at the largest deviation
  §8.1 allows, with the test programme's own low-frequency content. How
  often real discs reach it is not known.
- **What would settle it:** ld-decode's channel II audio filters read at the
  pin, or a PAL capture of a disc recorded near ±150 kHz.

## Capture artefacts

Signal-loss plan Task 2.1: what the catalogued captures show of the
player, the capture and the disc beyond the programme, measured with
`scripts/artefact_survey.py` and no decoder. Captures are named by their
catalogue label. Each finding settles a model choice of the
[signal-loss plan](signal-loss-and-artefacts-plan.md) or records that an
artefact is not observed, and so not modelled.

**Start-up** (D4; S10 note, "Run-up"). 84 of the 101 captures hold the
player's start. The disc's speed is read from the RF spectrum, which a
speed s stretches by s, and refined from the audio carriers and the line
period near nominal.
- Speed starts at about 0.007 of nominal (median) and reaches 0.1 of it
  0.87 s (median) after the RF appears.
- From 0.1 to 0.9 of nominal takes 1.34 / 5.59 / 9.15 s (10th / 50th /
  90th percentile); the disc test captures on the LD-V4300D and CLD-V2800
  are the fastest, at 1.3–1.5 s.
- Over the 78 starts that give the whole run-up, normalised to that
  interval, 0.25, 0.5 and 0.75 of nominal fall at 0.165, 0.462 and
  0.773 of it, and 0.9 → 0.99 takes another 0.154 of it.
  Constant acceleration for 0.85 of the run-up, then constant braking,
  fits these marks; it replaces D4's ramp.
- Overshoot past nominal is 0.1 / 1 / 6 %; it is not modelled.

**Focus acquisition** (D3) is not resolved. The carrier's 10–90 % rise
takes 0.054 / 0.92 / 8 s, but it rises with the speed, so the two cannot
be told apart. D3 stays a model choice.

**Track crossings** (D1; S10 note, "Crossings"). In the first seconds of
86 captures, 2 024 crossings are kept: dips of the envelope over 5 tracks
or more, lasting 0.5–5 ms, at a crossing rate of at most 25 kHz.
- Duration ≈ 1.278 ms + 59.5 µs per track; tracks 6 / 21 / 47 and
  duration 1.15 / 2.43 / 4.32 ms (10th / 50th / 90th percentile).
- The crossing rate over the first third is the middle third's (0.99) and
  over the last third 0.78 of it: a fast start and slower braking. A
  trapezoid with 1 % of the time accelerating and 15 % braking fits it and
  replaces D1's symmetric path.
- In about half the gaps the crossings come a field (15–19 ms) or a frame
  (32–35 ms) apart: the player jumps at field rate.
- Settling after a crossing is not resolved: the envelope recovers within
  the survey's 1 ms. D1's settling stays a model choice. The open-loop
  crossing rate, 3–6 kHz, agrees with D2's eccentricity-driven rate.

**Spurs** (D6; S12 and S13 notes, "Spurs"). Lines in a capture's silent
lead are the player's and the capture's, as no disc signal is present.
78 captures have a long enough lead. A line is kept as a spur only if, in
at least half of a player's captures, it also stands 6 dB or more over the
floor in play at its lead level (within 3 dB re RF).
- **LD-V4300D unit 1:** 8.4682 MHz (half of 16.9344 MHz, the digital
  audio decoder's 384 × 44.1 kHz clock) and six weaker lines, 3.6–4.9 MHz.
  The ±88.2 kHz sidebands seen in its leads do not persist in play.
- **CLD-V2600:** 0.700, 0.820 and 2.045 MHz, unattributed.
- **The capture:** 10.000 MHz on every player, exact against the capture
  clock, so the DdD's own; its level depends on the set-up (−58 to −72 dB
  re RF).
- A 2.256 MHz line (LD-V4300D Banana1 and unidentified players) changes
  level between lead and play, so it is not kept. Unidentified players
  carry a 4.234 / 4.146 / 4.058 / 3.617 / 3.087 MHz family; PAL GGV1011
  (player not recorded) carries 2.2476 and 8.4682 MHz. Neither is
  calibrated, as the player is unknown.

**Reflection: not observed** (Task 2.2; S13 note). An echo of delay τ and
gain g would make the envelope beat for τ after each leading sync edge. On
140 NTSC excerpts without EFM the median is −36.9 dB, the echo-free
model's −37 dB, with isolated maxima of about −26 dB on one excerpt each of
two discs. PAL GGV1011 reads −25.8 to −27.5 dB against the echo-free PAL
model's −26.4 to −29.4 dB. Where a disc carries EFM the measure's floor
rises to about −20 dB, so the check is weaker there.

**Player nonlinearity: not observed** (Task 2.3; S12 note). The audio
subcarriers' second- and third-order products, measured coherently with
the subcarriers, follow the disc's readout: on GGV1069 f_II − f_I falls
from about −35 dB at the start to −55 dB at the end on every player, as
the model's does with the pulse-width asymmetry of the disc (−33.5 to
−53.4 dB), and the third-order products read −52 to −65 dB against the
model's −56 to −59 dB. Nothing is left for a player nonlinearity.

**Laser rot** (D7; S9 note, "Laser rot"). Of the catalogue's discs,
Dragon's Lair 1983 disc B shows rot, beside two sound copies of the same
title (discs A and C) that agree with each other within 1 dB. Over 120
positions per side, 57–122 mm:
- B's background between the audio subcarriers stays at −47 to −49 dB
  re carrier where A's and C's fall from −48 to −57 dB: +3.4 dB at 59 mm,
  +10.2 dB at 118 mm.
- B's blank lines (11–15) read 2.8 dB lower in video SNR at the start,
  4.5 dB at the end.
- B's carrier falls against A's and C's outward, by about 1.9 dB from 59
  to 118 mm; C − A stays within 0.45–1.0 dB.
- The envelope's low share and fluctuation are unchanged: the rot is even
  at the survey's resolution, not patchy.

The rot is calibrated from these as surface noise at a local key falling
outward and a carrier loss growing outward (register `S9.defect_rot`).
MACH3 disc E (a 3M pressing with rot) reads 6 dB above disc C (Pioneer) at
its end, but the manufacturers differ and its blank lines cannot be
measured, so it only supports the result.

The survey's spectral steps hold full-rate double-precision copies of the
signal, about 150–250 bytes per input sample. It therefore reads at most
2²³ samples (210 ms) of any excerpt and reads captures through memory
maps in blocks; run it under a memory cap
(`systemd-run --user --scope -p MemoryMax=12G -p MemorySwapMax=0`).

## Reproducing

```bash
nix develop "git+file://$PWD" --command cmake --build build
nix develop "git+file://$PWD" --command python3 -E -B scripts/round_trip.py
# the audio and EFM discs (A1, A2, E1), and the CX discs
nix develop "git+file://$PWD" --command python3 -E -B scripts/round_trip.py --baselines --audio
# the audio and EFM impairments and tolerance edges (A2, Phase 8)
nix develop "git+file://$PWD" --command python3 -E -B scripts/round_trip.py --baselines \
    --audio-impairments --audio-tolerance
# the discs with defects (Dropouts); --standard pal for PAL
nix develop "git+file://$PWD" --command python3 -E -B scripts/round_trip.py --no-reference \
    --baselines cav_inner --variants cav_inner_dropouts --sweep <the sweep_dropouts_ points> \
    --audio-dropouts
# PAL: the four baselines, each decoded twice, then the audio and EFM discs
nix develop "git+file://$PWD" --command python3 -E -B scripts/round_trip.py --standard pal
nix develop "git+file://$PWD" --command python3 -E -B scripts/round_trip.py --standard pal \
    --reuse --audio
```

The capture artefacts survey (Task 2.1) reads the untracked capture
manifest, one mode at a time (`start`, `jumps`, `products`, `echo`, `rot`):

```bash
nix develop "git+file://$PWD" --command python3 -E -B scripts/artefact_survey.py start \
    --output-dir build/captures/artefacts
```

The PAL bisection runs (PAL-U2, PAL-U3, and the disc effects in the PAL
metrics' triage) are described, with their changes and results, in
[pal-round-trip-metrics.md](pal-round-trip-metrics.md#bisection-runs-plan-task-75).

`results.md` holds, for each baseline, the ld-decode table and the reference
decoder's table. The bisection runs are single changes to a baseline:

- **Decoded in `build/round_trip/`.** Each result is scored with
  `python3 -E -B scripts/cvbs_compare.py build/round_trip/round_trip.cvbs <decoded>.cvbs`.
- **Reference decodes** are `reference-demod <rf.s16> round_trip.cvbs <out.cvbs>`.

| Bisection | Change |
|-----------|--------|
| Standard burst (earlier truth only) | `scripts/standard_burst.py` on the truth into a new directory, then each round-trip project with `--output-root` there; ld-decode as in the round trip, scored against the copy. The pinned videosynth's burst is already standard |
| Without the automatic chroma correction | `ld-decode --NTSC -m 0 --no_auto_chroma carrier.s16 carrier_noac` |
| Carrier diagnostic without S3 | `ntsc_round_trip_carrier.yaml` plus `group_delay_predistorter: {enabled: false}` and `allow_out_of_tolerance: [group_delay_predistorter.enabled]`; decoded with `-m 0`, with and without `--no_auto_chroma` |
| Ideal capture | a disc baseline's project plus `rf_capture: {profile: ideal}`; ld-decode with its defaults, the reference decoder with `--playback-equaliser --mtf <resolved project>` |
| Reference without the playback equaliser | the reference decoder without `--playback-equaliser` |
| MTF bisection run | `scripts/round_trip.py --baselines cav_inner_equalised` |

The real-capture comparison ([scripts README](../../scripts/README.md#real-captures)):

1. Cut the excerpts:
   `ld-cut -n -s <300|12000|25000> -l 40 <capture.ldf> build/ggv1069/real_<excerpt>.s16`.
2. Make ld-creator RF at 74.6 and 96.3 mm: `ntsc_round_trip_cav_outer.yaml`
   with `start_radius_mm` changed, run with `--output-root` on a directory
   holding the round-trip truth. The 55 mm RF is `cav_inner.s16`.
3. Decode each with `ld-decode --NTSC`, and with `--no_auto_chroma`.
4. Measure the decodes with `vits_measure.py cvbs <decoded.cvbs> --frames 30`,
   and the RF with
   `vits_measure.py rf <rf.s16> --frames 10 --playback-equaliser [--sidebands]`.

The other discs: `scripts/capture_survey.py --output-dir build/captures
--start 1000 --frames 40 "<label>=<capture or .s16>" …`, with ld-creator's
`build/round_trip/cav_inner.s16` as one source. It cuts, decodes and measures
each source as in steps 1, 3 and 4, and writes the table to
`build/captures/survey.md`.
