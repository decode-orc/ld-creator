# Project File

An ld-creator run is described by a YAML **project file**: the input, every stage parameter and the output. Nothing that affects the RF comes from the command line or the environment, so the project file and the media it names determine the RF.

!!! warning "Partly implemented"
    ld-creator reads and checks project files, checks them against their input (`--validate`), and runs them. A disc run (`output.mode: disc`, the default) models the ideal disc of the input's standard, NTSC or PAL. On both standards it records the two analogue audio channels when `input.audio_pair` is set. On both standards it records the EFM digital channel when `input.efm_path` is set. A PAL project cannot set both (IEC 60856 Amendment 2 §13.4).

```yaml
project:
  name: NtscCavInner
  version: "1.0"
  description: Ideal NTSC CAV disc at the inner programme radius

input:
  video_path: "{output}/ntsc_cav.cvbs"

disc_cutter:
  format: cav
  start_radius_mm: 55.0
  track_pitch_um: 1.6667

output:
  rf_path: "{output}/ntsc_cav_inner.ddd.flac"
```

## Conventions

These follow videosynth's project file.

- **Strict keys.** A key that is not listed here is an error, at every level, as is a key given twice.
- **Ideal defaults.** An omitted block or key takes the default in its table: the stage's ideal setting.
- **Required blocks.** `input`, `disc_cutter` and `output`. IEC 60857 and IEC 60856 give ranges, not nominal values, for the disc's format, radius and track pitch, so these have no default.
- **Types.** Numbers are plain YAML numbers: a quoted `"320"` is a string and is rejected. Booleans are `true` or `false`. Integers have no fractional part.
- **Units in key names.** `_hz`, `_khz`, `_ns`, `_us`, `_mm`, `_um`, `_m_s`, `_rad`, `_db`. Frequencies are in Hz unless the key says kHz.
- **Quoted versions.** Quote `project.version`, so that `1.10` is not read as a number.
- **Range and tolerance.** Each numeric key has a **range**, the values the model can compute; outside it is always an error. Where the standard sets one, it also has an **IEC tolerance**; outside it is an error unless the key path is listed in [`allow_out_of_tolerance`](#allow_out_of_tolerance).
- **Sources.** The *Source* column names where each default comes from, with the labels of [Where the numbers come from](../mastering-process/mastering-flow.md#where-the-numbers-come-from). Every range is a **Model choice**, wide enough for experiments and narrow enough that the model stays valid, unless its Source cell names a document. Every IEC tolerance names its clause. IEC references are to IEC 60857 unless stated otherwise; on a PAL run the same clause of IEC 60856 applies, except where a PAL value or clause is given.

### Video standard

The video standard is not a key: it is the preset of the input's `.meta`, `NTSC` (IEC 60857) or `PAL` (IEC 60856). A project that sets `video_standard` is an error. ld-creator reads the `.meta` before it checks the stage values, fills each key the project omits with the standard's ideal value, and checks every value against that standard's tolerances, citing it in each message. The resolved project records the standard as [`resolved.video_standard`](#the-resolved-project).

The keys whose default or tolerance depends on the standard are listed below; each table on this page gives both values. Every other key has the same default, range and tolerance on both standards, under the corresponding IEC 60856 clause.

| Key | NTSC (IEC 60857) | PAL (IEC 60856) |
|-----|------------------|-----------------|
| [`group_delay_predistorter.delay_ns`](#group_delay_predistorter) | Figure 8 table to 4.2 MHz (§9.1.7) | Figure 11 table to 4.8 MHz (§9.1.6) |
| [`video_pre_emphasis.t1_ns`, `t2_ns`](#video_pre_emphasis) | 320, 120 (§9.2.4, Figure 9) | 400, 100 (§9.2.4, Figure 12) |
| [`fm_phase_modulator.blanking_hz`](#fm_phase_modulator) | 8 100 000 (§9.2.2) | 7 100 000 (§9.2.2) |
| [`fm_phase_modulator.deviation_hz`](#fm_phase_modulator) | 1 700 000, sync tip to white (§9.2.3) | 800 000, blanking to white (§9.2.3) |
| [`disc_cutter.linear_velocity_m_s`](#disc_cutter) | tolerance 10.1–11.4 (§4.7.2) | tolerance 8.4–9.5 (§4.7.2) |
| [`disc_cutter.aperture_corrector_delay_ns`](#disc_cutter) | 33 | 37.65 |
| [`disc_replicator.noise_cnr_db`](#disc_replicator) | §12.2.2 prediction with NTSC's carrier, deviation, de-emphasis and 4.2 MHz band | the same limit with PAL's, and a 5.5 MHz band |
| [`disc_replicator.pit_width_um`](#disc_replicator), [`optical_readout.hfmi`](#optical_readout) | Amendment 2 Figure 18 | Amendment 2 Figure 19: the same limits |
| [`playback_mechanics`](#playback_mechanics) time-base error limits | §4.19.1: CAV 10 µs p-p at 55 mm, 4 µs at 145 mm; CLV 10 µs | §4.19.1: CAV 12 µs p-p at 55 mm, 4.6 µs at 145 mm; CLV 12 µs |
| [`playback_mechanics.time_base.sinusoid.hz`](#playback_mechanics) | 30 | 25 |
| [`audio_subcarrier_modulator.polarity`](#audio_subcarrier_modulator) | `negative` is out of tolerance on a disc with EFM (Amendment 2 §13.5) | `negative` is within tolerance (§8.2) |
| [`recording_signal_combiner.analogue_level_db`](#recording_signal_combiner) | −30 with `input.efm_path` (Amendment 2 §13.4), −26 without (§7.2.2) | −26 (§7.2.2); never with EFM |
| [`input.audio_pair`](#input) with [`input.efm_path`](#input) | both allowed; the subcarriers at −30 dB (Amendment 2 §13.4) | not both: an error that `allow_out_of_tolerance` cannot waive (Amendment 2 §13.4) |
| [`efm_signal_shaper`](#efm_signal_shaper) clauses | Amendment 2 Figures 23 and 24 | the same values, Amendment 2 Figures 24 and 25 |
| [`recording_signal_combiner.efm_level_db`](#recording_signal_combiner) clauses | −27 ± 1 dB, Amendment 2 §13.1.5, Figure 25 | the same values, Amendment 2 §13.1.5, Figure 26 |

!!! note "PAL: analogue audio or EFM"
    On a PAL disc with EFM "the analogue audio subcarriers shall not be recorded" (IEC 60856 Amendment 2 §13.4), so a PAL project names `input.audio_pair` or `input.efm_path`, not both. A PAL project that names both is refused with `Project validation error: input.audio_pair and input.efm_path are both set, but on a PAL disc with EFM the analogue audio subcarriers shall not be recorded (IEC 60856 Amendment 2 §13.4); remove one of them. allow_out_of_tolerance cannot waive this rule`. It is a rule, not a tolerance, so `allow_out_of_tolerance` cannot waive it. The EFM keys below (`efm_signal_shaper.*` and `recording_signal_combiner.efm_level_db`) have the same defaults and tolerances on both standards.

### Paths

A path may start with a root:

| Root | Stands for |
|------|------------|
| `{project}` | The directory of the project file |
| `{output}` | `--output-root`, or the project file's directory when it is not given |

A path without a root is relative to the project file's directory; an absolute path is used as is. A relative `--output-root` is itself relative to the project file's directory, as in videosynth. Any other `{name}` root is an error.

## Blocks

| Block | Required | Stage | Contents |
|-------|----------|-------|----------|
| [`project`](#project) | No | — | Identity |
| [`input`](#input) | Yes | S1 | The videosynth recording |
| [`group_delay_predistorter`](#group_delay_predistorter) | No | S3 | IEC 60857 §9.1.7 (IEC 60856 §9.1.6) group-delay pre-distortion |
| [`video_pre_emphasis`](#video_pre_emphasis) | No | S4 | IEC 60857 §9.2.4 (IEC 60856 §9.2.4) pre-emphasis |
| [`fm_phase_modulator`](#fm_phase_modulator) | No | S5 | IEC 60857 §9.2 (IEC 60856 §9.2) video carrier |
| [`audio_compressor`](#audio_compressor) | No; only with `input.audio_pair` | A2 | IEC 60857 §8.4 (IEC 60856 §8.4) CX compression |
| [`audio_pre_emphasis`](#audio_pre_emphasis) | No; only with `input.audio_pair` | A3 | IEC 60857 §8.3 (IEC 60856 §8.3) audio pre-emphasis |
| [`audio_subcarrier_modulator`](#audio_subcarrier_modulator) | No; only with `input.audio_pair` | A4 | IEC 60857 §8 (IEC 60856 §8) audio subcarriers |
| [`efm_signal_shaper`](#efm_signal_shaper) | No; only with `input.efm_path` | E2 | IEC 60857 Amendment 2 §13.1 (IEC 60856 Amendment 2 §13.1) EFM filters |
| [`recording_signal_combiner`](#recording_signal_combiner) | No | S6 | Audio and EFM levels |
| [`disc_cutter`](#disc_cutter) | Yes | S8 | Disc format and geometry; cutting exposure |
| [`disc_replicator`](#disc_replicator) | No | S9 | Pressed pit geometry; the disc's surface noise; disc defects (dropouts) |
| [`playback_mechanics`](#playback_mechanics) | No | S10 | Eccentricity, time-base error, focus, tilt and tracking offset |
| [`optical_readout`](#optical_readout) | No | S11 | IEC 60857 §11 (IEC 60856 §11) readout optics; crosstalk |
| [`player_front_end`](#player_front_end) | No | S12 | Player RF path: profile, diagnostic equaliser, detector noise |
| [`rf_capture`](#rf_capture) | No | S13 | Capture device |
| [`output`](#output) | Yes | S14 | RF file and mode |
| [`diagnostics`](#diagnostics) | No | — | Diagnostic taps |
| [`allow_out_of_tolerance`](#allow_out_of_tolerance) | No | — | Key paths allowed outside their IEC tolerance |
| [`resolved`](#the-resolved-project) | No | — | Written by ld-creator into a resolved project |

The video rate converter (S2) and recording limiter (S7) have no settings and no block. The audio input (A1) and EFM input (E1) are set in `input`.

Leaving out `disc_replicator` and `playback_mechanics`, the `disc_cutter` exposure keys and the `optical_readout` and `player_front_end` impairment keys gives the ideal disc: perfect pit edges, pits read as stripes across the track, no noise and no crosstalk, read by a noiseless IEC reference player locked to the disc that tracks and focuses perfectly. Each impairment is off until its keys are set.

## `project`

| Key | Type | Default | Description |
|-----|------|---------|-------------|
| `name` | string | empty | A project name |
| `version` | string | empty | The project's own version; quote it |
| `description` | string | empty | Free text |

None of these affects the output.

## `input`

| Key | Type | Required | Default | Range | Source |
|-----|------|----------|---------|-------|--------|
| `video_path` | string | Yes | — | A `.cvbs` file. Its `.meta` is the same path with `.cvbs` replaced by `.meta` | CVBS specification (file naming) |
| `first_frame` | integer | No | 0 | ≥ 0, and less than the file's frame count | Model choice: the start of the file |
| `frame_count` | integer | No | every frame from `first_frame` | ≥ 1, and within the file | Model choice: the rest of the file |
| `audio_pair` | integer | No | absent: no analogue audio | 0–7, a channel pair with a `.meta` row and a WAV | Range: CVBS specification, audio data (pairs 0–7). Default: Model choice, nothing is recorded unless named |
| `efm_path` | string | No | absent: no EFM | A `.efm` file, with its `.efm.meta` beside it. Both standards; on PAL not with `audio_pair` (IEC 60856 Amendment 2 §13.4) | CVBS specification, EFM extension. Default: Model choice, as `audio_pair` |

The recording must be NTSC or PAL composite video at 4fsc; see [Input files](input-files.md). `first_frame` and `frame_count` count the standard's frames.

`audio_pair` names the channel pair recorded on the two analogue subcarriers: the WAV `<base>_audio_<audio_pair>.wav` beside the `.cvbs`, whose first channel (left) is channel I and second (right) channel II (IEC 60857 §8; IEC 60856 §8). `efm_path` names the EFM t-value stream, digital audio or data. Nothing is recorded because it happens to be beside the `.cvbs`: without these keys the run is video only, and its RF and resolved project depend on the video alone.

## `group_delay_predistorter`

| Key | Type | Default | Range | IEC tolerance | Source |
|-----|------|---------|-------|---------------|--------|
| `enabled` | bool | `true` | — | `false` is outside tolerance: IEC 60857 §9.1.7 and IEC 60856 §9.1.6 say the pre-distortion "shall" be applied | NTSC §9.1.7; PAL IEC 60856 §9.1.6 |
| `delay_ns` | list of `[f_mhz, ns]` | NTSC: `[[0.5, 0], [2.0, -15], [3.0, -45], [3.58, -80], [4.0, -135], [4.2, -200]]`. PAL: `[[0.5, 0], [2.0, -10], [3.0, -35], [4.0, -85], [4.43, -135], [4.8, -200]]` | at least two points, the first `[0.5, 0]`, frequencies ascending within 0.5–4.2 MHz (NTSC) or 0.5–4.8 MHz (PAL) | NTSC: IEC 60857 §9.1.7, Figure 8: the six table frequencies, with delays within ±15 ns at 2, 3 and 3.58 MHz, ±30 ns at 4 MHz and ±50 ns at 4.2 MHz. PAL: IEC 60856 §9.1.6, Figure 11: the six table frequencies, with delays within ±15 ns at 2 and 3 MHz, ±20 ns at 4 and 4.43 MHz and ±50 ns at 4.8 MHz | NTSC §9.1.7, Figure 8 (Amendment 2); PAL IEC 60856 §9.1.6, Figure 11. The range is the figure's span |

Delays are relative to 0.5 MHz (Figure 8; IEC 60856 Figure 11). Between the table points the delay follows a smooth curve through them, which stays within the figure's band; below 0.5 MHz it is 0, and above the last point it holds the last delay (**Model choice**: the figure gives only the table; see [group-delay pre-distortion](../mastering-process/group-delay-predistortion.md)). The filter is designed from this table each time the stage is built.

## `video_pre_emphasis`

| Key | Type | Default | Range | IEC tolerance | Source |
|-----|------|---------|-------|---------------|--------|
| `t1_ns` | float | NTSC 320; PAL 400 | 50–1000, and greater than `t2_ns` (a zero below the pole, so the network boosts) | NTSC 312–328 (IEC 60857 §9.2.4); PAL 392–408 (IEC 60856 §9.2.4) | §9.2.4; Figure 9 (NTSC), IEC 60856 Figure 12 (PAL) |
| `t2_ns` | float | NTSC 120; PAL 100 | 20–500 | NTSC 118–122 (IEC 60857 §9.2.4); PAL 98–102 (IEC 60856 §9.2.4) | §9.2.4; Figure 9 (NTSC), IEC 60856 Figure 12 (PAL) |

## `fm_phase_modulator`

| Key | Type | Default | Range | IEC tolerance | Source |
|-----|------|---------|-------|---------------|--------|
| `blanking_hz` | float | NTSC 8 100 000; PAL 7 100 000 | 6 000 000–10 000 000 | NTSC 8 050 000–8 150 000 (IEC 60857 §9.2.2); PAL 7 050 000–7 150 000 (IEC 60856 §9.2.2) | §9.2.2 |
| `deviation_hz` | float | NTSC 1 700 000; PAL 800 000 | 500 000–3 000 000 | NTSC 1 665 000–1 735 000 (IEC 60857 §9.2.3); PAL 780 000–820 000 (IEC 60856 §9.2.3) | §9.2.3 |
| `initial_phase_rad` | float | 0.0 | −π to π | — | Model choice: any phase is valid; 0 reproduces the committed results |

`deviation_hz` is the carrier's swing over the span §9.2.3 of the run's standard gives: on NTSC from sync tip (−40 IRE) to white (+100 IRE), on PAL from blanking (0 mV) to white (700 mV).

## `audio_compressor`

Only with `input.audio_pair`; without it, the block is an error.

| Key | Type | Default | Range | IEC tolerance | Source |
|-----|------|---------|-------|---------------|--------|
| `enabled` | bool | `false` | — | Optional (IEC 60857 §8.4; IEC 60856 §8.4 on PAL) | §8.4: compression is the programme maker's option, so off is the default (Model choice) |
| `mode` | string | `stereo` | `stereo`, `bilingual` | — | Appendix B, Figures B2 and B3; `stereo` as the default is a Model choice |

With `enabled: true` the two channels are compressed by the CX system of IEC 60857 Appendix B before pre-emphasis, as a programme maker's CX encoder would (see [Signal combination](../mastering-process/cx-compression.md)). `stereo` is Figure B2, one control path for both channels; `bilingual` is Figure B3, one per channel. The Appendix B time constants and levels are fixed, and are the same on PAL (IEC 60856 §8.4, Appendix B).

The compressor starts at rest at the start of the WAV and runs over everything before the run, so the recorded programme does not depend on the run's first frame (**Model choice**). The IEC 60857 §8.1 scan (below) judges the compressed programme: CX raises quiet passages by up to 21.94 dB (**Derived** from Appendix B: a gain of 1/0.08 below the knee; see [CX compression](../mastering-process/cx-compression.md)), and a sudden loud start overshoots before the compressor reacts, so a programme within ±150 kHz uncompressed can exceed it compressed.

The disc's programme status code, written by videosynth (`code_type: programme_status`), should say CX on ("8DC…") when `enabled` is true and off ("8BA…") otherwise, on both standards (IEC 60857 Appendix C; IEC 60856 Amendment 2 C.1). ld-creator does not check it.

## `audio_pre_emphasis`

Only with `input.audio_pair`; without it, the block is an error.

| Key | Type | Default | Range | IEC tolerance | Source |
|-----|------|---------|-------|---------------|--------|
| `t1_us` | float | 75 | 1–1000 | 73.5–76.5 (NTSC: IEC 60857 §8.3 Figure 5, with the tolerance of IEC 60856 Figure 5; PAL: IEC 60856 §8.3 Figure 5) | NTSC: Isailović, *Videodisc and Optical Memory Systems* (1985) §1.9.1. PAL: IEC 60856 §8.3 Figure 5, \( t_1 = 75 \pm 1.5\ \mu\text{s} \) |

The NTSC Figure 5, as transcribed, gives the \( 1 + j\omega t_1 \) curve without the value of \( t_1 \); 75 µs is from Isailović (1985) §1.9.1, and the tolerance is the PAL figure's, ±1.5 µs (IEC 60856 Figure 5; applying it to NTSC is a **Model choice**). On PAL both the value and the tolerance are IEC 60856's, and a value outside it is reported as, for example, `audio_pre_emphasis.t1_us = 77 is outside the IEC 60856 §8.3 Figure 5 tolerance 73.5–76.5`.

## `audio_subcarrier_modulator`

Only with `input.audio_pair`; without it, the block is an error.

| Key | Type | Default | Range | IEC tolerance | Source |
|-----|------|---------|-------|---------------|--------|
| `deviation_khz_at_full_scale` | float | 100 | 1–150 (the upper end is the §8.1 peak limit) | The pre-emphasised programme must peak below ±150 kHz (IEC 60857 §8.1; IEC 60856 §8.1 on PAL), checked on the WAV | §8.1: ±100 kHz for 100 % modulation; that full scale is 100 % is a Model choice |
| `polarity` | string | `positive` | `positive`, `negative` | NTSC: `negative` is outside IEC 60857 Amendment 2 §13.5 on a disc with EFM. PAL: either is within tolerance (IEC 60856 §8.2) | Amendment 2 §13.5 with EFM; §8.2 allows either without it (and on PAL), so `positive` there is a Model choice |

`deviation_khz_at_full_scale` is the deviation of a low-frequency full-scale sample: the 100 % modulation of §8.1 (IEC 60857; IEC 60856 on PAL), ±100 kHz. `positive` means a higher sample gives a higher subcarrier frequency. §8.2 of both standards requires both subcarriers to have the same polarity, which this key sets.

IEC 60857 §8.1 (IEC 60856 §8.1 on PAL) also requires every instantaneous peak to stay below ±150 kHz. That depends on the programme, so `--validate` and every run scan the run's pre-emphasised WAV (compressed first when `audio_compressor.enabled` is true) on a grid of 16 points per sample and report its peak (**Model choice**: the peak between grid points is at most 0.48 % higher). A programme that reaches ±150 kHz is an error naming the channel and the first frame that reaches it, unless `audio_subcarrier_modulator.deviation_khz_at_full_scale` is in `allow_out_of_tolerance`; the audio is then recorded as given. The run also checks every modelling-rate sample, and stops if one reaches the limit that the scan's grid missed. Nothing is clipped.

## `efm_signal_shaper`

Only with `input.efm_path`; without it, the block is an error.

| Key | Type | Default | Range | IEC tolerance | Source |
|-----|------|---------|-------|---------------|--------|
| `high_pass_t1_us` | float | 75 | 1–1000 | 70–80 (IEC 60857 Amendment 2 Figure 24; IEC 60856 Amendment 2 Figure 25 on PAL) | Amendment 2 Figure 24 (PAL: Figure 25) |
| `pre_emphasis_t2_us` | float | 5 | 0.1–100, and `pre_emphasis_t2_us` × 1000 greater than `pre_emphasis_t3_ns` (Figure 24 boosts between \( 1/t_2 \) and \( 1/t_3 \)) | 4.9–5.1 (Figure 24; PAL: Figure 25) | Amendment 2 Figure 24 (PAL: Figure 25) |
| `pre_emphasis_t3_ns` | float | 318 | 10–5000 | 312–324 (Figure 24; PAL: Figure 25) | Amendment 2 Figure 24 (PAL: Figure 25) |
| `low_pass_cutoff_mhz` | float | 1.75 | 1.0–3.0 | 1.7497–1.7578 (**Derived** from IEC 60857 Amendment 2 §13.1.2, the same in IEC 60856 Amendment 2 §13.1.2: 1.75 MHz at −3 ± 0.5 dB and 2 MHz at −26 ± 2 dB) | Amendment 2 §13.1.2 |

The keys, defaults and tolerances are the same on both standards: IEC 60856 Amendment 2 Figure 24 has the components of IEC 60857 Amendment 2 Figure 23, and its Figure 25 equals IEC 60857 Amendment 2 Figure 24; on PAL the messages cite IEC 60856 Amendment 2 Figure 25 and §13.1.2. The low-pass is the Figure 23 network (see [EFM signal shaping](../mastering-process/efm-signal-shaping.md)), whose component tolerances the standard does not give. `low_pass_cutoff_mhz` scales the whole network in frequency, moving the point the nominal network puts at −3 dB (1.75 MHz) to its value; the tolerance is the range of scalings that still meets every §13.1.2 point: the 2 MHz point sets its lower end and the 1.75 MHz point its upper end, rounded inwards to 0.1 kHz. The EFM's recorded level is solved from a reference stream through the nominal filters, so a filter key away from its default also changes the recorded EFM level slightly. A time constant that falls within 0.1 % of another pole of the EFM filters is refused, since the filters' realisation would lose accuracy there (**Model choice**).

## `recording_signal_combiner`

| Key | Type | Default | Range | IEC tolerance | Source |
|-----|------|---------|-------|---------------|--------|
| `analogue_level_db` | float | NTSC: −30 with `input.efm_path`, −26 without. PAL: −26 (never with EFM) | −60 to −10 | ±1 dB about the default (IEC 60857 Amendment 2 §13.4 with EFM, §7.2.2 without; IEC 60856 §7.2.2 on PAL) | Amendment 2 §13.4 with EFM; §7.2.2 without |
| `efm_level_db` | float | −27 | −60 to −10 | −28 to −26 (IEC 60857 Amendment 2 §13.1.5; IEC 60856 Amendment 2 §13.1.5 on PAL) | Amendment 2 §13.1.5, Figure 25 (PAL: Figure 26) |

The levels are each subcarrier's and the EFM signal's level against the main carrier in the recorded spectrum: the spectrum of the cut pit pattern, with the subcarrier line read with silent audio. `analogue_level_db` needs `input.audio_pair`, and `efm_level_db` needs `input.efm_path`. On NTSC a disc with EFM records the analogue subcarriers at −30 dB for the whole run, including frames without EFM. On PAL a disc with EFM records no subcarriers (IEC 60856 Amendment 2 §13.4), so `analogue_level_db` never applies with EFM; without EFM the subcarriers are recorded at −26 dB, and a level outside the tolerance is reported as, for example, `recording_signal_combiner.analogue_level_db = -27.5 is outside the IEC 60856 §7.2.2 tolerance -27–-25`.

The subcarrier amplitude that gives `analogue_level_db`, and with EFM the EFM gain that gives `efm_level_db`, are solved exactly (see [Signal combination](../mastering-process/signal-combination.md#the-slice-level)). The amplitudes are solved where the slice level stays below 0.999 on the reference digital silence (**Model choice**: the level equations hold while no pit or land vanishes). Without EFM every analogue level in the key's range can be recorded: that limit allows up to −9.25 dB (**Derived**). With EFM, a pair of levels that would need more than 0.999 is refused (on NTSC −26 dB EFM and −29 dB analogue, the tolerances' upper ends, need 0.86; on PAL, with the EFM alone, the limit allows at most −19.44 dB; **Derived**). Each standard is calibrated on its own reference stream (see [Signal combination](../mastering-process/signal-combination.md#the-level-with-efm-pal)). The limit does not apply to the programme during a run: programme EFM at the default levels reaches 0.988 on the round-trip test programme, and where a slice level reaches the carrier's peak the pit or land there vanishes, as a real recorder would cut it ([recording limiter](../mastering-process/recording-limiter.md#past-the-carriers-peak)). The run's summary counts the vanished pits and lands.

## `disc_cutter`

| Key | Type | Required | Range | IEC tolerance | Source |
|-----|------|----------|-------|---------------|--------|
| `format` | string | Yes | `cav`, `clv` | — | §4.7.1 (CAV), §4.7.2 (CLV) |
| `start_radius_mm` | float | Yes | 41.5–150 | the programme must end at a radius of 145 mm or less (IEC 60857 §4.12; IEC 60856 §4.12) | Range: §4.5.2 (outer radius of the clamping area, 41.5 mm) to §4.2 (outer radius of the disc, 150 mm) |
| `track_pitch_um` | float | Yes | 0.5–5.0 | 1.4–2.0 (IEC 60857 §4.15; IEC 60856 §4.15) | §4.15 |
| `linear_velocity_m_s` | float | CLV only | 5–20 | NTSC 10.1–11.4 (IEC 60857 §4.7.2); PAL 8.4–9.5 (IEC 60856 §4.7.2) | §4.7.2 |

`start_radius_mm` is the radius at 0H of the first input frame. The radius at the end of the run is checked against the input's frame count:

| Format | Radius after N frames |
|--------|-----------------------|
| `cav` | \( r_0 + N p \) (one revolution per frame, §4.7.1: 30000/1001 rev/s on NTSC, 25 rev/s on PAL) |
| `clv` | \( \sqrt{r_0^2 + p v t / \pi} \), with \( t = N / f_\text{frame} \), \( f_\text{frame} \) = 30000/1001 Hz (NTSC, SMPTE 170M-2004) or 25 Hz (PAL) (**Derived**: the area \( p v t \) swept at constant speed \( v \), §4.7.2) |

`linear_velocity_m_s` is required for `clv` and is an error for `cav`.

The programme area:

| Key | Type | Default | Range | IEC tolerance | Source |
|-----|------|---------|-------|---------------|--------|
| `first_programme_frame` | integer | 0 | a frame of the run, counted from `input.first_frame`, at or before `last_programme_frame` | the programme starts at a radius of 55 mm or more (§4.11) | §4.10–4.11 |
| `last_programme_frame` | integer | the run's last frame | a frame of the run | the lead-out after it is 2 mm wide or more (§4.14) | §4.14 |

A run can hold the end of a lead-in before its programme and the start of a lead-out after it, so that a player can read across them. The frames before `first_programme_frame` are lead-in and those after `last_programme_frame` lead-out; the input carries each area's codes. With the keys the §4.12 limit applies to the end of the programme, not of the run. Without them every frame is programme. A run with only a few frames of lead-out is out of tolerance under §4.14 and needs `disc_cutter.last_programme_frame` in `allow_out_of_tolerance`.

The cutting exposure:

| Key | Type | Default | Range | Description |
|-----|------|---------|-------|-------------|
| `exposure_model` | string | `perfect_step` | `perfect_step`, `gaussian_spot` | `perfect_step` cuts each edge where the laser switches (the ideal, a Model choice). `gaussian_spot` cuts the pit where the exposure of a Gaussian cutting spot exceeds the resist threshold (form from Isailović 1985 App. 2.2; one threshold on the track centre is a Model choice) |
| `cutting_spot_fwhm_um` | float | 0.6 | 0.1–2.0 | The spot's full width at half maximum. The default is the effective cutting spot of BBC RD 1986/01 §3.6, "about 0.6 µm"; reading it as the FWHM is a Model choice |
| `exposure_threshold` | float | 0.5 | 0.05–0.95 | The resist threshold as a fraction of a long pit's exposure. The default is the half-peak rule of US 4,456,914 |
| `aperture_corrector` | string | `none` | `none`, `cosine` | `cosine` passes the laser drive through the recorder's aperture corrector of US 4,616,356, a cosine equaliser that inverts the cutting spot's response ([disc cutting](../mastering-process/disc-cutting.md#aperture-corrector)). `none`, the ideal, is a Model choice. Needs `gaussian_spot`, no audio or EFM, and a threshold between the corrector's strength \( k \) and \( 1 - k \), with \( k < 1/2 \) (**Derived**: a long run of the drive is exposed to \( k \) or \( 1 - k \)) |
| `aperture_corrector_delay_ns` | float | NTSC 33; PAL 37.65 | 10–100 (a crossover \( 1/(4\tau) \) of 2.5–25 MHz) | The corrector's delay \( \tau \); its crossover is \( 1/(4\tau) \). The NTSC default is US 4,616,356's "approximately 33 ns", given for an NTSC carrier. No PAL value is published: the PAL default scales it to the carrier, \( 33 \cdot 8.1/7.1 = 33 \cdot 81/71 \) ns, so that the corrector has the same phase at blanking (**Model choice**) |

The two spot keys and the corrector keys are used only with `gaussian_spot`. The corrector's bound \( k < \theta < 1 - k \) is checked at the run's slowest track speed, and PAL's speeds are lower: with the default 0.6 µm spot and PAL delay, \( k \) = 0.4819 at CAV 55 mm (8.639 m/s), so only thresholds of 0.482–0.518 pass, and a CLV disc at 8.4 m/s (\( k \) = 0.5098) is refused (**Derived**; NTSC: 0.4365 at CAV 55 mm). The standard gives no tolerance for them. With `gaussian_spot`, a pit or land too short for the spot to develop is not cut, and both its edges vanish. A setting that would lose one edge of a pit without the other stops the run with an error.

## `disc_replicator`

The pressed pit's cross-section, the disc's surface noise and its defects. Without `pit_width_um` there is no pit geometry: the pressed disc is an exact copy and the readout treats each pit as a stripe across the track. The noise keys work with or without it.

| Key | Type | Required | Default | Range | IEC tolerance | Source |
|-----|------|----------|---------|-------|---------------|--------|
| `pit_width_um` | float | Yes, to set any geometry | — | 0.2–1.5 | the HFMI predicted from the geometry must lie inside the IEC 60857 Amendment 2 Figure 18 band (PAL: IEC 60856 Amendment 2 Figure 19, the same limits) at `disc_cutter.track_pitch_um` | No default: the sources disagree (below) |
| `pit_depth_nm` | float | No | \( \lambda/(4n) \) = 103.74 (the readout optimum) | 20–300 | — | **Derived**: Isailović 1985 §2.3.1.3, with λ = 632.8 nm (§11.1.1) and n = 1.525 (§5.1) |
| `depth_transfer` | float | No | 1.0 | 0.5–1.0 | — | No source yet: the ideal, an exact copy |
| `wall_angle_deg` | float | No | 0 (vertical) | 0–70 | — | No source yet: the ideal |
| `noise_cnr_db` | float | No | — (no noise) | 20–100 | the video signal-to-noise ratio it predicts must be at least 30 dB at the run's slower end (IEC 60857 §12.2.2; IEC 60856 §12.2.2 on PAL) | Model choice: the ideal, noiseless disc |
| `seed` | integer | No | 0 | 0 or more | — | Model choice: any seed is valid; 0 reproduces the committed results |

`pit_width_um` is the width at half depth. It has no default, because the sources disagree: 0.8 µm (*Philips Technical Review* 33), 0.6 µm (*Philips Technical Review* 39; US 4,500,392) and 0.4 µm (*Philips Technical Review* 40 and 42); see [replication](../mastering-process/replication.md). `pit_depth_nm` is the master's (stamper's) depth, and `depth_transfer` is the fraction of it that the pressed disc keeps. The walls' horizontal run, depth × tan(angle), must be less than the width.

With pit geometry, `optical_readout.hfmi` must not be set. The pit contrast follows from the depth, and the HFMI from the whole cross-section through the readout model in use (`optical_readout.model`, `phase_pit` by default with pit geometry). The resolved project writes the predicted HFMI as a comment. The phase-pit model predicts 0.27–0.30 for 0.4–0.8 µm pits at the optimum depth, inside the Figure 18 band (and PAL's Figure 19, which has the same limits) (**Derived**, see [replication](../mastering-process/replication.md)).

`noise_cnr_db` sets the disc's surface noise as a carrier-to-noise ratio in 30 kHz. It is measured on a fixed reference, the ideal disc's carrier at 802 pits/mm (Amendment 2 Figure 18) read at 10.1 m/s (§4.7.2), 8.1 MHz (**Model choice** of reference; the 30 kHz bandwidth is that of Amendment 2 Figure 25), so the same value describes the same disc at any radius: the noise is fixed to the disc, and the carrier-to-noise ratio of a run's own carrier follows from its radius, speed and pits. Typical discs are 58–63 dB (Badger & Allen, AES preprint 1935, 1982). `seed` chooses the noise; the same seed gives the same disc. A key of 60 dB predicts a video signal-to-noise ratio of 35.2 dB at 55 mm (CAV) and 44.1 dB at 145 mm; the §12.2.2 limit of 30 dB is reached at 54.8 dB at 55 mm, 45.9 dB at 145 mm and 55.3 dB on a 10.1 m/s CLV disc (all **Derived** from the noise model; see [replication](../mastering-process/replication.md#surface-noise)).

The reference is the same on both standards, so a key describes the same disc surface on either. On a PAL run the prediction uses PAL's 7.1 MHz carrier, 800 kHz (700 mV) signal, Figure 12 de-emphasis, a 5.5 MHz video band (System I; **Model choice** of band) and PAL's slower speeds, so it is lower at the same key: 60 dB predicts 27.4 dB at 55 mm (CAV), below the limit, and 39.7 dB at 145 mm. The limit is reached at 62.6 dB at 55 mm, 50.3 dB at 145 mm, 63.5 dB on an 8.4 m/s CLV disc and 60.0 dB on a 9.5 m/s CLV disc (all **Derived**, as above). No PAL disc's noise level is sourced.

!!! warning
    With `optical_readout.model: linear`, pits narrower than about 0.69 µm predict an HFMI below the Figure 18 band at a 1.6667 µm track pitch (0.105 at 0.4 µm, 0.151 at 0.6 µm; **Derived**). To run them with that model, list `disc_replicator.pit_width_um` in `allow_out_of_tolerance`. The default phase-pit model has no such limit.

### `disc_replicator.defects`

```yaml
disc_replicator:
  defects:
    seed: 3
    spots: {density_per_cm2: 10}
    scratches: {count_per_side: 2}
    defocused: {density_per_cm2: 1}
allow_out_of_tolerance:
  - disc_replicator.defects.defocused.diameter_um
```

Physical dropouts: defects of the pressed disc that the player reads as a loss of signal. The block is absent by default, and then nothing changes. When it is present, each class has the defaults below; spots are on at the median density of the surveyed discs, and scratches and defocused defects are off until their count or density is set. The keys and their defaults are the same on both standards: defects are physical, in µm and per cm². See [replication](../mastering-process/replication.md#disc-defects) for the model.

The defects belong to the disc, not to the run. They are drawn in fixed cells of the disc from `seed`, so two runs of the same disc share their defects where they overlap, a CAV still frame shows the same defects on every revolution, and the result does not depend on block size, thread count or host.

| Key | Type | Default | Range | IEC tolerance | Source |
|-----|------|---------|-------|---------------|--------|
| `seed` | integer | 0 | 0 or more | — | Model choice |
| `spots.density_per_cm2` | float | 10 | 0–10 000 | — | Median of 97 NTSC captures (quartiles 2 and 28) |
| `spots.size_law` | string | `exponential` | `exponential` (a·e^(−bx)), `inverse_square` (a/x²), `exp_sqrt` (a·e^(−b√x)) | — | Isailović 1985 §6.6; best fit on most discs |
| `spots.size_b_per_um` | float | 0.25 | 0.001–100 | — | Fitted to the captures |
| `spots.size_min_um`, `spots.size_max_um` | float | 1, 50 | 0.5–1 000, min below max | `size_max_um`: the bound below | One pit length; above the captures' 99th percentile (26 µm) |
| `spots.aspect_ratio` | [low, high] | [0.3, 1.0] | 0.05–1 | — | 70 % of the captures' spots on one track |
| `spots.depth` | [low, high] | [0.75, 1.0] | 0–1 | — | Measured 0.73–1.0, censored below about 0.75 |
| `spots.modulation_share` | float | 0 | 0–1 | — | Model choice, decided with the user: not measurable on captures |
| `scratches.count_per_side` | float | 0 | 0–10 000 | — | None seen on the captures |
| `scratches.length_mm` | [low, high] | [0.5, 5.0] | 0.01–20 | — | Model choice |
| `scratches.width_um` | [low, high] | [2, 20] | 0.1–1 000 | the bound below | Model choice |
| `scratches.angle_deg` | [low, high] | [10, 60] | 5–90 | the bound below | Model choice |
| `scratches.depth` | [low, high] | [0.75, 1.0] | 0–1 | — | As spots |
| `scratches.modulation_share` | float | 0 | 0–1 | — | As spots |
| `defocused.density_per_cm2` | float | 0 | 0–10 000 | — | None on most captures, up to 1 200 on damaged discs |
| `defocused.diameter_um` | [low, high] | [130, 680] | 10–5 000 | the bound below | 10th–90th percentile of the captures |
| `defocused.distance_mm` | [low, high] | [0.2, 1.2] | 0–1.225 | — | From the captures' edges |
| `defocused.depth` | [low, high] | [0.75, 1.0] | 0–1 | — | As spots |

A range is a `[low, high]` pair, and each value is drawn uniformly from it. A spot's length comes from the size law, cut to `size_min_um`–`size_max_um`; its width across the track is the length times a ratio from `aspect_ratio`. `scratches.count_per_side` is the mean number of scratches on a disc side, spread over the 55–145 mm programme area. A defocused defect lies in the substrate, `distance_mm` from the information layer, and is read through the beam's footprint there, a disc of radius 0.2718 × the distance (**Derived** from the IEC §11 optics), so its edges are slow.

Each defect has a depth δ: the readout keeps 1 − δ of the signal across it (a *reflectivity loss*). With probability `modulation_share` a spot or scratch is instead a *modulation loss*: its pits were never pressed, so the carrier is lost whatever δ. Defocused defects are reflectivity losses only.

**The 100 µs bound** (IEC 60857 §12.2.1; IEC 60856 §12.2.1 on PAL). The validator takes the longest chord along the track that each class's keys allow: a spot's `size_max_um`; a scratch's largest width over the sine of its smallest angle; a defocused defect's largest diameter plus its footprint at the largest distance on each side. It divides it by the slowest track speed in the run. More than 100 µs is an error unless the key in the message is in `allow_out_of_tolerance`. The defocused defaults reach 128.6 µs at 55 mm on NTSC, as the longest dropouts on damaged discs do, so a project that turns them on lists `disc_replicator.defects.defocused.diameter_um`.

**Laser rot** (`rot`, absent by default). Corrosion of the reflective layer, in the disc's 1 mm cells: each cell is rotted with probability `coverage`, and a rotted cell adds surface noise (as `noise_cnr_db`, from its own seeded field) at a local key falling outward, and keeps less of the signal outward. With `rot: {}` the calibrated defaults apply, from a rotted disc measured against two sound copies of the same title (see [replication](../mastering-process/replication.md#disc-defects)).

| Key | Type | Default | Range | Source |
|-----|------|---------|-------|--------|
| `rot.coverage` | float | 1 | 0–1 | Calibrated: the measured disc is rotted throughout |
| `rot.cnr_db` | float | 68.5 | 20–100, and the local key at 145 mm within it | Calibrated: the noise key at 55 mm |
| `rot.cnr_db_per_mm` | float | −0.204 | −2 to 2 | Calibrated: the key's change per mm of radius |
| `rot.loss_db` | float | 0 | 0–40, and the loss at 145 mm within it | Model choice: the loss at 55 mm, which the captures cannot measure |
| `rot.loss_db_per_mm` | float | 0.032 | −2 to 2 | Calibrated: the loss's growth per mm of radius |

The rot is noise, so it cannot be combined with `player_front_end.mtf_equaliser: inverse`.

A run with defects writes the [dropout truth](rf-output.md#dropout-truth) beside the RF, with the rot's spans along the track in a table of their own, and logs the defects met, the number of dropouts, the longest and the share of the run in dropout. The [capture's scale](#rf_capture) is measured on the disc without its defects, so away from them the RF is the same disc's without defects, sample for sample. A deep defect's step of the photocurrent's mean can clip at the converter's range; the run log counts the clipped samples.

## `playback_mechanics`

The player's view of the disc. Every default is the ideal player.

| Key | Type | Default | Range | IEC tolerance | Source |
|-----|------|---------|-------|---------------|--------|
| `eccentricity_um` | float | 0 | 0–200 | \( 2e \le 160 \) µm (§4.18.1), and its time-base error within §4.19.1 (IEC 60857 or IEC 60856) | Model choice: the ideal player |
| `eccentricity_phase_deg` | float | 0 | −360 to 360 | — | Model choice: any phase is valid; 0 reproduces the committed results |
| `time_base.sinusoid.us_pp` | float | 0 | 0–50 | with the eccentricity and the other components, within §4.19.1 (IEC 60857 or IEC 60856) | Model choice: the ideal player |
| `time_base.sinusoid.hz` | float | NTSC 30; PAL 25 | 0.1–2000 | — | Model choice: the §4.19.1 roll-off corner at 55 mm of the run's standard |
| `time_base.sinusoid.phase_deg` | float | 0 | −360 to 360 | — | Model choice, as `eccentricity_phase_deg` |
| `time_base.rotation_harmonics` | list | empty | at most 10 entries, one per order | as `time_base.sinusoid.us_pp`, checked at every whole mm | Model choice: the ideal player |
| `time_base.rotation_harmonics[].order` | integer | required | 1–10 | — | the multiple of the rotation rate |
| `time_base.rotation_harmonics[].us_pp` | float | required | 0–50 | — | the amplitude at 55 mm |
| `time_base.rotation_harmonics[].us_pp_per_mm` | float | 0 | −1 to 1; the amplitude over the run's radii 0–50 | — | Model choice: linear in radius, as measured on captures |
| `time_base.rotation_harmonics[].phase_deg` | float | 0 | −360 to 360 | — | the phase at the start of the run, in turns of the disc |
| `time_base.wander.ns_rms` | float | 0 | 0–5000 | as 2√2 × its weighted rms, with the other components | Model choice: the ideal player |
| `time_base.wander.low_hz`, `.high_hz` | float | 0.5, 30 | 0.1–1000, 0.2–2000; low below high | — | Model choice: the band measured on captures |
| `time_base.wander.slope` | float | 2 | 0–4 | — | Model choice: the median measured slope (2.1) |
| `time_base.wander.seed` | integer | 0 | 0 or more | — | the draw of the line frequencies and phases |
| `time_base.speed_offset_ppm` | float | 0 | −100 to 100 | not counted in §4.19.1; offset plus drift over the run ≤ 100 ppm | Model choice: the ideal player |
| `time_base.speed_drift_ppm_per_s` | float | 0 | −10 to 10 | as `speed_offset_ppm` | Model choice: the ideal player |
| `focus_error_um` | float | 0 | −10 to 10 | within the §11.3.2 depth of focus (IEC 60857 or IEC 60856, the same values) | Model choice: the ideal player |
| `radial_tilt_mrad` | float | 0 | −50 to 50 | \( \sqrt{\text{radial}^2 + \text{tangential}^2} \le 10 \) mrad (IEC 60857 §11.3.1; IEC 60856 §11.3.1), checked on each non-zero tilt key | Model choice: the ideal player |
| `tangential_tilt_mrad` | float | 0 | −50 to 50 | as `radial_tilt_mrad` | Model choice: the ideal player |
| `tracking_offset_um` | float | 0 | at most half the track pitch; needs `disc_replicator.pit_width_um` | — | Model choice: the ideal player |

`eccentricity_um` is the offset of the track's centre from the spindle axis, so the radial deviation per revolution is twice it. The spindle turns at the nominal angular velocity and the player has no tangential correction, so the RF carries the whole time-base error (**Model choice**: the §4.18 and §4.19 measurement condition). The phase is the disc angle of the offset at the start of the run.

`time_base` holds the rest of the time-base error. Each part moves the time at which the track is read:

- `sinusoid` is one sinusoid at any frequency.
- `rotation_harmonics` are sinusoids at whole multiples of the rotation rate, each with an amplitude linear in radius about 55 mm. Order 1 is the once-around error that eccentricity does not give, such as a spindle speed error at the rotation rate.
- `wander` is the servo's low-frequency wander: 64 sinusoids in bands equal in log frequency between `low_hz` and `high_hz`, with a density falling as \( f^{-\text{slope}} \) and a total of `ns_rms`. `seed` draws their frequencies and phases, so a seed gives the same wander on every run.
- `speed_offset_ppm` and `speed_drift_ppm_per_s` make the spindle turn fast or slow by a constant and a linear drift.

For example, a player profile:

```yaml
playback_mechanics:
  eccentricity_um: 40
  time_base:
    rotation_harmonics:
      - {order: 1, us_pp: 1.2, phase_deg: 150}
      - {order: 2, us_pp: 0.4, us_pp_per_mm: 0.006, phase_deg: 30}
    wander: {ns_rms: 200, seed: 1}
    speed_offset_ppm: 3
```

The time-base error is checked against §4.19.1 at the run's first and last radius, and at every whole millimetre between when `rotation_harmonics` are set. The limits and corners are §4.19.1's; how they are combined is a **Model choice** (see [playback mechanics](../mastering-process/playback-mechanics.md)):

- **Limit.** On NTSC, for CAV it is 10 µs p-p at 55 mm and 4 µs at 145 mm, and for CLV 10 µs at both. On PAL (IEC 60856 §4.19.1), for CAV it is 12 µs p-p at 55 mm and 4.6 µs at 145 mm, and for CLV 12 µs at both.
- **Roll-off.** A component above the corner frequency is weighted by \( (f_\text{corner}/f)^2 \), the 12 dB per octave roll-off, and the weighted components are added. The corner is 30 Hz on NTSC, except for CLV, where it falls to 10 Hz at 145 mm; on PAL it is 25 Hz, falling to 9 Hz at 145 mm for CLV.
- **Between the stated radii.** Both the limit and the corner are interpolated linearly in radius, and held beyond them.
- **Components.** The sinusoid and each harmonic are weighted at their own frequency and added to the eccentricity's. The wander counts as 2√2 times its weighted rms. The speed offset and drift are not counted. The summed rate modulation of all components must stay below 0.5, so that the spot always moves forward.
- **Eccentricity.** Its error is \( 2r \arcsin(e/r)/v \) p-p at the rotation rate (**Derived**: law of sines). On NTSC, at 55 mm (CAV) the 10 µs limit is reached at \( e \) = 51.78 µm (from that equation, with \( v \) = 10.36 m/s; 51.7 µm is the largest value to 0.1 µm that passes), before §4.18.1's 80 µm. On PAL the 12 µs limit at 55 mm is reached at 51.84 µm (\( v \) = 8.639 m/s; 51.8 µm passes), and the 4.6 µs limit at 145 mm at 52.39 µm (**Derived**).

`focus_error_um` is the information plane's distance behind (+) or in front of (−) the spot's focus, in the substrate. The depth of focus for CAV is ±1.3 µm at 55 mm and ±2.5 µm at 145 mm (§11.3.2, given at 110 mm and 290 mm diameter), linear between (**Model choice**), and ±1.3 µm for CLV (§11.3.2). Tilt is the angle between the disc normal and the optical axis, across the track (radial) and along it (tangential).

The focus error and tilt are static. Changing focus during playback, the vertical deviation of §4.16 (IEC 60857; IEC 60856), is followed by the player's focus servo and is not modelled. A positive radial tilt tilts the disc normal outward.

`tracking_offset_um` is a static offset of the spot from the track's centre, positive outward. It lowers the signal and changes the crosstalk from the neighbouring tracks (`optical_readout.adjacent_tracks`). Pits read as stripes span every track, so it needs `disc_replicator.pit_width_um`. Neither IEC 60857 nor IEC 60856 sets a limit on it; at more than half the track pitch the spot would be nearer the next track than its own, so the range stops there (**Model choice**).

None of focus error, tilt, tracking offset, pit geometry, noise or a playback can be combined with `player_front_end.mtf_equaliser: inverse`. That diagnostic equaliser inverts the nominal, noiseless readout of one forward read only.

### `playback_mechanics.playback`

Where the spot starts and the track jumps on the way ([playback mechanics](../mastering-process/playback-mechanics.md#playback-events)). Without it the spot reads the run's frames once, forward, from the start of the first.

| Key | Type | Default | Range | Description |
|-----|------|---------|-------|-------------|
| `start_frame` | integer | 0 | 0 or more | The input frame the spot starts on, counted from `input.first_frame` |
| `start_field` | integer | 1 | 1 or 2 | The field of that frame |
| `start_offset_us` | float | 0 | 0 to less than a field period | A further time along the track, for a start at any disc angle |
| `field_count` | integer | required | 1 or more | The fields played: the RF's length |
| `jumps` | list | empty | — | The track jumps, in any order |
| `jumps[].kind` | string | required | `commanded`, `unintended` | `commanded`: a jump of the modes of play, at the start of a field, CAV only. `unintended`: at any time, CAV or CLV |
| `jumps[].field` | integer | required for `commanded` | after the start, before the end | The field of the playback, counted from 0 at the start, at whose start the spot jumps |
| `jumps[].time_s` | float | required for `unintended` | after the start, before the end | The playback time of the jump |
| `jumps[].tracks` | integer | required | any | Revolutions to jump, outward positive |
| `jumps[].repeat` | integer | 0 | 0 or more | Further jumps after the first |
| `jumps[].every_fields` | integer | required when a `commanded` jump repeats | 1 or more | Fields between a jump and its next repeat |
| `jumps[].every_s` | float | required when an `unintended` jump repeats | more than 0 | Seconds between a jump and its next repeat |
| `jumps[].crossing_us` | float | 0 | 0 to 100000; a `commanded` one-track jump's within the field blanking | The time the spot takes to cross to the new track; 0 is instantaneous |
| `jumps[].residual_um` | float | 0 | −1 to 1, and at most half the track pitch | The offset from the new track's centre the spot lands with, which the tracking servo then settles |
| `open_loop` | list | empty | — | Spans with the tracking loop open |
| `open_loop[].time_s` | float | required | after the start | The playback time the loop opens |
| `open_loop[].duration_ms` | float | required | 0.001 to 10000 | How long it stays open |
| `start_up` | map | none | — | The player's start: focus, run-up, then the loop closes |
| `start_up.speed_fraction` | float | required | 0.05 to 0.99 | The spindle's speed at the start, as a fraction of nominal |
| `start_up.focus_start_um` | float | 0 | −100 to 100 | The focus error at the start, relative to `focus_error_um`; 0 is in focus, with no focus path |
| `start_up.focus_rate_um_per_ms` | float | required when `focus_start_um` is not 0 | 0.001 to 100 | How fast the focus servo removes it |
| `start_up.run_up_ms` | float | required | 1 to 20000 | The spindle's run-up from `speed_fraction` to nominal |
| `tracking_servo.damping` | float | 0.35 | 0.05 to 0.95 | The tracking servo's damping ratio ζ |
| `tracking_servo.natural_frequency_rad_s` | float | 250 | 10 to 10000 | Its natural frequency ω_n |

A `commanded` jump takes `field` and `every_fields`, and an `unintended` one `time_s` and `every_s`; the other kind's keys are an error. Jumps at the same instant are applied in the order listed. Every jump, with its repeats, must fall after the playback's start and before its end. A jump of *n* tracks moves the spot by exactly *n* frames on CAV, and by *n* track pitches at the same disc angle on CLV.

The checks against the run:

- every field the spot reads must lie within the run's frames;
- the pit edges held for reads back must fit in 4 GB (about 8.5 s of recording on NTSC, 10.5 s on PAL; **Model choice**);
- taps of `playback_mechanics` and later stages count frames from the playback's start, and must lie within its fields.

#### Loss of tracking and start-up

By default a jump is instantaneous and lands on the track's centre, and a playback starts at speed, in focus and on track. These keys move the spot off the track or out of focus ([playback mechanics](../mastering-process/playback-mechanics.md#loss-of-tracking-and-start-up)):

- **A crossing.** With `crossing_us`, the spot moves across the tracks from the jump's instant: it reaches its crossing speed within the first 1 % of the crossing, holds it, and brakes over the last 15 % (**Calibrated** on the captures' jumps). Real players' multi-track jumps last about 1.28 ms plus 60 µs per track. It reads the tracks it passes: the RF dips by about 12 dB at each half pitch it crosses. With `residual_um` it lands off the centre, and the tracking servo settles as a second-order system (`tracking_servo`; Isailović 1985: ζ 0.35, ω_n 250 rad/s), overshooting by about a third. Jumps at the same instant cross once, with the last one's `crossing_us` and `residual_um`.
- **An open loop.** The spot holds its radius while the spiral, and the eccentricity, carry the tracks past it: one track a revolution inward, plus a swing of twice the eccentricity. At the end the loop closes on the nearest track and settles.
- **A start-up.** The disc turns at `speed_fraction` while focus is pulled in from `focus_start_um` at `focus_rate_um_per_ms`, with the spot held over the first track; then the spindle runs up to nominal over `run_up_ms` with the loop open, accelerating evenly for 85 % of it and easing into nominal speed (the run-up's shape **Calibrated** on the captures' starts, the focus path a **Model choice**; real players' run-ups are about 2–12 s); then the loop closes on the nearest track. During the run-up the carrier, the audio subcarriers and the EFM are all read slow, in proportion to the speed. Where the focus error is beyond the readout's limit (10 µm at the nominal pitch and aperture) the RF has no signal.

They need `disc_replicator.pit_width_um` and `optical_readout.adjacent_tracks: recorded`, so that the readout reads the tracks the spot crosses. The checks:

- a `commanded` jump's crossing fits the field blanking: 1272.6 µs on NTSC (20H + 1.5 µs), 1612 µs on PAL (25H + 12 µs; ITU-R BT.1700);
- each event (a jump with its crossing, an open loop, the start-up) ends before the playback does and before the next starts;
- with a focus path, `focus_error_um` is within the readout's focus limit, where the path ends;
- where an open loop or the start-up closes the loop, the read stays within the run's frames.

The playback truth names each span and whether each field was read on track ([RF output](rf-output.md#the-playback-truth)), and a span with no signal is a dropout in the dropout truth.

For example, a player starting from 6 µm out of focus, running up from a third of its speed over 60 ms, then a still frame whose jumps cross in 800 µs:

```yaml
disc_replicator:
  pit_width_um: 0.6
optical_readout:
  adjacent_tracks: recorded
playback_mechanics:
  playback:
    start_frame: 40
    field_count: 60
    start_up: {speed_fraction: 0.33, focus_start_um: 6, focus_rate_um_per_ms: 2, run_up_ms: 60}
    jumps:
      - {kind: commanded, field: 8, tracks: -1, repeat: 25, every_fields: 2, crossing_us: 800}
```

#### Examples

For example, a still frame of input frame 40 for 120 fields (about two seconds of NTSC), then 60 fields of reverse play through frames 39 down to 10:

```yaml
playback_mechanics:
  playback:
    start_frame: 40
    field_count: 180
    jumps:
      - {kind: commanded, field: 2, tracks: -1, repeat: 58, every_fields: 2}
      - {kind: commanded, field: 120, tracks: -2, repeat: 29, every_fields: 2}
```

## `optical_readout`

| Key | Type | Default | Range | IEC tolerance | Source |
|-----|------|---------|-------|---------------|--------|
| `numerical_aperture` | float | 0.40 | 0.30–0.60 | 0.39–0.41 (IEC 60857 §11.1.2; IEC 60856 §11.1.2) | §11.1.2 (Amendment 2 wording) |
| `rim_intensity` | float | 0.23 | 0.05–1.0 | 0.22–0.24 (IEC 60857 §11.1.3; IEC 60856 §11.1.3) | §11.1.3 |
| `hfmi` | float | the largest value the optics allow (0.27142 at the default optics) | above 0, and at most the largest value the optics allow (pit contrast \( m \le 1 \)); not allowed with `disc_replicator` pit geometry | inside the IEC 60857 Amendment 2 Figure 18 band (PAL: IEC 60856 Amendment 2 Figure 19, the same limits) at `disc_cutter.track_pitch_um` | **Derived**: \( m = 1 \) in the equation below |
| `adjacent_tracks` | string | `blank` | `blank`: nothing is read from the neighbouring tracks. `recorded`: the run's neighbouring revolutions are read through the spot's tails (crosstalk); needs `disc_replicator.pit_width_um` | — | Model choice: the ideal, no crosstalk |
| `model` | string | `phase_pit` with `disc_replicator.pit_width_um`, `linear` without | `linear`: the term linear in the pit pattern, with pit contrast m. `phase_pit`: scalar diffraction from phase pits, the interference of pit and land light; needs `disc_replicator.pit_width_um` | — | Model choice: the more complete model wherever pits have a width |

For pits read as stripes (no pit geometry) the readout is the linear model, which gives

\[ \text{HFMI} = m \cdot \frac{4}{\pi} \cdot H(802\ \text{pits/mm}) \]

where \( H \) is the optics' transfer function and \( m \) the pit contrast, which cannot exceed 1 (**Derived**, see [optical readout](../mastering-process/optical-readout.md); 802 pits/mm is the Figure 18 measuring frequency). The default is \( m = 1 \). The Figure 18 band runs from 0.16–0.40 at 1.4 µm to 0.18–0.42 at 2.0 µm (read from IEC 60857 Amendment 2 Figure 18; IEC 60856 Amendment 2 Figure 19 has the same limits), linearly in between (**Model choice**); at other pitches the figure gives no band, so `hfmi` is out of tolerance there. The resolved project records the computed default.

With `adjacent_tracks: recorded`, the neighbours are the spiral one revolution in and out, at `disc_cutter.track_pitch_um`, beside the spot at the same disc angle. On a CAV disc they are the previous and next frames, so the crosstalk is a faint copy of those frames' picture in place; on a CLV disc it slides. The first revolution has no inner neighbour and the last no outer one. With the phase-pit model the three tracks are read as one phase object, so their light interferes; neighbours carrying the same pattern at the same angle (a CAV still frame) change the carrier by far more than unrelated ones. With the linear model a run with crosstalk takes about 2.6 times as long, and one with surface noise about twice as long. The phase-pit model shares its rendering over the worker threads (`--threads`); a run takes about as long as a linear one on many cores, and crosstalk costs it about three times as much.

The phase-pit model needs pits of finite width: a phase pit as wide as every track gives no signal at 50 % duty. Its mean photocurrent falls as the pits get denser, so the RF carries a replica of the video below the carrier, stronger for wider pits (see [Optical readout](../mastering-process/optical-readout.md)).

## `player_front_end`

| Key | Type | Default | Values | Source |
|-----|------|---------|--------|--------|
| `profile` | string | `iec_reference` | `iec_reference`: flat, unity gain (IEC 60857 §11.2; IEC 60856 §11.2). `bbc_vlp830`: the photodiode and preamplifier response of a domestic player measured by BBC RD 1986/01 §3.2.2 (Fig. 8): −0.23 dB at 8.1 MHz, −3 dB at 16.6 MHz, about 22 ns of delay (**Fitted** to Fig. 8; the figures follow from the fit) | §11.2 |
| `mtf_equaliser` | string | `none` | `none`: the unequalised signal at a player's RF test point, as real captures carry. `inverse`: a diagnostic that removes the readout's frequency response up to 84 % of the optical cut-off, tapering to nothing at the cut-off (**Model choice** of taper); decode it with ld-decode `-m 0` | Model choice: what real captures carry |
| `noise_cnr_db` | float | — (no noise) | 20–100: white noise from the photodiode, preamplifier and laser, as a carrier-to-noise ratio in 30 kHz on the same reference as `disc_replicator.noise_cnr_db`. A real player's is 10–20 dB below the disc's noise (BBC RD 1986/01 §3.3) | Model choice: the ideal, noiseless player |
| `seed` | integer | 0 | 0 or more: chooses the detector noise | Model choice: any seed is valid; 0 reproduces the committed results |
| `spurs` | list | empty | each `{frequency_hz, level_db, phase_deg}`: `frequency_hz` 1 kHz–19.9 MHz, `level_db` −140 to −10 (the line's power over the reference carrier of `noise_cnr_db`), `phase_deg` (default 0). Lines from the player's clocks, added at its RF test point in real time, so they keep their frequency whatever the disc's speed | Calibrated per player on the captures; see the S12 note's table for the measured sets |

IEC 60857 and IEC 60856 set no tolerance for the player. `mtf_equaliser: inverse` cannot be combined with noise.

## `rf_capture`

| Key | Type | Default | Range | Source |
|-----|------|---------|-------|--------|
| `profile` | string | `domesday_duplicator` | `domesday_duplicator`: the Domesday Duplicator's input stage, anti-alias filter and 10-bit converter (its schematic and hardware guide; the filter **Fitted** to its measured response). `ideal`: a linear-phase low-pass (flat within 0.01 dB to 15 MHz, at least 98 dB down from 20 MHz; **Model choice**) and a 16-bit converter | Model choice: the capture device ld-decode is used with |
| `level_fraction` | float | 0.75 | 0.05–1.0: the run's captured RF peak-to-peak (measured in a first pass), or the carrier diagnostic's, as a fraction of the converter's full scale | Domesday Duplicator hardware guide, gain table: "Aim for (75%)" |
| `spurs` | list | empty | as `player_front_end.spurs`, added at the capture's input before its filter. Every catalogued capture shows the Domesday Duplicator's own 10 MHz line, at a level that depends on the set-up (keys about −55.5 to −69.5 dB) | Calibrated on the captures |

## `output`

| Key | Type | Required | Default | Values | Source |
|-----|------|----------|---------|--------|--------|
| `rf_path` | string | Yes | — | A path ending in `.ddd.flac` with `format: ddd_flac`, or in `.s16` with `format: s16` | ld-decode reads the format by the name's ending ([RF output](rf-output.md)) |
| `mode` | string | No | `disc` | `disc`, `carrier_diagnostic` | Model choice: the full model |
| `format` | string | No | `ddd_flac` | `ddd_flac`: the Domesday Duplicator's FLAC capture file. `s16`: signed 16-bit little-endian words, no header | Model choice: the Domesday Duplicator's own format ([RF output](rf-output.md#file-formats)). Both hold the same samples; `.ddd.flac` is about a quarter of the size |

`carrier_diagnostic` writes the FM carrier directly, with no disc stages: the stages up to `recording_signal_combiner` run (with the audio stages when `input.audio_pair` is set, and the EFM stages when `input.efm_path` is set), and the sum before the limiter, \( \cos\varphi - s \), is sampled at 40 MHz and quantised by the `rf_capture` profile, its peak-to-peak at most `level_fraction` of full scale. It is **not a disc**; the resolved project records the mode and says so in its header, so the file cannot be mistaken for one. See [Carrier diagnostic](../user-manual/carrier-diagnostic.md).

`disc` runs every stage, from the input through the modelled disc, player and capture device; see [Disc model](../user-manual/disc-model.md).

## `diagnostics`

```yaml
diagnostics:
  taps:
    - stage: fm_phase_modulator
      path: "{output}/taps/phase"
      first_frame: 10
      frame_count: 1
```

| Key | Type | Required | Default | Description |
|-----|------|----------|---------|-------------|
| `taps` | list | Yes | — | One entry per tap |
| `taps[].stage` | string | Yes | — | `cvbs_input`, `video_rate_converter`, `group_delay_predistorter`, `video_pre_emphasis`, `fm_phase_modulator`, `audio_input`, `audio_compressor`, `audio_subcarrier_modulator`, `efm_input`, `efm_signal_shaper`, `recording_signal_combiner`, `recording_limiter`, `disc_cutter`, `disc_replicator`, `playback_mechanics`, `optical_readout`, `player_front_end` or `rf_capture`. `audio_input`, `audio_compressor` and `audio_subcarrier_modulator` need `input.audio_pair`; `efm_input` and `efm_signal_shaper` need `input.efm_path` |
| `taps[].path` | string | Yes | — | Base path, not empty; each tap needs its own |
| `taps[].first_frame` | integer | No | 0 | First frame to write, counted from `input.first_frame`; 0 or more |
| `taps[].frame_count` | integer | No | 1 | Frames to write, 1 or more; the range must lie within the run |

The tap defaults, the run's first frame and one frame, are a **Model choice**: a tap of a whole run can be very large.

Taps never change the RF. Their file formats are in [Diagnostic taps](diagnostic-taps.md).

With `output.mode: carrier_diagnostic`, only the stages that run can be tapped: `cvbs_input`, `video_rate_converter`, `group_delay_predistorter`, `video_pre_emphasis`, `fm_phase_modulator`, `audio_input`, `audio_compressor`, `audio_subcarrier_modulator`, `efm_input`, `efm_signal_shaper` and `recording_signal_combiner`. A tap on a later stage is an error.

## `allow_out_of_tolerance`

```yaml
allow_out_of_tolerance:
  - video_pre_emphasis.t1_ns
  - group_delay_predistorter.enabled
```

Key paths whose values may lie outside their IEC tolerance, but still inside their range. Each must be one of the keys with a tolerance above:

`group_delay_predistorter.enabled`, `group_delay_predistorter.delay_ns`, `video_pre_emphasis.t1_ns`, `video_pre_emphasis.t2_ns`, `fm_phase_modulator.blanking_hz`, `fm_phase_modulator.deviation_hz`, `audio_pre_emphasis.t1_us`, `audio_subcarrier_modulator.deviation_khz_at_full_scale`, `audio_subcarrier_modulator.polarity`, `efm_signal_shaper.high_pass_t1_us`, `efm_signal_shaper.pre_emphasis_t2_us`, `efm_signal_shaper.pre_emphasis_t3_ns`, `efm_signal_shaper.low_pass_cutoff_mhz`, `recording_signal_combiner.analogue_level_db`, `recording_signal_combiner.efm_level_db`, `disc_cutter.start_radius_mm`, `disc_cutter.first_programme_frame`, `disc_cutter.last_programme_frame`, `disc_cutter.track_pitch_um`, `disc_cutter.linear_velocity_m_s`, `disc_replicator.pit_width_um`, `disc_replicator.defects.spots.size_max_um`, `disc_replicator.defects.scratches.width_um`, `disc_replicator.defects.defocused.diameter_um`, `playback_mechanics.eccentricity_um`, `playback_mechanics.time_base.sinusoid.us_pp`, `playback_mechanics.time_base.rotation_harmonics`, `playback_mechanics.time_base.wander`, `playback_mechanics.focus_error_um`, `playback_mechanics.radial_tilt_mrad`, `playback_mechanics.tangential_tilt_mrad`, `disc_replicator.noise_cnr_db`, `optical_readout.numerical_aperture`, `optical_readout.rim_intensity`, `optical_readout.hfmi`.

Listing any other path, or a path twice, is an error. Listing a key whose value is within tolerance is a warning, so a stale entry is noticed. A key the run does not check gives no warning: `audio_subcarrier_modulator.polarity` on PAL (IEC 60856 §8.2 allows either polarity), and `recording_signal_combiner.analogue_level_db` without `input.audio_pair`.

## The resolved project

Each run writes `<rf_path>` with its `.ddd.flac` or `.s16` replaced by `.resolved.yaml`. It is a valid project file that:

- contains every block and key, with its effective value, in the order of this page;
- gives every path as an absolute path, `input.frame_count` as the number of frames read, and `optical_readout.hfmi` as its computed value (as a comment, when `disc_replicator` sets pit geometry);
- writes the audio and EFM blocks, with `analogue_level_db` as its effective value, only when the run has their input;
- leaves out the keys that have no default and are unset (`disc_replicator.pit_width_um`, the `noise_cnr_db` keys), with a comment, writes `disc_replicator.pit_depth_nm` as its effective value when there is pit geometry, and always writes the seeds;
- writes `disc_replicator.defects` only when the project has it, with every class and key at its effective value (`rot` only when set), and the `spurs` lists only when they are not empty;
- writes `disc_cutter.first_programme_frame` and `disc_cutter.last_programme_frame` only when the project sets them, and `playback_mechanics.playback` only when the project has it (its `jumps` only when there are any; `crossing_us`, `residual_um`, `open_loop`, `start_up` and `tracking_servo` only when the playback moves the spot off the track);
- writes numbers in their shortest exact form, so every value reads back bit for bit;
- ends with a `resolved:` block.

| Key | Description |
|-----|-------------|
| `resolved.ld_creator_version` | The ld-creator build that wrote it |
| `resolved.video_standard` | The input's video standard, `NTSC` or `PAL`, from its `.meta`. A rerun on input of another standard is an error |
| `resolved.cvbs_sha256` | SHA-256 of the `.cvbs` |
| `resolved.meta_sha256` | SHA-256 of the `.meta` |
| `resolved.audio_sha256` | With `input.audio_pair` only: SHA-256 of the WAV |
| `resolved.efm_sha256` | With `input.efm_path` only: SHA-256 of the `.efm` |
| `resolved.efm_meta_sha256` | With `input.efm_path` only: SHA-256 of the `.efm.meta` |
| `resolved.rf_sha256` | SHA-256 of the RF file |
| `resolved.rf_samples_sha256` | SHA-256 of the RF's samples, as the bytes of the same samples written as `.s16` (equal to `rf_sha256` for an `.s16`). A `.ddd.flac`'s bytes depend on the FLAC encoder's version and the build, its samples do not ([RF output](rf-output.md#the-dddflac-file)) |
| `resolved.dropouts_sha256` | With `disc_replicator.defects`, or a `start_up` whose focus path starts beyond the readout's focus limit, on a disc run: SHA-256 of the `.dropouts.meta` |
| `resolved.capture_peak_to_peak` | Disc runs: the captured RF's peak-to-peak that the first pass measured, before scaling (see `rf_capture.level_fraction`) |
| `resolved.capture_scale` | Disc runs: the scale applied, so that the peak-to-peak fills `level_fraction` of the converter's range |

Loading a project with a `resolved:` block checks it: if the `.cvbs`, the `.meta`, or the WAV, `.efm` or `.efm.meta` the run names no longer matches its hash, that is an error naming the file; a different `ld_creator_version` is a warning, because the RF may differ. Running a resolved project writes the same RF samples on any build; with the same build it writes the same RF file, and the same resolved project, byte for byte. The capture level is measured again on each run; the recorded values are for information.

## What is not in the project

`--project`, `--validate`, `--output-root`, `--threads`, `--log-level` and `--log-file` cannot change the output, so they stay on the [command line](cli-options.md). Implementation constants of the model, such as its internal sample rates, are fixed in the code and covered by `resolved.ld_creator_version`.
