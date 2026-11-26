# Disc Cutting

Step 8 of 14 · Laser beam recorder · previous: [Recording limiter](recording-limiter.md) · next: [Replication](replication.md)

## In real mastering

The laser beam recorder writes the programme into a layer of photoresist on a rotating glass master. A focused laser spot moves steadily outward while the master turns, tracing a spiral, so recording time becomes position on the disc. Where the laser was on, the developed resist washes away and leaves a pit.

## What ld-creator does

### The spiral track

Each laser switching time from the [recording limiter](recording-limiter.md) becomes a pit edge at a position along the spiral, its arc length, and at a radius:

![The spiral track and the CAV and CLV speed laws](images/cutting-spiral.svg)

| Format | Rotation | Radius after time t |
|--------|----------|---------------------|
| CAV | One revolution per frame (IEC 60857 §4.7.1), so the track passes the spot faster at larger radii: 10.4 m/s at 55 mm, 27.3 m/s at 145 mm | r₀ + p·fr·t |
| CLV | Constant track speed, 10.1–11.4 m/s (§4.7.2); the disc slows as the radius grows | √(r₀² + p·v·t/π) |

The track speed matters later. The [optical readout](optical-readout.md) loses more of the signal where the pits are packed closer together, which in CAV is the inner radius.

At the ideal setting each switching time becomes a perfectly sharp pit edge, with no change in length.

### Cutting exposure

A real cutting spot is not a point. Its light spreads, so the resist's exposure rises and falls gradually around each switching time, and a pit forms only where the exposure passes the resist's development threshold. With `exposure_model: gaussian_spot`, ld-creator models that: a Gaussian spot of 0.6 µm full width at half maximum by default (BBC RD 1986/01 §3.6), and a threshold at half of a long pit's exposure by default (the half-peak rule of US 4,456,914).

![The laser pattern, the exposure it gives, and the pits cut at two thresholds](images/cutting-exposure.svg)

What changes:

- **At the default threshold, ½**, a long pit keeps its length. Pits and lands that are short compared with the spot, or much shorter or longer than their neighbours, move slightly, because the exposures of neighbouring pits overlap.
- **A lower threshold** lengthens every pit and shortens every land by the same amount: +64 nm at 0.45 and +129 nm at 0.4 with the 0.6 µm spot. The pits then occupy more than half the track, which adds a second harmonic to the carrier. A higher threshold does the opposite.
- **A pit or land too short to develop** is not cut, and both its edges vanish. A setting that would lose one edge of a pit without the other stops the run with an error.

IEC 60857 gives no tolerance for the cutting spot or threshold.

## Settings

| Block | Keys |
|-------|------|
| [`disc_cutter`](../reference/project-file.md#disc_cutter) | `format`, `start_radius_mm`, `track_pitch_um` (1.4–2.0 µm in tolerance, §4.15), `linear_velocity_m_s` (CLV only), `exposure_model`, `cutting_spot_fwhm_um`, `exposure_threshold` |

The run must end at or inside 145 mm (§4.12); ld-creator checks this against the input's length before it starts.

The exposure model adds about 10–15 % to a run's time.

## Checking it

The `disc_cutter` [diagnostic tap](../reference/diagnostic-taps.md) writes each pit edge's arc length, radius and direction.

## Technical detail

[S8 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s08-disc-cutter.md){target="_blank"}: the spiral equations and the derivation of the exposure model.
