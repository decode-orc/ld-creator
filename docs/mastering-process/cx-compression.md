# CX Compression

Step 7 of 20 · Analogue audio · previous: [Audio input](audio-input.md) · next: [Audio pre-emphasis](audio-pre-emphasis.md)

!!! warning "Off by default"
    CX is the programme maker's option (IEC 60857 §8.4; IEC 60856 §8.4 on PAL). Without `audio_compressor: {enabled: true}` this step passes the audio through unchanged.

## In real mastering

The programme maker may compress the sound with the **CX** noise-reduction system (IEC 60857 §8.4, Appendix B), developed by CBS. A CX encoder raises quiet passages and lowers loud ones, halving the programme's range in decibels above a threshold, so that quiet sound sits further above the disc's noise. A decoding player expands it again; a player without a decoder plays the compressed sound, which Appendix B calls "completely satisfactory". The disc's programme status code says whether CX is on (Appendix C). IEC 60856 §8.4 and its Appendix B give PAL the same system, in the same words.

## What ld-creator does

With `audio_compressor.enabled` set, the two channels are compressed before pre-emphasis, as a CX encoder would.

The model is the same on NTSC and PAL. IEC 60856 §8.4 and Appendix B are IEC 60857's value for value: the same time constants, thresholds and tolerances, and the same Figures B1, B2 and B3. IEC 60856 Amendment 2 replaces Figure B3 with the same drawings relabelled, still with one complete control path per channel in bilingual mode. So every equation, constant and Model choice on this page, and the static curve below, holds for both standards; ld-creator has one set of CX constants and checks that each of IEC 60856's equals it.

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
- **Rectifier and knee.** The high-passed output is rectified. Below a fixed level, the *knee*, the rectifier holds that level instead. So quiet sound gets a fixed gain of \(1/V_K = 12.5\), +21.94 dB, rather than ever more, which is the linear part of Figure B1.
- **Fast block.** A detector that follows the rectified signal up in about 1 ms and down in about 10 ms.
- **Common capacitor.** It holds the slow part of the control voltage. Three paths charge it from the fast block: an integrator (2 s) that always conducts and sets the steady level; a slow-attack path (30 ms) for rises; and a slow-release path (200 ms) for falls. The slow paths conduct only when the fast block and the capacitor differ by more than a threshold, so small changes settle on the 2 s integrator and large ones on 30 or 200 ms.
- **Attack compensator.** On a sudden rise the capacitor is still slow, so this path adds the fast block's rapid rise directly, and lets it decay away with 30 ms as the capacitor catches up.
- **Adder.** \(V_c\) is the capacitor's voltage plus the compensator's.

In steady state \(V_c\) follows the output's level, so the output's level squared follows the input's: 2:1 in decibels above the knee, with no logarithm anywhere.

![The CX static curve at 1 kHz and 100 Hz against Figure B1](images/cx-static-curve.svg)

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

**What it gives.** At 1 kHz after 12 s: 0 dB in gives −0.002 dB out, −20 dB gives −10.02 dB, −40 dB gives −20.23 dB, and below the knee the gain is +21.94 dB exactly (Figure B1: 2:1 above the threshold at 8 kHz output, linear below). These are the model's own results from the equations below, not fitted to the figure. Near the knee the model is up to 0.43 dB softer than the figure's sharp corner, because a tone just above the knee spends part of each cycle below the rectifier's floor. That is within the curve's ±5 % (Appendix B) plus the half-width of the figure's drawn line, 0.22 dB (measured on the standard's scan of Figure B1 in the A2 developer note); a floor placed later in the control path would give the sharp corner, but the patent puts it on the rectifier. Low frequencies are compressed less: −20 dB at 100 Hz comes out at −3.5 dB. The figure is drawn by a second model, written in Python from the developer note alone, which agrees with ld-creator to 0.001 dB at every one of these points.

**Start and transients.** The compressor starts at rest, at the knee (a gain of 12.5, +21.94 dB), at the first sample of the WAV, and runs over the whole programme before the run, so a run that starts mid-programme records what a longer run would. No document gives the encoder's state at the start of a programme, so this is a Model choice: silence before the programme. A loud start after silence overshoots, because the gain falls only as fast as the control path reacts: from rest, a 1 kHz tone stepping to 0 dB peaks at 4.4 times full scale at its onset. The §8.1 scan of [Audio FM modulation](audio-fm-modulation.md) judges the compressed programme, so such a programme is refused unless allowed; CX programmes are mastered with that in mind. The 2 s integrator makes small level changes settle slowly: a 1 kHz tone at −30 dB is at −13.6 dB after one second and −15 dB once settled.

### The equations

In order: the output is the input divided by the control voltage; the control path high-passes the output, rectifies it with the knee as a floor, smooths it in the fast block, and charges the common capacitor and the compensator from that. Each block is the first-order response that Appendix B, B2 1)–7) and Figure B2's detail control path give it (IEC 60857 and IEC 60856 alike), with the points Appendix B leaves open taken from US 4 376 916 (the table above).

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

Voltages are in units of the steady control voltage of a 1 kHz tone at 100 % modulation, Figure B1's 0 dB; \((u)^+ = \max(u, 0)\). \(P\) is the high-pass's internal state, \(F\) the fast block's output, \(C\) the common capacitor's voltage and \(L\) the compensator's. In stereo, \(h\) is the larger of the two channels' \(\lvert h\rvert\), and both channels are divided by the one \(V_c\).

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(V_c\), \(y\), \(x\) | Voltages, in units of the 0 dB reference: \(x = \pm 1\) is full scale, 100 % modulation at 1 kHz | 0 dB = 1 | Figure B1; full scale as 100 % modulation is a Model choice ([Audio input](audio-input.md)) |
| \(\tau_h\) | High-pass, first order (6 dB/octave) | \(1/(2\pi\cdot 500\ \text{Hz})\), ± 5 % | Appendix B, B2 1) |
| \(V_K\) | Knee: the rectifier's floor, where the curve turns from 2:1 to linear | 0.08 (8 kHz of 100 kHz) | Figure B1; a floor per US 4 376 916 |
| \(k\) | Rectifier scale, making a 1 kHz tone at 0 dB pass at unity gain | \(1/0.786201\) | Derived: \(1/\text{mean}(F)\) for that tone (below) |
| \(\tau_{fa}\), \(\tau_{fr}\) | Fast attack and release | 1 ms, 10 ms ± 5 % | B2 3) |
| \(\tau_{sa}\), \(\tau_{sr}\), \(\tau_i\) | Slow attack, slow release, integrator, on the common capacitor | 30 ms, 200 ms, 2 s ± 5 % | B2 4) |
| \(\theta_s\) | Threshold of the slow paths, which act on the difference beyond it | \(0.26\,V_{CR} = 0.104\) ± 10 % | B2 5); "beyond it" per US 4 376 916 |
| \(\tau_{ac}\), \(\theta_a\) | Attack compensator: a 30 ms high-pass of \(F\), active beyond its threshold | 30 ms ± 5 %, \(0.52\,V_{CR} = 0.208\) ± 10 % | B2 6); applying the threshold after the high-pass is a Model choice, following US 4 376 916 (see the note above) |
| \(V_{CR}\) | Steady control voltage at ±40 kHz | 0.4 | B2 5) |
| — | Stereo: one control path for both channels, driven by the larger rectified channel; bilingual: one path per channel | — | Figures B2 and B3 (IEC 60857 and IEC 60856 Amendment 2 Figure B.3); the larger of the two per US 4 376 916 |

Every value in this table is the same on PAL: IEC 60856 Appendix B, B2 1)–7) and Figures B1–B3 give the same numbers as IEC 60857's (A2 developer note, PAL).

\(k\) is the one number no document gives; it is derived. Appendix B defines its voltages relative to the control voltage, not in volts, so the rectifier's scale is fixed by requiring Figure B1's 0 dB point: ld-creator runs a 1 kHz tone at full scale through the high-pass and fast block until they settle, and takes \(k\) so the control voltage is then exactly 1. Every other point of the curve follows from the model.

The diodes, buffers and multiplier are ideal (Model choice: US 4 376 916 builds them from operational amplifiers, and no document gives their departures). The Appendix B constants are fixed at their nominal values; their tolerances are the encoder maker's and are not keys.

### Numerical settings

All of them are on the 48 kHz grid of the WAV, which is the same on NTSC and PAL, so they apply to both standards unchanged.

| Setting | Value | Why |
|---------|-------|-----|
| Start | At rest at WAV sample 0: \(F = C = L = V_K\), \(P = 0\) | Model choice (above): the output does not depend on which frames a run covers |
| Grid | The control path is stepped 8 times per 48 kHz sample, each state by the exact solution of its linear equation with its input held over the step, and the output \(y\) from the control at the step's start; \(x\) between samples by the [audio pre-emphasis](audio-pre-emphasis.md)'s kernel \(\kappa\) | Model choice. Within 1.2 % of the continuous system at the worst transient tested (a 1 kHz burst from −40 to 0 dB), 0.001 dB in steady state; every time constant exact for a held input. 8 steps keep the stiff first millisecond of a large step within Appendix B's ±5 % |
| Output | The 48 kHz samples of \(y\), rounded to the nearest \(2^{-23}\) of full scale; never clipped | Model choice. \(V_c\) varies slowly except during attacks, so \(y\)'s band exceeds the input's 24 kHz only by \(V_c\)'s own bandwidth, and that part aliases. The pre-emphasis's exact integral needs whole codes; the rounding is at most \(2^{-24}\) (−144 dB) |
| Calibration of \(k\) | 0.3 s of the tone, then the mean of \(F\) over one period | Model choice: 0.3 s is 30 of the slowest time constants involved (10 ms), so the high-pass and fast block have settled to their periodic state |

## Settings

| Block | Keys |
|-------|------|
| [`audio_compressor`](../reference/project-file.md#audio_compressor) | `enabled` (default false), `mode` (`stereo` or `bilingual`) |

The disc's programme status code, written by videosynth, should say CX on ("8DC…") when `enabled` is true and off ("8BA…") otherwise, on both standards (IEC 60857 Appendix C; IEC 60856 Amendment 2 C.1); ld-creator does not check it.

## Checking it

The `audio_compressor` [diagnostic tap](../reference/diagnostic-taps.md) writes the programme after this step: the compressed programme with CX on, the input unchanged with it off. The [round trip](../user-manual/round-trip-testing.md#cx) compares ld-decode's audio with it on both standards, since ld-decode does not expand CX.

## Technical detail

[A2 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/a02-audio-compressor.md){target="_blank"}: the control path's equations, the sources, the discretisation and its error bound.
