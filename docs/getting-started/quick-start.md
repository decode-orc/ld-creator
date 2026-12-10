# Quick Start

!!! note "NTSC and PAL"
    ld-creator writes the RF of an NTSC disc, with its video, analogue audio and EFM, or of a PAL disc, with its video and either its analogue audio or its EFM, never both (IEC 60856 Amendment 2 §13.4). This page stops at the RF file; comparing ld-decode's output with the original is described in [Round-trip testing](../user-manual/round-trip-testing.md).

## What works today

After [building](installation.md), ld-creator checks a [project file](../reference/project-file.md) and the videosynth recording it names, and turns the recording into RF:

```bash
./build/ld-creator --version
./build/ld-creator --project disc.yaml --validate
./build/ld-creator --project disc.yaml
```

A minimal project for an ideal NTSC CAV disc:

```yaml
input:
  video_path: "{output}/ntsc_cav.cvbs"

disc_cutter:
  format: cav
  start_radius_mm: 55.0
  track_pitch_um: 1.6667

output:
  rf_path: "{output}/ntsc_cav.ddd.flac"
```

IEC 60857 gives ranges rather than nominal values for these, so the project states them. The programme area starts at 55 mm or beyond (§4.10–4.12). The track pitch 1.6667 µm is Derived: the 90 mm programme band (55 to 145 mm) divided by the 54 000 frames of a one-sided NTSC CAV disc, inside §4.15's 1.4–2.0 µm.

`--validate` reports every problem with the project or its input and exits with status 0 if there are none. Running without `--validate` performs the same checks and then models the disc: it writes the RF to `rf_path` (signed 16-bit samples at 40 MHz in a Domesday Duplicator capture file, `.ddd.flac`; see [RF output](../reference/rf-output.md)) and a resolved project beside it. A run takes about a second per frame on a multi-core machine; see [Disc model](../user-manual/disc-model.md).

The RF is read by ld-decode as it is, with its defaults:

```bash
ld-decode --NTSC ntsc_cav.ddd.flac ntsc_cav
```

### PAL

The standard comes from the recording's `.meta`, so the same project shape gives a PAL disc when the input is PAL. The recording must carry the IEC 60856 §9.1.2 pilot burst, in an encoding that can store it (`CVBS_U10_4FSC` or `CVBS_S16_4FSC`; see [Input files](../reference/input-files.md#video)). In the videosynth project:

```yaml
cvbs_presets:
  video_standard_preset: PAL
  sample_encoding_preset: CVBS_S16_4FSC
  signal_state_preset: STANDARD_STABLE_LOCKED

laserdisc:
  pilot_burst: true
```

A minimal project for an ideal PAL CAV disc:

```yaml
input:
  video_path: "{output}/pal_cav.cvbs"

disc_cutter:
  format: cav
  start_radius_mm: 55.0
  track_pitch_um: 1.6667

output:
  rf_path: "{output}/ideal_pal_cav.ddd.flac"
```

The radius and pitch follow from IEC 60856 as from IEC 60857: a one-sided PAL CAV disc also holds 54 000 frames (36 minutes at 25 frames/s) between 55 and 145 mm. Every other key takes its ideal PAL value. Add `audio_pair: 0` to the `input` block to record that channel pair of the recording on the IEC 60856 §8 subcarriers, 43.75 fH and 68.25 fH; `tests/functional/projects/pal_audio_disc.yaml` is such a project, and its `--validate` output includes `Analogue audio: …_audio_0.wav (channel pair 0, 5760 samples)`. Add `efm_path` instead, naming the recording's `.efm`, to record the EFM digital channel, digital audio or data alike; `tests/functional/projects/pal_efm_disc.yaml` is such a project. A PAL project cannot name both: on PAL a disc carries the analogue subcarriers or the EFM, never both (IEC 60856 Amendment 2 §13.4). The RF is read by ld-decode as it is, with its defaults:

```bash
ld-decode --PAL ideal_pal_cav.ddd.flac ideal_pal_cav
```

[Round-trip testing](../user-manual/round-trip-testing.md#pal) measures what that decode recovers.

### Fault-finding

For fault-finding, `mode: carrier_diagnostic` in the `output` block writes the bare FM carrier instead; see [Carrier diagnostic](../user-manual/carrier-diagnostic.md).

## The round trip

The round-trip runner, `scripts/round_trip.py`, does this on either standard:

1. Generate a short NTSC or PAL test signal with videosynth.
2. Modulate it to RF with ld-creator.
3. Decode the RF with ld-decode.
4. Compare the decoded output with the original.

See [Round-trip testing](../user-manual/round-trip-testing.md) for how to run it and what it measures.
