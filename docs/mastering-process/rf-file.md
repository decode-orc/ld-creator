# RF File

Step 14 of 14 · Capture · previous: [RF capture](rf-capture.md) · back to the [Mastering flow](mastering-flow.md)

## In real capture

The capture application writes the converter's samples to a file, which ld-decode reads.

## What ld-creator does

The samples are written to `output.rf_path` as signed 16-bit little-endian words with no header, at 40 MHz: the `.s16` format ld-decode reads by default.

| Capture profile | Stored word |
|-----------------|-------------|
| `domesday_duplicator` | (code − 512) × 64: byte for byte an uncompressed Domesday Duplicator capture |
| `ideal` | the signed 16-bit code |

Beside the RF, ld-creator writes the **resolved project**: every key with its effective value, the hashes of the input and the RF, and the measured capture level. Running the resolved project reproduces the RF byte for byte, whatever the thread count.

## Settings

| Block | Keys |
|-------|------|
| [`output`](../reference/project-file.md#output) | `rf_path`, `mode` |

## Technical detail

- [RF output](../reference/rf-output.md): the file format and the modulation parameters.
- [S14 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s14-rf-sample-writer.md){target="_blank"}.
