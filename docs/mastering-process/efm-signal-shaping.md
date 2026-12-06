# EFM Signal Shaping

Step 11 of 20 · EFM · previous: [EFM input](efm-input.md) · next: [Signal combination](signal-combination.md)

## In real mastering

Before the EFM channel bits are added to the video carrier, the recorder filters them (IEC 60857 Amendment 2 §13.1.1–13.1.4). A low-pass keeps them below the audio subcarriers, with a group-delay pre-distortion for the player's own low-pass (§13.1.2, Figure 23). A high-pass and a falling shelf then shape the spectrum (Figure 24), so that most of the EFM's power sits at low frequencies, below the video carrier's sidebands. A PAL recorder uses the same filters (IEC 60856 Amendment 2 §13.1.1–13.1.4, Figures 24 and 25).

## What ld-creator does

Off unless `input.efm_path` is set. The NRZ \(u\) from [EFM input](efm-input.md) passes through the recorder's EFM filters, giving \(e(t)\), which [Signal combination](signal-combination.md) adds to the slice level at −27 dB (IEC 60857 Amendment 2 §13.1.5; IEC 60856 Amendment 2 §13.1.5). The figure numbers below are IEC 60857 Amendment 2's; on PAL see [On PAL](#on-pal).

- **The low-pass** is the recommended network of Figure 23, read as a ladder between 1 Ω terminations with its centre-tapped coils tightly coupled: a 7th-order elliptic low-pass, a bridged-T amplitude equaliser, and six all-pass sections that give the group-delay pre-distortion. Figure 23 does not state the terminations or the coupling; the reading is confirmed because every all-pass section is then exactly all-pass. Its part values are normalised; the frequency of their \(\omega = 1\) is the one that puts the whole filter's −3 dB point (relative to 0.5 MHz) at \(F_c = 1.75\) MHz, 1.7302 MHz (Derived, by bisection on the network).
- **Figure 24** adds a high-pass at \(t_1\) and a falling shelf of \(t_2/t_3 = 15.7\) (−23.9 dB) between \(1/(2\pi t_2)\) = 31.8 kHz and \(1/(2\pi t_3)\) = 500 kHz. Figure 24 calls the shelf "pre-emphasis"; its plot falls, which the formula with \(t_2 > t_3\) matches.

![The Figure 23 low-pass against the §13.1.2 table](images/efm-low-pass.svg)

Against the Amendment 2 §13.1.2 table, by nodal analysis of the network (E2 developer note), it meets every group-delay point, −3 dB at 1.75 MHz and −28.0 dB at 2 MHz (−26 ± 2 dB). It misses two points by amounts its four-digit part values account for: its passband peaks at +0.509 dB near 1.55 MHz (limit ±0.5 dB), and its stop band reaches −49.9 dB at 3.0 MHz and −49.6 dB at 7.8 MHz (limit −50 dB above 2.3 MHz). ld-creator uses the network as drawn and does not correct them (Model choice: a fit to the table would have no source for its shape between the table's points).

![The whole EFM chain: the low-pass with Figure 24's high-pass and shelf](images/efm-shaping.svg)

### The low-pass cutoff

Figure 23 gives no component tolerances, so the network's shape is fixed. `low_pass_cutoff_mhz` scales it in frequency (Model choice: the only variation the sources allow to be bounded): the point the nominal network puts at −3 dB, 1.75 MHz, moves to the key's value, and every other frequency of the network moves with it. Its IEC tolerance is the range that keeps every §13.1.2 point the nominal network meets inside its limit: 1.7497–1.7578 MHz. The 2 MHz point sets the lower edge, where it reads −28.00 dB relative to 0.5 MHz; the nominal network reads −27.96 dB there, so the tolerance below 1.75 MHz is only 0.3 kHz. The 1.75 MHz point sets the upper edge, where it reads −2.50 dB. Every group-delay point stays within the table at both edges. The range is Derived from §13.1.2 by bisection on the network (E2 developer note). The default, 1.75 MHz, is the nominal network.

### On PAL

The filters are the same on both standards. IEC 60856 Amendment 2 Figure 24, the recommended low-pass network (§13.1.2, −3 dB at 1.75 MHz), has the components of IEC 60857 Amendment 2 Figure 23, and IEC 60856 Amendment 2 Figure 25 (the high-pass \(t_1\) = 75 µs, the shelf \(t_2\) = 5 µs, \(t_3\) = 318 ns) equals IEC 60857 Amendment 2 Figure 24. PAL's figure numbers are NTSC's plus one. So \(H_E\), its modes, the `efm_signal_shaper` keys, their defaults and their tolerances are the same on PAL; on PAL the validator cites IEC 60856 Amendment 2 Figure 25 and §13.1.2.

Only the event grid differs: the modelling-rate samples are at PAL's \(F_m = 6 \times 4f_{sc}\) = 106 406 850 Hz, so \(F_m/f_{bit} = 709\,379/28\,812\) (NTSC 75 000/3773; see [EFM input](efm-input.md#numerical-settings)). A PAL frame is 4 256 274 modelling-rate samples. On a PAL disc with EFM the analogue subcarriers are not recorded (IEC 60856 Amendment 2 §13.4), and the band between the EFM and the video carrier carries nothing else ([Signal combination](signal-combination.md#the-level-with-efm-pal) draws the low band).

### The equations

The three filters multiply (IEC 60857 Amendment 2 Figure 22 chains them and Figure 24 gives the high-pass and shelf formulas; on PAL, IEC 60856 Amendment 2 Figures 23 and 25); they are linear, so their order does not matter:

\[
H_E(s) = H_{LP}\!\left(s\cdot\frac{1.75\ \text{MHz}}{F_c}\right)\cdot\frac{s\,t_1}{1 + s\,t_1}\cdot\frac{1 + s\,t_3}{1 + s\,t_2}
\]

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(H_{LP}\) | The Figure 23 network | 0 dB in its passband | IEC 60857 Amendment 2 Figure 23, §13.1.2; IEC 60856 Amendment 2 Figure 24, §13.1.2 |
| — | Frequency of the network's \(\omega = 1\) | 1.7302 MHz | Derived: puts the whole network's −3 dB at 1.75 MHz (§13.1.2) |
| \(F_c\) | Low-pass cutoff (`low_pass_cutoff_mhz`) | 1.75 MHz (1.7497–1.7578 in tolerance), both standards | Amendment 2 §13.1.2 of each standard; the tolerance Derived above |
| \(t_1\) | High-pass time constant | 75 µs ± 5 µs, both standards | IEC 60857 Amendment 2 Figure 24; IEC 60856 Amendment 2 Figure 25 |
| \(t_2\), \(t_3\) | Shelf pole and zero | 5 µs ± 0.1 µs, 318 ns ± 6 ns, both standards | IEC 60857 Amendment 2 Figure 24; IEC 60856 Amendment 2 Figure 25 |

\(H_E\) has 23 poles, all simple, and falls as \(1/f\), so it is exactly a sum \(\sum_i r_i/(s - p_i)\). The NRZ is constant between transitions, so each term is followed exactly from one event (a transition or a modelling-rate sample) to the next (Derived: the exact solution of \(z_i' = p_i z_i + u\) for a constant \(u\)):

\[
z_i(t + \Delta) = e^{p_i\Delta}\,z_i(t) + u\,\frac{e^{p_i\Delta} - 1}{p_i}, \qquad e = \sum_i r_i z_i
\]

so \(e\) is continuous and its slope jumps by \(g\,\Delta u\) at each transition, \(g = \sum_i r_i = 14\,500.7\ \text{s}^{-1}\) at the nominal settings (Derived from the residues). On digital silence \(e\) peaks at 0.359, with an rms of 0.130 (computed on the reference digital-silence stream, 60 NTSC frames from the pinned videosynth, `ntsc_efm_digital_silence_videosynth.yaml`; the same to three digits on PAL's, `pal_efm_digital_silence_videosynth.yaml`).

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(p_i\), \(r_i\) | The poles of \(H_E\) and their residues | 13 modes: one per real pole or conjugate pair | Derived from the factors above |
| \(z_i\) | Mode \(i\)'s state | 0 at rest | Model choice (Start, below) |
| \(u\) | The NRZ level over the step | ±1, or 0 | [EFM input](efm-input.md) |

### Numerical settings

| Setting | Value | Why |
|---------|-------|-----|
| Modes | Poles of the ladder and bridged-T by the Aberth–Ehrlich iteration, residues by a 64-point contour | Model choice. The sum reproduces the filters to \(10^{-12}\); rounding in \(e\) about \(10^{-14}\) |
| All-pass sections | Each taken as exactly constant-resistance, from its series coil and bridge | Model choice. Figure 23's four-digit values make the drawn sections all-pass only to about \(10^{-4}\); the model differs from the drawn network by at most \(7 \times 10^{-5}\) in \(H\) (−83 dB) from 0.1 to 6 MHz |
| Coincident poles | A time constant within 0.1 % of another pole of the filters is refused | Model choice. The residues would lose accuracy there |
| Start | At rest 40 slowest time constants (3 ms) before the run, from the EFM before its first frame | Model choice. The start's transient has decayed by \(e^{-40}\) (\(4 \times 10^{-18}\)), so a run that starts mid-disc has the signal a longer run would have |

## Settings

| Block | Keys |
|-------|------|
| [`efm_signal_shaper`](../reference/project-file.md#efm_signal_shaper) | `high_pass_t1_us` (70–80 in tolerance), `pre_emphasis_t2_us` (4.9–5.1), `pre_emphasis_t3_ns` (312–324), `low_pass_cutoff_mhz` (1.7497–1.7578); the same on both standards |

The EFM's level on the disc is set by [Signal combination](signal-combination.md#the-levels-with-efm-ntsc) ([on PAL](signal-combination.md#the-level-with-efm-pal)), from each standard's reference stream through the nominal filters; a filter key changed from its default also changes the recorded EFM level slightly.

## Checking it

The `efm_signal_shaper` [diagnostic tap](../reference/diagnostic-taps.md) writes the filtered EFM \(e\).

## Technical detail

[E2 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/e02-efm-signal-shaper.md){target="_blank"}: the Figure 23 netlist, its check against §13.1.2, the partial fractions and the exact propagation.
