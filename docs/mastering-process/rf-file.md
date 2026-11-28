# RF File

Step 14 of 14 · Capture · previous: [RF capture](rf-capture.md) · back to the [Mastering flow](mastering-flow.md)

## In real capture

The capture application writes the converter's samples to a file, which ld-decode reads.

## What ld-creator does

The samples are written to `output.rf_path` as signed 16-bit little-endian words with no header, at 40 MHz: the `.s16` format ld-decode reads by default.

| Capture profile | Stored word |
|-----------------|-------------|
| `domesday_duplicator` | \(64\,(c - 512)\) for code \(c\): byte for byte an uncompressed Domesday Duplicator capture |
| `ideal` | the signed 16-bit code |

Beside the RF, ld-creator writes the **resolved project**: every key with its effective value, the hashes of the input and the RF, and the measured capture level. Running the resolved project reproduces the RF byte for byte, whatever the thread count.

### The equations

Each code \(c\) from the [converter](rf-capture.md#the-equations) becomes one 16-bit word \(w\):

\[
w_\text{DdD} = 64\,(c - 512), \qquad w_\text{ideal} = c
\]

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(c\) | The converter's code | 0–1023 (`domesday_duplicator`); −32768 to 32767 (`ideal`) | [RF capture](rf-capture.md#the-equations) |
| 512 | The 10-bit converter's mid-scale code, stored as 0 | — | DomesdayDuplicator `capture-files.md` and `test_sample_format.cpp`; register [`S14.ddd_word`](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/parameter-register.md){target="_blank"} |
| 64 | Scale from 10 to 16 bits, \(2^{16}/2^{10}\) | — | as above |

So codes 0, 512 and 1023 are stored as −32768, 0 and 32704. Combined with the converter's rounding, an unclipped sample \(u\) of the converter's input is stored as \(w_\text{DdD} = 64\,\operatorname{round}(512\,u)\): the `ideal` word rounded to a step of 64. Each word is written as two bytes, the low byte first, with no header:

\[
\text{byte}_{2n} = w[n] \bmod 256, \qquad \text{byte}_{2n+1} = \lfloor w[n] / 256 \rfloor \bmod 256
\]

taking \(w\) in two's complement, at \(F_s\) = 40 MHz, so a file of \(N\) samples is \(2N\) bytes long.

### Numerical settings

| Setting | Value | Why |
|---------|-------|-----|
| Word | Signed 16-bit, little-endian, mono, no header | ld-decode's default `.s16` input (register [`S14.format`](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/parameter-register.md){target="_blank"}); the mapping is exact, so it adds no error |
| Out-of-range code | Rejected with an error | The converter clamps every code into range, so this only catches a fault |

## Settings

| Block | Keys |
|-------|------|
| [`output`](../reference/project-file.md#output) | `rf_path`, `mode` |

## Technical detail

- [RF output](../reference/rf-output.md): the file format and the modulation parameters.
- [S14 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s14-rf-sample-writer.md){target="_blank"}.
