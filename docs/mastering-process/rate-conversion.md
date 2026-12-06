# Rate Conversion

Step 2 of 20 · Programme · previous: [Programme input](programme-input.md) · next: [Group-delay pre-distortion](group-delay-predistortion.md)

## In real mastering

Nothing: the mastering electronics are analogue and the signal is continuous. This step exists only inside the model.

## What ld-creator does

The video arrives at 4fsc, about 14.3 MHz on NTSC and 17.7 MHz on PAL. That is enough to describe the video itself, but not the steps that follow. Each pit edge must be placed to within 4 ps on NTSC and 2.6 ps on PAL (the [recording limiter's](recording-limiter.md) edge-time budget), and the frequency-modulated carrier swings as high as 12.15 MHz (NTSC) or 12.36 MHz (PAL) on sharp edges ([FM modulation](fm-modulation.md)). So the video is resampled to the **modelling rate**, six times the input rate on both standards:

\[
F_m = 6 \times 4f_{sc} = 24 f_{sc}
\]

| Standard | 4fsc | \(F_m\) |
|----------|------|---------|
| NTSC | 14 318 181.82 Hz | \(\frac{945}{11}\) MHz ≈ 85 909 090.9 Hz |
| PAL | 17 734 475 Hz | 106 406 850 Hz (4 256 274 samples per frame) |

That is exactly 6 modelling-rate samples per input sample.

The resampler is a band-limited interpolator (a Kaiser-windowed sinc, 40 taps per output sample). It is designed to add no error of its own that matters: from 0 to 6 MHz its magnitude error must be under 0.01 dB and its delay error under 0.1 ns. These limits are Derived: 0.01 dB is a tenth of the ±0.1 dB magnitude allowed in [group-delay pre-distortion](group-delay-predistortion.md) and a fifth of the 0.05 dB allowed in [pre-emphasis](pre-emphasis.md), and 0.1 ns is far inside the ±15 ns of IEC 60857 §9.1.7 and IEC 60856 §9.1.6. On PAL the 0–6 MHz band covers the 5.5 MHz PAL video band.

### The equations

**The modelling rate** (Derived). Later steps find each pit edge by interpolating the carrier's phase between modelling-rate samples, with a cubic through the phase and its slope at each end. That cubic's error over a sample period \(h = 1/F_m\) is at most

\[
|\varphi(t) - \varphi_H(t)| \le \frac{h^4}{384} \max|\varphi''''|, \qquad
\max|\varphi''''| \le 2\pi\,(2\pi B)^3\,\Delta f_{\max}
\]

On NTSC, at \(F_m = 6 \times 4f_{sc}\), this is \(1.1 \times 10^{-4}\) rad, an edge-time error \(\delta\varphi/(2\pi f)\) of 1.45 ps at 12.15 MHz: 36 % of the 4 ps budget. By the same bound, \(5 \times 4f_{sc}\) would use 75 % of it, leaving less than half for the other steps, so 6 is the smallest whole multiple of 4fsc that is enough (Model choice: more than half the budget is kept for the other steps). A whole multiple keeps the input and output time grids in an exact ratio.

| Symbol | Meaning | NTSC value | Source |
|--------|---------|------------|--------|
| \(F_m\) | Modelling rate | \(6 \times 4f_{sc}\) = 85 909 090.9 Hz | Derived: the bound above |
| \(f_{sc}\) | Colour subcarrier | 315/88 MHz | [Programme input](programme-input.md) |
| \(\varphi\), \(\varphi_H\) | Carrier phase, and its cubic interpolant | — | [FM modulation](fm-modulation.md) |
| 384 | Constant of the cubic Hermite error bound | — | de Boor, *A Practical Guide to Splines*, ch. II |
| \(B\) | Bandwidth of the video, the input's Nyquist frequency \(2f_{sc}\) | 7.16 MHz | Derived: the sampling theorem for the 4fsc input; the later video steps are linear filters, so they add no content above it |
| \(\Delta f_{\max}\) | Largest carrier deviation from blanking: the pre-emphasis overshoot of a sync-to-white step, 12.15 − 8.1 MHz | 4.05 MHz | Derived from IEC 60857 §9.2.2–9.2.4 ([Pre-emphasis](pre-emphasis.md), [FM modulation](fm-modulation.md)) |
| \((2\pi B)^3\) | Bernstein's inequality for the third derivative of a signal band-limited to \(B\) | — | Bernstein's inequality for band-limited functions |
| 4 ps | Edge-time budget | 4 ps | Derived in [Recording limiter](recording-limiter.md): an edge error \(\delta t\) moves the decoded frequency by \(2f^2\delta t\), held below 0.1 IRE (1 214 Hz) at 12.15 MHz |

**The modelling rate on PAL** (Derived). The same bound, with the PAL values, gives:

| Symbol | Meaning | PAL value | Source |
|--------|---------|-----------|--------|
| \(F_m\) | Modelling rate | \(6 \times 4f_{sc}\) = 106 406 850 Hz | Derived: the bound below |
| \(f_{sc}\) | Colour subcarrier | 4 433 618.75 Hz | [Programme input](programme-input.md) |
| \(B\) | Bandwidth of the video, \(2f_{sc}\) | 8.867 MHz | Derived: the sampling theorem for the 4fsc input |
| \(\Delta f_{\max}\) | Largest carrier deviation from blanking: the pre-emphasis overshoot of a step from the pilot burst's trough (−600 mV) to white (700 mV), which first peaks at −600 + 4 × 1300 = 4600 mV, 12.36 MHz | 5.26 MHz | Derived from IEC 60856 §9.1.2 and §9.2.2–9.2.4 ([Pre-emphasis](pre-emphasis.md), [FM modulation](fm-modulation.md)) |
| 2.6 ps | Edge-time budget | 2.6 ps | Derived in [Recording limiter](recording-limiter.md) the same way, from 0.7 mV (800 Hz of carrier) |

| \(F_m\) | Phase error bound | Edge-time error at 12.36 MHz | Share of the 2.6 ps budget |
|---------|-------------------|------------------------------|----------------------------|
| \(5 \times 4f_{sc}\) = 88.67 MHz | \(2.4 \times 10^{-4}\) rad | 3.1 ps | 119 % |
| \(6 \times 4f_{sc}\) = 106.41 MHz | \(1.16 \times 10^{-4}\) rad | 1.49 ps | 58 % |
| \(7 \times 4f_{sc}\) = 124.14 MHz | \(6.3 \times 10^{-5}\) rad | 0.80 ps | 31 % |

\(5 \times 4f_{sc}\) fails on this error alone, so 6 is again the smallest whole multiple that is enough, but on PAL it does not leave half the budget for the other steps: with the rounding of the phase and its slice target (0.39 ps) and the edge-time rounding over the longest PAL side (0.45 ps) ([Recording limiter](recording-limiter.md)), the total is 2.34 ps, 90 % of the budget (Model choice: \(6 \times 4f_{sc}\) kept with this margin, since \(7 \times 4f_{sc}\) would cost about 17 % more). The bound is a worst case: real video never steps from the pilot burst's trough straight to white, since the back porch lies between them.

**Output positions** (Derived). Output sample \(m\) is at \(t_m = m/F_m\), with the same time origin as the input. On NTSC input sample \(n\) is at \((n + 57/90)/4f_{sc}\), and on PAL at \((n + 1/2)/4f_{sc}\) ([Programme input](programme-input.md)). In input sample periods, output sample \(m\) therefore sits at

\[
u_m = \frac{m}{6} - \frac{57}{90} = \frac{15m - 57}{90}\ \ \text{(NTSC)}, \qquad
u_m = \frac{m}{6} - \frac{1}{2} = \frac{m - 3}{6}\ \ \text{(PAL)}
\]

The fraction of \(u_m\) repeats every 6 outputs, so the interpolator has 6 fixed sets of weights on both standards. On NTSC no output falls exactly on an input sample; on PAL every sixth output (\(m \equiv 3 \pmod 6\)) does, and that set of weights copies the input sample.

**Interpolation** (Model choice: a standard windowed-sinc interpolator, sized to meet the limits above). Each output is a weighted sum of the 40 input samples nearest to it:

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
| \(x[n]\) | Input video at 4fsc, in IRE (NTSC) or mV (PAL) | 0 (blanking) before and after the run | [Programme input](programme-input.md); the value outside the run is a Model choice (Numerical settings below) |
| \(y[m]\) | Output video at \(F_m\), in IRE (NTSC) or mV (PAL) | — | — |
| 6 | Output samples per input sample | \(F_m / 4f_{sc}\) | Derived: from \(F_m\) |
| 57/90, 1/2 | Input time origin, in input samples after 0H (NTSC, PAL) | — | [Programme input](programme-input.md) |
| \(s\) | Distance from output to input sample, in input sample periods | — | — |
| 20 | Half-width of the kernel, in input samples (40 taps) | 20 | Model choice: Numerical settings below |
| \(\beta\) | Kaiser window shape | 9 | Model choice: Numerical settings below |
| \(I_0\) | Modified Bessel function of the first kind, order 0 | — | Kaiser, 1974 |

### Numerical settings

| Setting | Value | Why |
|---------|-------|-----|
| Kernel | Kaiser-windowed sinc, cut-off \(2f_{sc}\), ±20 input samples (40 taps), \(\beta = 9\), the same on both standards | Model choice. Computed from the 6 weight sets from 0 to 6 MHz: magnitude error ≤ 0.0005 dB and delay error ≤ 0.079 ns on NTSC, ≤ 0.0003 dB and ≤ 0.016 ns on PAL (6 MHz lies further below PAL's higher cut-off), against the 0.01 dB and 0.1 ns allowed (a tenth of the [group-delay](group-delay-predistortion.md) and [pre-emphasis](pre-emphasis.md) tolerances) |
| Images | NTSC: ≥ 91.5 dB down from 8.32 MHz (4fsc − 6 MHz) upwards. PAL: ≥ 96.8 dB down from 11.73 MHz upwards | Computed from the kernel. 91.5 dB below a 140 IRE signal is 0.004 IRE, which after the pre-emphasis gain of at most \(t_1/t_2 = 2.67\) moves the carrier by at most 120 Hz, a tenth of the 1 214 Hz behind the edge budget. On PAL, 96.8 dB below 1000 mV is 0.015 mV, which after the gain of at most 4 moves the carrier by at most 66 Hz |
| Weight normalisation | Each set divided by its sum | Model choice: DC gain 1 to rounding, so constant levels pass unchanged |
| Run ends | Input taken as 0 IRE (NTSC) or 0 mV (PAL) outside the run | Model choice: 0 is blanking, the level that ends line 525 (NTSC) or line 625 (PAL) before line 1 |
| Sine and \(I_0\) | Computed from basic arithmetic only: sine from the Taylor series of \(\sin x\) to \(x^{17}\) and \(\cos x\) to \(x^{18}\), after exact reduction of the argument to within an eighth of a turn (\(\lvert x\rvert \le \pi/4\)); \(I_0\) by its power series, summed until a term no longer changes the sum | Model choice: the weights, and so the output, are identical on every host |
| Cost | 40 multiply-adds per output sample | Follows from the 40 taps. A PAL second has 1.24 times as many \(F_m\) samples as an NTSC second |

## Settings

None.

## Checking it

The `video_rate_converter` [diagnostic tap](../reference/diagnostic-taps.md) writes the video at the modelling rate, in IRE on NTSC and in mV on PAL; its descriptor records the standard and \(F_m\).

## Technical detail

[S2 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s02-video-rate-converter.md){target="_blank"}: why 24 fsc, and the error budget it meets, with a PAL (IEC 60856) section.
