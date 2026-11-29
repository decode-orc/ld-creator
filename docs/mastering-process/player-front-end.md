# Player Front End

Step 18 of 20 · Player · previous: [Optical readout](optical-readout.md) · next: [RF capture](rf-capture.md)

## In real playback

The photodiode current is amplified by the player's preamplifier and brought out as the RF signal. A player then boosts the high frequencies the reading spot attenuated (MTF or aperture compensation) before demodulating the video. A capture device such as the Domesday Duplicator is connected **before** that compensation, at the player's RF test point. On the Pioneer LD-V4300D, the Domesday Duplicator's reference player, the RF equaliser follows the test point.

```mermaid
flowchart LR
    PD[Photodiode] --> PA[Preamplifier] --> TP((RF test point))
    TP --> EQ[Player's RF equaliser] --> DM[Video demodulator]
    TP --> CAP[Capture device]
```

## What ld-creator does

ld-creator stops at the RF test point, as a real capture does. By default the preamplifier is the IEC 60857 §11.2 reference: flat, unity gain and noiseless. Its gain does not matter, because the [capture](rf-capture.md) sets the level.

There is no equaliser at the ideal setting. The RF keeps the full readout loss, which ld-decode expects and compensates itself.

### Player profile

`profile: bbc_vlp830` gives the preamplifier the response of a domestic player's photodiodes and preamplifier that the BBC measured (RD 1986/01 Fig. 8). ld-creator digitised the published plot and fitted a smooth response through it:

![The bbc_vlp830 response and the digitised BBC Fig. 8](images/vlp830-response.svg)

- **What changes in the RF.** The upper sidebands are slightly weaker: −0.23 dB at 8.1 MHz and −0.63 dB at 12 MHz. The RF is also delayed by about 22 ns, a little more at the higher frequencies.
- **The phase.** The figure shows only the magnitude. ld-creator assumes minimum phase, as for any simple amplifier stage.
- **Below 100 kHz.** The figure's fall at very low frequencies is left out: the FM signal has nothing there, and the capture is AC-coupled.

The reference player of the Domesday Duplicator, the Pioneer LD-V4300D, has no published response, so `iec_reference` stays the default.

### Detector noise

The photodiode, the preamplifier and the laser add noise that does not come from the disc. Set `noise_cnr_db` to add it: white noise, at a carrier-to-noise ratio in 30 kHz on the same reference as the disc's [surface noise](replication.md#surface-noise). Unlike the surface noise, it is the same at every radius and across the whole band, up to the 40 MHz limit of the model, where the capture filter removes it. A real player's is 10–20 dB below the disc's noise (BBC RD 1986/01 §3.3), so 70–80 dB goes with a disc at 60 dB. `seed` chooses the noise.

### Diagnostic equaliser

`mtf_equaliser: inverse` removes the readout's frequency response exactly, up to 84 % of the optical cut-off, and tapers to nothing at the cut-off. It is a fault-finding tool, not a player. Decode its RF with ld-decode `-m 0`, and compare it with a normal run decoded with ld-decode's defaults. The comparison shows whether a fault lies in the readout model or in the decoder's compensation of it. The decoder options for each case are in [Disc model](../user-manual/disc-model.md#decoding).

The inverse equaliser inverts the nominal, noiseless readout only, so it cannot be combined with [pit geometry](replication.md#pit-geometry), [surface noise](replication.md#surface-noise), focus error, tilt, tracking offset or detector noise. It can be combined with a player profile.

### The equations

**The preamplifier.** At the reference profile with no noise the output is the input: \(D_9[k] = D_8[k]\). With a player profile or detector noise, the noise is added at the preamplifier's input and the sum is filtered by the profile. The signal's mean is taken off before the filter and put back after it, so the zero signal assumed before and after the run adds no step:

\[
D_9[k] = \sum_\ell p_\ell \bigl(D_9'[k - \ell] + \sigma\, n_{k-\ell} - \mu\bigr) + \mu
\]

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(k\) | Sample index at the readout rate \(F_r\) | \(F_r\) = 80 MHz | [Optical readout](optical-readout.md) |
| \(D_9'\) | The preamplifier's input: the readout signal \(D_8\), or the diagnostic equaliser's output | land = 1 | [Optical readout](optical-readout.md); below |
| \(n_k\) | Independent standard normal values, one per sample | chosen by `seed` (default 0) | Numerical settings |
| \(\sigma\) | Standard deviation of the detector noise per sample | 0 unless `noise_cnr_db` is set | below |
| \(p_\ell\) | The profile's response as filter taps | \(p_0 = 1\), all others 0, for `iec_reference` | below |
| \(\mu\) | The signal's mean, \(1 - m G_0/2\) | from the readout | [S11 note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s11-optical-readout.md){target="_blank"}; register `S13.capture_mean` |
| \(m\), \(G_0\) | The pits' contrast and the readout's gain at zero frequency | \(G_0 = 1\) for pits read as stripes | [Optical readout](optical-readout.md#depth-of-modulation) |

With [phase pits](optical-readout.md#phase-pits), \(\mu\) is the mean of 50 % pit trains at 802 pits/mm on every track read. The profile has a gain of exactly 1 at zero frequency, so the mean is unchanged.

**The detector noise.** `noise_cnr_db` is the ratio of the reference carrier's power to the noise power in 30 kHz. White noise whose samples have variance \(\sigma^2\) at \(F_r\) has a one-sided density \(S = 2\sigma^2/F_r\), so:

\[
S = \frac{A_\text{ref}^2/2}{B \cdot 10^{\text{CNR}/10}}, \qquad
\sigma = \sqrt{\frac{S\,F_r}{2}}
\]

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(A_\text{ref}\) | Amplitude of the reference carrier: the ideal disc's 802 pits/mm carrier at 10.1 m/s | 0.13571 (land = 1) | [Surface noise](replication.md#surface-noise); register `S9.noise_reference` |
| \(B\) | Measuring bandwidth | 30 kHz | IEC 60857 Amendment 2 §13.1.5, Figure 25 |
| CNR | The `noise_cnr_db` key | unset (noiseless); 20–100 dB | register `S12.noise_cnr`; a real player's is 10–20 dB below the disc's noise (BBC RD 1986/01 §3.3) |
| \(S\) | One-sided density of the noise | — | — |

At 60, 70 and 80 dB, \(\sigma\) is \(3.50 \times 10^{-3}\), \(1.11 \times 10^{-3}\) and \(3.50 \times 10^{-4}\).

**The `bbc_vlp830` profile.** A real pole and a pair of poles, with a gain of 1 at zero frequency:

\[
P(f) = \frac{1}{\left(1 + j\dfrac{f}{f_r}\right)\left(1 + j\dfrac{f}{f_0 Q} - \dfrac{f^2}{f_0^2}\right)}
\]

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(f_r\) | The real pole | 13.17 MHz | fitted to BBC RD 1986/01 Fig. 8; register `S12.vlp830_fit` |
| \(f_0\) | The pole pair's frequency | 16.63 MHz | as above |
| \(Q\) | The pole pair's quality factor | 1.139 | as above |

The three values are a least-squares fit, in dB, to 24 points read from the figure between 1 and 24 MHz, within 0.13 dB rms and 0.42 dB at worst. That is inside the reading error of the scan: ±0.2 dB on the flat part and ±0.7 dB on the roll-off (register `S12.vlp830_points`). A response with only poles is minimum phase, which the figure, giving only the magnitude, cannot show; it is assumed, as for any simple amplifier stage. From it: \(|P|\) is −0.23 dB at 8.1 MHz and −0.63 dB at 12 MHz, and the group delay \(-\mathrm{d}\arg P/\mathrm{d}\omega\) is 22.4 ns at 8.1 MHz and 26.8 ns at 12 MHz.

**From a response to filter taps.** The profile's taps \(p_\ell\) come from \(P\) by an inverse discrete Fourier transform. \(P\) is sampled at \(N\) frequencies across \(F_r\), rolled off to zero by a smooth step \(T\) below the Nyquist frequency, and transformed:

\[
p_\ell = \frac{1}{N} \sum_{i=0}^{N-1} T(f_i)\, P(f_i)\, e^{\,j 2\pi i \ell/N}, \qquad f_i = \frac{i F_r}{N}, \qquad \ell = -\tfrac{N}{2} \ldots \tfrac{N}{2} - 1
\]

\[
T(f) = 1 - \psi\!\left(\frac{f - f_1}{f_2 - f_1}\right), \qquad
\psi(s) = \frac{e^{-1/s}}{e^{-1/s} + e^{-1/(1-s)}} \quad (0 < s < 1)
\]

with \(\psi = 0\) for \(s \le 0\) and 1 for \(s \ge 1\), and \(P(f_{N-i})\) the complex conjugate of \(P(f_i)\), so that the taps are real. The taps are then cut to the shortest span outside which the sum of \(|p_\ell|\) is at most \(\varepsilon\) of the total.

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(N\) | Transform length | \(2^{15}\) | register `S12.profile_realisation` |
| \(f_1\), \(f_2\) | Start and end of the roll-off | 36 MHz and 40 MHz | as above: the signal holds nothing above 35.7 MHz, the cut-off at the outer radius ([Optical readout](optical-readout.md#the-readout-loss)) |
| \(\varepsilon\) | Truncation fraction | \(10^{-9}\) | as above |

The [capture](rf-capture.md#the-equations) turns its anti-alias filter into taps the same way.

**The diagnostic equaliser.** In its exact form the equaliser is the inverse of the readout's response \(H\) up to the optical cut-off, following the track speed \(v(\tau)\):

\[
G(f, \tau) = \begin{cases} 1 / H\bigl(f / v(\tau)\bigr) & |f| < f_c\, v(\tau) \\ 0 & \text{otherwise} \end{cases}
\qquad f_c = \frac{2\,\text{NA}}{\lambda}
\]

Readout and equaliser together then form a low-pass in space. ld-creator renders the result directly from the pit edges, with a band-limited edge response \(E\) in place of the spot's. The kernel is the ideal low-pass's, \(2f_e\operatorname{sinc}(2f_e u)\) with \(\operatorname{sinc} x = \sin(\pi x)/(\pi x)\), shortened by a Kaiser window:

\[
i_\text{eq}(\tau) = 1 - m \sum_k \sigma_k\, E\bigl(x_s(\tau) - x_k\bigr), \qquad
E(u) = \int_{-W}^{u} k(t)\, \mathrm{d}t
\]

\[
k(u) = 2 f_e \operatorname{sinc}(2 f_e u)\; w\!\left(\frac{u}{W}\right), \qquad
w(x) = \frac{I_0\bigl(\beta\sqrt{1 - x^2}\bigr)}{I_0(\beta)} \quad (|x| \le 1)
\]

The window's shape and the width of the transition it leaves follow from the stop-band level \(A\) by Kaiser's design formulas (Kaiser, *Nonrecursive digital filter design using the I0-sinh window function*, 1974). The band edge is set so that the transition ends at the cut-off:

\[
\beta = 0.1102\,(A - 8.7), \qquad \Delta\nu = \frac{A - 7.95}{14.36 \cdot 2W}, \qquad f_e = f_c - \frac{\Delta\nu}{2}
\]

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(x_s(\tau)\) | The spot's position along the track | — | [Playback mechanics](playback-mechanics.md) |
| \(x_k\), \(\sigma_k\) | Pit edges, +1 where a pit starts and −1 where it ends | — | [Optical readout](optical-readout.md) |
| \(m\) | Pit contrast | the readout's | [Optical readout](optical-readout.md#depth-of-modulation) |
| \(\text{NA}\), \(\lambda\) | Numerical aperture and wavelength | 0.40 and 632.8 nm | IEC 60857 §11.1; [Optical readout](optical-readout.md) |
| \(f_c\) | Optical cut-off | 1264 cycles/mm | from NA and \(\lambda\) |
| \(A\) | Stop-band level the window is designed for | 122 dB | register `S12.equaliser_kernel`: a 1e-6 error target (120 dB) plus 2 dB margin |
| \(W\) | Half-width of the kernel | 20 µm | register `S12.equaliser_kernel` |
| \(\beta\) | Kaiser window parameter | 12.49 | Kaiser 1974, from \(A\) |
| \(\Delta\nu\) | Transition width | 198.6 cycles/mm | Kaiser 1974, from \(A\) and \(W\) |
| \(f_e\) | Band edge of the kernel | 1165 cycles/mm | from \(f_c\) and \(\Delta\nu\) |
| \(I_0\) | Modified Bessel function of the first kind, order 0 | — | — |

So the kernel's response is 1 within \(10^{-6}\) up to \(f_c - \Delta\nu = 0.843\,f_c\) and below \(10^{-6}\) from \(f_c\). The equaliser is therefore exact wherever the readout's response is above 0.05 (below \(0.833\,f_c\)), and passes nothing the optics did not. \(E\) overshoots each edge by 9 %, peaking at 1.0895: the Gibbs overshoot of the ideal low-pass, whose step is \(\tfrac12 + \operatorname{Si}(2\pi f_c u)/\pi\).

### Numerical settings

| Setting | Value | Why |
|---------|-------|-----|
| Profile filter | \(2^{15}\)-point transform at 80 MHz (2.44 kHz spacing), smooth step 36–40 MHz, truncation \(10^{-9}\): 1023 taps, 515 of them before tap 0 | The taps reproduce \(P\) within \(10^{-6}\) to 35 MHz (unit test). The smooth step, unlike a raised cosine, has a transform that falls faster than any power, so the taps decay fast. The taps before 0 come from the roll-off, not the circuit: a response limited to 40 MHz cannot be causal |
| Roll-off band | 36–40 MHz | Above every frequency the signal holds (35.7 MHz), so it changes only the detector noise there, which the [capture](rf-capture.md) removes |
| Run ends | Input taken as \(\mu\) before the first and after the last sample | The filter starts and ends as on a disc already playing |
| Noise values | SplitMix64 (Steele, Lea & Flood, 2014) and the Box–Muller transform, addressed by `seed` and the sample index \(k\) | Each value depends only on seed and index, so the RF does not depend on block size or thread count |
| Equaliser kernel window | Kaiser, \(A\) = 122 dB, \(W\) = 20 µm | Designing for the 120 dB target itself leaves a stop-band lobe of \(1.2 \times 10^{-6}\); the 2 dB margin brings it below \(10^{-6}\) |
| Equaliser edge table | \(E\) tabulated every 5 nm, each interval integrated by 5-point Gauss–Legendre quadrature, read back by cubic Hermite interpolation | The spacing of the readout's own tables (register `S11.kernel_table_spacing`). The Hermite remainder, \(h^4 \max\lvert k'''\rvert/384\) with \(\lvert k'''\rvert \le (2\pi)^3 f_e^4/2\), is below \(4 \times 10^{-10}\) per edge |
| \(I_0\) | Power series \(\sum_k \bigl((x/2)^k/k!\bigr)^2\), summed until a term no longer changes the sum | Every term is positive, so the sum is accurate to the last bit |

## Settings

| Block | Keys |
|-------|------|
| [`player_front_end`](../reference/project-file.md#player_front_end) | `profile` (`iec_reference` or `bbc_vlp830`), `mtf_equaliser` (`none` or `inverse`), `noise_cnr_db`, `seed` |

## Checking it

The `player_front_end` [diagnostic tap](../reference/diagnostic-taps.md) writes the RF at 80 MHz. With the reference profile, no noise and no equaliser it equals the `optical_readout` tap.

## Technical detail

[S12 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s12-player-front-end.md){target="_blank"}: the player's RF path, the detector noise, the digitising and fit of BBC Fig. 8, and the equaliser design.
