# Pre-emphasis

Step 4 of 20 · Mastering signal processing · previous: [Group-delay pre-distortion](group-delay-predistortion.md) · next: [FM modulation](fm-modulation.md)

## In real mastering

FM demodulation adds more noise at high video frequencies than at low ones. So the mastering chain boosts the high frequencies before modulation, and the player cuts them back after demodulation (de-emphasis), taking the extra noise down with them. The boost is part of the recorded signal, so the disc carries it.

## What ld-creator does

The video passes through the IEC 60857 §9.2.4 network, a lead network with one zero and one pole:

![Pre-emphasis gain against frequency](images/pre-emphasis.svg)

Low frequencies pass unchanged. Above about 0.5 MHz (the zero) the gain rises, levelling off at t₁/t₂ = +8.52 dB; at the colour subcarrier it is +8.04 dB. These numbers follow from the equations below. On sharp edges the boost overshoots: a step first appears \(t_1/t_2 = 2.67\) times its height, then relaxes with time constant \(t_2\). The [FM modulator](fm-modulation.md) turns this into brief carrier excursions beyond its normal range.

The network also delays the video, by \(\tau(f) = t_2/(1 + (\omega t_2)^2) - t_1/(1 + (\omega t_1)^2)\) (Derived: \(-d(\arg A)/d\omega\)): −200 ns at DC, −54.1 ns at 0.5 MHz and +8.4 ns at the colour subcarrier. This delay is part of the specified network and is not removed: the player's de-emphasis cancels it. It is therefore not counted against the [group-delay pre-distortion](group-delay-predistortion.md).

### The equations

The network's gain, from IEC 60857 §9.2.4 and Figure 9:

\[
A(j\omega) = \frac{1 + j\omega t_1}{1 + j\omega t_2}
\]

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(t_1\) | Time constant of the zero | 320 ns (312–328 in tolerance) | IEC 60857 §9.2.4 |
| \(t_2\) | Time constant of the pole | 120 ns (118–122 in tolerance) | IEC 60857 §9.2.4 |
| \(\omega\) | Angular frequency, \(2\pi f\) | — | — |

The numbers quoted above follow from it: the gain at high frequencies is \(t_1/t_2 = 2.667\) (+8.52 dB); the zero and pole sit at \(1/(2\pi t_1) = 497.4\) kHz and \(1/(2\pi t_2) = 1.326\) MHz; and \(|A|\) at the colour subcarrier, 3.579545 MHz, is 2.525 (+8.04 dB).

ld-creator runs the network on the video sampled at the modelling rate \(F_m\) (Model choice: the discretisation, see Numerical settings). It writes the gain as a unit path plus a high-pass branch, \(A = 1 + (t_1/t_2 - 1)\cdot j\omega t_2/(1 + j\omega t_2)\), and turns the branch into a recursive filter with the bilinear transform \(j\omega \to 2F_m(1 - z^{-1})/(1 + z^{-1})\). For input samples \(x[m]\):

\[
h[m] = g\,\bigl(x[m] - x[m-1]\bigr) - p\,h[m-1], \qquad
y[m] = x[m] + \left(\frac{t_1}{t_2} - 1\right) h[m]
\]

\[
g = \frac{2F_m t_2}{1 + 2F_m t_2}, \qquad p = \frac{1 - 2F_m t_2}{1 + 2F_m t_2}
\]

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(F_m\) | Modelling rate | 945/11 MHz ≈ 85.91 MHz (24 × the colour subcarrier) | [Rate conversion](rate-conversion.md) |
| \(x[m]\), \(y[m]\) | Video in and out, in IRE | — | — |
| \(h[m]\) | The high-pass branch | starts at 0, with the input 0 IRE before the run | Model choice: the filter starts at rest on blanking, as in [Rate conversion](rate-conversion.md) |
| \(g\), \(p\) | The branch's gain and pole | from \(t_2\) and \(F_m\): 0.9537 and −0.9075 at nominal | Derived: the bilinear transform of the branch |

The branch sees only differences of the input, so a constant level passes through exactly, with a gain of exactly 1.

### Numerical settings

| Setting | Value | Why |
|---------|-------|-----|
| Discretisation | Bilinear transform at \(F_m\), without pre-warping | Model choice. The transform shifts frequencies by 1.6 % at 6 MHz; because the gain is nearly flat there, the realised gain stays within 0.0055 dB of \(A\) from 0.1 to 6 MHz, a ninth of the 0.05 dB the model allows (Model choice: an accuracy target, not an IEC tolerance) |
| Clipping | None | Model choice. IEC 60857 §9.2.4 specifies a linear network, and no source documents a clipper in LaserVision mastering |

## Settings

| Block | Keys |
|-------|------|
| [`video_pre_emphasis`](../reference/project-file.md#video_pre_emphasis) | `t1_ns` (312–328 in tolerance), `t2_ns` (118–122) |

`t1_ns` must be greater than `t2_ns`. There is no bypass: a disc without pre-emphasis is not a LaserVision disc.

## Checking it

The `video_pre_emphasis` [diagnostic tap](../reference/diagnostic-taps.md) writes the video after this step.

## Technical detail

[S4 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s04-video-pre-emphasis.md){target="_blank"}: the discrete filter and its accuracy.
