# Overview

ld-creator turns a CVBS recording into LaserDisc RF in three parallel paths that are combined into one signal, following IEC 60856 (PAL) and IEC 60857 (NTSC):

| Path | Input | What happens | Status |
|------|-------|--------------|--------|
| Video | `.cvbs` + `.meta` | Group-delay pre-distorted, pre-emphasised and frequency-modulated onto the main carrier (IEC 60857 §9.1.7, §9.2) | NTSC implemented ([mastering flow](../mastering-process/mastering-flow.md)) |
| Analogue audio | `_audio_<pair>.wav` | Optionally CX-compressed (§8.4), pre-emphasised (§8.3) and frequency-modulated onto two subcarriers at 146.25 fH and 178.75 fH (§8), pulse-width modulated onto the main carrier (§7.2) | NTSC implemented ([`input.audio_pair`](../reference/project-file.md#input), [audio input](../mastering-process/audio-input.md) to [signal combination](../mastering-process/signal-combination.md)), with optional CX noise reduction ([`audio_compressor`](../reference/project-file.md#audio_compressor)) |
| EFM digital audio or data | `.efm` + `.efm.meta` | Filtered EFM signal, pulse-width modulated onto the main carrier (Amendment 2 §13) | NTSC implemented, recorded with [`input.efm_path`](../reference/project-file.md#input), digital audio or data alike |

The result is written as an RF sample file that ld-decode can read directly. See [RF output](../reference/rf-output.md).

The processes of all three paths, from the programme input to the RF file, are described one by one in the [Mastering flow](../mastering-process/mastering-flow.md). PAL is not implemented yet.

!!! note
    ld-creator can simulate disc and player effects, including noise and crosstalk (see [Disc model](disc-model.md#disc-impairments)), but does not yet add dropouts from disc defects; they are planned. Generate those with videosynth so that the original signal — the reference you compare against — already contains them.
