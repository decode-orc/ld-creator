# Input Files

ld-creator reads files laid out by the [CVBS file format specification](https://github.com/decode-orc/cvbs-file-format-specification){target="_blank"}, as written by videosynth. All files share a base name, and the project's [`input.video_path`](project-file.md#input) names the `.cvbs`.

| File | Required | Contents | Status |
|------|----------|----------|--------|
| `<base>.cvbs` | Yes | Composite video samples | Read |
| `<base>.meta` | Yes | SQLite metadata: video standard, sample encoding, signal state, frame count | Read |
| `<base>_audio_<pair>.wav` | With [`input.audio_pair`](project-file.md#input) | 48 kHz / 24-bit stereo audio. The named pair becomes analogue channels I (left) and II (right) | Read, checked and recorded |
| `.efm` named by [`input.efm_path`](project-file.md#input) | With `input.efm_path` | EFM t-values (T3–T11): digital audio or data | Read, checked and recorded |
| `<efm_path>.meta` | With `.efm` | SQLite index of the EFM stream's t-values per video frame | Read and checked |


## Video

The `cvbs_file` row of the `.meta` must declare:

| Field | Accepted values | Why |
|-------|-----------------|-----|
| `preset` | `NTSC`, `PAL` | The two LaserVision standards: IEC 60857 (NTSC) and IEC 60856 (PAL). `PAL_M`, `SECAM` and any other preset are refused. The preset sets the run's [video standard](project-file.md#video-standard) |
| `signal_type` | `composite` | A LaserVision disc records composite video; Y/C input is not accepted |
| `signal_state_preset` | `STANDARD_STABLE_LOCKED`, `STANDARD_STABLE_UNLOCKED` | The samples must be at 4fsc and time-base stable, so every frame has the standard's sample count and the stored origin holds |
| `sample_encoding_preset` | NTSC: `CVBS_U10_4FSC`, `CVBS_U16_4FSC`, `CVBS_S16_4FSC`, `CVBS_TPG21_4FSC`. PAL: `CVBS_U10_4FSC`, `CVBS_S16_4FSC` | The 4fsc encodings with a defined level mapping. On PAL, `CVBS_U16_4FSC` and `CVBS_TPG21_4FSC` cannot store the IEC 60856 §9.1.2 pilot burst, whose trough lies below sync (below) |

The `.cvbs` must hold whole frames of 16-bit words:

| Standard | Samples per frame | Bytes per frame | Source |
|----------|-------------------|-----------------|--------|
| NTSC | 477 750: 910 per line × 525 lines, line-locked | 955 500 | CVBS specification, `NTSC` preset |
| PAL | 709 379, exactly 1/25 s at 4fsc. Not line-locked: a line is 1135.0064 samples on average | 1 418 758 | CVBS specification, `PAL` preset |

A partial final frame is an error naming the frame; so is a frame count that disagrees with `number_of_sequential_frames`, when the metadata gives one.

### Levels

Each stored word is decoded to the 10-bit value \( v \) as its encoding defines (CVBS specification, sample encoding presets), then converted to the standard's level unit. Values outside 0–1023, such as the LaserVision VBI burst below sync tip that `CVBS_S16_4FSC` can carry, or the PAL pilot burst, keep their value and sign; they are not clamped. The `.meta` `black_level` override does not affect the conversion, because black is a picture level, not a reference of the scale.

**NTSC: IRE.** Blanking is code 240 and white 800 (SMPTE 244M-2003 §4.2.1), on the IEC 60857 §9.1.6 scale of 100 IRE from blanking to white:

\[ \text{IRE} = 100 \cdot \frac{v - 240}{800 - 240} \]

So sync tip (16) is −40 IRE, black (282) +7.5 IRE and white (800) 100 IRE.

**PAL: mV.** Blanking (and black, which has no set-up) is code 256 and white 844 (CVBS specification, `PAL` preset), and blanking to white is 700 mV:

\[ \text{mV} = 700 \cdot \frac{v - 256}{844 - 256} = (v - 256) \cdot \tfrac{25}{21} \]

so each code is 25/21 mV. Sync tip (4) is −300 mV, blanking 0 mV and white (844) 700 mV. The IEC 60856 §9.2.2–§9.2.3 percentage scale, sync tip 0 %, blanking 30 %, white 100 %, is \( 30 + \text{mV}/10 \).

**The PAL pilot burst.** IEC 60856 §9.1.2 adds a 3.75 MHz (240 fH) pilot burst of 600 mV peak-to-peak, ± 10 %, on every sync pulse, centred on sync tip, so its trough is at about −600 mV, code −248. It is part of the recorded video (§9.1.1), so it must already be in the input, as videosynth writes it with `laserdisc: {pilot_burst: true}`; ld-creator neither adds nor checks it. Only two encodings can store a value that far below code 0:

| Encoding | Lowest storable value | PAL pilot burst |
|----------|-----------------------|-----------------|
| `CVBS_U10_4FSC` | code −32 768 | stored |
| `CVBS_S16_4FSC` | code −768 (−1219 mV) | stored |
| `CVBS_U16_4FSC` | code 0 (−304.8 mV) | clipped at sync: refused |
| `CVBS_TPG21_4FSC` | code −4 (−309.5 mV) | clipped at sync: refused |

### Timing

ld-creator's time origin, \( t = 0 \), is 0H (the half-amplitude point of the leading sync edge) of frame line 1 of the first frame read. Stored sample \( n \), counted from the first sample read, is at

| Standard | Time of sample \( n \) | 4fsc | Source |
|----------|-----------------------|------|--------|
| NTSC | \( t = (n + 57/90) / 4f_{sc} \) | 14 318 181.8 Hz (910 fH) | Sample 0 of each stored line is the first sampling instant at or after that line's 0H (CVBS specification, "Stored Frame and Line Origin"), and 0H falls 57/90 of a sample period before it (the same section, from SMPTE 244M-2003 §3.1–§3.2 sampling phase) |
| PAL | \( t = (n + \tfrac{1}{2}) / 4f_{sc} \) | 17 734 475 Hz (709 379/625 fH, fH = 15 625 Hz) | The first stored sample of each frame is the first sampling instant after 0H of frame line 1, and 0H falls midway between two samples (CVBS specification, "Stored Frame and Line Origin", `PAL` preset) |

PAL lines are not a whole number of samples, so on PAL the origin rule holds at each frame, not each line: 0H of frame line \( L \) of frame \( k \) is at \( t = k/25\ \text{s} + (L - 1)/f_H \), and moves 4/625 of a sample later in the sample grid per line (**Derived**).

## Analogue audio

Analogue audio is read on both standards. The WAV must be in the CVBS specification's audio format:

| Property | Accepted value |
|----------|----------------|
| Container | RIFF, or RF64 with its `ds64` chunk first (EBU Tech 3306). `JUNK`, `LIST` and other chunks are skipped (CVBS specification, audio data) |
| `fmt ` chunk | 16 bytes: PCM (format tag 1), 2 channels, 48 000 Hz, 24-bit, block align 6 |
| Sample count, NTSC | Exactly offset(*N*) for the video's *N* frames: 8008 per 5 frames, as 1602, 1601, 1602, 1601, 1602 (CVBS specification, "Synchronous Audio": 48 kHz locked to 30000/1001 Hz frames) |
| Sample count, PAL | Exactly offset(*N*) = 1920·*N* for the video's *N* frames: 1920 per frame (CVBS specification, "Synchronous Audio": 48 kHz locked to 25 Hz frames) |

The `.meta` must have an `audio_channel_pair` row for the pair. A WAV shorter than the run is an error naming the first short frame; one of any other length is an error giving the length the specification requires.

Each 24-bit code *c* is the fraction of full scale \( x = c / 2^{23} \), so full scale is ±1.0 (**Model choice**: the code's own scale, with no gain). The first audio sample is synchronous with the first stored video sample of frame 0 (CVBS specification, "Audio–Video Synchronisation"), so on a run from frame *F*, WAV sample *m* is at (**Derived** from that rule and the video origins above)

| Standard | Time of WAV sample *m* | First sample of the run |
|----------|------------------------|-------------------------|
| NTSC | \( t_m = \dfrac{57/90}{4 f_{sc}} + \dfrac{m - 8008F/5}{48\,000\ \text{Hz}} \) | \( \lceil 8008F/5 \rceil \) |
| PAL | \( t_m = \dfrac{1/2}{4 f_{sc}} + \dfrac{m - 1920F}{48\,000\ \text{Hz}} \) | \( 1920F \) |

On NTSC a frame starts between two audio samples unless *F* is a multiple of 5; the exact time is kept. On PAL every frame starts on an audio sample. The run's samples are those with \( 0 \le t_m < T_\text{run} \). The run also reads 21 samples on each side of them, from the file where it has them, because the band-limited interpolation of the [audio pre-emphasis](../mastering-process/audio-pre-emphasis.md) reaches 20 samples either way (**Model choice**: the interpolator's half-width, plus one). A run that starts or ends mid-programme therefore sees the programme continue, not a step to silence. Only samples beyond the end of the file are taken as 0.

The programme is recorded as given: nothing is filtered, limited or resampled. `--validate` scans the run's pre-emphasised programme against the ±150 kHz deviation limit (IEC 60857 §8.1 on NTSC, IEC 60856 §8.1 on PAL), and a programme beyond it is an error naming the first frame that reaches it, unless it is allowed (see [`audio_subcarrier_modulator`](project-file.md#audio_subcarrier_modulator)). At the default ±100 kHz for full scale, a full-scale tone reaches the limit at 2.37 kHz, where the 75 µs pre-emphasis gain \( \lvert 1 + j\omega t_1 \rvert \) reaches 1.5 (**Derived**: \( f = \sqrt{1.25}/(2\pi \cdot 75\ \mu\text{s}) \)).

## EFM

EFM is read on NTSC and PAL runs. The `.efm` and its `.efm.meta` follow the CVBS specification's EFM extension. Each byte holds a t-value in bits 3–0 and the producer's doubt in bits 7–4. The index must:

- have `user_version` 1 or later;
- reference the video `.meta`'s `cvbs_file_id` in every row;
- have one row for each of the video's frames, 0 to *N* − 1, so the stream has the video's frame count;
- have contiguous `t_value_offset`s from 0, whose counts sum to the `.efm`'s size.

The stream is the encoder's output, the truth that ld-decode is measured against, so it must also:

- have doubt 0 on every t-value;
- have every t-value within T3–T11;
- fit the channel-bit clock of IEC 60857 Amendment 2 §13.2 (IEC 60856 Amendment 2 §13.2 on PAL), 4 321 800 bit/s on both standards. Video frame *k* spans the EFM frames from \( A_k = \lfloor S_k / 6 \rfloor \) (6 stereo samples and 588 channel bits per EFM frame, IEC 60908), where \( S_k \) is the number of 44.1 kHz samples before frame *k*, from videosynth's `.efm` timing contract. On NTSC a frame has 1472 or 1471 samples, 147 147 per 100 frames. On PAL every frame has exactly 1764 samples (\( F_s = \tfrac{1764}{625} f_H \), IEC 60856 Amendment 2 §13.2), so 294 EFM frames and 172 872 channel bits, and \( A_k = 294k \): frame *k*'s span starts at channel bit 172 872 *k*. Each row's t-values must end within the last 11 channel bits of its span, and the file's last row must end exactly at its span's end;
- at a gap, frames that carry no EFM (EFM data), have only the t-value that closes the stream in the gap's first row, ending exactly at that frame's span start, and no t-values in the gap's other rows. A gap at the start of the stream has only empty rows.

Channel bit 0 is the first bit of the first frame sync, at frame 0's first stored video sample: on NTSC 57/90 of a 4fsc sample after 0H, on PAL the stored origin, ½ of a 4fsc sample after 0H of frame line 1 (see [Timing](#timing)). After a gap, the stream restarts at the first EFM frame of the next frame that carries EFM. These are the rules of videosynth's `.efm` timing contract, the same on both standards. Errors name the frame and the byte offset of the t-value.

On PAL, `input.efm_path` cannot be combined with `input.audio_pair`: a PAL disc with EFM records no analogue audio subcarriers (IEC 60856 Amendment 2 §13.4), and a project that names both is a validation error that `allow_out_of_tolerance` cannot waive (see [Troubleshooting](../misc/troubleshooting.md#analogue-audio-and-efm)). `--validate` on `tests/functional/projects/pal_efm_inputs.yaml` prints `EFM: …pal_efm_audio.efm (7 frames indexed)`.

