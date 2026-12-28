# ld-creator High-Level Design

Living design specification for ld-creator. Keep it aligned with the code
(AGENTS.md §9.5). Each section states whether it is **implemented** or
**designed**; designed sections describe intent, not available behaviour.

---

## 1. Purpose

ld-creator converts a CVBS recording and its associated media into the RF
signal a LaserVision player would recover from a disc mastered to
IEC 60856 (PAL) or IEC 60857 (NTSC).

It does this by modelling the life of a real disc as a pipeline of physical
stages: signal processing at the mastering facility, the laser beam
recorder, replication, the player's mechanics, optics and front end, and the
capture device (§3).

It is one stage of a known-truth measurement loop for ld-decode:

```
            truth                          RF                        decoded
videosynth ───────► ld-creator ─────────────────────► ld-decode ───────────► compare
 (CVBS, WAV, EFM)   (this repo)       (.ddd.flac)                    (CVBS, WAV, EFM)
     │                                                                          ▲
     └──────────────────────────────── truth ───────────────────────────────────┘
```

Because videosynth's output is exact and every ld-creator stage follows a
cited source, any difference between the truth and ld-decode's output is
attributable to the decode chain, or to a documented ld-creator modelling
choice (each recorded in the stage notes and the parameter register,
[../user/disc-model/](../user/disc-model/README.md)).

### 1.1 Scope and non-goals

In scope:

- The physical disc chain, from the video signal to the captured RF samples,
  stage by stage (§3).
- **Disc and RF-domain impairments**: effects of mastering, replication,
  disc mechanics, readout optics, the player front end and the capture
  device, each added as a separate, documented stage setting. Random
  effects (noise) are reproducible: they are seeded from the project.
  This includes **physical dropouts** (disc defects), which belong to
  ld-creator as an RF-domain impairment so that a decoder's RF dropout
  detection can be measured. S9 draws them in disc space, S9 and S11
  render them, and the run writes their truth (§2.3, §3.1).
- **Playback events**: where the player starts, and the track jumps of
  still, step, slow, fast and reverse play (commanded, CAV only) and of a
  player that skips or sticks (unintended, CAV or CLV), each an
  jump to the same disc angle on another track, instantaneous or across
  the tracks between; the loss of tracking (a crossing, an open tracking
  loop and the servo's settling) and the start-up (focus acquisition and the
  spindle's run-up). S10 resolves
  them into forward reads before the run; S11 reads across the jumps from
  the edges it holds, and the run writes the played sequence as a truth
  (§2.3; [S10](../user/disc-model/s10-playback-mechanics.md), "Playback
  events"). A run may hold the end of a lead-in and the start of a
  lead-out around its programme, with the clause 10 codes the input
  carries, so that a player can read across them.

Non-goals:

- Modelling a specific player's servo or tracking dynamics. Only their
  residual effects within the limits of IEC 60856/60857 §4 and §12 are in
  scope. A jump's crossing, an open tracking loop, the servo's settling,
  focus acquisition and the spindle's run-up are modelled generically:
  the crossing's and run-up's shapes are calibrated on real captures, the
  settling and focus acquisition are Model choices with stated bounds (S10,
  "Loss of tracking" and "Start-up"), and the round trip judges a decode
  of each (§6); scan and search across many tracks, and spin-down, are
  not.
- **CVBS-domain impairments.** These stay in videosynth, which puts them in
  the truth. Round-trip inputs do not use videosynth's `laserdisc.channel`
  impairments or its CVBS dropouts, so that disc effects come only from
  ld-creator.
- Decoding. ld-creator never demodulates RF (the analysis scripts in
  `scripts/` estimate frequency for verification only).

---

## 2. External interfaces

### 2.1 Project file — *implemented (loading and validation)*

A run is described by a **YAML project file**, as in videosynth. It holds
every input, every stage parameter, every seed and the output, so the
project file and the media it names determine the RF's samples exactly (§2.3). The
key-by-key reference is `docs/reference/project-file.md`; the design notes
behind it are in
[../user/disc-model/project-file-schema.md](../user/disc-model/project-file-schema.md).

Implemented in `src/project/`: the yaml-cpp parser (`project_parser.cpp`),
range, tolerance and allow-list checks (`project_validator.cpp`), path roots
and loading through an injected `ITextFileReader` (`project_loader.cpp`), and
the resolved-project writer (`resolved_project.cpp`, with `sha256.cpp`).
`src/pipeline/run_setup.cpp` checks a loaded project against its input
media (frame ranges, the programme area's §4.11, §4.12 and §4.14 radii,
the playback's fit to the run, resolved-project hashes, and the audio and
EFM inputs of §2.2).

The audio and EFM keys (`input.audio_pair`, `input.efm_path`, and the
`audio_pre_emphasis`, `audio_subcarrier_modulator`, `efm_signal_shaper` and
`recording_signal_combiner` blocks) are parsed, validated and written to the
resolved project. The analogue audio and EFM stages are implemented
(§3.3–§3.5), so a run with `input.audio_pair` or `input.efm_path` records
it; `run_setup` also scans the programme against the §8.1 limit and solves
S6's amplitudes for the levels.

- Each pipeline stage has its own block. An omitted block or key takes the
  stage's documented ideal value.
- `input`, `disc_cutter` and `output` are required. The standard gives ranges,
  not nominal values, for disc format, radius and pitch, so these have no
  default.
- Parsing is strict. Unknown keys and out-of-range values are errors. Values
  outside an IEC tolerance are errors unless their key path is listed in
  `allow_out_of_tolerance`.

### 2.2 Inputs — *implemented for NTSC and PAL composite video, analogue audio and EFM*

All inputs follow the CVBS file format specification
(`docs-tech/cvbs-file-format-specification/docs/index.md`).

| Input | File(s) | Source spec |
|-------|---------|-------------|
| Composite video | `<base>.cvbs` + `<base>.meta` (SQLite) | CVBS spec, "Video Data Format", "Metadata Schema" |
| Analogue audio | `<base>_audio_<pair>.wav` (48 kHz / 24-bit stereo), `audio_channel_pair` table | CVBS spec, "Audio Data" |
| EFM digital audio | `<base>.efm` (T3–T11 t-value stream) + `<base>.efm.meta` | CVBS spec, `extensions/efm-extension-format.md` |

- The video standard (PAL / NTSC) is taken from the `.meta` video standard
  preset; a project cannot set it (`video_standard` is an error), and the
  resolved project records it as `resolved.video_standard`.
  `src/cvbs_input/` reads the `.meta` (`cvbs_metadata.cpp`) and the samples
  (`cvbs_video_input.cpp`, S1). It detects NTSC and PAL composite at 4fsc
  with a time-base-stable signal state. PAL video is accepted in
  `CVBS_U10_4FSC` and `CVBS_S16_4FSC` only, which can store the IEC 60856
  §9.1.2 pilot burst below sync. The
  project's standard-dependent defaults and tolerances are
  applied once the `.meta` has been read (`--validate` included).
- PAL video, analogue audio and EFM input are implemented
  ([PAL plan](../user/pal-parity-plan.md)). The PAL preset's 4fsc is not line-locked: 709 379 samples per frame, 1135.0064 per
  line on average, with sample n at `t = (n + ½)/4fsc`. S1 reads
  blocks by sample count within a frame, not by line, on both standards.
  PAL levels are carried in mV
  (blanking 0, white 700, sync −300). A PAL WAV pair has exactly 1920
  samples per frame, and a PAL `.efm` exactly 294 EFM frames per frame. A
  PAL project names `input.audio_pair` or `input.efm_path`, never both
  (§3.4).
- The audio and EFM inputs are read, checked and recorded (A1, E1; §3.3,
  §3.4). `src/audio_input/` reads the WAV pair (RIFF or RF64) and checks
  it holds offset(N) samples for the video's N frames. `src/efm_input/`
  reads the `.efm.meta` index (`efm_index.cpp`), checks that it references
  the video's `cvbs_file_id` and frame count, and places the stream on the
  channel-bit clock with the E1 checks (`efm_input.cpp`). The setup reads
  the whole stream once for those checks.
- Video sample encodings: `CVBS_U10_4FSC`, `CVBS_U16_4FSC`, `CVBS_S16_4FSC` and
  `CVBS_TPG21_4FSC`. Values below sync tip (NTSC's LaserVision VBI burst,
  PAL's §9.1.2 pilot burst) are carried through. PAL accepts only
  `CVBS_U10_4FSC` and `CVBS_S16_4FSC`, which hold the pilot burst's trough;
  the other two would clip it and are refused.
- **Declared choice: 4fsc input only.** videosynth's high-rate `RAW_S16_*`
  presets are not accepted. S2 resamples 4fsc to the modelling rate within
  its stated bound (passband error below 0.01 dB, its share of the edge-time
  budget; S2 note), so a second input path would add nothing to the RF's
  accuracy, and it would double S1's tests and the truth's handling.
- Y/C (`.cvbsy`/`.cvbsc`) input is out of scope: a LaserDisc records composite.
- The EFM extension's t-value stream is the natural input to the EFM pulse
  generator — no CIRC or EFM *encoding* is needed in ld-creator; videosynth
  already produces the channel-bit-level t-values.
- One audio channel pair is chosen to be recorded. CVBS channel pairs are
  numbered 0–7, and the project names the pair (`input.audio_pair`). The
  pair's first interleaved channel (left) maps to analogue channel I, and
  its second (right) to channel II (IEC 60857 §8, IEC 60856 §8).
- The `.efm` is recorded only when the project names it (`input.efm_path`).
  Without either key the RF is unchanged.
- **Alignment with `input.first_frame`** (implemented in A1 and E1). The
  run's t = 0 is 0H of frame F = `first_frame`.
  - NTSC: WAV sample m is at (57/90)/4fsc + (m − 8008F/5)/48 kHz. A frame
    starts between audio samples unless F is a multiple of 5, and the exact
    time is kept. The run's samples are [⌈8008F/5⌉, ⌈8008(F + N)/5⌉)
    ([A1](../user/disc-model/a01-audio-input.md)).
  - PAL: WAV sample m is at (½)/4fsc + (m − 1920F)/48 kHz. Every frame
    starts on a sample, and the run's samples are [1920F, 1920(F + N))
    ([A1, PAL](../user/disc-model/a01-audio-input.md#pal-iec-60856)).
  - EFM channel bit 0 is at frame 0's first stored sample. Bits run at
    f_bit from there, and each stretch after a gap restarts at the F1 frame
    ⌊S_k/6⌋ of the first frame k with EFM
    ([E1](../user/disc-model/e01-efm-input.md)).

### 2.3 Outputs — *implemented*

| Output | Description |
|--------|-------------|
| `<name>.ddd.flac` (`output.format: ddd_flac`, the default) | The RF as the DomesdayDuplicator writes a capture: native FLAC, mono, 16 bits, compression level 8, STREAMINFO rate labelled 40 000 Hz (FLAC cannot state 40 MHz) and Vorbis comments giving the real rate. ld-decode reads it by its `.flac` ending |
| `<name>.s16` (`output.format: s16`) | The same words with no header: signed 16-bit little-endian mono RF at 40 MHz, ld-decode's default rate |
| `<name>.resolved.yaml` | The **resolved project**: every key with its effective value, the ld-creator version, and SHA-256 hashes of the input media, the RF file (`rf_sha256`) and the RF's samples (`rf_samples_sha256`) |
| `<name>.dropouts.meta` | With `disc_replicator.defects`, or a start-up whose focus path begins beyond the readout's focus limit (its no-signal samples): the dropout truth, in the CVBS dropout extension's schema (`dropout_run`, user_version 5), in the input's frames and 4fsc samples ([S9](../user/disc-model/s09-disc-replicator.md), Disc defects). Its SHA-256 is in the resolved project |
| `<name>.playback.json` | With `playback_mechanics.playback`: the playback truth, the forward reads with their recording-time offsets, the input fields read in playback order (whole or cut by a jump) and each splice with the frame, field and line on either side; with loss of tracking or a start-up, the disturbances (focus, no signal, run-up, crossing, open loop, settling) with their sample spans, and whether each field was read on track ([RF output](../../docs/reference/rf-output.md#the-playback-truth)). The dropout truth is then in the playback's frames, one row for every read of a dropout |
| `<name>.played.wav` | With a playback and analogue audio: the input's audio as played, the nearest input sample to the recording time read at each 48 kHz sample |
| `<name>.played.efm` | With a playback and EFM: the input's t-values as played, those of the runs wholly within each segment's channel bits, in playback order; the playback truth gives each segment's part |
| Diagnostic taps | Optional per-stage data declared in the project's `diagnostics:` block. They never change the RF |

With the default DomesdayDuplicator capture profile, each word is a 10-bit
ADC code *c* stored as (c − 512) × 64, as in a DomesdayDuplicator capture.
`output.rf_path` must end in its format's extension, since ld-decode picks
its reader by the name. `.lds` (10-bit packed) and `.ldf` (Ogg FLAC) are not
written.

**Reproducibility of the RF (D8b).** The samples are the run's result: the
resolved project's `rf_samples_sha256` is the SHA-256 of the words written
as `.s16`, in either format, and rerunning it reproduces them on any build
and thread count. The `.ddd.flac`'s bytes also depend on the FLAC encoder
(libFLAC, pinned through `flake.lock`; its vendor string is in the file) and
on the ld-creator build named in its `ENCODER` comment, so `rf_sha256`, the
file's hash, is reproduced by the same build only. libFLAC's output does not
depend on its thread count. The `.ddd.flac` is written as a stream: its
STREAMINFO states the run's sample count up front and leaves the MD5 unset.
On the round-trip baselines (100 frames each) it is 22.4–24.8 % of the
`.s16`'s size on NTSC and 21.1–23.9 % on PAL; a real DdD capture of an NTSC
disc side is 28 %.

The word mapping and both formats (`src/rf_sample_writer/`, S14), the resolved-project
text (`src/project/resolved_project.cpp`) and the tap formats
(`src/diagnostics/tap_writer.cpp`, documented in
`docs/reference/diagnostic-taps.md`) are implemented. A run with
`output.mode: carrier_diagnostic` writes all three
(`src/pipeline/carrier_diagnostic_run.cpp`): S1–S6 (with A1–A4 or E1–E2 when the
run has analogue audio or EFM), then the pre-limiter sum `cos φ − s` rendered at
40 MHz through the S13 quantiser and S14. Its resolved project
is marked as not a disc. A disc run (`output.mode: disc`,
`src/pipeline/disc_run.cpp`) runs S1–S14 and can write every tap. Both runs
share the chain plumbing in `include/ld_creator/pipeline/run_chain.h` and
give the same number of samples: every n with n / 40 MHz before the end of
the last frame, or with a playback, before the end of its last field.

**Host independence.** The same project and media are to give the same RF samples
on every host. Two rules serve this in the model's code: `ld_creator_core`
is compiled with `-ffp-contract=off`, so no compiler fuses a multiply and an
add into one rounding; and every transcendental function that reaches the
RF (sine, cosine, exp, log, erf, arctan, arccos) comes from
`src/dsp/portable_math.cpp`, built from + − × ÷ and rounding only, not from
the C library, whose last bit differs between implementations. Complex
arithmetic uses `dsp/complex_value.h` rather than `std::complex`, whose
multiplication and division differ between standard libraries, and the
FFT that designs the capture filter (`dsp/fft.h`) takes its twiddles from
the same functions. `std::sqrt` is correctly rounded by IEEE 754 and is used
directly.

### 2.4 Command line — *implemented*

`src/main.cpp`, `src/cli/command_line.cpp`. Options: `--project`,
`--validate`, `--output-root`, `--threads`, `--log-level`, `--log-file`,
`--help`, `--version`, matching videosynth. No command-line option may change
the output. User reference: `docs/reference/cli-options.md`.

A run loads and checks the project and its input; with `--validate` it then
exits successfully. Without it, the project is run: a disc project through
every stage to the RF file, a carrier-diagnostic project to the sum before
the limiter (§2.3).

---

## 3. Signal model — *implemented for NTSC and PAL video, analogue audio and EFM on the ideal disc, with disc impairments, a time-base spectrum, noise, crosstalk and disc defects*

### 3.1 Pipeline

Each stage consumes one documented data representation and produces the
next. Each has a stage note under
[../user/disc-model/](../user/disc-model/README.md) that cites the source of
every equation and value, and a row in the parameter register for every
parameter.

| # | Stage (module) | Physical process | NTSC | PAL |
|---|----------------|------------------|------|-----|
| S1 | `cvbs_input` | Programme source: CVBS to IRE (NTSC) or mV (PAL) at 4fsc | implemented | implemented |
| S2 | `video_rate_converter` | Resampling to the modelling rate Fm = 6 × 4fsc (NTSC 85.909 MHz, PAL 106.407 MHz) | implemented | implemented |
| S3 | `group_delay_predistorter` | Group-delay pre-distortion (NTSC §9.1.7, PAL §9.1.6) | implemented | implemented |
| S4 | `video_pre_emphasis` | §9.2.4 pre-emphasis | implemented | implemented |
| S5 | `fm_phase_modulator` | §9.2 FM: carrier phase | implemented | implemented |
| A1 | `audio_input` | Programme sound: WAV pair to channels I and II at 48 kHz | implemented | implemented |
| A2 | `audio_compressor` | §8.4 and Appendix B CX compression (optional; off by default) | implemented | implemented |
| A3 | `audio_pre_emphasis` | §8.3 pre-emphasis, 1 + jωt₁, t₁ = 75 µs | implemented | implemented |
| A4 | `audio_subcarrier_modulator` | §8 FM subcarriers (NTSC 146.25 fH and 178.75 fH, PAL 43.75 fH and 68.25 fH) | implemented | implemented |
| E1 | `efm_input` | EFM t-values to runs on the 4.3218 Mbit/s grid | implemented | implemented |
| E2 | `efm_signal_shaper` | Amd 2 §13.1.2–§13.1.4 low-pass and high-pass and pre-emphasis (NTSC Figures 23–24, PAL Figures 24–25) | implemented | implemented |
| S6 | `recording_signal_combiner` | §7.2.1 / Amd 2 §13.1.5 PWM of audio and EFM (video only: pass-through) | implemented | implemented: pass-through, the subcarriers at −26 dB, or the EFM alone at −27 dB; never both (Amd 2 §13.4) |
| S7 | `recording_limiter` | Binary cut: pit-edge times at cos φ = s | implemented | implemented |
| S8 | `disc_cutter` | Laser beam recorder: time → track position (§4.7, §4.15); cutting exposure; aperture corrector | implemented (perfect step; Gaussian-spot exposure; US 4,616,356 aperture corrector) | implemented |
| S9 | `disc_replicator` | Master → stamper → pressed disc | implemented (exact copy; optional pit cross-section, surface noise, disc defects and laser rot) | implemented |
| S10 | `playback_mechanics` | Spindle and tracking: playback time → track position; focus and tilt | implemented (locked; eccentricity, a time-base error with a sinusoid, rotation harmonics, servo wander and a speed offset and drift, static focus error, tilt and tracking offset; playback events: a start at any field or angle and track jumps; loss of tracking: crossings, an open loop and settling; a start-up with focus acquisition and run-up) | implemented |
| S11 | `optical_readout` | §11.1 reference optics: pits → photocurrent | implemented (linear model; phase-pit model with pit geometry; aberrated pupil; pit cross-section; crosstalk; surface noise; disc defects' reflectivity loss; a time-varying cross-track offset read about the nearest track, blended between nodes, and no signal beyond the focus limit) | implemented |
| S12 | `player_front_end` | Photodiode, preamplifier (§11.2); diagnostic MTF equaliser | implemented (with detector noise, the `bbc_vlp830` profile and measured clock spurs) | implemented |
| S13 | `rf_capture` | Capture device (DomesdayDuplicator by default) | implemented (with the capture's own spurs) | implemented |
| S14 | `rf_sample_writer` | `.ddd.flac` or `.s16`, and resolved project | implemented | implemented |

The pipeline is one pipeline for both standards. PAL is a set of values and
exact ratios that the same stages take from the run-time standard timing
object (§4, implemented), not a copy of the stages: every stage is built
from the run's `StandardTiming`, and derives its exact ratios (S2's phases,
A3's positions, A4's subcarrier ratios, E2's grid, the readout and capture
ratios) from it when it is built. The NTSC runs are byte-identical to those
of the compile-time constants the object replaced
(`scripts/regression_hashes.py`). The PAL column is in each stage note's "PAL
(IEC 60856)" section and the [PAL plan](../user/pal-parity-plan.md): the
video stages are implemented (Phase 3), and so are the analogue audio
(A1–A4 and S6 with the subcarriers; Phase 4) and the EFM (E1, E2, S6's
EFM level and its PAL exclusivity rule; Phase 5). A PAL run is video only,
video with analogue audio, or video with EFM. The standard is read from the
`.meta` preset and recorded in the resolved project as
`resolved.video_standard`; a project cannot set it.

The A and E stages are two source branches that feed S6, numbered apart so
that S1–S14 keep their numbers
([plan](../user/ntsc-audio-and-efm-plan.md), "Pipeline additions").

Each stage has an `I`-prefixed streaming interface
(`include/ld_creator/pipeline/stage_interfaces.h`) over the typed D1–D10
blocks (`sampled_signal.h`, `pit_edges.h`). A stage's output depends only
on the concatenation of its input, never on the block split.
`block_chain.h` connects stages, optionally across `ThreadedHandoff`
thread boundaries that preserve order, so the output is identical for any
block size and thread count (unit tested with fake stages).

Pit edges are carried as exact event lists from S7 to S10, and the readout
(S11) turns them back into a waveform at an 80 MHz readout rate, above twice
the optical cut-off at every radius. With every stage at its ideal setting,
the pipeline describes a disc nominal in every IEC parameter, read by the
IEC §11 reference system and captured by a noiseless DomesdayDuplicator.

By default every stage runs at its ideal setting. The deterministic
impairments (plan Phase 8) are settings of the stages they belong to. Each
is off until its keys are set, and with all of them off the RF is
byte-identical to the ideal disc's. The impairments are:

- S8: the cutting exposure, and the recorder's aperture corrector
  (`disc_cutter.aperture_corrector: cosine`, US 4,616,356; its delay
  defaults to 33 ns on NTSC and 37.65 ns on PAL, the same phase at the
  blanking carrier). It is defined for the video FM alone, so a run with
  analogue audio or EFM that sets it is a validation error;
- S9: the pit cross-section, which S11 reads;
- S10: eccentricity, the time-base spectrum (`playback_mechanics.time_base`:
  a sinusoid, harmonics of the rotation rate linear in radius, servo
  wander, a speed offset and drift; [S10 note](../user/disc-model/s10-playback-mechanics.md),
  "Time-base spectrum"), focus error and tilt, the last two read by S11.
  The validator weights the whole time-base spectrum by §4.19.1 (§3.5).

The noise and crosstalk (plan Phase 9) follow the same rule:

- S9: the disc's surface noise, rendered by S11 through the spot;
- S10: a static tracking offset, read by S11;
- S11: the neighbouring tracks (crosstalk), read through the spot's tails;
- S12: detector noise and the `bbc_vlp830` player profile.

Disc defects (`disc_replicator.defects`, [S9](../user/disc-model/s09-disc-replicator.md)
and [S11](../user/disc-model/s11-optical-readout.md) notes, "Disc defects")
follow it too:

- S9: the defect map, drawn in fixed polar cells of the disc from the
  `seed` by a counter-based generator, so it belongs to the disc and not
  to the run, and the crossings of each line of the spiral; a modulation
  loss removes the edges in its crossing (`DefectReplicator`);
- S10: reads each crossing at the playback time its trajectory gives, so
  eccentricity and time-base error move the dropout as they move the pits;
- S11: a reflectivity loss scales each line read by g = Π(1 − δ·w), in
  every readout model; surface noise is scaled with it, S12's detector
  noise is not.

The disc run writes the dropout truth from the crossings' cutting times
(`src/pipeline/dropout_truth.cpp`) and logs the defects met, the longest
dropout and the share of the run in dropout. The validator bounds the
longest dropout the keys allow at §12.2.1's 100 µs.

Random values come from a counter-based generator addressed by the noise
grid index (S11) or the readout sample index (S12), seeded from each
stage's `seed` key, so they do not depend on block size, thread count or
host, and turning one effect on does not change another's noise. A run
with crosstalk or surface noise uses `MultiTrackOpticalReadout`, which
renders the followed track, its neighbours (found on the spiral through
`CuttingTrajectory::NeighbourArcLength`) and the noise; S12 wraps the
reference preamplifier or equaliser in `ProfiledFrontEnd`. With none of
them set, the original stages run and the ideal disc's RF is unchanged.

With pit geometry S11 reads the pits by scalar diffraction from phase pits
(plan Task 10.1, `PhasePitOpticalReadout`): the bilinear term is a sum of
coherent systems whose kernels come from an eigen-decomposition of the
pupil overlap (`dsp/hermitian_eigen.h`), and the followed track and its
neighbours are read as one phase object. Each of its samples depends only
on the stored edges, so it shares the samples over the run's worker
threads (`dsp/parallel_for.h`); the RF does not depend on their number.
`optical_readout.model: linear` keeps the linear model.

S11 passes its D7 input on with D8 in a `ReadoutBlock`, because S12's
diagnostic equaliser recomputes the RF from the edges; that keeps the two
streams on one thread boundary.

### 3.2 Video path

S1 → S5. Parameters per standard:

| Parameter | PAL (IEC 60856) | NTSC (IEC 60857) |
|-----------|-----------------|------------------|
| Modulation | FM, positive (§9.2.1) | FM, positive (§9.2.1) |
| Blanking-level carrier | 7.1 MHz ± 50 kHz (§9.2.2) | 8.1 MHz ± 50 kHz (§9.2.2) |
| Deviation | Blanking → +100 % white: 800 ± 20 kHz (§9.2.3) | Sync tip (−40 IRE) → white (+100 IRE): 1.7 MHz ± 35 kHz (§9.2.3) |
| Pre-emphasis | §9.2.4, Figure 12: (1 + jωt₁)/(1 + jωt₂), t₁ = 400 ± 8 ns, t₂ = 100 ± 2 ns | §9.2.4, Figure 9: (1 + jωt₁)/(1 + jωt₂), t₁ = 320 ± 8 ns, t₂ = 120 ± 2 ns |
| Group-delay pre-distortion | §9.1.6, Figure 11 (0.5–4.8 MHz) | §9.1.7, Figure 8 (0.5–4.2 MHz) |
| Pilot burst | 3.75 MHz (240 fH) on sync level, 6/7 of blanking-to-white p-p (§9.1.2) — carried in the CVBS input | — |
| Level unit | mV: blanking 0, white 700, sync −300 | IRE: blanking 0, white 100, sync −40 |
| 4fsc sampling | 17 734 475 Hz, 709 379 per frame, not line-locked | 14 318 181.8 Hz, 910 per line |
| Modelling rate Fm | 6 × 4fsc = 106 406 850 Hz | 6 × 4fsc = 945/11 MHz |
| Video band (S3 flat band, S9/S11 SNR) | 5.5 MHz (System I) | 4.2 MHz (SMPTE 170M) |

The NTSC values and their derivations are in the S3–S5 notes, and the PAL
values in their PAL sections; the constants of both standards are tabulated
in [../user/disc-model/README.md](../user/disc-model/README.md#standards). Their
discrete realisations, at the modelling rate Fm = 24 fsc, are chosen in the
S2–S5 notes:

- S2: Kaiser-windowed sinc interpolator, 40 taps per output sample.
- S3: a least-squares FIR at 4fsc spacing (NTSC 48 taps, PAL 58, both
  spanning about 3.2 µs), fitted when the stage is
  built to a monotone cubic through the `delay_ns` table; its bulk delay is
  removed exactly.
- S4: the bilinear transform, with DC gain exactly 1.
- S5: a 6-point integration rule and a phase accumulated in whole cycles
  plus a fraction. D3 carries φ and f, which define a cubic Hermite
  interpolant of φ between samples; its error is what sets Fm (S2 note).

The carrier diagnostic (`src/carrier_diagnostic/`) renders `cos φ` at the
capture rate from that interpolant, quantised by S13's rule. It is not a
disc, and exists to place a fault before or after S7.

### 3.3 Analogue audio path — *implemented (NTSC and PAL)*

```
WAV (48 kHz) → A1 → A2 CX (optional, Appendix B) → A3 pre-emphasis (§8.3) → A4 FM subcarriers at Fm → PWM in S6
```

The stage notes are
[A1](../user/disc-model/a01-audio-input.md)–[A4](../user/disc-model/a04-audio-subcarrier-modulator.md).
A3 needs no discrete filter. The phase is the integral of the deviation,
∝ X + t₁·x, where X is the integral of the WAV's band-limited interpolant,
taken as an exact integer prefix sum plus a windowed-sinc kernel's
integral. A4 forms the carrier term in integer arithmetic, since
f_I/Fm = 3/112 and f_II/Fm = 11/336 exactly on NTSC (on PAL,
109 375/17 025 096 and 56 875/5 675 032). A2's constants are the same on
both standards (IEC 60856 Appendix B is IEC 60857's). A2, when enabled, is the
Appendix B feedback compressor: y = x/V_c, with V_c from a control path
(high-pass, rectifier with a knee, fast block, common capacitor with slow
blocks and integrator, attack compensator) fed by y and stepped 8 times
per 48 kHz sample. It starts at rest at WAV sample 0, so it reads the WAV
from the start ([A2](../user/disc-model/a02-audio-compressor.md)). The
chain is implemented (`src/audio_input/`, `src/audio_compressor/`,
`src/audio_pre_emphasis/`, `src/audio_subcarrier_modulator/`, assembled
by `src/pipeline/audio_chain.cpp`). It runs inside S6, which pulls the
subcarrier phases for each D3 block.

The subcarriers are in the same pits as the video carrier, so a disc
defect (§3.1) removes or dims them with it: a dropout's effect on the
audio follows from the RF, with nothing added to this chain. The same holds
for the time-base error (S10): its wander and harmonics move the subcarriers
in playback time with the video, as wow and flutter, and nothing is added
here.

| Parameter | PAL (IEC 60856 §8) | NTSC (IEC 60857 §8) |
|-----------|--------------------|---------------------|
| Channel I | 43.75 fH = 683 593.75 Hz | 146.25 fH = 2 301 136.36… Hz |
| Channel II | 68.25 fH = 1 066 406.25 Hz | 178.75 fH = 2 812 500 Hz (exact) |
| Deviation | ±100 kHz at 100 %, peak < ±150 kHz (§8.1); 100 % is digital full scale at low frequency; a peak beyond ±150 kHz is a validation error, never clipped | same (decision 1) |
| Pre-emphasis | 1 + jωt₁, t₁ = 75 ± 1.5 µs (Figure 5) | 1 + jωt₁, t₁ = 75 ± 1.5 µs (Figure 5) |
| Polarity | positive or negative, both the same (§8.2) | same; positive with EFM (Amd 2 §13.5) |
| Subcarrier level | −26 ± 1 dB re unmodulated main carrier (§7.2.2) | −26 ± 1 dB (§7.2.2); −30 ± 1 dB on a disc with EFM (Amendment 2 §13.4) |

- Subcarrier frequencies are derived from fH (line-locked), not rounded
  constants. IEC 60857 §8 rounds the NTSC values to "2 301 136 Hz" and
  "2 812 499 Hz (nominal)". The second is a rounding error: with
  fH = 4.5 MHz / 286, 178.75 fH is exactly 2 812 500 Hz.

### 3.4 EFM path — *implemented (NTSC and PAL)*

```
.efm t-values → E1 runs at 4 321 800 bit/s → E2 low-pass + high-pass + pre-emphasis (Amendment 2 §13.1) → PWM in S6
```

- E1 ([note](../user/disc-model/e01-efm-input.md)) places each run from the
  stream's datum and the run lengths before it, and checks each frame's
  t-value sum against its channel-bit span (the timing contract with
  videosynth).
- Filters per IEC 60857 Amendment 2 §13.1.2–§13.1.4 (IEC 60856 Amendment 2
  §13.1.2–§13.1.4 and Figures 24–25 on PAL, the same values; low-pass −3 dB at
  1.75 MHz, < −50 dB above 2.3 MHz, with specified group-delay
  pre-distortion) and Figure 24 (PAL Figure 25): high-pass t₁ = 75 µs, and a falling
  shelf (1 + jωt₃)/(1 + jωt₂) with t₂ = 5 µs and t₃ = 318 ns. E2
  ([note](../user/disc-model/e02-efm-signal-shaper.md)) derives the
  low-pass from the Figure 23 (PAL Figure 24) netlist: a 7th-order elliptic ladder, a
  bridged-T amplitude equaliser and six all-pass sections. The table's
  ω = 1 is 1.7302 MHz, which puts the whole filter's −3 dB at
  F_c = 1.75 MHz. The cascade factorises (each all-pass section is
  constant-resistance), so H_E is a sum of 23 simple partial fractions.
  E2 propagates its 13 modes exactly between events, the NRZ changes and
  the Fm samples, which all lie on a 1/(18 865·Fm) grid on NTSC (PAL's is below). Its filters start
  at rest 40 slowest time constants (3 ms) before the run, from the EFM
  before the run's first frame. It outputs e and e′ at Fm and each
  transition with its value and one-sided slopes.
- **PAL: analogue audio or EFM, never both.** The EFM occupies the band below
  about 1.75 MHz, which holds the PAL subcarriers (0.68 and 1.07 MHz). On a
  PAL disc with EFM "the analogue audio subcarriers shall not be recorded"
  (IEC 60856 Amendment 2 §13.4; programme status code mode 2, Appendix C).
  A PAL project with both `input.audio_pair` and `input.efm_path` is a
  validation error that `allow_out_of_tolerance` cannot waive
  (implemented). NTSC records both, the analogue at −30 dB.
- Channel-bit clock relationship to video: the EFM clock is locked to fH.
  Amendment 2 §13.2 sets the audio sample rate to Fs = 7007/2500 fH for NTSC
  and 1764/625 fH for PAL, both exactly 44 100 Hz. The channel-bit rate is
  98 Fs = 4 321 800 bit/s, which is (343 343/1 250) fH for NTSC. EFM frames
  do not align with video frames: NTSC has 245.245 EFM frames per video
  frame, so the pattern repeats every 200 video frames (49 049 EFM frames).
  PAL has exactly 294 EFM frames (172 872 channel bits) per video frame, and
  E2's event grid becomes Fm/f_bit = 709 379/28 812, a 1/(28 812·Fm)
  grid with the datum 3 Fm samples after 0H (implemented).
  The frame index in `.efm.meta` assigns t-values to video frames. Each
  run's position follows from the bit clock and the run lengths before it
  ([plan](../user/ntsc-audio-and-efm-plan.md), Task 1.4).

### 3.5 Pulse-width combination

Audio and EFM shift the zero crossings of the limited FM carrier
(symmetrical double-edge PWM, §7.2.1) rather than being summed linearly into
the RF. S6 forms a slice level *s*(t) from them, and S7 places pit edges where
`cos φ(t) = s(t)`. With video only, *s* ≡ 0.

The recorder sums the signals before its limiter (Amendment 2 Figure 22), so
the slice level is the negated sum of the other signals:

```
s(t) = −[ a_A·(cos θ_I(t) + cos θ_II(t)) + a_E·e(t) ]
```

The pit waveform is exactly
b = −(2/π)·arcsin s + Σ (4/(nπ))·sin(n·arccos s)·cos nφ
([S6](../user/disc-model/s06-recording-signal-combiner.md)). From it:

- a_A = 0.099367 for −26 dB, and 0.063025 for −30 dB before the EFM's
  correction, checked against a numerical pit-train spectrum to 10⁻⁴ dB;
- with EFM, a_A and a_E are solved together on committed statistics of a
  reference digital-silence stream: 0.059260 and 1.836891 for −30 dB and
  −27 dB. On the cut pit pattern of that stream these read −30.0006 dB and
  −27.016 dB (Figure 25's 30 kHz bandwidth; PAL Figure 26).

On PAL only one of the two terms is present: a_A alone for −26 dB
(§7.2.2; implemented), the NTSC solve, since the closed form holds no
frequency, which reads −26.000000 dB on PAL's cut pit pattern; or a_E alone
for −27 dB (Amendment 2 §13.1.5; implemented), 1.835808, solved on the
statistics of PAL's own digital-silence reference stream, which reads
−27.015 dB on its cut pit pattern
([S6](../user/disc-model/s06-recording-signal-combiner.md#pal-iec-60856)).

The levels are measured on the cut pit pattern (D4). With an audio or EFM
source, S7 solves φ = 2πk ± arccos s on each branch.

**Declared choice: the EFM level in rms power.** Amendment 2 Figure 25
(PAL Figure 26) sets the EFM level in a 30 kHz bandwidth without stating
the detector, and no source states it. S6 reads it in rms power. Immink,
Hoogendijk & Kahlman's "approximately −22 dB" before the limiter lies
nearer the rms reading (−21.5 dB) than a peak or quasi-peak one (−23.7 to
−24.0 dB); a peak detector would record the EFM 2.2–2.5 dB lower
([S6 note](../user/disc-model/s06-recording-signal-combiner.md); outliers
register, accepted deviations).

Their realisations, from the S6–S8 notes:

- S6: the pass-through for video only; with analogue audio or EFM,
  `SliceLevelCombiner` pulls A4's subcarrier phases and E2's e for each D3
  block and sets *s* and *s′*, and a slice break at each EFM transition,
  with a_A and a_E solved by run setup. A1
  (with 21 samples of the file's context on each side of the run), A3 (the
  1 + jωt₁ pre-emphasis by a tabulated windowed-sinc kernel, with the phase
  integral in closed form) and A4 (exact line-locked carrier terms) run on
  S6's thread, in step with the video (`src/pipeline/audio_chain.cpp`), as
  do E1 and E2.
- S7: each crossing φ = (k + ½)π is solved on the S5 Hermite interpolant by
  Newton's method inside the interval's bracket, with a bisection fallback.
  Where *s* or *s′* is non-zero, edge k is φ = kπ + arccos(±s), solved on
  the Hermite interpolants of φ and *s* in the same way; an interval that
  holds a slice break interpolates *s* in two pieces. The stage checks
  that the interpolant is monotone in every interval. Where it cannot show
  |s′|/√(1 − s²) < φ′ on an interval, near the carrier's peak, it cuts that
  interval from the sign of cos φ − s, split at that function's turns:
  there a pit or land may vanish where |s| passes 1, and its neighbours
  merge, as a real recorder cuts them (decided with the user). S6 does not
  limit *s* at run time; the run summary counts the vanished pits and
  lands.
- S8: closed-form CAV and CLV spirals (`CuttingTrajectory`), which the
  project validator also uses for the §4.12 end-radius check. With
  `exposure_model: gaussian_spot`, each pit edge is the crossing of a
  Gaussian spot's exposure with the resist threshold. Φ is tabulated over
  ±8σ, and each crossing is solved by Newton's method in its bracket, once
  every laser edge that can reach it is known.

The stages after the cut, from the S9–S14 notes:

- S9: an exact copy of the edges. Its optional pit cross-section (width,
  depth, wall slope) is applied by S11. With defects, `DefectReplicator`
  removes the edges inside each modulation loss's crossing, and the
  defect map's crossings pass to S11 and to the dropout truth.
- S10: the spot follows the cutting trajectory (`ISpotTrajectory`,
  `LockedSpotTrajectory`), or `ImpairedSpotTrajectory` with eccentricity (the
  exact arc offset of an off-centre track) and a time-base error summed into
  t′(τ): a sinusoid, harmonics of the rotation rate whose amplitude is linear
  in radius, 64 wander lines with a power-law density (`WanderLines`,
  `time_base_spectrum.h`) and a speed offset and drift. The validator weights
  the whole spectrum by §4.19.1: the deterministic components add linearly,
  the wander counts as 2√2 times its weighted rms, and the speed offset and
  drift are not counted. The arc-length watermark becomes a playback-time watermark through the
  trajectory's inverse (Newton's method for the impaired trajectory). The
  `playback_mechanics` tap writes each edge's playback time.
  With `playback_mechanics.playback`, `PlaybackSchedule` resolves the start
  and the track jumps into forward reads, each with its recording-time
  offset (CAV: whole revolutions; CLV: the same angle n pitches out), and
  `ScheduledSpotTrajectory` joins one trajectory per read. S10 passes on
  only the edges of the arc intervals the schedule reads, and the arc
  watermark beside the time; the S11 renderers hold every edge from the
  lowest arc still to be read, each with the level after it, so they find
  their window again after a jump, and render at most 2²¹ samples a call,
  draining the rest (`IBlockStage::Drain`). The validator bounds the held
  edges at 4 GB ([S11 note](../user/disc-model/s11-optical-readout.md),
  "Playback events").
  **Declared choice: the limits between 55 and 145 mm.** IEC 60856 and
  IEC 60857 state the §4.19.1 time-base limit, its roll-off corner on CLV,
  and the §11.3.2 depth of focus at those two radii only. Between them the
  validator interpolates each linearly in radius, and holds it beyond; no
  source gives the curve, and the choice matters only between the radii
  ([S10 note](../user/disc-model/s10-playback-mechanics.md)).
- S11: `EdgeSumRenderer` sums, at each 80 MHz sample, the edge response of
  every pit edge within ±20 µm of the spot, from a table at 5 nm
  (`dsp/edge_response_table.h`). The kernel is the line-spread function,
  tapered beyond ±10 µm; the far field of the kernel is replaced by the
  pattern's mean, which the FM pit pattern makes exact to within 1.1e-4 of
  the transfer function (S11 note). Outside the recorded area the pattern
  is its mean. With pit geometry, `PhasePitRenderer` sums at each sample
  the edge responses of the linear kernel and of each kept mode's kernel
  (one table per track, ±10 µm), and forms
  1 + 2·Re[c·linear] + |c|²·Σ|mode|² (S11 note, "Phase-pit readout").
  With defects, `DefectReflectivity` scales each line read by
  g = Π(1 − δ·w), the defect's indicator smoothed by the spot's
  line-spread (or by the beam's footprint for a defocused defect); between
  lines the neighbour term is scaled by √(g₀·g_k) (S11 note, "Disc
  defects").
- S12: `none` passes D8; `inverse` renders the same edges with a
  Kaiser-windowed band-limited step, flat to 1e-6 up to 0.843·fc.
- S13: the DomesdayDuplicator's AC coupling and amplifier shelf as
  bilinear first-order sections, and its amplifier bandwidth and LC
  anti-alias filter (topology from the board's netlist, effective component
  values fitted to the measured board) as a 757-tap FIR designed by inverse
  FFT of the circuit's response; or the `ideal` profile's Kaiser low-pass.
  The level is measured in a first pass over the run, without the disc's
  defects: the captured RF's peak-to-peak is scaled to 75 % of the
  converter's range, as the DdD guide sets a capture up. The converter takes every second 80 MHz
  sample.
  **Declared choice: an ideal capture.** The capture has no ADC noise, DNL
  or INL, clock interference, amplifier noise, oscillator offset or PLL
  jitter. The ADS825's datasheet figures and the oscillator's approximate
  ±50 ppm are recorded in the [S13 note](../user/disc-model/s13-rf-capture.md);
  no board was available to measure, so there is nothing to fit them to
  (outliers register, accepted deviations).

### 3.6 Run time

A disc run is two passes of the pipeline: the capture-level pass and the
output pass (§3.5). Each stage runs on its own thread (`block_chain.h`).
The per-sample sums of S11 and S13 are spread over the run's worker
threads (`--threads`, default every hardware thread) as well, and so is
S12's FIR when a player profile is set (`dsp/parallel_for.h`):

- S8's crossings with `gaussian_spot`: the laser edges whose
  neighbourhood is known are resolved together, each in the window of
  laser edges and the laser state its serial turn would see, and emitted
  in order;
- S11's renderers (edge sum, multi-track and phase-pit);
- the spot's position at each readout sample (`SpotSamples`), which costs
  O(H + W) with a time-base spectrum;
- S12's FIR and its detector noise;
- S13's capture filter.

Each sample is summed in the same order as on one thread, so the RF, taps
and resolved project do not depend on the thread count. Both hash checks
(`scripts/regression_hashes.py`) are unchanged by this.

Ten frames from frame 50 at 55 mm, measured on a 16-core, 32-thread
Ryzen 9 9950X with the default `--threads`. The first column is the same
run with S11's spot positions, edge sum and multi-track sums, S12's FIR and
S13's filter each on one thread:

| Run | Serial sums (s) | Shared sums (s) | CPU (s) |
|-----|---------------:|-------------------:|--------:|
| NTSC CAV, ideal disc | 10.8 | 2.7 | 33 |
| NTSC CLV | 10.9 | 2.7 | 33 |
| NTSC CAV, disc defects | 11.0 | 2.6 | 31 |
| NTSC CAV, time-base spectrum | 42.6 | 4.6 | 83 |
| NTSC CAV, crosstalk, surface noise, `bbc_vlp830` | 50.6 | 7.9 | 122 |
| NTSC CAV, phase-pit readout | 8.4 | 4.9 | 97 |
| PAL CAV, ideal disc | 13.3 | 3.1 | 39 |
| PAL CLV | 13.4 | 3.2 | 39 |
| PAL CAV, phase-pit readout | 10.1 | 6.3 | 120 |

The phase-pit readout shares its samples in both columns. S8's crossings
are shared in every run of that table, and matter only with
`gaussian_spot`. On the same ten frames, with S11–S13 shared:

| Run | S8 on one thread (s) | S8 shared (s) | CPU (s) |
|-----|---------------------:|--------------:|--------:|
| NTSC CAV, Gaussian cutting spot | 10.8 | 3.3 | 51 |
| NTSC CAV, Gaussian spot and aperture corrector | 111.8 | 7.5 | 167 |

The share of CPU time by stage, from `perf` samples attributed by thread, is:

| Run | S11 | S13 | S5 | S3 | S7 | Rest |
|-----|----:|----:|---:|---:|---:|-----:|
| NTSC CAV, ideal disc | 48 % | 17 % | 16 % | 7 % | 7 % | 5 % |
| NTSC CAV, phase-pit readout | 67 % | 15 % | 7 % | 3 % | 4 % | 4 % |
| PAL CAV, ideal disc | 53 % | 15 % | 16 % | 7 % | 6 % | 3 % |

With S11 and S13 spread over the threads, the single-threaded stages bound
a run without a phase-pit readout. In each pass of the NTSC ideal disc:

- S5's thread is busy 79 % of the time;
- S7's thread is busy 57 %;
- S3's thread is busy 50 %.

---

## 4. Module layout

Every module is implemented (✔) for NTSC and PAL. PAL adds no module: `standards`
holds a run-time timing object for both standards
([PAL plan](../user/pal-parity-plan.md) Phase 2).

| Module | Directory | Responsibility |
|--------|-----------|----------------|
| ✔ cli | `src/cli/`, `include/ld_creator/cli/` | Command-line parsing and usage text |
| ✔ project | `src/project/` | Project YAML loading, validation, ideal defaults, resolved-project writing |
| ✔ standards | `src/standards/`, `include/ld_creator/standards/` | `VideoStandard`, read from the `.meta` preset; `StandardTiming` (`TimingFor`), each standard's exact rationals (fH, fsc, 4fsc, frame rate, stored origin, Fm, samples per frame, audio and EFM sequences, subcarrier quarter-lines, level codes and unit) with checked int64 rational arithmetic and the `kMaximumRunFrames` headroom bound; `LaserVisionValues` (`LaserVisionValuesFor`), the IEC 60857 (`iec_60857.h`) and IEC 60856 (`iec_60856.h`) nominal values. The stages take the timing at construction |
| ✔ cvbs_input | `src/cvbs_input/` | S1: read `.cvbs` and `.meta`, convert to IRE (NTSC) or mV (PAL) |
| ✔ audio_input | `src/audio_input/` | A1: WAV channel-pair layout (RIFF, RF64), sample-count check, sample times, DA1 reader |
| ✔ audio_compressor | `src/audio_compressor/` | A2: the CX control path, its calibration and the feedback compressor on DA1 |
| ✔ audio_pre_emphasis | `src/audio_pre_emphasis/` | A3: the tabulated interpolation kernel, the exact Fm-to-audio position, and the pre-emphasised pair (X + t₁x, y) |
| ✔ audio_subcarrier_modulator | `src/audio_subcarrier_modulator/` | A4: subcarrier phases and frequencies, the run-time §8.1 check, and the validator's §8.1 scan |
| ✔ efm_input | `src/efm_input/` | E1: `.efm.meta` frame index and its rules (`efm_index`), run placement on the channel-bit clock, stream checks and DE1 reader (`efm_input`) |
| ✔ efm_signal_shaper | `src/efm_signal_shaper/` | E2: the Amendment 2 low-pass (NTSC Figure 23, PAL Figure 24, the same values; `efm_low_pass`: front pencil, all-pass sections, unit frequency, poles), H_E's partial fractions and the exact modal propagation (`efm_signal_shaper`) |
| ✔ dsp | `src/dsp/` | Host-independent transcendental functions and complex arithmetic, FFT, Gauss–Legendre rules, edge-response tables, Kaiser window, Cholesky solver, monotone cubic, FIR response, FIR design from a response and streaming FIR, Hermite phase interpolation, counter-based Gaussian noise, discrete spur lines in real time, Hermitian eigen-decomposition and pivoted Cholesky factors, a deterministic parallel-for |
| ✔ video_rate_converter | `src/video_rate_converter/` | S2 |
| ✔ group_delay_predistorter | `src/group_delay_predistorter/` | S3 |
| ✔ video_pre_emphasis | `src/video_pre_emphasis/` | S4 |
| ✔ fm_phase_modulator | `src/fm_phase_modulator/` | S5 |
| ✔ carrier_diagnostic | `src/carrier_diagnostic/` | `output.mode: carrier_diagnostic`: `cos φ − s` at 40 MHz |
| ✔ recording_signal_combiner | `src/recording_signal_combiner/` | S6: video-only pass-through, the analogue audio and EFM slice level, and the exact a_A and a_E solve |
| ✔ recording_limiter | `src/recording_limiter/` | S7, with the slice level, including vanished pits and lands past the carrier's peak |
| ✔ disc_cutter | `src/disc_cutter/` | S8: cutting trajectory and cutter, Gaussian-spot exposure, aperture corrector (default delay NTSC 33 ns, PAL 37.65 ns) |
| ✔ disc_replicator | `src/disc_replicator/` | S9: exact copy, pit cross-section, surface noise; the defect map and its crossings (`defect_map`), the modulation loss (`DefectReplicator`), laser rot's cells and spans (`rot_map`) |
| ✔ playback_mechanics | `src/playback_mechanics/` | S10: spot trajectories (locked; eccentricity, the time-base spectrum, focus error, tilt and tracking offset); the playback schedule of a start and track jumps (`playback_schedule`), with its tracking spans and start-up warp, and the trajectory that joins its reads (`ScheduledSpotTrajectory`, `WarpedSpotTrajectory`) |
| ✔ optical_readout | `src/optical_readout/` | S11: transfer function, aberrated pupil, pit cross-section and cross-track offset (`readout_optics`), line-spread kernel, edge-sum renderer, multi-track renderer with neighbours and noise, noise spectra and calibration (`readout_noise`), phase-pit field, periodic response and modes (`phase_pit_optics`), phase-pit kernel banks and renderer (`phase_pit_renderer`), the defects' and rot's reflectivity loss (`defect_reflectivity`), the rot's noise (`rot_noise`), the loss-of-tracking node grid, focus limit and blended read (`tracking_nodes`) |
| ✔ player_front_end | `src/player_front_end/` | S12: reference front end, inverse MTF equaliser, profiled front end (detector noise, `bbc_vlp830`, spurs) |
| ✔ rf_capture | `src/rf_capture/` | S13: capture filters, level, decimation, quantisers, spurs |
| ✔ rf_sample_writer | `src/rf_sample_writer/` | S14: the word mapping and the samples' hash (`rf_sample_writer`), the `.s16` sink and the `.ddd.flac` sink on libFLAC (`ddd_flac_word_sink`) |
| ✔ diagnostics | `src/diagnostics/` | Byte sinks and diagnostic tap writers (single- and multi-channel sampled taps, edge taps) |
| ✔ pipeline | `src/pipeline/`, `include/ld_creator/pipeline/` | D1–D10 types, stage interfaces, block chain and threading (✔); run setup against the input (✔); the carrier-diagnostic and disc runs with taps and resolved project (✔); the analogue audio and EFM chains behind S6 (✔); the dropout truth with the rot's spans, the defect tap and the run's defect summary (`dropout_truth`, ✔); the playback truth, the played audio and the played EFM (`playback_truth`, ✔) |

All modules are built into the `ld_creator_core` library; `src/main.cpp` is
the only source outside it. Modules depend on interfaces (`I`-prefixed) and
receive dependencies by constructor injection (TESTING.md).

---

## 5. Independent verification — *implemented*

`scripts/` checks the RF and the diagnostic taps (§2.3) against the stage
notes without ld-decode (plan Phase 6). `rf_analysis.py` holds the tools:
tap reader, analytic-signal instantaneous frequency, sub-sample level and
phase crossings, Welch spectra and transfer functions, and the readout
transfer H(ν) by direct quadrature. They are written from the notes'
equations and import nothing from ld-creator, so they do not share its
errors.

`verify_stages.py` runs the pinned videosynth and the built ld-creator on
the projects in `scripts/projects/` into `build/verification/`. It checks:

- S3 and S4 against their transfer functions;
- S5 at sync tip, blanking and white;
- S7 edges against φ;
- S8 track positions;
- S11 modulation depth and demodulated gain against radius;
- the disc impairments: the S10 carrier modulation and timing swing from
  the D7 tap, the time-base spectrum's harmonics recovered from the same
  tap (amplitude and phase), the S8 exposure crossings recomputed from D4,
  and S11 with focus error and tilt against an independent aberrated
  transfer;
- noise and crosstalk: the surface noise's density and the demodulated
  video SNR at blanking against independent predictions, the crosstalk's
  transfer against the followed track one frame either side, the tracking
  offset, the detector noise's level, and the `bbc_vlp830` response;
- disc defects (`defect_checks.py`): from the RF envelope of a run with
  defects over that of the same run without, each dropout's ends against
  the truth file through the S10 model, its length and depth against the
  keys, the defocused edge against the footprint, and the map's crossings
  in the `disc_replicator` tap against the density and size laws;
- playback events (`playback_checks.py`): on a CAV disc with commanded
  and unintended jumps and a CLV disc with unintended ones, the playback
  truth's segment offsets against the disc geometry, the RF carrier in
  every segment against the S5 phase at the recording time the truth
  names, the splices recomputed from the segments, and, on an EFM disc,
  the played t-values against the input `.efm` cut at each segment's
  channel bits; loss of tracking: the carrier power at static offsets up to
  half the pitch against the prediction from the cross-track response, a
  crossing against those static reads, and the carrier frequency during a
  start-up's run-up against the script's own integration of the warp.

It then surveys each test pattern's instantaneous-frequency range, occupied
bandwidth and residual above the capture Nyquist frequency. The results are
recorded in the stage notes and in
[../user/disc-model/rf-occupancy.md](../user/disc-model/rf-occupancy.md).
See `scripts/README.md`.

`verify_stages.py --standard pal` runs the same checks on PAL
([PAL plan](../user/pal-parity-plan.md) Phase 6), against each stage
note's PAL section. The analogue audio and the EFM are checked on
separate discs, because a PAL disc carries only one of them (§3.4). The
reference demodulator's PAL mode, written from IEC 60856 alone, is
checked on the carrier diagnostic and on the 145 mm disc with the `ideal`
capture.

The reference demodulator (`tools/reference_demod`, built as
`reference-demod` and run by `scripts/reference_decoder.py`) fits the
carrier's phase and amplitude so that the RF they predict matches the
analytic band. The prediction includes the FM's mirror image below 0 Hz
and, from a disc, the pit train's harmonics rebuilt by the S7 edge rule
from IEC 60856 and IEC 60857 alone, so its chroma does not depend on the
carrier's phase. With `--mtf` its inverse readout also divides out the
DomesdayDuplicator's filter and amplifier, applied only where the
transfer is at least 0.02. Each frame is fitted over its own RF and
100 µs either side; the video is then resampled to 4fsc exactly over a
whole number of resampling blocks (PAL's is 1 600 000 RF samples, a
frame's worth, since 40 MHz : 4fsc has no smaller ratio; NTSC's is 176),
so a PAL fit is not run over the two blocks its resampling needs. It shares no code with ld-creator: its sources,
its own FFT (FFTW) and its CMake target are separate, and only the tests
link it. It decodes frames, and audio blocks, on several threads (`--threads`,
default the hardware's threads up to 4), with output that does not depend on
the count. Its self-tests (`tests/unit/test_reference_demod.cpp`) check both
on synthetic FM and an exact pit train, on both standards.

---

## 6. Round-trip harness — *implemented (NTSC and PAL video, audio and EFM, with impairments and tolerances)*

`scripts/round_trip.py` drives the loop in §1 with the pinned tools, writing
only beneath the build directory:

1. Run the pinned `videosynth` on
   `tests/functional/projects/ntsc_round_trip_videosynth.yaml`: 100 NTSC CAV
   frames, a 50-frame lead-in and 50 numbered programme frames, with the
   LaserVision VITS and VBI codes and no `laserdisc.channel` impairments.
2. Run `ld-creator` on one committed project per baseline
   (`ntsc_round_trip_<baseline>.yaml`). The projects name the videosynth
   output through `{output}` and differ only in their stage blocks.
3. Run the pinned `ld-decode --NTSC` on the RF, adding `-m 0` for RF that
   carries no readout MTF.
4. Compare the decoded CVBS with the truth by
   [../user/ntsc-round-trip-metrics.md](../user/ntsc-round-trip-metrics.md),
   with `scripts/cvbs_compare.py`. It reads both files through their CVBS
   metadata, decodes the VBI itself from IEC 60857 §10, and takes nothing
   from ld-decode but its output.

The runner first checks the comparator: the truth against itself must be
confirmed and the truth + 2 IRE refuted. It logs the tool versions and
`flake.lock` pins with every result.
`tests/functional/test_round_trip.cpp` runs the carrier-diagnostic baseline
as a `functional` test, skipping when a tool is missing.

The baselines are recorded in the metrics document, and the discrepancies
classified there; the discrepancies and their evidence are in
[../user/ld-decode-findings.md](../user/ld-decode-findings.md).
The reference demodulator, written from IEC 60857 alone, checks that the
RF decodes to the truth independently of ld-decode.

Each disc impairment is tested by an A/B pair of ld-creator projects that
differ only in the impairment's keys:

- **Committed pairs.** `ntsc_round_trip_cav_inner_<effect>.yaml` against
  `ntsc_round_trip_cav_inner.yaml`, run with `--variants`.
- **Sweeps.** Points towards each IEC limit, generated by the runner into
  the build tree with `--sweep`.

Each A/B run is judged by how much every paired frame's measurement
changed from the baseline's, against the measurement's threshold (runs
with noise by their mean changes; crosstalk and tracking offset against
the same pit geometry without them). The
baseline's own unattributed differences therefore cancel. Results are in the
metrics document, "Disc impairments".

With `--audio` the runner also runs the audio and EFM discs (audio and EFM
plan, Phase 6): the programmes of
`tests/functional/projects/ntsc_audio_efm_round_trip_videosynth.yaml`
(analogue test audio on pair 0, EFM digital audio on pair 1) and
`ntsc_efm_data_round_trip_videosynth.yaml` (EFM data with a gap), each on
the four baseline geometries, with and without their audio and EFM.

- ld-decode's analogue audio (its 48 kHz synchronous WAV) is compared with
  pair 0 by `scripts/audio_compare.py`; its `.efm` with the truth by
  `scripts/efm_compare.py`, which aligns the t-values and computes BLER and
  the subcode Q with checks written from IEC 60908.
- The pinned decode-orc (`orc-cli`, a third tool: decision 6 of that plan)
  decodes both `.efm` into PCM or sectors, which are compared byte for byte.
  A decode-orc failure is triaged apart from ld-decode's.
- The video of each disc with audio or EFM is an A/B against the same disc
  without them, so the effect of the subcarriers and the EFM on the video
  is measured on its own.
- The CX programme (`ntsc_cx_round_trip_videosynth.yaml`: the audio
  programme's sections, quieter, with the programme status code saying CX
  on) runs on the carrier diagnostic and the inner CAV disc with A2 on and
  off (Phase 7). ld-decode does not expand CX, so its audio is compared
  with A2's output, taken from the `audio_compressor` tap.

With `--audio-impairments` and `--audio-tolerance` (Phase 8) it runs the
audio programme with analogue audio and EFM on the video plan's impaired
discs (noise at the §12.2.2 limit, time-base error, crosstalk, pit
geometry and the phase-pit readout) and with each new toleranced key at
both edges. Each is judged against the same programme without the change:
the audio's level and response by their change, BLER against Amendment 2
§13.1.6. `scripts/audio_efm_levels.py` measures the subcarrier and EFM
levels and the subcarriers' products on any RF the same way, so that the
model's RF predicts a real capture's.

Results are in the metrics document, "Audio and EFM baselines", "CX",
"Impairments and tolerances with audio and EFM" and "Audio and EFM levels
on real captures".

The PAL round trip is implemented ([PAL plan](../user/pal-parity-plan.md)
Phase 7; [PAL metrics](../user/pal-round-trip-metrics.md)).
`round_trip.py --standard pal` runs the four
`pal_round_trip_<baseline>.yaml` projects (carrier diagnostic, CAV inner,
CAV outer, CLV) into `<build-dir>/round_trip_pal` with `ld-decode --PAL`.
It decodes each baseline twice, with ld-decode's defaults and with its
VITS servos off, and decodes it with the reference demodulator as well.
`cvbs_compare.py` hands PAL files to `cvbs_compare_pal.py`, which aligns
the non-orthogonal PAL frame and measures the VITS on lines 19, 20, 332
and 333 against thresholds derived from IEC 60856. Before scoring, the
runner checks the comparator: the truth against itself must be confirmed
and the truth + 2 % (14 mV) refuted. `tests/functional/test_round_trip.cpp`
runs the PAL carrier-diagnostic baseline as a `functional` test.

With `--audio` the PAL runner runs three programmes, each on its own disc,
because a PAL disc carries analogue audio or EFM, never both (§3.4):
`pal_analogue_round_trip`, `pal_efm_audio_round_trip` and
`pal_efm_data_round_trip`. Each runs on the four baseline geometries, and
each is compared with the same disc without its audio or EFM. The audio and
EFM comparators and decode-orc are those of NTSC.

The PAL impairments and tolerances run as NTSC's do (PAL plan Phase 8),
with the same options:

- `--variants` runs the committed pairs
  `pal_round_trip_cav_inner_<effect>.yaml` against
  `pal_round_trip_cav_inner.yaml`, one per NTSC effect;
- `--sweep` runs points to IEC 60856's limits (§4.19.1 eccentricity and
  time-base error at both radii, §4.18.1 beyond it, the §12.2.2 noise
  limits) and each toleranced video key at both edges (§9.2.2, §9.2.3,
  Figures 11 and 12);
- `--audio-impairments` and `--audio-tolerance` run the impaired discs and
  the audio and EFM keys' edges (§7.2.2, §8.1, §8.3, Amendment 2 §13.1.2–§13.1.5
  and Figures 24–26). Each runs on the analogue disc and, separately, on the
  EFM audio disc, because a PAL disc carries one or the other.

Each PAL A/B run is decoded with ld-decode's defaults and with its servos
off, and each decode is judged against the same decode of its reference.
The settings that IEC 60856 fixes are PAL's. The disc effects, which are
properties of the disc in space and of the optics, keep NTSC's settings.
`scripts/test_round_trip.py` checks that each committed pair differs from
its baseline only in the effect's keys, and
`scripts/impairment_predictions.py` derives the predictions from the stage
notes' models.

Results and their triage are in the PAL metrics document;
PAL-U1 to PAL-U5 and PAL-A1 to PAL-A3 are in
[../user/ld-decode-findings.md](../user/ld-decode-findings.md#pal).
The PAL CX programme (`pal_cx_round_trip_videosynth.yaml`: the analogue
programme, quieter, with the programme status code saying CX on) runs as
NTSC's, on the carrier diagnostic and the inner CAV disc with A2 on and
off, with analogue audio alone (§3.4).

Disc defects (HLD open-points plan Phase 3) run on both standards: the
committed `*_round_trip_cav_inner_dropouts.yaml` pairs, the
`sweep_dropouts_*` points (depth, size up to and beyond §12.2.1, density,
scratches, radius) and, with `--audio-dropouts`, the audio and EFM discs at
real captures' densities. `scripts/dropout_compare.py` scores ld-decode's
dropout list against the truth beside the RF, and the decode away from the
defects against the same disc without them. Results are in the metrics
documents, "Dropouts"; the decoder's handling is in the findings,
"Dropouts".

The time-base spectrum runs on both standards as the `sweep_time_base_profile_*`
points: each fitted player's profile (four NTSC players, GGV1011's on PAL)
at 55 mm without eccentricity, the LD-V4300D's, the worst player's and
GGV1011's also at 145 mm and on CLV, the worst with its disc's
eccentricity, and one with defects, which is judged against the same
profile without them so that the run measures the dropouts. Results are in the metrics documents, "Round trip
with player profiles" (NTSC) and "Round trip with the profile" (PAL).

Playback events (playback-events plan Phase 2) run on both standards with
`--playback`: still, step, slow, fast and reverse play and a picture stop
on CAV, unintended jumps and a sticking player on CAV and CLV, a random
start, reads from the lead-in into the programme and from the programme
into the lead-out, and the audio programme with jumps (on PAL, the
analogue and EFM audio discs apart). `scripts/playback_compare.py` aligns
the decode's fields with `<name>.playback.json` by their VBI codes and
parity and judges six measurements: the field sequence (J1), each whole
field against the same field of a forward read's decode (J2), the lines
to recover after a splice (J3), the VBI codes (J4), and the audio and EFM
away from the splices against `.played.wav` and `.played.efm` (J5, J6,
with decode-orc). A field holding a splice is reported, not judged. The
reference demodulator decodes the runs its time base allows. `--reuse`
re-judges existing decodes. Results are in the metrics documents,
"Playback events"; the decoder's handling is in the findings.

Signal loss and artefacts (signal-loss plan Phase 3) run on both standards
with `--signal-loss`. Crossings within and beyond the field blanking, an
open tracking loop on CAV and CLV, and a player's start into the lead-in
run on a disc with pits and recorded neighbours, against forward reads of
the same disc. `playback_compare.py` treats a read the truth marks off the
track as disturbed, so that a decoded field in a disturbance is not
invented (J1). It also counts the reads to the first right one after each
disturbance (J7), and places the decode's start and `ld-find-start`'s
against the first programme read (J8). Laser rot runs as an A/B with the
decode's dropouts inside and outside the rot spans (R1, R2). The measured
spurs run with ld-decode's options for them on the disc with and without
the artefact (A1–A3). Results are in the metrics documents, "Signal loss
and artefacts": ld-decode invents no field through a crossing, an open
loop or a start, matches the forward read from the line after each CAV
landing (but on PAL's first crossing), and starts at the first programme
field, with `ld-find-start` placing its
start in the lead-in.

`efm_compare.py` lists, and does not score, every sector within the CIRC
interleave's reach of a stream's stop (111 EFM frames, ECMA-130 Annex C), in
the truth and the decode alike, on both standards (EF4).

The RF keeps the readout MTF, as at a player's test point, and ld-decode
compensates it. At the inner CAV radius the round trip's chroma and
frequency-response rows therefore test ld-decode's MTF model against S11's
model of the readout. The S12 diagnostic equaliser bisects a disagreement
([metrics](../user/ntsc-round-trip-metrics.md)).

---

## 7. Open questions

Every result that disagrees with its prediction, the standard, a source or
a real disc is a row of the
[outliers register](../user/ntsc-model-outliers-plan.md#register) (NTSC,
and its [PAL section](../user/ntsc-model-outliers-plan.md#pal)), with its
evidence. The questions still open are below, each with the register rows
it covers and what would close it. All but the reference demodulator's
(P6) wait on a source, a capture or a measurement from outside this
repository
([HLD open-points plan](../user/hld-open-points-plan.md#open-points-this-plan-cannot-close));
P6 waits on measurements of the reference demodulator itself.
Settled choices are stated where they apply: the 4fsc-only input (§2.2),
the rms EFM detector, the linear interpolation of §4.19.1 and §11.3.2
between 55 and 145 mm, and the ideal capture (§3.5).

| Open question | Rows | What would close it |
|---------------|------|---------------------|
| The pit shape. The scalar phase-pit model puts a replica of the video below the carrier, as real discs do, but 3–13 dB stronger than GGV1069's at the sources' narrowest width (0.4 µm), and other discs read −16 to −48 dB re carrier per MHz; a pit length bias set by the recorder, which the Philips papers give as a means to cancel such products, fits GGV1069's level and slope but not every disc's, and no source gives a disc's bias; the walls, depth transfer and width of pressed pits are unsourced (masters are measured), and the scalar model's vector departure is only bounded ([S11 note](../user/disc-model/s11-optical-readout.md)) | P8, G4, G5, M5, R5, PAL-R3 | RF cut with the fitted bias compared with GGV1069, and the duty cycle read from the audio products of captures; an AFM of a pressed disc; de Haan & Velzel 1977, Legierse 1987 and Dil & Jacobs 1979 (unread); or a crossed-grating calculation |
| Cutting exposure away from the ideal changes the decoded chroma relative to the burst by +4 to +5 %, and the recorder aperture corrector of US 4,616,356 does not remove it; no source says which recorders used the corrector | P4, G6 | Recorder documentation of the cutting exposure and the corrector; a capture of a disc whose mastering parameters are known |
| The player's RF response. The subcarrier levels on real discs depart from the model by −1.2 to −4.3 dB (NTSC) and −2.7 to +0.6 dB (GGV1011); a readout fitted per player takes the radius dependence and leaves a constant that depends on the response below its fit's range. The EFM is 1.7–4.2 dB below the model against the subcarriers recorded with it, and the FM's second lower sideband 3–19 dB below it; readout, player and recorder are not separated | R1, R2, R8, R12, G3, PAL-R1, PAL-R2 | A player's measured RF response (a modulated-laser test at the photodiodes, or a service manual), or a recorder's level record |
| The video change that audio and EFM cause. On model RF it follows from the slice levels and, on PAL, the EFM band meeting the carrier's lower sideband (derived, within 1.2 dB); real NTSC discs with EFM show cleaner blank lines than the model's ideal disc, and no PAL disc with EFM is captured | P1, PAL-P1 | The slice levels real discs are recorded with (R2); a PAL disc with EFM (PAL-G1) |
| The DomesdayDuplicator filter is fitted to one board's measurement, because the nominal components are 0.5–2.9 dB off it from 6.8 to 12.1 MHz ([S13 note](../user/disc-model/s13-rf-capture.md)) | R6, R7 | A second board measured with a network analyser |
| The time base of real players. The speed error at the rotation rate (CLV's once-around error rising with radius) and the 2nd harmonic rising with radius are modelled, but where they come from is not known, and the fitted player profiles do not hold from disc to disc or between clampings ([S10 note](../user/disc-model/s10-playback-mechanics.md)) | R9, PAL-R5, G9 | The same CLV disc on a second player; a disc whose warp or strain is measured; GGV1011 on a second player |
| Noise. No capture is near the §12.2.2 noise limit, and the block errors of real discs are above what the model's noise and the surveyed defects give, except on one disc; the disc noise rises towards the inner radius more than the model's (Bögels 1976, and GGV1069); the detector noise of a real player and the phase noise on two discs are not separated | P3, G7, PAL-R4 | A capture near the §12.2.2 noise limit; the same disc on a second player, or a dropout survey below its 0.2 depth threshold; a capture's noise floor against frequency at several radii; a player's detector-noise measurement |
| Crosstalk against tracking offset is not measured. Bögels 1976 measured −39.4 dB at 1.667 µm at unstated conditions, which the model reaches only off track; real CLV discs bound it below −45 dB per neighbour | G8 | The conditions of Bögels's measurement; crosstalk measured against tracking offset |
| The reference demodulator, the round trip's judge, departs from its own algorithm in three places: under tilt its frame decode reads the chroma–luma delay about 9.5 ns longer than a periodic line, it fails line by line on NTSC surface noise at 145 mm, and its fit adds 11–16 % to the noise below 0.5 MHz. These were measured on its Python implementation, which the C++ `reference-demod` replaced; one of that implementation's fit failures (PAL `slow_half`, frame 34) does not occur in the C++ tool, and the three have not been measured again | P6 | The three measurements repeated with `reference-demod`; then a frame-length RF of one repeated line, with `DecodeFrame`'s padding and rate varied (constants of `reference-demod`, so a rebuild each), and the noisy 145 mm decode traced line by line |
| ld-decode's unattributed discrepancies (NTSC U1–U4, A2; PAL-U1 to PAL-U5, PAL-A2, PAL-A3): no catalogued disc documents its recorded test-signal values | P11, PAL-P5 | A test disc that documents its recorded values (on PAL with IEC 60856 Figures 8 and 10), and a PAL capture whose carrier is below 7.06 MHz |
| Playback events outside the model: scan and search across many tracks, and spin-down, are not simulated ([playback events plan, D2](../user/playback-events-plan.md#decisions)). The crossing, the open loop and the start-up are, calibrated on captures where they show (S10, "Loss of tracking" and "Start-up"), and their decode is judged (§6) | — | A capture of a real player scanning or searching, or spinning down, with the player's servo documentation |
| PAL real-disc coverage: only GGV1011 (CAV, no EFM, to 94.2 mm, player not recorded) is compared; PAL CLV, PAL EFM, the outer radius and a second player are untested | PAL-G1 | Further PAL captures: a CLV disc, an EFM disc, one reaching 145 mm, a disc on a recorded player |
