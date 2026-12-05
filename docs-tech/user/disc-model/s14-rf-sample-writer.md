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

## Model and equations

| Profile | Stored word |
|---------|-------------|
| `domesday_duplicator` | `w = (c − 512) × 64`, as a real DdD `.ddd.s16` holds |
| `ideal` | `w` = the signed 16-bit code from S13 |

So a `domesday_duplicator` file is byte-for-byte in the format of an
uncompressed DdD capture.

Alongside the RF, S14 writes the **resolved project**: the effective
configuration with every key, as described in
[docs/reference/project-file.md](../../../docs/reference/project-file.md#the-resolved-project).

## Parameters

None beyond the output paths.

## Assumptions and approximations

None: the mapping is exact.

## Input/output contract

- **In:** D10. **Out:** the `.s16` file named by `output.rf_path`, and the
  resolved project beside it.

## Project YAML block

`output` (see [docs/reference/project-file.md](../../../docs/reference/project-file.md#output)):
`rf_path` and `mode`.

## Ideal setting

Not applicable.

## Verification

Unit tests: codes 0, 512 and 1023 map to −32768, 0 and 32704. Functional
tests (`test_carrier_diagnostic_output.cpp`, `test_disc_output.cpp`): the
file length is 2 bytes × samples; re-running from the resolved project gives
the same bytes; a disc run's bytes do not depend on the thread count.

## Diagnostic tap

None: the output is the file.

## Open items

- Compressed `.ddd.flac` output (DdD's native format) is possible later; not
  needed for ld-decode.

## PAL (IEC 60856)

The resolved project's `resolved.video_standard` is implemented
([PAL plan](../pal-parity-plan.md) Task 2.6), and so are PAL video runs
(Task 3.5). The writer is
standard-neutral: the `.s16` format and the DdD word mapping do not depend
on the standard. ld-decode reads a PAL `.s16` at the same 40 MHz; the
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
