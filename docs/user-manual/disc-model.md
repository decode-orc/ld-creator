# Disc Model

A disc run (`output.mode: disc`, the default) turns the video recording into the RF a capture device would record from a LaserDisc mastered with it. Each physical step between the two is a stage of its own, with its settings in a block of the [project file](../reference/project-file.md).

!!! warning "Partly implemented"
    The disc carries video only. By default every stage runs at its ideal setting. The deterministic impairments below can be turned on: cutting exposure, pit geometry, eccentricity, time-base error, focus error and tilt. There is no noise, no crosstalk from neighbouring tracks and no dropout. Audio, EFM and PAL are planned.

## What a disc run does

| Stage | Block | What it models |
|-------|-------|----------------|
| Video input to FM modulator | `input` … `fm_phase_modulator` | Rate conversion, group-delay pre-distortion (IEC 60857 §9.1.7), pre-emphasis (§9.2.4) and frequency modulation (§9.2.1–9.2.3), as in a [carrier diagnostic](carrier-diagnostic.md) |
| Recording limiter | — | The recorder cuts in two levels only: a pit edge wherever the carrier crosses zero |
| Disc cutter | `disc_cutter` | Places each edge on the spiral track, at the CAV or CLV speed of §4.7, from `start_radius_mm`; optionally, the cutting spot's exposure moves the edges |
| Replication | `disc_replicator` | The pressed disc is a copy of the master; optionally, with a pit width, depth and wall slope |
| Playback mechanics | `playback_mechanics` | The player turns the disc and tracks it; optionally, with eccentricity, a time-base error, a focus error and tilt |
| Optical readout | `optical_readout` | The reading spot of the IEC reference optics (§11.1: 632.8 nm, NA 0.40, 23 % rim intensity) blurs the pits. The detector signal is 1 on unpitted land |
| Player front end | `player_front_end` | A flat preamplifier: the RF as at a player's RF test point |
| Capture | `rf_capture` | The capture device's filters, level and converter, sampled at 40 MHz |

The [RF output](../reference/rf-output.md) has the same length as a carrier-diagnostic run of the same input: every 40 MHz sample before the end of the last frame.

## The readout loss

The reading spot cannot resolve detail finer than its optical cut-off, 2·NA/λ = 1264 cycles per mm. At the inner CAV radius of 55 mm the disc passes the spot at 10.4 m/s, so the cut-off is 13.1 MHz; at 145 mm it is 34.5 MHz. The higher parts of the FM spectrum therefore come out weaker at the inner radius, and chroma demodulates larger relative to luma there. This is real physics, so it stays in the RF: ld-decode compensates it itself.

`optical_readout.hfmi` sets the depth of modulation. The default, 0.271, is the most this readout model can give; it lies inside the IEC 60857 Figure 18 band.

## Disc impairments

Each impairment is off until its keys are set, so a project that leaves them out describes the ideal disc. Every value is checked against its IEC 60857 tolerance where the standard sets one. Key details are in the [project file reference](../reference/project-file.md).

| Effect | Keys | What changes in the RF | IEC limit |
|--------|------|------------------------|-----------|
| Cutting exposure | `disc_cutter.exposure_model: gaussian_spot`, `cutting_spot_fwhm_um`, `exposure_threshold` | Each pit is where a Gaussian cutting spot's exposure exceeds the resist threshold. A threshold below 0.5 lengthens pits and shortens lands by the same amount, which adds a carrier 2nd harmonic. At 0.5 only pits shorter or longer than their neighbours move | none |
| Pit geometry | `disc_replicator.pit_width_um`, `pit_depth_nm`, `depth_transfer`, `wall_angle_deg` | A pit narrower than the spot reflects less of it, and its walls soften its edges. The readout's response changes shape, and the depth sets the modulation | the predicted HFMI inside Figure 18 |
| Eccentricity | `playback_mechanics.eccentricity_um`, `eccentricity_phase_deg` | The track passes the spot faster on one side of the disc than the other, once per revolution. The carrier frequency and the line rate swing by ±e/r, which at 55 mm and 51.7 µm is ±0.094 % (±0.63 IRE at blanking), and the time base swings by 2r·asin(e/r)/v p-p | §4.18.1, §4.19.1 |
| Time-base error | `time_base_error_us_pp`, `time_base_error_hz`, `time_base_error_phase_deg` | A sinusoidal error in the time at which each part of the track is read | §4.19.1 |
| Focus error | `focus_error_um` | A defocused spot: the readout's response falls, more at high spatial frequencies | §11.3.2 |
| Tilt | `radial_tilt_mrad`, `tangential_tilt_mrad` | Coma from reading through the tilted substrate. A tangential tilt makes the spot asymmetric along the track, which delays and slightly changes the shape of the RF | §11.3.1 |

The player has no tangential correction: the spindle turns at the nominal speed, as when §4.18 and §4.19 are measured, so the RF carries the disc's whole time-base error. A decoder's time-base correction has to remove it.

## Capture profiles

| `rf_capture.profile` | Filters | Converter |
|----------------------|---------|-----------|
| `domesday_duplicator` (default) | The Domesday Duplicator's AC coupling, amplifier and elliptic anti-alias filter: the circuit's topology, with its response fitted to a measured board | 10-bit, stored as an uncompressed Domesday Duplicator capture |
| `ideal` | A linear-phase low-pass: flat within 0.01 dB to 15 MHz, at least 98 dB down from 20 MHz | 16-bit |

The level is set the way a Domesday Duplicator user sets the gain: so that the RF's peak-to-peak fills `level_fraction` (75 %) of the converter's range, leaving the rest as headroom. ld-creator measures the peak-to-peak in a first pass over the whole run, then writes the RF in a second, so a disc run takes about twice as long as one pass. The resolved project records the measured level.

## Decoding

| Project | ld-decode |
|---------|-----------|
| Default (`mtf_equaliser: none`) | Default options: ld-decode compensates the readout loss |
| `player_front_end.mtf_equaliser: inverse` | `-m 0`: the RF is already compensated |
| `output.mode: carrier_diagnostic` | `-m 0`: there is no readout |

The `inverse` equaliser is a diagnostic. It removes the readout's loss up to 84 % of the optical cut-off, so comparing it with a default run shows whether a fault lies in the readout model or in the decoder's compensation of it.

## Run time

The readout and the capture filter dominate. A run takes about a second per frame with eight threads, and the RF is byte-identical for any `--threads`. The cutting exposure and the impaired trajectory add about 10–30 %. Pit geometry together with focus error or tilt adds a few seconds at the start of each pass, to compute the readout's response.

## Diagnostic taps

Every stage's output can be written to a file; see [Diagnostic taps](../reference/diagnostic-taps.md).
