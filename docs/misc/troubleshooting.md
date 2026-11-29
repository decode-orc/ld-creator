# Troubleshooting

## "In-source builds are not supported"

CMake was pointed at the source directory as its build directory. Delete the `CMakeCache.txt` file and `CMakeFiles/` directory it created in the source tree, then configure into a separate directory:

```bash
nix develop "git+file://$PWD" --command cmake -S . -B build -G Ninja
```

## "unknown option", "unknown log level" or "invalid thread count"

ld-creator rejects options it does not recognise. Run `ld-creator --help` for the supported list; see [Command-line options](../reference/cli-options.md). `--threads` takes `auto` or a whole number from 1 to 4096.

## "--project is required"

Every run needs a project file: `ld-creator --project disc.yaml`. Only `--help` and `--version` work without one.

## "output.mode = carrier_diagnostic: the RF is NOT A DISC"

A warning, logged at the start of every carrier-diagnostic run as a reminder that the file is the bare FM carrier, without any disc stage.

## "N RF samples clipped at the converter's range"

A warning: N samples fell outside the converter's range and were clamped to its end codes. In a carrier-diagnostic run this happens only with `rf_capture.level_fraction` at or very near 1.0, where the carrier's peaks reach full scale; lower it to leave headroom.

In a disc run the level is measured from the run itself: its captured RF's peak-to-peak is scaled to `level_fraction` of the converter's range, leaving the rest as headroom, so a disc run at the default 75 % does not clip. A `level_fraction` near 1.0 leaves no headroom; lower it.

## "Run failed: disc_cutter: the cutting exposure lost one edge of a pit or land without its partner"

With `exposure_model: gaussian_spot`, a pit or land too short to develop vanishes with both its edges. Here the exposure crossed the threshold only once near a short feature, so the pit pattern would be inconsistent. Reduce `disc_cutter.cutting_spot_fwhm_um`, or move `exposure_threshold` towards 0.5.

## "Run failed: …"

The run stopped part-way: an input file could not be read, or an output file (the RF, a tap or the resolved project) could not be written. The message names the file. Check that the directories exist and are writable and that there is space. The files already written are incomplete and should be discarded.

## Project errors

Every project error names the key path it concerns. All problems are reported in one run.

### `Cannot read project file: …`

The `--project` path does not exist or cannot be read.

### `Project parse error: …`

The file is not valid YAML. The message gives the line and column.

### `… contains unsupported key '…'`

The key is not part of the [project file](../reference/project-file.md) at that level. Check for a typo, or for a key in the wrong block. `video_rate_converter` and `recording_limiter` have no settings, so they have no block.

### `… needs input.audio_pair: without analogue audio it has no effect` / `… needs input.efm_path: without EFM it has no effect`

`audio_compressor`, `audio_pre_emphasis`, `audio_subcarrier_modulator` and `recording_signal_combiner.analogue_level_db` apply only to a run with analogue audio, and `efm_signal_shaper` and `recording_signal_combiner.efm_level_db` only to a run with EFM. Name the input in the `input` block, or remove the setting.

### `audio_subcarrier_modulator.polarity = negative on a disc with EFM is outside …`

IEC 60857 Amendment 2 §13.5 fixes the polarity of the analogue subcarriers on a disc that also carries EFM. Use `positive`, or list the key in `allow_out_of_tolerance`.

### `recording_signal_combiner: the levels (analogue_level_db, efm_level_db) need a slice level of 0.999 or more on digital silence, beyond the level calibration (register S6.slice_limit)`

On a disc with EFM, the analogue and EFM levels together would drive the slice level to the carrier's peak on digital silence. The level equations assume no pit or land vanishes there, so ld-creator cannot set those levels. Lower `efm_level_db` or `analogue_level_db`; the IEC tolerances (−26 dB EFM, −29 dB analogue at most) are well within the limit.

### `efm_signal_shaper: a time constant coincides with another pole of the EFM filters`

`efm_signal_shaper.high_pass_t1_us` or `pre_emphasis_t2_us` lies within 0.1 % of another time constant of the EFM filters, where their realisation would lose accuracy. Move it slightly; the IEC values are far from any other.

### `audio_subcarrier_modulator.deviation_khz_at_full_scale = …: the pre-emphasised programme peaks at ±… kHz on channel …, and first reaches ±150 kHz at frame …`

IEC 60857 §8.1 requires every instantaneous deviation to stay below ±150 kHz. The audio pre-emphasis raises high frequencies, so at the default ±100 kHz for full scale a full-scale tone above 2.37 kHz goes beyond the limit, and so can loud programme with strong treble. The message names the first frame that reaches the limit.

With `audio_compressor.enabled: true` the scan judges the CX-compressed programme. CX raises quiet passages by up to 21.94 dB, and a sound that starts suddenly after quiet overshoots for a millisecond or so before the compressor's gain falls, so a programme well inside the limit can exceed it once compressed. Lower the programme's level, or let loud passages rise gradually.

- Lower the programme's level in videosynth.
- Lower `audio_subcarrier_modulator.deviation_khz_at_full_scale`, which also lowers the 100 % modulation level.
- Or record it as given: list `audio_subcarrier_modulator.deviation_khz_at_full_scale` in `allow_out_of_tolerance`. Nothing is clipped either way.

A run that starts mid-programme sees the WAV continue on both sides of it, so its first and last frames carry no edge click.

### `"audio_subcarrier_modulator: channel … deviates by … kHz at t = … s (frame …), beyond the IEC 60857 §8.1 limit"`

The run checks the deviation at every modelling-rate sample, more finely than the `--validate` scan. A peak that falls between the scan's points can stop the run here. The remedies are the same as for the scan's error above.

### `Slice level past the carrier's peak: … pits and … lands vanished, merging … edges`

Not an error. The slice level reached the carrier's peak at some points of the programme, so a few pits (or lands) were not cut and their neighbours merged, as a real recorder would cut them ([Recording limiter](../mastering-process/recording-limiter.md#past-the-carriers-peak)). With EFM at the IEC levels the round-trip programme comes close (0.988) without reaching it. A setting that raises the EFM's peaks can reach it even inside its IEC tolerance: on the round-trip programme `efm_level_db` −26, `analogue_level_db` −29 with EFM and `efm_signal_shaper.pre_emphasis_t2_us` 4.9 all do. The vanished pits and lands were already far shorter than a carrier period, and the round trip measures no change in the audio or the EFM. `--validate` checks the levels on digital silence only, so it does not report this. To avoid it, move the setting back towards its default, or lower `efm_level_db`.

### `"recording_limiter: the slice level changes too fast for the carrier …"`

The slice level changed about as fast as the carrier itself, so ld-creator cannot show that each pit edge is cut once. The audio subcarriers and EFM at any setting the project file accepts stay far below this; report it as a bug with the project file.

### `diagnostics.taps[…].stage = 'audio_input' needs input.audio_pair` (or `'audio_subcarrier_modulator'`)

The audio taps write the analogue audio stages, which run only with `input.audio_pair`. Name the channel pair, or remove the tap. The `recording_signal_combiner` tap works without audio: it writes the slice level, 0.

### `… is required` / `… block is required`

`input.video_path`, `disc_cutter.format`, `disc_cutter.start_radius_mm`, `disc_cutter.track_pitch_um` and `output.rf_path` have no default. IEC 60857 gives ranges, not nominal values, for the disc's format, radius and pitch, so each project states them.

### `… must be a number` / `must be an integer` / `must be true or false`

The value has the wrong type. Numbers must not be quoted.

### `… is outside the range …`

The value is outside what the model can compute. `allow_out_of_tolerance` does not change ranges.

### `… is outside the IEC 60857 … tolerance …`

The value is outside the standard's tolerance. If that is intended, for example in a sweep, list the key path in `allow_out_of_tolerance`.

### `allow_out_of_tolerance lists …, which is within its IEC tolerance`

A warning, not an error: the listed key is in tolerance, so the entry is not needed. Remove it so a stale entry does not hide a later mistake.

### `allow_out_of_tolerance lists '…', which is not a key with an IEC tolerance`

Only the keys listed under [`allow_out_of_tolerance`](../reference/project-file.md#allow_out_of_tolerance) have a tolerance.

### `disc_cutter.linear_velocity_m_s is required when disc_cutter.format is clv` / `applies to clv only`

A CLV disc needs its linear velocity; a CAV disc turns once per frame and takes none.

### `… the run of N frames ends at radius … mm, which is outside the IEC 60857 §4.12 limit of 145 mm`

The programme would run past the outer edge of the programme area. Start further in, use fewer frames, or a smaller track pitch.

### `optical_readout.hfmi = … is outside the range the linear readout can give`

The readout model reaches its largest HFMI at full pit contrast. The message gives that largest value for the configured optics. Leave `hfmi` out to use it.

### `optical_readout.hfmi = … is outside the IEC 60857 Figure 18 band`

The value is outside the Figure 18 band at the configured track pitch. Figure 18 defines the band only for pitches 1.4–2.0 µm.

### `disc_replicator.pit_width_um is required when disc_replicator sets pit geometry`

`pit_depth_nm`, `depth_transfer` or `wall_angle_deg` was set without a width. The width has no default because the sources disagree (0.4–0.8 µm); state it, or leave the block empty for the ideal stripe readout.

### `optical_readout.hfmi must not be set with disc_replicator pit geometry`

With pit geometry the HFMI follows from the pit's width, depth and walls. Remove `optical_readout.hfmi`; the resolved project records the predicted value as a comment.

### `the HFMI predicted from the pit geometry, …, is outside the IEC 60857 Figure 18 band`

With `optical_readout.model: linear`, a pit narrower than about 0.69 µm reads below the Figure 18 band at 1.67 µm pitch. List `disc_replicator.pit_width_um` in `allow_out_of_tolerance` to run it anyway, or leave out `model` to read the pits with the phase-pit model, which puts 0.4–0.8 µm pits inside the band. With the phase-pit model, pits much wider than the spot (about 1.3 µm and more, vertical walls) read below the band.

### `disc_replicator.wall_angle_deg = … leaves no pit floor`

The walls' horizontal run, depth × tan(angle), is at least the pit's width. Use a smaller angle, a shallower pit or a wider pit.

### `playback_mechanics.eccentricity_um = … is outside the IEC 60857 §4.18.1 limit … or the §4.19.1 time-base error limit`

The radial deviation (twice the eccentricity) exceeds 160 µm, or the eccentricity's time-base error exceeds §4.19.1 at the run's first or last radius. At 55 mm (CAV) §4.19.1 is reached first, at about 51.8 µm.

### `playback_mechanics.time_base_error_us_pp = … is outside the IEC 60857 §4.19.1 limit`

The sinusoidal time-base error, weighted by the 12 dB/octave roll-off above the corner frequency and added to the eccentricity's, exceeds the limit at the run's first or last radius.

### `playback_mechanics.focus_error_um = … is outside the IEC 60857 §11.3.2 depth of focus`

The focus error exceeds the depth of focus at one end of the run: ±1.3 µm at 55 mm, rising to ±2.5 µm at 145 mm for CAV, and ±1.3 µm for CLV.

### `… (total tilt … mrad) is outside the IEC 60857 §11.3.1 limit of 10 mrad`

The combined radial and tangential tilt, √(radial² + tangential²), exceeds 10 mrad. Both keys are reported; list both in `allow_out_of_tolerance` to allow it.

### `player_front_end.mtf_equaliser = inverse cannot be combined with …`

The diagnostic equaliser inverts the nominal, noiseless readout only. Pit geometry, a focus error, tilt or tracking offset changes the readout, so it would no longer be inverted. The equaliser rebuilds the RF from the pit edges, so noise (`disc_replicator.noise_cnr_db`, `player_front_end.noise_cnr_db`) would be lost, and an exact inverse would amplify it without bound near the cut-off. Use `mtf_equaliser: none`.

### `optical_readout.model = phase_pit needs disc_replicator.pit_width_um`

A phase pit as wide as every track leaves no land light to interfere with, so a 50 % pit pattern reads no signal. Set `disc_replicator.pit_width_um`, or leave out `model` (pits read as stripes use the linear model).

### `optical_readout.adjacent_tracks = recorded needs disc_replicator.pit_width_um`

Pits read as stripes span every track, so there is no separate neighbouring track to read. Set `disc_replicator.pit_width_um` to give the pits a width.

### `playback_mechanics.tracking_offset_um needs disc_replicator.pit_width_um`

As above: with pits read as stripes, the spot's position across the track has no effect. Set a pit width, or leave the offset at 0.

### `disc_replicator.noise_cnr_db = … (predicted video signal-to-noise ratio … dB at … m/s) is outside the IEC 60857 §12.2.2 minimum of 30 dB`

The surface noise is stronger than the standard allows a disc: the video signal-to-noise ratio it predicts at the run's slower end (the inner radius for CAV) is below 30 dB. At 55 mm (CAV) the key must be at least 54.8 dB, at 145 mm 45.9 dB, and on a 10.1 m/s CLV disc 55.3 dB. List `disc_replicator.noise_cnr_db` in `allow_out_of_tolerance` to run a noisier disc.

### `… .seed = … must be 0 or more`

Seeds are non-negative integers.

### `diagnostics.taps[…].stage = '…' does not run with output.mode = carrier_diagnostic`

A carrier-diagnostic run stops after `recording_signal_combiner`, so later stages produce nothing to tap. Tap `cvbs_input`, `video_rate_converter`, `group_delay_predistorter`, `video_pre_emphasis`, `fm_phase_modulator`, `audio_input`, `audio_subcarrier_modulator` or `recording_signal_combiner`, or remove the tap.

### `… uses an unknown path root`

Only `{project}` and `{output}` exist.

## Input errors

### `Input error: cannot open metadata …`

The `.meta` beside the `.cvbs` is missing or is not an SQLite database. It must have the same base name as the `.cvbs`. If `--output-root` is relative, remember that it is relative to the project file's directory.

### `Input error: input video standard is '…'; only NTSC is supported`

Only NTSC recordings are accepted so far.

### `Input error: input signal_type is …` / `signal_state_preset is …` / `sample_encoding_preset is …`

The recording must be composite, time-base stable at 4fsc, in a 4fsc encoding; see [Input files](../reference/input-files.md).

### `Input error: input frame N is truncated` / `is missing`

The `.cvbs` ends partway through a frame, or holds fewer frames than its metadata declares. Regenerate the recording.

### `input.frame_count = … runs beyond the input's … frames` / `diagnostics.taps[…] frames … are beyond the run's … frames`

The requested frames are not all in the file, or a tap's frames are not all in the run.

### `Input error: metadata … has no audio_channel_pair row for channel pair …`

The `.meta` lists the channel pairs that have a WAV, and `input.audio_pair` names one it does not list. Choose a pair the recording has, or regenerate it with audio on that pair.

### `Input error: …_audio_N.wav is sampled at …` / `has … channels` / `…-bit samples` / `is not PCM` / `is not a RIFF or RF64 file`

The WAV is not in the CVBS specification's format: PCM, 2 channels, 48 000 Hz, 24-bit, in RIFF or RF64. See [Input files](../reference/input-files.md#analogue-audio).

### `Input error: …_audio_N.wav holds … samples, so frame … is short` / `the CVBS spec requires offset(N) = …`

The WAV does not cover the run, or its length does not match the video's frame count (8008 samples per 5 frames). It belongs to a different or truncated recording; regenerate it with the video.

### `Input error: cannot open input file ….efm (input.efm_path)` / `cannot open EFM frame index ….efm.meta`

`input.efm_path` names a `.efm` that is missing, or whose `.efm.meta` (the same path with `.meta` added) is missing or is not an SQLite database with an `efm_frame` table.

### `Input error: EFM frame index … has cvbs_file_id …` / `has rows for … frames; the video has …` / `has t_value_offset …` / `counts … t-values, but the .efm holds … bytes`

The EFM stream does not belong to this video, or its index and data disagree. Use the `.efm` written with the `.cvbs`, and keep each `.efm` with its own `.efm.meta`.

### `Input error: ….efm frame …: the t-value at byte … has doubt …` / `is …, outside T3–T11`

The stream is not a clean encoder output. ld-creator records the t-values as the truth that a decoder is measured against, so every t-value must be trusted (doubt 0) and a legal run length.

### `Input error: ….efm frame …: its t-values end at channel bit …` / `… has no t-values, but the stream before it was not closed`

A frame's t-values do not fit its share of the 4 321 800 bit/s channel clock: they end more than 11 bits before its span ends or run past it, or the file's last row does not end exactly at its span end. Or a gap is malformed: its first frame must hold the one t-value that ends the stream at that frame's span start. The stream was not written to the line-locked clock of IEC 60857 Amendment 2 §13.2 and videosynth's `.efm` timing contract, for example by an older videosynth; see [Input files](../reference/input-files.md#efm).

### `Input error: … does not match resolved.cvbs_sha256` (or `meta_sha256`, `audio_sha256`, `efm_sha256`, `efm_meta_sha256`)

A resolved project names input that has changed since it was written, so it would not reproduce its RF. Regenerate the input with the same videosynth project, or run the original project instead.

### `resolved.ld_creator_version = '…' differs from this build`

A warning: the resolved project was written by a different ld-creator build, so its RF may differ.

## "cannot open log output"

The path given to `--log-file` could not be created. Check that the directory exists and is writable.
