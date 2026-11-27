# Playback Mechanics

Step 10 of 14 · Player · previous: [Replication](replication.md) · next: [Optical readout](optical-readout.md)

## In real playback

The player spins the disc, and its servos keep the reading spot focused and on the track. Mechanical imperfections move the spot relative to the pits. A disc's track may not be centred on its hole, the disc may sit slightly tilted, and the focus is never perfect.

## What ld-creator does

This step decides which point of the track is under the reading spot at each moment of playback. It also passes the focus, tilt and tracking offset to the [optical readout](optical-readout.md).

At the ideal setting the player is locked to the disc: playback time equals recording time, and the spot follows the track exactly as it was cut.

The player model for the effects below has no tangential correction. The spindle turns at its nominal speed, which is how IEC 60857 §4.18 and §4.19 are measured, so the RF carries the disc's whole time-base error. A decoder's time-base correction has to remove it.

### Eccentricity and time-base error

If the track's centre is a distance *e* from the spindle axis, the track passes the spot faster on one side of the disc and slower on the other, once per revolution:

![An off-centre track, and the time error and carrier shift it gives over one revolution](images/eccentricity.svg)

- Every frequency in the RF, the carrier and the line rate alike, swings by ±*e*/*r*. At 55 mm and 51.7 µm that is ±0.094 %, or ±0.63 IRE at blanking.
- The time at which each part of the track is read swings by 2*r*·asin(*e*/*r*)/*v* peak to peak: 9.65 µs for 50 µm at 55 mm (CAV).

A separate sinusoidal **time-base error** can be added at any frequency. It stands for any other cause, such as a spindle speed error.

The total is checked against IEC 60857 §4.19.1: 10 µs peak to peak at 55 mm, and 4 µs (CAV) or 10 µs (CLV) at 145 mm, with a 12 dB per octave roll-off above 30 Hz. In CAV this limit is reached before the §4.18.1 radial-deviation limit of 160 µm per revolution: at 55 mm it allows *e* up to 51.8 µm. The [project file reference](../reference/project-file.md#playback_mechanics) gives the exact rule.

### Focus error and tilt

The reading spot is focused through the 1.2 mm substrate. If the information plane is out of focus, or the disc is tilted against the optical axis, the spot spreads:

![The reading cone in focus, out of focus, and through a tilted disc](images/focus-and-tilt.svg)

- A **focus error** blurs the spot, lowering the readout's response a little, more at high spatial frequencies. IEC 60857 §11.3.2 allows ±1.3 µm at the inner radius (CAV) and ±2.5 µm at the outer.
- A **tilt** makes light cross the substrate at a slant, which gives the spot a comet-shaped aberration (coma). Tilt across the track (radial) and along it (tangential) are set separately. A tangential tilt makes the spot lopsided along the track, so it delays the RF slightly as well as blurring it. §11.3.1 allows a combined tilt of 10 mrad.

Both are static over a run. Focus changes during playback, the vertical deviation of §4.16, are followed by the player's focus servo and are not modelled. The [optical readout](optical-readout.md) page shows how much each one changes the response. A positive radial tilt tilts the disc normal outward.

### Tracking offset

The tracking servo keeps the spot on the track, but a real player holds it slightly off the centre. `tracking_offset_um` sets a static offset, positive outward. It moves the spot off its own pits, so the signal falls slightly (−0.19 dB at 0.1 µm with 0.8 µm pits), and towards one neighbour and away from the other, which changes the [crosstalk](optical-readout.md#crosstalk).

Pits read as stripes span every track, so the offset needs [pit geometry](replication.md#pit-geometry). IEC 60857 sets no limit on it; the range is ±0.5 µm.

## Settings

| Block | Keys |
|-------|------|
| [`playback_mechanics`](../reference/project-file.md#playback_mechanics) | `eccentricity_um`, `eccentricity_phase_deg`, `time_base_error_us_pp`, `time_base_error_hz`, `time_base_error_phase_deg`, `focus_error_um`, `radial_tilt_mrad`, `tangential_tilt_mrad`, `tracking_offset_um`. All 0 by default |

Focus error, tilt and tracking offset cannot be combined with the diagnostic `player_front_end.mtf_equaliser: inverse`, which inverts the nominal readout only.

## Checking it

The `playback_mechanics` [diagnostic tap](../reference/diagnostic-taps.md) writes the playback time at which the spot reaches each pit edge.

## Technical detail

[S10 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s10-playback-mechanics.md){target="_blank"}: the eccentric geometry, the reading of §4.19.1, the limits and the tracking offset.
