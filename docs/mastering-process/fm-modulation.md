# FM Modulation

Step 5 of 14 · Mastering signal processing · previous: [Pre-emphasis](pre-emphasis.md) · next: [Signal combination](signal-combination.md)

## In real mastering

The processed video frequency-modulates the main carrier. The modulator's output is a carrier whose frequency follows the video level at every instant.

## What ld-creator does

The carrier frequency is a straight-line function of the video level, fixed by IEC 60857 §9.2.1–9.2.3: positive modulation, 8.1 MHz at blanking, and a 1.7 MHz swing from sync tip (−40 IRE) to white (+100 IRE).

![The carrier frequency against video level, and a carrier following a video signal](images/fm-modulation.svg)

| Level | IRE | Carrier |
|-------|-----|---------|
| Sync tip | −40 | 7.614 MHz |
| Blanking | 0 | 8.100 MHz |
| Black (setup) | 7.5 | 8.191 MHz |
| White | 100 | 9.314 MHz |

ld-creator works with the carrier's **phase**, the running integral of its frequency, rather than the carrier waveform itself. The phase tells the next steps exactly where each zero crossing falls, and the zero crossings are what the cutter records.

## Settings

| Block | Keys |
|-------|------|
| [`fm_phase_modulator`](../reference/project-file.md#fm_phase_modulator) | `blanking_hz` (8.05–8.15 MHz in tolerance), `deviation_hz` (1.665–1.735 MHz), `initial_phase_rad` |

## Checking it

- The `fm_phase_modulator` [diagnostic tap](../reference/diagnostic-taps.md) writes the carrier phase.
- A [carrier diagnostic](../user-manual/carrier-diagnostic.md) run writes this carrier directly as RF, without any disc, to tell a video-processing fault from a disc fault.

## Technical detail

[S5 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s05-fm-phase-modulator.md){target="_blank"}: the frequency law and the phase integration.
