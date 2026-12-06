# Programme Input

Step 1 of 20 · Programme · [Mastering flow](mastering-flow.md) · next: [Rate conversion](rate-conversion.md)

## In real mastering

A mastering facility receives the programme as composite video on tape. Everything after this point carries that recording into the disc.

## What ld-creator does

ld-creator reads the programme from a [CVBS file](../reference/input-files.md) and its `.meta`, normally written by videosynth. Because videosynth generates the signal exactly, this recording is the **truth** that a round trip compares the decoded video against.

The `.meta` preset sets the standard for the whole run: `NTSC` makes an IEC 60857 disc, `PAL` an IEC 60856 disc. A project cannot override it.

Each stored sample is decoded to its 10-bit value and converted to the unit the rest of the flow works in: IRE on NTSC,

\[
\text{IRE} = 100 \cdot \frac{v - v_b}{v_w - v_b}
\]

and mV on PAL:

\[
\text{mV} = 700 \cdot \frac{v - v_b}{v_w - v_b}
\]

The levels are fixed by the preset; no `.meta` key overrides them. On NTSC they are blanking 240 and white 800 (SMPTE 244M-2003 §4.2.1), and by the IEC 60857 §9.1.6 note, 100 IRE is the amplitude from blanking to white. On PAL they are blanking 256 and white 844 (EBU Tech. 3280-E, through the CVBS file format specification's `PAL` preset), with blanking at 0 mV and white at 700 mV; sync tip is −300 mV. IEC 60856 §9.2.2 and §9.2.3 give the same levels as a % scale (sync tip 0 %, blanking 30 %, white 100 %), so % = 30 + mV/10. Samples outside the 10-bit range, which the LaserVision VBI signals need below sync tip, are carried through unclipped. Only the `CVBS_U10_4FSC` and `CVBS_S16_4FSC` encodings can store them.

The video stays at its file rate, four times the colour subcarrier: 4fsc ≈ 14.32 MHz on NTSC (SMPTE 170M-2004 and the CVBS file format specification's `NTSC` preset), 4fsc = 17 734 475 Hz on PAL (the `PAL` preset).

### The PAL pilot burst

A PAL LaserVision disc carries a pilot burst on every sync pulse: a 3.75 MHz (240 fH) sine superimposed on the sync level, 600 mV peak to peak, which a player uses to correct its time base (IEC 60856 §9.1.2, Figures 6 and 6a). IEC 60856 §9.1.1 makes it part of the recorded video signal, so it arrives in the input as videosynth wrote it and passes through the mastering stages as any video does. ld-creator neither adds nor checks it. Its trough, −600 mV, is code −248, below the 10-bit range, which is why a PAL input must use an encoding that stores negative values (see Settings).

### The equations

**Decoding.** Each sample is a 16-bit little-endian word \(w\). Its encoding says how \(w\) maps back to the 10-bit value \(v\) (CVBS file format specification, sample-encoding presets); \(w_s\) is the same word read as a signed number:

| Encoding | \(v\) from the stored word |
|----------|----------------------------|
| `CVBS_U10_4FSC` | \(v = w_s\) |
| `CVBS_U16_4FSC` | \(v = w / 64\) |
| `CVBS_S16_4FSC` | \(v = w_s / 32 + v_b\) |
| `CVBS_TPG21_4FSC` | \(v = w_s / 64 + 508\) |

\(v_b\) is the standard's blanking code: 240 on NTSC, 256 on PAL (tables below). \(v\) is kept as a double-precision number, never rounded or clamped (Model choice, see Numerical settings).

**Conversion to IRE (NTSC).** The conversion above follows from the IEC 60857 §9.1.6 note (100 IRE from blanking to white) and the SMPTE 244M-2003 levels. With those levels it is \(\text{IRE} = (v - 240)/5.6\). So, from this equation, the SMPTE 244M-2003 codes for sync tip (16), black (282), white (800) and peak (1019) are −40, +7.5, 100 and 139.1 IRE.

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(v_b\) | Blanking level, 10-bit | 240 | SMPTE 244M-2003 §4.2.1 |
| \(v_w\) | White level, 10-bit | 800 | SMPTE 244M-2003 §4.2.1 |
| 100 | IRE from blanking to white | 100 IRE | IEC 60857 §9.1.6 note |
| 64, 32 | Storage scales of the 16-bit encodings | 64 (`U16`, `TPG21`), 32 (`S16`) | [CVBS file format specification](https://github.com/decode-orc/cvbs-file-format-specification){target="_blank"}, sample-encoding presets |
| 508 | Offset of `CVBS_TPG21_4FSC` | 508 | CVBS file format specification, sample-encoding presets |

**Conversion to mV (PAL).** With the PAL levels the conversion is \(\text{mV} = (v - 256) \cdot 25/21\): each 10-bit code is 25/21 mV. Black is at blanking (PAL has no setup).

| Level | Code \(v\) | mV |
|-------|------------|----|
| Sync tip | 4 | −300 |
| Blanking, black | 256 | 0 |
| White | 844 | 700 |
| Peak (with chroma) | 1019 | 908.33 |
| Pilot burst trough, nominal | −248 | −600 |

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(v_b\) | Blanking level, 10-bit | 256 | EBU Tech. 3280-E, CVBS file format specification `PAL` preset |
| \(v_w\) | White level, 10-bit | 844 | EBU Tech. 3280-E, CVBS file format specification `PAL` preset |
| 700 | mV from blanking to white | 700 mV | IEC 60856 §9.2.2, §9.2.3 (blanking 30 %, white 100 %) |
| 25/21 | mV per 10-bit code | 700/(844 − 256) | Derived from the two levels |

**Timing (NTSC).** The colour subcarrier and the sampling rate follow from the line frequency:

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

**Timing (PAL).** On PAL the subcarrier is not a whole number of half-cycles per line, so the 4fsc samples are not locked to the lines:

\[
f_H = 15\,625\ \text{Hz}, \qquad f_{sc} = \left(\frac{1135}{4} + \frac{1}{625}\right) f_H, \qquad 4f_{sc} = 17\,734\,475\ \text{Hz}
\]

A frame is 625 lines and 709 379 samples, exactly 1/25 s, so a line is 1135.0064 samples. The first stored sample of each frame is the first sampling instant after 0H of frame line 1, and 0H falls midway between two samples. So sample \(n\), counted from the first frame read, is at

\[
t_n = \frac{n + 1/2}{4f_{sc}}
\]

with \(t = 0\) at 0H of frame line 1 of the first frame read. Within a frame the sync edge moves 4/625 of a sample (0.36 ns) later in the sample grid per line and returns to midway between samples at the next frame.

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(f_H\) | Line frequency | 15 625 Hz | CVBS file format specification, `PAL` preset |
| \(f_{sc}\) | Colour subcarrier | 4 433 618.75 Hz | CVBS file format specification, `PAL` preset |
| \(4f_{sc}\) | Sampling rate | 17 734 475 Hz | CVBS file format specification, `PAL` preset |
| 709 379 | Samples per frame | \(4f_{sc}/25\) | CVBS file format specification, `PAL` preset |
| 1/2 | 0H of frame line 1 to stored sample 0, in sample periods | 1/2 | CVBS file format specification, `PAL` stored-origin rule |

### Numerical settings

| Setting | Value | Why |
|---------|-------|-----|
| Arithmetic | Double precision, no clamping | Model choice. The conversion is exact to below 10⁻¹² IRE (NTSC) and within 2 × 10⁻¹³ mV (PAL; 25/21 is not a binary fraction), and values below sync tip or above peak survive for the VBI signals and the PAL pilot burst |
| Block size | 31 850 samples (35 NTSC lines), cut at each frame boundary; a block need not hold whole lines | Model choice. Affects memory and speed only; the output is the same for any block size. PAL lines are not whole samples, so blocks are counted in samples on both standards |
| Partial frame | Rejected, naming the frame | Model choice: a short frame is reported instead of padded. A file must hold whole frames (477 750 samples NTSC, 709 379 PAL), and as many as the `.meta` declares |

## Settings

| Block | Keys |
|-------|------|
| [`input`](../reference/project-file.md#input) | `video_path`, `first_frame`, `frame_count` |

Composite video at 4fsc is accepted: the `.meta` must give the `NTSC` or `PAL` preset, `composite` signal type, a time-base-stable signal state (`STANDARD_STABLE_LOCKED` or `STANDARD_STABLE_UNLOCKED`, so that the frame length and the time origin above hold) and an accepted encoding. NTSC accepts all four encodings above. PAL accepts only `CVBS_U10_4FSC` and `CVBS_S16_4FSC`, the two that can store the pilot burst's trough; `CVBS_U16_4FSC` and `CVBS_TPG21_4FSC` would clip it at sync and are refused, citing IEC 60856 §9.1.2. `PAL_M` and `SECAM` are refused. `first_frame` and `frame_count` count frames of the file's standard.

On both standards, the analogue audio (`input.audio_pair`, a channel pair's WAV beside the `.cvbs`; [Audio input](audio-input.md)) and the EFM (`input.efm_path`; [EFM input](efm-input.md)) are read alongside the video; [Signal combination](signal-combination.md) describes how they are recorded.

!!! note "PAL: analogue audio or EFM"
    A PAL disc carries the analogue audio or the EFM, never both: on a PAL disc with EFM "the analogue audio subcarriers shall not be recorded" (IEC 60856 Amendment 2 §13.4). A PAL project that names both `input.audio_pair` and `input.efm_path` is a validation error, which `allow_out_of_tolerance` cannot waive. An NTSC project can name both.

## Checking it

The `cvbs_input` [diagnostic tap](../reference/diagnostic-taps.md) writes the video at 4fsc, in IRE on NTSC and in mV on PAL; its descriptor records the unit and the standard.

## Technical detail

[S1 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s01-cvbs-input.md){target="_blank"}: the sample encodings and the conversion, with a PAL (IEC 60856) section.
