# Mastering Flow

A LaserDisc is made in a chain of physical steps. The programme's video is processed and frequency-modulated. Its sound, on two analogue channels and on later discs as EFM digital audio, is processed in branches of its own and joined to the video carrier before the cut. A laser beam recorder then cuts it as pits into a glass master, and the master is copied into the stampers that press the discs. A player reads a disc with a laser spot, and a capture device digitises the player's RF signal.

ld-creator models that chain as a sequence of **processes**, in the same order, for NTSC discs (IEC 60857) and PAL discs (IEC 60856). The standard comes from the programme input. Each process takes the previous one's output and hands its own to the next. Every process runs on both standards. A PAL disc carries the analogue audio (processes 6–9) or the EFM (processes 10 and 11), never both (IEC 60856 Amendment 2 §13.4); an NTSC disc can carry both. This page lists them; each process has a page of its own that explains what it does, which part of mastering or playback it stands for, and which effects it can simulate.

## The flow at a glance

```mermaid
flowchart TB
    subgraph prep [Programme]
        direction LR
        S1[1 Programme input] --> S2[2 Rate conversion]
    end
    subgraph sig [Mastering signal processing]
        direction LR
        S3[3 Group-delay pre-distortion] --> S4[4 Pre-emphasis] --> S5[5 FM modulation] --> S6[12 Signal combination]
    end
    subgraph audio [Analogue audio]
        direction LR
        A1[6 Audio input] --> A2[7 CX compression] --> A3[8 Audio pre-emphasis] --> A4[9 Audio FM modulation]
    end
    subgraph efm [EFM]
        direction LR
        E1[10 EFM input] --> E2[11 EFM signal shaping]
    end
    subgraph cut [Laser beam recorder]
        direction LR
        S7[13 Recording limiter] --> S8[14 Disc cutting]
    end
    subgraph fab [Factory]
        direction LR
        S9[15 Replication]
    end
    subgraph play [Player]
        direction LR
        S10[16 Playback mechanics] --> S11[17 Optical readout] --> S12[18 Player front end]
    end
    subgraph cap [Capture]
        direction LR
        S13[19 RF capture] --> S14[20 RF file]
    end
    prep --> sig
    A4 --> S6
    E2 --> S6
    sig --> cut --> fab --> play --> cap
    click S1 "../programme-input/"
    click S2 "../rate-conversion/"
    click S3 "../group-delay-predistortion/"
    click S4 "../pre-emphasis/"
    click S5 "../fm-modulation/"
    click A1 "../audio-input/"
    click A2 "../cx-compression/"
    click A3 "../audio-pre-emphasis/"
    click A4 "../audio-fm-modulation/"
    click E1 "../efm-input/"
    click E2 "../efm-signal-shaping/"
    click S6 "../signal-combination/"
    click S7 "../recording-limiter/"
    click S8 "../disc-cutting/"
    click S9 "../replication/"
    click S10 "../playback-mechanics/"
    click S11 "../optical-readout/"
    click S12 "../player-front-end/"
    click S13 "../rf-capture/"
    click S14 "../rf-file/"
```
## The processes

| # | Process | What it does | Real-world counterpart | Project block |
|---|---------|--------------|------------------------|---------------|
| 1 | [Programme input](programme-input.md) | Reads the CVBS recording and converts it to IRE (NTSC) or mV (PAL) | The programme tape delivered to the mastering facility | `input` |
| 2 | [Rate conversion](rate-conversion.md) | Resamples the video to the modelling rate, 24 fsc: about 85.9 MHz (NTSC) or 106.4 MHz (PAL) | None: the mastering electronics are analogue. This step only lets the model represent them accurately | — |
| 3 | [Group-delay pre-distortion](group-delay-predistortion.md) | Advances the high video frequencies (IEC 60857 §9.1.7; IEC 60856 §9.1.6) | The mastering equaliser that pre-compensates a player's video low-pass filter | `group_delay_predistorter` |
| 4 | [Pre-emphasis](pre-emphasis.md) | Boosts the high video frequencies (§9.2.4): t₁ = 320 ns and t₂ = 120 ns on NTSC, 400 ns and 100 ns on PAL | The pre-emphasis network before the FM modulator | `video_pre_emphasis` |
| 5 | [FM modulation](fm-modulation.md) | Frequency-modulates the main carrier (§9.2): 8.1 MHz at blanking and 1.7 MHz deviation on NTSC, 7.1 MHz and 800 kHz on PAL | The video FM modulator | `fm_phase_modulator` |
| 6 | [Audio input](audio-input.md) | Reads the programme's two sound channels from a WAV pair, in step with the video | The programme's sound, delivered with its picture | `input` (`audio_pair`) |
| 7 | [CX compression](cx-compression.md) | Optionally compresses the sound 2:1 above a knee by the CX system (§8.4, Appendix B); off by default | The programme maker's CX encoder | `audio_compressor` |
| 8 | [Audio pre-emphasis](audio-pre-emphasis.md) | Boosts the high audio frequencies, 1 + jωt₁ with t₁ = 75 µs (§8.3) | The audio pre-emphasis network | `audio_pre_emphasis` |
| 9 | [Audio FM modulation](audio-fm-modulation.md) | Frequency-modulates the subcarriers at 2.30 and 2.81 MHz (NTSC) or 0.684 and 1.066 MHz (PAL), ±100 kHz at full scale; checks the §8.1 ±150 kHz limit (§8) | The audio FM oscillators | `audio_subcarrier_modulator` |
| 10 | [EFM input](efm-input.md) | Reads the EFM t-values and places them on the 4.3218 Mbit/s channel-bit clock (Amendment 2 §13.2) | The EFM encoder's channel bits | `input` (`efm_path`) |
| 11 | [EFM signal shaping](efm-signal-shaping.md) | Low-passes the EFM with a group-delay pre-distortion, then high-passes and shelves it (Amendment 2 §13.1; IEC 60857 Amendment 2 Figures 23 and 24, IEC 60856 Amendment 2 Figures 24 and 25) | The recorder's EFM filters | `efm_signal_shaper` |
| 12 | [Signal combination](signal-combination.md) | Adds the subcarriers and the EFM to the carrier by pulse-width modulation, at their IEC levels (§7.2; Amendment 2 §13.1.5, §13.4): on NTSC the subcarriers at −26 dB, or −30 dB with the EFM at −27 dB; on PAL the subcarriers at −26 dB or the EFM at −27 dB; passes video alone through unchanged | The combiner before the recorder's limiter | `recording_signal_combiner` |
| 13 | [Recording limiter](recording-limiter.md) | Turns the carrier into on/off laser switching times, one where it crosses the slice level | The limiter that drives the recorder's laser modulator | — |
| 14 | [Disc cutting](disc-cutting.md) | Places each edge on the spiral track at the CAV or CLV speed (CAV one turn per frame; CLV 10.1–11.4 m/s on NTSC, 8.4–9.5 m/s on PAL, §4.7); can model the cutting spot's exposure and the recorder's aperture corrector | The laser beam recorder exposing photoresist on a rotating glass master | `disc_cutter` |
| 15 | [Replication](replication.md) | Copies the master's pit map to the pressed disc; can give the pits a width, depth and wall slope, and the disc surface noise | Electroforming the stampers and pressing the discs | `disc_replicator` |
| 16 | [Playback mechanics](playback-mechanics.md) | Moves the reading spot along the track; can add eccentricity, time-base error, focus error, tilt and a tracking offset, and play the disc as a player does: track jumps, loss of tracking and a start-up | The player's spindle, tracking and focus servos, and the disc's mechanical faults | `playback_mechanics` |
| 17 | [Optical readout](optical-readout.md) | Reads the pits through the IEC reference optics into a photodiode signal, by scalar diffraction from phase pits when the pit width is set; can read the neighbouring tracks (crosstalk) | The player's laser pickup | `optical_readout` |
| 18 | [Player front end](player-front-end.md) | Amplifies the photodiode signal to the RF a capture is taken from; can use a measured player's response and add detector noise and the player's spurs | The photodiode preamplifier and the RF test point | `player_front_end` |
| 19 | [RF capture](rf-capture.md) | Filters, levels and digitises the RF at 40 MHz; can add the capture's 10 MHz line | The Domesday Duplicator capture device | `rf_capture` |
| 20 | [RF file](rf-file.md) | Writes the samples as the Domesday Duplicator's `.ddd.flac` (or `.s16`), with a resolved project beside them | The capture file that ld-decode reads | `output` |

The project blocks are described key by key in the [project file reference](../reference/project-file.md).

## Ideal disc and simulated effects

By default every process runs at its **ideal setting**: a disc nominal in every parameter of its standard, IEC 60857 or IEC 60856, read by the IEC reference player and captured by a noiseless Domesday Duplicator. Several processes can also simulate a mastering or playback effect, each off until its keys are set:

| Effect | Process |
|--------|---------|
| CX noise reduction of the analogue audio (a programme maker's option, IEC 60857 §8.4, IEC 60856 §8.4; on PAL only on a disc with analogue audio, which carries no EFM) | [CX compression](cx-compression.md) |
| Cutting-spot exposure and resist threshold | [Disc cutting](disc-cutting.md#cutting-exposure) |
| The recorder's aperture corrector (video only; on PAL CLV below 8.48 m/s it needs a smaller spot than the default) | [Disc cutting](disc-cutting.md#aperture-corrector) |
| Pit width, depth and wall slope | [Replication](replication.md#pit-geometry), read as [phase pits](optical-readout.md#phase-pits) |
| Disc surface noise | [Replication](replication.md#surface-noise) |
| Disc defects (dropouts) and laser rot | [Replication](replication.md#disc-defects) |
| Eccentricity and a time-base error with real players' spectrum | [Playback mechanics](playback-mechanics.md#eccentricity-and-time-base-error) |
| Focus error and tilt | [Playback mechanics](playback-mechanics.md#focus-error-and-tilt) |
| Tracking offset | [Playback mechanics](playback-mechanics.md#tracking-offset) |
| Track jumps and a start at any angle | [Playback mechanics](playback-mechanics.md#playback-events) |
| Loss of tracking: track crossings, an open tracking loop, focus acquisition and the spindle's run-up | [Playback mechanics](playback-mechanics.md#loss-of-tracking-and-start-up) |
| Crosstalk from the adjacent tracks | [Optical readout](optical-readout.md#crosstalk) |
| A measured player's response | [Player front end](player-front-end.md#player-profile) |
| Detector noise | [Player front end](player-front-end.md#detector-noise) |
| A player's spurs, from its own clocks | [Player front end](player-front-end.md#spurs) |
| The capture's 10 MHz line | [RF capture](rf-capture.md#what-ld-creator-does) |

Every value is checked against its IEC 60857 (NTSC) or IEC 60856 (PAL) tolerance where the standard sets one. The noise is random but reproducible: each process with noise has a `seed` key, so the same project always gives the same RF. A summary of the effects and how to use them is in [Disc model](../user-manual/disc-model.md#disc-impairments).

!!! note "Not yet modelled"
    - **A player's servo dynamics in play**: out of scope. Only their effect on the RF, the time-base error, is modelled ([Playback mechanics](playback-mechanics.md#eccentricity-and-time-base-error)), with the tracking servo's settling after a jump and the spindle's run-up at a start ([Loss of tracking and start-up](playback-mechanics.md#loss-of-tracking-and-start-up)). Scan, search and the spindle's run-down are not modelled.
    - **Capture-device imperfections**: the modelled Domesday Duplicator has no converter, amplifier or clock errors beyond its filter, its quantisation and the 10 MHz line of its clock, and no reflection in the cable, which no capture shows.

## Where the numbers come from

Every process page ends with *The equations* and *Numerical settings*, and every value there names its source. Most come from a document: IEC 60857 or IEC 60856 and their amendments, cited by section (§), or another named standard, datasheet or report. Values that no document gives are marked by how they were set:

| Label | Meaning |
|-------|---------|
| **Derived** | Computed from sourced values; the page, or the page it links, shows the calculation |
| **Model choice** | ld-creator's own decision where no document gives a value, such as a phase, a seed, a step size or a discretisation. The page gives the reason and, where it matters, the error it allows |
| **Fitted** | Fitted to named measured data, such as a player measurement or a capture named by its catalogue label |
| **Measured** | Read from named real-disc captures. These values describe real discs and are not model settings |
| **No source yet** | No document gives the value, so the process uses its ideal behaviour. These are open items |

The full list of values, with the same classification, is the [parameter register](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/parameter-register.md){target="_blank"} on GitHub.

## Looking inside the flow

- A [carrier diagnostic](../user-manual/carrier-diagnostic.md) run stops after signal combination (with the audio and EFM steps when their inputs are named) and writes the sum before the limiter, to tell a fault in the video and audio processing from one in the disc processes.
- [Diagnostic taps](../reference/diagnostic-taps.md) write the output of any process to a file.
- Each process page links to its developer note on GitHub, which derives every equation and cites the source of every value.
