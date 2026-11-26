# RF Capture

Step 13 of 14 · Capture · previous: [Player front end](player-front-end.md) · next: [RF file](rf-file.md)

## In real capture

A capture device digitises the player's RF. The reference device is the **Domesday Duplicator**: a 50 Ω input, an AC-coupled amplifier with switch-selected gain, a passive elliptic anti-alias filter, and a 10-bit converter at 40 MHz. Its samples are what ld-decode is normally given.

## What ld-creator does

The default profile models that board, block by block:

```mermaid
flowchart LR
    IN[50 Ω input] --> AC[AC coupling<br/>3.18 kHz high-pass] --> AMP[Amplifier<br/>gain shelf, 29 MHz bandwidth] --> AAF[Elliptic anti-alias filter] --> ADC[10-bit converter<br/>40 MHz]
```

The filter has the topology of the board's circuit, with its component values fitted to a measured board's response.

The level is set the way a Domesday Duplicator user sets the gain: the RF's peak-to-peak fills `level_fraction` (75 %) of the converter's range, and the rest is headroom. ld-creator measures the peak-to-peak in a first pass over the whole run, then writes the RF in a second, so a disc run takes about twice as long as one pass. The [resolved project](../reference/project-file.md#the-resolved-project) records the measured level.

| `profile` | Filters | Converter |
|-----------|---------|-----------|
| `domesday_duplicator` (default) | The Domesday Duplicator's AC coupling, amplifier and anti-alias filter | 10-bit |
| `ideal` | A linear-phase low-pass: flat within 0.01 dB to 15 MHz, at least 98 dB down from 20 MHz | 16-bit |

The `ideal` profile is for fault-finding: it shows whether a problem comes from the capture device's response.

## Settings

| Block | Keys |
|-------|------|
| [`rf_capture`](../reference/project-file.md#rf_capture) | `profile`, `level_fraction` |

## Checking it

The `rf_capture` [diagnostic tap](../reference/diagnostic-taps.md) writes the converter's input at 80 MHz, before sampling; ±1 is the converter's range. The converter takes every second sample.

## Technical detail

[S13 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s13-rf-capture.md){target="_blank"}: the circuit, the fit to the measured board and the level rule.
