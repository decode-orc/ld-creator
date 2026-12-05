# Audio Input

Step 6 of 20 · Analogue audio · previous: [FM modulation](fm-modulation.md) · next: [CX compression](cx-compression.md)

## In real mastering

The programme's sound arrives with its picture, as two channels: stereo left and right, or two separate languages (IEC 60857 §7.1; IEC 60856 §7.1 on PAL). The sound is locked to the picture, so each video frame has its own stretch of audio.

## What ld-creator does

Off unless `input.audio_pair` names a channel pair. The pair's WAV, written by videosynth beside the `.cvbs` (`<name>_audio_<pair>.wav`, 48 kHz, 24-bit), is read in step with the video: channel I is the WAV's first channel (left in stereo, by the CVBS spec's channel assignment and IEC 60857 §7.1 a; IEC 60856 §7.1 a on PAL) and channel II its second. Each sample becomes a fraction of full scale, and each gets the exact time at which it plays against the video. The step is the same on NTSC and PAL; only the number of samples per frame and the time origin differ (*The equations*).

On PAL a disc carries the analogue subcarriers or the EFM, never both: on a PAL disc with EFM "the analogue audio subcarriers shall not be recorded" (IEC 60856 Amendment 2 §13.4). A PAL project that names both `input.audio_pair` and `input.efm_path` is a validation error, which `allow_out_of_tolerance` cannot waive. On NTSC both can be recorded.

Nothing is filtered, limited or resampled here. IEC 60857 and IEC 60856 give no audio bandwidth (Isailović, *Videodisc and Optical Memory Systems* (1985) §1.9.1, gives 20 kHz), so the WAV is recorded as given, up to its 24 kHz limit (Model choice: the WAV is the programme).

The audio stages run inside [Signal combination](signal-combination.md), in step with the video: each block of the carrier pulls the subcarrier phases for its own samples, which pulls the WAV samples those need.

```mermaid
flowchart LR
    W[WAV channel pair] --> A1[Audio input<br/>48 kHz samples]
    A1 --> A2[CX compression<br/>optional]
    A2 --> A3[Audio pre-emphasis]
    A3 --> A4[Audio FM modulation<br/>θ_I, θ_II]
    A4 --> S6[Signal combination]
```

### The equations

WAV sample \(m\) of the channel pair plays at the time

\[
t_m = \frac{57/90}{4f_{sc}} + \frac{m - 8008\,F/5}{48\,000\ \text{Hz}}\ \ \text{(NTSC)}, \qquad t_m = \frac{1/2}{4f_{sc}} + \frac{m - 1920\,F}{48\,000\ \text{Hz}}\ \ \text{(PAL)}, \qquad x_m = \frac{c_m}{2^{23}}
\]

on a run that starts at frame \(F\). Derived from the CVBS spec: its "Audio–Video Synchronisation" rule puts the first audio sample at the first stored video sample, and its "Synchronous Audio" rule gives the samples per frame: 8008 per 5 frames on NTSC (the frame period 1001/30 000 s times 48 000 Hz), and exactly 1920 per frame on PAL (1/25 s times 48 000 Hz).

| Symbol | Meaning | NTSC | PAL | Source |
|--------|---------|------|-----|--------|
| \(c_m\) | The 24-bit code of sample \(m\) | −2²³ to 2²³ − 1 | the same | CVBS spec, audio data (24-bit signed PCM) |
| \(x_m\) | The sample as a fraction of full scale | −1 to 1 − 2⁻²³ | the same | Model choice: full scale (±2²³) is taken as 100 % modulation, the reference level of [Audio FM modulation](audio-fm-modulation.md) |
| 48 000 Hz | Audio sample rate | exact | exact | CVBS spec, audio data |
| — | Samples per video frame | 8008/5 | 1920, exact | CVBS spec, audio data ("Synchronous Audio") |
| \(4f_{sc}\) | Video sampling rate | 4 × 315/88 MHz ≈ 14.32 MHz | 17 734 475 Hz | SMPTE 170M-2004; CVBS spec `PAL` preset ([Programme input](programme-input.md)) |
| \(\frac{57/90}{4f_{sc}}\), \(\frac{1/2}{4f_{sc}}\) | The first stored video sample's time after 0H | 44.2 ns | 28.19 ns | CVBS spec ([Programme input](programme-input.md)) |
| \(F\) | The run's first frame, `input.first_frame` | 0 by default | 0 by default | the project |

On NTSC a frame starts between two audio samples unless \(F\) is a multiple of 5; the exact time is kept. On PAL every frame starts on a sample: frame \(n\) starts at sample \(1920\,n\), a file of \(N\) frames holds \(1920\,N\) samples, and a run of \(N\) frames from frame \(F\) records samples \(1920\,F\) to \(1920\,(F + N) - 1\). In audio samples the PAL origin is \(48\,000\ \text{Hz}\cdot\frac{1/2}{4f_{sc}} = 960/709\,379 \approx 0.001353\) of a sample after 0H.

### Numerical settings

| Setting | Value | Why |
|---------|-------|-----|
| Context | 21 samples on each side of the run, taken from the file | Model choice. The [audio pre-emphasis](audio-pre-emphasis.md) interpolates over 20 samples either way (the 21st covers the origin offset above, 44.2 ns on NTSC and 28.19 ns on PAL, so 21 holds on both standards), so that a run that starts or ends mid-programme sees the programme continue rather than a step to silence. Only samples beyond the end of the file are 0. Taking the context as 0 instead would put a step at each end, which the pre-emphasis turns into a deviation spike (about 180 kHz for a 0.5 full-scale tone cut at its peak, from the A1 note) |
| With CX on | The whole programme from WAV sample 0 | Model choice. [CX compression](cx-compression.md) runs from the start of the WAV, so a run that starts mid-programme records what a longer run would |

## Settings

| Block | Keys |
|-------|------|
| [`input`](../reference/project-file.md#input) | `audio_pair`: which `_audio_<pair>.wav` to record |

The WAV's layout and checks are in [Input files](../reference/input-files.md). A file whose frames are short of the run is refused, naming its first short frame, and so is a file that does not hold exactly the samples of the video's frames (8008 per 5 frames on NTSC, 1920 per frame on PAL).

## Checking it

The `audio_input` [diagnostic tap](../reference/diagnostic-taps.md) writes the samples the run reads, on both standards (1920 samples per frame on PAL).

## Technical detail

[A1 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/a01-audio-input.md){target="_blank"}: the sample timing, the file checks and the context.
