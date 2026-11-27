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
| `recording_signal_combiner.*` | audio, EFM | PWM sources and levels |
| `disc_replicator` defect keys | later | dropouts (S9 note, open items) |
| `optical_readout.model` | 10 | `linear` or `phase_pit` |

The reserved `recording_signal_combiner` block is accepted when empty; any
key in it is an error until the phase that adds it. The impairment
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
