# Signal Combination

Step 6 of 14 · Mastering signal processing · previous: [FM modulation](fm-modulation.md) · next: [Recording limiter](recording-limiter.md)

## In real mastering

On a disc with sound, the two analogue audio subcarriers, and on later discs the EFM digital audio, are added to the video carrier by **symmetrical double-edge pulse-width modulation** (IEC 60857 §7.2.1; Amendment 2 §13.1.5). They do not add to the carrier like a mixer. Instead they shift its zero crossings, moving each rising and falling crossing of a cycle by equal amounts in opposite directions. That changes the ratio of pit length to land length (the duty cycle) and leaves the pit spacing, which carries the video, untouched.

Each sound channel is pre-emphasised first, and then frequency-modulates its own line-locked oscillator: channel I at 2.30 MHz and channel II at 2.81 MHz (§8, §8.3). The EFM channel bits, at 4.3218 Mbit/s, are low-pass filtered below the subcarriers, with a group-delay pre-distortion for the player's own low-pass, and given a high-pass and a falling shelf (Amendment 2 §13.1, Figures 23 and 24). The recorder adds the video carrier, the two subcarriers and the filtered EFM before its limiter (Amendment 2 Figure 22). On a disc with EFM the subcarriers are recorded 4 dB lower (§13.4).

## What ld-creator does

The [recording limiter](recording-limiter.md) places each pit edge where the carrier crosses a **slice level** \(s\), which travels with the carrier phase from the [FM modulator](fm-modulation.md). This step sets it:

- **Video only** (no `input.audio_pair`): \(s\) is exactly zero, and the step passes the carrier through unchanged, so the pits occupy half of the track. The RF is byte-identical to a project without any audio keys.
- **With analogue audio** (`input.audio_pair` set): the channel pair's WAV is read beside the `.cvbs`, pre-emphasised, and turned into the phases of the two subcarriers. The slice level is their sum, scaled so that each subcarrier lies −26 dB below the carrier in the spectrum of the cut pits (§7.2.2), or −30 dB on a disc with EFM (Amendment 2 §13.4).
- **With EFM** (`input.efm_path` set): the t-values are placed on the channel-bit clock, filtered, and added to the slice level, scaled so that the EFM lies −27 dB below the carrier in Figure 25's measurement during digital silence (Amendment 2 §13.1.5). EFM digital audio and EFM data are the same here: ld-creator records the t-values it is given.

```mermaid
flowchart LR
    W[WAV channel pair] --> A1[Audio input<br/>48 kHz samples]
    A1 --> A3[Audio pre-emphasis<br/>1 + jωt₁]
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
| §8.1 scan | \(y\) of the run's programme on a grid of 16 points per 48 kHz sample | Between grid points a single tone's peak falls at most 0.48 % |
| Run-time check | \(\lvert k_d\,y\rvert < 150\) kHz at every modelling-rate sample | Catches a peak that falls between the scan's points |

## Settings

The audio input is named in `input.audio_pair` and the EFM in `input.efm_path`; the stages have their own blocks, all optional and valid only with their input:

| Block | Keys |
|-------|------|
| `audio_pre_emphasis` | `t1_us` |
| `audio_subcarrier_modulator` | `deviation_khz_at_full_scale`, `polarity` |
| `efm_signal_shaper` | `high_pass_t1_us`, `pre_emphasis_t2_us`, `pre_emphasis_t3_ns` |
| `recording_signal_combiner` | `analogue_level_db` (with audio), `efm_level_db` (with EFM) |

`--validate` scans the run's pre-emphasised programme for the IEC 60857 §8.1 limit of ±150 kHz and reports its peak. A programme beyond the limit is an error naming the first frame that reaches it, unless `audio_subcarrier_modulator.deviation_khz_at_full_scale` is listed in `allow_out_of_tolerance`; the audio is then recorded as given. Nothing is ever clipped. `--validate` also checks the EFM stream against its index and the video (each frame's channel-bit budget, the t-values 3–11, no doubt flags), and solves the levels; a pair of levels the slice limit cannot reach is an error. Every key is described in the [project file reference](../reference/project-file.md).

## Checking it

Five [diagnostic taps](../reference/diagnostic-taps.md) cover this step: `audio_input` writes the WAV samples the run reads, `audio_subcarrier_modulator` the deviation of each subcarrier in Hz, `efm_input` the EFM runs on the channel-bit clock, `efm_signal_shaper` the filtered EFM \(e\), and `recording_signal_combiner` the slice level \(s\). A [carrier diagnostic](../user-manual/carrier-diagnostic.md) run renders \(\cos\varphi - s\), the sum before the limiter.

## Technical detail

Developer notes on GitHub: [S6 signal combination](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s06-recording-signal-combiner.md){target="_blank"}, [A1 audio input](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/a01-audio-input.md){target="_blank"}, [A3 audio pre-emphasis](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/a03-audio-pre-emphasis.md){target="_blank"} [A4 subcarrier modulator](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/a04-audio-subcarrier-modulator.md){target="_blank"}, [E1 EFM input](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/e01-efm-input.md){target="_blank"} and [E2 EFM signal shaper](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/e02-efm-signal-shaper.md){target="_blank"}.
