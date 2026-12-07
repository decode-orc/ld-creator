# EFM Input

Step 10 of 20 · EFM · previous: [Audio FM modulation](audio-fm-modulation.md) · next: [EFM signal shaping](efm-signal-shaping.md)

## In real mastering

On a disc with digital sound, an EFM encoder (the compact-disc system's eight-to-fourteen modulation, IEC 60908) turns the digital audio, or data, into a stream of channel bits at 4.3218 Mbit/s, locked to the video's line rate (IEC 60857 Amendment 2 §13.2; IEC 60856 Amendment 2 §13.2 on PAL). The stream is a sequence of runs between transitions, each 3 to 11 bits long (IEC 60908).

## What ld-creator does

Off unless `input.efm_path` names an `.efm` file. The file holds one t-value per byte, the run length 3–11 between two transitions of the NRZI channel signal, and its `.efm.meta` index assigns the t-values to video frames (CVBS spec, EFM extension). ld-creator does not encode CIRC, subcode or sectors: it records the t-values it is given, so EFM digital audio and EFM data are the same here. The step is the same on NTSC and PAL; only the frame spans and the time origin differ (*The equations*). On PAL a project with EFM must not also name `input.audio_pair`: a PAL disc with EFM records no analogue audio subcarriers (IEC 60856 Amendment 2 §13.4).

Each run is placed on the channel-bit clock, from its stretch's start, by the `.efm` timing contract in videosynth's high-level design at the pinned revision (the frame spans, the rows, the gaps of an `efm_data` stream; see [Input files](../reference/input-files.md)). The NRZ level \(u\) is ±1 on a run, alternating, with the first run of each stretch at +1, and 0 in a gap or outside the stream. The +1 start is a Model choice: EFM is read by its transitions, so the polarity does not change what is decoded. The 0 outside the stream is a Model choice too: the disc carries no EFM there, as the video is at blanking (0 IRE on NTSC, 0 mV on PAL) outside the run. The runs read also cover the lead-in, about 3 ms before the run, that [EFM signal shaping](efm-signal-shaping.md) starts its filters from.

Before the run, and with `--validate`, the stream is checked against its index and the video: each frame's channel-bit budget (the timing contract), the t-values 3–11 (IEC 60908), and no doubt flags (CVBS spec, EFM extension; a doubted t-value is not a truth to record).

### The equations

Channel bit 0, the first bit of the first frame sync, is at video frame 0's first stored sample, the instant the CVBS spec gives WAV sample 0 (videosynth's `.efm` timing contract), and the bit clock is locked to the line rate (IEC 60857 Amendment 2 §13.2; IEC 60856 Amendment 2 §13.2). On NTSC, bit \(b\) of a run that starts at frame \(F\) is therefore at (Derived)

\[
f_{bit} = 98\,F_s = \tfrac{343\,343}{1250}\,f_H = 4\,321\,800\ \text{bit/s}, \qquad t_b = \frac{57/90}{4f_{sc}} + \frac{b}{f_{bit}} - F\cdot\frac{1001}{30\,000}\ \text{s}
\]

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(F_s\) | Digital audio sample rate | \(\tfrac{7007}{2500}\,f_H = 44\,100\) Hz exactly | IEC 60857 Amendment 2 §13.2 |
| \(f_{bit}\) | Channel bit rate | 98 \(F_s\) = 4 321 800 bit/s | Derived: an EFM frame of 588 channel bits carries 6 stereo samples (IEC 60908), so 98 bits per sample period |
| \(f_H\) | NTSC line rate | 4.5 MHz / 286 | SMPTE 170M-2004 |
| 1001/30 000 s | NTSC frame period | 33.37 ms | SMPTE 170M-2004 |
| \(\frac{57/90}{4f_{sc}}\) | The first stored video sample's time | 44.2 ns | CVBS spec ([Programme input](programme-input.md)) |

That gives \(f_{bit} \cdot \tfrac{1001}{30\,000}\ \text{s} / 588\) = 245.245 EFM frames per video frame, and 49 049 EFM frames every 200 video frames.

**On PAL** \(F_s = \tfrac{1764}{625} f_H\) = 44 100 Hz exactly (IEC 60856 Amendment 2 §13.2), so every PAL frame holds exactly 1764 samples of 44.1 kHz, 294 EFM frames and 172 872 channel bits. There is no multi-frame sequence, unlike NTSC's 1471/1472 samples over 100 frames. Video frame \(k\)'s span starts at EFM frame \(A_k = 294k\), channel bit 172 872 \(k\). Channel bit 0 is at the PAL stored origin, ½ of a 4fsc sample after 0H of frame line 1 ([Programme input](programme-input.md)), so (Derived)

\[
f_{bit} = 98\,F_s = \tfrac{172\,872}{625}\,f_H = 4\,321\,800\ \text{bit/s}, \qquad t_b = \frac{1/2}{4f_{sc}} + \frac{b}{f_{bit}} - \frac{F}{25}\ \text{s}
\]

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(F_s\) | Digital audio sample rate | \(\tfrac{1764}{625}\,f_H = 44\,100\) Hz exactly | IEC 60856 Amendment 2 §13.2 |
| \(f_{bit}\) | Channel bit rate | 98 \(F_s\) = 4 321 800 bit/s, the same as NTSC's | Derived, as above |
| \(f_H\) | PAL line rate | 15 625 Hz | CVBS spec, `PAL` preset |
| 1/25 s | PAL frame period | 40 ms | CVBS spec, `PAL` preset |
| \(\frac{1/2}{4f_{sc}}\) | The first stored video sample's time | 28.19 ns | CVBS spec, `PAL` stored-origin rule ([Programme input](programme-input.md)) |

The `.efm` timing contract and the gap rules are the same as on NTSC.

### Numerical settings

| Setting | Value | Why |
|---------|-------|-----|
| Grid | Every transition lies on a grid shared with the modelling-rate samples: NTSC 1/(18 865 \(F_m\)), 0.62 ps; PAL 1/(28 812 \(F_m\)), 0.33 ps, at PAL's \(F_m\) = 6 × 4fsc = 106 406 850 Hz | Derived: on NTSC \(F_m/f_{bit} = 75\,000/3773\), and the datum is 19/5 modelling-rate samples after 0H; on PAL \(F_m/f_{bit} = 709\,379/28\,812\), and the datum is 3 modelling-rate samples (½ of a 4fsc sample) after 0H. So every bit and every sample lands on the grid. Each run's length and each sample's time is an exact number of grid units, so no timing error accumulates |

## Settings

| Block | Keys |
|-------|------|
| [`input`](../reference/project-file.md#input) | `efm_path`: the `.efm` file; its `.efm.meta` is beside it |

## Checking it

The `efm_input` [diagnostic tap](../reference/diagnostic-taps.md) writes the runs on the channel-bit clock.

## Technical detail

[E1 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/e01-efm-input.md){target="_blank"}: the index, the stream checks and the timing contract.
