# Recording Limiter

Step 13 of 20 · Laser beam recorder · previous: [Signal combination](signal-combination.md) · next: [Disc cutting](disc-cutting.md)

## In real mastering

A LaserDisc's pits are either there or not: the cut has two levels only. So the recorder does not record the carrier's waveform. It switches its laser on and off with a **limited** (two-level) copy of the carrier, and the information is carried entirely by the times at which the laser switches.

## What ld-creator does

Each laser switching time is where the carrier crosses the [slice level](signal-combination.md): zero for video alone on both standards. On NTSC a disc with sound has the sum of the audio subcarriers and the filtered EFM. On PAL it has the sum of the audio subcarriers with analogue audio, or the filtered EFM alone with EFM, since a PAL disc with EFM records no subcarriers (IEC 60856 Amendment 2 §13.4). The laser is on, cutting a pit, while the carrier is above it:

![The carrier, the laser switching at each zero crossing, and the pits cut](images/recording-limiter.svg)

With video only, the crossings are where the carrier phase \(\varphi = (k + \tfrac{1}{2})\pi\). With audio, they move by the slice level, which lengthens or shortens each pit symmetrically about its centre. ld-creator solves each crossing from the [FM modulator's](fm-modulation.md) phase and the slice level, to well within the budget that keeps the decoded video's error negligible: 4 ps per edge on NTSC, 2.6 ps on PAL.

From here until the [optical readout](optical-readout.md), the disc is carried as a list of these edges, not as samples. Nothing is lost to sampling on the way.

Which half of each cycle becomes the pit is not stated by any source. ld-creator cuts the pit where the carrier is above the slice level (**Model choice**: an FM decoder cannot tell the difference, so the choice cannot change the decoded video).

### The equations

A pit edge is where the carrier equals the slice level, and the pit is present while the carrier is above it. The two-level cut is from IEC 60857 §7.2.1 and IEC 60856 §7.2.1 (pulse-width modulation "on the main carrier" needs a two-level carrier), BBC Research Report RD 1986/01 §1.2 (video sets the pit spacing, sound the ratio of pit to land) and Compaan and Kramer, *Philips Technical Review* 33 (1973) p. 179 (the laser recording is two-level only). The limiter is ideal, with no rise time and no hysteresis (**No source yet**: the cutting spot's own shape is modelled in [Disc cutting](disc-cutting.md)); which half-cycle is the pit is the model choice above:

\[
\cos\varphi(t_k) = s, \qquad \text{pit while } \cos\varphi(t) > s
\]

With \(s = 0\) the edges are where the phase reaches an odd multiple of \(\pi/2\):

\[
\varphi(t_k) = \left(k + \tfrac{1}{2}\right)\pi
\]

At even \(k\) the carrier falls through zero and a pit ends; at odd \(k\) it rises through zero and a pit starts. The first edge is the smallest \(k\) with \((k + \tfrac{1}{2})\pi > \varphi_0\), so from \(\varphi_0 = 0\) the first edge, at \(\pi/2\), ends a pit.

With a slice level, edge \(k\) is where

\[
\varphi(t_k) = k\pi + \alpha_k\bigl(s(t_k)\bigr), \qquad \alpha_k(s) = \begin{cases} \arccos s & k \text{ even (a pit ends)} \\ \arccos(-s) & k \text{ odd (a pit starts)} \end{cases}
\]

which is \((k + \tfrac{1}{2})\pi\) again at \(s = 0\) (**Derived**: the two solutions of \(\cos\varphi = s\) on each carrier cycle). Each edge is crossed exactly once while the slice level changes more slowly than the carrier phase, \(\lvert s'\rvert / \sqrt{1 - s^2} < \varphi'\). With the audio subcarriers the left side is at most \(a_A\cdot 2\pi(f_I + f_{II} + 300\ \text{kHz})/\sqrt{1 - (2a_A)^2} = 3.5 \times 10^6\ \text{s}^{-1}\) (the subcarriers at their ±150 kHz peaks), and with EFM digital silence (\(\lvert s\rvert \le 0.78\), \(\lvert s'\rvert \approx 10^7\ \text{s}^{-1}\), from the [signal combination](signal-combination.md) levels) about \(1.6 \times 10^7\ \text{s}^{-1}\), against \(\varphi' = 2\pi \times 7.6\ \text{MHz} \ge 4.8 \times 10^7\ \text{s}^{-1}\) at the sync tip (IEC 60857 §9.2.1–9.2.3). On PAL the slowest carrier is the trough of the pre-emphasised pilot burst, \(\varphi' \ge 2\pi \times 5.39\ \text{MHz} = 3.39 \times 10^7\ \text{s}^{-1}\) (IEC 60856 §9.1.2, §9.2.2–9.2.4). With the analogue subcarriers the left side is at most \(1.3 \times 10^6\ \text{s}^{-1}\) by the same formula (the same \(a_A\) on the lower PAL subcarriers, [Signal combination](signal-combination.md)), far below \(\varphi'\). With EFM, which a PAL disc records alone, digital silence gives \(\lvert s\rvert \le 0.66\) and about NTSC's \(\lvert s'\rvert\) (nearly the same \(a_E\) on the same filtered EFM), so with NTSC's \(\lvert s'\rvert\) the left side is at most about \(1.3 \times 10^7\ \text{s}^{-1}\), 0.4 of \(\varphi'\).

### Past the carrier's peak

When the slice level comes close to the carrier's peak, a pit can vanish: about a carrier maximum the carrier never rises above \(s\), so that pit is not cut, and the lands on either side of it merge into one. Likewise a land vanishes about a minimum when \(s\) comes close to \(-1\). A real recorder cuts the same. Programme EFM at the IEC levels approaches this only at its rare peaks; some settings inside their IEC tolerances reach it. On PAL, where the EFM is recorded alone at a similar gain, NTSC's programme EFM peaks would give \(\lvert s\rvert\) of 0.83–0.92 (an estimate from the S6 developer note, not yet measured on a PAL programme). Modelling the vanished pit, rather than stopping the run, is a **Model choice**: it is what a two-level cut gives, and lets runs inside the IEC tolerances complete.

Taking the phase as the variable, with \(r = s'/\varphi'\), the difference \(F = \cos\varphi - s\) turns once near each carrier extremum \(m\pi\), where \(\sin\varphi = -r\), with the value (**Derived**: setting \(dF/d\varphi = -\sin\varphi - r = 0\))

\[
F_\text{turn} = (-1)^m \sqrt{1 - r^2} - s(t_\text{turn})
\]

The pit about a maximum (\(m\) even) exists only while \(F_\text{turn} > 0\), and the land about a minimum (\(m\) odd) only while \(F_\text{turn} < 0\). A vanished pit or land takes both its edges with it, so the edges still alternate between pit start and pit end.

Where the arccos form above cannot be shown to hold on an interval, ld-creator cuts that interval from the sign of \(F\) instead: it splits each smooth piece of the slice level at the turn of \(F\), if the piece holds one, and solves the single edge of each part where the cut changes between pit and land. Elsewhere it uses the arccos form unchanged, so a run that never comes near the peak gives exactly the RF of the arccos form alone. The run's summary reports how many pits and lands vanished.

An error \(\delta s\) in the slice level moves an edge by at most (**Derived**: solving \(F'\delta t + \tfrac{1}{2}F''\delta t^2 = \delta s\) for \(\delta t\))

\[
\delta t \le \frac{2\,\delta s}{\lvert F'\rvert + \sqrt{F'^2 + 2\lvert F''\rvert\,\delta s}}
\]

which is \(\delta s / (\varphi'\sqrt{1 - s^2})\) away from a vanishing feature. At the edges of a pit or land on the point of vanishing, \(F' \to 0\) and the bound becomes \(\sqrt{2\,\delta s / \lvert F''\rvert}\): 36 ps at the sync tip, with \(\lvert F''\rvert \approx \varphi'^2\), for the EFM's \(\delta s = 1.5 \times 10^{-6}\) (the interpolation error in *Numerical settings* below). Only pits and lands shorter than 0.33 ns (**Derived**: \(2\sqrt{2\lvert F_\text{turn}\rvert/\lvert F''\rvert}\) for an edge slope \(\lvert F'\rvert\) of \(\delta s\) / 4 ps), far below the size of the reading spot, have edges outside the 4 ps budget. On PAL, at the 5.39 MHz pilot-burst trough with the PAL EFM's \(\delta s = 6.4 \times 10^{-7}\), the bound at a vanishing feature is 33 ps, and only pits and lands shorter than 0.42 ns have edges outside the 2.6 ps budget (**Derived**, the same way).

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(\varphi(t)\) | Carrier phase, between samples the cubic Hermite curve through \(\varphi_m\) and \(2\pi f_m\) | — | [FM modulation](fm-modulation.md) |
| \(s(t)\) | Slice level, between samples the cubic Hermite curve through \(s_m\) and \(s'_m\), in two pieces at an EFM transition | 0 for video only | [Signal combination](signal-combination.md) |
| \(\varphi_0\) | Phase at the first sample | 0 rad by default | [FM modulation](fm-modulation.md) |
| \(t_k\) | Time of edge \(k\), in seconds from the start of the run | — | — |

Edge \(k\) belongs to the modelling-rate interval \(m\) in which its target phase is reached:

\[
\varphi_m < \left(k + \tfrac{1}{2}\right)\pi \le \varphi_{m+1}
\]

This and the solver below are a **Model choice**: the phase is known only at the samples and as the Hermite curve between them, so the edge is solved on that curve. Within that interval, ld-creator finds the fraction \(u\) at which the [Hermite curve](fm-modulation.md#the-equations) has risen by the remaining phase \(\Delta = (k + \tfrac{1}{2})\pi - \varphi_m\), and turns it into a time:

\[
r(u) = H_{01}(u)\,(\varphi_{m+1} - \varphi_m) + 2\pi h \bigl(H_{10}(u)\, f_m + H_{11}(u)\, f_{m+1}\bigr) - \Delta = 0, \qquad
t_k = \frac{m + u}{F_m}
\]

It solves \(r(u) = 0\) by Newton's method, starting from the straight-line estimate \(u_0 = \Delta/(\varphi_{m+1} - \varphi_m)\):

\[
u_{i+1} = u_i - \frac{r(u_i)}{r'(u_i)}, \qquad
r'(u) = (6u - 6u^2)(\varphi_{m+1} - \varphi_m) + 2\pi h \bigl((3u^2 - 4u + 1)\, f_m + (3u^2 - 2u)\, f_{m+1}\bigr)
\]

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(F_m\), \(h\) | Modelling rate and its interval \(1/F_m\) | NTSC: 945/11 MHz ≈ 85.91 MHz; 11.64 ns. PAL: 106 406 850 Hz; 9.398 ns | [Rate conversion](rate-conversion.md) |
| \(\varphi_m\), \(f_m\) | Carrier phase and frequency at sample \(m\) | — | [FM modulation](fm-modulation.md) |
| \(H_{01}\), \(H_{10}\), \(H_{11}\) | Hermite basis functions | \(3u^2 - 2u^3\), \(u^3 - 2u^2 + u\), \(u^3 - u^2\) | [FM modulation](fm-modulation.md#the-equations) |

Each crossing is unique in its interval only if the curve rises steadily there. A cubic Hermite segment does when both end slopes lie between 0 and 3 times its average slope (Fritsch and Carlson, *SIAM J. Numer. Anal.* 17 (1980) 238–246), so every interval must satisfy

\[
\varphi_{m+1} > \varphi_m, \qquad 0 < \rho_0,\ \rho_1 \le 3, \qquad
\rho_0 = \frac{2\pi f_m h}{\varphi_{m+1} - \varphi_m}, \quad \rho_1 = \frac{2\pi f_{m+1} h}{\varphi_{m+1} - \varphi_m}
\]

At \(F_m\) the carrier frequency changes by well under 1 % per interval, so both ratios are close to 1; a run that breaks the condition stops with an error.

The accuracy the edges need comes from the decoded video. An error \(\delta t\) in one edge changes the length of one half-cycle, and so the frequency measured from it by

\[
\delta f = 2 f^2\, \delta t
\]

(**Derived**: a half-cycle of length \(1/2f\) measures frequency \(f\)). Holding \(\delta f\) below 0.1 IRE (\(0.1k = 1214\) Hz, with \(k\) = 12 142.857 Hz/IRE from [FM modulation](fm-modulation.md#the-equations)), a tenth of the ±1 IRE level threshold of the [round-trip metrics](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/ntsc-round-trip-metrics.md){target="_blank"} (**Model choice**: a tenth leaves the edge error negligible in the measured result), allows \(\delta t = 0.1k / 2f^2\):

| Carrier | Allowed \(\delta t\) |
|---------|-----------|
| 8.1 MHz (blanking) | 9.3 ps |
| 9.31 MHz (white) | 7.0 ps |
| 12.15 MHz (largest pre-emphasis overshoot, [FM modulation](fm-modulation.md#the-equations)) | 4.1 ps |

So the edge-time budget for rate conversion, FM modulation and this step together is 4 ps per edge (**Derived** from the table, rounded down from 4.1 ps). A decoder averages over several half-cycles, so the bound is conservative.

**On PAL** the same derivation uses PAL's level threshold. The PAL equivalent of ±1 IRE is ±7 mV, 1 % of the 700 mV from blanking to white, set in the [PAL round-trip metrics](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/pal-round-trip-metrics.md){target="_blank"} (**Model choice**). A tenth of it, 0.7 mV, is 0.7 mV × 800 kHz / 700 mV = 800 Hz of carrier (IEC 60856 §9.2.3: 800 kHz from blanking to white), so \(\delta t = 800\ \text{Hz} / 2f^2\) over the PAL carriers, which run from 5.39 MHz to 12.36 MHz once pre-emphasised:

| PAL carrier | Allowed \(\delta t\) |
|-------------|-----------|
| 5.39 MHz (trough of the pre-emphasised pilot burst) | 13.8 ps |
| 7.1 MHz (blanking, IEC 60856 §9.2.2) | 7.9 ps |
| 7.9 MHz (white) | 6.4 ps |
| 11.73 MHz (step to white from a settled burst) | 2.9 ps |
| 12.36 MHz (step to white from the pilot burst's trough, the largest pre-emphasis overshoot) | 2.62 ps |

So the PAL edge-time budget is 2.6 ps per edge (**Derived**), smaller than NTSC's because PAL's deviation per unit of the level threshold is smaller (800 Hz against 1214 Hz) and its highest carrier is higher (12.36 MHz against 12.15 MHz). The budget scales in proportion to the level threshold.

### Numerical settings

| Setting | Value | Why |
|---------|-------|-----|
| Root finder | Newton's method inside the bracket \(0 \le u \le 1\); a step that would leave the bracket is replaced by bisection | Model choice: the curve is nearly a straight line, so Newton converges in 3–4 steps; the bracket narrows with every iterate, so the solver cannot leave the interval |
| Stopping rule | A step below \(2\varepsilon = 4.4 \times 10^{-16}\) in \(u\), or 64 iterations | Model choice: \(2\varepsilon\) is the resolution of a double near 1: \(5 \times 10^{-24}\) s of edge time. 64 iterations only bounds the bisection fallback, which halves the bracket each step |
| Monotone slope ratio | 3 | Fritsch and Carlson, *SIAM J. Numer. Anal.* 17 (1980) 238–246: the largest end slope, relative to the average, for which a cubic Hermite segment is monotone |
| Target phase | \((k + \tfrac{1}{2})\pi\), computed the same way in every interval | Model choice: a crossing that falls exactly on a sample is assigned to exactly one interval, so no edge is lost or doubled |
| Slice level | An interval where \(s\) and \(s'\) are 0 at both ends is solved exactly as for video alone | Model choice: a video-only disc's edges are bit for bit those of the video-only solver |
| EFM transitions | The slope of the filtered EFM jumps at each channel transition, so an interval that holds one is split there: the slice level is a Hermite curve on each side, through its value at the transition and its slope on that side | Model choice: without the split the curve would err by about \(1.5 \times 10^{-4}\) in \(s\), 5 ps of edge time; with it, edges on a test of straight pieces are exact to \(10^{-16}\) s |
| Slice-level interpolation | Cubic Hermite on \(s\) and \(s'\) at \(F_m\); error \(\delta s \le (\omega h)^4 \lvert a\rvert / 384\). NTSC: \(5 \times 10^{-7}\) for the subcarriers (up to 2.9 MHz), \(1.5 \times 10^{-6}\) for the EFM (up to 2.3 MHz before its stop band). PAL, at its faster \(F_m\): \(4.8 \times 10^{-9}\) for the subcarriers (up to 1.07 MHz), \(6.4 \times 10^{-7}\) for the EFM (at NTSC's EFM amplitude) | Model choice: the same interpolation as the phase; Derived error bound, within the 4 ps budget on NTSC and the 2.6 ps budget on PAL |
| Slope check | On every interval with a slice level, the least \(\varphi'\) and the largest \(\lvert s'\rvert / \sqrt{1 - s^2}\) are bounded from the two Hermite curves; if the second is not below the first, the interval is cut from the sign of \(F\) | Derived: the arccos form then finds each edge exactly once |
| Cut past the peak | On each smooth piece of \(s\), exact bounds of \(\varphi'\), \(\varphi''\), \(s'\), \(s''\) and \(\sin\), \(\cos\) of the phase show either that \(F' \ne 0\) or that \(F'' \ne 0\); the run stops if neither can be shown | Derived: each part between turns of \(F\) then holds at most one edge. The conditions fail only for a slice level changing about as fast as the carrier, far beyond the EFM |
| Phase | A phase that does not increase across an interval stops the run | Model choice: the monotone check above |

Over a run of up to one hour, at the 12.15 MHz worst-case carrier, the edge-time error is bounded by:

| Source | Bound |
|--------|-------|
| Hermite interpolation of the phase ([S2 note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s02-video-rate-converter.md){target="_blank"}) | 1.45 ps |
| Rounding of the phase and the target, each half the spacing of doubles near \(1.8 \times 10^{11}\) rad: \(3.05 \times 10^{-5}\) rad in all | 0.40 ps |
| Rounding of the edge time, half the spacing of doubles near 3600 s | 0.23 ps |
| Solver | below \(10^{-23}\) s |
| **Total** | **2.1 ps**, inside the 4 ps budget |

On PAL the run can be longer, up to the longest PAL side (CLV from 55 to 145 mm at 1.4 µm pitch and 8.4 m/s: 4809 s), and the worst-case carrier is 12.36 MHz:

| Source | Bound on PAL |
|--------|-------|
| Hermite interpolation of the phase | 1.49 ps |
| Rounding of the phase and the target, near \(2.2 \times 10^{11}\) rad: \(3.05 \times 10^{-5}\) rad in all | 0.39 ps |
| Rounding of the edge time, half the spacing of doubles near 4809 s (0.23 ps for runs up to 4096 s, where that spacing halves) | 0.45 ps |
| Solver | below \(10^{-23}\) s |
| **Total** | **2.34 ps** (2.11 ps up to 4096 s), inside the 2.6 ps budget |

At the slowest PAL carrier, 5.39 MHz, the same phase errors are larger in time (3.4 ps from the interpolation, 0.90 ps from the phase rounding) but that carrier allows 13.8 ps, so the PAL budget is checked carrier by carrier rather than with one flat figure.

All four bounds are **Derived** (the [S7 note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s07-recording-limiter.md){target="_blank"} gives each calculation). The slice level adds the error of its own interpolation, at most 0.03 ps for the subcarriers (\(\delta s \le (\omega h)^4 \lvert a\rvert / 384 = 5 \times 10^{-7}\), the Hermite error bound); on PAL, with the lower subcarriers and the faster \(F_m\), \(\delta s \le 4.8 \times 10^{-9}\), at most 0.0002 ps at the 5.39 MHz pilot trough. A PAL run with EFM adds at most 0.18 ps at 12.36 MHz (\(\delta s = 6.4 \times 10^{-7}\) with \(\lvert s\rvert < 0.999\)), a total of 2.52 ps, still inside 2.6 ps; at 5.39 MHz it adds at most 0.42 ps against the 13.8 ps that carrier allows. Measured in the unit tests, on an 8.1 MHz carrier with both subcarriers at the −26 dB amplitude, the worst edge differs from the exact root of \(\cos\varphi = s\) by 0.013 ps. On PAL the unit tests cut constant carriers of 5.39, 6.757, 7.1, 7.9 and 12.36 MHz, and the FM modulator's output at −300, 0 and 700 mV, at half periods within 2.6 ps.

## Settings

None.

## Checking it

The `recording_limiter` [diagnostic tap](../reference/diagnostic-taps.md) writes every switching time and its direction.

## Technical detail

[S7 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s07-recording-limiter.md){target="_blank"}: the root finding and its error budget, with a PAL (IEC 60856) section.
