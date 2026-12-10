# Carrier Diagnostic

A **carrier diagnostic** writes the frequency-modulated video carrier directly as RF, with the analogue audio subcarriers and the EFM added when the project has them (on PAL one or the other, never both, IEC 60856 Amendment 2 §13.4), without any of the stages that model a disc. It is a fault-finding tool, **not a disc**: the RF has no readout loss, no capture filter and no pits.

Use it to split a problem in two. If ld-decode recovers the video (or the audio, or the EFM) from the carrier diagnostic but not from a modelled disc, the fault lies in the disc stages (the cut, the readout or the capture). If it fails on the carrier too, the fault lies in the signal processing or in the decoder.

## Running one

Set `output.mode` in the project:

```yaml
input:
  video_path: "{output}/ntsc_cav.cvbs"

disc_cutter:
  format: cav
  start_radius_mm: 55.0
  track_pitch_um: 1.6667

output:
  rf_path: "{output}/ntsc_cav_carrier.ddd.flac"
  mode: carrier_diagnostic
```

```bash
ld-creator --project carrier.yaml
```

`disc_cutter` is still required and checked, so the same project can be switched to `mode: disc` later.

## PAL

A PAL input gives a PAL carrier diagnostic: the video, and the analogue audio subcarriers when the project names `input.audio_pair` or the filtered EFM when it names `input.efm_path`; a PAL project cannot name both (IEC 60856 Amendment 2 §13.4). The committed functional-test project `tests/functional/projects/pal_bars_carrier.yaml` is one: three frames of 75 % colour bars made by videosynth, with every stage at its ideal PAL default. The videosynth project that writes the input, `pal_bars_videosynth.yaml` beside it, sets the PAL preset, an encoding that can hold the IEC 60856 §9.1.2 pilot burst, and the pilot burst itself:

```yaml
cvbs_presets:
  video_standard_preset: PAL
  sample_encoding_preset: CVBS_S16_4FSC
  signal_state_preset: STANDARD_STABLE_LOCKED

laserdisc:
  pilot_burst: true
```

The ld-creator project is the one above with the PAL recording:

```yaml
input:
  video_path: "{output}/pal_bars.cvbs"

disc_cutter:
  format: cav
  start_radius_mm: 55.0
  track_pitch_um: 1.6667

output:
  rf_path: "{output}/pal_carrier.ddd.flac"
  mode: carrier_diagnostic
```

Decode it with

```bash
ld-decode --PAL -m 0 pal_carrier.ddd.flac pal_carrier
```

!!! note "ld-decode's PAL MTF servo"
    On PAL, ld-decode adapts its MTF compensation to the decoded 2T pulse unless it is given `--no_mtf_servo`. The pinned ld-decode also stands the servo down whenever `-m` is set to anything but 1 (`lddecode/decoder.py`), so `-m 0` alone leaves a PAL carrier diagnostic uncompensated, as on NTSC. The PAL round trip decodes the carrier diagnostic both ways (see [Round-trip testing](round-trip-testing.md#pal)).

## What it contains

The video goes through the signal-processing stages of §9 of IEC 60857 (NTSC) or IEC 60856 (PAL), with the settings in the project:

1. **Rate conversion** (`video_rate_converter`): from 4fsc to the modelling rate, 24 fsc: about 85.909 MHz on NTSC, 106.40685 MHz on PAL (Derived: the integer multiple of fsc fast enough for the FM phase error budget, S2 note; fsc from SMPTE 170M and the CVBS specification's `PAL` preset).
2. **Group-delay pre-distortion** (`group_delay_predistorter`; IEC 60857 §9.1.7, IEC 60856 §9.1.6).
3. **Pre-emphasis** (`video_pre_emphasis`, §9.2.4): on NTSC t₁ = 320 ns and t₂ = 120 ns (IEC 60857 Figure 9); on PAL t₁ = 400 ns and t₂ = 100 ns (IEC 60856 Figure 12).
4. **Frequency modulation** (`fm_phase_modulator`, §9.2.1–9.2.3): on NTSC 8.1 MHz at blanking and 1.7 MHz deviation from sync tip to white (IEC 60857 §9.2.2, §9.2.3); on PAL 7.1 MHz at blanking and 800 kHz deviation from blanking to white (IEC 60856 §9.2.2, §9.2.3).
5. **Signal combination** (`recording_signal_combiner`): with `input.audio_pair`, the two audio subcarriers (NTSC 146.25 fH and 178.75 fH, PAL 43.75 fH and 68.25 fH; §8), CX-compressed when `audio_compressor` is on (§8.4), pre-emphasised (§8.3) and frequency-modulated (§8.1), set the slice level *s* (§7.2). With `input.efm_path` on NTSC, the filtered EFM adds to it (IEC 60857 Amendment 2 §13.1); on PAL, with `input.efm_path`, the filtered EFM alone sets it, since there are no subcarriers (IEC 60856 Amendment 2 §13.1, §13.4; see [Signal combination](../mastering-process/signal-combination.md)). Without either, *s* = 0.

The sum before the recorder's limiter (IEC 60857 Amendment 2 Figure 22, IEC 60856 Amendment 2 Figure 23), cos φ − s, is then sampled at 40 MHz and quantised with the [`rf_capture`](../reference/project-file.md#rf_capture) profile. It is scaled by `level_fraction` / (1 + *p*), where *p* bounds |*s*|: 2a with analogue audio alone, a being the subcarrier amplitude, 0.999 with EFM (the level calibration's limit, a Model choice; see the [S6 note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s06-recording-signal-combiner.md){target="_blank"}, "Bound on |s|"), and 0 without either. Its peak-to-peak amplitude is therefore at most `level_fraction` of the converter's full scale, except where programme EFM takes |*s*| past 0.999 at some in-tolerance settings; those samples clip and the run reports how many. Without audio this is the bare carrier, cos φ, at `level_fraction`. The file format is in [RF output](../reference/rf-output.md).

## What it records

- The RF file named by `output.rf_path`.
- The [resolved project](../reference/project-file.md#the-resolved-project) beside it. Its header says that the file is not a disc, and its `output.mode` is `carrier_diagnostic`. Running the resolved project gives the same RF, byte for byte.
- Any [diagnostic taps](../reference/diagnostic-taps.md) on the stages above, and on `cvbs_input`, `audio_input`, `audio_compressor`, `audio_subcarrier_modulator`, `efm_input` and `efm_signal_shaper`. Taps on later stages are an error in this mode.

The output does not depend on `--threads`.
