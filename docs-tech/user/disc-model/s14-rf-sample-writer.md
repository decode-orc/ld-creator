# S14 — RF sample writer (`rf_sample_writer`)

## Physical process

The capture is written to a file that ld-decode reads.

## Sources

- ld-decode's external interface: it reads `.s16` (signed 16-bit
  little-endian, mono, no header) at 40 MHz by default (`-f` to change).
- DomesdayDuplicator `capture-files.md`: a DdD capture is 16-bit "carrying the
  converter's 10-bit codes centred about zero"; its uncompressed form,
  `.ddd.s16`, is signed 16-bit little-endian mono with no header.
- DomesdayDuplicator `ddd-gui/tests/unit/test_sample_format.cpp`: the 16-bit
  value of 10-bit code *c* is `(c − 512) × 64`.
- DomesdayDuplicator `ddd-gui/src/capture/flac_writer.cpp`,
  `capture_format.h` and `capture_provenance.h`: a capture is written as
  native FLAC (`fLaC`, not Ogg) named `.ddd.flac`, mono, 16 bits, at
  compression level 8 by default, the STREAMINFO rate field labelled
  40 000 Hz because FLAC's field stops at 655 350 Hz, with Vorbis comments
  including `DDD_SAMPLE_RATE_HZ=40000000` and `DDD_DECIMATION`. A real
  capture (an NTSC CAV side, libFLAC 1.5.0) has 4096-sample blocks, no seek
  table, and is 28 % of its 16-bit words' size.
- ld-decode `lddecode/fileio.py`: a name ending `.flac` is read through PyAV
  (FFmpeg's FLAC decoder); `lddecode/compress.py`: `SAMPLE_RATE = 40000`,
  the same label.

## Model and equations

| Profile | Stored word |
|---------|-------------|
| `domesday_duplicator` | `w = (c − 512) × 64`, as a real DdD capture holds |
| `ideal` | `w` = the signed 16-bit code from S13 |

The words go to one of two formats (`output.format`, register S14.format):

- `ddd_flac` (default): `.ddd.flac`, encoded with libFLAC as the DdD does:
  native FLAC, mono, 16 bits, level 8, rate field 40 000 Hz, Vorbis
  comments `ENCODER=ld-creator <version>`, `DDD_SAMPLE_RATE_HZ=40000000`,
  `DDD_DECIMATION=1`. The file is written as a stream through the byte
  sink, with no seek: STREAMINFO states the run's sample count (known
  before the run) and leaves the MD5 unset. Up to eight encoder threads,
  the DdD's and `ld-compress`'s cap; libFLAC's output is the same at any
  thread count.
- `s16`: the words little-endian with no header, byte for byte an
  uncompressed DdD capture (`.ddd.s16`).

The writer hashes the words as `.s16` bytes in either format: the resolved
project's `rf_samples_sha256`. A `.ddd.flac`'s bytes also depend on the
libFLAC version and the build named in `ENCODER`, so `rf_sha256` (the
file's hash) is reproduced by the same build only; `rf_samples_sha256` is
reproduced by any.

Alongside the RF, S14 writes the **resolved project**: the effective
configuration with every key, as described in
[docs/reference/project-file.md](../../../docs/reference/project-file.md#the-resolved-project).

## Parameters

`output.format` (`ddd_flac` or `s16`), beyond the output paths.

## Assumptions and approximations

None: the mapping is exact and FLAC is lossless.

## Input/output contract

- **In:** D10. **Out:** the `.ddd.flac` or `.s16` file named by
  `output.rf_path`, which must end in the format's extension, and the
  resolved project beside it (`<stem>.resolved.yaml`, the path without its
  extension).

## Project YAML block

`output` (see [docs/reference/project-file.md](../../../docs/reference/project-file.md#output)):
`rf_path`, `mode` and `format`.

## Ideal setting

Not applicable.

## Verification

Unit tests (`test_rf_sample_writer.cpp`): codes 0, 512 and 1023 map to
−32768, 0 and 32704; the `.s16` layout; a `.ddd.flac` decodes (libFLAC's
decoder) to the `.s16` words at block sizes of 1000, 4096 and 65 536 and 1,
3 and 8 threads, and its bytes are the same at each; its header (`fLaC`,
40 000 Hz, mono, 16 bits, the sample count, the comments); the samples
hash equals the `.s16` file's hash in both formats; a sample count other
than the one stated is refused. Functional tests
(`test_carrier_diagnostic_output.cpp`, `test_disc_output.cpp` and the audio
and EFM runs): the decoded sample count; re-running from the resolved
project gives the same bytes; a run's bytes do not depend on the thread
count; `format: s16` holds the same samples as `.ddd.flac`. The round-trip
tests (`test_round_trip.cpp`) decode `.ddd.flac` with the pinned ld-decode.

## Diagnostic tap

None: the output is the file.

## Open items

- `.lds` (10-bit packed) and `.ldf` (Ogg FLAC) are not written; nothing
  reads only those.

## PAL (IEC 60856)

The resolved project's `resolved.video_standard` is implemented
([PAL plan](../pal-parity-plan.md) Task 2.6), and so are PAL video runs
(Task 3.5). The writer is
standard-neutral: the formats and the DdD word mapping do not depend on
the standard. ld-decode reads a PAL `.ddd.flac` or `.s16` at the same
40 MHz; the
standard is given to it on its command line, not in the file.

### Physical process

As NTSC.

### Sources

As NTSC.

### Model and equations

The RF is unchanged. The **resolved project** records the run's standard:

- `resolved.video_standard`: `NTSC` or `PAL`, as read from the input
  `.meta` ([S1](s01-cvbs-input.md#pal-iec-60856)), in the `resolved:`
  block. It is output only: a project that sets a top-level
  `video_standard` is a validation error (plan Task 1.4), and a rerun on
  input of the other standard is an input error.
- Every omitted key's default, as resolved for that standard (plan
  Task 2.6), so a rerun from the resolved project gives the same bytes on
  either standard.

### Parameters

None beyond the output paths.

### Assumptions and approximations

None: the mapping is exact.

### Input/output contract

As NTSC. A PAL file holds 1 600 000 words per frame (S13).

### Project YAML block

As NTSC.

### Ideal setting

Not applicable.

### Verification

As NTSC, with PAL cases: the resolved project of a PAL run has
`video_standard: PAL`, an NTSC run's `video_standard: NTSC`; a project
that sets `video_standard` is refused; rerunning a PAL run from its
resolved project gives the same bytes.

### Diagnostic tap

None.

### Open items

None for PAL.
