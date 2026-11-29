# Signal Combination

Step 12 of 20 · Mastering signal processing · previous: [EFM signal shaping](efm-signal-shaping.md) · next: [Recording limiter](recording-limiter.md)

## In real mastering

On a disc with sound, the two analogue audio subcarriers, and on later discs the EFM digital audio, are added to the video carrier by **symmetrical double-edge pulse-width modulation** (IEC 60857 §7.2.1; Amendment 2 §13.1.5). They do not add to the carrier like a mixer. Instead they shift its zero crossings, moving each rising and falling crossing of a cycle by equal amounts in opposite directions. That changes the ratio of pit length to land length (the duty cycle) and leaves the pit spacing, which carries the video, untouched. The recorder adds the video carrier, the two subcarriers from [Audio FM modulation](audio-fm-modulation.md) and the filtered EFM from [EFM signal shaping](efm-signal-shaping.md) before its limiter (Amendment 2 Figure 22). Each subcarrier is recorded 26 dB below the carrier (§7.2.2); on a disc with EFM they are 4 dB lower (§13.4), and the EFM is 27 dB below the carrier (§13.1.5).

## What ld-creator does

The [recording limiter](recording-limiter.md) places each pit edge where the carrier crosses a **slice level** \(s\), which travels with the carrier phase from the [FM modulator](fm-modulation.md). This step sets it:

- **Video only** (no `input.audio_pair`, no `input.efm_path`): \(s\) is exactly zero, and the step passes the carrier through unchanged, so the pits occupy half of the track. The RF is byte-identical to a project without any audio keys.
- **With analogue audio** (`input.audio_pair` set): the slice level is the sum of the two subcarriers, scaled so that each lies −26 dB below the carrier in the spectrum of the cut pits (§7.2.2), or −30 dB on a disc with EFM (Amendment 2 §13.4).
- **With EFM** (`input.efm_path` set): the filtered EFM is added, scaled so that it lies −27 dB below the carrier in Figure 25's measurement during digital silence (Amendment 2 §13.1.5).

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

\(G\) is the EFM's gain through the arcsin, taken as its projection on \(a_E e\). On the cut pits of the reference stream, with silent audio and an unmodulated carrier, the EFM reads −27.016 dB and each subcarrier −30.0006 dB. With digital silence and silent audio \(|s|\) stays below 0.78, a duty cycle between 0.21 and 0.79. Programme EFM peaks higher than silence: on the round-trip programme at the IEC levels \(|s|\) reaches 0.988. Some settings inside their IEC tolerances raise those peaks to the carrier's peak: on that programme `efm_level_db` −26 vanishes 131 pits and lands in 11 s, `analogue_level_db` −29 with EFM three, and `efm_signal_shaper.pre_emphasis_t2_us` 4.9 one, as a real recorder would cut them.

### Numerical settings

| Setting | Value | Why |
|---------|-------|-----|
| \(a_A\) solver | False position (Illinois) on \(0 < a \le 0.4995\); expectations by the 512 × 512 periodic trapezoidal rule | Exact to rounding for these smooth periodic functions |
| Levels with EFM | \(a_A\) and \(a_E\) by false position in turn until neither moves; the phases by a 64 × 64 rule, \(|e|\) by 64 equal-probability bins of the reference | Both levels returned to \(10^{-9}\) dB; the bins reproduce \(E[e^2]\) exactly |
| Calibration limit | The amplitudes are solved where \(\lvert s\rvert\) stays below 0.999 on digital silence | The level equations above hold while no pit or land vanishes. Without EFM this allows up to −9.25 dB, above the key's range. It does not limit the slice level of the programme: where programme EFM reaches the carrier's peak, the [recording limiter](recording-limiter.md#past-the-carriers-peak) cuts the vanished pit or land |

## Settings

| Block | Keys |
|-------|------|
| [`recording_signal_combiner`](../reference/project-file.md#recording_signal_combiner) | `analogue_level_db` (with audio; −26 ± 1, or −30 ± 1 with EFM), `efm_level_db` (with EFM; −27 ± 1) |

The audio and EFM inputs are named in `input.audio_pair` and `input.efm_path`; their stages have their own pages and blocks, from [Audio input](audio-input.md) to [EFM signal shaping](efm-signal-shaping.md). `--validate` solves the levels; a pair of levels that would need \(|s| \ge 0.999\) on digital silence is an error. Every key is described in the [project file reference](../reference/project-file.md).

## Checking it

The `recording_signal_combiner` [diagnostic tap](../reference/diagnostic-taps.md) writes the slice level \(s\). A [carrier diagnostic](../user-manual/carrier-diagnostic.md) run renders \(\cos\varphi - s\), the sum before the limiter.

## Technical detail

[S6 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s06-recording-signal-combiner.md){target="_blank"}: the slice level, the recorded waveform's lines, and the levels with and without EFM.
