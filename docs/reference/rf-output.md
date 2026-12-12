# RF Output

!!! warning "Partly implemented"
    The RF carries the video signal of either standard, NTSC (IEC 60857) or PAL (IEC 60856), as the input's `.meta` gives it. With `input.audio_pair` it also carries the two analogue audio channels, on both standards. With `input.efm_path` it carries the EFM digital channel, on both standards. On PAL a disc carries the analogue subcarriers or the EFM, never both (IEC 60856 Amendment 2 §13.4): a PAL project that names both is a validation error.

## File formats

ld-creator writes a format that ld-decode reads directly, chosen by [`output.format`](project-file.md#output); `output.rf_path` must end in its extension:

| Extension | `output.format` | Format | Status |
|-----------|-----------------|--------|--------|
| `.ddd.flac` | `ddd_flac` (default) | The Domesday Duplicator's capture file: the words below in native FLAC, mono, 16 bits, compressed without loss | Written |
| `.s16` | `s16` | The words below, signed 16-bit little-endian, mono, no header (ld-decode's raw input format) | Written |
| `.lds` | none | 10-bit packed samples, the Domesday Duplicator's older capture format | Not written |
| `.ldf` | none | Ogg FLAC, ld-decode's `ld-compress` format | Not written |

Both formats hold the same words, so ld-decode decodes them alike; it picks its reader by the name's ending (`.flac` or `.s16`).

The sample rate is **40 MHz**, the Domesday Duplicator's (its hardware guide) and what ld-decode expects unless told otherwise with `--inputfreq`. Sample \( n \) is at \( n / 40\ \text{MHz} \) from 0H of line 1 of the first frame read (**Model choice**: the capture starts at the run's time origin), and the file holds every sample before the end of the last frame:

| Standard | Samples for \( F \) frames | One frame | Source |
|----------|---------------------------|-----------|--------|
| NTSC | \( \lceil F \cdot 4\,004\,000 / 3 \rceil \) | 1 334 667 | **Derived**: 40 MHz × 1001/30 000 s per frame, SMPTE 170M-2004 |
| PAL | \( 1\,600\,000 \cdot F \) | 1 600 000 | **Derived**: 40 MHz × 1/25 s per frame |

With [`playback_mechanics.playback`](project-file.md#playback_mechanicsplayback) the file holds instead every sample before the end of the playback's last field: \( \lceil N \cdot 40\ \text{MHz} \cdot T_\text{field} \rceil \) for its `field_count` \( N \).

The file does not record the standard; ld-decode is told it on its command line (`--NTSC` or `--PAL`).

### Sample words

The [`rf_capture.profile`](project-file.md#rf_capture) sets what a word holds:

| Profile | Converter code | Stored word |
|---------|----------------|-------------|
| `domesday_duplicator` | 10-bit, 0–1023, mid-scale 512 (ADS825 converter, Domesday Duplicator schematic) | \( (\text{code} - 512) \times 64 \), as an uncompressed Domesday Duplicator capture (`.ddd.s16`; Domesday Duplicator `capture-files.md`) |
| `ideal` | signed 16-bit (**Model choice**: an ideal converter) | the code itself |

The converter input \( u \) runs from −1 to +1 across its range and is quantised to \( \operatorname{round}(512 + 512u) \) or \( \operatorname{round}(32768u) \), clamped to the range (**Model choice**: the datasheet gives no per-code transitions, so a uniform quantiser is used). Clamped samples are counted, and the run warns if there are any.

### The .ddd.flac file

The file is written as the Domesday Duplicator's capture application writes one (DomesdayDuplicator `ddd-gui/src/capture/flac_writer.cpp` and `capture_format.h`), with libFLAC:

| Field | Value |
|-------|-------|
| Container | Native FLAC (the file starts `fLaC`), not Ogg |
| Channels, bits per sample | 1, 16 |
| STREAMINFO sample rate | 40 000 Hz: a label, since FLAC's field cannot hold 40 MHz; ld-decode's `ld-compress` uses the same label |
| STREAMINFO total samples | The run's sample count (table above) |
| STREAMINFO MD5 | Unset (all zeros): the file is written as a stream and not rewritten at the end; `resolved.rf_samples_sha256` covers the samples instead |
| Compression | Level 8 (4096-sample blocks) |
| Vorbis comments | `ENCODER=ld-creator <version>`, `DDD_SAMPLE_RATE_HZ=40000000` (the real rate), `DDD_DECIMATION=1` |

The file is about a quarter of the `.s16`'s size: 21–25 % on the 100-frame round-trip discs of both standards.

The resolved project records two hashes of the RF: `rf_sha256`, of the file, and `rf_samples_sha256`, of its words written as an `.s16` (for an `.s16` the two are equal). Rerunning the resolved project reproduces `rf_samples_sha256` on any build, and the file itself with the same build: the encoder's version and the `ENCODER` comment are in the file's bytes, so another build may write other bytes for the same words.

To get an `.s16` from a `.ddd.flac`, set `output.format: s16` and rerun, or decode it with the `flac` tool:

```sh
flac -d --force-raw-format --endian=little --sign=signed -o disc.s16 disc.ddd.flac
```

## Disc RF

With `output.mode: disc` (the default), *u* is the capture device's input: the player RF after the capture profile's filters, scaled so that the whole run's peak-to-peak is `level_fraction` of full scale (75 % by default, the Domesday Duplicator hardware guide's "Aim for (75%)": 768 codes with the Domesday Duplicator profile), measured in a first pass over the run (**Model choice**: the level a user sets by hand on the real device). The rest of the range is headroom, so the RF does not clip. See [Disc model](../user-manual/disc-model.md).

The disc impairments change the RF but not its length or format. Eccentricity and a time-base error move where on the track each sample is read. The first sample is still at playback time 0, and the file still ends at the end of the last frame's playback time, so the last few microseconds may read beyond the recorded track (the readout treats it as the pattern's mean, a **Model choice**). Pit geometry lowers the mean level of the photocurrent, \( 1 - m G_0 / 2 \), where \( m \) is the pit contrast and \( G_0 \) the fraction of the spot's light that falls on a long pit (**Derived**, see [optical readout](../mastering-process/optical-readout.md)). The capture level is measured from the RF itself, so it follows.

Disc defects (`disc_replicator.defects`) dim or remove the carrier where the track crosses them. They are placed on the disc, so eccentricity and a time-base error move the dropouts in the RF with the pits. The capture level is measured on the disc without its defects, as an operator sets it on the programme's RF, so away from the defects the RF is that of the same disc without them. A deep defect steps the photocurrent's mean, and its transient can reach the converter's range and clip (the run log counts the clipped samples).

## Dropout truth

A disc run with [`disc_replicator.defects`](project-file.md#disc_replicatordefects) writes `<name>.dropouts.meta` beside the RF (the RF path with its `.ddd.flac` or `.s16` replaced). It is an SQLite database in the dropout extension's schema of the CVBS file format specification (`PRAGMA user_version` 5), so a decoder's dropout list can be scored against it. It has the table `dropout_run`:

| Column | Description |
|--------|-------------|
| `cvbs_file_id` | The input `.cvbs`'s file id, from the `cvbs_file` row of its `.meta` |
| `frame_id` | The input's frame number (`input.first_frame` + the frame of the run) |
| `sample_start`, `sample_count` | The dropout's samples on the input's 4fsc clock, numbered from 0H of the frame's first line: the samples whose time lies in the dropout (NTSC origin 57/90 of a sample, PAL ½); a dropout shorter than a sample has the nearest one |
| `severity` | The defect's depth in % (100 for a modulation loss) |

Each row is a dropout of the followed track, at the time the disc was cut, with no time-base error: the truth is in the input's coordinates, where a decoder that has corrected the time base reports it. Dropouts that overlap are merged, keeping the larger severity, and a dropout over a frame boundary is split into one row per frame. A defect that only a neighbouring track crosses is not a row: it reaches the RF only through crosstalk. The resolved project records the file's SHA-256 as `resolved.dropouts_sha256`.

```sh
sqlite3 disc.dropouts.meta \
  "SELECT frame_id, sample_start, sample_count, severity FROM dropout_run ORDER BY frame_id, sample_start"
```

**Under a playback** ([`playback_mechanics.playback`](project-file.md#playback_mechanicsplayback)), the truth is of the RF as played: a dropout appears once for every read of it, clipped to that read, at its playback time, and a dropout on a stretch the spot jumps over does not appear. `frame_id` then counts the playback's frames from 0, and `sample_start` the 4fsc samples from 0H of that playback frame, so the rows are in the RF's coordinates rather than the input's. The [playback truth](#the-playback-truth) maps each playback field to the input frame read.

**A span with no signal.** When a playback's `start_up` begins further out of focus than the readout renders, the RF carries no signal until the focus servo has pulled in to the limit ([playback mechanics](../mastering-process/playback-mechanics.md#loss-of-tracking-and-start-up)). That span is a row too, with `severity` 100, written in the playback's coordinates as above, and the file is written for it even without `disc_replicator.defects`. Its hash is then `resolved.dropouts_sha256`.

**Laser rot.** With `disc_replicator.defects.rot`, the stretches of the followed track in rotted cells are written to a second table, `ld_creator_truth_span`, so that a decoder can be judged on rot apart from the dropouts: rot adds noise and loses a little signal, but is not a dropout. Its columns are `cvbs_file_id`, `frame_id`, `sample_start` and `sample_count`, in the same coordinates as `dropout_run`'s rows, and `class`, which is `rot`. The table is absent without rot, so a file for a project without it is unchanged.

```sh
sqlite3 disc.dropouts.meta \
  "SELECT frame_id, sample_start, sample_count FROM ld_creator_truth_span WHERE class = 'rot'"
```

Without a playback, since the rows are in the input's coordinates, a tool that reads the CVBS dropout extension takes the file as the input's own sidecar: copy it beside a copy of the input as `<cvbs name>.dropouts.meta`. decode-orc's CVBS source reads it so (a symbolic link to the `.cvbs` is resolved to its target's name, so copy the `.cvbs` rather than link it).

## The playback truth

A disc run with [`playback_mechanics.playback`](project-file.md#playback_mechanicsplayback) writes `<name>.playback.json` beside the RF. It says which input field each stretch of RF reads, and where the spot jumped:

| Key | Description |
|-----|-------------|
| `format`, `format_version` | `ld-creator-playback`, 1 |
| `video_standard`, `disc_format` | `ntsc` or `pal`; `cav` or `clv` |
| `input_first_frame` | `input.first_frame` |
| `field_period_s` | The field period, \( 1/(2 f_\text{frame}) \) |
| `rf_sample_rate_hz`, `rf_sample_count`, `duration_s` | The RF's rate (40 MHz), its length and the playback's length |
| `segments` | The forward reads between jumps, in playback order (below) |
| `fields` | The disc fields read, in playback order (below) |
| `splices` | The jumps, in playback order (below) |
| `disturbances` | Only when the spot leaves the track or the focus, or the spindle is off its speed: those spans, by start (below) |

Each **segment** is a stretch of playback between two jumps, over which the spot reads recording time \( \tau + \) `disc_offset_s` at playback time \( \tau \) (recording time counts from 0H of the run's first frame):

| Key | Description |
|-----|-------------|
| `start_s`, `end_s` | Its playback times |
| `disc_offset_s` | Recording time less playback time |
| `first_rf_sample`, `end_rf_sample` | Its RF samples: the first at or after `start_s`, and the first at or after `end_s` |
| `first_played_audio_sample`, `end_played_audio_sample` | With analogue audio: its samples in the [played audio](#the-played-audio) |
| `first_input_audio_sample` | With analogue audio: the input WAV's sample that the first of them plays |
| `first_efm_bit`, `end_efm_bit` | With EFM: the EFM channel bits it reads, counted as the input `.efm`'s placement counts them, from channel bit 0 of the file's frame 0 (a CD decoder's input splices from one segment's span to the next) |
| `first_played_t_value`, `end_played_t_value` | With EFM: its t-values in the [played EFM](#the-played-efm) |
| `first_whole_run_bit`, `end_whole_run_bit` | With EFM: the channel bits of those t-values, from the start of the first to the end of the last. The bits of the segment outside them belong to runs a jump cuts. With no whole run, the segment's own span |
| `speed_start`, `hold_s`, `ramp_s` | Only for a segment read at a speed other than nominal, a `start_up`: the speed at the start s₀ as a fraction of nominal, how long it holds (the focus path) and the run-up's length. The spot then reads recording time \( t_s + \) `disc_offset_s` \( + W(\tau - t_s) \), with \( t_s \) = `start_s` and \( W(d) = s_0 d \) for \( d \le \) `hold_s`, \( s_0 d + (1 - s_0) T_r R(x) \) with \( x = (d - \) `hold_s`\( )/T_r \) during the run-up, \( T_r \) = `ramp_s`, and \( d - (1 - s_0)(\) `hold_s` \( + L\,T_r) \) after it. \( R \) is the integral of the run-up's speed shape and \( L = 1 - R(1) = 0.4635 \) ([playback mechanics](../mastering-process/playback-mechanics.md#loss-of-tracking-and-start-up)) |

Each **field** is one field of one input frame, as read by one segment. It is `whole` when the segment reads it from its start to its end, and partial when a jump cuts it:

| Key | Description |
|-----|-------------|
| `first_rf_sample`, `end_rf_sample` | Its RF samples |
| `frame` | The input file's frame (`input_first_frame` + the frame of the run) |
| `field` | 1 or 2 |
| `whole` | `true` when read whole |
| `on_track` | Only with `disturbances`: `true` when no part of it is in a disturbance, so it was read on the track, in focus and at nominal speed |

Each **splice** is a jump in the RF:

| Key | Description |
|-----|-------------|
| `rf_sample`, `playback_time_s` | Where it is: the first RF sample after the jump |
| `kind` | `commanded`, `unintended`, or `loop_closed` where the tracking loop closes on the nearest track after an open loop or a start-up |
| `tracks` | Revolutions jumped, outward positive; jumps at one instant are one splice |
| `from`, `to` | The disc position on either side: `frame`, `field`, `line` (1 to the lines of a frame) and `line_time_s` (the time from that line's 0H) |

A commanded jump falls at the start of a field, so its fields are whole; an unintended one may cut a field in two. With a `crossing_us`, the splice is at the landing, the end of the crossing, and the crossing itself is a disturbance. Positions are those of the locked player: the truth holds no time-base error, like the dropout truth. On CAV a jump keeps the line and its time; on CLV it moves them.

```sh
python3 -c 'import json; t = json.load(open("disc.playback.json")); print([(f["frame"], f["field"], f["whole"]) for f in t["fields"]])'
```

Each **disturbance** is a span in which the readout is not that of a player on the track, in focus and at speed ([playback mechanics](../mastering-process/playback-mechanics.md#loss-of-tracking-and-start-up)):

| Key | Description |
|-----|-------------|
| `kind` | `focus` (the start-up's focus path), `no_signal` (the part of it beyond the readout's focus limit), `run_up` (the spindle's run-up), `open_loop` (the tracking loop open, during an `open_loop` or the run-up), `crossing` (a jump's crossing) or `settling` (the tracking servo settling from a residual offset) |
| `start_s`, `end_s` | Its playback times |
| `first_rf_sample`, `end_rf_sample` | Its RF samples |

Spans of different kinds overlap: the run-up's span is also an open loop, and `no_signal` lies within `focus`. A decoder can be judged on producing no field where no field was read `on_track`, and on recovering after.

## The played audio

A disc run with a playback and analogue audio also writes `<name>.played.wav`: the input's audio as the player read it, cut and joined at the same jumps. Each 48 kHz sample is the input WAV's sample nearest the recording time the spot reads at that sample's time; past the input's ends it is silence. It is RIFF, 24-bit stereo at 48 kHz, as the input, so an audio decode of the RF can be compared with it directly.

## The played EFM

A disc run with a playback and EFM also writes `<name>.played.efm`: the input's EFM t-values as the player read them. For each segment in turn, it holds the t-values of the runs that lie wholly within the segment's channel bits, one byte each as in the input (the t-value in bits 3–0, doubt 0). The runs that a jump cuts are left out, since the player reads only part of them; a gap in the stream, where the disc carries no EFM, has no t-values, as in the input. Each segment's `first_played_t_value` and `end_played_t_value` give its part of the file, so a decode's t-values can be compared with it segment by segment, away from the splices.

```sh
python3 -c 'import json; t = json.load(open("disc.playback.json")); print([(s["first_played_t_value"], s["end_played_t_value"]) for s in t["segments"]])'
```

## Carrier-diagnostic RF

With `output.mode: carrier_diagnostic`,

\[ u = \texttt{level\_fraction} \cdot \frac{\cos\varphi(t) - s(t)}{1 + b} \]

the sum before the recording limiter (IEC 60857 Amendment 2 Figure 22; IEC 60856 Amendment 2 Figure 23): \( \varphi \) is the FM modulator's carrier phase and \( s \) the slice level of [signal combination](../mastering-process/signal-combination.md), 0 for video alone. \( b \) bounds \( \lvert s \rvert \): 0 for video alone, twice the subcarrier amplitude with analogue audio only, and 0.999 with EFM (on PAL with the EFM alone), the level calibration's limit (**Model choice**, see [signal combination](../mastering-process/signal-combination.md)). The peak-to-peak amplitude is therefore at most `level_fraction` of full scale, except where programme EFM takes \( \lvert s \rvert \) past 0.999 at some in-tolerance settings; those samples clip and are counted (for video alone exactly: 75 % by default, codes 128–896 with the Domesday Duplicator profile). No disc stage is applied: there is no readout loss, noise or capture filter. The file is **not a disc**.

## Modulation parameters

The RF follows the LaserVision standards. Every row applies to both standards, except that a PAL disc records the analogue audio or the EFM, never both (IEC 60856 Amendment 2 §13.4).

| Parameter | PAL (IEC 60856) | NTSC (IEC 60857) |
|-----------|-----------------|------------------|
| Video carrier at blanking | 7.1 MHz (§9.2.2) | 8.1 MHz (§9.2.2) |
| Video deviation | 800 kHz, blanking to white (§9.2.3) | 1.7 MHz, sync tip to white (§9.2.3) |
| Pilot burst | 3.75 MHz (240 fH) on sync, carried in the input video (§9.1.2) | none |
| Audio channel I | 683 593.75 Hz: 43.75 fH (§8) | 2.301136 MHz (§8) |
| Audio channel II | 1 066 406.25 Hz: 68.25 fH (§8) | 2.8125 MHz: 178.75 fH, which §8 gives as 2 812 499 Hz nominal (§8) |
| Audio deviation | ±100 kHz at 100 %, peak below ±150 kHz (§8.1) | ±100 kHz at 100 %, peak below ±150 kHz (§8.1) |
| Audio subcarrier level | −26 dB re main carrier (§7.2.2) | −26 dB re main carrier (§7.2.2) |
| EFM low-pass | −3 dB at 1.75 MHz (Amendment 2 §13.1.2), the recommended network of Amendment 2 Figure 24 | −3 dB at 1.75 MHz (Amendment 2 §13.1.2), the recommended network of Amendment 2 Figure 23 |
| EFM high-pass and shelf | \( t_1 \) = 75 µs, \( t_2 \) = 5 µs, \( t_3 \) = 318 ns (Amendment 2 Figure 25) | \( t_1 \) = 75 µs, \( t_2 \) = 5 µs, \( t_3 \) = 318 ns (Amendment 2 Figure 24) |
| Audio subcarrier level with EFM | not recorded (Amendment 2 §13.4) | −30 dB re main carrier (Amendment 2 §13.4) |
| EFM level | −27 ± 1 dB re main carrier during digital silence, in Figure 26's 30 kHz measurement (Amendment 2 §13.1.5) | −27 ± 1 dB re main carrier during digital silence, in Figure 25's 30 kHz measurement (Amendment 2 §13.1.5) |
| EFM channel bit rate | 4 321 800 bit/s, \( \tfrac{172\,872}{625} f_H \): 172 872 bits per frame (Amendment 2 §13.2) | 4 321 800 bit/s, \( \tfrac{343\,343}{1250} f_H \) (Amendment 2 §13.2) |

The −26 dB subcarrier level is recorded as the subcarrier amplitude \( a_A = 0.099367 \) on both standards: the level's closed form holds no frequency, so PAL's solve gives NTSC's value (see [signal combination](../mastering-process/signal-combination.md)).

The −27 dB EFM level is recorded as the EFM gain \( a_E \), solved on each standard's own digital-silence reference stream: on PAL \( a_E = 1.835808 \) with the EFM alone; on NTSC \( a_E = 1.843791 \) alone and 1.836891 with −30 dB analogue audio (see [signal combination](../mastering-process/signal-combination.md#the-level-with-efm-pal)).
