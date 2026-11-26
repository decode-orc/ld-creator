# Programme Input

Step 1 of 14 · Programme · [Mastering flow](mastering-flow.md) · next: [Rate conversion](rate-conversion.md)

## In real mastering

A mastering facility receives the programme as composite video on tape. Everything after this point carries that recording into the disc.

## What ld-creator does

ld-creator reads the programme from a [CVBS file](../reference/input-files.md) and its `.meta`, normally written by videosynth. Because videosynth generates the signal exactly, this recording is the **truth** that a round trip compares the decoded video against.

Each stored sample is decoded to its 10-bit value and converted to IRE, the unit the rest of the flow works in:

```
IRE = 100 · (v − blanking) / (white − blanking)
```

The levels are those of the NTSC preset, blanking 240 and white 800 (SMPTE 244M), unless the `.meta` overrides them. By IEC 60857 §9.1.6, 100 IRE is the amplitude from blanking to white. Samples outside the 10-bit range, which the LaserVision VBI signals need below sync tip, are carried through unclipped.

The video stays at its file rate, four times the colour subcarrier (4fsc ≈ 14.32 MHz).

## Settings

| Block | Keys |
|-------|------|
| [`input`](../reference/project-file.md#input) | `video_path`, `first_frame`, `frame_count` |

Only NTSC composite video at 4fsc is accepted. Analogue audio and EFM inputs are planned.

## Checking it

The `cvbs_input` [diagnostic tap](../reference/diagnostic-taps.md) writes the video in IRE at 4fsc.

## Technical detail

[S1 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s01-cvbs-input.md){target="_blank"}: the sample encodings and the conversion.
