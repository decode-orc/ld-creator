# Command Line

ld-creator is a command-line program. A run is described by a [project file](../reference/project-file.md); the command line only says where it is and how to run:

```bash
ld-creator --project disc.yaml                       # run the project
ld-creator --project disc.yaml --validate            # check it, write nothing
ld-creator --project disc.yaml --output-root build   # {output} = build/ beside the project file
ld-creator --project disc.yaml --threads 1           # single-threaded; same output
ld-creator --help
ld-creator --version
```

The full list, with defaults and accepted values, is in [Command-line options](../reference/cli-options.md).

## Checking a project

`--validate` loads the project and its input and runs every check:

- the project's structure, key names and types;
- the input recording: NTSC or PAL, composite, 4fsc, in an accepted encoding (on PAL, `CVBS_U10_4FSC` or `CVBS_S16_4FSC`), whole frames (see [Input files](../reference/input-files.md));
- on PAL, that the project does not name both `input.audio_pair` and `input.efm_path`: a PAL disc with EFM records no analogue audio subcarriers (IEC 60856 Amendment 2 §13.4), and `allow_out_of_tolerance` cannot waive this;
- each value's range and, where the standard (IEC 60857 for NTSC, IEC 60856 for PAL) sets one, its tolerance (unless listed in `allow_out_of_tolerance`), once the `.meta` has given the [video standard](../reference/project-file.md#video-standard);
- the frame ranges of the input and of each diagnostic tap;
- the radius at the end of the run, or of the programme when `disc_cutter.last_programme_frame` is set, against §4.12 (145 mm); with programme frames, the programme's start against §4.11 (55 mm) and the lead-out's length against §4.14 (2 mm);
- with `playback_mechanics.playback`, that every read lies within the run's frames, that the pit edges held for reads back fit in 4 GB, and that the frames of each tap on `playback_mechanics` or a later stage lie within the playback's fields (see [Playback events](../mastering-process/playback-mechanics.md#playback-events));
- with `input.audio_pair`, the channel pair's WAV against the video, and the run's pre-emphasised programme against the §8.1 limit of ±150 kHz deviation (IEC 60857 on NTSC, IEC 60856 on PAL);
- with `input.efm_path`, the EFM stream and its frame index, and the EFM filters' time constants;
- with analogue audio or EFM, that their levels leave the slice level on digital silence below 0.999 (the level calibration's limit; see [Signal combination](../mastering-process/signal-combination.md));
- for a resolved project, the input files' hashes.

Every problem is reported, each naming its key path, for example:

```text
Project validation error: video_pre_emphasis.t1_ns = 340 is outside the IEC 60857 §9.2.4 tolerance 312–328 (list video_pre_emphasis.t1_ns in allow_out_of_tolerance to allow it)
```

The same key on a PAL input is checked against IEC 60856 instead:

```text
Project validation error: video_pre_emphasis.t1_ns = 340 is outside the IEC 60856 §9.2.4 tolerance 392–408 (list video_pre_emphasis.t1_ns in allow_out_of_tolerance to allow it)
```

On success ld-creator logs the input, the disc's radius range and the output path, then `Project is valid`, and exits with status 0. With analogue audio it also logs the WAV and the programme's peak deviation (and CX, when on); with EFM, the `.efm` and its indexed frames; with either, the slice level's subcarrier amplitude and EFM gain (a PAL disc with EFM logs `Slice level: subcarrier amplitude 0.000000, EFM gain 1.835808`). Every message is explained in [Troubleshooting](../misc/troubleshooting.md).

## Running a project

Without `--validate`, ld-creator runs the project after the same checks. It writes the RF to `output.rf_path`, every declared diagnostic tap, and the [resolved project](../reference/project-file.md#the-resolved-project) beside the RF, then logs the number of samples written. With disc defects it also writes the [dropout truth](../reference/rf-output.md#dropout-truth); with a playback, the [playback truth](../reference/rf-output.md#the-playback-truth), and the [played audio](../reference/rf-output.md#the-played-audio) or [played EFM](../reference/rf-output.md#the-played-efm) when the run has them. A carrier-diagnostic run first warns that its RF is not a disc.

`--threads` sets how many threads the stages share; the RF is byte-identical for any value.

## Exit status

| Status | Meaning |
|--------|---------|
| `0` | `--help` or `--version` completed, `--validate` found no errors, or a run completed |
| non-zero | Invalid arguments, a log file could not be opened, a project or input error, or a read or write failure during the run |
