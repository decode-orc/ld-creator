# Signal Combination

Step 6 of 14 · Mastering signal processing · previous: [FM modulation](fm-modulation.md) · next: [Recording limiter](recording-limiter.md)

!!! warning "EFM is planned"
    This step records the two analogue audio channels. The EFM digital channel is not built yet: a run that names an `.efm` file stops with an error, and only `--validate` checks it.

## In real mastering

On a disc with sound, the two analogue audio subcarriers, and on later discs the EFM digital audio, are added to the video carrier by **symmetrical double-edge pulse-width modulation** (IEC 60857 §7.2.1; Amendment 2 §13.1.5). They do not add to the carrier like a mixer. Instead they shift its zero crossings, moving each rising and falling crossing of a cycle by equal amounts in opposite directions. That changes the ratio of pit length to land length (the duty cycle) and leaves the pit spacing, which carries the video, untouched.

Each sound channel is pre-emphasised first, and then frequency-modulates its own line-locked oscillator: channel I at 2.30 MHz and channel II at 2.81 MHz (§8, §8.3). The recorder adds the video carrier and the two subcarriers before its limiter (Amendment 2 Figure 22).

## What ld-creator does

The [recording limiter](recording-limiter.md) places each pit edge where the carrier crosses a **slice level** \(s\), which travels with the carrier phase from the [FM modulator](fm-modulation.md). This step sets it:

- **Video only** (no `input.audio_pair`): \(s\) is exactly zero, and the step passes the carrier through unchanged, so the pits occupy half of the track. The RF is byte-identical to a project without any audio keys.
- **With analogue audio** (`input.audio_pair` set): the channel pair's WAV is read beside the `.cvbs`, pre-emphasised, and turned into the phases of the two subcarriers. The slice level is their sum, scaled so that each subcarrier lies −26 dB below the carrier in the spectrum of the cut pits (§7.2.2).

```mermaid
flowchart LR
    W[WAV channel pair] --> A1[Audio input<br/>48 kHz samples]
    A1 --> A3[Audio pre-emphasis<br/>1 + jωt₁]
    A3 --> A4[Subcarrier FM<br/>θ_I, θ_II]
    V[Carrier phase φ] --> S6["Signal combination<br/>s = −a(cos θ_I + cos θ_II)"]
    A4 --> S6
    S6 --> S7["Recording limiter<br/>cos φ = s"]
```

The audio stages run inside this step, in step with the video: each block of the carrier pulls the subcarrier phases for its own samples, which pulls the WAV samples those need.

### Audio input

WAV sample \(m\) of the channel pair is at the time

\[
t_m = \frac{57/90}{4f_{sc}} + \frac{m - 8008\,F/5}{48\,000\ \text{Hz}}
\]

on a run that starts at frame \(F\). That is the CVBS rule that the first audio sample is synchronous with the first stored video sample, and the 8008 samples per 5 frames of 48 kHz audio at 29.97 Hz. A code \(c\) becomes \(x = c/2^{23}\), so full scale is ±1. The run reads 21 samples more on each side, taken from the file, so that the interpolation below sees the programme on both sides of the run rather than a step to silence; only samples beyond the end of the file are 0.

### Audio pre-emphasis

Each channel is pre-emphasised by IEC 60857 Figure 5, \(A = 1 + j\omega t_1\):

\[
y(t) = x(t) + t_1\,x'(t), \qquad x(t) = \sum_m x_m\,\kappa(u - m), \qquad u = 48\,000\ \text{Hz}\cdot\Bigl(t - \tfrac{57/90}{4f_{sc}}\Bigr) + \tfrac{8008\,F}{5}
\]

The subcarrier modulator needs the phase, the integral of \(y\), which has a closed form, so no derivative is ever taken numerically:

\[
\int_0^t y\,d\tau = X(t) + t_1\,x(t) - t_1\,x(0), \qquad X(t) = \frac{1}{48\,000\ \text{Hz}}\sum_m x_m\,K(u - m), \qquad K(v) = \int_{-\infty}^{v} \kappa
\]

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(x_m\) | WAV sample \(m\) as a fraction of full scale | — | CVBS spec, audio data |
| \(t_1\) | Pre-emphasis time constant | 75 µs ± 1.5 µs | IEC 60857 §8.3 Figure 5; t₁ from Isailović §1.9.1, the tolerance from IEC 60856 Figure 5 |
| \(\kappa\) | Interpolation kernel: a Kaiser-windowed sinc cut off at 24 kHz, normalised so \(\sum_m \kappa(v - m) = 1\) | half-width 20 samples, β = 10.4 | Kaiser (1974) |
| \(u\) | The instant's position in WAV samples | exact: an integer over 590 625 | derived above |

A full-scale tone at frequency \(f\) therefore deviates its subcarrier by \(100\ \text{kHz}\cdot\sqrt{1 + (2\pi f t_1)^2}\): 110.5 kHz at 1 kHz, and the §8.1 limit of 150 kHz at 2.37 kHz.

### Subcarrier FM

Each channel frequency-modulates its subcarrier (IEC 60857 §8, §8.1, §8.2):

\[
\frac{\theta_c(t)}{2\pi} = f_c\,t + \sigma k_d\Bigl(P_c(t) - P_c(0)\Bigr), \qquad \frac{\theta_c'(t)}{2\pi} = f_c + \sigma k_d\,y_c(t), \qquad P_c = X_c + t_1 x_c
\]

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(f_I\), \(f_{II}\) | Subcarrier frequencies | \(146.25\,f_H = 2\,301\,136.36\ldots\) Hz, \(178.75\,f_H = 2\,812\,500\) Hz | IEC 60857 §8 |
| \(k_d\) | Deviation for a full-scale low-frequency sample (100 % modulation) | 100 kHz | §8.1 |
| \(\sigma\) | Polarity: +1 when a higher sample value raises the frequency | +1 | §8.2; Amendment 2 §13.5 |

At the modelling rate the carrier term is a rational number of cycles, \(3n/112\) for channel I and \(11n/336\) for channel II at sample \(n\), so it is computed in integers and never drifts. The standard's "2 812 499 Hz nominal" for channel II is a rounding of 2 812 500 Hz.

### The slice level

The recorder cuts a pit where the sum before its limiter is positive, \(\cos\varphi + a_A(\cos\theta_I + \cos\theta_{II}) > 0\), so the slice level and its slope are

\[
s = -a_A\bigl(\cos\theta_I + \cos\theta_{II}\bigr), \qquad s' = a_A\bigl(\theta_I'\sin\theta_I + \theta_{II}'\sin\theta_{II}\bigr)
\]

The limiter cuts a pit while \(\cos\varphi > s\), so within each carrier cycle the pit spans \(-\arccos s < \varphi < \arccos s\), a fraction

\[
d = \frac{\arccos s}{\pi}
\]

of the cycle. With \(s = 0\), \(d = \tfrac{1}{2}\) exactly. A varying \(s\) moves the two edges of a pit by equal amounts in opposite directions, which is the symmetrical double-edge pulse-width modulation of IEC 60857 §7.2.1.

The cut waveform is \(b = +1\) on a pit and −1 on land. Its baseband part is \(-(2/\pi)\arcsin s\), which is the recorded audio, and its carrier line is \((4/\pi)\sqrt{1 - s^2}\cos\varphi\). The level of the subcarriers is the ratio of their line to the carrier line in that spectrum, with silent audio:

\[
L_A = 20\log_{10}\frac{\beta_1(a_A)}{2\,E\bigl[\sqrt{1 - s^2}\bigr]}, \qquad \beta_1(a) = 2\,E\bigl[\arcsin\bigl(a(\cos\theta_I + \cos\theta_{II})\bigr)\cos\theta_I\bigr]
\]

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(L_A\) | Level of each subcarrier against the carrier | −26 dB ± 1 dB | IEC 60857 §7.2.2 |
| \(a_A\) | Subcarrier amplitude that gives \(L_A\) | 0.099367 at −26 dB | solved from the equation above |
| \(E[\cdot]\) | Average over the two subcarrier phases, independent and uniform | — | their frequencies are incommensurate |

To first order \(a_A = 2\cdot 10^{L_A/20} = 0.100237\), which would give −25.923 dB. The exact amplitude is solved instead. A check on a synthetic pit train, whose edges were solved to \(10^{-22}\) s and whose lines were integrated exactly, gives −26.0000 dB.

### Numerical settings

| Setting | Value | Why |
|---------|-------|-----|
| Kernel | Half-width 20 samples, β = 10.4 | Meets both design targets on the normalised kernel: within \(7.8 \times 10^{-6}\) of flat to 20 kHz, images at most −102.8 dB from 28 kHz. Kaiser's formula for 100 dB gives β = 10.06, which leaves the response \(1.23 \times 10^{-5}\) from flat at 20 kHz |
| Kernel table | One polynomial of degree 13 per sample interval, through the kernel at the interval's 14 Chebyshev nodes; \(K\) and \(\kappa'\) are its exact integral and derivative | Within \(7 \times 10^{-15}\) of the kernel. Normalising at every node makes the 40 polynomials sum to 1 exactly, so a constant input gives \(y = x\) |
| Evaluation | Per 48 kHz interval, the 40 samples around it are combined into one polynomial for \(P\) and one for \(y\); each modelling-rate instant costs one Horner evaluation of each | 1790 modelling-rate samples share each interval |
| Integral | \(X\) is an exact 64-bit prefix sum of the integer codes plus 40 kernel terms | No rounding accumulates over a run of any length |
| Images in \(y\) | The kernel's images, raised by the pre-emphasis \(\lvert 1 + j\omega t_1\rvert\), reach −80.4 dB of full scale at 28 kHz | They lie above the audio band, and the player's de-emphasis returns them to −103 dB before its low-pass |
| \(a_A\) solver | False position (Illinois) on \(0 < a \le 0.475\); expectations by the 512 × 512 periodic trapezoidal rule | Exact to rounding for these smooth periodic functions |
| Slice limit | \(\lvert s\rvert < 0.95\) at every sample, or the run stops | At \(\lvert s\rvert \ge 1\) a pit or land would vanish. The highest level the limit allows is −10.14 dB |
| §8.1 scan | \(y\) of the run's programme on a grid of 16 points per 48 kHz sample | Between grid points a single tone's peak falls at most 0.48 % |
| Run-time check | \(\lvert k_d\,y\rvert < 150\) kHz at every modelling-rate sample | Catches a peak that falls between the scan's points |

## Settings

The audio input is named in `input.audio_pair`; the stages have their own blocks, all optional and valid only with it:

| Block | Keys |
|-------|------|
| `audio_pre_emphasis` | `t1_us` |
| `audio_subcarrier_modulator` | `deviation_khz_at_full_scale`, `polarity` |
| `recording_signal_combiner` | `analogue_level_db` (and `efm_level_db`, for EFM) |

`--validate` scans the run's pre-emphasised programme for the IEC 60857 §8.1 limit of ±150 kHz and reports its peak. A programme beyond the limit is an error naming the first frame that reaches it, unless `audio_subcarrier_modulator.deviation_khz_at_full_scale` is listed in `allow_out_of_tolerance`; the audio is then recorded as given. Nothing is ever clipped. Every key is described in the [project file reference](../reference/project-file.md).

## Checking it

Three [diagnostic taps](../reference/diagnostic-taps.md) cover this step: `audio_input` writes the WAV samples the run reads, `audio_subcarrier_modulator` the deviation of each subcarrier in Hz, and `recording_signal_combiner` the slice level \(s\). A [carrier diagnostic](../user-manual/carrier-diagnostic.md) run renders \(\cos\varphi - s\), the sum before the limiter.

## Technical detail

Developer notes on GitHub: [S6 signal combination](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s06-recording-signal-combiner.md){target="_blank"}, [A1 audio input](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/a01-audio-input.md){target="_blank"}, [A3 audio pre-emphasis](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/a03-audio-pre-emphasis.md){target="_blank"} and [A4 subcarrier modulator](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/a04-audio-subcarrier-modulator.md){target="_blank"}.
