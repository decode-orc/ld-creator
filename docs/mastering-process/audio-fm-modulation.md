# Audio FM Modulation

Step 9 of 20 · Analogue audio · previous: [Audio pre-emphasis](audio-pre-emphasis.md) · next: [EFM input](efm-input.md)

## In real mastering

Each pre-emphasised sound channel frequency-modulates its own oscillator, a subcarrier locked to the video's line rate: channel I at 2.30 MHz and channel II at 2.81 MHz (IEC 60857 §8). Full modulation swings it ±100 kHz, and no peak may reach ±150 kHz (§8.1). A higher signal gives a higher frequency (§8.2). The subcarriers sit in the gap between the EFM below them and the video carrier's lower sidebands above.

![Where the EFM, the audio subcarriers and the video carrier sit](images/low-band.svg)

## What ld-creator does

Each channel's phase \(\theta_c\) is the subcarrier's own phase plus the integral of the deviation, computed in closed form from the [audio pre-emphasis](audio-pre-emphasis.md). [Signal combination](signal-combination.md) turns the two phases into the slice level.

The oscillators are ideal: exactly line-locked, sinusoidal, with no residual FM or phase noise. No document gives a real oscillator's departures (No source yet).

Before the run, and with `--validate`, the run's pre-emphasised programme (compressed first with CX on) is scanned for the §8.1 limit, and every modelling-rate sample is checked again during the run. A programme that reaches ±150 kHz is an error naming the channel and the first frame that reaches it, unless `audio_subcarrier_modulator.deviation_khz_at_full_scale` is listed in `allow_out_of_tolerance`; the audio is then recorded as given. Nothing is ever clipped.

### The equations

The phase advances at the subcarrier's frequency, plus the deviation, which is the pre-emphasised programme \(y_c\) scaled to hertz (IEC 60857 §8, §8.1; the phase is the integral of the frequency, so this is Derived):

\[
\frac{\theta_c(t)}{2\pi} = f_c\,t + \sigma k_d\Bigl(P_c(t) - P_c(0)\Bigr), \qquad \frac{\theta_c'(t)}{2\pi} = f_c + \sigma k_d\,y_c(t), \qquad P_c = X_c + t_1 x_c
\]

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(f_I\), \(f_{II}\) | Subcarrier frequencies | \(146.25\,f_H = 2\,301\,136.36\ldots\) Hz, \(178.75\,f_H = 2\,812\,500\) Hz | IEC 60857 §8 |
| \(f_H\) | NTSC line rate | 4.5 MHz / 286 | SMPTE 170M-2004 |
| \(k_d\) | Deviation for a full-scale low-frequency sample (100 % modulation) | 100 kHz | §8.1 (±100 kHz for 100 % modulation); that full scale is 100 % is a Model choice ([Audio input](audio-input.md)) |
| — | Peak deviation limit | < 150 kHz | §8.1 |
| \(\sigma\) | Polarity: +1 when a higher sample value raises the frequency | +1 | §8.2 allows either; Amendment 2 §13.5 requires +1 on a disc with EFM; +1 without EFM is a Model choice |
| \(\theta_c(0)\) | The phases at \(t = 0\) | 0 | Model choice: no document gives them, and their relative phase does not change the decoded audio |
| \(P_c\), \(X_c\), \(x_c\) | The integral of channel \(c\)'s pre-emphasised programme, and its parts | — | [Audio pre-emphasis](audio-pre-emphasis.md) |

The standard's "2 812 499 Hz nominal" for channel II is a rounding of 2 812 500 Hz.

### Numerical settings

| Setting | Value | Why |
|---------|-------|-----|
| Carrier term | At modelling-rate sample \(n\), \(3n/112\) cycles for channel I and \(11n/336\) for channel II, in integers | Derived: \(f_I/F_m = 146.25/5460\) and \(f_{II}/F_m = 178.75/5460\), with \(F_m = 5460\,f_H\) ([Rate conversion](rate-conversion.md)). The subcarriers are exact rational multiples of the modelling rate, so the term never drifts |
| §8.1 scan | \(y\) of the run's programme, compressed first with CX on, on a grid of 16 points per 48 kHz sample | Model choice. Between grid points a single tone's peak falls at most \(1 - \cos(\pi\cdot 24/768)\) = 0.48 % |
| Run-time check | \(\lvert k_d\,y\rvert < 150\) kHz at every modelling-rate sample | Model choice. Catches a peak that falls between the scan's points; between modelling-rate samples a 24 kHz peak falls at most \(3.9 \times 10^{-7}\) |

## Settings

| Block | Keys |
|-------|------|
| [`audio_subcarrier_modulator`](../reference/project-file.md#audio_subcarrier_modulator) | `deviation_khz_at_full_scale` (100), `polarity` (`positive`; `negative` is out of tolerance on a disc with EFM, Amendment 2 §13.5) |

## Checking it

The `audio_subcarrier_modulator` [diagnostic tap](../reference/diagnostic-taps.md) writes each subcarrier's deviation in hertz.

## Technical detail

[A4 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/a04-audio-subcarrier-modulator.md){target="_blank"}: the phases, the §8.1 checks and their grid.
