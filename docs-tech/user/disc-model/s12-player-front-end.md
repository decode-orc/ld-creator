# S12 — Player front end (`player_front_end`)

## Physical process

The photodiode current is amplified by the player's preamplifier and brought
out as the RF signal (on a player modified for capture, at its RF test
point). A real preamplifier has a finite bandwidth, and the photodiode,
the preamplifier and the laser add noise that does not come from the disc.
Players
also boost the high frequencies that the readout spot attenuates (aperture
or MTF compensation), because otherwise the FM sidebands come out unequal
and the demodulated video depends on radius.

## Sources

- IEC 60857-1986 §11.2: the photodiode and amplifier "shall have an adequate
  bandwidth".
- BBC RD 1986/01 §3.2.2 and Fig. 8: measured response of a domestic player's
  photodiodes and preamplifier (VLP830). §3.3 and Fig. 11: the preamplifier's
  first stage, with the four focus quadrants commoned through capacitors for
  the data signal.
- DomesdayDuplicator hardware guide (Filter stage): "LaserDisc players often
  employ a filter which has a stop-band of 13.2 MHz".
- Isailović 1985 §3.4, App. 3.1 and App. 3.2
  ([Isailović 1985](secondary-sources.md#isailović-videodisc-and-optical-memory-systems-1985)):
  players compensate the readout MTF with a cosine equaliser `1 − 2a·cos ωτ`
  (example τ ≈ 35 ns, peak boost at 14.4 MHz, a < 0.5), in some designs
  varied with radius from the burst amplitude. Compensation boosts "the
  high-frequency components of a (recorded) signal without affecting their
  phase". Without it, chroma demodulates larger relative to luma at the
  inner radius. §3.1 computes 13.2 MHz as the optical cut-off at the 55 mm
  inner radius, the same figure as the DdD guide's stop-band.
- Pioneer LD-V4300D Service Manual
  ([domesday86.com](https://www.domesday86.com/wp-content/uploads/2018/09/Pioneer-LD-V4300D-Service-Manual-DD86_2.pdf)),
  the DomesdayDuplicator's reference player. The DdD taps TP1 pin 1 ("RF")
  on the FTSB assembly (DdD docs, `docs/content/ldv4300d/rf-output.md`).
  The FTSB schematic (PDF p. 23) shows the pickup's OEIC (PA0037,
  photodiode with integrated amplifier) feeding emitter followers Q1 and Q2
  (2SC1740S), with VR1 "RF GAIN" between them, then R5 (47 Ω) and C9
  (1 µF) to TP1-1 and to the AUDB assembly. There is no intended filter on
  this path. On the AUDB assembly (PDF p. 24) the same net is loaded by
  R451 (330 Ω) and feeds Q301–Q303, labelled **"RF EQ AMP"**, whose
  emitter network (560 Ω in parallel with 22 pF) boosts high frequencies.
  The equalised RF then goes to the VDEM assembly's filters and the video
  demodulator (block diagram, PDF p. 94). **So the DdD captures before the
  player's equaliser.**
- BBC RD 1986/01 §3.3: the player's noise is dominated by the disc; the
  photodiode and preamplifier noise is 10–20 dB below it. Isailović §6.3:
  He-Ne laser noise is white within 10 dB from dc to 20 MHz. Ojima et al.
  (Hitachi), *Appl. Opt.* 25 (1986) 1404: diode-laser RIN below
  −132.2 dB/Hz in a practical player, about 18 dB below disc noise
  ([secondary sources](secondary-sources.md)).
- ld-decode's command line (interface only): `-m/--MTF`, "mtf compensation
  multiplier", and `--MTF_offset`. Its help states that NTSC uses a readout
  MTF model. So by default ld-decode expects RF that has **not** been
  equalised, as at a player's test point (see "Decoder settings" below).

## Model and equations

S12 is a preamplifier followed by an optional MTF equaliser. **The ideal
setting has no equaliser.** ld-creator's output stands in for a real
capture, and a capture is taken at the player's RF test point, where the
readout MTF is still in the signal. ld-decode is built for that signal and
compensates the MTF itself (`-m/--MTF`). Equalising here would remove real
physics and test ld-decode with its compensation switched off.
The equaliser exists only as a **diagnostic**: comparing an `inverse` run
decoded with `-m 0` against a normal run decoded with ld-decode's defaults
tells you whether an inner-radius failure comes from S11 or from the
decoder's MTF compensation.

### Preamplifier

At the ideal setting, §11.2's "adequate bandwidth" is taken literally: flat,
unity gain, noiseless. Any other gain is absorbed by the capture level
setting in S13, so unity costs nothing.

With a player profile or detector noise, S12 is

```
D9 = P ∗ (D9′ + n − μ) + μ
```

where D9′ is the reference preamplifier's output (D8) or the diagnostic
equaliser's, n the detector noise, P the profile's response and μ the
photocurrent's mean `1 − m·ΣG/2` (S11). P has unity gain at DC, so the mean
is unchanged; it is removed before filtering only so that the zero padding
at the run's ends adds no step.

### Detector noise (`noise_cnr_db` set)

Plan Task 9.1. The photodiode, its preamplifier and the laser add noise that
does not depend on the disc. It is modelled as white Gaussian noise added
to the photocurrent at the preamplifier's input, so a profile shapes it as
it shapes the signal. Sample k of the 80 MHz stream gets
`σ·GaussianSequence(seed)(k)` (the S11 note's generator, addressed by the
readout sample index), so the noise does not depend on block size or
threads.

`noise_cnr_db` uses the same reference as the disc's surface noise (S9
note): the ideal disc's carrier, amplitude A = 0.13571, against the noise in
30 kHz. For white noise of one-sided density N₀, CNR = (A²/2)/(N₀·30 kHz),
and samples of variance σ² at Fr have N₀ = 2σ²/Fr, so

```
σ² = (A²/2)·Fr / (2·30 kHz·10^(CNR/10))
```

(σ = 3.5·10⁻³ at 60 dB). Unlike the surface noise it does not fall with the
readout MTF or change with radius, and it extends to the 40 MHz Nyquist
frequency, where the S13 filter removes it. BBC §3.3 puts it 10–20 dB below
the disc's noise, so with a surface-noise key of 60 dB a detector key of
70–80 dB is in proportion.

### Player profiles

Plan Task 9.3. `profile: bbc_vlp830` is the response of a domestic player's
photodiodes and preamplifier that BBC RD 1986/01 §3.2.2 measured with a
modulated infra-red laser shone at the diodes (Fig. 8). The
`iec_reference` profile stays the default: it is the §11.2 measurement
system, and the DdD's own player, the LD-V4300D, has no documented
response (Open items).

**Digitising.** The figure in the specification submodule is a 292 × 152
pixel scan, attenuation in dB against log frequency from 10 kHz to about
28 MHz. In each pixel column the curve's centre was taken as the
darkness-weighted centroid of its pixels; the axes were calibrated on the
tick marks (4.71 pixels per dB; 74 pixels per decade, with 100 kHz, 1 MHz
and 10 MHz at columns 109, 183 and 257); the points were averaged over ±1
column and referred to the mean level from 0.2 to 5 MHz (register
`S12.vlp830_points`). Reading error: about ±0.2 dB on the flat part and
±0.7 dB on the roll-off, where one column is 3 % of frequency.

| MHz | 1 | 2 | 4 | 6 | 8 | 10 | 11 | 12 | 13 | 14 | 15 | 16 | 17 | 18 | 19 | 20 | 21 | 22 | 23 | 24 |
|-----|---|---|---|---|---|----|----|----|----|----|----|----|----|----|----|----|----|----|----|----|
| dB | 0.0 | −0.1 | −0.1 | −0.2 | −0.3 | −0.3 | −0.5 | −0.6 | −0.9 | −1.2 | −1.8 | −2.4 | −3.4 | −4.1 | −5.4 | −6.8 | −7.4 | −8.7 | −9.4 | −10.8 |

(3, 5, 7 and 9 MHz read −0.1, −0.1, −0.2 and −0.3 dB.)

**Fit.** The figure gives the magnitude only. The response is taken as
**minimum phase** (register `S12.vlp830_fit`, declared): a photodiode and a
transistor amplifier are passive and active RC networks with no delay
elements, whose responses are minimum phase. An all-pole response with a
real pole and a pole pair, normalised to unity at DC,

```
P(f) = 1 / ((1 + jf/f_r)·(1 + jf/(f₀·Q) − (f/f₀)²))
f_r = 13.17 MHz,   f₀ = 16.63 MHz,   Q = 1.139
```

fits the 24 points from 1 to 24 MHz by least squares in dB within 0.13 dB
rms and 0.42 dB worst, inside the reading error
(`scripts/fit_vlp830_response.py`). One pole pair alone leaves 0.55 dB rms;
more poles do not improve the fit. At the FM band the profile attenuates
by 0.23 dB at 8.1 MHz and 0.63 dB at 12 MHz, with a group delay rising from
22.4 to 26.8 ns, so it slightly narrows the RF and delays it by about 22 ns.

The figure's fall below about 50 kHz (−6.5 dB at 12 kHz) is not modelled:
the FM signal has no content there, the DdD AC-couples at 3.18 kHz (S13),
and a profile without it keeps the mean that S13 subtracts.

**Realisation** (register `S12.profile_realisation`): P is sampled at
2^15 frequencies across Fr, tapered to zero between 36 and 40 MHz and
transformed to an FIR, which keeps the taps whose discarded mass is below
10⁻⁹ of the total, as the S13 filter does
(`src/dsp/response_fir.cpp`, `DesignResponseFir`). The FIR matches P within
10⁻⁶ to 35 MHz. D9 carries no signal above 35.7 MHz, so the taper changes
only the detector noise there, which S13 removes.

### Spurs (`spurs` set)

[Signal-loss plan](../signal-loss-and-artefacts-plan.md) Task 2.3. A
player's own clocks leak into its RF path as discrete lines: lines that
stay at fixed frequencies whatever the disc's speed, so they are not on
the disc. The survey of the captures' silent leads (Task 2.1; findings,
["Capture artefacts"](../ld-decode-findings.md#capture-artefacts)) found
such lines on every player, and kept as a spur only a line that also stands
6 dB or more above the floor in play **at the same level** (within 3 dB of
its level re RF in the lead) in at least half of a player's captures. A
line whose level changes when the disc plays is the programme's, or a
clock the player switches, and is not modelled.

**Model.** At the test point, after the profile P:

```
D9[k] = … + Σ_i a_i·cos(2π·(f_i·k/Fr + φ_i/360)),   a_i = A_ref·10^(L_i/20)
```

at readout index k, so t = k/Fr is real time: a player's clock does not
follow the spindle, so a spur keeps its frequency through a run-up or a
speed error. A_ref = 0.13571 is the noise keys' reference carrier
amplitude (`S9.noise_reference`), so `level_db` L is the line's power over
that carrier's, in the units of `noise_cnr_db`. A sideband is a line of its
own. The phase is reduced from the index alone, so a line does not depend
on block size or thread count (`src/dsp/spur_lines.cpp`).

**Calibration** (register `S12.spurs`, `calibrated`). The survey measures a
line as its power over the captured RF's (re RF). A model run with lines
at known keys (CAV, 57 mm, 0.5 µm pits, the DdD capture) reads them
2.1 dB (8.47 MHz) to 2.8 dB (4.23 MHz) below their keys re RF, since that
disc's carrier is stronger than the reference and the capture filter
weights the lines. So **key = measured re RF + 2.5 dB**, within ±0.4 dB at
the inner radius; the model's RF power rises 2.6 dB to 140 mm, so the same
key reads up to 2.6 dB lower re RF there. The captures' starts are at the
inner radius. Measured sets, as keys (rounded to 0.5 dB):

| Player (captures) | Lines: frequency (MHz), key (dB) | Attribution |
|-------------------|----------------------------------|-------------|
| LD-V4300D unit 1 (11) | 8.4682, −36.5; 4.2341, −55.5; 4.9157, −61.5; 4.1459, −62.5; 4.0577, −63.0; 3.6166, −65.0; 3.8813, −66.0 | 8.4682 and 4.2341 MHz are a half and a quarter of 16.9344 MHz = 384 × 44.1 kHz, the digital audio decoder's clock; the ±88.2 kHz (2 × 44.1 kHz) sidebands seen in its silent leads do not persist in play. 8.4682 MHz holds in 6 of 11 captures; it is 100 ppm above 8.4672 MHz against the capture clock, a crystal's tolerance. The others are unattributed |
| CLD-V2600 (8) | 0.7000, −56.5; 0.8200, −59.5; 2.0454, −66.0 | unattributed |
| LD-V4300D Banana1 (9), CLD-V2800 (1) | none that holds in play (the 10 MHz line is the capture's: S13 note, "Spurs") | — |

The LD-V4300D service manual names crystals at 14.318, 3.750, 17.734, 3.58
and 4.433 MHz and leaves X301, beside the CXD2500Q EFM decoder on the AUDB
assembly, without a frequency; 16.9344 MHz is the CXD2500Q family's
standard clock. Players not identified in the catalogue carry the same
4.234, 4.058, 4.146, 3.617 and 3.087 MHz family (22–26 of 42 captures):
another LD-V4300D-like design, not assigned to a profile.

### Nonlinearity: not observed

Task 2.1 compared the second- and third-order products of the audio
subcarriers on the captures with the model's for the same disc (findings,
["Capture artefacts"](../ld-decode-findings.md#capture-artefacts)). The
second-order products follow the 0.5 µm phase-pit readout over radius
(f_II − f_I at 55 mm: −35 to −36 dB re subcarrier I on the captures, −33.5
on the model), and the third-order ones lie at or below the model's. No
player adds products beyond the readout, so S12 has no nonlinearity
(signal-loss plan D6: not modelled).

### No equaliser (`mtf_equaliser: none`, the ideal)

`D9 = D8`: the RF at an unequalised test point.

### MTF equaliser (`mtf_equaliser: inverse`, diagnostic)

The diagnostic equaliser is the exact inverse of the S11 transfer function over
the band the optics pass, tracking the scanning speed:

```
G(f, τ) = 1 / H(f / v(τ))   for |f| < fc·v(τ)
G(f, τ) = 0                 for |f| ≥ fc·v(τ)
```

`H` and `fc = 2NA/λ` are from [S11](s11-optical-readout.md), and `v(τ)` is
the track speed from S8/S10. `H` is real and non-negative (the line-spread
function is symmetric), so `G` is real too and adds no phase, as Isailović
§3.4 asks of a compensator. `G(0) = 1/H(0) = 1`, so unpitted land still reads 1.

**Why this form.** For a diagnostic it must remove the S11 MTF and nothing
else. It is the only equaliser with no free parameter. It
recovers everything the optics passed, so the RF that reaches S13 is flat up
to the optical cut-off. The cut-off itself is unchanged, because nothing can
restore content the spot did not pass. A cosine equaliser would need `a` and
`τ`, and the book gives only example values for those. Tracking `v(τ)`
exactly is the ideal limit of the radius-dependent compensator in
Isailović App. 3.2.

**Result in the time domain.** In the exact form, the cascade S11 → S12 is
an ideal spatial low-pass at `fc`. Its line-spread function is `2fc·sinc(2fc·x)` (normalised
sinc) and its edge response is

```
E(x) = 1/2 + Si(2π·fc·x) / π
```

so, with the S11 notation,

```
D9:  i_eq(τ) = 1 − m · Σ_k σ_k · E(x_s(τ) − x_k)
```

`E` is the S11 edge response with `ESF` replaced by the band-limited step.
Unlike `ESF`, it overshoots: the Gibbs overshoot is about 9 % of each step,
so `i_eq` leaves the range [1 − m, 1]. That is correct for an electrical
signal after the preamplifier. S13 sets its level from this signal (its
blanking-carrier reference is taken after S12).

**Not with noise or a changed readout.** The equaliser inverts the
nominal, noiseless stripe readout. With the S9 pit geometry or surface
noise, an S10 focus error, tilt or tracking offset, or detector noise, the
project is rejected. An exact inverse of a noisy readout would amplify the
noise without bound near the cut-off, and the equaliser does not read D8,
so noise would vanish. It can be combined with a player profile, which
then filters the equalised RF.

**Implementation.** Dividing D8 by `H` is ill-conditioned near the cut-off,
where `H → 0`. Because S11's linear model is a sum of edge responses, S12
computes `i_eq` from the D7 edges and trajectory with the edge-sum renderer
of S11 instead, with a band-limited kernel in place of the spot's. The
shortcut holds only for the linear readout model; the phase-pit model (plan
Task 10.1) will need `G` applied as a filter, with a stated gain limit.

The ideal low-pass's sinc kernel decays only as 1/x and cannot be cut off,
so the implemented kernel (register `S12.equaliser_kernel`) is the
Kaiser-windowed sinc
`k(u) = 2fe·sinc(2fe·u)·w_K(u/W)`, W = 20 µm, with β = 0.1102·(A − 8.7)
for A = 122 dB, and the transition width Δν = D/(2W) from Kaiser's
formula D = (A − 7.95)/14.36, so Δν = 199 cycles/mm. The band edge is
fe = fc − Δν/2, so the transition ends at the cut-off: the RF never holds
spatial frequencies the optics did not pass, and stays below the 80 MHz
readout rate's Nyquist frequency at every radius. With nominal optics the
response is 1 ± 1e-6 up to 0.843·fc and below 1e-6 from fc, so `G = K/H`
is the exact inverse wherever `H > 0.05` (ν < 0.833·fc), as the
verification asks, and tapers to nothing between 0.843·fc and fc. (A =
120 dB, the target itself, leaves a stop-band lobe of 1.2e-6; the 2 dB
margin covers it.) The edge response peaks at 1.0895, the Gibbs overshoot
of the exact form.

**Sampling.** `i_eq` is band-limited to `fc·v ≤ 35.7 MHz`, as D8 is, so the
80 MHz readout rate still introduces no aliasing.

### Decoder settings

Nothing may be compensated twice, and nothing left uncompensated:

| RF | ld-decode |
|----|-----------|
| `none` (the ideal disc) | defaults: ld-decode compensates the MTF |
| `inverse` (diagnostic) | `-m 0` |
| `carrier_diagnostic` mode (no S11) | `-m 0` |

Whether `-m 0` on its own gives a flat channel is checked by the
carrier-diagnostic baseline ([metrics](../ntsc-round-trip-metrics.md)).

## Parameters

| Register row | Value |
|--------------|-------|
| `S12.profile` | `iec_reference` (flat, unity, noiseless preamplifier); `bbc_vlp830` |
| `S12.vlp830_points` | BBC Fig. 8, digitised (table above) |
| `S12.vlp830_fit` | minimum phase; f_r = 13.17 MHz, f₀ = 16.63 MHz, Q = 1.139 (fitted) |
| `S12.profile_realisation` | FIR from 2^15 samples, taper 36–40 MHz, truncation 10⁻⁹ (declared) |
| `S12.noise_cnr` | none (noiseless, the ideal); same reference as `S9.noise_reference` |
| `S12.seed` | 0 |
| `S12.mtf_equaliser` | `none` (declared: test-point RF); `inverse` is diagnostic |
| `S12.equaliser_kernel` | Kaiser-windowed sinc, A = 122 dB, W = 20 µm, fe = fc − Δν/2 (declared) |
| `S12.spurs` | none (the ideal); measured sets by player in "Spurs" (calibrated) |

## Assumptions and approximations

- Flat, noiseless preamplifier at the ideal setting. Error against a real
  player: player-specific. `bbc_vlp830` is one measured player, digitised
  with the reading error above and taken as minimum phase.
- Detector noise, when set, is white and Gaussian at the preamplifier's
  input. Real photodiode noise has shot and thermal parts and laser noise
  has its own spectrum (Isailović §6.3: white within 10 dB to 20 MHz); no
  LaserVision measurement of its spectrum is available.
- Test-point RF is unequalised. For the reference player this is sourced:
  the LD-V4300D's TP1-1 comes before its RF EQ AMP (Sources). It is also
  the input ld-decode's own MTF compensation implies. The response of the
  pickup's OEIC up to the optical cut-off is not documented, so it is
  modelled as flat.
- The diagnostic equaliser tracks the scanning speed exactly and has
  unlimited gain below the cut-off. This is exact for a noiseless disc,
  and it is not used with noise (above).
- Real players use a fixed or burst-controlled cosine equaliser after the
  test point (the LD-V4300D's RF EQ AMP), which is not part of test-point
  RF and is not modelled.
- Spurs are steady lines at fixed levels. A real clock's level may change
  with what the player is doing; only lines whose level holds from the
  silent lead into play are kept (Spurs).
- The player is linear: the captures show no product beyond the readout's
  (Nonlinearity: not observed).

## Input/output contract

- **In:** D8 at Fr, and the D7 edges and trajectory (used by the `inverse`
  equaliser). **Out:** D9 at Fr, normalised so land = 1.

## Project YAML block

`player_front_end`:

| Key | Type | Default | Values |
|-----|------|---------|--------|
| `profile` | string | `iec_reference` | `iec_reference`, `bbc_vlp830` |
| `mtf_equaliser` | string | `none` | `none`, `inverse` (diagnostic; not with noise, pit geometry, focus error, tilt or tracking offset) |
| `noise_cnr_db` | float | unset: no detector noise | 20–100 |
| `seed` | integer | 0 | 0 or more |
| `spurs` | list | empty: none | each `{frequency_hz, level_db, phase_deg}`: 1 kHz–19.9 MHz, −140 to −10 dB, ±360° (phase 0 by default) |

IEC 60857 sets no tolerance on the player's noise or response.

## Ideal setting

`iec_reference` preamplifier, no equaliser: `D9 = D8`, the test-point RF.

## Verification

`tests/unit/test_player_front_end.cpp`:

- `none`: identity unit test.
- `inverse`: the kernel's transfer is 1 within 1e-6 up to 0.843·fc and 0
  within 1e-6 from fc, and H < 0.05 at 0.843·fc. For constant-frequency pit
  trains at 297, 772 and 966 pits/mm, the D9 fundamental equals the pit
  pattern's, `(4/π)·m/2` peak, within 2e-6, and D9/D8 equals `1/K_S11`
  within 2e-6 relative, where `K_S11` is the S11 kernel's transfer (which
  equals H within 1.1e-4; S11 note). The edge response peaks at the Gibbs
  value 1.0895 of the `Si` form.

Profiles and noise (`tests/unit/test_player_front_end.cpp`):

- The fit is within 0.45 dB of each digitised point and 0.13 dB rms, and
  the FIR realises it within 10⁻⁶ to 35 MHz.
- The streamed FIR equals direct convolution for any block split.
- A 12 MHz tone through `bbc_vlp830` has amplitude `|P(12 MHz)|` within
  10⁻⁶ and keeps its mean.
- Detector noise has the calibrated variance (within four standard
  errors), no correlation between samples, and does not depend on the block
  size.

Spurs (`tests/unit/test_signal_artefacts.cpp`): a line at 8.468 MHz,
−40 dB, 30° has amplitude A_ref·10⁻² within 10⁻⁹ relative and phase 30°
within 10⁻⁷ rad by a least-squares fit; its values do not depend on the
block split; at index 5.8·10¹¹ (two hours at Fr) a 10 MHz line keeps its
phase within 10⁻⁹; and the front end adds exactly those values at the test
point. **Independent check:** a model run with lines at known keys,
measured as the survey measures captures (Calibration above).

**Independent check** (`scripts/verify_stages.py`). One frame at CAV 55 mm
with `noise_cnr_db` = 60: the noise in D9 (D9 − D8) has the calibrated
density within 0.001 dB and is flat within 0.03 dB in 2 MHz bands to
35 MHz. With `bbc_vlp830`, the transfer measured from D8 to D9 matches P
from 6 to 11 MHz within 0.007 dB, with a group delay of 21–26 ns.

## Diagnostic tap

`player_front_end`: D9 as `float64` at Fr with a descriptor. With the
reference profile, no noise and no equaliser it is identical to the S11
tap.

## Open items

- The frequency response of the LD-V4300D's pickup OEIC (PA0037). No
  datasheet has been found. Pickup OEICs of the period suggest a −3 dB
  point of roughly 15–25 MHz (Sharp, 1997: 18–21 MHz;
  [approximate figures](secondary-sources.md#approximate-figures-from-the-final-search)), a few tenths of a dB at the carrier;
  measurable in Task 10.2. The discrete FTSB stage after it has no
  intended filter; its AC coupling (C9 into the load) is far below the FM
  band. Outliers plan Task 5.2 searched again and found nothing for
  PA0037. The pickup's part numbers from the service manual's parts list
  (pick-up assembly DWY1016, pre pick-up assembly DXX1684) also gave
  nothing. The LD-V4300D service manual is reportedly copied from the
  LD-V8000's (Domesday86). That manual (141 pages) is listed by the Dragon's
  Lair Project and sold by Photofact, and was not obtained.
- Other players' test-point responses, from their service manuals; BBC
  Fig. 8 is the only measured response found. Its phase is not measured.
  From captures ([metrics](../ntsc-round-trip-metrics.md#readout-outliers-on-real-discs-outliers-plan-phase-4)): below 1.5 MHz the players are flat
  within ±1.5 dB from 20 kHz (the LD-V1000 apart), and around the carrier
  each reads a symmetric gain of +0.6 to +1.5 dB at ±3.58 MHz
  (`S11.player_readout_fit`), as a cosine equaliser would give; the
  readout's part of it is not separated. On the LD-V4300D (+1.50 dB) the
  DdD taps TP1-1, before the RF EQ AMP (Sources), so that player's gain is
  not its equaliser. Only the PA0037 and the emitter followers precede the
  tap, and a low-pass there cannot raise the upper sideband. The gain lies
  in the readout (optics, disc) or in a peaking of the OEIC. The DdD's tap
  on the LD-V4400 and CLD-V2800 is not documented.
  Outliers plan Task 5.2 found no LD-V4400 or CLD-V2800 service manual
  online: the LD-V4400 has only its Level I & III user's manual (in the
  local LD-V4300D service guide), which has no RF data.
- The detector noise's spectrum and level in a real player (BBC §3.3 gives
  only its level against the disc's).

## PAL (IEC 60856)

Implemented ([PAL plan](../pal-parity-plan.md) Task 3.4); a unit test
reads a 7.1 MHz tone through `bbc_vlp830` at |P(7.1 MHz)| (−0.19 dB)
within 10⁻⁶. S12 is standard-neutral: the preamplifier profiles are electrical
responses in Hz, the detector noise is white with S9's shared reference,
and the diagnostic equaliser inverts S11's H, which is the same on both
standards. What depends on the standard is listed below.

### Physical process

As NTSC.

### Sources

- IEC 60856 §11.2: the same "adequate bandwidth" as IEC 60857 §11.2.
- BBC RD 1986/01 §3.2.1: the VLP830 replays "a composite PAL signal" and
  locks a fine time-base loop to "a 4 MHz burst in the bottom of the line
  sync pulse" (the IEC 60856 §9.1.2 pilot burst). The player of Fig. 8 is
  therefore a PAL player (§3.1: all tests on the VLP830).
- ld-decode's command line (interface only): `--no_mtf_servo`, "Do not
  adapt the MTF level from the 2T pulse", and `--mtf_servo_reference`,
  "What the PAL MTF level servo holds". On PAL ld-decode adapts its MTF
  compensation to the decoded ITS 2T pulse.

### Model and equations

Unchanged.

**What `bbc_vlp830` means on each standard.** The profile is the measured
electrical response of one player's photodiodes and preamplifier, taken
with a modulated light source shone at the diodes (Fig. 8). It does not
depend on the disc or the standard, so the same P(f) applies to both:

- **PAL:** the response of a PAL player of the period, read at its own
  standard: the nearest the model has to a sourced real PAL front end.
- **NTSC:** the same response as a stand-in for a domestic player; no
  NTSC player's front end has been measured.

At PAL frequencies it attenuates by 0.18 dB at the sync tip (6.757 MHz),
0.19 dB at blanking (7.1 MHz), 0.22 dB at white (7.9 MHz) and 0.71 dB at
the 12.36 MHz pre-emphasis excursion, with a group delay of 21.4–27.3 ns
(NTSC: 0.23 dB at 8.1 MHz). Across the PAL chroma sidebands of the
blanking carrier (2.67 and 11.53 MHz) it tilts by 0.50 dB.
`S11.vlp830_equivalent_optics`, fitted to BBC Fig. 6 at 25 rev/s, goes
with it unchanged.

**Detector noise.** The reference is S9's, kept standard-neutral (S9
note, PAL), so `σ` at 60 dB is 3.5·10⁻³ on both standards.

**Diagnostic equaliser.** Unchanged: `G = 1/H(f/v)` with the PAL track
speed.

**Spurs.** Unchanged: a line is in real time and does not depend on the
standard. The catalogue's PAL capture GGV1011 (player not recorded) shows
lines at 2.2476 and 8.4682 MHz among others; with its player unknown they
are not calibrated as a set (findings,
["Capture artefacts"](../ld-decode-findings.md#capture-artefacts)).

### Decoder settings

The NTSC table's principle holds: nothing compensated twice. ld-decode's
PAL path adapts its MTF compensation from the 2T pulse unless
`--no_mtf_servo` is given (Sources), so for `inverse` and the carrier
diagnostic on PAL `--no_mtf_servo` might seem needed as well. It is not:
the pinned ld-decode stands the servo down whenever `-m` is not 1
(`lddecode/decoder.py`), so `-m 0` alone gives a flat channel, as on NTSC.
The PAL carrier-diagnostic baseline decodes both ways (plan Phase 7).

### Parameters

All S12 rows are the same on both standards.

### Assumptions and approximations

As NTSC.

### Input/output contract

As NTSC.

### Project YAML block

As NTSC. IEC 60856 sets no tolerance on the player's noise or response.

### Ideal setting

As NTSC.

### Verification

As NTSC: every test is in Hz or cycles/mm and holds for PAL unchanged.
PAL case (plan Task 3.4): a 7.1 MHz tone through `bbc_vlp830` has
amplitude `|P(7.1 MHz)|` (−0.19 dB) within 10⁻⁶.

Independent check (`verify_stages.py --standard pal`, 2026-12-05): detector noise at 60 dB within −0.002 dB of its
calibrated level, flat within 0.03 dB per 2 MHz band; `bbc_vlp830` D8 → D9
within 0.0066 dB of the fitted response at 5–9 MHz (group delay
20.8–23.1 ns).

### Diagnostic tap

As NTSC.

### Open items

- Closed (PAL plan Phase 7): `-m 0` alone makes a PAL diagnostic run
  uncompensated; the pinned ld-decode stands the MTF servo down when `-m`
  is not 1.
- The GGV1011 player is not recorded, so no PAL capture can be tied to a
  front-end response. `bbc_vlp830` as its front end leaves its readout's
  1.16 dB rms, as the flat front end does ([PAL metrics](../pal-round-trip-metrics.md#ggv1011-plan-task-93)).
