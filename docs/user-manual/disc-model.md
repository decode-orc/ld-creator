# Disc Model

A disc run (`output.mode: disc`, the default) turns the video recording into the RF a capture device would record from a LaserDisc mastered with it. Each physical step between the two is a stage of its own, with its settings in a block of the [project file](../reference/project-file.md).

!!! warning "Partly implemented"
    The disc carries video, NTSC (IEC 60857) or PAL (IEC 60856) as the input's `.meta` gives it. With `input.audio_pair` it also carries the two analogue audio channels, on both standards. With `input.efm_path` it carries the EFM digital channel, on both standards; on PAL with the EFM the analogue audio is not recorded (IEC 60856 Amendment 2 §13.4). By default every stage runs at its ideal setting. The impairments below can be turned on: cutting exposure, the recorder's aperture corrector, pit geometry, surface noise, eccentricity, time-base error, focus error, tilt, tracking offset, crosstalk from the neighbouring tracks, a measured player's response, detector noise and disc defects (dropouts).

## What a disc run does

A disc run passes the recording through every process of the [mastering flow](../mastering-process/mastering-flow.md), from the programme input through the cut, the pressed disc and the player to the capture device. Each process has a page that explains what it models and which settings it takes.

The [RF output](../reference/rf-output.md) has the same length as a carrier-diagnostic run of the same input: every 40 MHz sample before the end of the last frame.

The RF keeps the readout loss of a real player's RF test point: at the inner CAV radius, the high parts of the FM spectrum come out weaker, and ld-decode compensates that itself (see [Optical readout](../mastering-process/optical-readout.md#the-readout-loss)).

## PAL

A PAL input (`.meta` preset `PAL`) is modelled to IEC 60856 with the same stages. Every key the project omits takes PAL's ideal value, and every value is checked against IEC 60856's tolerances; the values that differ from NTSC's are listed under [Video standard](../reference/project-file.md#video-standard). The main differences:

- the video is in mV (blanking 0, white 700) rather than IRE, and carries the IEC 60856 §9.1.2 pilot burst on sync, which must already be in the input (`CVBS_U10_4FSC` or `CVBS_S16_4FSC`; see [Input files](../reference/input-files.md#video));
- the carrier is 7.1 MHz at blanking with 800 kHz deviation from blanking to white (§9.2.2, §9.2.3), pre-emphasised by IEC 60856 Figure 12 and group-delay pre-distorted by Figure 11 (§9.1.6);
- a CAV disc turns at 25 rev/s, and CLV discs run at 8.4–9.5 m/s (IEC 60856 §4.7), so the track is slower than on NTSC (about 29.97 rev/s and 10.1–11.4 m/s, IEC 60857 §4.7);
- the RF has exactly 1 600 000 samples per frame (NTSC 1 334 666⅔ on average).

A PAL disc records the analogue audio with `input.audio_pair` or the EFM with `input.efm_path` (see [Analogue audio](#analogue-audio)), never both: on a PAL disc with EFM "the analogue audio subcarriers shall not be recorded" (IEC 60856 Amendment 2 §13.4). A PAL project that names both is a validation error, which `allow_out_of_tolerance` cannot waive.

An ideal PAL CAV project at the inner radius:

```yaml
input:
  video_path: "{output}/pal_cav.cvbs"

disc_cutter:
  format: cav
  start_radius_mm: 55.0
  track_pitch_um: 1.6667

output:
  rf_path: "{output}/ideal_pal_cav.ddd.flac"
```

Decode it with `ld-decode --PAL`.

!!! warning "Surface noise on PAL"
    The same `disc_replicator.noise_cnr_db` predicts a video signal-to-noise ratio 7.8 dB lower on PAL than on NTSC at 55 mm (CAV), so a PAL inner-radius run needs a key of about 62.6 dB to meet §12.2.2 (**Derived**; see [`disc_replicator`](../reference/project-file.md#disc_replicator)). No PAL disc's noise level is sourced.

## Analogue audio

Analogue audio is recorded on both standards. Set `input.audio_pair` to record a channel pair of the recording on the disc's two analogue subcarriers: its first (left) channel on channel I, its second (right) on channel II (IEC 60857 §7.1, §8; IEC 60856 §8):

| Standard | Channel I | Channel II |
|----------|-----------|------------|
| NTSC (IEC 60857 §8) | 146.25 fH ≈ 2.30 MHz | 178.75 fH ≈ 2.81 MHz |
| PAL (IEC 60856 §8) | 43.75 fH = 683 593.75 Hz | 68.25 fH = 1 066 406.25 Hz |

The WAV is `<base>_audio_<pair>.wav` beside the `.cvbs`, as videosynth writes it.

```yaml
input:
  video_path: "{output}/programme.cvbs"
  audio_pair: 0
```

Each channel is pre-emphasised (75 µs, §8.3), frequency-modulates its subcarrier at ±100 kHz for full scale (§8.1 gives ±100 kHz for 100 % modulation; placing that at digital full scale is a Model choice, A4 note), and the two subcarriers move the pit edges by pulse-width modulation at −26 dB below the carrier (§7.2). The values are the same on PAL (IEC 60856 §8.1, §8.3 Figure 5, §7.2.2). The steps from [Audio input](../mastering-process/audio-input.md) to [Audio FM modulation](../mastering-process/audio-fm-modulation.md), and [Signal combination](../mastering-process/signal-combination.md), give the model and its settings.

- **Checks.** `--validate` checks the WAV against the video, scans the run's pre-emphasised programme and reports its peak deviation. A programme that reaches the §8.1 limit of ±150 kHz is an error naming its first frame, unless it is allowed in `allow_out_of_tolerance`. Nothing is ever clipped.
- **Polarity.** `audio_subcarrier_modulator.polarity: negative` is within tolerance on PAL (IEC 60856 §8.2); on NTSC it is out of tolerance on a disc with EFM (IEC 60857 Amendment 2 §13.5).
- **Runs within the programme.** A run that starts or ends inside the programme reads the WAV a little beyond the run's ends, so it records the programme as it continues, with no click.
- **Without audio.** A project without `input.audio_pair` records video only: the audio stages do not run, and the RF is that of the video alone.
- **CX.** `audio_compressor: {enabled: true}` compresses the programme with the CX noise-reduction system before pre-emphasis (§8.4, Appendix B), as a programme maker's CX encoder would; `mode: bilingual` gives each channel its own control path. The disc's programme status code, which videosynth writes, should then say CX on. See [CX compression](../mastering-process/cx-compression.md).
- **Taps.** The `audio_input`, `audio_compressor`, `audio_subcarrier_modulator` and `recording_signal_combiner` [diagnostic taps](../reference/diagnostic-taps.md) write the audio as read, the audio as recorded (after CX), each subcarrier's deviation, and the slice level.

- **EFM.** With `input.efm_path`, the EFM t-values are recorded by pulse-width modulation too, at −27 dB during digital silence (IEC 60857 Amendment 2 §13.1.5; IEC 60856 Amendment 2 §13.1.5), through the same filters on both standards. On NTSC the analogue subcarriers drop to −30 dB (IEC 60857 Amendment 2 §13.4); on PAL they are not recorded (IEC 60856 Amendment 2 §13.4), so a PAL project names `input.audio_pair` or `input.efm_path`, not both. EFM digital audio and EFM data are recorded the same way. The `efm_input` and `efm_signal_shaper` taps write the runs and the filtered EFM signal. `tests/functional/projects/pal_efm_disc.yaml` is an ideal PAL CAV disc with EFM.

On NTSC the audio and EFM, with and without CX, are round-tripped through ld-decode; see [Round-trip testing](round-trip-testing.md#audio-and-efm). On PAL the analogue audio, EFM digital audio and EFM data are round-tripped, each on its own disc, and the analogue audio with and without CX; see [Round-trip testing](round-trip-testing.md#pal).

## Disc impairments

Each impairment is off until its keys are set, so a project that leaves them out describes the ideal disc. Every value is checked against its IEC 60857 (NTSC) or IEC 60856 (PAL) tolerance where the standard sets one. Key details are in the [project file reference](../reference/project-file.md). The noise is random but reproducible: each process that adds noise has its own `seed` key, so the same project always gives the same RF, and turning one effect on does not change another's noise.

| Effect | Keys | What changes in the RF | IEC limit |
|--------|------|------------------------|-----------|
| [Cutting exposure](../mastering-process/disc-cutting.md#cutting-exposure) | `disc_cutter.exposure_model: gaussian_spot`, `cutting_spot_fwhm_um`, `exposure_threshold` | Each pit is where a Gaussian cutting spot's exposure exceeds the resist threshold. A threshold below 0.5 lengthens pits and shortens lands by the same amount, which adds a carrier 2nd harmonic. At 0.5 only pits shorter or longer than their neighbours move | none |
| [Aperture corrector](../mastering-process/disc-cutting.md#aperture-corrector) | `disc_cutter.aperture_corrector: cosine`, `aperture_corrector_delay_ns` | The recorder equalises its laser drive against the cutting spot's blur before cutting. Each edge moves by the lengths of its neighbouring runs; video only | none |
| [Pit geometry](../mastering-process/replication.md#pit-geometry) | `disc_replicator.pit_width_um`, `pit_depth_nm`, `depth_transfer`, `wall_angle_deg` | The pits are read as [phase pits](../mastering-process/optical-readout.md#phase-pits): pit and land light interfere. The readout's response changes shape, the depth sets the modulation, and the RF carries a replica of the video below the carrier, stronger for wider pits. `optical_readout.model: linear` reads them with the linear model instead | the predicted HFMI inside IEC 60857 Amendment 2 Figure 18 (NTSC) or IEC 60856 Amendment 2 Figure 19 (PAL) |
| [Surface noise](../mastering-process/replication.md#surface-noise) | `disc_replicator.noise_cnr_db`, `seed` | Noise from the disc's surface roughness, fixed to the disc and read through the spot, so it falls with the readout response and is lower in density where the track moves faster | predicted video SNR ≥ 30 dB, §12.2.2 |
| [Disc defects](../mastering-process/replication.md#disc-defects) | `disc_replicator.defects` (`seed`, `spots`, `scratches`, `defocused`) | Dropouts where the track crosses a defect fixed to the disc: the carrier falls to 1 − δ, smoothed by the spot (or by the beam's footprint for a defect inside the substrate), or vanishes where pits were never pressed. Eccentricity and time-base error move them with the pits. Laser rot (`defects.rot`) makes the carrier noisy and a little weaker in rotted 1 mm cells, more so outward. The run writes their truth, and the rot's spans, to `<name>.dropouts.meta`. The same keys on both standards | §12.2.1: no dropout over 100 µs |
| [Eccentricity](../mastering-process/playback-mechanics.md#eccentricity-and-time-base-error) | `playback_mechanics.eccentricity_um`, `eccentricity_phase_deg` | The track passes the spot faster on one side of the disc than the other, once per revolution. The carrier frequency and the line rate swing by ±e/r, which at 55 mm and 51.7 µm is ±0.094 % (±0.63 IRE at blanking on NTSC; on PAL, at 51.8 µm, ±5.85 mV), and the time base swings by \( 2r\arcsin(e/r)/v \) p-p (both Derived from the track geometry, S10 note) | §4.18.1, §4.19.1 (NTSC 10 µs p-p at 55 mm, PAL 12 µs) |
| [Time-base error](../mastering-process/playback-mechanics.md#eccentricity-and-time-base-error) | `playback_mechanics.time_base` (`sinusoid`, `rotation_harmonics`, `wander`, `speed_offset_ppm`, `speed_drift_ppm_per_s`) | An error in the time at which each part of the track is read: a sinusoid, harmonics of the rotation rate that change with radius, low-frequency servo wander, and a spindle speed offset and drift, as real players show | §4.19.1 (the speed offset and drift are not counted) |
| [Focus error](../mastering-process/playback-mechanics.md#focus-error-and-tilt) | `focus_error_um` | A defocused spot: the readout's response falls, more at high spatial frequencies | §11.3.2 |
| [Tilt](../mastering-process/playback-mechanics.md#focus-error-and-tilt) | `radial_tilt_mrad`, `tangential_tilt_mrad` | Coma from reading through the tilted substrate. A tangential tilt makes the spot asymmetric along the track, which delays and slightly changes the shape of the RF | §11.3.1 |
| [Tracking offset](../mastering-process/playback-mechanics.md#tracking-offset) | `tracking_offset_um` (needs pit geometry) | The spot sits off the track's centre: the signal falls slightly and the crosstalk changes | none |
| [Crosstalk](../mastering-process/optical-readout.md#crosstalk) | `optical_readout.adjacent_tracks: recorded` (needs pit geometry) | The neighbouring revolutions are read through the spot's tails, at about −39 to −72 dB each across the IEC pitch range on NTSC (Derived from the readout models, S11 note: −46 to −72 dB with the linear model, down to −39 dB with phase pits at the 1.4 µm pitch); on PAL −43 to −76 dB with the linear model (S11 note, PAL section; no phase-pit figure is derived for PAL); on CAV discs a faint copy of the previous and next frames | none |
| [Player profile](../mastering-process/player-front-end.md#player-profile) | `player_front_end.profile: bbc_vlp830` | A measured player's photodiode and preamplifier response, Fitted to BBC Research Report RD 1986/01 §3.2.2, Fig. 8: −0.23 dB at 8.1 MHz (−0.19 dB at PAL's 7.1 MHz), about 22 ns of delay. The measured player, the VLP830, is a PAL player (BBC RD 1986/01 §3.2.1) | none |
| [Detector noise](../mastering-process/player-front-end.md#detector-noise) | `player_front_end.noise_cnr_db`, `seed` | White noise from the photodiode, preamplifier and laser, the same at every radius | none |
| [Spurs](../mastering-process/player-front-end.md#spurs) | `player_front_end.spurs`, `rf_capture.spurs` | Lines at fixed frequencies from the player's clocks, and the capture's own 10 MHz line; they keep their frequency whatever the disc's speed. Measured sets are tabled in the S12 developer note | none |
| [Playback events](../mastering-process/playback-mechanics.md#playback-events) | `playback_mechanics.playback` (`start_frame`, `start_field`, `start_offset_us`, `field_count`, `jumps`) | The player starts at any field and angle, and jumps tracks: commanded jumps for still, step, slow, fast and reverse play (CAV only, in the field blanking), and unintended jumps, forward or back, at any instant or repeated (a sticking player). Each jump is instantaneous unless it is given a crossing (below). The run writes the played fields and each splice to `<name>.playback.json`, and the audio and EFM as played. Not with `player_front_end.mtf_equaliser: inverse` | none (CLV has no still pictures, IEC 60857 and IEC 60856 introduction) |
| [Loss of tracking and start-up](../mastering-process/playback-mechanics.md#loss-of-tracking-and-start-up) | `playback_mechanics.playback` (`jumps[].crossing_us`, `jumps[].residual_um`, `open_loop`, `start_up`, `tracking_servo`); needs pit geometry and `optical_readout.adjacent_tracks: recorded` | A jump crosses the tracks between, the carrier dipping at each half pitch, and the tracking servo settles after it; with the loop open the tracks drift past the spot; a start finds focus and runs the spindle up to speed, reading every frequency slow, before the loop closes. The playback truth marks each field read on or off the track | a commanded one-track jump's crossing within the field blanking |

The player has no tangential correction: outside a start-up's run-up the spindle turns at the nominal speed, as when §4.18 and §4.19 are measured, so the RF carries the disc's whole time-base error. A decoder's time-base correction has to remove it.

## Capture

The RF is captured by a modelled Domesday Duplicator by default, or by an `ideal` capture device for fault-finding. The level is measured in a first pass over the run, so a disc run takes about twice as long as one pass. See [RF capture](../mastering-process/rf-capture.md).

## Decoding

| Project | ld-decode |
|---------|-----------|
| Default (`mtf_equaliser: none`) | Default options: ld-decode compensates the readout loss |
| `player_front_end.mtf_equaliser: inverse` | `-m 0`: the RF is already compensated |
| `output.mode: carrier_diagnostic` | `-m 0`: there is no readout |

Add `--PAL` for a PAL run. On PAL, ld-decode adapts its MTF compensation from the 2T pulse unless `--no_mtf_servo` is given; the pinned ld-decode also turns that servo off when `-m` is not 1, so `-m 0` alone leaves the `inverse` and carrier-diagnostic RF uncompensated on PAL too; see [Carrier diagnostic](carrier-diagnostic.md#pal).

The `inverse` equaliser is a diagnostic. It removes the readout's loss up to 84 % of the optical cut-off (Model choice: the window of its Kaiser kernel, S12 note), so comparing it with a default run shows whether a fault lies in the readout model or in the decoder's compensation of it. It cannot be combined with noise, pit geometry, focus error, tilt or tracking offset.

## Run time

The readout and the capture filter dominate. An ideal disc takes about 1.05 s per frame on NTSC and 1.3 s on PAL with eight threads (PAL has more samples per frame: 1 600 000 at 40 MHz against 1 334 667), about the same per second of programme; the RF is byte-identical for any `--threads`. The cutting exposure and the impaired trajectory add about 10–30 %. Pit geometry together with focus error or tilt adds a few seconds at the start of each pass, to compute the readout's response. Surface noise about doubles a run's time, and crosstalk makes it about 2.6 times as long; detector noise and the player profile add little. Analogue audio adds about 5 % with eight threads (about a third on one thread). Pit geometry read as phase pits takes a few seconds at the start of each pass and shares its rendering over the threads, so on many cores it runs about as fast as the ideal disc; with crosstalk about three times as long.

## Diagnostic taps

Every stage's output can be written to a file; see [Diagnostic taps](../reference/diagnostic-taps.md).
