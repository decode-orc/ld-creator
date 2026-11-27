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

The pits are still placed exactly where they were cut along the track. What changes is how the [optical readout](optical-readout.md) sees them. With pit geometry it reads them as [phase pits](optical-readout.md#phase-pits): the light from pit floor and land interferes. In the linear model (`optical_readout.model: linear`), a pit narrower than the spot modulates only part of the light, so the whole response falls; sloping walls also soften each pit's edges:

![Linear-model readout response of stripes and of 0.6 and 0.8 µm pits](images/pit-width-transfer.svg)

With pit geometry, the depth of modulation follows from the cross-section, so `optical_readout.hfmi` must not be set. ld-creator predicts the disc's HFMI from the geometry and checks it against the IEC 60857 Figure 18 band. The phase-pit model gives 0.27–0.30 for 0.4–0.8 µm pits at the optimum depth, inside the band. The width matters for the RF as well: the narrower the pits, the weaker the video replica the phase-pit model puts below the carrier.

!!! warning
    With `optical_readout.model: linear`, pits narrower than about 0.69 µm predict an HFMI below the Figure 18 band: 0.105 at 0.4 µm and 0.151 at 0.6 µm. That is a limitation of the linear model. To run such widths with it, list `disc_replicator.pit_width_um` in `allow_out_of_tolerance`.

### Surface noise

A pressed disc's surfaces are not perfectly smooth. The fine roughness of the substrate and its reflective layer gives the reflected light a small random phase, so the photodiode signal carries noise everywhere, on pits and on land alike. In a real player this is the main source of noise. Set `noise_cnr_db` to give the disc this noise.

ld-creator treats the roughness as a fine random pattern fixed to the disc, the same in every direction, and reads it through the spot's linear response, with either readout model. So the noise falls with the readout response towards the optical cut-off, as the BBC measured on a blank silvered disc (RD 1986/01 Fig. 9f):

![The surface noise's spectrum at the inner and outer radius, and white detector noise](images/surface-noise.svg)

- **The key.** `noise_cnr_db` is a carrier-to-noise ratio in a 30 kHz bandwidth, the IEC 60857 spectrum convention. It is measured on a fixed reference: the ideal disc's 8.1 MHz carrier at 802 pits/mm, the HFMI reference frequency, read at 10.1 m/s. One value therefore describes one disc at any radius. Typical discs are 58–63 dB (Badger & Allen, Pioneer, 1982).
- **What changes in the RF.** Noise is added, fixed to its place on the disc; `seed` chooses which disc. Because the noise is fixed to the track, its density in time falls as the track speeds up, so the outer radius of a CAV disc is cleaner than the inner one. The noise does not depend on the pits, so a disc whose carrier is weaker, for example with narrow pits, has a lower carrier-to-noise ratio at the same key.
- **The IEC limit.** IEC 60857 §12.2.2 requires an unweighted video signal-to-noise ratio of at least 30 dB at blanking. ld-creator predicts it at the run's slower end. At a key of 60 dB the prediction is 35.2 dB at 55 mm and 44.1 dB at 145 mm (CAV). The limit is reached at 54.8 dB at 55 mm, 45.9 dB at 145 mm and 55.3 dB on a 10.1 m/s CLV disc.

The noise is off by default: the ideal disc is noiseless.

## Settings

| Block | Keys |
|-------|------|
| [`disc_replicator`](../reference/project-file.md#disc_replicator) | `pit_width_um`, `pit_depth_nm`, `depth_transfer`, `wall_angle_deg`; `noise_cnr_db`, `seed`. Empty for the ideal disc |

Pit geometry takes a few seconds at the start of each pass to compute the readout's response. Surface noise roughly doubles a run's time.

## Checking it

There is no separate tap: the pit edges are those of the `disc_cutter` tap. The geometry's and the noise's effects appear in the `optical_readout` [tap](../reference/diagnostic-taps.md). Running the same project with and without `noise_cnr_db` and subtracting the two taps gives the noise alone.

## Technical detail

[S9 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s09-disc-replicator.md){target="_blank"}: the pit contrast, the cross-track integration, the HFMI prediction, and the surface noise's model, calibration and video signal-to-noise ratio.
