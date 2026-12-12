# RF Capture

Step 19 of 20 · Capture · previous: [Player front end](player-front-end.md) · next: [RF file](rf-file.md)

## In real capture

A capture device digitises the player's RF. The reference device is the **Domesday Duplicator** (DdD): a 50 Ω input, an AC-coupled amplifier with switch-selected gain, a passive elliptic anti-alias filter, and a 10-bit converter at 40 MHz (DomesdayDuplicator repository, commit `0f015fa0c5d7`: the hardware guide `docs/content/development/hardware-guide.md` and the RF Amplifier and ADC schematics). Its samples are what ld-decode is normally given.

## What ld-creator does

The default profile models that board, block by block:

```mermaid
flowchart LR
    IN[50 Ω input] --> AC[AC coupling<br/>3.18 kHz high-pass] --> AMP[Amplifier<br/>gain shelf, 29 MHz bandwidth] --> AAF[Elliptic anti-alias filter] --> ADC[10-bit converter<br/>40 MHz]
```

The filter has the topology of the board's circuit (the board's netlist), with its component values fitted to a measured board's response (**Fitted** to the DomesdayDuplicator gain and filter spreadsheet, below). The capture adds no noise of its own and its clock is exact (**Model choice**: no board was available to measure ADC noise, amplifier noise or the clock's offset; the noise in the RF comes from the disc and the player).

The level is set the way a Domesday Duplicator user sets the gain: the RF's peak-to-peak fills `level_fraction` (75 %) of the converter's range, and the rest is headroom (DomesdayDuplicator hardware guide, gain table, "Aim for (75%)", and "Measuring RF signal amplitude"; hardware testing guide). ld-creator measures the peak-to-peak in a first pass over the whole run, then writes the RF in a second, so a disc run takes about twice as long as one pass (**Model choice**: the measurement a user makes on an oscilloscope before capturing). The first pass leaves out the disc's defects (**Model choice**: the user sets the gain on the programme's RF, and a dropout is a passing transient), so a deep defect's step can clip. The [resolved project](../reference/project-file.md#the-resolved-project) records the measured level.

| `profile` | Filters | Converter |
|-----------|---------|-----------|
| `domesday_duplicator` (default; **Model choice**: the device real captures are made with) | The Domesday Duplicator's AC coupling, amplifier and anti-alias filter | 10-bit |
| `ideal` | A linear-phase low-pass: flat within 0.01 dB to 15 MHz, at least 98 dB down from 20 MHz | 16-bit |

The `ideal` profile is for fault-finding: it shows whether a problem comes from the capture device's response. Its specification is a **Model choice** (below).

Every real capture, whatever the player, carries a line at exactly 10 MHz, a quarter of the Domesday Duplicator's 40 MHz sampling clock. `spurs` adds such lines at the capture's input, before its filter, as the player's [spurs](player-front-end.md#spurs) are added; the 10 MHz line's level depends on the set-up, with keys of about −55.5 to −69.5 dB (**Calibrated**). No capture shows a reflection in the cable, so none is modelled.

### On PAL

The capture does not depend on the standard: the Domesday Duplicator captures PAL discs with the same board at the same 40 MHz, and IEC 60856 sets nothing on the capture. A PAL frame is exactly 1 600 000 samples (40 MHz / 25 Hz; 3 200 000 at the 80 MHz readout rate). An NTSC frame is \(4\,004\,000/3\), not a whole number of samples.

The board's response falls differently across the PAL signal than across NTSC's, because the PAL carrier and chroma sit lower. Relative to 1 MHz, from the fitted response below:

| PAL signal | Frequency | Response |
|------------|-----------|----------|
| Lower chroma sidebands, sync tip to white | 2.32–3.47 MHz | −0.70 to −1.34 dB |
| Carrier, sync tip to white | 6.757–7.9 MHz | −1.60 to −1.15 dB |
| Upper chroma sidebands, sync tip to white | 11.19–12.33 MHz | −2.61 to −3.06 dB (−3.02 dB at white; the dip is at 12.1 MHz) |
| Pre-emphasis overshoot | 12.36 MHz | −3.01 dB |

So a PAL upper chroma sideband is 1.7–2.0 dB below the lower one on the same carrier, against 0.6–1.3 dB for NTSC's 3.58 MHz chroma on its 7.614–9.314 MHz carrier (lower sidebands 4.03–5.73 MHz at −1.59 to −1.85 dB, upper 11.19–12.89 MHz at −2.45 to −3.06 dB). A decoder that does not compensate the capture filter sees that tilt in its chroma.

### The equations

**Centring.** The player's RF is centred on its mean before the filters, and taken to sit at its mean before the run starts and after it ends, so the filters start as on a disc that was already playing:

\[
x[k] = D_9[k] - \mu, \qquad \mu = 1 - \frac{m\, G_0}{2}
\]

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(D_9[k]\) | The player's RF at readout sample \(k\) | land = 1 | [Player front end](player-front-end.md) |
| \(\mu\) | Its mean: that of a 50 % pit train | from the readout | Model choice: the level of a disc already playing, so the filters start in their steady state ([S13 note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s13-rf-capture.md){target="_blank"}, register `S13.capture_mean`) |
| \(m\), \(G_0\) | Pit contrast and the readout's gain at zero frequency | \(G_0 = 1\) for pits read as stripes | [Optical readout](optical-readout.md#depth-of-modulation) |

With [phase pits](optical-readout.md#phase-pits), \(\mu\) is the mean of 50 % pit trains at 802 pits/mm on every track read. The DdD's AC coupling would remove the mean anyway; with the `ideal` profile, which has none, the centring does the same job.

**The Domesday Duplicator's response.** Four blocks in series: the input's AC coupling, the amplifier's gain shelf, the amplifier's bandwidth and the LC anti-alias filter, with \(s = j\omega = j2\pi f\). Each block is the circuit analysis of the DomesdayDuplicator RF Amplifier schematic (**Derived**), except the amplifier's bandwidth, taken as one pole at the gain-bandwidth product over the noise gain (**Model choice**: the OPA690 datasheet gives only the typical gain-bandwidth product):

\[
H(f) = \underbrace{\frac{s\tau_c}{1 + s\tau_c}}_{\text{AC coupling}}
\cdot \underbrace{\frac{R_{405}}{R_{405} + R_{406}} \cdot \frac{1 + s\,C_{402}(R_{405} + R_{406})}{1 + s\,C_{402}R_{405}}}_{\text{gain shelf}}
\cdot \underbrace{\frac{1}{1 + jf/f_a}}_{H_\text{bw}(f)}
\cdot H_\text{LC}(f)
\]

\[
\tau_c = C_{401}\,(R_{402} \parallel R_{403}), \qquad
f_a = \frac{\text{GBP}}{1 + R_{406}/R_{405}}
\]

The shelf is the non-inverting amplifier's gain \(1 + R_{406}/(R_{405} + 1/(sC_{402}))\) divided by its high-frequency value, 8.5 (**Model choice**: the level, below, sets the overall gain, so only the shape matters). From the component values below, the coupling's corner \(1/(2\pi\tau_c)\) is 3.18 kHz; the shelf rises from \(1/8.5\) to 1 between its zero at 936 Hz and its pole at 7.96 kHz, far below the FM band; and the amplifier's bandwidth \(f_a\) is 29.4 MHz.

The LC filter is a ladder, as connected in the board's netlist (DomesdayDuplicator repository, `Domesday Duplicator.kicad_pcb`): R410 feeds node A, which C403 shunts; L401 in parallel with C404 joins A to B, which C405 shunts; L402 in parallel with C406 joins B to C, which C407 shunts; R411 takes C to the converter. The converter draws no current (**Model choice**, confirmed by sheet 1 of the gain and filter spreadsheet, whose level at 1 MHz matches a singly terminated filter), so R411 does not enter and the output is the voltage at C. Working from the output back:

\[
Z_1 = \frac{j\omega L_{401}}{1 - \omega^2 L_{401} C_{404}}, \qquad
Z_2 = \frac{j\omega L_{402}}{1 - \omega^2 L_{402} C_{406}}
\]

\[
Z_C = \frac{1}{j\omega C_{407}}, \qquad
Z_B = (Z_2 + Z_C) \parallel \frac{1}{j\omega C_{405}}, \qquad
Z_A = (Z_1 + Z_B) \parallel \frac{1}{j\omega C_{403}}
\]

\[
H_\text{LC}(f) = \frac{Z_A}{R_{410} + Z_A} \cdot \frac{Z_B}{Z_1 + Z_B} \cdot \frac{Z_C}{Z_2 + Z_C}
\]

where \(Z \parallel Z' = ZZ'/(Z + Z')\), and \(H_\text{LC}(0) = 1\). The two parallel pairs are traps, with no transmission at \(1/(2\pi\sqrt{LC})\).

The components, from the board's schematic (DomesdayDuplicator repository, `hardware/pcb/RF Amplifier.kicad_sch`, rev 3.0.2) and netlist; "fitted" values are fitted to the DomesdayDuplicator repository's `hardware/doc/DdD Gain and filter calculations.xlsx`, sheets 1 and 2:

| Component | Role | Schematic value | Value used | Source of the value used |
|-----------|------|-----------------|------------|--------------------------|
| C401 | Input coupling | 100 nF | 100 nF | DdD schematic |
| R402 ∥ R403 | Bias divider, 1 kΩ each to the converter's references | 500 Ω | 500 Ω | DdD schematic (1 kΩ each); Derived |
| R405 | Feedback to ground | 200 Ω | 200 Ω | DdD schematic |
| C402 | Feedback capacitor | 100 nF | 100 nF | DdD schematic |
| R406 | Feedback resistor at gain switch "1000", the setting of the measured board | 1.5 kΩ | 1.5 kΩ | DdD schematic; the switch setting is that of sheet 1's measurement |
| GBP | OPA690 gain-bandwidth product | — | 250 MHz | OPA690 datasheet (TI SBOS223H) table 6.8 (OPA690ID, 5 V supply, typical for gain ≥ 10; no minimum given) |
| R410 | Filter source resistor | 47 Ω | 47 Ω | DdD schematic |
| C403 | Shunt at A | 330 pF | 268.1 pF | Fitted, sheets 1 and 2 (`scripts/fit_ddd_filter.py`) |
| L401 | Trap A–B | 680 nH | 622.7 nH | fitted |
| C404 | Trap A–B | 33 pF | 58.48 pF | fitted |
| C405 | Shunt at B | 470 pF | 444.0 pF | fitted |
| L402 | Trap B–C | 560 nH | 566.4 nH | fitted |
| C406 | Trap B–C | 100 pF | 64.30 pF | fitted |
| C407 | Shunt at C | 270 pF | 396.7 pF | fitted |
| R411 | Series resistor to the converter | 47 Ω | not used (no current) | DdD schematic and netlist |

The seven fitted values are effective values (**Fitted**, to one board; whether they are typical is an open item): with the schematic's values, even at the edges of their tolerances (capacitors ±5 %, from the schematic), the model does not reach the measured board, falling short by up to 2.9 dB between 6.8 and 12.1 MHz. They were fitted by weighted least squares, in the netlist's topology and with the other blocks fixed, to the measured board's magnitude up to 17.8 MHz (DdD gain and filter spreadsheet, sheet 1, weight 0.1 dB) and phase up to 15 MHz (sheet 2, weight 2°), with a gain offset (+0.11 dB) and a measurement delay (3.7 ns) fitted and discarded. The fitted response is within 0.053 dB rms and 0.17 dB at worst of sheet 1 to 17.8 MHz, and within 1.9° rms and 6.0° at worst of sheet 2 to 16 MHz. Its two traps both sit at 26.4 MHz (the schematic's: 33.6 and 21.3 MHz), from \(1/(2\pi\sqrt{LC})\). Relative to 1 MHz it is −3.1 dB at 12.1 MHz and −41.1 dB at 20 MHz, and at least that far down beyond (from \(H\) with the values above).

**The `ideal` profile's filter.** A Kaiser-windowed sinc, symmetric about tap 0, so it has no phase shift (**Model choice**: a linear-phase filter adds no group-delay error of its own); the window parameter and length follow from Kaiser's design formulas (Kaiser, *Nonrecursive digital filter design using the I0-sinh window function*, 1974):

\[
h_\ell = 2\frac{f_\text{cut}}{F_r} \operatorname{sinc}\!\left(2\frac{f_\text{cut}}{F_r}\,\ell\right) w\!\left(\frac{\ell}{M}\right), \qquad \ell = -M \ldots M
\]

\[
w(x) = \frac{I_0\bigl(\beta\sqrt{1 - x^2}\bigr)}{I_0(\beta)}, \qquad
\beta = 0.1102\,(A - 8.7), \qquad
M = \left\lceil \frac{A - 7.95}{14.36} \cdot \frac{F_r}{2\,\Delta f} \right\rceil
\]

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(F_r\) | Rate the filters run at, the readout rate | 80 MHz | [Optical readout](optical-readout.md) |
| \(f_\text{cut}\) | Cut-off, the middle of the transition | 17.5 MHz | Model choice: the middle of the transition below (register `S13.ideal_filter`) |
| \(\Delta f\) | Transition width, 15 to 20 MHz | 5 MHz | Model choice: flat to 15 MHz, which covers the highest instantaneous carrier frequency with pre-emphasis overshoot, 12.2 MHz on NTSC and 12.36 MHz on PAL ([S5 note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s05-fm-phase-modulator.md){target="_blank"}); stopped from 20 MHz, the capture's Nyquist frequency (register `S13.ideal_filter`) |
| \(A\) | Stop-band level designed for | 100 dB | Model choice: 98 dB, below 16-bit quantisation, is required; designing for 98 dB itself leaves too little margin at the band edges |
| \(\beta\) | Kaiser window parameter | 10.06 | Kaiser 1974, from \(A\) |
| \(M\) | Half-length | 52 (105 taps) | Kaiser 1974, from \(A\) and \(\Delta f\) |

**At 80 MHz.** The AC coupling and the shelf are first-order sections \((b_s s + b_0)/(a_s s + a_0)\), run as recursive filters by the bilinear transform \(s \to K(1 - z^{-1})/(1 + z^{-1})\) (**Model choice**; its error is in Numerical settings):

\[
y[k] = c_0\, x[k] + c_1\, x[k-1] - d_1\, y[k-1], \qquad
c_0 = \frac{b_s K + b_0}{a_s K + a_0}, \quad
c_1 = \frac{b_0 - b_s K}{a_s K + a_0}, \quad
d_1 = \frac{a_0 - a_s K}{a_s K + a_0}
\]

with \(K = 2F_r\). For the coupling \(b_s = a_s = \tau_c\), \(b_0 = 0\) and \(a_0 = 1\); for the shelf \(b_s = a_s = \tau_p\), \(b_0 = \tau_p/\tau_z\) and \(a_0 = 1\), with \(\tau_p = C_{402}R_{405}\) and \(\tau_z = C_{402}(R_{405} + R_{406})\). The bandwidth pole and the LC filter, \(H_\text{bw}H_\text{LC}\), become filter taps exactly as the [player profile](player-front-end.md#the-equations) does: sampled at \(2^{15}\) frequencies, rolled off by the smooth step between 36 and 40 MHz, inverse-transformed and truncated at \(10^{-9}\) of the taps' total (**Model choice**, the same settings and reasons).

**Sampling.** The converter takes every second filtered sample, starting at \(\tau = 0\) (40 MHz: DomesdayDuplicator hardware guide, "ADC" and FPGA clocking; the start at \(\tau = 0\) is a **Model choice**). This is exact, not an approximation: the signal is band-limited below 40 MHz, and the anti-alias filter has already removed what lies above 20 MHz, as the real hardware does. On PAL, \(\tau = 0\) is half a 4fsc period before the input's first sample ([Programme input](programme-input.md)).

\[
u[n] = g \cdot y[2n], \qquad F_s = \frac{F_r}{2} = 40 \text{ MHz}
\]

**Level.** A first pass runs the whole chain with \(g = 1\), without the disc's defects, and records the lowest and highest \(y\) at the converter's samples, leaving out the start and end of the run, where the filter still reads the padding (**Model choice**: the padding's start-up is not signal). For the Domesday Duplicator filter, whose taps reach 491 samples back and 265 forward at 80 MHz, that is the first 6.1 µs and the last 3.3 µs. The second pass scales their peak-to-peak to `level_fraction` of the converter's range, whose ends are \(u = \pm 1\):

\[
g = \frac{2\,\ell_f}{y_\text{max} - y_\text{min}}
\]

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(\ell_f\) | The `level_fraction` key | 0.75 (0.05–1.0) | DomesdayDuplicator hardware guide, gain table: "Aim for (75%)"; the 0.05–1.0 range is a validation range (Model choice) |
| \(u = \pm 1\) | The ends of the converter's range | 2 V peak-to-peak, centred on 2.5 V | DomesdayDuplicator hardware guide, "ADC" |

**Quantisation.** Each sample is rounded to the nearest code, halves away from zero, and clamped to the converter's range. A clamped sample is counted as clipped. The rounding rule is a **Model choice**: the ADS825 datasheet gives no per-code transition points, only DNL and INL bounds, so ideal transitions are used:

\[
c_\text{DdD} = \operatorname{clamp}\bigl(\operatorname{round}(512 + 512\,u),\ 0,\ 1023\bigr), \qquad
c_\text{ideal} = \operatorname{clamp}\bigl(\operatorname{round}(32768\,u),\ -32768,\ 32767\bigr)
\]

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| 512, 1023 | Mid-scale and top code of the 10-bit ADS825, straight offset binary | 512, 1023 | DdD ADC schematic (`hardware/pcb/ADC.kicad_sch`); ADS825 datasheet (TI SBAS069B) Table I |
| 32768 | Half-scale of a signed 16-bit code | 32768 | Model choice: the 16-bit counterpart of the DdD rule |

The rounding error is ±0.5 of a code. At the 75 % level the 10-bit quantisation noise, about 85 dB carrier-to-noise in 30 kHz (**Derived** in the [S13 note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s13-rf-capture.md){target="_blank"}), is far below the disc's ([Surface noise](replication.md#surface-noise)) and the player's.

### Numerical settings

| Setting | Value | Why |
|---------|-------|-----|
| Filter rate | 80 MHz, the readout rate | Model choice. The filters see the whole signal, which is band-limited below 40 MHz, before the converter samples it |
| First-order sections | Bilinear transform at 80 MHz, without pre-warping | Model choice. Their corners are below 10 kHz, so the transform's frequency warping drops only what is left of their phase tail near 40 MHz: at most \(1.2 \times 10^{-4}\) (−78 dB) at any frequency (unit test) |
| DdD filter taps | \(2^{15}\)-point transform (2.44 kHz spacing), smooth step 36–40 MHz, truncation \(10^{-9}\): 757 taps, 265 of them before tap 0 | Model choice. The taps match \(H_\text{bw}H_\text{LC}\) within \(10^{-8}\) to 35.7 MHz (unit test). The signal has nothing above 35.7 MHz, so the roll-off changes nothing that reaches the filter. A raised-cosine roll-off would need 4121 taps. The taps before 0 come from the roll-off: a response limited to 40 MHz cannot be causal |
| `ideal` filter | Designed for 100 dB | Model choice. Designing for the required 98 dB leaves too little margin at the band edges; at 100 dB it is flat within 0.01 dB to 15 MHz and more than 98 dB down from 20 to 40 MHz (unit test) |
| Decimation | Every second sample, the first at \(\tau = 0\) | Derived: exact, because nothing above 20 MHz is left to alias |
| Level extremes | Taken at the converter's samples, away from the run's ends | Model choice. They are what the converter sees; a carrier locked to the sampling (exactly 8 MHz) would be read up to 3 % below its peak-to-peak (S13 note) |

## Settings

| Block | Keys |
|-------|------|
| [`rf_capture`](../reference/project-file.md#rf_capture) | `profile`, `level_fraction`, `spurs` |

## Checking it

The `rf_capture` [diagnostic tap](../reference/diagnostic-taps.md) writes the converter's input at 80 MHz, before sampling; ±1 is the converter's range. The converter takes every second sample.

## Technical detail

[S13 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s13-rf-capture.md){target="_blank"}: the circuit, the fit to the measured board and the level rule.
