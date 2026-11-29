# Mastering Flow

A LaserDisc is made in a chain of physical steps. The programme's video is processed and frequency-modulated. A laser beam recorder then cuts it as pits into a glass master, and the master is copied into the stampers that press the discs. A player reads a disc with a laser spot, and a capture device digitises the player's RF signal.

ld-creator models that chain as a sequence of **processes**, in the same order. Each one takes the previous one's output and hands its own to the next. This page lists them; each process has a page of its own that explains what it does, which part of mastering or playback it stands for, and which effects it can simulate.

## The flow at a glance

```mermaid
flowchart TB
    subgraph prep [Programme]
        direction LR
        S1[1 Programme input] --> S2[2 Rate conversion]
    end
    subgraph sig [Mastering signal processing]
        direction LR
        S3[3 Group-delay pre-distortion] --> S4[4 Pre-emphasis] --> S5[5 FM modulation] --> S6[6 Signal combination]
    end
    subgraph cut [Laser beam recorder]
        direction LR
        S7[7 Recording limiter] --> S8[8 Disc cutting]
    end
    subgraph fab [Factory]
        direction LR
        S9[9 Replication]
    end
    subgraph play [Player]
        direction LR
        S10[10 Playback mechanics] --> S11[11 Optical readout] --> S12[12 Player front end]
    end
    subgraph cap [Capture]
        direction LR
        S13[13 RF capture] --> S14[14 RF file]
    end
    prep --> sig --> cut --> fab --> play --> cap
    click S1 "../programme-input/"
    click S2 "../rate-conversion/"
    click S3 "../group-delay-predistortion/"
    click S4 "../pre-emphasis/"
    click S5 "../fm-modulation/"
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
| 1 | [Programme input](programme-input.md) | Reads the CVBS recording and converts it to IRE | The programme tape delivered to the mastering facility | `input` |
| 2 | [Rate conversion](rate-conversion.md) | Resamples the video to the modelling rate, about 85.9 MHz | None: the mastering electronics are analogue. This step only lets the model represent them accurately | — |
| 3 | [Group-delay pre-distortion](group-delay-predistortion.md) | Advances the high video frequencies (IEC 60857 §9.1.7) | The mastering equaliser that pre-compensates a player's video low-pass filter | `group_delay_predistorter` |
| 4 | [Pre-emphasis](pre-emphasis.md) | Boosts the high video frequencies (§9.2.4) | The pre-emphasis network before the FM modulator | `video_pre_emphasis` |
| 5 | [FM modulation](fm-modulation.md) | Frequency-modulates the main carrier: 8.1 MHz at blanking, 1.7 MHz deviation (§9.2) | The video FM modulator | `fm_phase_modulator` |
| 6 | [Signal combination](signal-combination.md) | Adds the two analogue audio subcarriers and the filtered EFM by pulse-width modulation, after the optional CX compression, pre-emphasis, FM and filters (§7.2, §8; Amendment 2 §13.1); passes video alone through unchanged | The CX encoder, the audio FM oscillators, the EFM filters and the combiner that mixes sound into the carrier | `audio_compressor`, `audio_pre_emphasis`, `audio_subcarrier_modulator`, `efm_signal_shaper`, `recording_signal_combiner` |
| 7 | [Recording limiter](recording-limiter.md) | Turns the carrier into on/off laser switching times, one where it crosses the slice level | The limiter that drives the recorder's laser modulator | — |
| 8 | [Disc cutting](disc-cutting.md) | Places each edge on the spiral track at the CAV or CLV speed; can model the cutting spot's exposure | The laser beam recorder exposing photoresist on a rotating glass master | `disc_cutter` |
| 9 | [Replication](replication.md) | Copies the master's pit map to the pressed disc; can give the pits a width, depth and wall slope, and the disc surface noise | Electroforming the stampers and pressing the discs | `disc_replicator` |
| 10 | [Playback mechanics](playback-mechanics.md) | Moves the reading spot along the track; can add eccentricity, time-base error, focus error, tilt and a tracking offset | The player's spindle, tracking and focus servos, and the disc's mechanical faults | `playback_mechanics` |
| 11 | [Optical readout](optical-readout.md) | Reads the pits through the IEC reference optics into a photodiode signal, by scalar diffraction from phase pits when the pit width is set; can read the neighbouring tracks (crosstalk) | The player's laser pickup | `optical_readout` |
| 12 | [Player front end](player-front-end.md) | Amplifies the photodiode signal to the RF a capture is taken from; can use a measured player's response and add detector noise | The photodiode preamplifier and the RF test point | `player_front_end` |
| 13 | [RF capture](rf-capture.md) | Filters, levels and digitises the RF at 40 MHz | The Domesday Duplicator capture device | `rf_capture` |
| 14 | [RF file](rf-file.md) | Writes the samples as `.s16`, with a resolved project beside them | The capture file that ld-decode reads | `output` |

The project blocks are described key by key in the [project file reference](../reference/project-file.md).

## Ideal disc and simulated effects

By default every process runs at its **ideal setting**: a disc nominal in every IEC 60857 parameter, read by the IEC reference player and captured by a noiseless Domesday Duplicator. Several processes can also simulate a mastering or playback effect, each off until its keys are set:

| Effect | Process |
|--------|---------|
| CX noise reduction of the analogue audio (a programme maker's option, IEC 60857 §8.4) | [Signal combination](signal-combination.md#cx-compression) |
| Cutting-spot exposure and resist threshold | [Disc cutting](disc-cutting.md#cutting-exposure) |
| Pit width, depth and wall slope | [Replication](replication.md#pit-geometry), read as [phase pits](optical-readout.md#phase-pits) |
| Disc surface noise | [Replication](replication.md#surface-noise) |
| Eccentricity and time-base error | [Playback mechanics](playback-mechanics.md#eccentricity-and-time-base-error) |
| Focus error and tilt | [Playback mechanics](playback-mechanics.md#focus-error-and-tilt) |
| Tracking offset | [Playback mechanics](playback-mechanics.md#tracking-offset) |
| Crosstalk from the adjacent tracks | [Optical readout](optical-readout.md#crosstalk) |
| A measured player's response | [Player front end](player-front-end.md#player-profile) |
| Detector noise | [Player front end](player-front-end.md#detector-noise) |

Every value is checked against its IEC 60857 tolerance where the standard sets one. The noise is random but reproducible: each process with noise has a `seed` key, so the same project always gives the same RF. A summary of the effects and how to use them is in [Disc model](../user-manual/disc-model.md#disc-impairments).

!!! note "Not yet modelled"
    PAL is planned. So are dropouts from disc defects, and timing errors from the player's servos beyond a single sinusoid. To test a decoder against dropouts today, add them in videosynth, so that the reference you compare against already contains them.

## Looking inside the flow

- A [carrier diagnostic](../user-manual/carrier-diagnostic.md) run stops after signal combination and writes the sum before the limiter, to tell a fault in the video and audio processing from one in the disc processes.
- [Diagnostic taps](../reference/diagnostic-taps.md) write the output of any process to a file.
- Each process page links to its developer note on GitHub, which derives every equation and cites the source of every value.
