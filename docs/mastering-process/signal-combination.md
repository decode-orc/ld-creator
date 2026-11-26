# Signal Combination

Step 6 of 14 · Mastering signal processing · previous: [FM modulation](fm-modulation.md) · next: [Recording limiter](recording-limiter.md)

!!! warning "Planned"
    ld-creator does not yet model audio or EFM, so this step passes the video carrier through unchanged.

## In real mastering

On a disc with sound, the two analogue audio subcarriers, and on later discs the EFM digital audio, are added to the video carrier by **symmetrical double-edge pulse-width modulation** (IEC 60857 §7.2.1; Amendment 2 §13.1.5). They do not add to the carrier like a mixer. Instead they shift its zero crossings, moving each rising and falling crossing of a cycle by equal amounts in opposite directions. That changes the ratio of pit length to land length (the duty cycle) and leaves the pit spacing, which carries the video, untouched.

## What ld-creator does

The [recording limiter](recording-limiter.md) places each pit edge where the carrier crosses a **slice level**. This step supplies that level:

- video only: the slice level is exactly zero, so the pits occupy half of the track;
- with audio or EFM (planned): the slice level follows their signals, at the §7.2.2 level of −26 dB for audio and −27 dB for EFM.

## Settings

None yet.

## Technical detail

[S6 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s06-recording-signal-combiner.md){target="_blank"}.
