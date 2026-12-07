# Overview

ld-creator turns a CVBS recording into LaserDisc RF in three parallel paths that are combined into one signal, following IEC 60856 (PAL) and IEC 60857 (NTSC):

| Path | Input | What happens | Status |
|------|-------|--------------|--------|
| Video | `.cvbs` + `.meta` | Group-delay pre-distorted, pre-emphasised and frequency-modulated onto the main carrier (IEC 60857 §9.1.7, §9.2; IEC 60856 §9.1.6, §9.2) | NTSC and PAL implemented ([mastering flow](../mastering-process/mastering-flow.md)) |
| Analogue audio | `_audio_<pair>.wav` | Optionally CX-compressed (§8.4), pre-emphasised (§8.3) and frequency-modulated onto two subcarriers (§8): NTSC 146.25 fH and 178.75 fH, PAL 43.75 fH and 68.25 fH; pulse-width modulated onto the main carrier (§7.2) | NTSC and PAL implemented ([`input.audio_pair`](../reference/project-file.md#input), [audio input](../mastering-process/audio-input.md) to [signal combination](../mastering-process/signal-combination.md)), with optional CX noise reduction ([`audio_compressor`](../reference/project-file.md#audio_compressor)) |
| EFM digital audio or data | `.efm` + `.efm.meta` | Filtered EFM signal, pulse-width modulated onto the main carrier (Amendment 2 §13) | NTSC and PAL implemented, recorded with [`input.efm_path`](../reference/project-file.md#input), digital audio or data alike ([EFM input](../mastering-process/efm-input.md) to [signal combination](../mastering-process/signal-combination.md)) |

The result is written as an RF sample file that ld-decode can read directly. See [RF output](../reference/rf-output.md).

The processes of all three paths, from the programme input to the RF file, are described one by one in the [Mastering flow](../mastering-process/mastering-flow.md). The video standard comes from the input's `.meta`. Both standards record the video, the analogue audio with `input.audio_pair` and the EFM with `input.efm_path`.

!!! note "PAL: analogue audio or EFM, never both"
    A PAL disc carries the analogue audio subcarriers or the EFM, never both: on a PAL disc with EFM "the analogue audio subcarriers shall not be recorded" (IEC 60856 Amendment 2 §13.4). A PAL project that names both `input.audio_pair` and `input.efm_path` is a validation error; it is a rule, not a tolerance, so `allow_out_of_tolerance` cannot waive it (see [Troubleshooting](../misc/troubleshooting.md#analogue-audio-and-efm)). An NTSC disc records both, the subcarriers at −30 dB with EFM (IEC 60857 Amendment 2 §13.4).

!!! note
    ld-creator can simulate disc and player effects, including noise, crosstalk and dropouts from disc defects (see [Disc model](disc-model.md#disc-impairments)). Add dropouts with [`disc_replicator.defects`](../reference/project-file.md#disc_replicatordefects), not in videosynth: ld-creator writes their truth beside the RF, and the original signal, the reference you compare against, stays clean.
