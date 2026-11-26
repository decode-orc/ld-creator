# Group-delay Pre-distortion

Step 3 of 14 · Mastering signal processing · previous: [Rate conversion](rate-conversion.md) · next: [Pre-emphasis](pre-emphasis.md)

## In real mastering

A player's video low-pass filter delays high video frequencies more than low ones. That would smear colour against brightness. So the mastering chain gives the recorded video the **opposite** distortion, advancing the high frequencies, and the player's output comes out flat. IEC 60857 §9.1.7 specifies the pre-distortion "to equalize the group delay distortion of the playback low-pass filter".

## What ld-creator does

The video passes through a filter with a flat magnitude and the group delay of §9.1.7, relative to 0.5 MHz:

![The §9.1.7 delay against frequency, with the Figure 8 tolerance band](images/group-delay.svg)

| f (MHz) | Delay (ns) | Tolerance (ns) |
|---------|-----------|----------------|
| 0.5 | 0 (reference) | — |
| 2 | −15 | ±15 |
| 3 | −45 | ±15 |
| 3.58 | −80 | ±15 |
| 4 | −135 | ±30 |
| 4.2 | −200 | ±50 |

Between the table points the delay follows a smooth curve through them, which stays inside the Figure 8 band. The filter is designed from the table each time a run starts. A filter cannot advance a signal, so it is built with a constant extra delay, which ld-creator then removes exactly. A 0.5 MHz component therefore leaves with no delay at all.

## Settings

| Block | Keys |
|-------|------|
| [`group_delay_predistorter`](../reference/project-file.md#group_delay_predistorter) | `enabled`, `delay_ns` |

`delay_ns` can be changed to test a decoder against a different pre-distortion; values outside the Figure 8 band are reported as out of tolerance. `enabled: false` is out of tolerance too, because §9.1.7 says the pre-distortion "shall" be applied.

## Checking it

The `group_delay_predistorter` [diagnostic tap](../reference/diagnostic-taps.md) writes the video after this step.

## Technical detail

[S3 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s03-group-delay-predistorter.md){target="_blank"}: the filter design and its measured delays.
