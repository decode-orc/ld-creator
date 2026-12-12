# Troubleshooting

Every message ld-creator can print is listed here, grouped by where it comes from: the build, the command line, the project file, the input files and the run. Messages are quoted as the program prints them, with `…` for the parts that vary.

## Build

### "In-source builds are not supported"

CMake was pointed at the source directory as its build directory. Delete the `CMakeCache.txt` file and `CMakeFiles/` directory it created in the source tree, then configure into a separate directory:

```bash
nix develop "git+file://$PWD" --command cmake -S . -B build -G Ninja
```

## Command line

Each of these is printed as `ld-creator: <message>`, followed by the usage text, and ld-creator exits with a non-zero status; the last two differ, as each says. See [Command-line options](../reference/cli-options.md).

### "unknown option '…'"

ld-creator rejects options it does not recognise. Run `ld-creator --help` for the supported list.

### "--project requires a path", "--output-root requires a directory", "--log-file requires a path" / "requires a non-empty path"

The option was the last argument, or was given an empty value.

### "--threads requires a value (auto or a count)" / "invalid thread count '…' (expected auto or 1–4096)"

`--threads` takes `auto` or a whole number from 1 to 4096. The upper bound is a sanity limit of ld-creator's own (Model choice); the RF is the same for any value.

### "--log-level requires a value (info, debug or trace)" / "unknown log level '…' (expected info, debug or trace)"

`--log-level` takes `info`, `debug` or `trace`.

### "--project is required"

Every run needs a project file: `ld-creator --project disc.yaml`. Only `--help` and `--version` work without one.

### "cannot open log output: …"

Printed as `ld-creator: cannot open log output: …`, without the usage text. The path given to `--log-file` could not be created. Check that the directory exists and is writable.

### "cannot resolve project path …"

Logged as an error, without the `ld-creator:` prefix or the usage text. The `--project` path could not be turned into an absolute path, for example because the current directory no longer exists. Give an absolute path.

## Project errors

Project errors start with `Project validation error:` and warnings with `Project validation warning:`. Every message names the key path it concerns, and all problems are reported in one run. Ranges and tolerances for every key are in the [project file reference](../reference/project-file.md).

The file is read and parsed first. Its values are checked only after the input's `.meta` has been read, because the video standard it names sets the defaults and tolerances (see [Video standard](../reference/project-file.md#video-standard)). So a project whose input cannot be read reports that [input error](#input-errors) alone, and its value errors appear once the input is there.

### Reading the file

#### `Cannot read project file: …`

The `--project` path does not exist or cannot be read.

#### `Project parse error: …`

The file is not valid YAML. The message gives the line and column.

#### `the project file must be a mapping of blocks` / `… must be a mapping`

The top level of the file, a block or a tap entry is not a set of `key: value` lines, for example because it is a list or a bare value.

#### `… contains unsupported key '…'`

The key is not part of the [project file](../reference/project-file.md) at that level. Check for a typo, or for a key in the wrong block. `video_rate_converter` and `recording_limiter` have no settings, so they have no block.

#### `… contains duplicate key '…'`

The same key appears twice in one block. Remove one.

#### `… is required` / `… block is required`

The `input`, `disc_cutter` and `output` blocks are required, and so are `input.video_path`, `disc_cutter.format`, `disc_cutter.start_radius_mm`, `disc_cutter.track_pitch_um` and `output.rf_path`. None has a default: IEC 60857 and IEC 60856 give ranges, not nominal values, for the disc's format, radius and pitch, so each project states them. Each tap needs `stage` and `path`, and a `diagnostics` block needs `taps`. In a resolved project, `resolved` needs `ld_creator_version`, `cvbs_sha256`, `meta_sha256` and `rf_sha256`.

#### `… must be a number` / `must be an integer` / `must be true or false` / `must be a string`

The value has the wrong type. Numbers must not be quoted.

#### `… = '…' is not one of: …`

The key takes one of a fixed set of words, which the message lists.

#### `… must be a list of [f_mhz, ns] pairs` / `must be a [f_mhz, ns] pair`

`group_delay_predistorter.delay_ns` is a list of `[frequency in MHz, delay in ns]` pairs.

#### `diagnostics.taps must be a list` / `allow_out_of_tolerance must be a list of key paths`

Write these as YAML lists, one entry per line starting with `-`.

#### `video_standard is output only: …`

A project cannot set the video standard: it is read from the input's `.meta` preset. The resolved project records it as `resolved.video_standard`, for information. Remove the key.

#### `… = '…' uses an unknown path root (only {project} and {output} exist)`

A path starts with `{name}` for a name other than `project` or `output`.

### File names and frames

#### `input.video_path = '…' must name a .cvbs file` / `input.efm_path = '…' must name a .efm file`

Each path must end in its file type's extension.

#### `output.rf_path = '…' must name a .ddd.flac file, as output.format is ddd_flac` / `… must name a .s16 file, as output.format is s16`

`output.rf_path` must end in the extension of [`output.format`](../reference/project-file.md#output), because ld-decode picks its reader by the name's ending. The default format is `ddd_flac`, so a project whose `rf_path` ends in `.s16` and that sets no format gets this error: rename the file to `.ddd.flac`, or add `format: s16` to the `output` block to keep writing `.s16`.

#### `input.first_frame = … must be 0 or more` / `input.frame_count = … must be 1 or more`

Frames are counted from 0, and a run has at least one frame. The same applies to a tap's `first_frame` and `frame_count`.

#### `input.audio_pair = … must be a channel pair 0–7`

The CVBS file format specification allows channel pairs 0 to 7.

### Ranges and tolerances

#### `… is outside the range …`

The value is outside what the model can compute. `allow_out_of_tolerance` does not change ranges.

#### `… is outside the IEC 60857 … tolerance …` (or `… limit …`, `… requirement …`, `… band …`)

The value is outside the standard's tolerance. If that is intended, for example in a sweep, list the key path in `allow_out_of_tolerance`. The sections below explain the tolerances that are not a plain interval. Each message cites the input's standard: IEC 60857 for an NTSC input, IEC 60856 for PAL.

#### `allow_out_of_tolerance lists …, which is within its IEC tolerance`

A warning, not an error: the listed key is in tolerance, so the entry is not needed. Remove it so a stale entry does not hide a later mistake.

#### `allow_out_of_tolerance lists '…', which is not a key with an IEC tolerance` / `lists '…' twice`

Only the keys listed under [`allow_out_of_tolerance`](../reference/project-file.md#allow_out_of_tolerance) have a tolerance, and each may be listed once.

#### `video_pre_emphasis.t1_ns = … must be greater than video_pre_emphasis.t2_ns = …` / `efm_signal_shaper.pre_emphasis_t2_us = … µs must be greater than efm_signal_shaper.pre_emphasis_t3_ns = … ns`

A pre-emphasis network's first time constant must be the longer, or it would cut the high frequencies instead of boosting them (§9.2.4 of IEC 60857 and IEC 60856; IEC 60857 Amendment 2 Figure 24, IEC 60856 Amendment 2 Figure 25).

#### `group_delay_predistorter.delay_ns must start at [0.5, 0] and have at least two points, with frequencies ascending within 0.5–4.2 MHz` (PAL: `0.5–4.8 MHz`)

The table is relative to 0.5 MHz, as IEC 60857 §9.1.7 Figure 8 and IEC 60856 §9.1.6 Figure 11 are, and covers the video band to 4.2 MHz (NTSC) or 4.8 MHz (PAL).

#### `group_delay_predistorter.delay_ns is outside the IEC 60857 §9.1.7 Figure 8 tolerance …` / `is outside the IEC 60856 §9.1.6 Figure 11 tolerance …` / `group_delay_predistorter.enabled = false is outside …`

The table must use the figure's six frequencies, each delay within its tolerance: on NTSC, ±15 ns at 2, 3 and 3.58 MHz, ±30 ns at 4 MHz, ±50 ns at 4.2 MHz; on PAL, ±15 ns at 2 and 3 MHz, ±20 ns at 4 and 4.43 MHz, ±50 ns at 4.8 MHz. §9.1.7 (NTSC) and §9.1.6 (PAL) say pre-distortion "shall" be applied, so turning it off is outside tolerance too. A PAL project given NTSC's table (or NTSC's pre-emphasis, carrier or deviation) is out of tolerance: leave those keys out to take the standard's values.

#### `audio_subcarrier_modulator.polarity = negative on a disc with EFM is outside …`

IEC 60857 Amendment 2 §13.5 fixes the polarity of the analogue subcarriers on an NTSC disc that also carries EFM. Use `positive`, or list the key in `allow_out_of_tolerance`. On PAL `negative` is within tolerance (IEC 60856 §8.2) and needs no entry.

#### `disc_cutter.linear_velocity_m_s is required when disc_cutter.format is clv` / `applies to clv only; …`

A CLV disc needs its linear velocity; a CAV disc turns once per frame (§4.7.1 of both standards: 30000/1001 rev/s on NTSC, 25 rev/s on PAL) and takes none. The CLV tolerance is 10.1–11.4 m/s on NTSC and 8.4–9.5 m/s on PAL (§4.7.2).

#### `disc_cutter.start_radius_mm = …: the run of N frames ends at radius … mm, which is outside the IEC 60857 §4.12 limit of 145 mm` (or `IEC 60856 §4.12`; with programme frames, `the programme's last frame, N, ends …`)

The programme would run past the outer edge of the programme area. Start further in, use fewer frames, or a smaller track pitch. With `disc_cutter.last_programme_frame` the limit applies to the end of the programme, and the lead-out may go beyond it.

#### `disc_cutter.first_programme_frame = … and last_programme_frame = … must name frames of the run's N frames, the first at or before the last`

Both keys count frames of the run from `input.first_frame`. Give a first programme frame at or before the last, both within the run.

#### `disc_cutter.first_programme_frame = …: the programme starts at radius … mm, which is outside the IEC 60857 §4.11 limit of 55 mm` (or `IEC 60856`)

The programme must start at 55 mm or further out; the lead-in lies inside it. Start the run further out, or give more frames of lead-in. With `first_programme_frame` 0 (or absent with `last_programme_frame` set), the run's start radius is checked.

#### `disc_cutter.last_programme_frame = …: the run's lead-out is … mm, which is outside the IEC 60857 §4.14 minimum of 2 mm` (or `IEC 60856`)

A whole lead-out is at least 2 mm wide (about 1200 CAV frames at 1.6667 µm). A run that holds only the start of a lead-out, to read across the programme's end, is expected to fail this: list `disc_cutter.last_programme_frame` in `allow_out_of_tolerance`.

### Cutting

#### `disc_cutter.aperture_corrector = cosine needs disc_cutter.exposure_model: gaussian_spot; …`

The aperture corrector equalises the laser drive against the cutting spot's blur, so it needs a cutting spot of finite size.

#### `disc_cutter.aperture_corrector = cosine: the corrector's strength k = … at … m/s needs k < 0.5 and k < exposure_threshold < 1 − k …`

The corrector's strength grows with the spot's size and its delay, and falls with the track speed. Past these bounds the corrected drive no longer crosses the threshold once per edge ([Disc cutting](../mastering-process/disc-cutting.md#aperture-corrector)). Reduce `disc_cutter.cutting_spot_fwhm_um` or `disc_cutter.aperture_corrector_delay_ns`, or move `exposure_threshold` towards 0.5.

The bound is tighter on PAL, whose track speeds are lower (25 rev/s CAV, 8.4–9.5 m/s CLV). With the default 0.6 µm spot and PAL delay (37.65 ns), \( k \) = 0.4819 at CAV 55 mm, so only thresholds of 0.482–0.518 pass, and a CLV disc at 8.4 m/s, where \( k \) = 0.5098, is refused at any threshold; the 0.6 µm spot passes only from 8.482 m/s (Derived, S8 note).

#### `disc_cutter.aperture_corrector = cosine is defined for the video FM only: …; remove input.audio_pair and input.efm_path`

The corrector's source, US 4,616,356, adds the audio after it, and after the limiter the audio and EFM are in the pits' duty cycle, which the corrector would weaken. It cannot be combined with analogue audio or EFM.

### Pit geometry and readout

#### `disc_replicator.pit_width_um is required when disc_replicator sets pit geometry …`

`pit_depth_nm`, `depth_transfer` or `wall_angle_deg` was set without a width. The width has no default because the sources disagree (0.4–0.8 µm; S9 note); state it, or leave the block empty for the ideal stripe readout.

#### `disc_replicator.wall_angle_deg = … leaves no pit floor: …`

The walls' horizontal run, depth × tan(angle), is at least the pit's width. Use a smaller angle, a shallower pit or a wider pit.

#### `optical_readout.hfmi must not be set with disc_replicator pit geometry: …`

With pit geometry the HFMI follows from the pit's width, depth and walls. Remove `optical_readout.hfmi`; the resolved project records the predicted value as a comment.

#### `optical_readout.hfmi = … is outside the range the linear readout can give: …`

The readout model reaches its largest HFMI at full pit contrast. The message gives that largest value for the configured optics. Leave `hfmi` out to use it.

#### `optical_readout.hfmi = … is outside the IEC 60857 Figure 18 band …` (PAL: `IEC 60856 Figure 19 band`)

The value is outside the Figure 18 band (on PAL, IEC 60856 Amendment 2 Figure 19, which has the same limits) at the configured track pitch. The band, read from the figure, runs from 0.16–0.40 at 1.4 µm to 0.18–0.42 at 2.0 µm, linear in pitch between them (IEC 60857 Amendment 2 Figure 18, read from the figure to ±0.01; IEC 60856 Amendment 2 Figure 19 has the same limits). The figures define the band only for pitches 1.4–2.0 µm.

#### `the HFMI predicted from the pit geometry, …, is outside the IEC 60857 Figure 18 band` (PAL: `IEC 60856 Figure 19 band`)

With `optical_readout.model: linear`, a pit narrower than about 0.69 µm reads below the Figure 18 band at 1.67 µm pitch. List `disc_replicator.pit_width_um` in `allow_out_of_tolerance` to run it anyway, or leave out `model` to read the pits with the phase-pit model, which puts 0.4–0.8 µm pits inside the band. With the phase-pit model, pits much wider than the spot (about 1.3 µm and more, vertical walls) read below the band. These widths are Derived from the readout models (S9 note, "Predicted HFMI"; S11 note).

#### `optical_readout.model = phase_pit needs disc_replicator.pit_width_um: …`

A phase pit as wide as every track leaves no land light to interfere with, so a 50 % pit pattern reads no signal. Set `disc_replicator.pit_width_um`, or leave out `model` (pits read as stripes use the linear model).

#### `optical_readout.adjacent_tracks = recorded needs disc_replicator.pit_width_um: …`

Pits read as stripes span every track, so there is no separate neighbouring track to read. Set `disc_replicator.pit_width_um` to give the pits a width.

#### `playback_mechanics.tracking_offset_um needs disc_replicator.pit_width_um: …`

As above: with pits read as stripes, the spot's position across the track has no effect. Set a pit width, or leave the offset at 0.

#### `player_front_end.mtf_equaliser = inverse cannot be combined with …`

The diagnostic equaliser inverts the nominal, noiseless readout of one forward read only. A playback reads the disc out of order, so it is refused with the equaliser. Pit geometry, a focus error, tilt or tracking offset changes the readout, so it would no longer be inverted. The equaliser rebuilds the RF from the pit edges, so noise (`disc_replicator.noise_cnr_db`, `player_front_end.noise_cnr_db`) would be lost, and an exact inverse would amplify it without bound near the cut-off. Use `mtf_equaliser: none`.

### Playback

#### `playback_mechanics.eccentricity_um = … is outside the IEC 60857 §4.18.1 limit … or the §4.19.1 time-base error limit …` (or `IEC 60856`)

The radial deviation (twice the eccentricity) exceeds 160 µm (§4.18.1), or the eccentricity's time-base error exceeds §4.19.1 at the run's first or last radius. On NTSC §4.19.1 gives 10 µs p-p at 55 mm and 4 µs (CAV) or 10 µs (CLV) at 145 mm; on PAL (IEC 60856 §4.19.1) 12 µs p-p at 55 mm and 4.6 µs (CAV) or 12 µs (CLV) at 145 mm. ld-creator interpolates linearly between the two radii (Model choice, S10 note). At 55 mm (CAV) §4.19.1 is reached first, at 51.78 µm on NTSC and 51.84 µm on PAL (Derived from the time-base error \( 2r\arcsin(e/r)/v \), S10 note); 51.7 µm (NTSC) and 51.8 µm (PAL) are the largest values to 0.1 µm that pass.

#### `playback_mechanics.time_base.sinusoid.us_pp = …`, `….rotation_harmonics` or `….wander.ns_rms = …` `is outside the IEC 60857 §4.19.1 limit …` (or `IEC 60856`)

The time-base error, weighted by the 12 dB/octave roll-off above the corner frequency that §4.19.1 states (30 Hz on NTSC, 25 Hz on PAL, falling at 145 mm on CLV to 10 Hz and 9 Hz) and added to the eccentricity's, exceeds the limit over the run's radii. The sinusoid and each rotation harmonic are weighted at their frequency and added; the wander counts as 2√2 times its weighted rms; the speed offset and drift are not counted. The total is checked at the run's first and last radius, and at every whole millimetre between when `rotation_harmonics` are set. Each component that is set is reported, and each has its own `allow_out_of_tolerance` path. How the parts are combined is ld-creator's reading of §4.19.1 (Model choice, S10 note, "Time-base spectrum").

#### `playback_mechanics.time_base.rotation_harmonics has … entries; at most 10` / `….order = … repeats an earlier entry's order` / `….wander.low_hz = … must be below high_hz = …`

`rotation_harmonics` holds at most one entry per order, orders 1–10. The wander's band needs `low_hz` below `high_hz`.

#### `playback_mechanics.time_base.rotation_harmonics reach … µs p-p over the run's radii; at most 50`

A harmonic's amplitude, `us_pp + us_pp_per_mm × (r − 55)`, passes 50 µs p-p, or falls below 0, at a radius the run reads. Lower `us_pp_per_mm` or the amplitude.

#### `playback_mechanics.time_base.speed_offset_ppm and speed_drift_ppm_per_s reach … ppm over the run; at most 100`

The offset plus the drift over the run's duration passes 100 ppm. Shorten the run or lower the drift.

#### `playback_mechanics: the time-base components modulate the read rate by … in sum; it must stay below 0.5 …`

Each component's rate modulation (its half amplitude times 2π times its frequency) is summed. At 0.5 or more the spot could stop or run backwards along the track. Lower the high-frequency parts: harmonics of high order, the sinusoid at a high frequency, or the wander's upper band.

#### `playback_mechanics.playback.field_count = … must be at least 1` / `.start_frame = … must be 0 or more` / `.start_field = … must be 1 or 2` / `.start_offset_us = … must be at least 0 and less than a field period, … µs`

The playback's start and length ([project file](../reference/project-file.md#playback_mechanicsplayback)). A start between fields is given by `start_offset_us`, at most a field period after the field's start (16 683.33 µs on NTSC, 20 000 µs on PAL).

#### `playback_mechanics.playback.jumps[N] is a commanded jump on a CLV disc: …`

Commanded jumps are the modes of play (still, step, slow, fast, reverse), which IEC 60857 and IEC 60856 do not allow on CLV. To jump on a CLV disc, use `kind: unintended` with a time.

#### `playback_mechanics.playback.jumps[N] (field … / time … s, with its repeats) must fall after the playback's start and before its end, … s`

A jump at the very start or at or after the end has no effect, so it is refused. Commanded jumps count fields from 0 at the playback's start; check `field + repeat · every_fields` against `field_count`, and for an unintended jump `time_s + repeat · every_s` against the playback's length.

#### `playback_mechanics.playback.jumps[N].every_fields = … must be at least 1 when repeat is more than 0` / `….every_s = … must be more than 0 …` / `….repeat = … must be 0 or more`

A repeating jump needs its interval: `every_fields` for a commanded jump, `every_s` for an unintended one.

#### `playback_mechanics.playback.jumps[N].time_s is not a key of a commanded jump` (or `field … of an unintended jump`)

A commanded jump is placed by `field` (and repeats by `every_fields`), an unintended one by `time_s` (and `every_s`). Use the keys of the jump's kind.

#### `playback_mechanics.playback reads recording time …–… s, beyond the run's N frames (0–… s)`

A jump, or the start, takes the spot off the recorded frames: before the run's first frame (a jump back from too near the start) or past its last. Start later or earlier, jump fewer tracks, or give the run more frames.

#### `playback_mechanics.playback reads back over … s of recording, whose pit edges would take up to … MB, more than the limit of 4000 MB; …`

To read a stretch of disc again, ld-creator holds its pit edges, and the most it holds at once is bounded at 4 GB: about 8.5 s of recording on NTSC and 10.5 s on PAL. Reverse or repeated play over that span at once is refused; read back over fewer frames, or split the playback into runs.

#### `diagnostics.taps[N] frames …–… are beyond the playback's N frames`

With a playback, taps of `playback_mechanics` and the stages after it are of the RF, and count frames from the playback's start. Keep their frames within `field_count / 2`, rounded up.

#### `playback_mechanics.playback moves the spot off the track (crossing_us, residual_um, open_loop or start_up): that needs disc_replicator.pit_width_um and optical_readout.adjacent_tracks = recorded, …`

When the spot leaves the track, the readout reads the tracks it crosses, so the pits need a width and the neighbouring tracks must be read. Set `disc_replicator.pit_width_um` and `optical_readout.adjacent_tracks: recorded`, or remove the loss-of-tracking keys.

#### `playback_mechanics.playback.jumps[N].crossing_us = … is longer than the field-blanking interval, … µs (ITU-R BT.1700 Table 2 item j): …`

A commanded jump is placed in the field blanking, so it must also land there: at most 1272.6 µs on NTSC (20 lines and 1.5 µs) and 1612 µs on PAL (25 lines and 12 µs). Shorten `crossing_us`, or make the jump `unintended`, which may cross for up to 100 ms.

#### `….residual_um = … is more than half the track pitch, … µm: the servo would capture the neighbouring track` / `playback_mechanics.tracking_offset_um = … is more than half the track pitch, … µm: the servo would hold the neighbouring track`

Past half the pitch the spot is nearer the next track, so the servo would settle on that one instead. Keep the residual or offset within half `disc_cutter.track_pitch_um`, and use a jump's `tracks` to land on another track.

#### `playback_mechanics.playback: … at … s lasts until … s, beyond the playback's end, … s` / `… starts before … has finished, at … s`

Each crossing, open loop and the start-up must finish, settling included, before the playback ends and before the next one starts. Move the events apart, shorten them, or lengthen `field_count`. The settling lasts until the spot is within 0.1 nm of the track: about 30 ms with the default servo.

#### `playback_mechanics.playback.start_up.focus_start_um needs |playback_mechanics.focus_error_um| within the readout's focus limit, … µm …`

The focus path ends at the static focus error, so that error must be one the readout can render: within 10 µm, or less with a fine pitch and a wide aperture ([Optical readout](../mastering-process/optical-readout.md#loss-of-tracking)). Reduce `focus_error_um`.

#### `playback_mechanics.focus_error_um = … is outside the IEC 60857 §11.3.2 depth of focus …` (or `IEC 60856`)

The focus error exceeds the depth of focus at one end of the run: ±1.3 µm at 55 mm, rising to ±2.5 µm at 145 mm for CAV, and ±1.3 µm for CLV (§11.3.2, the same on both standards).

#### `… (total tilt … mrad) is outside the IEC 60857 §11.3.1 limit of 10 mrad` (or `IEC 60856`)

The combined radial and tangential tilt, \( \sqrt{\text{radial}^2 + \text{tangential}^2} \), exceeds 10 mrad. Both keys are reported; list both in `allow_out_of_tolerance` to allow it.

### Noise

#### `disc_replicator.noise_cnr_db = … (predicted video signal-to-noise ratio … dB at … m/s) is outside the IEC 60857 §12.2.2 minimum of 30 dB` (or `IEC 60856`)

The surface noise is stronger than the standard allows a disc: the video signal-to-noise ratio it predicts at the run's slower end (the inner radius for CAV) is below 30 dB. On the ideal NTSC disc the key must be at least 54.8 dB at 55 mm (CAV), 45.9 dB at 145 mm, and 55.3 dB on a 10.1 m/s CLV disc. On PAL the same key predicts less (its signal, de-emphasis, 5.5 MHz band and slower speeds), so the key must be at least 62.6 dB at 55 mm (CAV), 50.3 dB at 145 mm, 63.5 dB on an 8.4 m/s CLV disc and 60.0 dB on a 9.5 m/s CLV disc: a PAL inner-radius run at 60 dB is refused (Derived, S9 note, "Video signal-to-noise ratio" and its PAL section). List `disc_replicator.noise_cnr_db` in `allow_out_of_tolerance` to run a noisier disc.

#### `… .seed = … must be 0 or more`

Seeds are non-negative integers.

### Disc defects

#### `disc_replicator.defects.… must be a [low, high] pair of numbers`

A range key, such as `spots.depth` or `defocused.diameter_um`, is two numbers in brackets: `depth: [0.8, 1.0]`. For a single value, give it twice.

#### `disc_replicator.defects.… = [a, b] must not have its low end above its high end` / `….spots.size_min_um = … must be below ….spots.size_max_um = …`

Swap the two ends. An end outside the key's range is reported with its index, for example `disc_replicator.defects.scratches.angle_deg[0] = 2 is outside the range 5–90`. The ranges are in the [project-file reference](../reference/project-file.md#disc_replicatordefects).

#### `disc_replicator.defects.spots.size_law = '…' is not one of: exponential, inverse_square, exp_sqrt`

The size law is one of Isailović's three; `exponential` is the default and the best fit on most surveyed discs.

#### `disc_replicator.defects.…: the longest dropout a … can cause, … µs at … m/s, is outside the IEC 60857 §12.2.1 limit of 100 µs` (or `IEC 60856`)

The largest defect the keys allow would hide the signal for longer than the standard allows a dropout, at the run's slowest track speed (its inner radius for CAV). The key named first is the one to change or to list in `allow_out_of_tolerance`:

- spots: `size_max_um`;
- scratches: `width_um` (the longest chord is the largest width over the sine of the smallest angle, so raising the low end of `angle_deg` also helps);
- defocused defects: `diameter_um` (the longest chord is the largest diameter plus the beam's footprint at the largest distance on each side, so lowering `distance_mm` also helps).

The defocused defaults reach 128.6 µs at 55 mm on NTSC, as the longest dropouts on damaged discs do (S9 note, "Disc defects"). So a project that turns them on either lists `disc_replicator.defects.defocused.diameter_um` in `allow_out_of_tolerance` or narrows their ranges.

#### `resolved.dropouts_sha256 is required when disc_replicator.defects is set` / `resolved.dropouts_sha256 needs disc_replicator.defects` (or `playback_mechanics.playback.start_up …`)

A resolved project from a disc run with defects, or with a start-up whose focus path starts beyond the readout's focus limit, records the hash of its dropout truth, and one without either does not. The `resolved` block or the `defects` block was edited by hand; run the original project again.

### Analogue audio and EFM

#### `… needs input.audio_pair: without analogue audio it has no effect` / `… needs input.efm_path: without EFM it has no effect`

`audio_compressor`, `audio_pre_emphasis`, `audio_subcarrier_modulator` and `recording_signal_combiner.analogue_level_db` apply only to a run with analogue audio, and `efm_signal_shaper` and `recording_signal_combiner.efm_level_db` only to a run with EFM. Name the input in the `input` block, or remove the setting.

#### `input.audio_pair and input.efm_path are both set, but on a PAL disc with EFM the analogue audio subcarriers shall not be recorded (IEC 60856 Amendment 2 §13.4); remove one of them. allow_out_of_tolerance cannot waive this rule`

The input is PAL and the project names both `input.audio_pair` and `input.efm_path`. On a PAL disc with EFM "the analogue audio subcarriers shall not be recorded" (IEC 60856 Amendment 2 §13.4), so a PAL disc carries the analogue audio or the EFM, never both. This is a rule, not a tolerance: `allow_out_of_tolerance` cannot waive it. Remove one of the two keys: record the programme either as analogue audio (`input.audio_pair`) or as EFM (`input.efm_path`). Remove with it the settings that only the removed input uses (`audio_compressor`, `audio_pre_emphasis`, `audio_subcarrier_modulator` and `recording_signal_combiner.analogue_level_db` for the analogue audio; `efm_signal_shaper` and `recording_signal_combiner.efm_level_db` for the EFM), or the project is refused with an error such as `efm_signal_shaper needs input.efm_path: without EFM it has no effect`. An NTSC disc records both, the subcarriers at −30 dB with EFM (IEC 60857 Amendment 2 §13.4).

#### `Input error: recording_signal_combiner: the levels (analogue_level_db, efm_level_db) need a slice level of 0.999 or more on digital silence, beyond the level calibration (register S6.slice_limit)`

On a disc with EFM, the analogue and EFM levels together would drive the slice level to the carrier's peak on digital silence. The level equations assume no pit or land vanishes there, so ld-creator cannot set those levels. The 0.999 bound is ld-creator's own (Model choice: the margin below 1 at which the level equations still hold; S6 note, "Bound on |s|"). Lower `efm_level_db` or `analogue_level_db`. At the nominal levels digital silence reaches 0.78 on NTSC and 0.66 on PAL, where the disc has no subcarriers (Derived, S6 note); on PAL the bound allows at most −19.44 dB of EFM. The IEC tolerances (−26 dB EFM, −29 dB analogue at most) stay within the bound. A run can also stop with `Input error: recording_signal_combiner: analogue_level_db = … and efm_level_db = … need a slice level beyond the level calibration …`, which means the same.

#### `Input error: efm_signal_shaper: a time constant coincides with another pole of the EFM filters …`

`efm_signal_shaper.high_pass_t1_us` or `pre_emphasis_t2_us` lies within 0.1 % of another time constant of the EFM filters, where their realisation would lose accuracy. The 0.1 % is a Model choice (E2 note). Move the value slightly; the IEC values are far from any other.

#### `audio_subcarrier_modulator.deviation_khz_at_full_scale = …: the pre-emphasised programme peaks at ±… kHz on channel …, and first reaches ±150 kHz at frame …`

IEC 60857 §8.1 (IEC 60856 §8.1 on PAL; the message cites the input's standard) requires every instantaneous deviation to stay below ±150 kHz. The audio pre-emphasis raises high frequencies, so at the default ±100 kHz for full scale a full-scale tone above 2.37 kHz goes beyond the limit (Derived: \( |1 + j\omega t_1| = 1.5 \) at \( f = \sqrt{1.25}/(2\pi \cdot 75\,\mu\text{s}) \), A3 note), and so can loud programme with strong treble. The message names the first frame that reaches the limit.

With `audio_compressor.enabled: true` the scan judges the CX-compressed programme. CX raises quiet passages by up to 21.94 dB (Derived from the knee of Appendix B Figure B1, 0.08 of the 0 dB reference, the same in IEC 60857 and IEC 60856; A2 note), and a sound that starts suddenly after quiet overshoots for a millisecond or so before the compressor's gain falls, so a programme well inside the limit can exceed it once compressed. Lower the programme's level, or let loud passages rise gradually.

- Lower the programme's level in videosynth.
- Lower `audio_subcarrier_modulator.deviation_khz_at_full_scale`, which also lowers the 100 % modulation level.
- Or record it as given: list `audio_subcarrier_modulator.deviation_khz_at_full_scale` in `allow_out_of_tolerance`. Nothing is clipped either way.

A run that starts mid-programme sees the WAV continue on both sides of it, so its first and last frames carry no edge click.

### Diagnostic taps

#### `diagnostics.taps[…].stage = '…' is not a stage with a tap: …`

The message lists the stages that have a tap; see [Diagnostic taps](../reference/diagnostic-taps.md).

#### `diagnostics.taps[…].stage = '…' needs input.audio_pair: the run has no analogue audio` / `needs input.efm_path: the run has no EFM`

The `audio_input`, `audio_compressor` and `audio_subcarrier_modulator` taps write the analogue audio stages, which run only with `input.audio_pair`; the `efm_input` and `efm_signal_shaper` taps need `input.efm_path`. Name the input, or remove the tap. The `recording_signal_combiner` tap works without either: it writes the slice level, 0.

#### `diagnostics.taps[…].stage = '…' does not run with output.mode = carrier_diagnostic, …`

A carrier-diagnostic run stops after `recording_signal_combiner`, so later stages produce nothing to tap. Tap `cvbs_input`, `video_rate_converter`, `group_delay_predistorter`, `video_pre_emphasis`, `fm_phase_modulator`, `audio_input`, `audio_compressor`, `audio_subcarrier_modulator`, `efm_input`, `efm_signal_shaper` or `recording_signal_combiner`, or remove the tap.

#### `diagnostics.taps[…].path must not be empty` / `path = '…' is used by another tap`

Each tap writes its own file.

#### `input.first_frame = … is beyond the input's … frames` / `input.frame_count = … runs beyond the input's … frames` / `diagnostics.taps[…] frames … are beyond the run's … frames`

The requested frames are not all in the file, or a tap's frames are not all in the run.

### Resolved projects

#### `resolved.… must be 64 lower-case hexadecimal digits` / `resolved.audio_sha256 is required when input.audio_pair is set` / `resolved.efm_sha256 needs input.efm_path`

The `resolved` block was edited by hand, or copied into a project with different inputs. Run the original project again to write a fresh resolved project.

#### `Input error: … does not match resolved.cvbs_sha256` (or `meta_sha256`, `audio_sha256`, `efm_sha256`, `efm_meta_sha256`)

A resolved project names input that has changed since it was written, so it would not reproduce its RF. Regenerate the input with the same videosynth project, or run the original project instead.

#### `resolved.video_standard = '…' must be NTSC or PAL` / `Input error: resolved.video_standard = '…' but the input is …`

The resolved project records the standard of the input it was run on. It was edited by hand, or its input has been replaced by a recording of the other standard. Run the original project again.

#### `resolved.ld_creator_version = '…' differs from this build`

A warning: the resolved project was written by a different ld-creator build, so its RF may differ.

## Input errors

Input errors start with `Input error:`. The first one found stops the checks.

### Video

The input errors from the `.meta`'s declarations (standard, signal type, signal state and encoding) end with the `.meta`'s path in parentheses, shown below as `(….meta)` where it is quoted.

#### `Input error: cannot open metadata …` / `metadata … has no readable cvbs_file table` / `has no cvbs_file row` / `has more than one cvbs_file row`

The `.meta` beside the `.cvbs` is missing, is not an SQLite database, or does not describe exactly one recording. It must have the same base name as the `.cvbs`. If `--output-root` is relative, remember that it is relative to the project file's directory.

#### `Input error: input video standard is '…'; it must be NTSC or PAL`

The `.meta` preset names a video standard LaserVision does not record, such as `PAL_M` or `SECAM`. Only `NTSC` (IEC 60857) and `PAL` (IEC 60856) recordings can be put on a disc.

#### `Input error: input signal_type is '…'; a LaserVision disc records composite video` / `input signal_state_preset is '…'; it must be STANDARD_STABLE_LOCKED or STANDARD_STABLE_UNLOCKED (4fsc, time-base stable)`

The recording must be composite and time-base stable at 4fsc; see [Input files](../reference/input-files.md#video).

#### `Input error: input sample_encoding_preset is '…'; it must be CVBS_U10_4FSC, CVBS_U16_4FSC, CVBS_S16_4FSC or CVBS_TPG21_4FSC` (on PAL followed by ` (PAL: CVBS_U10_4FSC or CVBS_S16_4FSC)`)

The recording is not in a 4fsc encoding with a defined level mapping. NTSC accepts the four listed; PAL accepts `CVBS_U10_4FSC` and `CVBS_S16_4FSC` only (next entry).

#### `Input error: input sample_encoding_preset is '…', which cannot store the IEC 60856 §9.1.2 pilot burst below sync; PAL input must be CVBS_U10_4FSC or CVBS_S16_4FSC`

The input is PAL in `CVBS_U16_4FSC` or `CVBS_TPG21_4FSC`. The IEC 60856 §9.1.2 pilot burst swings 600 mV peak-to-peak about sync tip, down to about −600 mV, below the lowest value those encodings store (about −305 mV and −310 mV), so its trough would be clipped at sync. Regenerate the recording in `CVBS_S16_4FSC` or `CVBS_U10_4FSC`, with the pilot burst on (videosynth: `laserdisc: {pilot_burst: true}`); see [Input files](../reference/input-files.md#levels).

#### `Input error: cannot open input file …` / `short read from input file …`

The `.cvbs` is missing, unreadable, or shorter than it was when opened.

#### `Input error: input frame N is truncated` / `is missing` / `the input file holds N frames, but the metadata declares M` / `the input file holds no frames`

The `.cvbs` ends partway through a frame, holds a different number of frames from the number its metadata declares, or is empty. Regenerate the recording.

### Analogue audio

#### `Input error: metadata … has no audio_channel_pair row for channel pair …`

The `.meta` lists the channel pairs that have a WAV, and `input.audio_pair` names one it does not list. Choose a pair the recording has, or regenerate it with audio on that pair.

#### `Input error: …_audio_N.wav is sampled at …` / `has … channels` / `…-bit samples` / `is not PCM` / `is not a RIFF or RF64 file` / `is not a WAVE file`

The WAV is not in the CVBS specification's format: PCM, 2 channels, 48 000 Hz, 24-bit, in RIFF or RF64. See [Input files](../reference/input-files.md#analogue-audio).

#### `Input error: …_audio_N.wav is too short to be a WAV file` / `has no data chunk` / `has its data chunk before the fmt chunk` / `is truncated` / other chunk messages

The WAV's structure is damaged or not in the form the CVBS specification allows: a 16-byte PCM `fmt` chunk before the `data` chunk, and for RF64 a `ds64` chunk first, with no table, and the RIFF and data sizes set to 0xFFFFFFFF (EBU Tech 3306). Regenerate it with videosynth.

#### `Input error: …_audio_N.wav holds … samples, so frame … is short` / `the CVBS spec requires offset(N) = …`

The WAV does not cover the run, or its length does not match the video's frame count: on NTSC 8008 samples per 5 frames, from 48 kHz and the frame rate of 30000/1001 Hz; on PAL 1920 samples per frame, from 48 kHz and 25 Hz, so a file of *N* frames holds 1920·*N* samples. For example, a 3-frame PAL file of 5759 samples gives `… holds 5759 samples, so frame 2 is short: it needs samples up to 5760 (input.audio_pair = 0)`. It belongs to a different or truncated recording; regenerate it with the video.

### EFM

#### `Input error: cannot open input file ….efm (input.efm_path)` / `cannot open EFM frame index ….efm.meta` / `EFM frame index … is not a readable SQLite database` / `has no readable efm_frame table` / `cannot read the efm_frame rows of …`

`input.efm_path` names a `.efm` that is missing, or whose `.efm.meta` (the same path with `.meta` added) is missing or is not an SQLite database with an `efm_frame` table.

#### `Input error: EFM frame index … has user_version …` / `row for frame … has cvbs_file_id …` / `has no row for frame …` / `has rows for … frames; the video has …` / `has t_value_offset …` / `counts … t-values, but the .efm holds … bytes`

The EFM stream does not belong to this video, or its index and data disagree. Use the `.efm` written with the `.cvbs`, and keep each `.efm` with its own `.efm.meta`.

#### `Input error: ….efm frame …: the t-value at byte … has doubt …` / `is …, outside T3–T11`

The stream is not a clean encoder output. ld-creator records the t-values as the truth that a decoder is measured against, so every t-value must be trusted (doubt 0) and a legal run length (T3–T11, IEC 60908).

#### `Input error: ….efm frame …: its t-values end at channel bit …` / `… has no t-values, but the stream before it was not closed`

A frame's t-values do not fit its share of the 4 321 800 bit/s channel clock: they end more than 11 bits before its span ends or run past it, or the file's last row does not end exactly at its span end. Or a gap is malformed: its first frame must hold the one t-value that ends the stream at that frame's span start. The stream was not written to the line-locked clock of IEC 60857 Amendment 2 §13.2 (IEC 60856 Amendment 2 §13.2 on PAL) and videosynth's `.efm` timing contract, for example by an older videosynth; see [Input files](../reference/input-files.md#efm). During a run the same checks report as `Run failed: efm_input: …`.

## Run messages

### "output.mode = carrier_diagnostic: the RF is NOT A DISC"

A warning, logged at the start of every carrier-diagnostic run as a reminder that the file is the bare FM carrier, without any disc stage.

### "N RF samples clipped at the converter's range"

A warning: N samples fell outside the converter's range and were clamped to its end codes. In a carrier-diagnostic run this happens only with `rf_capture.level_fraction` at or very near 1.0, where the carrier's peaks reach full scale, or where programme EFM takes the slice level past 0.999 (see [Carrier diagnostic](../user-manual/carrier-diagnostic.md#what-it-contains)); lower `level_fraction` to leave headroom.

In a disc run the level is measured from the run itself: its captured RF's peak-to-peak is scaled to `level_fraction` of the converter's range, leaving the rest as headroom, so a disc run at the default 75 % does not clip. A `level_fraction` near 1.0 leaves no headroom; lower it.

With `disc_replicator.defects`, the level is measured on the disc without its defects, as an operator sets it on the programme's RF. A deep defect steps the photocurrent's mean, and its transient can pass the headroom and clip, as on a real capture: the spots of the median capture (9 dropouts in 100 frames at 55 mm) clip 127 samples. The clipped samples are those defects' and do not change the rest of the run. To avoid them, lower `level_fraction`.

### "Slice level past the carrier's peak: … pits and … lands vanished, merging … edges"

Not an error. The slice level reached the carrier's peak at some points of the programme, so a few pits (or lands) were not cut and their neighbours merged, as a real recorder would cut them ([Recording limiter](../mastering-process/recording-limiter.md#past-the-carriers-peak)). With EFM at the IEC levels the round-trip programme comes close (0.988) without reaching it. A setting that raises the EFM's peaks can reach it even inside its IEC tolerance: on the round-trip programme `efm_level_db` −26, `analogue_level_db` −29 with EFM and `efm_signal_shaper.pre_emphasis_t2_us` 4.9 all do. The vanished pits and lands were already far shorter than a carrier period, and the round trip measures no change in the audio or the EFM. These figures are the round trip's results (S6 note, "Bound on |s|"). `--validate` checks the levels on digital silence only, so it does not report this. To avoid it, move the setting back towards its default, or lower `efm_level_db`.

### "Disc defects: N met, M dropouts, the longest … us, … % of the run in dropout"

Information, logged by every disc run with `disc_replicator.defects`, with the path of the [dropout truth](../reference/rf-output.md#dropout-truth). N counts the defects the followed track crosses, M their crossings (a defect wider than the track pitch is crossed on several revolutions). 0 met is not an error: at the default 10 spots per cm² a CAV run at 55 mm meets about one spot in ten frames (the density × the mean spot width, 3.3 µm, × the track's length; Derived), so a short run usually meets none. Raise `spots.density_per_cm2` to see dropouts in a short run.

### "Run failed: …"

The run stopped part-way. The files already written are incomplete and should be discarded. The common causes:

- An input file could not be read, or an output file (the RF, a tap or the resolved project) could not be written: `cannot create directory …`, `cannot create …` or `cannot write …`. The message names the file. Check that the directories exist and are writable and that there is space.
- `disc_cutter: the cutting exposure lost one edge of a pit or land without its partner; …`: with `exposure_model: gaussian_spot`, a pit or land too short to develop vanishes with both its edges. Here the exposure crossed the threshold only once near a short feature, so the pit pattern would be inconsistent. Reduce `disc_cutter.cutting_spot_fwhm_um`, or move `exposure_threshold` towards 0.5.
- `audio_subcarrier_modulator: channel … deviates by … kHz at t = … s (frame …), beyond the IEC 60857 §8.1 limit of ±150 kHz …` (PAL: `IEC 60856 §8.1`): the run checks the deviation at every modelling-rate sample, more finely than the `--validate` scan's 16 points per sample. A peak that falls between the scan's points can stop the run here. The remedies are the same as for the scan's error above.
- `recording_limiter: the slice level changes too fast for the carrier …`: the slice level changed about as fast as the carrier itself, so ld-creator cannot show that each pit edge is cut once. The audio subcarriers and EFM at any setting the project file accepts stay far below this; report it as a bug with the project file.

Any other `Run failed:` message (for example from `recording_limiter`, `efm_low_pass`, `efm_signal_shaper`, the readout, the capture or the RF writer) is an internal consistency check that should never fail; please [report it](issue-reporting.md) with the project file.
