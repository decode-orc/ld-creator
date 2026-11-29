# Signal Combination

Step 6 of 14 · Mastering signal processing · previous: [FM modulation](fm-modulation.md) · next: [Recording limiter](recording-limiter.md)

## In real mastering

On a disc with sound, the two analogue audio subcarriers, and on later discs the EFM digital audio, are added to the video carrier by **symmetrical double-edge pulse-width modulation** (IEC 60857 §7.2.1; Amendment 2 §13.1.5). They do not add to the carrier like a mixer. Instead they shift its zero crossings, moving each rising and falling crossing of a cycle by equal amounts in opposite directions. That changes the ratio of pit length to land length (the duty cycle) and leaves the pit spacing, which carries the video, untouched.

The programme maker may first compress the sound with the **CX** noise-reduction system (§8.4, Appendix B), developed by CBS. A CX encoder raises quiet passages and lowers loud ones, halving the programme's range in decibels above a threshold, so that quiet sound sits further above the disc's noise. A decoding player expands it again; a player without a decoder plays the compressed sound, which Appendix B calls "completely satisfactory". The disc's programme status code says whether CX is on. Each sound channel is then pre-emphasised, and frequency-modulates its own line-locked oscillator: channel I at 2.30 MHz and channel II at 2.81 MHz (§8, §8.3). The EFM channel bits, at 4.3218 Mbit/s, are low-pass filtered below the subcarriers, with a group-delay pre-distortion for the player's own low-pass, and given a high-pass and a falling shelf (Amendment 2 §13.1, Figures 23 and 24). The recorder adds the video carrier, the two subcarriers and the filtered EFM before its limiter (Amendment 2 Figure 22). On a disc with EFM the subcarriers are recorded 4 dB lower (§13.4).

## What ld-creator does

The [recording limiter](recording-limiter.md) places each pit edge where the carrier crosses a **slice level** \(s\), which travels with the carrier phase from the [FM modulator](fm-modulation.md). This step sets it:

- **Video only** (no `input.audio_pair`): \(s\) is exactly zero, and the step passes the carrier through unchanged, so the pits occupy half of the track. The RF is byte-identical to a project without any audio keys.
- **With analogue audio** (`input.audio_pair` set): the channel pair's WAV is read beside the `.cvbs`, CX-compressed if `audio_compressor.enabled` is set, pre-emphasised, and turned into the phases of the two subcarriers. The slice level is their sum, scaled so that each subcarrier lies −26 dB below the carrier in the spectrum of the cut pits (§7.2.2), or −30 dB on a disc with EFM (Amendment 2 §13.4).
- **With EFM** (`input.efm_path` set): the t-values are placed on the channel-bit clock, filtered, and added to the slice level, scaled so that the EFM lies −27 dB below the carrier in Figure 25's measurement during digital silence (Amendment 2 §13.1.5). EFM digital audio and EFM data are the same here: ld-creator records the t-values it is given.

```mermaid
flowchart LR
    W[WAV channel pair] --> A1[Audio input<br/>48 kHz samples]
    A1 --> A2[CX compression<br/>optional]
    A2 --> A3[Audio pre-emphasis<br/>1 + jωt₁]
    A3 --> A4[Subcarrier FM<br/>θ_I, θ_II]
    T[EFM t-values] --> E1[EFM input<br/>runs on the bit clock]
    E1 --> E2[EFM filters<br/>low-pass, high-pass, shelf]
    V[Carrier phase φ] --> S6["Signal combination<br/>s = −a_A(cos θ_I + cos θ_II) − a_E·e"]
    A4 --> S6
    E2 --> S6
    S6 --> S7["Recording limiter<br/>cos φ = s"]
```

The audio and EFM stages run inside this step, in step with the video: each block of the carrier pulls the subcarrier phases and the filtered EFM for its own samples, which pulls the WAV samples and t-values those need.

### Audio input

WAV sample \(m\) of the channel pair is at the time

\[
t_m = \frac{57/90}{4f_{sc}} + \frac{m - 8008\,F/5}{48\,000\ \text{Hz}}
\]

on a run that starts at frame \(F\). That is the CVBS rule that the first audio sample is synchronous with the first stored video sample, and the 8008 samples per 5 frames of 48 kHz audio at 29.97 Hz. A code \(c\) becomes \(x = c/2^{23}\), so full scale is ±1. The run reads 21 samples more on each side, taken from the file, so that the interpolation below sees the programme on both sides of the run rather than a step to silence; only samples beyond the end of the file are 0.

### CX compression

Off unless `audio_compressor.enabled` is set.

**What a CX encoder is.** CX is a *feedback* compressor. A voltage-controlled amplifier divides each channel by a control voltage \(V_c\), and the circuit that makes \(V_c\), the control path, listens to the encoder's own *output* (IEC 60857 Appendix B, Figure B2). Because the output is what is on the disc, a player's expander can rebuild exactly the same \(V_c\) from the disc and multiply by it. In stereo one control path drives both channels; in bilingual mode (Figure B3) each channel has its own.

```mermaid
flowchart LR
    X[x] --> VCA["y = x / V_c"]
    VCA --> Y[y, recorded]
    VCA --> HP[High-pass 500 Hz]
    HP --> R["Rectifier<br/>floor at the knee"]
    R --> F["Fast attack 1 ms<br/>release 10 ms"]
    F --> C["Common capacitor<br/>slow attack 30 ms, release 200 ms<br/>integrator 2 s"]
    F --> AC["Attack compensator<br/>30 ms"]
    C --> SUM["V_c = C + A"]
    AC --> SUM
    SUM --> VCA
```

**The control path, block by block.**

- **High-pass, 500 Hz.** Only the output above about 500 Hz drives the control path fully, so low notes are compressed less. US 4 376 916 gives the reason: low frequencies would leave ripple in the detector, so removing them lets the detector use fast time constants without distorting the sound.
- **Rectifier and knee.** The high-passed output is rectified. Below a fixed level, the *knee*, the rectifier holds that level instead. So quiet sound gets a fixed gain of +21.94 dB rather than ever more, which is the linear part of Figure B1.
- **Fast block.** A detector that follows the rectified signal up in about 1 ms and down in about 10 ms.
- **Common capacitor.** It holds the slow part of the control voltage. Three paths charge it from the fast block: an integrator (2 s) that always conducts and sets the steady level; a slow-attack path (30 ms) for rises; and a slow-release path (200 ms) for falls. The slow paths conduct only when the fast block and the capacitor differ by more than a threshold, so small changes settle on the 2 s integrator and large ones on 30 or 200 ms.
- **Attack compensator.** On a sudden rise the capacitor is still slow, so this path adds the fast block's rapid rise directly, and lets it decay away with 30 ms as the capacitor catches up.
- **Adder.** \(V_c\) is the capacitor's voltage plus the compensator's.

In steady state \(V_c\) follows the output's level, so the output's level squared follows the input's: 2:1 in decibels above the knee, with no logarithm anywhere.

**Where the sources leave off.** Appendix B gives the blocks' time constants, thresholds and the curve, but not how some of them are built. ld-creator takes those points from the CX patent, US 4 376 916 (J. B. Glaberson, CBS, 1983, "Signal compression and expansion system"). That is the circuit Appendix B condenses; US 4 485 483, which IEC 60857 lists, refers to it. Its time constants agree with Appendix B. From it:

| Point Appendix B leaves open | What ld-creator does | From US 4 376 916 |
|------------------------------|----------------------|-------------------|
| How two stereo channels feed one control path | The larger of the two rectified channels drives it | The rectifier diodes share one line, which takes the largest signal |
| What "the d.c. level corresponding to the knee" is | A floor: the rectifier output never falls below \(V_K\) | A diode from a DC threshold terminal holds the line at that voltage |
| Whether a slow path passes the whole difference once past its threshold, or only the part beyond it | Only the part beyond it | Each slow path is a diode and resistor; it conducts once the difference exceeds the diode's drop |
| Where the fast block decays to | Towards its input, not towards zero | Its discharge resistor returns to the filter's input |
| What the amplifier does | It divides by \(V_c\) (a plain multiplier in a feedback loop) | The multiplier's output is input × control ÷ the control voltage for unity gain |

!!! note "One point is a reading, not settled"
    Appendix B says the attack compensator "is active for the input level of this block with more than 0.52 V_CR". ld-creator applies that threshold after the compensator's 30 ms high-pass, where the patent's threshold diode sits. Read literally, the threshold could instead be on the block's input level. Both readings agree on steady signals, where the compensator is off; they differ only during attacks. It is listed as an open item in the A2 developer note.

The patent's own compressor threshold, −40 dB, is for records and is not used: LaserDisc's is Figure B1's.

**The equations.** In order: the output is the input divided by the control voltage; the control path high-passes the output, rectifies it with the knee as a floor, smooths it in the fast block, and charges the common capacitor and the compensator from that.

\[
y = \frac{x}{V_c}, \qquad r = \max\bigl(k\,\lvert h\rvert,\ V_K\bigr), \qquad h = y - P, \quad P' = \frac{y - P}{\tau_h}
\]

\[
F' = \frac{r - F}{\tau_{fa}}\ (r > F), \quad \frac{r - F}{\tau_{fr}}\ (\text{otherwise}), \qquad
C' = \frac{F - C}{\tau_i} + \frac{(F - C - \theta_s)^+}{\tau_{sa}} - \frac{(C - F - \theta_s)^+}{\tau_{sr}}
\]

\[
L' = \frac{F - L}{\tau_{ac}}, \qquad A = (F - L - \theta_a)^+, \qquad V_c = C + A
\]

Voltages are in units of the steady control voltage of a 1 kHz tone at 100 % modulation, Figure B1's 0 dB; \((u)^+ = \max(u, 0)\). \(P\) is the high-pass's internal state, \(F\) the fast block's output, \(C\) the common capacitor's voltage and \(L\) the compensator's.

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(\tau_h\) | High-pass, first order (6 dB/octave) | \(1/(2\pi\cdot 500\ \text{Hz})\), ± 5 % | Appendix B, B2 1) |
| \(V_K\) | Knee: the rectifier's floor, where the curve turns from 2:1 to linear | 0.08 (8 kHz of 100 kHz) | Figure B1; a floor per US 4 376 916 |
| \(k\) | Rectifier scale, making a 1 kHz tone at 0 dB pass at unity gain | \(1/0.786201\) | calibrated on the model: \(1/\text{mean}(F)\) for that tone |
| \(\tau_{fa}\), \(\tau_{fr}\) | Fast attack and release | 1 ms, 10 ms ± 5 % | B2 3) |
| \(\tau_{sa}\), \(\tau_{sr}\), \(\tau_i\) | Slow attack, slow release, integrator, on the common capacitor | 30 ms, 200 ms, 2 s ± 5 % | B2 4) |
| \(\theta_s\) | Threshold of the slow paths, which act on the difference beyond it | \(0.26\,V_{CR} = 0.104\) | B2 5); "beyond it" per US 4 376 916 |
| \(\tau_{ac}\), \(\theta_a\) | Attack compensator: a 30 ms high-pass of \(F\), active beyond its threshold | 30 ms, \(0.52\,V_{CR} = 0.208\) | B2 6); the threshold's place per US 4 376 916 (see the note above) |
| \(V_{CR}\) | Steady control voltage at ±40 kHz | 0.4 | B2 5) |

\(k\) is the one number not taken from a source. Appendix B defines its voltages relative to the control voltage, not in volts, so the rectifier's scale is fixed by requiring Figure B1's 0 dB point: ld-creator runs a 1 kHz tone at full scale through the high-pass and fast block until they settle, and takes \(k\) so the control voltage is then exactly 1. Every other point of the curve follows from the model.

**What it gives.** At 1 kHz after 12 s: 0 dB in gives −0.002 dB out, −20 dB gives −10.02 dB, −40 dB gives −20.23 dB, and below the knee the gain is +21.94 dB exactly (Figure B1: 2:1 above the threshold at 8 kHz output, linear below). Near the knee the model is up to 0.43 dB softer than the figure's sharp corner, because a tone just above the knee spends part of each cycle below the rectifier's floor. Low frequencies are compressed less: −20 dB at 100 Hz comes out at −3.5 dB.

**Start and transients.** The compressor starts at rest, at the knee (a gain of 12.5, +21.94 dB), at the first sample of the WAV, and runs over the whole programme before the run, so a run that starts mid-programme records what a longer run would. A loud start after silence overshoots, because the gain falls only as fast as the control path reacts: from rest, a 1 kHz tone stepping to 0 dB peaks at 4.4 times full scale at its onset. The §8.1 scan judges the compressed programme, so such a programme is refused unless allowed; CX programmes are mastered with that in mind. The 2 s integrator makes small level changes settle slowly: a 1 kHz tone at −30 dB is at −13.6 dB after one second and −15 dB once settled.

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

### EFM input

The `.efm` file holds one t-value per byte, the run length 3–11 between two transitions of the NRZI channel signal (IEC 60908). Its `.efm.meta` index assigns the t-values to video frames. Channel bit 0, the first bit of the first frame sync, is at video frame 0's first stored sample, and the bit clock is locked to the line rate (Amendment 2 §13.2):

\[
f_{bit} = 98\,F_s = \tfrac{343\,343}{1250}\,f_H = 4\,321\,800\ \text{bit/s}, \qquad t_b = \frac{57/90}{4f_{sc}} + \frac{b}{f_{bit}} - F\cdot\frac{1001}{30\,000}\ \text{s}
\]

Each run is placed from its stretch's start, by videosynth's timing contract (the frame spans, the rows, the gaps of an `efm_data` stream; see [input files](../reference/input-files.md)). The NRZ level \(u\) is ±1 on a run, alternating, with the first run of each stretch at +1, and 0 in a gap or outside the stream. Since EFM is read by its transitions, the polarity does not change what is decoded.

### The EFM signal

The NRZ passes through the recorder's EFM filters (Amendment 2 §13.1.1–13.1.4), giving \(e(t)\):

\[
H_E(s) = H_{LP}(s)\cdot\frac{s\,t_1}{1 + s\,t_1}\cdot\frac{1 + s\,t_3}{1 + s\,t_2}
\]

- \(H_{LP}\) is the recommended network of Figure 23, read as a ladder between 1 Ω terminations: a 7th-order elliptic low-pass, a bridged-T amplitude equaliser, and six all-pass sections that give the group-delay pre-distortion. Its part values are normalised; the frequency of their \(\omega = 1\) is the one that puts the whole filter's −3 dB point (relative to 0.5 MHz) at \(F_c = 1.75\) MHz, 1.7302 MHz.
- Figure 24 adds a high-pass at \(t_1\) and a falling shelf of \(t_2/t_3 = 15.7\) (−23.9 dB) between 31.8 kHz and 500 kHz.

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(t_1\) | High-pass time constant | 75 µs ± 5 µs | Amendment 2 Figure 24 |
| \(t_2\), \(t_3\) | Shelf pole and zero | 5 µs ± 0.1 µs, 318 ns ± 6 ns | Figure 24 |
| \(F_c\) | Low-pass −3 dB point | 1.75 MHz | §13.1.2, Figure 23 |

Against the §13.1.2 table the network meets every group-delay point, −3 dB at 1.75 MHz and −28.0 dB at 2 MHz (−26 ± 2 dB). It misses two points by amounts its four-digit part values account for: its passband peaks at +0.509 dB near 1.55 MHz (limit ±0.5 dB), and its stop band reaches −49.6 dB at 7.8 MHz (limit −50 dB). ld-creator uses the network as drawn and does not correct them.

\(H_E\) has 23 poles, all simple, and falls as \(1/f\), so it is exactly a sum \(\sum_i r_i/(s - p_i)\). The NRZ is constant between transitions, so each term is followed exactly from one event (a transition or a modelling-rate sample) to the next:

\[
z_i(t + \Delta) = e^{p_i\Delta}\,z_i(t) + u\,\frac{e^{p_i\Delta} - 1}{p_i}, \qquad e = \sum_i r_i z_i
\]

so \(e\) is continuous and its slope jumps by \(g\,\Delta u\) at each transition, \(g = \sum_i r_i = 14\,500.7\ \text{s}^{-1}\). The filters start 40 high-pass time constants (3 ms) before the run, from the EFM before its first frame, so a run that starts mid-disc has the signal a longer run would have. On digital silence \(e\) peaks at 0.359, with an rms of 0.130.

### The slice level

The recorder cuts a pit where the sum before its limiter is positive, \(\cos\varphi + a_A(\cos\theta_I + \cos\theta_{II}) + a_E\,e > 0\), so the slice level and its slope are

\[
s = -a_A\bigl(\cos\theta_I + \cos\theta_{II}\bigr) - a_E\,e, \qquad s' = a_A\bigl(\theta_I'\sin\theta_I + \theta_{II}'\sin\theta_{II}\bigr) - a_E\,e'
\]

A term is absent when its input is not named.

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

### The levels with EFM

Figure 25 reads the EFM level on a spectrum analyser with a 30 kHz resolution bandwidth, at 400–500 kHz, during digital silence, against the carrier line. ld-creator reads it the same way on the cut pits, with an rms detector and the peak over 400–500 kHz. The EFM also lowers the carrier line and raises the subcarriers' gain through the arcsin, so \(a_A\) and \(a_E\) are solved together, from statistics of a reference digital-silence stream: \(P_{RBW}\), the power of \(e\) in the analyser's bandwidth, and the distribution of \(|e|\). With \(x = a_A(\cos\theta_I + \cos\theta_{II}) + a_E e\):

\[
L_A = 20\log_{10}\frac{\beta_1}{2C}, \qquad L_E = 20\log_{10}\frac{a_E\,G\,\sqrt{P_{RBW}/2}}{C}, \qquad C = E\bigl[\sqrt{1 - x^2}\bigr], \qquad G = \frac{E\bigl[a_E e\,\arcsin x\bigr]}{E\bigl[(a_E e)^2\bigr]}
\]

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(L_E\) | EFM level against the carrier, during digital silence | −27 dB ± 1 dB | Amendment 2 §13.1.5, Figure 25 |
| \(L_A\) | Subcarrier level on a disc with EFM | −30 dB ± 1 dB | Amendment 2 §13.4 |
| \(P_{RBW}\) | Power of \(e\) in a 30 kHz Gaussian bandwidth, at its peak over 400–500 kHz (446 kHz) | \(1.052320 \times 10^{-3}\) | the reference stream |
| \(a_A\), \(a_E\) | The amplitudes that give \(L_A\) and \(L_E\) | 0.059260 and 1.836891 at −30 and −27 dB | solved from the equations above |

\(G\) is the EFM's gain through the arcsin, taken as its projection on \(a_E e\). On the cut pits of the reference stream, with silent audio and an unmodulated carrier, the EFM reads −27.016 dB and each subcarrier −30.0006 dB. With digital silence and silent audio \(|s|\) stays below 0.78, a duty cycle between 0.21 and 0.79.

### Numerical settings

| Setting | Value | Why |
|---------|-------|-----|
| Kernel | Half-width 20 samples, β = 10.4 | Meets both design targets on the normalised kernel: within \(7.8 \times 10^{-6}\) of flat to 20 kHz, images at most −102.8 dB from 28 kHz. Kaiser's formula for 100 dB gives β = 10.06, which leaves the response \(1.23 \times 10^{-5}\) from flat at 20 kHz |
| Kernel table | One polynomial of degree 13 per sample interval, through the kernel at the interval's 14 Chebyshev nodes; \(K\) and \(\kappa'\) are its exact integral and derivative | Within \(7 \times 10^{-15}\) of the kernel. Normalising at every node makes the 40 polynomials sum to 1 exactly, so a constant input gives \(y = x\) |
| Evaluation | Per 48 kHz interval, the 40 samples around it are combined into one polynomial for \(P\) and one for \(y\); each modelling-rate instant costs one Horner evaluation of each | 1790 modelling-rate samples share each interval |
| Integral | \(X\) is an exact 64-bit prefix sum of the integer codes plus 40 kernel terms | No rounding accumulates over a run of any length |
| Images in \(y\) | The kernel's images, raised by the pre-emphasis \(\lvert 1 + j\omega t_1\rvert\), reach −80.4 dB of full scale at 28 kHz | They lie above the audio band, and the player's de-emphasis returns them to −103 dB before its low-pass |
| \(a_A\) solver | False position (Illinois) on \(0 < a \le 0.4995\); expectations by the 512 × 512 periodic trapezoidal rule | Exact to rounding for these smooth periodic functions |
| Levels with EFM | \(a_A\) and \(a_E\) by false position in turn until neither moves; the phases by a 64 × 64 rule, \(|e|\) by 64 equal-probability bins of the reference | Both levels returned to \(10^{-9}\) dB; the bins reproduce \(E[e^2]\) exactly |
| EFM filters | 13 modes (one per real pole or conjugate pair), poles of the ladder and bridged-T by the Aberth–Ehrlich iteration, residues by a 64-point contour | The sum reproduces the filters to \(10^{-12}\); rounding in \(e\) about \(10^{-14}\) |
| EFM grid | Every transition and modelling-rate sample lies on a grid of 1/(18 865 \(F_m\)), 0.62 ps | Each step is an exact number of grid units |
| EFM start | At rest 40 slowest time constants before the run | The start's transient has decayed by \(e^{-40}\) |
| Slice limit | \(\lvert s\rvert < 0.999\) at every sample and EFM transition, or the run stops | At \(\lvert s\rvert \ge 1\) a pit or land would vanish. Programme EFM at −27 dB reaches 0.988 at its rare peaks, so the limit sits just below 1. Without EFM it allows up to −9.25 dB, above the key's range |
| CX grid | The control path is stepped 8 times per 48 kHz sample, each state by the exact solution of its linear equation with its input held over the step, and the output \(y\) from the control at the step's start; \(x\) between samples by the kernel \(\kappa\) | Within 1.2 % of the continuous system at the worst transient tested (a +40 dB step from rest), 0.001 dB in steady state; every time constant exact for a held input |
| CX output | Rounded to the nearest \(2^{-23}\) of full scale; never clipped | The pre-emphasis's exact integral needs whole codes; the rounding is at most \(2^{-24}\) (−144 dB) |
| §8.1 scan | \(y\) of the run's programme, compressed first with CX on, on a grid of 16 points per 48 kHz sample | Between grid points a single tone's peak falls at most 0.48 % |
| Run-time check | \(\lvert k_d\,y\rvert < 150\) kHz at every modelling-rate sample | Catches a peak that falls between the scan's points |

## Settings

The audio input is named in `input.audio_pair` and the EFM in `input.efm_path`; the stages have their own blocks, all optional and valid only with their input:

| Block | Keys |
|-------|------|
| `audio_compressor` | `enabled`, `mode` |
| `audio_pre_emphasis` | `t1_us` |
| `audio_subcarrier_modulator` | `deviation_khz_at_full_scale`, `polarity` |
| `efm_signal_shaper` | `high_pass_t1_us`, `pre_emphasis_t2_us`, `pre_emphasis_t3_ns` |
| `recording_signal_combiner` | `analogue_level_db` (with audio), `efm_level_db` (with EFM) |

`--validate` scans the run's pre-emphasised programme (compressed, with CX on) for the IEC 60857 §8.1 limit of ±150 kHz and reports its peak. A programme beyond the limit is an error naming the first frame that reaches it, unless `audio_subcarrier_modulator.deviation_khz_at_full_scale` is listed in `allow_out_of_tolerance`; the audio is then recorded as given. Nothing is ever clipped. `--validate` also checks the EFM stream against its index and the video (each frame's channel-bit budget, the t-values 3–11, no doubt flags), and solves the levels; a pair of levels the slice limit cannot reach is an error. Every key is described in the [project file reference](../reference/project-file.md).

## Checking it

Six [diagnostic taps](../reference/diagnostic-taps.md) cover this step: `audio_input` writes the WAV samples the run reads, `audio_compressor` the programme after CX compression (the input unchanged with CX off), `audio_subcarrier_modulator` the deviation of each subcarrier in Hz, `efm_input` the EFM runs on the channel-bit clock, `efm_signal_shaper` the filtered EFM \(e\), and `recording_signal_combiner` the slice level \(s\). A [carrier diagnostic](../user-manual/carrier-diagnostic.md) run renders \(\cos\varphi - s\), the sum before the limiter.

## Technical detail

Developer notes on GitHub: [S6 signal combination](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s06-recording-signal-combiner.md){target="_blank"}, [A1 audio input](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/a01-audio-input.md){target="_blank"}, [A2 CX compression](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/a02-audio-compressor.md){target="_blank"}, [A3 audio pre-emphasis](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/a03-audio-pre-emphasis.md){target="_blank"}, [A4 subcarrier modulator](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/a04-audio-subcarrier-modulator.md){target="_blank"}, [E1 EFM input](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/e01-efm-input.md){target="_blank"} and [E2 EFM signal shaper](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/e02-efm-signal-shaper.md){target="_blank"}.
