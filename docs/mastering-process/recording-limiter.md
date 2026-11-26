# Recording Limiter

Step 7 of 14 · Laser beam recorder · previous: [Signal combination](signal-combination.md) · next: [Disc cutting](disc-cutting.md)

## In real mastering

A LaserDisc's pits are either there or not: the cut has two levels only. So the recorder does not record the carrier's waveform. It switches its laser on and off with a **limited** (two-level) copy of the carrier, and the information is carried entirely by the times at which the laser switches.

## What ld-creator does

Each laser switching time is where the carrier crosses the [slice level](signal-combination.md), zero for video alone. The laser is on, cutting a pit, while the carrier is above it:

![The carrier, the laser switching at each zero crossing, and the pits cut](images/recording-limiter.svg)

With video only, the crossings are where the carrier phase φ = (k + ½)π. ld-creator solves each one exactly from the [FM modulator's](fm-modulation.md) phase, to well within the 4 ps budget that keeps the decoded video's error negligible.

From here until the [optical readout](optical-readout.md), the disc is carried as a list of these edges, not as samples. Nothing is lost to sampling on the way.

Which half of each cycle becomes the pit is not stated by any source. ld-creator cuts the pit where the carrier is above the slice level. An FM decoder cannot tell the difference, so the choice cannot change the decoded video.

## Settings

None.

## Checking it

The `recording_limiter` [diagnostic tap](../reference/diagnostic-taps.md) writes every switching time and its direction.

## Technical detail

[S7 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s07-recording-limiter.md){target="_blank"}: the root finding and its error budget.
