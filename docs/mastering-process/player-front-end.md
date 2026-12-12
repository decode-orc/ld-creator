# Player Front End

Step 18 of 20 · Player · previous: [Optical readout](optical-readout.md) · next: [RF capture](rf-capture.md)

## In real playback

The photodiode current is amplified by the player's preamplifier and brought out as the RF signal. A player then boosts the high frequencies the reading spot attenuated (MTF or aperture compensation) before demodulating the video. A capture device such as the Domesday Duplicator is connected **before** that compensation, at the player's RF test point. On the Pioneer LD-V4300D, the Domesday Duplicator's reference player, the RF equaliser follows the test point: the Duplicator taps TP1 pin 1 on the FTSB assembly (DomesdayDuplicator repository, `docs/content/ldv4300d/rf-output.md`), and the "RF EQ AMP" sits after it on the AUDB assembly (Pioneer LD-V4300D Service Manual, schematics on PDF pp. 23–24).

```mermaid
flowchart LR
    PD[Photodiode] --> PA[Preamplifier] --> TP((RF test point))
    TP --> EQ[Player's RF equaliser] --> DM[Video demodulator]
    TP --> CAP[Capture device]
```

## What ld-creator does

ld-creator stops at the RF test point, as a real capture does. By default the preamplifier is the IEC 60857 §11.2 reference (IEC 60856 §11.2 on PAL, in the same words), which asks only for an "adequate bandwidth"; ld-creator takes that as flat, unity gain and noiseless (the ideal). Its gain does not matter, because the [capture](rf-capture.md) sets the level.

There is no equaliser at the ideal setting (**Model choice**: a capture is taken before the player's equaliser, as above). The RF keeps the full readout loss, which ld-decode expects and compensates itself: its `-m/--MTF` option, on by default, is an MTF compensation for unequalised RF.

### Player profile

`profile: bbc_vlp830` gives the preamplifier the response of a domestic player's photodiodes and preamplifier that the BBC measured (BBC Research Report RD 1986/01 §3.2.2, Fig. 8). ld-creator digitised the published plot and fitted a smooth response through it (**Fitted**, details in [the equations](#the-equations)):

![The bbc_vlp830 response and the digitised BBC Fig. 8](images/vlp830-response.svg)

- **What changes in the RF.** The upper sidebands are slightly weaker. On NTSC it is −0.23 dB at the 8.1 MHz blanking carrier and −0.63 dB at 12 MHz, near the 12.15 MHz pre-emphasis overshoot, and the RF is delayed by about 22 ns, a little more at the higher frequencies (both from the fitted response, [below](#the-equations)). At the PAL carrier frequencies it is −0.18 dB at the sync tip (6.757 MHz), −0.19 dB at blanking (7.1 MHz), −0.22 dB at white (7.9 MHz) and −0.71 dB at the 12.36 MHz pre-emphasis overshoot, with a delay of 21.4–27.3 ns; across the PAL chroma sidebands of the blanking carrier (2.67 and 11.53 MHz) it tilts by 0.50 dB.
- **On each standard.** The profile is an electrical response in hertz, measured by shining a modulated light at the photodiodes, so it does not depend on the disc or the standard. The VLP830 is a PAL player (BBC RD 1986/01 §3.2.1: it replays "a composite PAL signal"), so on PAL the profile is the response of a real PAL player of the period. On NTSC the same response stands in for a domestic player, as no NTSC player's front end has been measured.
- **The phase.** The figure shows only the magnitude. ld-creator assumes minimum phase, as for any simple amplifier stage (**Model choice**; no measured phase exists).
- **Below 100 kHz.** The figure's fall at very low frequencies is left out (**Model choice**): the FM signal has nothing there, and the Domesday Duplicator capture is AC-coupled at 3.18 kHz.

The reference player of the Domesday Duplicator, the Pioneer LD-V4300D, has no published response (no datasheet has been found for its PA0037 pickup IC), so `iec_reference` stays the default.

### Detector noise

The photodiode, the preamplifier and the laser add noise that does not come from the disc. Set `noise_cnr_db` to add it: white Gaussian noise (**Model choice**: no LaserVision measurement of its spectrum exists; Isailović, *Videodisc and Optical Memory Systems* (1985) §6.3, finds He-Ne laser noise white within 10 dB to 20 MHz), at a carrier-to-noise ratio in 30 kHz (IEC 60857 Amendment 2 §13.1.5, Figure 25; IEC 60856 Amendment 2 §13.1.5, Figure 26) on the same reference as the disc's [surface noise](replication.md#surface-noise), which is the same on both standards, so a key gives the same \(\sigma\) on NTSC and PAL. Unlike the surface noise, it is the same at every radius and across the whole band, up to 40 MHz, the Nyquist frequency of the 80 MHz readout rate, where the capture filter removes it. A real player's is 10–20 dB below the disc's noise (BBC RD 1986/01 §3.3), so 70–80 dB goes with a disc at 60 dB. `seed` chooses the noise.

### Spurs

A player's own clocks leak into its RF as lines at fixed frequencies: they stay put however fast the disc turns, so they are not on the disc. Set `spurs` to a list of lines, each a frequency, a level on the noise keys' reference and a phase, and they are added at the RF test point. The levels are measured on real captures, from the stretch before the disc plays, and only lines that stay at the same level while the disc plays are kept (**Calibrated**). On the LD-V4300D the strongest is 8.4682 MHz, half the 16.9344 MHz clock of its digital audio decoder; the measured set of each player is tabled in the S12 developer note. No player in the captures adds a nonlinearity of its own.

### Diagnostic equaliser

`mtf_equaliser: inverse` removes the readout's frequency response exactly, up to 84 % of the optical cut-off, and tapers to nothing at the cut-off (from the kernel design [below](#the-equations)). The readout's response is the same on both standards, so the equaliser is too; it follows the run's own track speed. It is a fault-finding tool, not a player. Decode its RF with ld-decode `-m 0`, and compare it with a normal run decoded with ld-decode's defaults. ld-decode's servo that adapts its MTF compensation to the decoded ITS 2T pulse runs only at the default MTF level, so `-m 0` turns it off too, on PAL as on NTSC. The comparison shows whether a fault lies in the readout model or in the decoder's compensation of it. The decoder options for each case are in [Disc model](../user-manual/disc-model.md#decoding).

The inverse equaliser inverts the nominal, noiseless readout only, so it cannot be combined with [pit geometry](replication.md#pit-geometry), [surface noise](replication.md#surface-noise), focus error, tilt, tracking offset or detector noise. It can be combined with a player profile.

### The equations

**The preamplifier.** At the reference profile with no noise the output is the input: \(D_9[k] = D_8[k]\) (IEC 60857 §11.2, IEC 60856 §11.2, read as above). With a player profile or detector noise, the noise is added at the preamplifier's input and the sum is filtered by the profile (**Model choice**: the noise arises in the photodiode and the first stage, so the profile shapes it as it shapes the signal). The signal's mean is taken off before the filter and put back after it, so the zero signal assumed before and after the run adds no step:

\[
D_9[k] = \sum_\ell p_\ell \bigl(D_9'[k - \ell] + \sigma\, n_{k-\ell} - \mu\bigr) + \mu
\]

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(k\) | Sample index at the readout rate \(F_r\) | \(F_r\) = 80 MHz | [Optical readout](optical-readout.md) |
| \(D_9'\) | The preamplifier's input: the readout signal \(D_8\), or the diagnostic equaliser's output | land = 1 | [Optical readout](optical-readout.md); below |
| \(n_k\) | Independent standard normal values, one per sample | chosen by `seed` (default 0) | Model choice: any seed is valid; 0 reproduces the committed results. Generator in Numerical settings |
| \(\sigma\) | Standard deviation of the detector noise per sample | 0 unless `noise_cnr_db` is set | below |
| \(p_\ell\) | The profile's response as filter taps | \(p_0 = 1\), all others 0, for `iec_reference` | below |
| \(\mu\) | The signal's mean, \(1 - m G_0/2\): that of a 50 % pit train | from the readout | Model choice: the profile has unity gain at zero frequency, so \(\mu\) only sets the level assumed outside the run; the 50 % train's mean is the level of a disc already playing ([S11 note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s11-optical-readout.md){target="_blank"}; register `S13.capture_mean`) |
| \(m\), \(G_0\) | The pits' contrast and the readout's gain at zero frequency | \(G_0 = 1\) for pits read as stripes | [Optical readout](optical-readout.md#depth-of-modulation) |

With [phase pits](optical-readout.md#phase-pits), \(\mu\) is the mean of 50 % pit trains at 802 pits/mm on every track read. The profile has a gain of exactly 1 at zero frequency, so the mean is unchanged.

**The detector noise.** `noise_cnr_db` is the ratio of the reference carrier's power to the noise power in 30 kHz. White noise whose samples have variance \(\sigma^2\) at \(F_r\) spreads that power evenly from 0 to \(F_r/2\), so its one-sided density is \(S = 2\sigma^2/F_r\) (**Derived**), and:

\[
S = \frac{A_\text{ref}^2/2}{B \cdot 10^{\text{CNR}/10}}, \qquad
\sigma = \sqrt{\frac{S\,F_r}{2}}
\]

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(A_\text{ref}\) | Amplitude of the reference carrier: the ideal disc's 802 pits/mm carrier at 10.1 m/s, on both standards | 0.13571 (land = 1) | Model choice: the disc's surface-noise reference, so the two noise keys compare directly; its value is derived on [Surface noise](replication.md#surface-noise) (register `S9.noise_reference`) |
| \(B\) | Measuring bandwidth | 30 kHz on both standards | IEC 60857 Amendment 2 §13.1.5, Figure 25; IEC 60856 Amendment 2 §13.1.5, Figure 26 |
| CNR | The `noise_cnr_db` key | unset (noiseless); 20–100 dB | Model choice: noiseless is the ideal, as neither IEC 60857 nor IEC 60856 sets a limit on the player's noise; 20–100 dB is a validation range. A real player's is 10–20 dB below the disc's noise (BBC RD 1986/01 §3.3) |
| \(S\) | One-sided density of the noise | — | Derived, above |

At 60, 70 and 80 dB, \(\sigma\) is \(3.50 \times 10^{-3}\), \(1.11 \times 10^{-3}\) and \(3.50 \times 10^{-4}\) (from the equations above).

**The `bbc_vlp830` profile.** A real pole and a pair of poles, with a gain of 1 at zero frequency (**Model choice** of form: the lowest order that fits within the reading error; one pole pair alone leaves 0.55 dB rms, and more poles do not improve the fit):

\[
P(f) = \frac{1}{\left(1 + j\dfrac{f}{f_r}\right)\left(1 + j\dfrac{f}{f_0 Q} - \dfrac{f^2}{f_0^2}\right)}
\]

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(f_r\) | The real pole | 13.17 MHz | Fitted to BBC RD 1986/01 §3.2.2, Fig. 8 (`scripts/fit_vlp830_response.py`; register `S12.vlp830_fit`) |
| \(f_0\) | The pole pair's frequency | 16.63 MHz | as above |
| \(Q\) | The pole pair's quality factor | 1.139 | as above |

The three values are a least-squares fit, in dB, to 24 points read from the figure between 1 and 24 MHz, within 0.13 dB rms and 0.42 dB at worst. That is inside the reading error of the scan: ±0.2 dB on the flat part and ±0.7 dB on the roll-off, estimated from the scan's resolution (4.71 pixels per dB; one pixel column is 3 % of frequency; register `S12.vlp830_points`). A response with only poles is minimum phase, which the figure, giving only the magnitude, cannot show; it is assumed, as for any simple amplifier stage (**Model choice**; a measured phase is an open item). From it: at the NTSC blanking carrier, 8.1 MHz, \(|P|\) is −0.23 dB and the group delay \(-\mathrm{d}\arg P/\mathrm{d}\omega\) 22.4 ns; at 12 MHz they are −0.63 dB and 26.8 ns. At the PAL blanking carrier, 7.1 MHz, \(|P|\) is −0.19 dB and the group delay 21.6 ns; at the PAL overshoot, 12.36 MHz, −0.71 dB and 27.3 ns.

**From a response to filter taps.** The profile's taps \(p_\ell\) come from \(P\) by an inverse discrete Fourier transform (**Model choice**: frequency-sampling design, which reproduces any response given as a formula; the smooth step \(\psi\) is chosen because its transform falls faster than any power, so the taps decay fast). \(P\) is sampled at \(N\) frequencies across \(F_r\), rolled off to zero by a smooth step \(T\) below the Nyquist frequency, and transformed:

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
| \(N\) | Transform length | \(2^{15}\) | Model choice: 2.44 kHz spacing, fine enough that the taps reproduce \(P\) within \(10^{-6}\) to 35 MHz (register `S12.profile_realisation`) |
| \(f_1\), \(f_2\) | Start and end of the roll-off | 36 MHz and 40 MHz | Model choice: the signal holds nothing above 35.7 MHz, the optical cut-off at the outer radius ([Optical readout](optical-readout.md#the-readout-loss)), and 40 MHz is the Nyquist frequency |
| \(\varepsilon\) | Truncation fraction | \(10^{-9}\) | Model choice: far below the \(10^{-6}\) accuracy of the taps; the same as the [capture](rf-capture.md) filter |

The [capture](rf-capture.md#the-equations) turns its anti-alias filter into taps the same way.

**The diagnostic equaliser.** In its exact form the equaliser is the inverse of the readout's response \(H\) up to the optical cut-off, following the track speed \(v(\tau)\) (**Model choice**: the only equaliser with no free parameter, and the ideal limit of the radius-tracking compensator of Isailović 1985 App. 3.2; real players' cosine equalisers have parameters that no document gives):

\[
G(f, \tau) = \begin{cases} 1 / H\bigl(f / v(\tau)\bigr) & |f| < f_c\, v(\tau) \\ 0 & \text{otherwise} \end{cases}
\qquad f_c = \frac{2\,\text{NA}}{\lambda}
\]

Readout and equaliser together then form a low-pass in space. ld-creator renders the result directly from the pit edges, with a band-limited edge response \(E\) in place of the spot's (**Model choice**: dividing by \(H\) is ill-conditioned near the cut-off, where \(H \to 0\); the shortcut is exact for the linear readout, which is why the equaliser cannot be combined with pit geometry). The kernel is the ideal low-pass's, \(2f_e\operatorname{sinc}(2f_e u)\) with \(\operatorname{sinc} x = \sin(\pi x)/(\pi x)\), shortened by a Kaiser window. The sum is the readout's own edge sum for stripes ([Optical readout](optical-readout.md#the-equations)), with this \(E\):

\[
i_\text{eq}(\tau) = 1 - m\Bigl[\tfrac12 + M\,d_\text{left} + \sum_{x_s - W < x_j < x_s + W}\Delta_j\, E\bigl(x_s(\tau) - x_j\bigr)\Bigr], \qquad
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
| \(x_j\), \(\Delta_j\) | Pit edges, +1 where a pit starts and −1 where it ends, and the steps at the record's ends | — | [Optical readout](optical-readout.md#the-equations) |
| \(d_\text{left}\), \(M\) | The pattern about its mean just before the window, and the kernel's area \(E(W)\) | \(M\) = 1 within \(10^{-6}\) | [Optical readout](optical-readout.md#the-equations); \(M\) from the kernel's response at zero frequency (below) |
| \(m\) | Pit contrast | the readout's | [Optical readout](optical-readout.md#depth-of-modulation) |
| \(\text{NA}\), \(\lambda\) | Numerical aperture and wavelength | the run's `optical_readout.numerical_aperture` (0.40 by default) and 632.8 nm, on both standards | IEC 60857 §11.1.2 and §11.1.1, IEC 60856 §11.1.2 and §11.1.1; [Optical readout](optical-readout.md) |
| \(f_c\) | Optical cut-off | 1264 cycles/mm at NA 0.40 | Derived from NA and \(\lambda\) |
| \(A\) | Stop-band level the window is designed for | 122 dB | Model choice: a \(10^{-6}\) error target (120 dB) plus a 2 dB margin, which brings the largest stop-band lobe below \(10^{-6}\) (register `S12.equaliser_kernel`) |
| \(W\) | Half-width of the kernel | 20 µm | Model choice: with \(A\) it sets the transition \(\Delta\nu\), which at 20 µm lies from \(0.843\,f_c\) to \(f_c\), above \(0.833\,f_c\), where \(H\) falls to 0.05 (register `S12.equaliser_kernel`) |
| \(\beta\) | Kaiser window parameter | 12.49 | Kaiser 1974, from \(A\) |
| \(\Delta\nu\) | Transition width | 198.6 cycles/mm | Kaiser 1974, from \(A\) and \(W\) |
| \(f_e\) | Band edge of the kernel | 1165 cycles/mm at NA 0.40 | Derived from \(f_c\) and \(\Delta\nu\) |
| \(I_0\) | Modified Bessel function of the first kind, order 0 | — | — |

So the kernel's response is 1 within \(10^{-6}\) up to \(f_c - \Delta\nu = 0.843\,f_c\) and below \(10^{-6}\) from \(f_c\) (unit test). The equaliser is therefore exact wherever the readout's response is above 0.05 (below \(0.833\,f_c\); the 0.05 threshold is a **Model choice**, the band where an exact inverse is asked for), and passes nothing the optics did not. \(E\) overshoots each edge by 9 %, peaking at 1.0895: the Gibbs overshoot of the ideal low-pass, whose step is \(\tfrac12 + \operatorname{Si}(2\pi f_c u)/\pi\) (**Derived**).

### Numerical settings

| Setting | Value | Why |
|---------|-------|-----|
| Profile filter | \(2^{15}\)-point transform at 80 MHz (2.44 kHz spacing), smooth step 36–40 MHz, truncation \(10^{-9}\): 1023 taps, 515 of them before tap 0 | Model choice. The taps reproduce \(P\) within \(10^{-6}\) to 35 MHz (unit test). The smooth step, unlike a raised cosine, has a transform that falls faster than any power, so the taps decay fast. The taps before 0 come from the roll-off, not the circuit: a response limited to 40 MHz cannot be causal |
| Roll-off band | 36–40 MHz | Model choice. Above every frequency the signal holds (35.7 MHz), so it changes only the detector noise there, which the [capture](rf-capture.md) removes |
| Run ends | Input taken as \(\mu\) before the first and after the last sample | Model choice. The filter starts and ends as on a disc already playing |
| Noise values | SplitMix64 (Steele, Lea & Flood, *Fast splittable pseudorandom number generators*, 2014) and the Box–Muller transform (Box & Muller, 1958), addressed by `seed` and the sample index \(k\), as the readout's surface noise | Model choice. Each value depends only on seed and index, so the RF does not depend on block size or thread count |
| Equaliser kernel window | Kaiser, \(A\) = 122 dB, \(W\) = 20 µm | Model choice. Designing for the 120 dB target itself leaves a stop-band lobe of \(1.2 \times 10^{-6}\); the 2 dB margin brings it below \(10^{-6}\) |
| Equaliser edge table | \(E\) tabulated every 5 nm, each interval integrated by 5-point Gauss–Legendre quadrature, read back by cubic Hermite interpolation | Model choice: the spacing of the readout's own edge tables ([Optical readout](optical-readout.md)). The 5-point rule is exact for polynomials up to degree 9. The Hermite remainder (a standard interpolation bound), \(h^4 \max\lvert k'''\rvert/384\) with \(\lvert k'''\rvert \le (2\pi)^3 f_e^4/2\), is below \(4 \times 10^{-10}\) per edge |
| \(I_0\) | Power series \(\sum_k \bigl((x/2)^k/k!\bigr)^2\), summed until a term no longer changes the sum | Model choice. Every term is positive, so the sum is accurate to the last bit |

## Settings

| Block | Keys |
|-------|------|
| [`player_front_end`](../reference/project-file.md#player_front_end) | `profile` (`iec_reference` or `bbc_vlp830`), `mtf_equaliser` (`none` or `inverse`), `noise_cnr_db`, `seed`, `spurs` |

## Checking it

The `player_front_end` [diagnostic tap](../reference/diagnostic-taps.md) writes the RF at 80 MHz. With the reference profile, no noise and no equaliser it equals the `optical_readout` tap.

## Technical detail

[S12 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s12-player-front-end.md){target="_blank"}: the player's RF path, the detector noise, the digitising and fit of BBC Fig. 8, and the equaliser design.
