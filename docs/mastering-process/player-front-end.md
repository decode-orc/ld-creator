# Player Front End

Step 12 of 14 · Player · previous: [Optical readout](optical-readout.md) · next: [RF capture](rf-capture.md)

## In real playback

The photodiode current is amplified by the player's preamplifier and brought out as the RF signal. A player then boosts the high frequencies the reading spot attenuated (MTF or aperture compensation) before demodulating the video. A capture device such as the Domesday Duplicator is connected **before** that compensation, at the player's RF test point. On the Pioneer LD-V4300D, the Domesday Duplicator's reference player, the RF equaliser follows the test point.

```mermaid
flowchart LR
    PD[Photodiode] --> PA[Preamplifier] --> TP((RF test point))
    TP --> EQ[Player's RF equaliser] --> DM[Video demodulator]
    TP --> CAP[Capture device]
```

## What ld-creator does

ld-creator stops at the RF test point, as a real capture does. By default the preamplifier is the IEC 60857 §11.2 reference: flat, unity gain and noiseless. Its gain does not matter, because the [capture](rf-capture.md) sets the level.

There is no equaliser at the ideal setting. The RF keeps the full readout loss, which ld-decode expects and compensates itself.

### Player profile

`profile: bbc_vlp830` gives the preamplifier the response of a domestic player's photodiodes and preamplifier that the BBC measured (RD 1986/01 Fig. 8). ld-creator digitised the published plot and fitted a smooth response through it:

![The bbc_vlp830 response and the digitised BBC Fig. 8](images/vlp830-response.svg)

- **What changes in the RF.** The upper sidebands are slightly weaker: −0.23 dB at 8.1 MHz and −0.62 dB at 12 MHz. The RF is also delayed by about 22 ns, a little more at the higher frequencies.
- **The phase.** The figure shows only the magnitude. ld-creator assumes minimum phase, as for any simple amplifier stage.
- **Below 100 kHz.** The figure's fall at very low frequencies is left out: the FM signal has nothing there, and the capture is AC-coupled.

The reference player of the Domesday Duplicator, the Pioneer LD-V4300D, has no published response, so `iec_reference` stays the default.

### Detector noise

The photodiode, the preamplifier and the laser add noise that does not come from the disc. Set `noise_cnr_db` to add it: white noise, at a carrier-to-noise ratio in 30 kHz on the same reference as the disc's [surface noise](replication.md#surface-noise). Unlike the surface noise, it is the same at every radius and across the whole band, up to the 40 MHz limit of the model, where the capture filter removes it. A real player's is 10–20 dB below the disc's noise (BBC RD 1986/01 §3.3), so 70–80 dB goes with a disc at 60 dB. `seed` chooses the noise.

### Diagnostic equaliser

`mtf_equaliser: inverse` removes the readout's frequency response exactly, up to 84 % of the optical cut-off, and tapers to nothing at the cut-off. It is a fault-finding tool, not a player. Decode its RF with ld-decode `-m 0`, and compare it with a normal run decoded with ld-decode's defaults. The comparison shows whether a fault lies in the readout model or in the decoder's compensation of it. The decoder options for each case are in [Disc model](../user-manual/disc-model.md#decoding).

The inverse equaliser inverts the nominal, noiseless readout only, so it cannot be combined with [pit geometry](replication.md#pit-geometry), [surface noise](replication.md#surface-noise), focus error, tilt, tracking offset or detector noise. It can be combined with a player profile.

## Settings

| Block | Keys |
|-------|------|
| [`player_front_end`](../reference/project-file.md#player_front_end) | `profile` (`iec_reference` or `bbc_vlp830`), `mtf_equaliser` (`none` or `inverse`), `noise_cnr_db`, `seed` |

## Checking it

The `player_front_end` [diagnostic tap](../reference/diagnostic-taps.md) writes the RF at 80 MHz. With the reference profile, no noise and no equaliser it equals the `optical_readout` tap.

## Technical detail

[S12 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s12-player-front-end.md){target="_blank"}: the player's RF path, the detector noise, the digitising and fit of BBC Fig. 8, and the equaliser design.
