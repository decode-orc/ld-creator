# Group-delay Pre-distortion

Step 3 of 20 · Mastering signal processing · previous: [Rate conversion](rate-conversion.md) · next: [Pre-emphasis](pre-emphasis.md)

## In real mastering

A player's video low-pass filter delays high video frequencies more than low ones. That would smear colour against brightness. So the mastering chain gives the recorded video the **opposite** distortion, advancing the high frequencies, and the player's output comes out flat. IEC 60857 §9.1.7 (NTSC) and IEC 60856 §9.1.6 (PAL) specify the pre-distortion "to equalize the group delay distortion of the playback low-pass filter".

## What ld-creator does

The video passes through a filter with a flat magnitude and the group delay of IEC 60857 §9.1.7 (NTSC) or IEC 60856 §9.1.6 (PAL), relative to 0.5 MHz. Both clauses specify the delay only, so the flat magnitude is a Model choice. On NTSC the table and tolerances are IEC 60857 §9.1.7 and Figure 8, as replaced by Amendment 2 (the same curve and band, with the axis labelled 3.58 MHz instead of 3.6):

![The §9.1.7 delay against frequency, with the Figure 8 tolerance band](images/group-delay.svg)

| f (MHz) | Delay (ns) | Tolerance (ns) |
|---------|-----------|----------------|
| 0.5 | 0 (reference) | — |
| 2 | −15 | ±15 |
| 3 | −45 | ±15 |
| 3.58 | −80 | ±15 |
| 4 | −135 | ±30 |
| 4.2 | −200 | ±50 |

On PAL the table and tolerances are IEC 60856 §9.1.6 and Figure 11 (Amendments 1 and 2 do not change them). Figure 11 draws a ±15 ns band below 0.5 MHz and straight lines between the tolerance points above it:

![The IEC 60856 §9.1.6 delay against frequency, with the Figure 11 tolerance band and the realised PAL filter](images/group-delay-pal.svg)

| f (MHz) | Delay (ns) | Tolerance (ns) |
|---------|-----------|----------------|
| 0.5 | 0 (reference) | — |
| 2 | −10 | ±15 |
| 3 | −35 | ±15 |
| 4 | −85 | ±20 |
| 4.43 | −135 | ±20 |
| 4.8 | −200 | ±50 |

Between the table points the delay follows a smooth curve through them, which stays inside the tolerance band (Model choice: Figures 8 and 11 draw straight lines between the points, and only require the delay to stay inside the band). Below 0.5 MHz the target is 0, the middle of the ±15 ns band both figures draw there. On NTSC, above 4.2 MHz, where §9.1.7 is silent, it holds −200 ns and the magnitude stays flat (Model choice: NTSC video is band-limited to 4.2 MHz by SMPTE 170M-2004, and the player's low-pass filter that §9.1.7 equalises removes content above it). The filter is designed from the table each time a run starts. A filter cannot advance a signal, so it is built with a constant extra delay, which ld-creator then removes exactly. A 0.5 MHz component therefore leaves with no delay, to within the fit's residual, 0.3 ns on NTSC and 0.35 ns on PAL (S3 note).

On PAL the method is the same. Above 4.8 MHz, where §9.1.6 is silent, the target holds −200 ns and the magnitude stays flat through the 5.5 MHz PAL video band (Model choice, as on NTSC). The realised PAL delays, relative to 0.5 MHz, are −9.4, −34.7, −86.1, −136.4 and −198.4 ns at 2, 3, 4, 4.43 and 4.8 MHz; every 10 kHz from 0.6 to 4.8 MHz the delay is at least 11.5 ns inside the Figure 11 band. The §9.1.2 pilot burst ([Programme input](programme-input.md)) passes as video: at 3.75 MHz it leaves 67.3 ns earlier than 0.5 MHz content, which the player's low-pass filter restores like any other 3.75 MHz component.

The [pre-emphasis](pre-emphasis.md) that follows has a group delay of its own, which the player's de-emphasis cancels, so it is not counted against §9.1.7 (NTSC) or §9.1.6 (PAL). The two steps are linear, so their order does not change the result; this order follows the standard, where §9.1 is the video signal and §9.2.4 is applied "prior to modulation".

### The equations

**The target delay** (Model choice). Between the table points, the delay \(t_d(f)\) is a shape-preserving cubic (Fritsch and Butland, 1984) through \((0, 0)\) and the table. On each interval \([f_i, f_{i+1}]\) it is the cubic with the values \(t_i\), \(t_{i+1}\) and the slopes \(d_i\), \(d_{i+1}\) at its ends. Each interior slope is a weighted harmonic mean of the slopes of the two neighbouring chords:

\[
d_i = \frac{w_L + w_R}{w_L/\delta_{i-1} + w_R/\delta_i}, \qquad
w_L = 2h_i + h_{i-1}, \quad w_R = h_i + 2h_{i-1}, \quad
\delta_i = \frac{t_{i+1} - t_i}{h_i}
\]

with \(d_i = 0\) where the two chords differ in sign or either is flat. The slopes at both ends are 0, and the curve is held constant below 0 and above the last point. So it passes through every point, has a continuous slope, and between two points stays within their values.

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(f_i\), \(t_i\) | Table frequencies and delays, after a first point \((0, 0)\) | the tables above | IEC 60857 §9.1.7, Figure 8 (Amendment 2) on NTSC; IEC 60856 §9.1.6, Figure 11 on PAL; the point \((0, 0)\) is a Model choice, the middle of the ±15 ns band below 0.5 MHz |
| \(h_i\) | Interval width, \(f_{i+1} - f_i\) | — | — |
| \(\delta_i\) | Chord slope over interval \(i\) | — | — |
| \(d_i\) | Slope of the curve at point \(i\) | 0 at both ends | Fritsch and Butland, *SIAM J. Sci. Stat. Comput.* 5, 1984; the zero end slopes are a Model choice, so the curve joins the constant parts smoothly |

**The filter** (Model choice: an FIR filter, sized in Numerical settings). The filter has \(N\) taps, one input sample period apart: 48 on NTSC and 58 on PAL, the same span of about 3.2 µs. It runs on the video at the modelling rate \(F_m\), where an input period is 6 samples:

\[
y[m] = \sum_{k=0}^{N-1} c_k\, x[m + D - 6k], \qquad
H(f) = \sum_{k=0}^{N-1} c_k\, e^{-j2\pi f k T}
\]

**The fit** (Model choice: weighted least squares). The taps make \(H(f)\) as close as possible to a response of unit magnitude whose phase gives the delay \(\tau_b + t_d(f)\):

\[
\min_{c} \sum_i w_i \left| H(f_i) - e^{j2\pi\theta(f_i)} \right|^2, \qquad
\theta(f) = -\left(f\,\tau_b + \int_0^f t_d(\nu)\,d\nu\right)
\]

The minimum solves the \(N\) normal equations, each with a small ridge \(\varepsilon\) on its diagonal:

\[
\sum_{l} c_l \left( \sum_i w_i \cos 2\pi f_i (k - l) T + \varepsilon\,G_0\,[k = l] \right)
= \sum_i w_i \cos 2\pi\bigl(\theta(f_i) + f_i k T\bigr), \qquad
G_0 = \sum_i w_i
\]

The taps are then divided by their sum, so that \(H(0) = 1\) and constant levels (sync tip, blanking, white) pass unchanged.

**The constant delay** (Derived). \(\tau_b\) puts the spread of target delays in the middle of the filter's span, rounded to whole modelling-rate periods so that removing it is an exact shift:

\[
D = \operatorname{round}\!\left( F_m \left( \frac{N-1}{2} T - \frac{\min_i t_i}{2} \right) \right), \qquad \tau_b = \frac{D}{F_m}
\]

For the §9.1.7 table (NTSC), \(23.5\,T + 100\ \text{ns} = 1\,741.27\) ns, so \(D = 150\) and \(\tau_b = 1\,746.03\) ns. For the §9.1.6 table (PAL), \(28.5\,T + 100\ \text{ns} = 1\,707.04\) ns, so \(D = 182\) and \(\tau_b = 1\,710.42\) ns. The delay the step adds at frequency \(f\) is the filter's group delay less \(\tau_b\):

\[
\tau(f) = \operatorname{Re}\frac{\sum_k c_k\, kT\, e^{-j2\pi f k T}}{H(f)} - \tau_b
\]

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(F_m\) | Modelling rate | NTSC 945/11 MHz ≈ 85.91 MHz; PAL 106.41 MHz | [Rate conversion](rate-conversion.md) |
| \(N\) | Number of taps | NTSC 48; PAL 58 | Model choice (Numerical settings below) |
| \(T\) | Tap spacing, one 4fsc period, \(6/F_m\) | NTSC 69.84 ns; PAL 56.39 ns | Model choice (Numerical settings below); 4fsc from [Programme input](programme-input.md) |
| \(c_k\) | Tap weights | designed when the run starts | the fit above |
| \(x[m]\), \(y[m]\) | Video in and out, in IRE (NTSC) or mV (PAL) | 0 (blanking) outside the run | Model choice: blanking, as in [Rate conversion](rate-conversion.md) |
| \(f_i\) | Fit frequencies | 10 kHz steps from 0 to 6.8 MHz (NTSC, 681 points) or 8.4 MHz (PAL, 841 points) | Model choice: Numerical settings below |
| \(w_i\) | Fit weights | 1 up to the table's last frequency on NTSC (4.2 MHz for the §9.1.7 table), and up to the larger of that and 5.5 MHz, the video band, on PAL (so 5.5 MHz for any accepted PAL table); 0.1 above | Model choice: Numerical settings below |
| \(\varepsilon\) | Ridge, relative to the diagonal | \(10^{-6}\) | Model choice: Numerical settings below |
| \(D\), \(\tau_b\) | Constant delay removed, in \(F_m\) periods and in time | 150, 1 746.03 ns for the §9.1.7 table; 182, 1 710.42 ns for the §9.1.6 table | Derived: the rounding above |
| \(\min_i t_i\) | Most negative table delay | −200 ns for both tables | IEC 60857 §9.1.7, IEC 60856 §9.1.6 |

**Tolerance check.** The project's table is in tolerance when it has the six §9.1.7 frequencies and each delay is within its Figure 8 tolerance (±15 ns at 2, 3 and 3.58 MHz, ±30 ns at 4 MHz, ±50 ns at 4.2 MHz), as in the first table on this page (IEC 60857 §9.1.7, Figure 8). Frequencies are matched to within \(10^{-9}\) MHz (Model choice: rounding only). Any table must start at \([0.5, 0]\) and have at least two points, ascending within 0.5–4.2 MHz (Model choice: the span of the §9.1.7 table).

On PAL the table is in tolerance when it has the six §9.1.6 frequencies and each delay is within its Figure 11 tolerance (±15 ns at 2 and 3 MHz, ±20 ns at 4 and 4.43 MHz, ±50 ns at 4.8 MHz; IEC 60856 §9.1.6, Figure 11), and any table must ascend within 0.5–4.8 MHz, the span of the §9.1.6 table.

### Numerical settings

| Setting | Value | Why |
|---------|-------|-----|
| Filter length | NTSC: 48 taps at 4fsc spacing (3.28 µs). PAL: 58 taps (3.21 µs) | Model choice. On NTSC, the shortest length that puts the delay at every table frequency inside the middle third of its tolerance (Model choice: an acceptance margin, so that the disc is nominal rather than at the edge of the band). Realised, relative to 0.5 MHz: −15.6, −46.3, −81.7, −141.1 and −193.2 ns at 2, 3, 3.58, 4 and 4.2 MHz. On PAL, the same span as NTSC; it meets the middle thirds with −9.4, −34.7, −86.1, −136.4 and −198.4 ns at 2, 3, 4, 4.43 and 4.8 MHz (48 taps would meet them too, but with 4.43 MHz at −138.9 ns and a 0.0099 dB magnitude error to 5.5 MHz) |
| Tap spacing | One 4fsc period (6 \(F_m\) periods) | Model choice. The response then repeats every 4fsc, which is exact for video that [rate conversion](rate-conversion.md) confines below 2fsc (images ≥ 91.5 dB down on NTSC, ≥ 96.8 dB on PAL); 48 multiply-adds per sample instead of the 288 of the same span at full rate (PAL: 58 instead of 348) |
| Fit band | NTSC: 0–6.8 MHz. PAL: 0–8.4 MHz. Both 0.95 × 2fsc, on a 10 kHz grid | Model choice. Covers the 0–6 MHz band rate conversion keeps accurate. On NTSC the magnitude is within 0.0064 dB from 0 to 4.2 MHz (0.1 dB allowed, a Model choice: §9.1.7 sets no magnitude tolerance); above 6.8 MHz it falls (−4.4 dB at 7 MHz, −16 dB at 2fsc), where the video has no content. On PAL it is within 0.0050 dB from 0 to 5.5 MHz and 0.078 dB to 8.4 MHz, and −7.5 dB at 2fsc |
| Weight 1 up to | NTSC: the table's last frequency, 4.2 MHz for the §9.1.7 table. PAL: 5.5 MHz, the video band (a PAL table ends at or below 4.8 MHz) | Model choice. Flat magnitude across the video band, which on PAL extends past the last table point |
| Weight above | 0.1 | Model choice. Keeps the magnitude flat above the weight-1 band, where the standard is silent and the target holds −200 ns, without pulling the fit away from the table |
| Ridge | \(10^{-6}\) of the diagonal | Model choice. The band left free between the fit's end and 2fsc makes the normal equations nearly singular; the ridge bounds the response there |
| Solver | Cholesky factorisation, in a fixed order | Model choice. The equations are symmetric positive definite; the fixed order, and sines and cosines from basic arithmetic only, give the same taps on every host |
| Constant delay | Rounded to whole \(F_m\) periods | Model choice. Removing it is then an exact shift of the time origin |

## Settings

| Block | Keys |
|-------|------|
| [`group_delay_predistorter`](../reference/project-file.md#group_delay_predistorter) | `enabled`, `delay_ns` |

The defaults follow the run's standard: the §9.1.7 table on NTSC, the §9.1.6 table (`[[0.5, 0], [2.0, -10], [3.0, -35], [4.0, -85], [4.43, -135], [4.8, -200]]`) on PAL. `delay_ns` can be changed to test a decoder against a different pre-distortion; values outside the Figure 8 (NTSC) or Figure 11 (PAL) band are reported as out of tolerance. `enabled: false` is out of tolerance too, because §9.1.7 and §9.1.6 say the pre-distortion "shall" be applied.

## Checking it

The `group_delay_predistorter` [diagnostic tap](../reference/diagnostic-taps.md) writes the video after this step.

## Technical detail

[S3 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s03-group-delay-predistorter.md){target="_blank"}: the filter design and its measured delays, with a PAL (IEC 60856) section.
