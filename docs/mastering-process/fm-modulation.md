# FM Modulation

Step 5 of 20 · Mastering signal processing · previous: [Pre-emphasis](pre-emphasis.md) · next: [Audio input](audio-input.md)

## In real mastering

The processed video frequency-modulates the main carrier. The modulator's output is a carrier whose frequency follows the video level at every instant.

## What ld-creator does

The carrier frequency is a straight-line function of the video level, fixed by IEC 60857 §9.2.1–9.2.3: positive modulation, 8.1 MHz at blanking, and a 1.7 MHz swing from sync tip (−40 IRE) to white (+100 IRE). The modulator is perfectly linear. §9.2 gives no linearity tolerance, so no document gives a non-linearity to model (No source yet).

![The carrier frequency against video level, and a carrier following a video signal](images/fm-modulation.svg)

The carriers below follow from the equation in *The equations*, at the SMPTE 170M-2004 levels:

| Level | IRE | Carrier |
|-------|-----|---------|
| Sync tip | −40 | 7.614 MHz |
| Blanking | 0 | 8.100 MHz |
| Black (setup) | 7.5 | 8.191 MHz |
| White | 100 | 9.314 MHz |

ld-creator works with the carrier's **phase**, the running integral of its frequency, rather than the carrier waveform itself. The phase tells the next steps exactly where each zero crossing falls, and the zero crossings are what the cutter records.

### The equations

The carrier frequency is a straight line through two points the standard fixes: \(f_b\) at blanking, and a rise of \(\Delta f\) over the 140 IRE from sync tip to white (IEC 60857 §9.2.1–9.2.3):

\[
f(t) = f_b + k\,v(t), \qquad k = \frac{\Delta f}{140\ \text{IRE}}
\]

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(f_b\) | Carrier at blanking (0 IRE) | 8.1 MHz (8.05–8.15 in tolerance; 6–10 accepted) | IEC 60857 §9.2.2 |
| \(\Delta f\) | Swing from sync tip to white | 1.7 MHz (1.665–1.735 in tolerance; 0.5–3 accepted) | IEC 60857 §9.2.3 |
| 140 IRE | The span \(\Delta f\) is defined over, −40 to +100 IRE | exact | IEC 60857 §9.2.3 |
| \(k\) | Frequency per IRE | 1.7 MHz / 140 = 12 142.857 Hz/IRE | Derived: the equation above |
| \(v(t)\) | Video level, in IRE | 0 IRE before and after the run, so \(f = f_b\) there | [Pre-emphasis](pre-emphasis.md); the value outside the run is a Model choice (blanking, as in [Rate conversion](rate-conversion.md)) |

Positive modulation (white highest) is the sign of \(k\): \(\Delta f\) is positive. The table of levels above is this line at −40, 0, 7.5 and 100 IRE. The pre-emphasis overshoot takes \(v\) briefly beyond that range (Derived from IEC 60857 §9.2.4 and the line above): an instantaneous step from sync tip to white first rises by \(140 \times t_1/t_2 = 373\) IRE, to 333 IRE, where the carrier is \(f_b + 333k = 12.15\) MHz; the reverse step falls to −273 IRE, 4.78 MHz. Real video, band-limited by its 4fsc sampling, overshoots less ([S4 note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s04-video-pre-emphasis.md){target="_blank"}).

The phase is the running integral of the frequency (the definition of FM), starting from \(\varphi_0\):

\[
\varphi(t) = \varphi_0 + 2\pi \int_0^t f(u)\,du
\]

ld-creator computes it at each sample \(t_m = m/F_m\) of the modelling rate. The step over one interval (Derived; the choice of a six-sample rule is a Model choice, see Numerical settings) is the exact integral of the degree-5 polynomial through the six video samples around it, two before and three after its start:

\[
\varphi_{m+1} = \varphi_m + 2\pi\left(\frac{f_b}{F_m} + \frac{k}{F_m}\sum_{j=0}^{5} c_j\, v[m-2+j]\right), \qquad
c = \frac{(11,\ -93,\ 802,\ 802,\ -93,\ 11)}{1440}
\]

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(F_m\) | Modelling rate | 945/11 MHz ≈ 85.91 MHz; one interval is 11.64 ns | [Rate conversion](rate-conversion.md) |
| \(\varphi_0\) | Phase at the first sample | 0 rad (−π to π accepted) | Model choice: any value gives a valid disc; 0 documents the value, and the key lets a test show that the decoded output does not depend on it |
| \(c_j\) | Integration weights | as above; they sum to 1 | Derived: integrating the Lagrange polynomial through samples \(m-2\) … \(m+3\) over \([t_m, t_{m+1}]\) |
| \(v[m]\) | The video at sample \(m\), in IRE | 0 outside the run | [Pre-emphasis](pre-emphasis.md) |

Because the weights sum to 1, a constant level advances the phase by exactly \(f/F_m\) turns per interval: at blanking 0.094 286 turns (0.592 rad). For \(M\) video samples there are \(M + 1\) phase samples, the last at the end of the run. With each phase sample \(\varphi_m\) the stage passes on the frequency \(f_m = f_b + k\,v[m]\), the phase's slope there, and the slice level \(s_m = 0\), which [signal combination](signal-combination.md) moves for the audio and EFM.

Between samples, the phase is the cubic that matches \(\varphi\) and its slope \(2\pi f\) at both ends of the interval (cubic Hermite interpolation; Model choice, with its error bound in [Rate conversion](rate-conversion.md)). At a fraction \(u \in [0, 1]\) of interval \(m\), with \(h = 1/F_m\):

\[
\varphi(t_m + u h) = \varphi_m + H_{01}(u)\,(\varphi_{m+1} - \varphi_m) + 2\pi h \bigl(H_{10}(u)\, f_m + H_{11}(u)\, f_{m+1}\bigr)
\]

\[
H_{01}(u) = 3u^2 - 2u^3, \qquad H_{10}(u) = u^3 - 2u^2 + u, \qquad H_{11}(u) = u^3 - u^2
\]

The [recording limiter](recording-limiter.md) finds the pit edges on this curve, and the [carrier diagnostic](../user-manual/carrier-diagnostic.md) renders \(\cos\varphi\) from it.

### Numerical settings

The accuracy the phase needs is set by the [recording limiter's](recording-limiter.md) 4 ps edge-time budget (Derived there): \(2\pi f \times 4\ \text{ps}\), which is \(3 \times 10^{-4}\) rad at 12.2 MHz, over a whole run. Every setting below is a Model choice made to meet it.

| Setting | Value | Why |
|---------|-------|-----|
| Integration rule | Six samples, weights \(c_j\) above; exact for polynomials up to degree 5 | Model choice. The rule is symmetric about the interval's centre, so it adds no phase. Its gain error, computed from the weights, is \(8 \times 10^{-12}\) at 0.5 MHz, \(1.0 \times 10^{-6}\) at the colour subcarrier, \(2.6 \times 10^{-6}\) at 4.2 MHz and \(2.2 \times 10^{-5}\) at 6 MHz: at most 0.0002 dB in the recorded video |
| Phase accumulator | Whole cycles as a 64-bit integer, plus a fraction of a turn in [0, 1) | Model choice. The rounding error of the sum stays at about \(10^{-16}\) turns and does not grow with the run |
| Output rounding | \(\varphi_m = \varphi_0 + 2\pi(\text{cycles} + \text{fraction})\), rounded once | Model choice. Half the spacing of floating-point numbers near \(\varphi\): after one hour (\(\varphi \approx 1.8 \times 10^{11}\) rad) that is \(1.5 \times 10^{-5}\) rad, 0.3 ps at 8.1 MHz |
| Interpolation between samples | Cubic Hermite on \(\varphi\) and \(2\pi f\) | Model choice. At most \(1.1 \times 10^{-4}\) rad, 1.45 ps of edge time at 12.15 MHz; this bound is what sets \(F_m\) ([S2 note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s02-video-rate-converter.md){target="_blank"}) |
| Video outside the run | 0 IRE | Model choice. The rule reaches two samples before and three after each interval; at the ends of the run those samples are blanking |

## Settings

| Block | Keys |
|-------|------|
| [`fm_phase_modulator`](../reference/project-file.md#fm_phase_modulator) | `blanking_hz` (8.05–8.15 MHz in tolerance), `deviation_hz` (1.665–1.735 MHz), `initial_phase_rad` |

The tolerances are IEC 60857 §9.2.2 and §9.2.3. The wider ranges the model accepts (6–10 MHz and 0.5–3 MHz) are a Model choice; values between the tolerance and the range need `allow_out_of_tolerance`.

## Checking it

- The `fm_phase_modulator` [diagnostic tap](../reference/diagnostic-taps.md) writes the carrier phase.
- A [carrier diagnostic](../user-manual/carrier-diagnostic.md) run writes this carrier directly as RF, without any disc, to tell a video-processing fault from a disc fault.

## Technical detail

[S5 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s05-fm-phase-modulator.md){target="_blank"}: the frequency law and the phase integration.
