# Audio Pre-emphasis

Step 8 of 20 · Analogue audio · previous: [CX compression](cx-compression.md) · next: [Audio FM modulation](audio-fm-modulation.md)

## In real mastering

As with the video, FM demodulation adds more noise at high audio frequencies than at low ones. So each sound channel is boosted above about 2.1 kHz, \(1/(2\pi t_1)\), before it modulates its subcarrier, and the player cuts it back after demodulation (IEC 60857 §8.3, Figure 5; IEC 60856 §8.3, Figure 5 on PAL).

## What ld-creator does

Each channel is pre-emphasised by IEC 60857 Figure 5 (NTSC) or IEC 60856 Figure 5 (PAL), \(A = 1 + j\omega t_1\), with the same \(t_1\) on both standards. A full-scale tone at frequency \(f\) therefore deviates its subcarrier by \(100\ \text{kHz}\cdot\sqrt{1 + (2\pi f t_1)^2}\) (100 kHz at full scale is §8.1's 100 % modulation in both standards): with \(t_1\) = 75 µs, 110.5 kHz at 1 kHz, and the §8.1 limit of 150 kHz at \(f = \sqrt{1.25}/(2\pi t_1)\) = 2.37 kHz, on NTSC and PAL alike. The figure holds for both standards.

![Audio pre-emphasis gain against frequency](images/audio-pre-emphasis.svg)

The [audio FM modulator](audio-fm-modulation.md) needs the phase, the integral of the pre-emphasised signal, which has a closed form, so no derivative is ever taken numerically. The samples are joined by a band-limited interpolation, as a mastering chain's reconstruction filter would join them (Model choice: no document gives the recorder's reconstruction filter).

Figure 5's \(1 + j\omega t_1\) has no pole, which no circuit can realise; a real network has one somewhere above the audio band, but no document gives it. The model uses no pole (Model choice): with the input band-limited to 24 kHz the response is finite, and a pole at any frequency from 240 kHz up would change the gain at 24 kHz by at most \(20\log_{10}\sqrt{1 + (24/240)^2}\) = 0.043 dB.

### The equations

The pre-emphasised signal is the programme plus \(t_1\) times its rate of change, which is IEC 60857 §8.3 Figure 5's \(A = 1 + j\omega t_1\) (the formula is printed in IEC 60856 Figure 5, the same response for PAL); the programme between samples is the interpolation of the samples by the kernel \(\kappa\), and \(u\) is the [audio input](audio-input.md)'s sample time in samples:

\[
y(t) = x(t) + t_1\,x'(t), \qquad x(t) = \sum_m x_m\,\kappa(u - m)
\]

\[
u = 48\,000\ \text{Hz}\cdot\Bigl(t - \tfrac{57/90}{4f_{sc}}\Bigr) + \tfrac{8008\,F}{5}\ \ \text{(NTSC)}, \qquad u = 48\,000\ \text{Hz}\cdot\Bigl(t - \tfrac{1/2}{4f_{sc}}\Bigr) + 1920\,F\ \ \text{(PAL)}
\]

At the modelling-rate samples \(t_n = n/F_m\) the position is an exact fraction (Derived from the [audio input](audio-input.md)'s sample times and the [rate conversion](rate-conversion.md)'s \(F_m\)):

\[
u_n = \frac{22\,(15n - 57) + 8008 \cdot 118\,125\,F}{590\,625}\ \ \text{(NTSC)}, \qquad u_n = \frac{320\,(n - 3 + 4\,256\,274\,F)}{709\,379}\ \ \text{(PAL)}
\]

On PAL, \(48\,000\ \text{Hz}/F_m = 320/709\,379\); the −3 is the origin, half a 4fsc period, which is exactly 3 modelling-rate samples; and 4 256 274 is the number of modelling-rate samples per frame.

Its integral, which the modulator uses, follows exactly (Derived: integrate each term):

\[
\int_0^t y\,d\tau = X(t) + t_1\,x(t) - t_1\,x(0), \qquad X(t) = \frac{1}{48\,000\ \text{Hz}}\sum_m x_m\,K(u - m), \qquad K(v) = \int_{-\infty}^{v} \kappa
\]

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(x_m\) | WAV sample \(m\) as a fraction of full scale (compressed with CX on) | — | [Audio input](audio-input.md), [CX compression](cx-compression.md) |
| \(t_1\) | Pre-emphasis time constant | 75 µs ± 1.5 µs, both standards | PAL: IEC 60856 §8.3 Figure 5, value and tolerance. NTSC: IEC 60857 §8.3 Figure 5 (the curve); 75 µs from Isailović, *Videodisc and Optical Memory Systems* (1985) §1.9.1; the tolerance is a Model choice, IEC 60856 Figure 5's taken for NTSC |
| \(\kappa\) | Interpolation kernel: a Kaiser-windowed sinc cut off at 24 kHz, normalised so \(\sum_m \kappa(v - m) = 1\) | half-width 20 samples, β = 10.4 | The window from J. F. Kaiser, "Nonrecursive digital filter design using the I₀-sinh window function", Proc. IEEE ISCAS (1974); the half-width and β are a Model choice (Numerical settings) |
| \(u\) | The instant's position in WAV samples | exact: an integer over 590 625 (NTSC) or 709 379 (PAL) | Derived from the [audio input](audio-input.md)'s sample times |
| \(F_m\) | Modelling rate | NTSC: 945/11 MHz ≈ 85.91 MHz. PAL: 106 406 850 Hz | [Rate conversion](rate-conversion.md) |
| \(F\) | The run's first frame | 0 by default | `input.first_frame` |
| \(K\) | The kernel's running integral: 0 below \(-20\), 1 above 20 | — | Derived from \(\kappa\) |

The NTSC Figure 5, as transcribed, gives the \(1 + j\omega t_1\) curve without the formula or the value of \(t_1\); 75 µs is Isailović's, and \(1/(2\pi\cdot 75\ \mu\text{s})\) = 2.12 kHz matches his corner frequency. The NTSC tolerance has no source yet; the PAL figure's is used. IEC 60856 Figure 5 is complete: it prints the formula and \(t_1\) = 75 ± 1.5 µs, so on PAL both are sourced.

### Numerical settings

The kernel, its table, the integral and the images are on the 48 kHz grid of the WAV, the same on NTSC and PAL; only the position \(u_n\) and the number of modelling-rate samples per interval differ.

| Setting | Value | Why |
|---------|-------|-----|
| Kernel | Half-width 20 samples, β = 10.4 | Model choice, from a scan of β at that half-width. The design targets, also a Model choice, are within \(10^{-5}\) of flat to 20 kHz (Isailović's audio bandwidth) and images at most −100 dB from 28 kHz; this kernel meets both on the normalised kernel: within \(7.8 \times 10^{-6}\) of flat to 20 kHz, images at most −102.8 dB from 28 kHz. Kaiser's formula for 100 dB gives β = 10.06, which leaves the response \(1.23 \times 10^{-5}\) from flat at 20 kHz |
| Kernel table | One polynomial of degree 13 per sample interval, through the kernel at the interval's 14 Chebyshev nodes; \(K\) and \(\kappa'\) are its exact integral and derivative | Model choice. Within \(7 \times 10^{-15}\) of the kernel. Normalising at every node makes the 40 polynomials sum to 1 exactly, so a constant input gives \(y = x\) |
| Evaluation | Per 48 kHz interval, the 40 samples around it are combined into one polynomial for the phase and one for \(y\); each modelling-rate instant costs one Horner evaluation of each | Model choice: about 1790 modelling-rate samples (\(F_m\)/48 kHz) share each interval on NTSC, about 2216.8 on PAL |
| Position | \(u_n\) held as a 64-bit integer numerator over 590 625 (NTSC) or 709 379 (PAL), split exactly into the interval \(m\) and its fraction, rounded once | Derived from the equation above. Exact for any run length: on the longest PAL side, 4809 s, the numerator stays a factor \(2.8 \times 10^{4}\) below \(2^{63}\) |
| Integral | \(X\) is an exact 64-bit prefix sum of the integer codes plus 40 kernel terms | Derived from the integral above. No rounding accumulates over a run of any length |
| Images in \(y\) | The kernel's images, raised by the pre-emphasis \(\lvert 1 + j\omega t_1\rvert\), reach −80.4 dB of full scale at 28 kHz | Derived from the kernel's images and \(\lvert 1 + j\omega t_1\rvert\). They lie above the audio band, and the player's de-emphasis returns them to −103 dB before its low-pass |

## Settings

| Block | Keys |
|-------|------|
| [`audio_pre_emphasis`](../reference/project-file.md#audio_pre_emphasis) | `t1_us` (default 75; 73.5–76.5 in tolerance on both standards, IEC 60856 Figure 5) |

## Checking it

This step has no tap of its own: the `audio_subcarrier_modulator` [diagnostic tap](../reference/diagnostic-taps.md) writes each subcarrier's deviation, which is \(k_d\,y\), the pre-emphasised programme in hertz.

## Technical detail

[A3 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/a03-audio-pre-emphasis.md){target="_blank"}: the kernel's design, the closed-form integral and their accuracy.
