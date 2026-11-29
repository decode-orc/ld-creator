# Rate Conversion

Step 2 of 20 · Programme · previous: [Programme input](programme-input.md) · next: [Group-delay pre-distortion](group-delay-predistortion.md)

## In real mastering

Nothing: the mastering electronics are analogue and the signal is continuous. This step exists only inside the model.

## What ld-creator does

The video arrives at 4fsc, about 14.3 MHz. That is enough to describe the video itself, but not the steps that follow. Each pit edge must be placed to within a few picoseconds, and the frequency-modulated carrier swings as high as about 12 MHz. So the video is resampled to the **modelling rate**:

\[
F_m = 24 f_{sc} = \frac{945}{11}\ \text{MHz} \approx 85.909\ \text{MHz}
\]

That is exactly 6 modelling-rate samples per input sample.

The resampler is a band-limited interpolator (a Kaiser-windowed sinc, 40 taps per output sample). It is designed to add no error of its own that matters: from 0 to 6 MHz its magnitude error is under 0.01 dB and its delay error under 0.1 ns. That is ten times inside the tolerances of the next two steps.

### The equations

**The modelling rate.** Later steps find each pit edge by interpolating the carrier's phase between modelling-rate samples, with a cubic through the phase and its slope at each end. That cubic's error over a sample period \(h = 1/F_m\) is at most

\[
|\varphi(t) - \varphi_H(t)| \le \frac{h^4}{384} \max|\varphi''''|, \qquad
\max|\varphi''''| \le 2\pi\,(2\pi B)^3\,\Delta f_{\max}
\]

At \(F_m = 6 \times 4f_{sc}\) this is \(1.1 \times 10^{-4}\) rad, an edge-time error of 1.45 ps at 12.15 MHz: 36 % of the 4 ps budget. \(5 \times 4f_{sc}\) would use 75 % of it, leaving too little for the other steps, so 6 is the smallest whole multiple of 4fsc that is enough.

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(F_m\) | Modelling rate | \(6 \times 4f_{sc}\) = 85 909 090.9 Hz | the bound above |
| \(f_{sc}\) | Colour subcarrier | 315/88 MHz | [Programme input](programme-input.md) |
| \(\varphi\), \(\varphi_H\) | Carrier phase, and its cubic interpolant | — | [FM modulation](fm-modulation.md) |
| 384 | Constant of the cubic Hermite error bound | — | de Boor, *A Practical Guide to Splines*, ch. II |
| \(B\) | Bandwidth of the video, the input's Nyquist frequency \(2f_{sc}\) | 7.16 MHz | the 4fsc input |
| \(\Delta f_{\max}\) | Largest carrier deviation from blanking: the pre-emphasis overshoot of a sync-to-white step, 12.15 − 8.1 MHz | 4.05 MHz | [Pre-emphasis](pre-emphasis.md), [FM modulation](fm-modulation.md) |
| \((2\pi B)^3\) | Bernstein's inequality for the third derivative of a signal band-limited to \(B\) | — | Bernstein's inequality |
| 4 ps | Edge-time budget | 4 ps | [Recording limiter](recording-limiter.md) |

**Output positions.** Output sample \(m\) is at \(t_m = m/F_m\), with the same time origin as the input, where input sample \(n\) is at \((n + 57/90)/4f_{sc}\). In input sample periods, output sample \(m\) therefore sits at

\[
u_m = \frac{m}{6} - \frac{57}{90} = \frac{15m - 57}{90}
\]

The fraction of \(u_m\) repeats every 6 outputs, so the interpolator has 6 fixed sets of weights. No output falls exactly on an input sample.

**Interpolation.** Each output is a weighted sum of the 40 input samples nearest to it:

\[
y[m] = \sum_{j=0}^{39} c_{p,j}\, x[n_0 - 19 + j], \qquad n_0 = \lfloor u_m \rfloor, \quad p = m \bmod 6
\]

\[
c_{p,j} = \frac{k(u_m - n_0 + 19 - j)}{\sum_{i=0}^{39} k(u_m - n_0 + 19 - i)}
\]

The kernel \(k\) is a sinc with its cut-off at the input's Nyquist frequency \(2f_{sc}\), shaped by a Kaiser window (Kaiser, 1974):

\[
k(s) = \frac{\sin \pi s}{\pi s} \cdot \frac{I_0\!\left(\beta\sqrt{1 - (s/20)^2}\right)}{I_0(\beta)}, \quad |s| \le 20, \qquad
I_0(z) = \sum_{l=0}^{\infty} \left(\frac{(z/2)^l}{l!}\right)^2
\]

Dividing each set of weights by its sum makes the gain at DC exactly 1, so constant levels such as blanking and white pass unchanged.

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(x[n]\) | Input video at 4fsc, in IRE | 0 IRE (blanking) before and after the run | [Programme input](programme-input.md) |
| \(y[m]\) | Output video at \(F_m\), in IRE | — | — |
| 6 | Output samples per input sample | \(F_m / 4f_{sc}\) | — |
| 57/90 | Input time origin, in input samples after 0H | — | [Programme input](programme-input.md) |
| \(s\) | Distance from output to input sample, in input sample periods | — | — |
| 20 | Half-width of the kernel, in input samples (40 taps) | 20 | Numerical settings below |
| \(\beta\) | Kaiser window shape | 9 | Numerical settings below |
| \(I_0\) | Modified Bessel function of the first kind, order 0 | — | — |

### Numerical settings

| Setting | Value | Why |
|---------|-------|-----|
| Kernel | Kaiser-windowed sinc, cut-off \(2f_{sc}\), ±20 input samples (40 taps), \(\beta = 9\) | Measured on the 6 weight sets from 0 to 6 MHz: magnitude error ≤ 0.0005 dB and delay error ≤ 0.079 ns, against the 0.01 dB and 0.1 ns allowed (a tenth of the [group-delay](group-delay-predistortion.md) and [pre-emphasis](pre-emphasis.md) tolerances) |
| Images | ≥ 91.5 dB down from 8.32 MHz (4fsc − 6 MHz) upwards | 91.5 dB below a 140 IRE signal is 0.004 IRE, which after pre-emphasis moves the carrier by at most 120 Hz, a tenth of the 1 214 Hz behind the edge budget |
| Weight normalisation | Each set divided by its sum | DC gain 1 to rounding |
| Run ends | Input taken as 0 IRE outside the run | 0 IRE is blanking, the level that ends line 525 before line 1 |
| Sine and \(I_0\) | Computed from basic arithmetic only: sine by its Taylor series to \(x^{17}\) after exact reduction to \(\lvert x\rvert \le \pi/4\); \(I_0\) by its power series, summed until a term no longer changes the sum | The weights, and so the output, are identical on every host |
| Cost | 40 multiply-adds per output sample | — |

## Settings

None.

## Checking it

The `video_rate_converter` [diagnostic tap](../reference/diagnostic-taps.md) writes the video in IRE at the modelling rate.

## Technical detail

[S2 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s02-video-rate-converter.md){target="_blank"}: why 24 fsc, and the error budget it meets.
