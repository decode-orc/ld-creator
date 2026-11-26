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

ld-creator stops at the RF test point, as a real capture does. The preamplifier is the IEC 60857 §11.2 reference: flat, unity gain and noiseless. Its gain does not matter, because the [capture](rf-capture.md) sets the level.

There is no equaliser at the ideal setting. The RF keeps the full readout loss, which ld-decode expects and compensates itself.

### Diagnostic equaliser

`mtf_equaliser: inverse` removes the readout's frequency response exactly, up to 84 % of the optical cut-off, and tapers to nothing at the cut-off. It is a fault-finding tool, not a player. Decode its RF with ld-decode `-m 0`, and compare it with a normal run decoded with ld-decode's defaults. The comparison shows whether a fault lies in the readout model or in the decoder's compensation of it. The decoder options for each case are in [Disc model](../user-manual/disc-model.md#decoding).

The inverse equaliser inverts the nominal readout only, so it cannot be combined with [pit geometry](replication.md#pit-geometry), focus error or tilt.

## Settings

| Block | Keys |
|-------|------|
| [`player_front_end`](../reference/project-file.md#player_front_end) | `profile` (`iec_reference`), `mtf_equaliser` (`none` or `inverse`) |

## Checking it

The `player_front_end` [diagnostic tap](../reference/diagnostic-taps.md) writes the RF at 80 MHz. Without the equaliser it equals the `optical_readout` tap.

## Technical detail

[S12 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s12-player-front-end.md){target="_blank"}: the player's RF path and the equaliser design.
