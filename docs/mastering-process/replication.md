# Replication

Step 9 of 14 · Factory · previous: [Disc cutting](disc-cutting.md) · next: [Playback mechanics](playback-mechanics.md)

## In real mastering

The developed glass master is electroplated with nickel to make a metal master. Further electroforming generations lead to the stampers, which mould the pits into a transparent plastic substrate. The substrate is coated with a reflective layer, and two of them are bonded back to back. The player reads each side through its substrate, so it sees each pit as a small relief in the reflective layer.

![Glass master, metal master, stamper and pressed disc in cross-section](images/replication.svg)

## What ld-creator does

At the ideal setting the pressed disc is an **exact copy** of the master: every pit edge is where the cutter put it. Measurements of real pressed discs found their resolution limited by the reading optics, not by mastering or pressing (BBC RD 1986/01 §3.7).

At the ideal setting the pits have no width or depth. The [optical readout](optical-readout.md) reads each pit as a stripe across the track, and the depth of modulation is set directly by the readout's `hfmi` key.

### Pit geometry

Set `pit_width_um` to give every pressed pit the same cross-section:

![The pit cross-section and its keys, with the reading spot to the same scale](images/pit-cross-section.svg)

- **Width** (`pit_width_um`): the width at half depth. It has no default, because the sources give 0.4, 0.6 and 0.8 µm.
- **Depth** (`pit_depth_nm`, `depth_transfer`): the master's depth and the fraction of it that the pressed disc keeps. The default depth is λ/(4n) = 103.7 nm. Light returning from the pit floor is then half a wavelength behind light from the land, so they cancel as fully as possible.
- **Wall angle** (`wall_angle_deg`): the walls' slope from the disc normal; 0 is vertical.

The pits are still placed exactly where they were cut along the track. What changes is how the [optical readout](optical-readout.md) sees them. A pit narrower than the spot modulates only part of the light, so the whole response falls. Sloping walls also soften each pit's edges:

![Readout response of stripes and of 0.6 and 0.8 µm pits](images/pit-width-transfer.svg)

With pit geometry, the depth of modulation follows from the cross-section, so `optical_readout.hfmi` must not be set. ld-creator predicts the disc's HFMI from the geometry and checks it against the IEC 60857 Figure 18 band.

!!! warning
    ld-creator's readout model predicts an HFMI below the Figure 18 band for pits narrower than about 0.69 µm: 0.105 at 0.4 µm and 0.151 at 0.6 µm. That is a limitation of the linear readout model. To run such widths, list `disc_replicator.pit_width_um` in `allow_out_of_tolerance`.

## Settings

| Block | Keys |
|-------|------|
| [`disc_replicator`](../reference/project-file.md#disc_replicator) | `pit_width_um`, `pit_depth_nm`, `depth_transfer`, `wall_angle_deg`. Empty for the ideal disc |

Pit geometry takes a few seconds at the start of each pass to compute the readout's response.

## Checking it

There is no separate tap: the pit edges are those of the `disc_cutter` tap. The geometry's effect appears in the `optical_readout` [tap](../reference/diagnostic-taps.md).

## Technical detail

[S9 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s09-disc-replicator.md){target="_blank"}: the pit contrast, the cross-track integration and the HFMI prediction.
