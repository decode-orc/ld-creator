# Diagnostic Taps

A **tap** writes the signal between two stages to a file, so each stage can be inspected on its own. Taps are declared in the project's [`diagnostics`](project-file.md#diagnostics) block and never change the RF.

A disc run, NTSC or PAL, can write every tap below. A [carrier-diagnostic](../user-manual/carrier-diagnostic.md) run stops after `recording_signal_combiner`, so only the first eleven can be tapped there. The `audio_input`, `audio_compressor` and `audio_subcarrier_modulator` taps need analogue audio (`input.audio_pair`), and the `efm_input` and `efm_signal_shaper` taps need EFM (`input.efm_path`). A PAL run has one or the other, never both (IEC 60856 Amendment 2 §13.4).

Each tap writes two files next to its base `path`: a data file and a YAML descriptor, `<path>.tap.yaml`. All binary data is little-endian.

## Which stages have a tap

| Stage | Representation | Kind | Contents |
|-------|----------------|------|----------|
| `cvbs_input` | D1 | sampled | Video at 4fsc, in IRE (NTSC) or mV (PAL) |
| `video_rate_converter` | D2 | sampled | Video at the modelling rate \( F_m = 24 f_{sc} \), in IRE (NTSC) or mV (PAL): about 85.909 MHz on NTSC, 106.40685 MHz on PAL (**Derived**, see [rate conversion](../mastering-process/rate-conversion.md)) |
| `group_delay_predistorter` | D2 | sampled | Video after group-delay pre-distortion |
| `video_pre_emphasis` | D2 | sampled | Video after pre-emphasis |
| `fm_phase_modulator` | D3 | sampled | Carrier phase φ in radians (one sample per modelling-rate period) |
| `audio_input` | DA1 | sampled, 2 channels | The WAV samples the run reads, channels I and II as fractions of full scale (unit `full scale = 1`), at 48 kHz (CVBS specification, audio data). Sample *n* is WAV sample *n* of the file |
| `audio_compressor` | DA1 | sampled, 2 channels | The programme as recorded: the `audio_input` samples after CX compression (IEC 60857 Appendix B; IEC 60856 Appendix B on PAL), on the same sample index. With `audio_compressor.enabled: false` it equals the `audio_input` tap |
| `audio_subcarrier_modulator` | DA2 | sampled, 2 channels | The frequency deviation of each subcarrier from its centre frequency, \( \sigma k_d y \) (polarity, deviation per unit and pre-emphasised programme; see [audio FM modulation](../mastering-process/audio-fm-modulation.md)), in Hz, at the modelling rate |
| `efm_input` | DE1 | runs | The EFM runs the run reads: each t-value as a run at ±1 and each gap between stretches as a run at 0, on the channel-bit clock (4 321 800 bit/s on both standards, IEC 60857 Amendment 2 §13.2; IEC 60856 Amendment 2 §13.2) |
| `efm_signal_shaper` | DE2 | sampled | The filtered EFM signal *e* (unit `e`), at the modelling rate: the NRZ through the recommended low-pass (IEC 60857 Amendment 2 Figure 23; IEC 60856 Amendment 2 Figure 24) and the high-pass and shelf (IEC 60857 Amendment 2 Figure 24; IEC 60856 Amendment 2 Figure 25), the same filters on both standards, before the EFM gain |
| `recording_signal_combiner` | D3 | sampled | The slice level *s* the limiter cuts at, relative to the carrier's amplitude (unit `carrier amplitude = 1`); 0 for video only. With analogue audio alone it is the two subcarriers' sum, \( \lvert s \rvert \le 2 \cdot 0.099367 \) at the default −26 dB on either standard |
| `recording_limiter` | D4 | edges | Recorded transition times |
| `disc_cutter` | D5 | edges | Pit edges on the disc |
| `disc_replicator` | D6 | edges, and a defect table | Pit edges of the pressed disc: equal to D5 except inside a modulation loss of [`disc_replicator.defects`](project-file.md#disc_replicatordefects), which has none. With defects, also `<path>.defects.csv` (below) |
| `playback_mechanics` | D7 | edges | The pit edges the spot reads, with the playback time at which it reaches each one |
| `optical_readout` | D8 | sampled | Photocurrent at the readout rate, 80 MHz (**Derived**: above twice the readout's band limit, 35.7 MHz on NTSC and 29.79 MHz on PAL, see [optical readout](../mastering-process/optical-readout.md)), unpitted land = 1, with any crosstalk and surface noise |
| `player_front_end` | D9 | sampled | Player RF at 80 MHz, land = 1, with any detector noise and player profile. With the `iec_reference` profile, no detector noise and `mtf_equaliser: none` it equals the `optical_readout` tap |
| `rf_capture` | `D9 filtered` | sampled | The converter's input *u* at 80 MHz, before sampling: ±1 is the converter's range (unit `ADC half-scale`). The converter takes every second sample, for its 40 MHz rate (Domesday Duplicator hardware guide) |

## Time origin

Time 0 is 0H (the half-amplitude point of the leading sync edge) of frame line 1 of the first input frame, on both standards. Sample \( n \) of a sampled stream is at \( (n + \text{origin}) / \text{rate} \), where the origin is 0 for every stream except D1 and DA1 (**Model choice**: the modelling and readout clocks start at 0H). The D1 origin is the CVBS specification's stored origin ("Stored Frame and Line Origin"): 57/90 of a sample on NTSC, \( \tfrac{1}{2} \) a sample on PAL (see [Input files](input-files.md#timing)). DA1 counts WAV samples from the start of the file, and its origin for a run from frame \( F \) is \( -8008F/5 + 48\,000 \cdot (57/90) / 4f_{sc} \) samples on NTSC and \( -1920F + 48\,000 \cdot \tfrac{1}{2} / 4f_{sc} \) samples on PAL (**Derived**): the first audio sample is synchronous with the first stored video sample (CVBS specification, "Audio–Video Synchronisation").

The rates, and the samples each sampled stream has per frame:

| Stream | Rate, NTSC | Per frame, NTSC | Rate, PAL | Per frame, PAL |
|--------|------------|-----------------|-----------|----------------|
| D1 (4fsc) | 14 318 181.8 Hz (910 fH) | 477 750 | 17 734 475 Hz | 709 379 |
| D2, D3, DA2, DE2 (\( F_m = 6 \times 4f_{sc} \)) | 85 909 090.9 Hz (945/11 MHz) | 2 866 500 | 106 406 850 Hz | 4 256 274 |
| DA1 (audio) | 48 000 Hz | 1601.6 (8008 per 5 frames) | 48 000 Hz | 1920 |
| D8, D9, `D9 filtered` (readout) | 80 MHz | 2 669 333.3 (80 MHz × 1001/30 000 s) | 80 MHz | 3 200 000 |
| The RF file (capture) | 40 MHz | 1 334 666.7 | 40 MHz | 1 600 000 |

On NTSC a frame is not a whole number of readout or capture samples; on PAL it is (**Derived**: a PAL frame is exactly 1/25 s). The video levels of the D1 and D2 taps (`cvbs_input`, `video_rate_converter`, `group_delay_predistorter`, `video_pre_emphasis`) are in IRE on NTSC and in mV on PAL (blanking 0, white 700, sync tip −300 mV); D3 is a phase and a slice level on both. The descriptor's `unit` says which.

## Sampled taps

Data file `<path>.f64`: one IEEE 754 binary64 (`float64`) per sample, no header. A tap of more than one channel writes one value per channel for each sample, interleaved in the order of `channel_names`.

| Descriptor key | Meaning |
|----------------|---------|
| `format` | `ld-creator-tap` |
| `format_version` | `1` |
| `stage` | The stage module name |
| `representation` | `D1` … `D9`, `D9 filtered` for `rf_capture`, `DA1` for `audio_input` and `audio_compressor`, `DA2` for `audio_subcarrier_modulator`, `DE1` for `efm_input` and `DE2` for `efm_signal_shaper` |
| `kind` | `sampled` |
| `data_file` | The data file's name |
| `unit` | Unit of the samples |
| `first_frame`, `frame_count` | The frames the tap covers, as declared |
| `sample_type` | `float64_le` |
| `channels`, `channel_names` | Only for a tap of more than one channel: their number and names, e.g. `2` and `[I, II]` |
| `rate_hz` | Sample rate |
| `first_sample` | Stream index of the first sample in the file |
| `time_of_first_sample_s` | Time of that sample, in seconds |
| `sample_count` | Number of samples in the file (of each channel) |

## Edge taps

Data file `<path>.edges`: packed fixed-size records, no header and no padding.

| Representation | Record | Bytes |
|----------------|--------|-------|
| D4 | `time_s` (float64), `polarity` (int8) | 9 |
| D5, D6 | `arc_length_m` (float64), `radius_m` (float64), `polarity` (int8) | 17 |
| D7 | `playback_time_s` (float64), `arc_length_m` (float64), `polarity` (int8) | 17 |

`polarity` is +1 at a pit start and −1 at a pit end. Times are seconds from the origin above; arc length is metres along the spiral from the cutting position at time 0.

D4 times are recording times; D7 times are playback times. On the ideal disc they are equal. With eccentricity or a time-base error, the difference between a D7 edge's time and the D4 time of the same edge is the time-base error at that edge. The D7 frame range is selected by playback time. With a [playback](project-file.md#playback_mechanicsplayback), the taps of `playback_mechanics` and the stages after it count frames from the playback's start, by playback time, and must lie within its fields; the taps of the stages before it count the run's frames.

The descriptor has the same identity keys as a sampled tap, with `kind: edges`, plus:

| Descriptor key | Meaning |
|----------------|---------|
| `record_bytes` | 9 (D4) or 17 (D5, D6, D7) |
| `fields` | The record's fields, in order, with their types |
| `range_begin`, `range_end` | The span of the first field covered: records with `range_begin` ≤ value < `range_end` |
| `record_count` | Number of records in the file |

### The defect table

A `disc_replicator` tap on a run with `disc_replicator.defects` also writes `<path>.defects.csv`: one row per dropout of the followed track that starts in the tapped frames, by start, with a header line. Values are in SI units, written in their shortest exact form.

| Column | Meaning |
|--------|---------|
| `defect` | The defect's identity on the disc, `ring:sector:index` of its cell; the same defect has the same identity in every run |
| `kind` | `spot`, `scratch` or `defocused` |
| `loss` | `reflectivity` or `modulation` |
| `radius_m`, `angle_turns` | The defect's centre: its radius, and its angle in turns, measured so that the spiral at radius r is at angle frac(r / track pitch) |
| `length_m`, `width_m` | A spot's length along the track and width across it; a scratch's length and width; a defocused defect's diameter, twice |
| `angle_deg` | A scratch's angle to the track, signed; 0 otherwise |
| `distance_m`, `footprint_radius_m` | A defocused defect's distance from the information layer and the beam's footprint radius there; 0 otherwise |
| `depth` | δ, the share of the signal lost at the centre |
| `track_radius_m` | The radius of the turn of the spiral that crosses it |
| `start_arc_m`, `end_arc_m` | The crossing, in arc length along the spiral (as D5) |
| `start_time_s`, `end_time_s` | The crossing in recording time (as D4), cut to the run; the [dropout truth](rf-output.md#dropout-truth) is made from these |

## EFM run taps

The `efm_input` tap writes `<path>.runs`: packed 17-byte records, no header and no padding.

| Field | Type | Meaning |
|-------|------|---------|
| `start_bit` | int64 | The run's first channel bit, counted from the stream's datum (bit 0 is the first bit of the first frame sync, at video frame 0's first stored sample) |
| `length_bits` | int64 | Its length: 3–11 for a t-value, the gap's length for a gap |
| `level` | int8 | The NRZ level: +1 or −1 for a t-value (the first run of each stretch is +1), 0 for a gap |

On NTSC, channel bit \( b \) is at time

\[ t = \frac{57/90}{4 f_{sc}} + \frac{b}{4\,321\,800\ \text{Hz}} - F \cdot \frac{1001}{30\,000}\ \text{s} \]

for a run from frame \( F \) (`input_first_frame`), with the time origin above (**Derived**: bit 0 at frame 0's first stored sample, videosynth's `.efm` timing contract; the frame period from SMPTE 170M-2004). On PAL, where every frame holds 172 872 channel bits (IEC 60856 Amendment 2 §13.2), it is at

\[ t = \frac{1/2}{4 f_{sc}} + \frac{b}{4\,321\,800\ \text{Hz}} - \frac{F}{25}\ \text{s} \]

(**Derived**: bit 0 at the PAL stored origin, ½ of a 4fsc sample after 0H of frame line 1). The tap holds the runs that overlap its frames.

The descriptor has the identity keys of a sampled tap, with `kind: runs`, plus:

| Descriptor key | Meaning |
|----------------|---------|
| `record_bytes` | 17 |
| `fields` | The record's fields, in order, with their types |
| `bit_rate_hz` | 4321800, the channel bit rate |
| `input_first_frame` | The run's `input.first_frame`, *F* above |
| `range_begin_s`, `range_end_s` | The time span covered: runs that overlap [`range_begin_s`, `range_end_s`) |
| `record_count` | Number of records in the file |
