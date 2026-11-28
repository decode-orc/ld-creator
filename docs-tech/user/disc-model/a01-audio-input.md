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
Otherwise frame F starts between two audio samples, ⅕, ⅖, ⅗ or ⅘ of a
sample period after the stored `offset(F)`. Equivalently,
`8008·F/5 = offset(F) − r(F)`, where offset(F) is the CVBS spec's per-frame
offset and r(F) ∈ {0, 0.4, 0.8, 0.2, 0.6} for F mod 5 = 0 … 4. A1 keeps the
exact time and does not round to the stored offset.

**Extent.** The run needs every sample whose interpolation kernel (A3)
reaches into [0, T_run). Samples before the start of the file or past its
end, and samples outside the run, are taken as 0, the rest value. Video does
the same (S2: 0 IRE outside the run).

**Checks.** Each is an error, reported with the file and the frame:

- the WAV is missing, or its format is not the CVBS spec's;
- the `.meta` has no `audio_channel_pair` row for the pair;
- the file holds fewer than offset(F + N) samples for a run of N frames
  from F, so that the run's last frame is short.

## Parameters

| Register row | Value |
|--------------|-------|
| `A1.audio_pair` | none (no analogue audio) |
| `A1.sample_rate` | 48 000 Hz, synchronous (fixed) |
| `A1.full_scale` | ±2²³ codes = ±1.0 (declared, decision 1) |
| `A1.time_origin` | t_m above (derived) |
| `A1.outside_run` | 0 (declared) |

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
- t_m for F = 0 … 9, against 8008·F/5 written out by hand;
- the short-file error names the first short frame.

## Diagnostic tap

`audio_input`: DA1 as binary records (`float64` time, `float64` I,
`float64` II) with a descriptor.

## Open items

None.
