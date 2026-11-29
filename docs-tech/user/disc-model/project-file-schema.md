# Project file schema

The project file is YAML and is the complete description of a run: the
input, every stage parameter, every seed and the output. For the same
project file and the same input media, ld-creator is to write byte-identical
RF on any host, at any thread count.

The key-by-key definition (types, defaults, ranges, IEC tolerances, path
roots, the resolved project) is the published reference,
[docs/reference/project-file.md](../../../docs/reference/project-file.md),
and it is implemented: the parser, validator and resolved-project writer in
`src/project/`. This note keeps what the reference does not: how the schema
relates to the model, and the keys reserved for later phases.

## Relation to the parameter register

- Every key's default is the stage's ideal setting from its
  [stage note](README.md), and every key has a row in the
  [parameter register](parameter-register.md). Every IEC tolerance in the
  validator is a register tolerance; the ranges are the values the model can
  compute.
- `input`, `disc_cutter` and `output` are required. The standard gives
  ranges, not nominal values, for the disc's format, radius and pitch, so
  there is no documented default for them ([S8](s08-disc-cutter.md)).
- `optical_readout.hfmi` has a computed default: the largest value with pit
  contrast m ≤ 1 at the configured optics,
  `(4/π)·H(802 pits/mm)` = 0.27142 at nominal optics
  ([S11](s11-optical-readout.md)).
- The Figure 18 HFMI band is read from the figure at 1.4 and 2.0 µm and
  taken as linear in pitch between (register `S11.hfmi_limits`). Outside
  1.4–2.0 µm the figure gives no band, so `hfmi` is out of tolerance there.
- The disc-cutter tolerance on `start_radius_mm` (§4.12, the run ends at
  ≤ 145 mm) depends on the input's frame count, so it is checked when the
  input is opened, with the S8 radius equations. So are the S10 tolerances
  that depend on radius (§4.18.1 with §4.19.1 for the eccentricity and
  time-base error, §11.3.2 for the focus error), at the run's first and
  last radius ([S10](s10-playback-mechanics.md)).
- `disc_replicator.pit_width_um` turns the pit geometry on, and has no
  default (the sources disagree; [S9](s09-disc-replicator.md)). With it,
  `optical_readout.hfmi` is not a key: the HFMI is predicted from the
  geometry by the readout model in use, and its Figure 18 tolerance is
  reported under `disc_replicator.pit_width_um`.
- `optical_readout.model` has a default that depends on another block:
  `phase_pit` with `disc_replicator.pit_width_um`, `linear` without
  ([S11](s11-optical-readout.md), "Phase-pit readout"). `phase_pit` without
  the pit width is an error. The resolved project writes the model in use.
- A tolerance that combines keys is reported under each key that
  contributes: the §11.3.1 tilt under both tilt keys (when non-zero), and the
  §4.19.1 total under `playback_mechanics.time_base_error_us_pp`.
- `disc_replicator.noise_cnr_db` is checked against §12.2.2 through the
  video signal-to-noise ratio predicted at the run's slower end, so with
  the input ([S9](s09-disc-replicator.md)). The player's noise
  (`player_front_end.noise_cnr_db`) has no IEC tolerance.
- `optical_readout.adjacent_tracks: recorded` and a non-zero
  `playback_mechanics.tracking_offset_um` need
  `disc_replicator.pit_width_um`: pits read as stripes span every track.
  The diagnostic inverse equaliser cannot be combined with either noise key
  or a tracking offset.
- Each stage with a random process has its own `seed` (default 0), so
  turning one effect on or off does not change another's noise:
  `disc_replicator.seed` and `player_front_end.seed`.
- Implementation constants that are part of the model, such as the modelling
  rate `Fm`, are fixed in the code, listed as `fixed` in the register, and
  covered by `resolved.ld_creator_version`.

## Audio and EFM keys

The audio and EFM plan ([ntsc-audio-and-efm-plan.md](../ntsc-audio-and-efm-plan.md),
Task 1.6) adds these keys. They are parsed, validated and written to the
resolved project, and `run_setup` checks the inputs they name (A1, E1).
The audio and EFM stages (A1–A4, E1, E2, S6 and the slice-level S7) are
built, so a run with `input.audio_pair` or `input.efm_path` records it. A2
(CX) is off unless `audio_compressor.enabled` is set. Each key has a
register row.

| Key | Type | Default | Range | IEC tolerance | Note |
|-----|------|---------|-------|---------------|------|
| `input.audio_pair` | int | absent: no analogue audio | 0–7 | — | [A1](a01-audio-input.md) |
| `input.efm_path` | path | absent: no EFM | a `.efm` with its `.efm.meta` | — | [E1](e01-efm-input.md) |
| `audio_compressor.enabled` | bool | false | — | — | [A2](a02-audio-compressor.md); §8.4: optional |
| `audio_compressor.mode` | `stereo` or `bilingual` | `stereo` | — | — | [A2](a02-audio-compressor.md); Appendix B Figures B2, B3 |
| `audio_pre_emphasis.t1_us` | float | 75 | 1–1000 | 73.5–76.5 | [A3](a03-audio-pre-emphasis.md) |
| `audio_subcarrier_modulator.deviation_khz_at_full_scale` | float | 100 | 1–150 | — (the §8.1 ±150 kHz peak is checked on the programme) | [A4](a04-audio-subcarrier-modulator.md), decisions 1–2 |
| `audio_subcarrier_modulator.polarity` | string | `positive` | `positive`, `negative` | `negative` with EFM (Amd 2 §13.5) | [A4](a04-audio-subcarrier-modulator.md), decision 3 |
| `efm_signal_shaper.high_pass_t1_us` | float | 75 | 1–1000 | 70–80 | [E2](e02-efm-signal-shaper.md) |
| `efm_signal_shaper.pre_emphasis_t2_us` | float | 5 | 0.1–100 | 4.9–5.1 | [E2](e02-efm-signal-shaper.md) |
| `efm_signal_shaper.pre_emphasis_t3_ns` | float | 318 | 10–5000 | 312–324 | [E2](e02-efm-signal-shaper.md) |
| `efm_signal_shaper.low_pass_cutoff_mhz` | float | 1.75 | 1.0–3.0 | 1.7497–1.7578 | [E2](e02-efm-signal-shaper.md) |
| `recording_signal_combiner.analogue_level_db` | float | −26, or −30 if the run has EFM | −60 to −10 | default ± 1 | [S6](s06-recording-signal-combiner.md), decision 4 |
| `recording_signal_combiner.efm_level_db` | float | −27 | −60 to −10 | −28 to −26 | [S6](s06-recording-signal-combiner.md) |

How they relate to the model:

- **Absent inputs change nothing.** With neither `input.audio_pair` nor
  `input.efm_path`, the A and E stages do not run, S6 is the pass-through,
  and the RF and the resolved project are byte-identical to a project
  without these keys (checked against the build before the audio stages,
  for a disc and a carrier-diagnostic run). The `audio_*` blocks and `analogue_level_db` need
  `input.audio_pair`, and the `efm_*` block and `efm_level_db` need
  `input.efm_path`; one without its input is a parse error, since it could
  have no effect. The resolved project writes them only with their input.
- **Explicit inputs.** The `.efm` is used only when named. Nothing is
  picked up because it sits beside the `.cvbs`, since the project is the
  complete description of the run. The WAV is
  `<base>_audio_<audio_pair>.wav`, beside the `.cvbs`.
- **A default that depends on another key.** `analogue_level_db` defaults
  to −30 dB when `input.efm_path` is set (Amd 2 §13.4) and −26 dB
  otherwise, and its ±1 dB tolerance is about that default. The resolved
  project writes the value in use.
- **Tolerances checked on the input.** The §8.1 peak deviation depends on
  the programme, so `run_setup` (for `--validate` and every run) scans the
  run's pre-emphasised WAV pair and reports the peak and the first frame
  that reaches ±150 kHz (A4 note, decision 2). It is reported under
  `audio_subcarrier_modulator.deviation_khz_at_full_scale`, which
  `allow_out_of_tolerance` can list; that key is therefore in the
  tolerance list. The A1 sample-count and E1 run-length and frame-budget
  checks are input errors, never out-of-tolerance settings.
- **A level the combiner cannot reach.** Without EFM, every
  `analogue_level_db` in the key's range can be recorded: S6's 0.999 limit
  allows up to −9.25 dB (S6 note, "Solving a_A for a level"). With EFM, a
  pair of levels whose solve needs |s| beyond the limit is a validation
  error, whatever `allow_out_of_tolerance` lists.
- **Resolved project.** It adds `resolved.audio_sha256`,
  `resolved.efm_sha256` and `resolved.efm_meta_sha256`, present exactly
  when the run has the input, and checked like the video's hashes.

## Decisions in the resolved project

- **Absolute paths.** The resolved project lives beside the RF, not beside
  the original project, so `{project}` would mean a different directory when
  it is run. Paths are therefore written resolved and absolute; resolving the
  resolved project again then gives the same bytes.
- **Effective frame count.** `input.frame_count` is written as the number of
  frames read, so the resolved project does not depend on the file's length.
- **Exact numbers.** Doubles are written in shortest round-trip form, so
  every value, including the computed `hfmi`, reads back bit for bit. The
  default pit depth is formed in nm (λ/(4n) × 10⁹) and written as
  `pit_depth_nm`, so the resolved project reproduces it exactly.
- **Keys with no default.** Unset keys that have no default
  (`disc_replicator.pit_width_um` and the `noise_cnr_db` keys) are left
  out, with a comment; the seeds are always written. With geometry, the
  predicted HFMI is written as a comment in `optical_readout`, since
  `hfmi` is not a key then.
- **Measured capture level.** A disc run writes the capture level its first
  pass measured, `resolved.capture_peak_to_peak` and
  `resolved.capture_scale` ([S13](s13-rf-capture.md), "Level"). They are a
  record, not an input: a rerun measures them again from the same input,
  and so writes the same values.

## Reserved for later phases

| Block or key | Phase | Purpose |
|--------------|-------|---------|
| `disc_replicator` defect keys | later | dropouts (S9 note, open items) |
| `optical_readout.model` | 10 | `linear` or `phase_pit` |

The impairment
keys of `disc_cutter`, `disc_replicator`, `playback_mechanics`,
`optical_readout` and `player_front_end` are implemented and defined in
the published reference.

## Examples

- [examples/ideal-ntsc-cav.yaml](examples/ideal-ntsc-cav.yaml): the ideal CAV
  disc with only the required blocks.
- [examples/all-keys.yaml](examples/all-keys.yaml): every key, at its default
  where it has one.

Both are validated by the functional test
`tests/functional/test_example_projects.cpp`.
