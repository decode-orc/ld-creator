# E1 — EFM input (`efm_input`)

## Physical process

The EFM encoder's output, as it reaches the mastering facility: a stream of
channel bits at 4.3218 Mbit/s, locked to the line frequency. Its run
lengths (T3–T11) carry either digital audio or data. ld-creator records the
runs. It never encodes CIRC, subcode or sectors (HLD §2.2).

## Sources

- [CVBS spec, EFM extension](../../cvbs-file-format-specification/docs/extensions/efm-extension-format.md):
  - the `.efm` byte (t-value in bits 3–0, doubt in bits 7–4);
  - the `.efm.meta` `efm_frame` table and its validity rules;
  - "Consumer Requirements".
- IEC 60857 Amendment 2 §13.2: Fs = 7007/2500 · fH (44.1 kHz nominal).
- IEC 60908-1999 clauses 13–15: 588 channel bits per frame, run lengths
  3–11, NRZI (a 1 is a transition), and the 24-bit frame sync.
- videosynth at the pinned revision (`flake.lock`, `657aff5`), the
  producer contract for the stream's timing. It is never a source of
  modulation parameters. Its `docs-tech/design/high-level-design.md`,
  "LaserDisc Digital Audio (EFM) Output", "`.efm` timing contract", states
  the four rules below (written in answer to videosynth issues #35–#37):
  - **Datum:** channel bit 0, the first bit of the first frame sync,
    "coincides with the first stored sample of video frame 0, the instant
    the CVBS specification … gives for WAV sample 0, and not with 0H".
  - **Per-frame span:** frame k spans F1 frames ⌊S_k/6⌋ up to ⌊S_{k+1}/6⌋,
    with the SMPTE 272M 100-frame sequence for NTSC.
  - **Row membership:** a t-value belongs to the row of the frame in which
    its run completes, and "each row ends within the last 11 channel bits
    (T11) of its frame's span". The stream ends with the last frame's span:
    the run in progress is closed at the span end and appended to the final
    row, so "the final row therefore ends exactly at its span end, and no
    channel bit lies after the last frame".
  - **Gaps (data mode):** the run in progress is closed at the span start
    of the first gap frame g, as "an ordinary T3–T11 run"; it is "the only
    t-value of row g", rows g + 1 … r − 1 are empty, and a gap at the start
    of the stream has only empty rows. The next stretch starts at the span
    start of frame r with a new frame sync, and "summing t-values across a
    gap does not give the restart position".
  - videosynth's `projects/general/pal_efm_data.yaml` is its reference case
    for a gap.

## Model and equations

### Clocks

```
fH    = 4.5 MHz / 286
Fs    = 7007/2500 · fH          = 44 100 Hz exactly
f_bit = 98 · Fs = (343 343/1250) · fH = 4 321 800 bit/s exactly
588 channel bits per EFM frame = 6 stereo samples (one F1 frame)
f_bit / Fm = (343 343/1250)/5460 = 3773/75 000
```

There are 245.245 EFM frames, or 144 204.06 channel bits, per video frame,
and 49 049 EFM frames (28 840 812 channel bits) every 200 video frames.

### Timing contract (plan Task 1.4)

1. **Datum.** Channel bit 0 of the file is the first bit of the first
   frame sync: a 1, so a transition. It falls at the instant of video
   frame 0's first stored sample, the same instant as WAV sample 0 (A1).
   videosynth states "t = 0 is common to video frame 0, WAV sample 0, EFM
   source sample 0", and the CVBS spec places WAV sample 0 at the first
   stored video sample, (57/90)/4fsc after 0H. videosynth's timing
   contract states this instant explicitly (rule 1, "Datum").
2. **Frame spans.** Let S_k be the number of 44.1 kHz samples before
   video frame k, summed over the per-frame sequence n(j) for frame
   numbers j = (k mod 100) + 1:

   ```
   n(j) = 1471  if j is even, or j ∈ {23, 47, 71}
   n(j) = 1472  otherwise
   ```

   Video frame k spans the F1 frames [A_k, A_{k+1}), with A_k = ⌊S_k/6⌋.
   Channel frame j occupies bits [588j, 588(j + 1)).
3. **Which frame a t-value belongs to.** A t-value is written in the row
   of the frame in which its run *completes*, that is, the frame whose
   span holds the 1 that ends it. Within a continuous stretch of the
   stream, the cumulative bit count after frame k's row is
   C_k = Σ (t-values up to and including frame k), and

   ```
   588·A_{k+1} − 11  ≤  C_k  ≤  588·A_{k+1} − 1
   ```

   C_k is the position of the last transition seen before frame k + 1
   begins, and a run is at most 11 bits. Every row with t-values meets
   this bound, except the closing row of rule 4 and the file's last row
   (rule 5). On a 60-frame NTSC digital-silence stream from the pinned
   videosynth, every frame k ≤ 58 meets it, for example C_0 = 144 055
   against 588·245 = 144 060. Frames carry 245 or 246 EFM frames (144 060
   or 144 648 bits).
4. **Gaps.** A gap is a run of frames g … r − 1 that carry no EFM (the
   data mode's `SkipFrames`). At a gap:
   - the stretch ends exactly at bit 588·A_g, the start of frame g's span.
     The run in progress is closed there with an ordinary T3–T11 run, and
     by rule 3 that t-value belongs to frame g. It is **the only t-value of
     row g**, and rows g + 1 … r − 1 have none. A gap at the start of the
     stream has no run to close, so all its rows are empty;
   - E1 recognises row g as the row, following one with t-values, whose
     single t-value ends at 588·A_g, its own span start. An ordinary row
     ends about 144 000 bits later, near 588·A_{g+1}, so the two cannot be
     confused. An empty row directly after a row with t-values is an
     error: nothing closed the run in progress;
   - the next stretch starts at bit 588·A_r, where r is the next frame with
     EFM, with a new frame sync (a transition). Its position comes from the
     span, not from summing t-values across the gap;
   - between them the disc carries no EFM signal.
5. **End of the file.** The run in progress at the end is closed at the
   last frame's span end and written in the last row, so the last row ends
   **exactly** at 588·A_N for a file of N frames. No channel bit lies after
   the last frame. The CIRC pipeline is not drained, so a decoder recovers
   the source only up to the F1 frames pushed in the last 108 F1 frames
   (`kCircPipelineLatencyFrames`, about 14.7 ms) before the end.

### Run times

A run that starts at bit position P (counted from its stretch's start
A_seg) begins at

```
t = t₀ + (588·A_seg + P) / f_bit,     t₀ = (57/90)/4fsc − F · 1001/30 000 s
```

where F is `input.first_frame`. The integer 588·A_seg + P is formed
exactly, and the time is rounded once. On the Fm grid, bit i falls at
sample coordinate i · 75 000/3773 plus the datum's 19/5 samples, so every
edge, and every Fm sample, lies on a grid of 1/(18 865·Fm) = 0.62 ps. E2
uses this (E2 note, "The grid").

### What is read, and the NRZ level

- E1 reads the rows from the start of the stretch that contains t = 0,
  so that each run's position and level are known. It records every run
  that overlaps [−lead-in, T_run), where the lead-in is the history E2's
  filters start from: 40 slowest time constants, 3 ms at the default
  (E2 note, "Before the run"). The lead-in reaches back into frame
  F − 1 − ⌈lead-in · frame rate⌉ at most, and not past a gap.
  - The first runs that can reach t = 0 are those that complete in frame
    F − 1's row: frame F − 2's row ends at least 588·A_{F−1} − 11 bits in,
    about 144 000 bits before t = 0. E1 therefore starts at the first row
    of the stretch that holds row F − 1. When F = 0, or row F − 1 has no
    t-values, it starts at row F. With a lead-in, the same rule applies
    to the row of frame F − 1 − ⌈lead-in · frame rate⌉ (row 0 when that is
    before the file).
  - It stops at the first run that starts at or after T_run. A run that
    starts before T_run may complete in row F + N, which is read when the
    file has it.
- Outside the recorded runs, and in gaps, the NRZ level is 0 (no EFM),
  as video is 0 IRE outside the run.
- **Polarity (declared).** The first run of every stretch is at +1, and
  the levels alternate. EFM is NRZI: a decoder reads transitions, not
  levels, so this choice cannot change what is decoded. It is recorded so
  that it is not implicit.

### Checks

Each is an error naming the frame:

- either file missing or unreadable, when `input.efm_path` is set. The
  extension's "continue without EFM" rule is for decoders. Here the
  project asked for EFM.
- the `efm_frame` rows break the extension's validity rules, or do not
  cover the run's frames;
- a t-value outside 3–11;
- a gap whose first frame does not close the stretch at 588·A_g (rule 4);
- doubt ≠ 0. The input is the truth, and a doubted t-value is not a truth;
- the frame budget failing: rule 3 in a row with t-values, or rule 5 in the
  file's last row.

**Implementation.** `src/efm_input/efm_index.cpp` reads the `.efm.meta`
(`SqliteEfmIndexReader`, which ignores unknown columns) and checks the
index (`CheckEfmIndex`):

- user_version 1 or later;
- every row has the video `.meta`'s `cvbs_file_id`;
- the rows are frames 0 … N − 1 of the video, each once, so the stream has
  the video's frame count (plan Task 2.4);
- the offsets are contiguous from 0;
- the counts sum to the `.efm`'s size.

`src/efm_input/efm_input.cpp` gives the clocks (`EfmSamplesBefore`,
`EfmFramesBefore`, `EfmBitTimeS`, which forms 50·bit − 7 210 203·F exactly
over the denominator 50 · 4 321 800). `EfmRunPlacer` places the runs and
applies rules 3–5. A row's bounds depend on whether the next row has
t-values, so its check completes when the next row is added.
`CheckEfmStream` applies the placer to every row of the file at setup, and
`EfmInput` streams DE1 for the run, with E2's lead-in, to E2
(`src/pipeline/audio_chain.cpp`).

On the pinned videosynth's 60-frame NTSC digital-silence stream, every row
passes: frames 0–58 under rule 3, and frame 59 ends exactly at
588·A_60 = 8 651 832 (rule 5). On an NTSC `efm_data` stream with a gap at
frames 6–8 (`tests/functional/projects/ntsc_efm_data_gap_videosynth.yaml`),
row 6 holds one t-value, rows 7–8 are empty and the stream restarts at
588·A_9.

## Parameters

| Register row | Value |
|--------------|-------|
| `E1.efm_path` | none (no EFM) |
| `E1.bit_rate` | 4 321 800 bit/s = (343 343/1250) fH (fixed) |
| `E1.frame_bits` | 588 (fixed) |
| `E1.frame_samples_44k` | n(j) sequence (fixed) |
| `E1.datum` | bit 0 at frame 0's first stored sample (sourced: the pinned videosynth `.efm` timing contract) |
| `E1.first_run_level` | +1 (declared) |

## Assumptions and approximations

- **Exact clock.** The bit clock is the §13.2 rational multiple of fH, with
  no jitter. Recorder jitter is not modelled. It would be an S8 impairment.
- **The stream is the encoder's output.** E1 does not check the EFM code
  (the sync pattern, merging bits, DSV). Only the run lengths and the
  budget are checked. A malformed stream is recorded as given, and its
  decode errors would appear in Phase 6.

## Input/output contract

- **In:** `.efm` and `.efm.meta`, with the `.meta` for the frame count.
- **Out:** **DE1**: the ordered runs that overlap the run window, each
  with its exact start (the integer channel bit 588·A_seg + P, counted
  from the datum), its length in bits and its level. A t-value is a run at
  ±1. A gap between two stretches is a run at level 0, from 588·A_g to
  588·A_r. Before the first run and after the last, the level is 0.

## Project YAML block

In `input`:

| Key | Type | Default | Range | IEC tolerance |
|-----|------|---------|-------|---------------|
| `efm_path` | path | absent (no EFM) | a `.efm` with its `.efm.meta` beside it | — |

The project names the file. Nothing is picked up implicitly because it
happens to be beside the `.cvbs`, since the project is the complete
description of the run. Absent means no EFM: E1 and E2 do not run.

## Ideal setting

No EFM.

## Verification

- Unit tests with in-memory files (`tests/unit/test_efm_input.cpp`):
  - the byte split;
  - the row rules;
  - A_k for k = 0 … 200 against the n(j) table;
  - the budget bound on a synthetic stream: 200 frames end at
    28 840 812 bits;
  - a row that overruns its span, one that falls more than 11 bits short,
    and a last row that does not end exactly at its span end;
  - a gap: the closing t-value alone in row g, the level-0 run, and the
    restart at 588·A_r; a one-frame gap; a gap at the start of the stream;
  - a gap whose first row is empty, and one whose closing t-value misses
    588·A_g;
  - the doubt and range errors;
  - polarity alternation across a stretch;
  - the runs `EfmInput` gives from first frames 0, 1, 3, 6 (a gap frame), 7
    (after a gap) and 9 are those of the whole stream that overlap the run,
    and with lead-ins of 3 ms and 50 ms, those that overlap the run and its
    lead-in.
- Functional test (`tests/functional/test_audio_efm_inputs.cpp`): the
  pinned videosynth's NTSC EFM audio project is validated, from frame 0 and
  from frame 2, and so is an NTSC `efm_data` project with a gap at frames
  6–8, from frames 0, 5, 7 (inside the gap) and 9. The EFM audio project is recorded as a disc,
  and the gap project from frames 5 (into the gap) and 8 (inside it, on past
  the restart).
- Independent check (plan Task 5.4; `scripts/efm_measure.py`, which places
  the truth from this note's rules in its own code). The runs that E2
  records are recovered from the pit pattern with an ideal clock and set
  against the `.efm`, t-value for t-value. On 25 frames of
  `tests/functional/projects/ntsc_efm_data_round_trip_videosynth.yaml` that
  run into its gap and restart after it (frames 125–149), all 300 871
  t-values match, so the placement of each stretch from its span start
  agrees with the disc (E2 note, "Verification").

## Diagnostic tap

`efm_input`: DE1 as binary records (`int64` start bit, `int64` length in
bits, `int8` level; `<base>.runs`) with a descriptor that gives the run's
`input_first_frame`, so the times follow from `EfmBitTimeS`. A gap run can
be longer than 255 bits. The tap holds the runs that overlap its frames.

## Open items

None. The datum, the gap and the end of the stream were raised as
videosynth issues #35–#37 and are now stated in its timing contract
(Sources).

## PAL (IEC 60856)

Implemented ([PAL plan](../pal-parity-plan.md) Phase 5, Task 5.2). E1
needed no new code: since the standard-neutral core (Phase 2), `EfmInput`,
`EfmRunPlacer` and `CheckEfmStream` take the run's `StandardTiming`, whose
`efm_sample_sequence` is 1764 samples in every PAL frame.

### Physical process

As NTSC. The bit rate is the same, 4.3218 Mbit/s, because both standards
fix Fs at 44.1 kHz exactly.

### Sources

- [CVBS spec, EFM extension](../../cvbs-file-format-specification/docs/extensions/efm-extension-format.md):
  standard-neutral. It defines the bytes, the `efm_frame` index and its
  validity rules, and no timing; nothing in it names a standard. The
  timing comes from the producer contract below.
- IEC 60856 Amendment 2 §13.2: Fs = (1764/625)·fH (44.1 kHz nominal),
  fH being the 625-line PAL line frequency.
- IEC 60856 Amendment 2 §13.4: the analogue subcarriers are not recorded
  on a disc with EFM (status code 0010, Appendix C).
- IEC 60908-1999 clauses 13–15, as NTSC.
- videosynth at the pinned revision (`657aff5`), "`.efm` timing contract":
  - **Datum:** channel bit 0 coincides with the first stored sample of
    video frame 0; 0H falls `ZeroHOffsetSamples` before it, "½ of a 4fsc
    period for PAL";
  - **Per-frame span:** "PAL carries 1764 samples (294 F1 frames) in every
    frame";
  - row membership, gaps and the end of the stream: the same rules for
    every standard;
  - `projects/general/pal_efm_data.yaml` is its reference case for a gap,
    and is a PAL project.

### Model and equations

#### Clocks

```
fH    = 15 625 Hz
Fs    = (1764/625)·fH       = 44 100 Hz exactly
f_bit = 98·Fs = (172 872/625)·fH = 4 321 800 bit/s exactly
f_bit / Fm = 4 321 800/106 406 850 = 28 812/709 379
```

A video frame is 625 lines, so it carries 172 872 channel bits = 294 EFM
frames = 1764 samples exactly (7350/25 = 294). There is no sequence: every
frame is the same.

#### Timing contract

1. **Datum.** Channel bit 0 falls at the first stored sample of video
   frame 0, the instant of WAV sample 0 (A1, PAL): ½ of a 4fsc period
   (28.19 ns, exactly 3 Fm samples) after 0H.
2. **Frame spans.** S_k = 1764·k, so A_k = ⌊S_k/6⌋ = **294·k**, and video
   frame k spans channel bits [172 872·k, 172 872·(k + 1)).
3. **Which frame a t-value belongs to.** As NTSC, with the bound

   ```
   172 872·(k + 1) − 11  ≤  C_k  ≤  172 872·(k + 1) − 1
   ```

   On a 60-frame PAL digital-silence stream from the pinned videosynth
   (the S6 PAL reference, 2 040 319 t-values), every row k ≤ 58 meets it,
   each 5 bits short of its span end (C_0 = 172 867), and row 59 ends
   exactly at 172 872·60 = 10 372 320 (rule 5).
4. **Gaps.** Restated for PAL: the stretch ends exactly at bit 172 872·g,
   the span start of the first gap frame g, with an ordinary T3–T11 run
   that is the only t-value of row g; rows g + 1 … r − 1 are empty; the
   next stretch starts at bit 172 872·r with a new frame sync. Row g is
   recognised as NTSC's is: its single t-value ends at its own span start,
   172 872 bits before an ordinary row's end. On the pinned videosynth's
   `pal_efm_data` (184 frames, gap at frames 105–108): row 105 holds one
   t-value (T4) ending at 172 872·105 = 18 151 560, rows 106–108 are
   empty, every row from 109 meets rule 3 when the second stretch is
   placed from 172 872·109, and row 183 ends at 172 872·184 = 31 808 448.
5. **End of the file.** As NTSC: the last row ends exactly at
   172 872·N.

#### Run times

```
t = t₀ + (172 872·k_seg + P)/f_bit,     t₀ = (1/2)/4fsc − F/25 s
```

for a run at bit P of a stretch that starts at frame k_seg. Over the
denominator f_bit, the bit index less the run's first frame is an integer,
b − 172 872·F, since F/25 s is 172 872·F bits exactly. NTSC needs the
factor 50 (`EfmBitTimeS`) only because its frame is 144 204.06 bits. On
the Fm grid, bit b falls at

```
n = 3 + (709 379/28 812)·(b − 172 872·F)
```

so every edge lies on a grid of 1/(28 812·Fm) = 0.326 ps, and the datum is
on the Fm grid itself (NTSC: 19/5 samples, a 1/(18 865·Fm) grid). E2 uses
this ([E2](e02-efm-signal-shaper.md#pal-iec-60856)).

#### What is read

As NTSC. The lead-in of 3 ms reaches back ⌈0.003 s·25 Hz⌉ = 1 frame, so
E1 starts at the stretch holding row F − 2 at most. Row F − 2 ends at
least 172 872·(F − 1) − 11 bits in, 40 ms before t = 0.

#### Checks

As NTSC, with A_k = 294k. On PAL a project with both `input.efm_path`
and `input.audio_pair` is refused before E1 runs (Amendment 2 §13.4;
[S6](s06-recording-signal-combiner.md#pal-iec-60856)).

### Parameters

| Register row | NTSC | PAL |
|--------------|------|-----|
| `E1.bit_rate` | (343 343/1250)·fH = 4 321 800 bit/s | (172 872/625)·fH = 4 321 800 bit/s (IEC 60856 Amendment 2 §13.2) |
| `E1.frame_bits` | 588 | 588 |
| `E1.frame_samples_44k` | n(j) sequence, 1471/1472 | 1764 per frame; A_k = 294k; 172 872 bits per frame |
| `E1.datum` | bit 0 (57/90)/4fsc after 0H | bit 0 (1/2)/4fsc = 3/Fm after 0H (videosynth timing contract) |
| `E1.first_run_level` | +1 (declared) | the same |

### Assumptions and approximations

As NTSC.

### Input/output contract

As NTSC; the starts are integer bits counted from the datum, and the
level-0 run of a gap spans [172 872·g, 172 872·r).

### Project YAML block

As NTSC (`input.efm_path`). On PAL it excludes `input.audio_pair`.

### Ideal setting

No EFM.

### Verification

Unit tests (`test_efm_input.cpp`, PAL; plan Task 5.2):

- S_k = 1764k, A_k = 294k and 588·A_k = 172 872k for k = 0, 1, 2, 99,
  100, 120 225 and 10⁶ (the longest run E1 holds), and the per-frame bit
  count 172 872/1 exactly;
- the run times: bit 0 at (1/2)/4fsc exactly; bit 172 872·F on a run from
  frame F at the same instant, exactly, for F = 1, 25 and 120 225; one
  second of bits and 30 frames back to 10⁻¹⁵ s;
- a 30-frame stream built on the PAL spans passes every check, its
  t-values sum to 30 × 172 872 bits, and each row ends within the last
  11 bits of its span; the same stream read on the NTSC spans fails at
  frame 0;
- a gap at frames 3–4: the stretch closes at 3 × 172 872 with an ordinary
  run, the level-0 run spans [3, 5) × 172 872, and the stream restarts at
  5 × 172 872 at +1;
- `EfmInput` gives exactly the runs that overlap [−lead-in, T_run) for
  runs from frames 0, 1, 3, 6 (the gap), 7 and 9, with lead-ins of 0, 3 ms
  and 50 ms, across a gap at frame 6;
- run setup accepts a 3-frame PAL stream and refuses an NTSC-timed one at
  frame 0.

Functional (`test_audio_efm_inputs.cpp`, plan Task 5.5):

- `pal_efm_inputs.yaml` on the pinned videosynth's 7-frame PAL EFM audio
  stream (238 294 t-values): valid as a whole and from frame 2, refused
  when its `.efm` is missing, and recorded (11 200 000 samples);
- `pal_efm_data_gap_inputs.yaml` on the PAL counterpart of the NTSC gap
  fixture (EFM data, frames 6–8 without EFM; 436 901 t-values): valid as
  a whole and from frames 5, 7 and 9; discs of two frames from frames 5
  and 8 (inside the gap, with only the gap in E2's lead-in) are written;
- `pal_efm_disc.yaml`: the DE1 tap of frame 1 holds contiguous runs of
  3–11 bits, alternating ±1, covering channel bits [172 872, 345 744).

### Diagnostic tap

As NTSC.

### Open items

None.
