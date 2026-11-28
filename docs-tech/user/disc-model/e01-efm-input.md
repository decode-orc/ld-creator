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
  with its exact start (integer bit index and its stretch's A_seg), its
  length in bits and its level (±1). Gaps are explicit.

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

- Unit tests with in-memory files:
  - the byte split;
  - the row rules;
  - A_k for k = 0 … 200 against the n(j) table;
  - the budget bound on a synthetic stream;
  - a gap: the short run before it, and the restart at 588·A_r;
  - the doubt and range errors;
  - polarity alternation across a stretch.
- Functional test (Phase 2): the pinned videosynth's NTSC EFM audio
  project and an `efm_data` project with gaps. Every row meets rules 3–5.

## Diagnostic tap

`efm_input`: DE1 as binary records (`float64` run start time, `uint8`
length, `int8` level) with a descriptor.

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
