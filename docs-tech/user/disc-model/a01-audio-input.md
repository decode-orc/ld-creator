# A1 — Audio input (`audio_input`)

## Physical process

The programme's two sound channels as the mastering facility receives them.
They are the truth that ld-decode's analogue audio output is compared with.

## Sources

- [CVBS spec, audio data](../../cvbs-file-format-specification/docs/audio-data.md):
  - the channel-pair WAV file `<base>_audio_<pair>.wav` (RIFF or RF64,
    PCM, 2 channels, 48 000 Hz, 24-bit signed little-endian);
  - "Channel Assignment": the first interleaved channel is the
    odd-numbered SMPTE 272M channel (left in stereo), the second the
    even-numbered one (right);
  - "Synchronous Audio": NTSC frames carry 1602, 1601, 1602, 1601, 1602
    samples, 8008 every 5 frames, and stored frame 0 is audio frame
    number 1;
  - "Audio–Video Synchronisation": the first audio sample is synchronous
    with the first sample of the first stored video frame.
- [CVBS spec, metadata](../../cvbs-file-format-specification/docs/index.md):
  the `audio_channel_pair` table.
- IEC 60857-1986 §7.1 a): channel I is the left channel in stereo; §8:
  channel I is 146.25 fH, channel II 178.75 fH.

## Model and equations

**Channel mapping.** The project names one channel pair *p* (0–7). Its
first interleaved channel is channel I, and its second is channel II
(HLD §2.2).

**Normalisation.** A 24-bit two's-complement code *c* becomes

```
x = c / 2²³,   −1 ≤ x ≤ (2²³ − 1)/2²³
```

so full scale is ±1.0. That is the reference level of A4 (decision 1).
The conversion is exact in `double`.

**Sample times.** S1 puts 0H of frame line 1 of the run's first frame
(`input.first_frame` = F) at t = 0, and the first stored sample of a frame
57/90 of a 4fsc period after its 0H ([S1](s01-cvbs-input.md)). By the CVBS
synchronisation rule, WAV sample *m* (counted from the start of the `data`
chunk) is therefore at

```
t_m = (57/90)/4fsc + (m − 8008·F/5) / 48 000 Hz
```

The frame period 1001/30 000 s times 48 000 Hz is 8008/5 samples, so
8008·F/5 is the position of frame F's first video sample on the audio
grid. It is a whole number of samples only when F is a multiple of 5.
Otherwise frame F starts between two audio samples. Against the CVBS
spec's per-frame offset(F) (0, 1602, 3203, 4805, 6406 within each 8008),

```
8008·F/5 − offset(F) = 0, −0.4, +0.2, −0.2, +0.4 samples   for F mod 5 = 0 … 4
```

so frame F starts 0.4 or 0.2 of a sample period *before* the stored
offset(F) for F mod 5 = 1 and 3, and 0.2 or 0.4 *after* it for F mod 5 = 2
and 4: the 1602/1601 pattern puts offset(F) on the nearer sample, on either
side. A1 keeps the exact time and does not round to the stored offset.

**Extent.** The run's samples are those with 0 ≤ t_m < T_run:

```
m ∈ [⌈8008·F/5⌉, ⌈8008·(F + N)/5⌉)
```

The first stored video sample lies (57/90)/4fsc after 0H, which is 0.0021
of an audio sample period, less than the 0.2-sample steps of 8008·F/5, so
this is exact. The first sample is offset(F) for F mod 5 = 0, 1 and 3, and
offset(F) + 1 for F mod 5 = 2 and 4.

**Context beyond the run (register A1.outside_run, declared).** The A3
interpolation kernel reaches 20 samples beyond each end of the run. A1
reads 21 samples more on each side (`kAudioContextSamples`: the
half-width, plus one for the 0.0021-sample offset above), taken from the
file wherever it has them, and never before sample 0. Only samples beyond
the end of the file are 0, the rest value. So a run that starts or ends
inside the programme records the programme as it continues. Taking the
samples outside the run as 0 instead would put a step at each end, which
the pre-emphasis turns into a deviation spike: a 0.5 full-scale tone cut
at its peak reaches about 180 kHz, beyond the §8.1 limit. The video's
0 IRE outside the run (S2) has no such effect, because a run starts and
ends in the vertical interval. A run that ends at the file's last frame
N_file, with N_file mod 5 = 2 or 4, needs one sample past the file's
offset(N_file); it is 0, like the context beyond the file.

**With CX (A2).** When `audio_compressor.enabled` is set, A1 reads from
WAV sample 0, and 20 samples further past the run's end. A2 starts at rest
at sample 0 and interpolates up to W samples ahead, and it hands A3
exactly the run and its 21-sample context
([A2](a02-audio-compressor.md), "Start").

**Checks.** Each is an error, reported with the file and the frame:

- the WAV is missing, or its format is not the CVBS spec's;
- the `.meta` has no `audio_channel_pair` row for the pair;
- the file holds fewer than offset(F + N) samples for a run of N frames
  from F, so that a frame of the run is short. The error names the first
  short frame;
- the file does not hold exactly offset(N_file) samples for the video's
  N_file frames, as the CVBS spec requires ("Synchronous Audio").

**Implementation.** `src/audio_input/audio_input.cpp`: `ReadWavLayout`
(RIFF and RF64 headers; JUNK and other chunks skipped), `AudioSamplesBefore`
(offset(n)), `AudioSampleAtFrameStart` (⌈8008n/5⌉),
`CheckAudioSampleCount`, `AudioSampleTimeS` (t_m, with 5m − 8008F formed
exactly) and `AudioInput`, which streams DA1 in blocks of 4096 samples
with the context on each side. `run_setup.cpp` applies the checks.
`src/pipeline/audio_chain.cpp` builds A1–A4 behind S6 for a run; A3 pulls
the blocks as the video advances, so A1 streams in step with S1.

## Parameters

| Register row | Value |
|--------------|-------|
| `A1.audio_pair` | none (no analogue audio) |
| `A1.sample_rate` | 48 000 Hz, synchronous (fixed) |
| `A1.full_scale` | ±2²³ codes = ±1.0 (declared, decision 1) |
| `A1.time_origin` | t_m above (derived) |
| `A1.outside_run` | the file's own samples, 21 on each side (`kAudioContextSamples`); 0 beyond the end of the file (declared) |

## Assumptions and approximations

- **The WAV is the programme.** Nothing is filtered, limited or resampled
  in A1. The WAV can carry up to 24 kHz. IEC 60857 gives no audio
  bandwidth, and Isailović §1.9.1 gives 20 kHz, so content between 20 and
  24 kHz is recorded as given. A3 states its boost there.
- **Synchronous clock.** The 8008/5 relation is exact, so no drift
  accumulates over a run of any length.

## Input/output contract

- **In:** `<base>_audio_<pair>.wav` and the `.meta` `audio_channel_pair`
  table.
- **Out:** **DA1**: channels I and II as `double` sample pairs at
  48 000 Hz, each with its time t_m as defined above.

## Project YAML block

In `input`:

| Key | Type | Default | Range | IEC tolerance |
|-----|------|---------|-------|---------------|
| `audio_pair` | int | absent (no analogue audio) | 0–7 | — |

The WAV path is `<base>_audio_<audio_pair>.wav`, where `<base>` is
`input.video_path` without `.cvbs`. Absent means no analogue audio: A1–A4
do not run, and the RF is the same as without audio (plan ground rule).

## Ideal setting

No analogue audio.

## Verification

Unit tests, using an in-memory byte source:

- RIFF and RF64 headers, the JUNK chunk, and the rejection of other
  formats;
- the code-to-x mapping at −2²³, 0 and 2²³ − 1;
- t_m for F = 0 … 9, against 8008·F/5 written out by hand, and the run's
  first sample is the first with t_m ≥ 0;
- the short-file error names the first short frame;
- the sample past the end of a file of offset(N) samples reads as 0;
- the context: the file's samples on both sides of a run, none before
  sample 0, and 0 past the end of the file.

These are `tests/unit/test_audio_input.cpp`. The functional test
`tests/functional/test_audio_efm_inputs.cpp` checks the pinned videosynth's
WAV against its video.

## Diagnostic tap

`audio_input`: DA1 as a two-channel sampled tap (`float64` I and II
interleaved, `channels: 2`, `channel_names: [I, II]`) at 48 kHz, with the
WAV sample index as the stream index. Its clock origin is
−N(0)/590 625 samples (A3's position of t = 0), so the descriptor's
`time_of_first_sample_s` is t_m. The tap covers the samples of its frames,
[⌈8008(F + f)/5⌉, ⌈8008(F + f + n)/5⌉), not the context. A time per record
is not written: it follows from the index, exactly.

## Open items

None.

## PAL (IEC 60856)

Implemented ([PAL plan](../pal-parity-plan.md) Phase 4, Task 4.1). A1 takes
the run's `StandardTiming` (1920 samples per sequence of 1 frame, the ½-sample
origin); nothing in it is specific to either standard. The unit tests below
pass on the PAL constants, and the pinned videosynth's PAL WAV (5760 samples
for 3 frames) validates against its video.

### Physical process

As NTSC.

### Sources

- [CVBS spec, audio data](../../cvbs-file-format-specification/docs/audio-data.md):
  the WAV format and "Channel Assignment" are the same for every preset.
  "Synchronous Audio": `PAL` carries **1920** samples per frame (exact,
  constant), an audio frame sequence of 1 frame, so offset(n) = 1920·n
  and a file of N frames holds 1920·N samples. "Audio–Video
  Synchronisation" is the same rule as NTSC's.
- [CVBS spec, video presets](../../cvbs-file-format-specification/docs/video-standard-presets.md),
  `PAL`: the first stored sample of a frame is the first sampling instant
  after 0H of frame line 1, and 0H falls midway between two samples
  (EBU Tech. 3280-E §1.2), so that sample is ½ of a 4fsc period
  (28.19 ns) after 0H. The lattice repeats every frame (709 379 samples),
  so this holds for every frame.
- IEC 60856-1986 §7.1 a): channel I is the left channel in stereo; §8:
  channel I is 43.75 fH, channel II 68.25 fH.

### Model and equations

**Channel mapping and normalisation.** As NTSC.

**Sample times.** With 4fsc = 17 734 475 Hz and the PAL origin above,
WAV sample *m* is at

```
t_m = (1/2)/4fsc + (m − 1920·F) / 48 000 Hz
```

The frame period 1/25 s times 48 000 Hz is 1920 samples exactly, so every
frame starts on a sample: offset(F) = 1920·F, with no fractional parts
(NTSC's ±0.2 and ±0.4 do not arise). In audio samples the origin is

```
48 000 Hz · (1/2)/4fsc = 24 000/17 734 475 = 960/709 379 = 0.001353
```

**Extent.** The run's samples are those with 0 ≤ t_m < T_run, T_run = N/25 s:

```
m ∈ [1920·F, 1920·(F + N))
```

t_m ≥ 0 means m ≥ 1920F − 0.001353, and t_m < T_run means
m < 1920(F + N) − 0.001353; m is an integer, so both bounds are exact. The
first sample is always offset(F).

**Context beyond the run.** The NTSC justification, redone. A3 evaluates
interval m of its position u (that is, m ≤ u < m + 1) from samples
m − W + 1 … m + W, W = 20, and the prefix sum of the samples up to m − W
(A3 note, "Evaluation"). At t = 0, u = 1920F − 960/709 379, just below
1920F, so the first interval is m = 1920F − 1. It reads back to
1920F − 20 for the kernel, and its prefix sum ends at 1920F − 21. That is
21 samples before the run: the half-width, plus one because the origin
offset puts t = 0 in the interval before the run's first sample. At
t = T_run, u = 1920(F + N) − 960/709 379, interval 1920(F + N) − 1, which
reads to 1920(F + N) + 19: 20 samples past the run's last sample. So
`kAudioContextSamples` = 21 holds for PAL. It holds for any origin offset
in (0, 1) sample: NTSC's 0.0021 and PAL's 0.001353 both qualify. The rest
is as NTSC: samples from the file where it has them, never before sample
0, 0 beyond its end. The run's last sample, 1920(F + N) − 1, is always
inside a file of F + N or more frames, so NTSC's case of one sample past
the file's end (N_file mod 5 = 2 or 4) does not arise.

**With CX (A2).** As NTSC: from WAV sample 0, to W samples past the run's
end.

**Checks.** As NTSC, with offset(n) = 1920·n:

- the file holds fewer than 1920·(F + N) samples, so that a frame of the
  run is short; the error names the first short frame;
- the file does not hold exactly 1920·N_file samples for the video's
  N_file frames.

### Parameters

| Register row | NTSC | PAL |
|--------------|------|-----|
| `A1.sample_rate` | 48 000 Hz, 8008/5 per frame | 48 000 Hz, 1920 per frame (exact) |
| `A1.time_origin` | (57/90)/4fsc + (m − 8008F/5)/48 kHz | (1/2)/4fsc + (m − 1920F)/48 kHz (derived) |
| `A1.outside_run` | 21 on each side | 21 on each side (derived above) |

`A1.audio_pair` and `A1.full_scale` are the same for both standards.

### Assumptions and approximations

As NTSC. IEC 60856 gives no audio bandwidth either.

### Input/output contract

As NTSC, with the times t_m above.

### Project YAML block

As NTSC (`input.audio_pair`, 0–7). On PAL it cannot be combined with
`input.efm_path` (IEC 60856 Amendment 2 §13.4; [S6](s06-recording-signal-combiner.md#pal-iec-60856)).

### Ideal setting

No analogue audio.

### Verification

The NTSC unit tests, on the PAL constants (plan Task 4.1):

- t_m at F = 0, 1 and a large F against (1/2)/4fsc + (m − 1920F)/48 kHz,
  formed exactly; the run's first sample is 1920F;
- a short file is rejected, naming its first short frame, and a file of
  other than 1920·N_file samples is rejected;
- the context: 21 samples each side from the file, none before sample 0.

The functional test checks the pinned videosynth's PAL WAV (1920 samples
per frame, plan Task 1.6) against its video.

### Diagnostic tap

As NTSC. Its clock origin is −N(0)/709 379 samples, with
N(0) = 1920·709 379·F − 960 (A3's PAL position of t = 0), and it covers
[1920(F + f), 1920(F + f + n)).

### Open items

None.
