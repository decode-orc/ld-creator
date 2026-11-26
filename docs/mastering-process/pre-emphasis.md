# Pre-emphasis

Step 4 of 14 · Mastering signal processing · previous: [Group-delay pre-distortion](group-delay-predistortion.md) · next: [FM modulation](fm-modulation.md)

## In real mastering

FM demodulation adds more noise at high video frequencies than at low ones. So the mastering chain boosts the high frequencies before modulation, and the player cuts them back after demodulation (de-emphasis), taking the extra noise down with them. The boost is part of the recorded signal, so the disc carries it.

## What ld-creator does

The video passes through the IEC 60857 §9.2.4 network:

```
A = (1 + jωt₁) / (1 + jωt₂),   t₁ = 320 ns,  t₂ = 120 ns
```

![Pre-emphasis gain against frequency](images/pre-emphasis.svg)

Low frequencies pass unchanged. Above about 0.5 MHz the gain rises, levelling off at t₁/t₂ = +8.52 dB; at the colour subcarrier it is +8.04 dB. On sharp edges the boost overshoots, which the [FM modulator](fm-modulation.md) turns into brief carrier excursions beyond its normal range.

## Settings

| Block | Keys |
|-------|------|
| [`video_pre_emphasis`](../reference/project-file.md#video_pre_emphasis) | `t1_ns` (312–328 in tolerance), `t2_ns` (118–122) |

## Checking it

The `video_pre_emphasis` [diagnostic tap](../reference/diagnostic-taps.md) writes the video after this step.

## Technical detail

[S4 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s04-video-pre-emphasis.md){target="_blank"}: the discrete filter and its accuracy.
