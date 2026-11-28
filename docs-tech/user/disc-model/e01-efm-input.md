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
- videosynth at the pinned revision (`flake.lock`, `1b2f5c07`), the
  producer contract for the stream's timing. It is never a source of
  modulation parameters.
  - `docs-tech/design/high-level-design.md`, "LaserDisc Digital Audio
    (EFM) Output":
    - "t = 0 is common to video frame 0, WAV sample 0, EFM source sample
      0";
    - the `.efm` holds the stream "starting at the first frame sync";
    - the 44.1 kHz per-frame sequence for NTSC (147 147 samples per 100
      frames);
    - frames without EFM "emit no T-values (`SkipFrames`)".
  - `include/videosynth/efm/efm_stream_encoder.h`: "Each call appends the
    T values that the newly available channel bits complete";
    `SkipFrames` "emits the run still in progress, then advances the
    subcode timeline … and restarts the CIRC encoder, modulator and
    T-value encoder"; `Flush` "flushes the CIRC pipeline".
  - `include/videosynth/efm_data_layout.h`: "Frame k spans floor(samples
    before k / 6) F1 frames, the 44.1 kHz sampling grid of the channel".
  - `include/videosynth/timing_constants.h`: 1472 samples for odd frame
    numbers and 1471 for even ones, except frame numbers 23, 47 and 71,
    which carry 1471.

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
   stored video sample, (57/90)/4fsc after 0H. This reading is
   *declared*; see the open items.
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
   begins, and a run is at most 11 bits. On a 60-frame NTSC digital-silence
   stream from the pinned videosynth, every frame k ≤ 58 meets this bound,
   for example C_0 = 144 055 against 588·245 = 144 060. Frames carry 245
   or 246 EFM frames (144 060 or 144 648 bits).
4. **Gaps.** A row with `t_value_count` = 0 is a frame without EFM (the
   data mode's `SkipFrames`; every frame that carries EFM has about
   144 000 bits, so a count of 0 cannot occur otherwise). At a gap:
   - the last run before the gap ends exactly at bit 588·A_g, where g is
     the first frame without EFM, because `SkipFrames` "emits the run still
     in progress". That run may therefore be 1–11 bits long;
   - the next stretch of the stream starts at bit 588·A_r, where r is the
     next frame with EFM, with a new frame sync (a transition);
   - between them the disc carries no EFM signal.
5. **End of the file.** The last row also holds the CIRC flush that
   `Flush` appends: in the test stream, 112 EFM frames (65 856 bits,
   15.2 ms) beyond A_end. They lie after the last video frame, so a run
   never reaches them. The budget check exempts the last row of the file
   from the upper bound.

### Run times

A run that starts at bit position P (counted from its stretch's start
A_seg) begins at

```
t = t₀ + (588·A_seg + P) / f_bit,     t₀ = (57/90)/4fsc − F · 1001/30 000 s
```

where F is `input.first_frame`. The integer 588·A_seg + P is formed
exactly, and the time is rounded once. On the Fm grid, bit i falls at
sample coordinate i · 75 000/3773 (plus a fixed offset), so every edge
lies on a grid of 1/(3773·Fm) = 3.08 ps. E2 uses this.

### What is read, and the NRZ level

- E1 reads the rows from the start of the stretch that contains t = 0,
  so that each run's position and level are known. It records every run
  that overlaps [0, T_run).
  - The first runs that can reach t = 0 are those that complete in frame
    F − 1's row: frame F − 2's row ends at least 588·A_{F−1} − 11 bits in,
    about 144 000 bits before t = 0. E1 therefore starts at the first row
    of the stretch that holds row F − 1. When F = 0, or row F − 1 has no
    t-values, it starts at row F.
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
- a t-value outside 3–11, except the last run before a gap, which may be
  1–11 (rule 4);
- doubt ≠ 0. The input is the truth, and a doubted t-value is not a truth;
- the frame budget (rule 3) failing in any row except the file's last.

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
`EfmInput` streams DE1 for the run. E1 is implemented as an input only:
until E2 and the slice-level S7 exist, a disc run with `input.efm_path` is
refused.

On the pinned videosynth's 60-frame NTSC digital-silence stream, every row
passes, frames 0–58 under rule 3 and frame 59 under rule 5.

## Parameters

| Register row | Value |
|--------------|-------|
| `E1.efm_path` | none (no EFM) |
| `E1.bit_rate` | 4 321 800 bit/s = (343 343/1250) fH (fixed) |
| `E1.frame_bits` | 588 (fixed) |
| `E1.frame_samples_44k` | n(j) sequence (fixed) |
| `E1.datum` | bit 0 at frame 0's first stored sample (declared) |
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
  - a row that overruns its span, and one that falls more than 11 bits
    short;
  - a gap: the short run before it, the level-0 run, and the restart at
    588·A_r;
  - the doubt and range errors;
  - polarity alternation across a stretch;
  - the runs `EfmInput` gives from first frames 0, 1, 3, 6 (a gap frame), 7
    (after a gap) and 9 are those of the whole stream that overlap the run.
- Functional test (`tests/functional/test_audio_efm_inputs.cpp`): the
  pinned videosynth's NTSC EFM audio project is validated, from frame 0 and
  from frame 2. An `efm_data` project with gaps is plan Task 5.1.

## Diagnostic tap

`efm_input` (designed, plan Task 3.5): DE1 as binary records (`int64`
start bit, `int64` length in bits, `int8` level) with a descriptor that
gives the run's first frame, so the times follow from `EfmBitTimeS`. A gap
run can be longer than 255 bits.

## Open items

To be raised with videosynth. None is to be inferred from its code.

- **The datum's instant.** Rule 1 reads "video frame 0" as the first stored
  sample, by analogy with the CVBS WAV rule. The alternative, 0H, differs
  by 44 ns. That is irrelevant to decoding, but it matters to an
  EFM-to-video timing measurement.
- **The run before a gap** (rule 4) is derived from the `SkipFrames`
  contract and not yet observed in a stream. Its expected length of 1–11
  bits is outside T3–T11.
- **The flush tail in the last row** (rule 5): whether it is intended to
  belong to the last frame's row.
