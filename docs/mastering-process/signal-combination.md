# Signal Combination

Step 12 of 20 · Mastering signal processing · previous: [EFM signal shaping](efm-signal-shaping.md) · next: [Recording limiter](recording-limiter.md)

## In real mastering

On a disc with sound, the two analogue audio subcarriers, and on later discs the EFM digital audio, are added to the video carrier by **symmetrical double-edge pulse-width modulation** (IEC 60857 §7.2.1, IEC 60856 §7.2.1; Amendment 2 §13.1.5). They do not add to the carrier like a mixer. Instead they shift its zero crossings, moving each rising and falling crossing of a cycle by equal amounts in opposite directions. That changes the ratio of pit length to land length (the duty cycle) and leaves the pit spacing, which carries the video, untouched. The recorder adds the video carrier, the two subcarriers from [Audio FM modulation](audio-fm-modulation.md) and the filtered EFM from [EFM signal shaping](efm-signal-shaping.md) before its limiter (IEC 60857 Amendment 2 Figure 22; IEC 60856 Amendment 2 Figure 23, which has no audio branches). Each subcarrier is recorded 26 dB below the carrier (§7.2.2); on an NTSC disc with EFM they are 4 dB lower (IEC 60857 Amendment 2 §13.4), and the EFM is 27 dB below the carrier (§13.1.5). On PAL the subcarriers are also 26 dB below the carrier (IEC 60856 §7.2.2) and the EFM also 27 dB below it (IEC 60856 Amendment 2 §13.1.5), but a PAL disc carries the subcarriers or the EFM, never both: with EFM "the analogue audio subcarriers shall not be recorded" (IEC 60856 Amendment 2 §13.4).

## What ld-creator does

The [recording limiter](recording-limiter.md) places each pit edge where the carrier crosses a **slice level** \(s\), which travels with the carrier phase from the [FM modulator](fm-modulation.md). This step sets it:

- **Video only** (no `input.audio_pair`, no `input.efm_path`): \(s\) is exactly zero, and the step passes the carrier through unchanged, so the pits occupy half of the track. The RF is byte-identical to a project without any audio keys.
- **With analogue audio** (`input.audio_pair` set): the slice level is the sum of the two subcarriers, scaled so that each lies −26 dB below the carrier in the spectrum of the cut pits (IEC 60857 §7.2.2; IEC 60856 §7.2.2 on PAL), or −30 dB on an NTSC disc with EFM (IEC 60857 Amendment 2 §13.4).
- **With EFM** (`input.efm_path` set): the filtered EFM is added, scaled so that it lies −27 dB below the carrier during digital silence, in the measurement of IEC 60857 Amendment 2 Figure 25 (IEC 60856 Amendment 2 Figure 26 on PAL; §13.1.5 of each).

On PAL the slice level is zero, the two subcarriers, or the filtered EFM alone: a PAL project that names both `input.audio_pair` and `input.efm_path` is a validation error before the run, which `allow_out_of_tolerance` cannot waive (IEC 60856 Amendment 2 §13.4; see [Troubleshooting](../misc/troubleshooting.md#analogue-audio-and-efm)).

```mermaid
flowchart LR
    A4["Audio FM modulation<br/>θ_I, θ_II"] --> S6["Signal combination<br/>s = −a_A(cos θ_I + cos θ_II) − a_E·e"]
    E2["EFM signal shaping<br/>e"] --> S6
    V[Carrier phase φ] --> S7
    S6 --> S7["Recording limiter<br/>cos φ = s"]
```

The audio and EFM stages run inside this step, in step with the video: each block of the carrier pulls the subcarrier phases and the filtered EFM for its own samples, which pulls the WAV samples and t-values those need.

![A slice level moves both edges of each pit](images/pulse-width-modulation.svg)

### The slice level

The recorder cuts a pit where the sum before its limiter is positive (IEC 60857 Amendment 2 Figure 22, IEC 60856 Amendment 2 Figure 23), \(\cos\varphi + a_A(\cos\theta_I + \cos\theta_{II}) + a_E\,e > 0\), so the slice level and its slope are (Derived)

\[
s = -a_A\bigl(\cos\theta_I + \cos\theta_{II}\bigr) - a_E\,e, \qquad s' = a_A\bigl(\theta_I'\sin\theta_I + \theta_{II}'\sin\theta_{II}\bigr) - a_E\,e'
\]

A term is absent when its input is not named; on PAL at most one of the two terms is present. The video carrier is taken as a sinusoid before the limiter (Model choice: no document gives the modulator's waveform, and [FM modulation](fm-modulation.md) already models \(\cos\varphi\)); a triangle carrier would make the baseband below exactly linear in \(s\).

The limiter cuts a pit while \(\cos\varphi > s\), so within each carrier cycle the pit spans \(-\arccos s < \varphi < \arccos s\), a fraction

\[
d = \frac{\arccos s}{\pi}
\]

of the cycle. With \(s = 0\), \(d = \tfrac{1}{2}\) exactly. A varying \(s\) moves the two edges of a pit by equal amounts in opposite directions, which is the symmetrical double-edge pulse-width modulation of IEC 60857 §7.2.1 and IEC 60856 §7.2.1.

The cut waveform is \(b = +1\) on a pit and −1 on land. From its Fourier series in \(\varphi\) (Derived in the S6 developer note; exact, because the pit condition depends only on the present \(\varphi\) and \(s\)), its baseband part is \(-(2/\pi)\arcsin s\), which is the recorded audio, and its carrier line is \((4/\pi)\sqrt{1 - s^2}\cos\varphi\). The level of the subcarriers is the ratio of their line to the carrier line in that spectrum, with silent audio. §7.2.2's "in the recorded frequency spectrum" is read as the spectrum of the cut pits, before any readout, with the carrier line measured in the same spectrum (Model choice). The recorders' own descriptions support it: the signals are added at about one tenth of the carrier before the limiter, 6 dB higher than on the disc (Philips Technical Review 33 (1973) p. 182; US 4 683 502 (Pioneer); Isailović, *Videodisc Systems* (1987) p. 236), and Bouwhuis et al., *Principles of Optical Disc Systems* (1985) p. 233 gives the subcarriers "−26 dB below the unmodulated video carrier". The level is then (Derived)

\[
L_A = 20\log_{10}\frac{\beta_1(a_A)}{2\,E\bigl[\sqrt{1 - s^2}\bigr]}, \qquad \beta_1(a) = 2\,E\bigl[\arcsin\bigl(a(\cos\theta_I + \cos\theta_{II})\bigr)\cos\theta_I\bigr]
\]

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(L_A\) | Level of each subcarrier against the carrier | −26 dB ± 1 dB, both standards | IEC 60857 §7.2.2; IEC 60856 §7.2.2 |
| \(a_A\) | Subcarrier amplitude that gives \(L_A\) | 0.099367 at −26 dB, both standards; 0.063025 at −30 dB | Derived: solved from the equation above, which holds no frequency, so the PAL value is the NTSC one |
| \(E[\cdot]\) | Average over the two subcarrier phases, independent and uniform | — | Model choice: their frequencies are incommensurate; the check below confirms it to \(10^{-4}\) dB |

To first order (\(\arcsin x \approx x\)) \(a_A = 2\cdot 10^{L_A/20} = 0.100237\), which would give −25.923 dB by the equation above. The exact amplitude is solved instead. A check on a synthetic pit train, whose edges were solved to \(10^{-22}\) s and whose lines were integrated exactly, gives −26.0000 dB.

### On PAL

The slice level with analogue audio is

\[
s = -a_A\bigl(\cos\theta_I + \cos\theta_{II}\bigr)
\]

with the PAL subcarriers from [Audio FM modulation](audio-fm-modulation.md), and \(\lvert s\rvert \le 2a_A = 0.20\). With EFM it is \(s = -a_E\,e\) alone ([The level with EFM (PAL)](#the-level-with-efm-pal)). The level equation \(L_A = 20\log_{10}\bigl(\beta_1(a_A)/(2E[\sqrt{1 - s^2}])\bigr)\) holds no frequency: it needs only that the two subcarrier phases are uniform and independent over the measurement, which holds on PAL too (S6 developer note). So the same \(a_A\) = 0.099367 gives −26 dB on both standards (Derived), and run setup solves it the same way.

The check is made on the pit pattern the model itself cuts: [Audio FM modulation](audio-fm-modulation.md) on silent audio, this step at the solved \(a_A\), and the [recording limiter](recording-limiter.md) cutting the unmodulated carrier at blanking, 7.1 MHz, with the lines integrated exactly from its edges over 20 lines. Each subcarrier reads −26.000000 dB, and \(2f_I - f_{II}\) −84.04 dB. The other lines come from the S6 developer note's independent pit-train calculation at the same frequencies, re the carrier line (\(f_c\) is the carrier):

| Line | Frequency on PAL | Level |
|------|------------------|-------|
| \(f_I\), \(f_{II}\) | 0.683594, 1.066406 MHz | −26.000000 dB |
| \(2f_I - f_{II}\), \(2f_{II} - f_I\) | 0.300781, 1.449219 MHz | −84.04 dB |
| \(f_c \pm 2f_I\) | 5.7328, 8.4672 MHz | −58.04 dB |
| \(f_c \pm (f_I + f_{II})\), \(f_c \pm (f_{II} - f_I)\) | 5.3500, 8.8500, 6.7172, 7.4828 MHz | −52.04 dB |
| \(2f_c \pm f_I\) | 13.5164, 14.8836 MHz | −26.13 dB |

These are the NTSC levels at PAL frequencies. The [audio FM modulation](audio-fm-modulation.md) page draws the low band.

### The levels with EFM (NTSC)

Amendment 2 Figure 25 reads the EFM level on a spectrum analyser with a 30 kHz resolution bandwidth, at 400–500 kHz, during digital silence, against the carrier line. ld-creator reads it the same way on the cut pits, through a Gaussian 30 kHz filter with an rms detector, at the peak over 400–500 kHz. Figure 25 does not state the detector, so rms is a Model choice: a peak or quasi-peak detector would read 2.2–2.5 dB higher on digital silence and so record the EFM that much lower (S6 developer note). Immink, Hoogendijk & Kahlman (1983) p. 547 give the EFM as "approximately −22 dB" with no detector, which lies nearer the rms reading. The EFM also lowers the carrier line and raises the subcarriers' gain through the arcsin, so \(a_A\) and \(a_E\) are solved together, from statistics of a reference digital-silence stream (60 NTSC frames of a silent pair recorded as EFM audio by the pinned videosynth, `ntsc_efm_digital_silence_videosynth.yaml`). They are fixed from that stream, not recomputed per run (Model choice: §13.1.5 defines the level during digital silence, and programme EFM is then recorded at that gain). The equations (Derived in the S6 developer note) use \(P_{RBW}\), the power of \(e\) in the analyser's bandwidth, and the distribution of \(|e|\). With \(x = a_A(\cos\theta_I + \cos\theta_{II}) + a_E e\):

\[
L_A = 20\log_{10}\frac{\beta_1}{2C}, \qquad L_E = 20\log_{10}\frac{a_E\,G\,\sqrt{P_{RBW}/2}}{C}, \qquad C = E\bigl[\sqrt{1 - x^2}\bigr], \qquad G = \frac{E\bigl[a_E e\,\arcsin x\bigr]}{E\bigl[(a_E e)^2\bigr]}
\]

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(L_E\) | EFM level against the carrier, during digital silence | −27 dB ± 1 dB | Amendment 2 §13.1.5, Figure 25 |
| \(L_A\) | Subcarrier level on a disc with EFM | −30 dB ± 1 dB | Amendment 2 §13.4 |
| \(P_{RBW}\) | Power of \(e\) in a 30 kHz Gaussian bandwidth, at its peak over 400–500 kHz (446 kHz) | \(1.052320 \times 10^{-3}\) | Derived from the reference stream through the nominal [EFM signal shaping](efm-signal-shaping.md) filters |
| \(\lvert e\rvert\) | The reference's distribution of \(\lvert e\rvert\) | 64 equal-probability bins (peak 0.359, rms 0.130) | Derived from the reference stream |
| \(G\) | The EFM's gain through the arcsin | — | Model choice: the projection on \(a_E e\); it agrees with an exact time-domain computation to 0.006 dB |
| \(a_A\), \(a_E\) | The amplitudes that give \(L_A\) and \(L_E\) | 0.059260 and 1.836891 at −30 and −27 dB; \(a_E\) = 1.843791 at −27 dB with no analogue audio | Derived: solved from the equations above |

\(G\) is the EFM's gain through the arcsin, taken as its projection on \(a_E e\). On the cut pits of the reference stream, with silent audio and an unmodulated carrier, the EFM reads −27.016 dB and each subcarrier −30.0006 dB. With digital silence and silent audio \(|s| \le 2a_A + a_E \max|e| = 0.78\), a duty cycle \(d\) between 0.21 and 0.79. Programme EFM peaks higher than silence: on the 11 s round-trip programme (`ntsc_audio_efm_round_trip_videosynth.yaml`) at the IEC levels \(|s|\) reaches 0.988. Some settings inside their IEC tolerances raise those peaks to the carrier's peak: on that programme `efm_level_db` −26 vanishes 131 pits and lands in 11 s, `analogue_level_db` −29 with EFM three, and `efm_signal_shaper.pre_emphasis_t2_us` 4.9 one, as a real recorder would cut them.

### The level with EFM (PAL)

On a PAL disc with EFM the analogue audio subcarriers are not recorded (IEC 60856 Amendment 2 §13.4), so the slice level is the filtered EFM alone. §13.4 also asks for programme status code mode 2 (0010, Appendix C) on such a disc; the code is in the CVBS input's VBI, written by videosynth, and ld-creator neither decodes nor checks it.

\[
s = -a_E\,e
\]

The EFM is recorded at −27 ± 1 dB "during digital silence" (IEC 60856 Amendment 2 §13.1.5), measured as Figure 26 shows: 400–500 kHz, a 30 kHz resolution and video bandwidth, against the unmodulated main carrier. Figure 26 is NTSC's Figure 25, so ld-creator reads it the same way, and the level equations of [The levels with EFM (NTSC)](#the-levels-with-efm-ntsc) apply with \(a_A = 0\), that is \(x = a_E e\). The statistics come from PAL's own digital-silence reference stream: 60 PAL frames of silent pair 0 recorded as EFM audio by the pinned videosynth (`pal_efm_digital_silence_videosynth.yaml`, 2 040 319 t-values), through the nominal [EFM signal shaping](efm-signal-shaping.md) filters. NTSC's \(a_E\) would put the PAL EFM at −26.958 dB, so PAL has its own.

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(L_E\) | EFM level against the carrier, during digital silence | −27 dB ± 1 dB | IEC 60856 Amendment 2 §13.1.5, Figure 26 |
| \(P_{RBW}\) | Power of \(e\) in a 30 kHz Gaussian bandwidth, at its peak over 400–500 kHz (446 kHz) | \(1.062501 \times 10^{-3}\) | Derived from the PAL reference stream through the nominal filters |
| \(\lvert e\rvert\) | The reference's distribution of \(\lvert e\rvert\) | 64 equal-probability bins (peak 0.359, rms 0.130) | Derived from the PAL reference stream |
| \(a_E\) | The EFM gain that gives \(L_E\) | 1.835808 at −27 dB | Derived: solved from the equations above with \(a_A = 0\) |

A PAL run with EFM logs `Slice level: subcarrier amplitude 0.000000, EFM gain 1.835808`. The check is made on the pit pattern the model itself cuts from the reference stream: [EFM signal shaping](efm-signal-shaping.md), this step at the solved \(a_E\), and the [recording limiter](recording-limiter.md) cutting the unmodulated carrier at blanking, 7.1 MHz. Read as Figure 26 shows, the EFM is at −27.015 dB at 446 kHz. At the subcarrier frequencies, 0.684 and 1.066 MHz, there is nothing but the EFM's own spectrum, −81.5 dB and −114.8 dB re the carrier. On digital silence \(\lvert s\rvert \le a_E \max\lvert e\rvert = 1.8358 \times 0.3593 = 0.66\), a duty cycle \(d\) between 0.27 and 0.73; the calibration limit allows at most −19.44 dB of EFM on PAL.

![The low band on a PAL disc with EFM: the EFM filter response below the PAL video carrier's band of 6.76 to 7.9 MHz, with dashed lines at 0.684 and 1.066 MHz where the analogue audio subcarriers would be but are not recorded](images/low-band-pal-efm.svg)

### Numerical settings

| Setting | Value | Why |
|---------|-------|-----|
| \(a_A\) solver | False position (Illinois) on \(0 < a \le 0.4995\), to \(10^{-14} a\); expectations by the 512 × 512 periodic trapezoidal rule | Model choice. Exact to rounding for these smooth periodic functions |
| PAL level check | The cut pit pattern over 20 lines, a common period of the carrier at blanking and both subcarriers (9088, 875 and 1365 cycles), its lines integrated exactly from the edges | Model choice. A whole common period leaves no leakage between the lines; the subcarriers come back within \(10^{-4}\) dB of −26 dB. The same \(a_A\) solver serves both standards |
| Levels with EFM | NTSC: \(a_A\) and \(a_E\) by false position in turn until neither moves; the phases by a 64 × 64 rule, \(|e|\) by 64 equal-probability bins of the reference | Model choice. Both levels returned to \(10^{-9}\) dB; the bins reproduce \(E[e^2]\) exactly and \(E[e^4]\) to 0.2 %. On PAL \(a_A = 0\): only \(a_E\) is solved, over the PAL reference's bins, and the phases do not enter |
| Calibration limit | The amplitudes are solved where \(\lvert s\rvert\) stays below 0.999 on digital silence, taken as \(2a_A + a_E\,\lvert e\rvert_{64} < 0.999\) with \(\lvert e\rvert_{64}\) the largest of the reference's 64 bins (0.284312 on NTSC, 0.283984 on PAL), not its peak | Model choice. The level equations above hold while no pit or land vanishes, and they see \(\lvert e\rvert\) only through the bins; 0.4995 is the \(a_A\) at which \(2a_A\) reaches 0.999. With EFM alone it allows at most −19.50 dB on NTSC and −19.44 dB on PAL (\(a_E \le 0.999/0.283984 = 3.5178\)). Without EFM this allows up to −9.25 dB, above the key's range. It does not limit the slice level of the programme: where programme EFM reaches the carrier's peak, the [recording limiter](recording-limiter.md#past-the-carriers-peak) cuts the vanished pit or land |

## Settings

| Block | Keys |
|-------|------|
| [`recording_signal_combiner`](../reference/project-file.md#recording_signal_combiner) | `analogue_level_db` (with audio; −26 ± 1, or −30 ± 1 with EFM on NTSC; always −26 ± 1 on PAL, where it never applies with EFM), `efm_level_db` (with EFM, both standards; −27 ± 1) |

On NTSC a run with any EFM input, audio or data, uses the −30 dB default for the whole run, its gaps included (Model choice: Amendment 2 §13.4 sets the level for a disc with EFM).

The audio and EFM inputs are named in `input.audio_pair` and `input.efm_path`; their stages have their own pages and blocks, from [Audio input](audio-input.md) to [EFM signal shaping](efm-signal-shaping.md). `--validate` solves the levels; a pair of levels that would need \(|s| \ge 0.999\) on digital silence (on the reference's bins, *Numerical settings*) is an error. Every key is described in the [project file reference](../reference/project-file.md).

## Checking it

The `recording_signal_combiner` [diagnostic tap](../reference/diagnostic-taps.md) writes the slice level \(s\). A [carrier diagnostic](../user-manual/carrier-diagnostic.md) run renders \(\cos\varphi - s\), the sum before the limiter.

## Technical detail

[S6 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s06-recording-signal-combiner.md){target="_blank"}: the slice level, the recorded waveform's lines, and the levels with and without EFM.
