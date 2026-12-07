# RF File

Step 20 of 20 · Capture · previous: [RF capture](rf-capture.md) · back to the [Mastering flow](mastering-flow.md)

## In real capture

The capture application writes the converter's samples to a file, which ld-decode reads.

## What ld-creator does

The samples are written to `output.rf_path`, which must end in `.s16`, as signed 16-bit little-endian words with no header, at 40 MHz: the `.s16` format ld-decode reads by default (ld-decode's command-line interface; `-f` sets another rate). The format and rate are the same for PAL and NTSC. The file does not record the standard (the resolved project does), so ld-decode is told it on its command line (`--PAL` or `--NTSC`).

| Capture profile | Stored word |
|-----------------|-------------|
| `domesday_duplicator` | \(64\,(c - 512)\) for code \(c\): byte for byte an uncompressed Domesday Duplicator capture (`.ddd.s16`) |
| `ideal` | the signed 16-bit code |

Beside the RF, ld-creator writes the **resolved project** (the RF path with `.s16` replaced by `.resolved.yaml`): every key with its effective value, the video standard read from the input (`resolved.video_standard`), the hashes of the input and the RF, and the measured capture level. Running the resolved project reproduces the RF byte for byte, whatever the thread count.

### The equations

Each code \(c\) from the [converter](rf-capture.md#the-equations) becomes one 16-bit word \(w\):

\[
w_\text{DdD} = 64\,(c - 512), \qquad w_\text{ideal} = c
\]

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(c\) | The converter's code | 0–1023 (`domesday_duplicator`); −32768 to 32767 (`ideal`) | [RF capture](rf-capture.md#the-equations) |
| 512 | The 10-bit converter's mid-scale code, stored as 0 | 512 | DomesdayDuplicator repository (commit `0f015fa0c5d7`), `docs/content/capture-gui/capture-files.md` and `ddd-gui/tests/unit/test_sample_format.cpp` |
| 64 | Scale from 10 to 16 bits, \(2^{16}/2^{10}\) | 64 | as above |

So codes 0, 512 and 1023 are stored as −32768, 0 and 32704 (from the equation above). Combined with the converter's rounding, an unclipped sample \(u\) of the converter's input is stored as \(w_\text{DdD} = 64\,\bigl(\operatorname{round}(512 + 512\,u) - 512\bigr)\): the `ideal` word rounded to a step of 64. Each word is written as two bytes, the low byte first, with no header:

\[
\text{byte}_{2n} = w[n] \bmod 256, \qquad \text{byte}_{2n+1} = \lfloor w[n] / 256 \rfloor \bmod 256
\]

taking \(w\) in two's complement, at \(F_s\) = 40 MHz, so a file of \(N\) samples is \(2N\) bytes long. A disc run (`output.mode: disc`) of \(F\) frames at the frame rate \(f_\text{frame}\) has

\[
N = \left\lceil \frac{F\, F_s}{f_\text{frame}} \right\rceil
\]

samples: exactly 1 600 000 per frame on PAL (25 Hz), and \(4\,004\,000/3\) per frame on NTSC (30000/1001 Hz), rounded up over the whole run.

### Numerical settings

| Setting | Value | Why |
|---------|-------|-----|
| Word | Signed 16-bit, little-endian, mono, no header | ld-decode's default `.s16` input (ld-decode's command-line interface) and the DomesdayDuplicator's uncompressed capture format (`capture-files.md`); the mapping is exact, so it adds no error |
| Out-of-range code | Rejected with an error | Model choice. The converter clamps every code into range, so this only catches a fault |

## Settings

| Block | Keys |
|-------|------|
| [`output`](../reference/project-file.md#output) | `rf_path`, `mode` |

## Technical detail

- [RF output](../reference/rf-output.md): the file format and the modulation parameters.
- [S14 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s14-rf-sample-writer.md){target="_blank"}.
