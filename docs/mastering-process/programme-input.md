# Programme Input

Step 1 of 20 · Programme · [Mastering flow](mastering-flow.md) · next: [Rate conversion](rate-conversion.md)

## In real mastering

A mastering facility receives the programme as composite video on tape. Everything after this point carries that recording into the disc.

## What ld-creator does

ld-creator reads the programme from a [CVBS file](../reference/input-files.md) and its `.meta`, normally written by videosynth. Because videosynth generates the signal exactly, this recording is the **truth** that a round trip compares the decoded video against.

Each stored sample is decoded to its 10-bit value and converted to IRE, the unit the rest of the flow works in:

\[
\text{IRE} = 100 \cdot \frac{v - v_b}{v_w - v_b}
\]

The levels are fixed: blanking 240 and white 800 (SMPTE 244M-2003 §4.2.1), the levels of the NTSC preset; no `.meta` key overrides them. By the IEC 60857 §9.1.6 note, 100 IRE is the amplitude from blanking to white. Samples outside the 10-bit range, which the LaserVision VBI signals need below sync tip, are carried through unclipped. Only the `CVBS_U10_4FSC` and `CVBS_S16_4FSC` encodings can store them.

The video stays at its file rate, four times the colour subcarrier (4fsc ≈ 14.32 MHz, SMPTE 170M-2004 and the CVBS file format specification's `NTSC` preset).

### The equations

**Decoding.** Each sample is a 16-bit little-endian word \(w\). Its encoding says how \(w\) maps back to the 10-bit value \(v\) (CVBS file format specification, sample-encoding presets); \(w_s\) is the same word read as a signed number:

| Encoding | \(v\) from the stored word |
|----------|----------------------------|
| `CVBS_U10_4FSC` | \(v = w_s\) |
| `CVBS_U16_4FSC` | \(v = w / 64\) |
| `CVBS_S16_4FSC` | \(v = w_s / 32 + v_b\) |
| `CVBS_TPG21_4FSC` | \(v = w_s / 64 + 508\) |

\(v\) is kept as a double-precision number, never rounded or clamped (Model choice, see Numerical settings).

**Conversion to IRE.** The conversion above follows from the IEC 60857 §9.1.6 note (100 IRE from blanking to white) and the SMPTE 244M-2003 levels. With those levels it is \(\text{IRE} = (v - 240)/5.6\). So, from this equation, the SMPTE 244M-2003 codes for sync tip (16), black (282), white (800) and peak (1019) are −40, +7.5, 100 and 139.1 IRE.

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(v_b\) | Blanking level, 10-bit | 240 | SMPTE 244M-2003 §4.2.1 |
| \(v_w\) | White level, 10-bit | 800 | SMPTE 244M-2003 §4.2.1 |
| 100 | IRE from blanking to white | 100 IRE | IEC 60857 §9.1.6 note |
| 64, 32 | Storage scales of the 16-bit encodings | 64 (`U16`, `TPG21`), 32 (`S16`) | [CVBS file format specification](https://github.com/decode-orc/cvbs-file-format-specification){target="_blank"}, sample-encoding presets |
| 508 | Offset of `CVBS_TPG21_4FSC` | 508 | CVBS file format specification, sample-encoding presets |

**Timing.** The colour subcarrier and the sampling rate follow from the line frequency:

\[
f_H = \frac{4.5\ \text{MHz}}{286}, \qquad f_{sc} = \frac{455}{2} f_H, \qquad 4f_{sc} = 14\,318\,181.82\ \text{Hz}
\]

Each line is 910 samples and each frame 525 lines, with no gaps, so a frame is 477 750 samples. Sample 0 of each stored line is the first sampling instant at or after the line's 0H, which falls 57/90 of a sample period before it. So sample \(n\), counted from the first frame read, is at

\[
t_n = \frac{n + 57/90}{4f_{sc}}
\]

with \(t = 0\) at 0H of line 1 of the first frame read. This is Derived from the CVBS file format specification's stored-line alignment, the 910-sample line and the 525-line frame.

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(f_H\) | Line frequency | 15 734.27 Hz | SMPTE 170M-2004 |
| \(f_{sc}\) | Colour subcarrier | 3 579 545.45 Hz (315/88 MHz) | SMPTE 170M-2004 |
| \(4f_{sc}\) | Sampling rate | 14 318 181.82 Hz | CVBS file format specification, `NTSC` preset |
| 910 | Samples per line | 910 | CVBS file format specification, `NTSC` preset |
| 525 | Lines per frame | frame rate \(f_H/525 = 30000/1001\) Hz | SMPTE 170M-2004 |
| 57/90 | 0H to stored sample 0, in sample periods | 57/90 | CVBS file format specification, `NTSC` stored line alignment |
| \(n\) | Sample index from the first frame read | — | — |

### Numerical settings

| Setting | Value | Why |
|---------|-------|-----|
| Arithmetic | Double precision, no clamping | Model choice. The conversion is exact to below 10⁻¹² IRE, and values below sync tip or above peak survive for the VBI signals |
| Block size | 31 850 samples (35 NTSC lines), cut at each frame boundary; a block need not hold whole lines | Model choice. Affects memory and speed only; the output is the same for any block size |
| Partial frame | Rejected, naming the frame | Model choice: a short frame is reported instead of padded. A file must hold whole 477 750-sample frames, and as many as the `.meta` declares |

## Settings

| Block | Keys |
|-------|------|
| [`input`](../reference/project-file.md#input) | `video_path`, `first_frame`, `frame_count` |

Only NTSC composite video at 4fsc is accepted: the `.meta` must give the `NTSC` preset, `composite` signal type, a time-base-stable signal state (`STANDARD_STABLE_LOCKED` or `STANDARD_STABLE_UNLOCKED`, so that the 910-sample line and the time origin above hold) and one of the four encodings above. The analogue audio (`input.audio_pair`, a channel pair's WAV beside the `.cvbs`) and the EFM (`input.efm_path`) are read alongside it; [Signal combination](signal-combination.md) describes how they are recorded.

## Checking it

The `cvbs_input` [diagnostic tap](../reference/diagnostic-taps.md) writes the video in IRE at 4fsc.

## Technical detail

[S1 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s01-cvbs-input.md){target="_blank"}: the sample encodings and the conversion.
