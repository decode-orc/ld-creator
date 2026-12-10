# RF File

Step 20 of 20 · Capture · previous: [RF capture](rf-capture.md) · back to the [Mastering flow](mastering-flow.md)

## In real capture

The capture application writes the converter's samples to a file, which ld-decode reads. The Domesday Duplicator's application writes them as a FLAC file, `.ddd.flac`, compressed without loss to about a quarter of the size of the 16-bit words.

## What ld-creator does

Each sample becomes a signed 16-bit word, at 40 MHz, written to `output.rf_path` in one of two formats, chosen by `output.format`. Both hold the same words:

| `output.format` | `rf_path` ends in | File |
|-----------------|-------------------|------|
| `ddd_flac` (default) | `.ddd.flac` | The Domesday Duplicator's capture file: native FLAC, mono, 16 bits, compressed without loss at FLAC's level 8 ([RF output](../reference/rf-output.md#the-dddflac-file)) |
| `s16` | `.s16` | The words with no header, little-endian: the `.s16` format ld-decode reads by default (ld-decode's command-line interface; `-f` sets another rate) |

ld-decode reads either by its name's ending. The format and rate are the same for PAL and NTSC. The file does not record the standard (the resolved project does), so ld-decode is told it on its command line (`--PAL` or `--NTSC`).

| Capture profile | Stored word |
|-----------------|-------------|
| `domesday_duplicator` | \(64\,(c - 512)\) for code \(c\): the words of a Domesday Duplicator capture |
| `ideal` | the signed 16-bit code |

Beside the RF, ld-creator writes the **resolved project** (the RF path with `.ddd.flac` or `.s16` replaced by `.resolved.yaml`): every key with its effective value, the video standard read from the input (`resolved.video_standard`), the hashes of the input and the RF, and the measured capture level. The RF has two hashes: `rf_sha256`, of the file, and `rf_samples_sha256`, of its words as an `.s16` file's bytes. Running the resolved project reproduces the words, so `rf_samples_sha256`, whatever the thread count; the same build also reproduces the file byte for byte. A `.ddd.flac`'s bytes depend on the FLAC encoder's version and name the build that wrote it, so another build may write different bytes for the same words.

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

taking \(w\) in two's complement, at \(F_s\) = 40 MHz, so an `.s16` of \(N\) samples is \(2N\) bytes long. These bytes are what `rf_samples_sha256` hashes, in either format. A disc run (`output.mode: disc`) of \(F\) frames at the frame rate \(f_\text{frame}\) has

\[
N = \left\lceil \frac{F\, F_s}{f_\text{frame}} \right\rceil
\]

samples: exactly 1 600 000 per frame on PAL (25 Hz), and \(4\,004\,000/3\) per frame on NTSC (30000/1001 Hz), rounded up over the whole run.

### Numerical settings

| Setting | Value | Why |
|---------|-------|-----|
| Word | Signed 16-bit, mono | The DomesdayDuplicator's capture word (`capture-files.md`); the mapping is exact, so it adds no error |
| `.s16` layout | Little-endian, no header | ld-decode's default `.s16` input (ld-decode's command-line interface) |
| `.ddd.flac` encoding | Native FLAC, compression level 8, sample-rate field 40 000 Hz | The DomesdayDuplicator's capture file (`ddd-gui/src/capture/flac_writer.cpp`, `capture_format.h`); FLAC is lossless, so the words decode exactly; FLAC's rate field cannot hold 40 MHz, and 40 000 is the label ld-decode's `ld-compress` and the DomesdayDuplicator both use |
| Out-of-range code | Rejected with an error | Model choice. The converter clamps every code into range, so this only catches a fault |

## Settings

| Block | Keys |
|-------|------|
| [`output`](../reference/project-file.md#output) | `rf_path`, `mode`, `format` |

## Technical detail

- [RF output](../reference/rf-output.md): the file format and the modulation parameters.
- [S14 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s14-rf-sample-writer.md){target="_blank"}.
