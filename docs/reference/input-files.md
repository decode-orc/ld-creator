# Input Files

ld-creator reads files laid out by the [CVBS file format specification](https://github.com/decode-orc/cvbs-file-format-specification){target="_blank"}, as written by videosynth. All files share a base name, and the project's [`input.video_path`](project-file.md#input) names the `.cvbs`.

| File | Required | Contents | Status |
|------|----------|----------|--------|
| `<base>.cvbs` | Yes | Composite video samples | Read |
| `<base>.meta` | Yes | SQLite metadata: video standard, sample encoding, signal state, frame count | Read |
| `<base>_audio_<pair>.wav` | With [`input.audio_pair`](project-file.md#input) | 48 kHz / 24-bit stereo audio. The named pair becomes analogue channels I (left) and II (right) | Read, checked and recorded |
| `.efm` named by [`input.efm_path`](project-file.md#input) | With `input.efm_path` | EFM t-values (T3–T11): digital audio or data | Read and checked; not yet recorded |
| `<efm_path>.meta` | With `.efm` | SQLite index of the EFM stream's t-values per video frame | Read and checked |

!!! warning "EFM is not recorded yet"
    `--validate` reads and checks the EFM stream as described below. A run that names one stops with an error, because the stage that puts it on the disc is not implemented yet. The analogue audio is recorded.

## Video

The `cvbs_file` row of the `.meta` must declare:

| Field | Accepted values | Why |
|-------|-----------------|-----|
| `preset` | `NTSC` | IEC 60857 (NTSC) is the first standard implemented |
| `signal_type` | `composite` | A LaserVision disc records composite video; Y/C input is not accepted |
| `signal_state_preset` | `STANDARD_STABLE_LOCKED`, `STANDARD_STABLE_UNLOCKED` | The samples must be at 4fsc and time-base stable, so every line is 910 samples and the stored line origin holds |
| `sample_encoding_preset` | `CVBS_U10_4FSC`, `CVBS_U16_4FSC`, `CVBS_S16_4FSC`, `CVBS_TPG21_4FSC` | The 4fsc encodings with a defined level mapping |

The `.cvbs` must hold whole frames of 477 750 samples (955 500 bytes). A partial final frame is an error naming the frame; so is a frame count that disagrees with `number_of_sequential_frames`, when the metadata gives one.

### Conversion to IRE

Each stored word is decoded to the 10-bit value *v* as its encoding defines, then converted to IRE with SMPTE 244M-2003 §4.2.1 levels (blanking 240, white 800):

IRE = 100 · (*v* − 240) / 560

So sync tip (16) is −40 IRE, black (282) +7.5 IRE and white (800) 100 IRE. Values outside 0–1023, such as the LaserVision VBI burst below sync tip that `CVBS_S16_4FSC` can carry, keep their value and sign; they are not clamped. The `.meta` `black_level` override does not affect the conversion, because black is a picture level, not a reference of the IRE scale.

### Timing

Sample 0 of each stored line is the first sampling instant at or after that line's 0H (the CVBS specification's stored-line alignment), so 0H falls 57/90 of a sample period before it. ld-creator's time origin is 0H of frame line 1 of the first frame read.

## Analogue audio

The WAV must be in the CVBS specification's audio format:

| Property | Accepted value |
|----------|----------------|
| Container | RIFF, or RF64 with its `ds64` chunk first (EBU Tech 3306). `JUNK`, `LIST` and other chunks are skipped |
| `fmt ` chunk | 16 bytes: PCM (format tag 1), 2 channels, 48 000 Hz, 24-bit, block align 6 |
| Sample count | Exactly offset(*N*) for the video's *N* frames: 8008 per 5 frames, as 1602, 1601, 1602, 1601, 1602 |

The `.meta` must have an `audio_channel_pair` row for the pair. A WAV shorter than the run is an error naming the first short frame; one of any other length is an error giving the length the specification requires.

Each 24-bit code *c* is the fraction of full scale \( x = c / 2^{23} \), so full scale is ±1.0. The first audio sample is synchronous with the first stored video sample of frame 0, so on a run from frame *F*, WAV sample *m* is at

\[ t_m = \frac{57/90}{4 f_{sc}} + \frac{m - 8008F/5}{48\,000\ \text{Hz}} \]

A frame starts between two audio samples unless *F* is a multiple of 5; the exact time is kept. The run's samples are those with \( 0 \le t_m < T_\text{run} \), from sample \( \lceil 8008F/5 \rceil \). The run also reads 21 samples on each side of them, from the file where it has them, because the band-limited interpolation of the [audio pre-emphasis](../mastering-process/signal-combination.md#audio-pre-emphasis) reaches 20 samples either way. A run that starts or ends mid-programme therefore sees the programme continue, not a step to silence. Only samples beyond the end of the file are taken as 0.

The programme is recorded as given: nothing is filtered, limited or resampled. `--validate` scans the run's pre-emphasised programme against the IEC 60857 §8.1 limit of ±150 kHz deviation, and a programme beyond it is an error naming the first frame that reaches it, unless it is allowed (see [`audio_subcarrier_modulator`](project-file.md#audio_subcarrier_modulator)). At the default ±100 kHz for full scale, a full-scale tone reaches the limit at 2.37 kHz.

## EFM

The `.efm` and its `.efm.meta` follow the CVBS specification's EFM extension. Each byte holds a t-value in bits 3–0 and the producer's doubt in bits 7–4. The index must:

- have `user_version` 1 or later;
- reference the video `.meta`'s `cvbs_file_id` in every row;
- have one row for each of the video's frames, 0 to *N* − 1, so the stream has the video's frame count;
- have contiguous `t_value_offset`s from 0, whose counts sum to the `.efm`'s size.

The stream is the encoder's output, the truth that ld-decode is measured against, so it must also:

- have doubt 0 on every t-value;
- have every t-value within T3–T11;
- fit the channel-bit clock of IEC 60857 Amendment 2 §13.2, 4 321 800 bit/s. Video frame *k* spans the EFM frames from \( A_k = \lfloor S_k / 6 \rfloor \), where \( S_k \) is the number of 44.1 kHz samples before frame *k* (1472 or 1471 per frame, 147 147 per 100 frames). Each row's t-values must end within the last 11 channel bits of its span, and the file's last row must end exactly at its span's end;
- at a gap, frames that carry no EFM (EFM data), have only the t-value that closes the stream in the gap's first row, ending exactly at that frame's span start, and no t-values in the gap's other rows. A gap at the start of the stream has only empty rows.

Channel bit 0 is the first bit of the first frame sync, at frame 0's first stored video sample. After a gap, the stream restarts at the first EFM frame of the next frame that carries EFM. These are the rules of videosynth's `.efm` timing contract. Errors name the frame and the byte offset of the t-value.

