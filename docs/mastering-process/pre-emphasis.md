# Pre-emphasis

Step 4 of 20 · Mastering signal processing · previous: [Group-delay pre-distortion](group-delay-predistortion.md) · next: [FM modulation](fm-modulation.md)

## In real mastering

FM demodulation adds more noise at high video frequencies than at low ones. So the mastering chain boosts the high frequencies before modulation, and the player cuts them back after demodulation (de-emphasis), taking the extra noise down with them. The boost is part of the recorded signal, so the disc carries it.

## What ld-creator does

The video passes through a lead network with one zero and one pole: the IEC 60857 §9.2.4 network (Figure 9) on NTSC, the IEC 60856 §9.2.4 network (Figure 12) on PAL. The two have the same form and differ in their time constants.

![Pre-emphasis gain against frequency (NTSC, IEC 60857 Figure 9)](images/pre-emphasis.svg)

![Pre-emphasis gain against frequency (PAL, IEC 60856 Figure 12)](images/pre-emphasis-pal.svg)

Low frequencies pass unchanged. On NTSC, above about 0.5 MHz (the zero) the gain rises, levelling off at t₁/t₂ = +8.52 dB; at the colour subcarrier it is +8.04 dB. These numbers follow from the equations below. On sharp edges the boost overshoots: a step first appears \(t_1/t_2 = 2.67\) times its height, then relaxes with time constant \(t_2\). The [FM modulator](fm-modulation.md) turns this into brief carrier excursions beyond its normal range.

On PAL the boost is larger. Above about 0.4 MHz the gain rises, levelling off at \(t_1/t_2 = 4\) (+12.04 dB); it is +11.37 dB at the 3.75 MHz pilot burst, +11.55 dB at the colour subcarrier and +11.71 dB at 5.5 MHz, the edge of the PAL video band. A step first appears 4 times its height, then relaxes with time constant \(t_2 = 100\) ns. The §9.1.2 pilot burst ([Programme input](programme-input.md)) passes as video: a settled 600 mV peak-to-peak burst leaves 3.703 times larger, 2222 mV peak to peak, from −1411 to +811 mV.

The network also delays the video, by \(\tau(f) = t_2/(1 + (\omega t_2)^2) - t_1/(1 + (\omega t_1)^2)\) (Derived: \(-d(\arg A)/d\omega\)): on NTSC, −200 ns at DC, −54.1 ns at 0.5 MHz and +8.4 ns at the colour subcarrier; on PAL, −300 ns at DC, −64.1 ns at 0.5 MHz, +10.8 ns at 3.75 MHz and +8.2 ns at the colour subcarrier. This delay is part of the specified network and is not removed: the player's de-emphasis cancels it. It is therefore not counted against the [group-delay pre-distortion](group-delay-predistortion.md).

### The equations

The network's gain, from IEC 60857 §9.2.4 and Figure 9 (NTSC) and IEC 60856 §9.2.4 and Figure 12 (PAL):

\[
A(j\omega) = \frac{1 + j\omega t_1}{1 + j\omega t_2}
\]

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(t_1\) | Time constant of the zero | NTSC 320 ns (312–328 in tolerance); PAL 400 ns (392–408 in tolerance) | IEC 60857 §9.2.4; IEC 60856 §9.2.4 |
| \(t_2\) | Time constant of the pole | NTSC 120 ns (118–122 in tolerance); PAL 100 ns (98–102 in tolerance) | IEC 60857 §9.2.4; IEC 60856 §9.2.4 |
| \(\omega\) | Angular frequency, \(2\pi f\) | — | — |

The numbers quoted above follow from it: the gain at high frequencies is \(t_1/t_2 = 2.667\) (+8.52 dB); the zero and pole sit at \(1/(2\pi t_1) = 497.4\) kHz and \(1/(2\pi t_2) = 1.326\) MHz; and \(|A|\) at the colour subcarrier, 3.579545 MHz, is 2.525 (+8.04 dB). The PAL values follow from it the same way:

| Property | NTSC (Figure 9) | PAL (Figure 12) |
|----------|-----------------|-----------------|
| High-frequency gain \(t_1/t_2\) | 2.667 (+8.52 dB) | 4 (+12.04 dB) |
| Zero \(1/(2\pi t_1)\) | 497.4 kHz | 397.9 kHz |
| Pole \(1/(2\pi t_2)\) | 1.326 MHz | 1.592 MHz |
| \(\lvert A \rvert\) at the colour subcarrier | 2.525 (+8.04 dB) at 3.579 545 MHz | 3.780 (+11.55 dB) at 4.433 619 MHz |
| \(\lvert A \rvert\) at the video band edge | 2.561 (+8.17 dB) at 4.2 MHz | 3.852 (+11.71 dB) at 5.5 MHz |
| \(\lvert A \rvert\) at the 3.75 MHz pilot burst | — | 3.703 (+11.37 dB) |

Over the PAL §9.2.4 tolerances the high-frequency gain is 3.843–4.163.

**Overshoot on PAL** (Derived from the network and the [FM modulation](fm-modulation.md) law, 7.1 MHz + 8/7 kHz per mV). An instantaneous step of \(\Delta\) mV first appears as \(4\Delta\):

| Step | Initial peak | Instantaneous carrier |
|------|--------------|-----------------------|
| white (700 mV) → sync tip (−300 mV) | −3300 mV | 3.329 MHz |
| sync tip (−300 mV) → white (700 mV) | +3700 mV | 11.329 MHz |
| pilot burst trough (−600 mV) → white (700 mV) | +4600 mV | 12.357 MHz |
| white (700 mV) → pilot burst trough (−600 mV) | −4500 mV | 1.957 MHz |

These are limits for an instantaneous step. In PAL video the pilot burst never meets white, since sync and the back porch lie between them; a step to white from any point of a settled burst peaks at 4052 mV (11.73 MHz). The carrier stays positive in every case.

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
| \(F_m\) | Modelling rate | NTSC 945/11 MHz ≈ 85.91 MHz; PAL 106 406 850 Hz (24 × the colour subcarrier on both) | [Rate conversion](rate-conversion.md) |
| \(x[m]\), \(y[m]\) | Video in and out, in IRE (NTSC) or mV (PAL) | — | — |
| \(h[m]\) | The high-pass branch | starts at 0, with the input 0 (blanking) before the run | Model choice: the filter starts at rest on blanking, as in [Rate conversion](rate-conversion.md) |
| \(g\), \(p\) | The branch's gain and pole | from \(t_2\) and \(F_m\) at nominal: 0.9537 and −0.9075 (NTSC); 0.9551 and −0.9102 (PAL) | Derived: the bilinear transform of the branch |

The branch sees only differences of the input, so a constant level passes through exactly, with a gain of exactly 1. A step's first output sample is \(1 + (t_1/t_2 - 1)\,g\) times the step: 2.590 on NTSC and 3.865 on PAL, against the continuous network's 2.667 and 4 (the one-sample bandwidth at \(F_m\)).

### Numerical settings

| Setting | Value | Why |
|---------|-------|-----|
| Discretisation | Bilinear transform at \(F_m\), without pre-warping | Model choice. The transform shifts frequencies by 1.6 % at 6 MHz on NTSC and 1.06 % on PAL; because the gain is nearly flat there, the realised gain stays within 0.0055 dB (NTSC) and 0.0056 dB (PAL) of \(A\) from 0.1 to 6 MHz, a ninth of the 0.05 dB the model allows (Model choice: an accuracy target, not an IEC tolerance) |
| Clipping | None | Model choice. IEC 60857 §9.2.4 and IEC 60856 §9.2.4 specify a linear network, and no source documents a clipper in LaserVision mastering |

## Settings

| Block | Keys |
|-------|------|
| [`video_pre_emphasis`](../reference/project-file.md#video_pre_emphasis) | `t1_ns` (NTSC 320, 312–328 in tolerance; PAL 400, 392–408), `t2_ns` (NTSC 120, 118–122; PAL 100, 98–102) |

The defaults and tolerances follow the run's standard (IEC 60857 §9.2.4 on NTSC, IEC 60856 §9.2.4 on PAL).

`t1_ns` must be greater than `t2_ns`. There is no bypass: a disc without pre-emphasis is not a LaserVision disc.

## Checking it

The `video_pre_emphasis` [diagnostic tap](../reference/diagnostic-taps.md) writes the video after this step.

## Technical detail

[S4 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s04-video-pre-emphasis.md){target="_blank"}: the discrete filter and its accuracy, with a PAL (IEC 60856) section.
