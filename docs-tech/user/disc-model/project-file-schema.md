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
- The disc-cutter tolerance on `start_radius_mm` (§4.12, the programme
  ends at ≤ 145 mm) depends on the input's frame count, so it is checked
  when the input is opened, with the S8 radius equations. So are the
  programme area's limits under `disc_cutter.first_programme_frame` (§4.11)
  and `last_programme_frame` (§4.14), and the fit of
  `playback_mechanics.playback` to the run: every read on the record, the
  edges held for reads back within their bound, and taps of S10 and later
  within the playback's frames ([S8](s08-disc-cutter.md#programme-area),
  [S10](s10-playback-mechanics.md#playback-events)). So are the S10 tolerances
  that depend on radius (§4.18.1 with §4.19.1 for the eccentricity and
  time-base error, §11.3.2 for the focus error), at the run's first and
  last radius, and for the time-base error at every whole mm between when
  rotation harmonics are set ([S10](s10-playback-mechanics.md)).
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
  §4.19.1 total under each time-base component that is set:
  `playback_mechanics.time_base.sinusoid.us_pp`, `.rotation_harmonics` and
  `.wander`, each with its own `allow_out_of_tolerance` path.
- `disc_replicator.noise_cnr_db` is checked against §12.2.2 through the
  video signal-to-noise ratio predicted at the run's slower end, so with
  the input ([S9](s09-disc-replicator.md)). The player's noise
  (`player_front_end.noise_cnr_db`) has no IEC tolerance.
- `optical_readout.adjacent_tracks: recorded` and a non-zero
  `playback_mechanics.tracking_offset_um` need
  `disc_replicator.pit_width_um`: pits read as stripes span every track.
  The diagnostic inverse equaliser cannot be combined with either noise key,
  a tracking offset or a playback.
- A commanded track jump (`playback_mechanics.playback.jumps[].kind:
  commanded`) is refused on CLV, which IEC 60857 and IEC 60856 say does not
  allow still pictures.
- The loss of tracking (`playback_mechanics.playback.jumps[].crossing_us`,
  `.residual_um`, `.open_loop` and `.start_up`) needs
  `disc_replicator.pit_width_um` and `optical_readout.adjacent_tracks:
  recorded`. A commanded one-track jump's crossing must fit the field
  blanking (20H + 1.5 µs NTSC, 25H + 12 µs PAL, ITU-R BT.1700); a residual, like
  `tracking_offset_um`, may be at most half the track pitch; each event
  must end before the playback does and before the next starts; with a
  focus path, the static focus error must lie within S11's focus limit
  ([S10](s10-playback-mechanics.md#loss-of-tracking)). Without these keys
  the resolved project writes none of them, nor `tracking_servo`.
- `player_front_end.spurs` and `rf_capture.spurs` are lists of lines
  (`frequency_hz` 1 kHz–19.9 MHz, `level_db` −140 to −10 against the noise
  keys' reference carrier, `phase_deg`), written to the resolved project
  only when set ([S12](s12-player-front-end.md), [S13](s13-rf-capture.md),
  "Spurs").
- `disc_replicator.defects.rot` adds laser rot to the disc defects. Its
  local noise key must stay within 20–100 dB and its carrier loss within
  0–40 dB from 55 to 145 mm. It is noise, so it cannot be combined with the
  diagnostic inverse equaliser. It is written to the resolved project only
  when set ([S9](s09-disc-replicator.md), "Laser rot").
- Each stage with a random process has its own `seed` (default 0), so
  turning one effect on or off does not change another's noise:
  `disc_replicator.seed` and `player_front_end.seed`.
- Implementation constants that are part of the model, such as the modelling
  rate `Fm`, are fixed in the code, listed as `fixed` in the register, and
  covered by `resolved.ld_creator_version`.

## Video standard

The mechanism is implemented ([PAL plan](../pal-parity-plan.md) Task 2.6):
the standard is read from the `.meta`, the defaults below are filled for
it, the tolerances that are fixed intervals or tables (S3–S5, the CLV
velocity, §4.19.1, the HFMI figure) are checked against it, and every
message cites it. PAL video runs are implemented
([PAL plan](../pal-parity-plan.md) Phase 3), with the checks that depend on
the model rather than a table: the §12.2.2 signal-to-noise prediction on
PAL's carrier, deviation and 5.5 MHz band, and the aperture corrector's
speeds. PAL analogue audio is implemented (Phase 4): `input.audio_pair`,
the A2–A4 blocks and `recording_signal_combiner.analogue_level_db` take the
IEC 60856 values below. PAL EFM is implemented (Phase 5):
`input.efm_path`, the `efm_signal_shaper` keys and
`recording_signal_combiner.efm_level_db` take the IEC 60856 values, which
equal IEC 60857's, and a PAL project that names both `input.audio_pair` and
`input.efm_path` is a validation error (IEC 60856 Amendment 2 §13.4; below).

- **The standard comes from the input.** It is the `.meta` preset of
  `input.video_path`: `NTSC` (IEC 60857) or `PAL` (IEC 60856). `PAL_M` and
  `SECAM` are rejected, and on PAL only the `CVBS_U10_4FSC` and
  `CVBS_S16_4FSC` encodings are accepted, since the others clip the
  §9.1.2 pilot burst ([S1](s01-cvbs-input.md#pal-iec-60856)). A project
  cannot override the standard: there is no key for it.
- **Omitted keys take the standard's ideal value.** Defaults, IEC
  tolerances and their citations are filled once the `.meta` has been
  read, so `--validate` reads the `.meta` before it checks stage values,
  and each message cites "IEC 60856" or "IEC 60857". The ranges (the
  values the model can compute) do not depend on the standard, except the
  frequencies of `group_delay_predistorter.delay_ns`.

The keys whose default, range or tolerance depends on the standard:

| Key | NTSC (IEC 60857) | PAL (IEC 60856) | Note |
|-----|------------------|-----------------|------|
| `group_delay_predistorter.enabled` | default `true`; `false` out of tolerance (§9.1.7) | the same (§9.1.6) | [S3](s03-group-delay-predistorter.md#pal-iec-60856) |
| `group_delay_predistorter.delay_ns` | default `[[0.5, 0], [2.0, -15], [3.0, -45], [3.58, -80], [4.0, -135], [4.2, -200]]`; range 0.5–4.2 MHz; tolerance ±15 ns at 2, 3, 3.58 MHz, ±30 at 4, ±50 at 4.2 (§9.1.7, Figure 8) | default `[[0.5, 0], [2.0, -10], [3.0, -35], [4.0, -85], [4.43, -135], [4.8, -200]]`; range 0.5–4.8 MHz; tolerance ±15 ns at 2, 3 MHz, ±20 at 4, 4.43, ±50 at 4.8 (§9.1.6, Figure 11) | [S3](s03-group-delay-predistorter.md#pal-iec-60856) |
| `video_pre_emphasis.t1_ns` | default 320; tolerance 312–328 (§9.2.4, Figure 9) | default 400; tolerance 392–408 (§9.2.4, Figure 12) | range 50–1000 on both; [S4](s04-video-pre-emphasis.md#pal-iec-60856) |
| `video_pre_emphasis.t2_ns` | default 120; tolerance 118–122 | default 100; tolerance 98–102 | range 20–500 on both |
| `fm_phase_modulator.blanking_hz` | default 8 100 000; tolerance 8 050 000–8 150 000 (§9.2.2) | default 7 100 000; tolerance 7 050 000–7 150 000 (§9.2.2) | range 6–10 MHz on both; [S5](s05-fm-phase-modulator.md#pal-iec-60856) |
| `fm_phase_modulator.deviation_hz` | sync tip → white (140 IRE); default 1 700 000; tolerance 1 665 000–1 735 000 (§9.2.3) | blanking → white (700 mV); default 800 000; tolerance 780 000–820 000 (§9.2.3) | the key's meaning follows the standard's §9.2.3 span; range 0.5–3 MHz on both |
| `audio_subcarrier_modulator.polarity` | default `positive`; `negative` out of tolerance with EFM (Amd 2 §13.5) | default `positive`; `negative` within tolerance (§8.2; no EFM with analogue audio) | [A4](a04-audio-subcarrier-modulator.md#pal-iec-60856) |
| `recording_signal_combiner.analogue_level_db` | default −30 with `input.efm_path` (Amd 2 §13.4), −26 without (§7.2.2); ±1 dB about the default | default −26, tolerance −27 to −25 (§7.2.2); never with EFM | [S6](s06-recording-signal-combiner.md#pal-iec-60856) |
| `disc_cutter.linear_velocity_m_s` | tolerance 10.1–11.4 (§4.7.2) | tolerance 8.4–9.5 (§4.7.2) | range 5–20 on both; [S8](s08-disc-cutter.md#pal-iec-60856) |
| `disc_cutter.start_radius_mm` | programme ends ≤ 145 mm (§4.12), frame rate 30000/1001 Hz in the CLV end radius | the same limit, frame rate 25 Hz | [S8](s08-disc-cutter.md#pal-iec-60856) |
| `disc_cutter.aperture_corrector_delay_ns` | default 33 (US 4,616,356) | default 37.65 (33 × 81/71, declared) | range 10–100 on both; the k < θ < 1 − k, k < ½ check uses the standard's speeds |
| `disc_replicator.noise_cnr_db` | predicted video SNR ≥ 30 dB at the run's slower end (§12.2.2): 8.1 MHz carrier, 1.214 MHz (100 IRE) signal, Figure 9 de-emphasis, 4.2 MHz band | the same limit (§12.2.2): 7.1 MHz carrier, 800 kHz (700 mV) signal, Figure 12 de-emphasis, 5.5 MHz band | the key's reference (802 pits/mm at 10.1 m/s, 30 kHz) is standard-neutral; [S9](s09-disc-replicator.md#pal-iec-60856) |
| `disc_replicator.pit_width_um`, `optical_readout.hfmi` | HFMI inside Amd 2 Figure 18 | inside Amd 2 Figure 19: the same limits | [S9](s09-disc-replicator.md#pal-iec-60856), [S11](s11-optical-readout.md#pal-iec-60856) |
| `playback_mechanics.eccentricity_um`, `.time_base.*` | §4.19.1: CAV 10 µs p-p at 55 mm, 4 µs at 145 mm (30 Hz); CLV 10 µs (30 / 10 Hz) | §4.19.1: CAV 12 µs p-p at 55 mm, 4.6 µs at 145 mm (25 Hz); CLV 12 µs (25 / 9 Hz) | §4.18.1's 160 µm on both; [S10](s10-playback-mechanics.md#pal-iec-60856) |
| `playback_mechanics.time_base.sinusoid.hz` | default 30 | default 25 | the §4.19.1 corner at 55 mm; range 0.1–2000 on both |
| `input.audio_pair` with `input.efm_path` | allowed | a validation error (below) | [S6](s06-recording-signal-combiner.md#pal-iec-60856) |

Every other key has the same default, range and tolerance on both
standards, under the corresponding IEC 60856 clause or figure:
`audio_pre_emphasis.t1_us` (75, 73.5–76.5; on PAL both sourced from
IEC 60856 Figure 5), `audio_subcarrier_modulator.deviation_khz_at_full_scale`
(§8.1), the `efm_signal_shaper` keys (IEC 60856 Amd 2 Figures 24 and 25,
the same plates), `recording_signal_combiner.efm_level_db` (−27, −28 to
−26; IEC 60856 Amd 2 §13.1.5, Figure 26), `disc_cutter.track_pitch_um`
(§4.15), the focus and tilt keys (§11.3.1, §11.3.2) and
`optical_readout.numerical_aperture` and `.rim_intensity` (§11.1.2,
§11.1.3). The `allow_out_of_tolerance` list is the same.

- **No analogue audio with EFM on PAL.** A PAL project that names both
  `input.audio_pair` and `input.efm_path` is a validation error, naming
  both keys and citing IEC 60856 Amendment 2 §13.4 ("The analogue audio
  subcarriers shall not be recorded"). It forbids a combination rather
  than setting a tolerance, so `allow_out_of_tolerance` cannot waive it,
  whatever it lists. So at most one of `analogue_level_db` and
  `efm_level_db` is valid on a PAL run.
- **The resolved project records the standard.** It writes
  `video_standard: "NTSC"` or `video_standard: "PAL"` in its `resolved:`
  block, beside `ld_creator_version`, as read from the `.meta`
  ([S14](s14-rf-sample-writer.md#pal-iec-60856)), and every omitted key at
  the default resolved for that standard, so a rerun from it gives the same
  bytes. A rerun whose input is of the other standard is an error. A
  top-level `video_standard` key is a validation error: the standard is
  output only. For an NTSC project this line is the only change to the
  resolved project (plan Task 2.6).

## Audio and EFM keys

The audio and EFM plan ([ntsc-audio-and-efm-plan.md](../ntsc-audio-and-efm-plan.md),
Task 1.6) adds these keys. The table gives the NTSC values; PAL's are in
[Video standard](#video-standard). They are parsed, validated and written to the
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

## Reserved keys

None. The impairment keys of `disc_cutter`, `disc_replicator`
(defects included), `playback_mechanics` (playback events included),
`optical_readout` and `player_front_end` are implemented and defined in
the published reference.

## Examples

- [examples/ideal-ntsc-cav.yaml](examples/ideal-ntsc-cav.yaml) and
  [examples/ideal-pal-cav.yaml](examples/ideal-pal-cav.yaml): the ideal CAV
  disc on each standard, with only the required blocks.
- [examples/all-keys.yaml](examples/all-keys.yaml): every key, at its default
  where it has one; the optional blocks without a default (pit geometry,
  surface noise, defects, the programme frames and the playback) are named
  in comments.

All three are validated by the functional test
`tests/functional/test_example_projects.cpp`.
