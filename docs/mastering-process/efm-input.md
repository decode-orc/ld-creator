# EFM Input

Step 10 of 20 · EFM · previous: [Audio FM modulation](audio-fm-modulation.md) · next: [EFM signal shaping](efm-signal-shaping.md)

## In real mastering

On a disc with digital sound, an EFM encoder (the compact-disc system's eight-to-fourteen modulation, IEC 60908) turns the digital audio, or data, into a stream of channel bits at 4.3218 Mbit/s, locked to the video's line rate (IEC 60857 Amendment 2 §13.2). The stream is a sequence of runs between transitions, each 3 to 11 bits long.

## What ld-creator does

Off unless `input.efm_path` names an `.efm` file. The file holds one t-value per byte, the run length 3–11 between two transitions of the NRZI channel signal, and its `.efm.meta` index assigns the t-values to video frames. ld-creator does not encode CIRC, subcode or sectors: it records the t-values it is given, so EFM digital audio and EFM data are the same here.

Each run is placed on the channel-bit clock, from its stretch's start, by videosynth's timing contract (the frame spans, the rows, the gaps of an `efm_data` stream; see [Input files](../reference/input-files.md)). The NRZ level \(u\) is ±1 on a run, alternating, with the first run of each stretch at +1, and 0 in a gap or outside the stream. Since EFM is read by its transitions, the polarity does not change what is decoded.

Before the run, and with `--validate`, the stream is checked against its index and the video: each frame's channel-bit budget, the t-values 3–11, and no doubt flags.

### The equations

Channel bit 0, the first bit of the first frame sync, is at video frame 0's first stored sample, and the bit clock is locked to the line rate (Amendment 2 §13.2). Bit \(b\) of a run that starts at frame \(F\) is at

\[
f_{bit} = 98\,F_s = \tfrac{343\,343}{1250}\,f_H = 4\,321\,800\ \text{bit/s}, \qquad t_b = \frac{57/90}{4f_{sc}} + \frac{b}{f_{bit}} - F\cdot\frac{1001}{30\,000}\ \text{s}
\]

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(F_s\) | Digital audio sample rate | \(\tfrac{7007}{2500}\,f_H = 44\,100\) Hz exactly | Amendment 2 §13.2 |
| \(f_{bit}\) | Channel bit rate | 98 \(F_s\) = 4 321 800 bit/s | IEC 60908 |
| \(f_H\) | NTSC line rate | 4.5 MHz / 286 | SMPTE 170M |
| \(\frac{57/90}{4f_{sc}}\) | The first stored video sample's time | 44.2 ns | CVBS spec ([Programme input](programme-input.md)) |

That gives 245.245 EFM frames per video frame, and 49 049 EFM frames every 200 video frames.

### Numerical settings

| Setting | Value | Why |
|---------|-------|-----|
| Grid | Every transition lies on a grid of 1/(18 865 \(F_m\)), 0.62 ps, shared with the modelling-rate samples | Each run's length and each sample's time is an exact number of grid units, so no timing error accumulates |

## Settings

| Block | Keys |
|-------|------|
| [`input`](../reference/project-file.md#input) | `efm_path`: the `.efm` file; its `.efm.meta` is beside it |

## Checking it

The `efm_input` [diagnostic tap](../reference/diagnostic-taps.md) writes the runs on the channel-bit clock.

## Technical detail

[E1 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/e01-efm-input.md){target="_blank"}: the index, the stream checks and the timing contract.
