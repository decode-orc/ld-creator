# A3 — Audio pre-emphasis (`audio_pre_emphasis`)

## Physical process

Each sound channel is pre-emphasised before it frequency-modulates its
subcarrier, so that the high-frequency noise added by the FM channel is
reduced by the player's matching de-emphasis.

## Sources

- IEC 60857-1986 §8.3: "The audio signal prior to modulation shall have a
  pre-emphasis according to Figure 5". The NTSC Figure 5 transcription
  shows the response curve (6 dB/octave above ω₁ = 1/t₁) and the block
  diagram, but no formula and no value of t₁.
- IEC 60856-1986 (PAL) Figure 5, the same figure:
  A = V_out/V_in = 1 + jωt₁, t₁ = 75 ± 1.5 µs.
- Isailović, *Videodisc and Optical Memory Systems* (1985) §1.9.1, which
  lists the NTSC LaserVision format: "Preemphasis time constant
  τa = 75 µs", "corner frequency 2.12 kHz", "Audio bandwidth Ba = 20 kHz".
- J. F. Kaiser, "Nonrecursive digital filter design using the I₀-sinh
  window function", *Proc. IEEE ISCAS* (1974): the Kaiser window and its
  design formulas (the same source as S2).

**t₁ for NTSC.** The NTSC curve is the PAL curve (1 + jωt₁), and Isailović
gives 75 µs for NTSC. So t₁ = 75 µs is *sourced*. Its tolerance, ±1.5 µs,
is the PAL figure's, taken for NTSC (*declared*) until the NTSC scan's
missing text is recovered (open item). 1/(2π·75 µs) = 2.122 kHz agrees with
Isailović's corner frequency.

## Model and equations

**Transfer function.** The pre-emphasised signal of one channel is

```
y(t) = x(t) + t₁·x′(t)            (A = 1 + jωt₁)
```

where x(t) is the channel's band-limited signal (below).

**Realisation without a discrete filter.** A4 needs the phase, which is the
integral of the deviation, and the deviation is proportional to y. The
integral of y has a closed form:

```
∫₀ᵗ y dτ = X(t) + t₁·x(t) − t₁·x(0),     X(t) = ∫₀ᵗ x dτ
```

So A3 hands A4 the pair (X + t₁·x, y). The derivative is never formed
numerically, and the 6 dB/octave rise costs no filter design.

**The band-limited signal.** x(t) is the interpolant of the 48 kHz samples
x_m (A1) through a windowed-sinc kernel κ:

```
x(t) = Σ_m x_m · κ(u − m),     u = 48 000 Hz · (t − (57/90)/4fsc) + 8008·F/5
X(t) = (1/48 000 Hz) · Σ_m x_m · K(u − m),     K(v) = ∫_{−∞}^{v} κ
x′(t) = 48 000 Hz · Σ_m x_m · κ′(u − m)
```

Here u is the sample-index coordinate of A1's t_m. K is 0 for v ≤ −W and 1
for v ≥ W, where W is the kernel half-width. The sum for X is therefore a
prefix sum of codes up to m ≤ u − W, plus 2W kernel terms. The prefix sum
is formed on the integer codes in 64 bits, which is exact for any run length
(2²³ · 48 000 · 3600 < 2⁶³). The time origin X(0) = 0 is subtracted once.

**Kernel.** κ is a Kaiser-windowed sinc with cut-off at 24 kHz, normalised
so that Σ_m κ(v − m) = 1 for every v. A constant input therefore gives
y = x exactly. The design target:

- passband within 10⁻⁵ of flat (−100 dB) to 20 kHz;
- images ≤ −100 dB from 28 kHz.

By Kaiser's formulas, a transition of 8 kHz at 48 kHz (Δω = 1/6 of the
rate) and 100 dB give β = 0.1102·(100 − 8.7) = 10.06 and
N = (100 − 8)/(2.285·2π/6) ≈ 39 taps, so W = 20 samples (417 µs).
Measured on the normalised kernel (its continuous Fourier transform), that
β leaves the response 1.23 × 10⁻⁵ from flat at 20 kHz, just outside the
target; the normalisation and the equal-ripple trade of the window put
the band edge there. A scan of β at W = 20 gives:

| β | Worst deviation to 20 kHz | Worst image from 28 kHz |
|---|---------------------------|-------------------------|
| 10.06 | 1.23 × 10⁻⁵ | −100.1 dB |
| 10.25 | 1.01 × 10⁻⁵ | −101.6 dB |
| **10.4** | **7.8 × 10⁻⁶** | **−102.8 dB** |
| 10.5 | 7.5 × 10⁻⁶ | −101.0 dB |
| 10.6 | 1.50 × 10⁻⁵ | −95.7 dB |

β = 10.4 meets both targets with margin on each side (declared, from this
scan). Above 10.5 the wider transition reaches 28 kHz.

**Realisation of the kernel.** κ is held as one polynomial of degree 13
per unit interval of its argument, in z = 2f − 1 for v = i − W + f. Each
interpolates the normalised kernel at the interval's 14 Chebyshev nodes
(z_j = cos(π(j + ½)/14)), through its Chebyshev coefficients converted to
powers of z. The kernel is normalised at each node, so the 40 polynomials
sum to a polynomial equal to 1 at 14 points, which is 1 identically (to
rounding, 10⁻¹⁴). They are within 7 × 10⁻¹⁵ of the normalised kernel
(degree 11 would give 6 × 10⁻¹²). K and κ′ are the polynomials' exact
integral and derivative:

```
K(i − W + f) = Σ_{i′<i} ∫₀¹ κ_{i′} + ½·Σ_d value_d·(z^{d+1} − (−1)^{d+1})/(d + 1)
dκ/df = 2·dκ/dz
```

so K is continuous and reaches 1 at v = W.

**Evaluation.** On one 48 kHz interval [m, m + 1) of u, each output is a
polynomial in z whose coefficients are the 40 samples around it weighted
by the kernel's polynomials:

```
P(t) = X + t₁·x = S(m − W)/48 000 Hz + Σ_i x_{m+W−i}·[K_i(z)/48 000 Hz + t₁·κ_i(z)]
y(t) = x + t₁·x′ = Σ_i x_{m+W−i}·[κ_i(z) + t₁·48 000 Hz·dκ_i/df]
```

where S(m − W) is the prefix sum. The two polynomials (degrees 14 and 13)
are formed once per interval, O(2W·D), and each Fm instant costs one
Horner evaluation of each: about 1790 Fm samples share an interval.

**Position.** u_n is exact: with 48 000 Hz/4fsc = 48 000·286/(910·4.5 MHz)
and Fm = 6·4fsc,

```
u_n = (22·(15n − 57) + 8008·F·118 125) / 590 625
```

an integer over 590 625, split exactly into the interval m and its
fraction; z is rounded once.

**Images in y.** The kernel's images (≤ 10⁻⁵ from 28 kHz) are raised in y
by the pre-emphasis, |1 + jωt₁| (22 at the 47 kHz image of a 1 kHz tone).
The worst over all image frequencies is −80.4 dB of full scale, at 28 kHz.
They lie above the audio band, and the player's de-emphasis returns them
to −103 dB before its low-pass; in band the response is as above.

**The band the WAV can carry.** The WAV is band-limited to 24 kHz. The boost
|1 + jωt₁| there is finite:

| f | 1 kHz | 2.122 kHz | 10 kHz | 15 kHz | 20 kHz | 24 kHz |
|---|-------|-----------|--------|--------|--------|--------|
| \|A\| | 1.105 (+0.87 dB) | √2 (+3.0 dB) | 4.82 (+13.7 dB) | 7.14 (+17.1 dB) | 9.48 (+19.5 dB) | 11.35 (+21.1 dB) |

So a full-scale sine at f gives a peak deviation of
100 kHz · √(1 + (2πft₁)²) (A4). That reaches the §8.1 ±150 kHz limit at
f = √1.25/(2π·75 µs) = **2.37 kHz**. Above it, a full-scale tone is
over-deviation (decision 2): programme material is louder at low
frequencies, and the A4 validator checks the actual programme.

**Why Figure 5's unbounded zero needs no pole.** 1 + jωt₁ has no pole,
which no circuit can realise. A real pre-emphasis network has a pole
somewhere above the audio band, but no source gives it. With the input
band-limited to 24 kHz, the response the model computes is finite without
one. A pole at f_p would change the gain at 24 kHz by
20·log₁₀√(1 + (24 kHz/f_p)²). That is at most 0.043 dB for any
f_p ≥ 240 kHz, which is the bound stated for this approximation.

## Parameters

| Register row | Value |
|--------------|-------|
| `A3.t1` | 75 µs ± 1.5 µs |
| `A3.kernel` | Kaiser-windowed sinc, β = 10.4, W = 20 samples, normalised; degree-13 polynomial per interval; within 7.8 × 10⁻⁶ of flat to 20 kHz, images ≤ −102.8 dB from 28 kHz |
| `A3.integral` | X by exact integer prefix sum plus 2W kernel-integral terms |

## Assumptions and approximations

| Approximation | Bound |
|---------------|-------|
| No pole in Figure 5 | ≤ 0.043 dB at 24 kHz for any real pole ≥ 240 kHz |
| Kernel passband ripple | ≤ 7.8 × 10⁻⁶ to 20 kHz (−102 dB) |
| Kernel images | ≤ −102.8 dB from 28 kHz in x; in y raised by the pre-emphasis to −80.4 dB, outside any decoder's audio band and back to −103 dB after its de-emphasis |
| Kernel polynomials | within 7 × 10⁻¹⁵ of the normalised kernel |

## Input/output contract

- **In:** DA1 (channels I and II at 48 kHz, times t_m).
- **Out:** DA1′, a continuous-time description per channel: for any t,
  the pair (X(t) + t₁·x(t), y(t)), evaluated by A4 at the Fm grid
  t_n = n/Fm.

## Project YAML block

`audio_pre_emphasis`:

| Key | Type | Default | Range | IEC tolerance |
|-----|------|---------|-------|---------------|
| `t1_us` | float | 75 | 1–1000 | 73.5–76.5 (PAL Figure 5, declared for NTSC) |

## Ideal setting

t₁ = 75 µs. There is no bypass: §8.3 says "shall".

## Implementation

`src/audio_pre_emphasis/audio_pre_emphasis.cpp`: `AudioInterpolationKernel`
(the 40 polynomials, built once), `AudioPositionNumerator` and
`AudioPositionOf` (u_n exactly), and `AudioPreEmphasis`, which pulls DA1
blocks from A1 as the instants advance, keeps the 2W samples it needs and
the 64-bit prefix sums of the codes before them, and returns (P, y) per
channel (`At`) or y alone for the §8.1 scan (`DeviationAt`). P is X from
the first sample A1 delivers; A4 subtracts its value at t = 0.

## Verification

Unit tests (`tests/unit/test_audio_pre_emphasis.cpp`):

- the kernel's polynomials against the normalised windowed sinc
  (< 10⁻¹³), their sum (1 to 10⁻¹⁴) and K's continuity and end values;
- its passband (≤ 10⁻⁵ to 20 kHz) and images (≤ 10⁻⁵ from 28 kHz up to
  4 × 48 kHz), from its Fourier transform by Gauss–Legendre quadrature;
- u_n against 48 000 Hz·(n/Fm − t₀) + 8008F/5;
- a constant (y = x, P a straight line) and sines at 1 kHz and 15 kHz
  against the closed forms (y within 3 × 10⁻⁴ of A·|H| pointwise, which
  includes the images above);
- identical output for source blocks of 1, 7, 4096 and the whole input.

The plan's Task 3.1 acceptance, |1 + jωt₁| and its phase to 0.01 dB and
0.1° from 20 Hz to 20 kHz measured from θ′, is the A4 test
`DeviationFollowsThePreEmphasisResponse`.
- Independent check (plan Task 5.2; `scripts/verify_stages.py`, see
  `scripts/audio_efm_checks.py`). The ideal disc at CAV 55 mm with the DdD
  capture, recording frames 60–309 of
  `tests/functional/projects/ntsc_audio_efm_round_trip_videosynth.yaml`
  (analogue at −30 dB, with EFM). Each subcarrier's deviation is
  demodulated from the captured RF by the reference demodulator's §8 chain
  before its de-emphasis and set against the WAV. On the 20 Hz–20 kHz
  linear sweep at −20 dBFS, the transfer in 1/6-octave bands is set
  against the same band average of 100 kHz·|1 + jωt₁|, with the record
  tapered over its last 10 ms. On the multitone each tone is set against
  100 kHz·(1 + jωt₁) on its own bin:

  | f | \|1 + jωt₁\| (band) | Error, I | Error, II |
  |---|---|---|---|
  | 20 Hz | +0.000 dB | +0.0001 dB | +0.023 dB |
  | 100 Hz | +0.010 dB | +0.0001 dB | −0.013 dB |
  | 1 kHz | +0.881 dB | −0.0001 dB | −0.0004 dB |
  | 5 kHz | +8.201 dB | −0.0004 dB | +0.0006 dB |
  | 10 kHz | +13.670 dB | +0.0004 dB | −0.0005 dB |
  | 15 kHz | +16.999 dB | +0.0000 dB | +0.0001 dB |
  | 20 kHz | +19.123 dB | +0.0008 dB | −0.0001 dB |
  | Multitone, 31 Hz–19 kHz, 15 tones each | — | 0.0002 dB, 0.26° worst | 0.0003 dB, 0.31° worst |

  The tolerance is ±0.05 dB. The low bands of the sweep are the noisiest,
  because a linear sweep spends little time there.

## Diagnostic tap

None of its own. The A4 tap writes the deviation y, which is A3's output.

## Open items

- The NTSC Figure 5 transcription lacks its formula and t₁. The value
  comes from Isailović and the tolerance from the PAL figure. Raised
  upstream as
  [analogue-video-specifications#3](https://github.com/decode-orc/analogue-video-specifications/issues/3)
  (outliers plan Task 5.1; the submodule is never edited here). The issue
  also reports two transcription faults. A garbled fragment,
  `V̄_in = 1 + jω₁`, stands above Figure 6a, where Figure 5's formula
  appears to have landed. And the third image under Figure 5 (160/86,
  "First field") is the first half of Figure 6a.

## PAL (IEC 60856)

Implemented ([PAL plan](../pal-parity-plan.md) Phase 4, Task 4.2).
`AudioPositionScaleFor` derives the position below from the PAL rationals
(scale 320, origin 3, denominator 709 379, frame step 1920·709 379); a unit
test checks it against the exact rational in 128-bit integers, up to the
last sample of a 4809 s side, and A4's response test passes at PAL Fm.

### Physical process

As NTSC.

### Sources

- IEC 60856-1986 §8.3: "The audio signal prior to modulation shall have a
  pre-emphasis according to Figure 5".
- IEC 60856-1986 Figure 5, complete in the transcription: the block
  diagram, the response curve (6 dB/octave above ω₁ = 1/t₁), and
  A = V_out/V_in = 1 + jωt₁, t₁ = 75 ± 1.5 µs.

**t₁ for PAL against NTSC.** The same value and tolerance. On PAL both are
*sourced* from the standard's own figure; on NTSC the value is sourced
(Isailović) and the tolerance is this figure's, declared. IEC 60856
Amendments 1 and 2 do not change §8.3 or Figure 5.

### Model and equations

The transfer function, the closed-form integral, the kernel (β = 10.4,
W = 20, degree 13), its images and the pole bound are on the 48 kHz grid
and do not depend on the standard. They apply to PAL unchanged.

**Position.** As for NTSC, u is the sample-index coordinate of A1's t_m,
here inverted from the PAL t_m (A1, PAL):

```
u = 48 000 Hz · (t − (1/2)/4fsc) + 1920·F
```

On the Fm grid t_n = n/Fm, with Fm = 6·4fsc and 4fsc = 17 734 475 Hz =
25·709 379 Hz:

```
48 000 Hz / Fm          = 48 000/(150·709 379)     = 320/709 379
48 000 Hz · (1/2)/4fsc  = 24 000/(25·709 379)      = 960/709 379 = 3·320/709 379
1920·F                  = 320·(6·709 379)·F/709 379 = 320·4 256 274·F/709 379
```

so

```
u_n = 320·(n − 3 + 4 256 274·F) / 709 379
```

an integer over D = 709 379, split exactly into the interval m and its
fraction, with z rounded once. The −3 is the origin: ½ of a 4fsc period is
exactly 3 Fm samples, and 4 256 274 is the number of Fm samples per frame.
709 379 is odd and not a multiple of 5, so 320/709 379 is in lowest terms.
About 2216.8 Fm samples share an interval (NTSC 1790).

**int64 headroom.** The numerator N = 320·(n − 3 + 4 256 274·F) is
largest at the end of a run that ends at the end of a full side. On
the longest PAL side, 4809 s (CLV from 55 to 145 mm at 8.4 m/s; [S7](s07-recording-limiter.md#pal-iec-60856)), n ≤ Fm·4809 = 5.12 × 10¹¹ and F ≤ 25·4809 = 120 225
frames, so N ≤ 320·(5.12 × 10¹¹ + 5.12 × 10¹¹) = 3.27 × 10¹⁴, a factor
2.8 × 10⁴ below 2⁶³. A4's §8.1 scan forms 16·N: 5.2 × 10¹⁵, still a
factor 1760 below. The prefix sum's bound (2²³·48 000·4809 < 2⁶³) is the
same as NTSC's.

**The band the WAV can carry.** As NTSC: the same t₁ gives the same
|1 + jωt₁| table, and a full-scale sine reaches ±150 kHz at 2.37 kHz.

### Parameters

| Register row | NTSC | PAL |
|--------------|------|-----|
| `A3.t1` | 75 µs (Isailović) ± 1.5 µs (declared from the PAL figure) | 75 ± 1.5 µs (IEC 60856 Figure 5, sourced) |
| `A3.kernel`, `A3.integral` | as above | the same |
| `A3.position` | (22·(15n − 57) + 8008·118 125·F)/590 625 | 320·(n − 3 + 4 256 274·F)/709 379 (derived) |

### Assumptions and approximations

As NTSC.

### Input/output contract

As NTSC, with A1's PAL times; A4 evaluates DA1′ at t_n = n/Fm, PAL Fm.

### Project YAML block

As NTSC: `t1_us`, default 75, IEC tolerance 73.5–76.5 (IEC 60856
Figure 5, sourced on PAL).

### Ideal setting

t₁ = 75 µs.

### Verification

The NTSC unit tests, with these on the PAL constants (plan Task 4.2):

- u_n against 48 000 Hz·(n/Fm − (1/2)/4fsc) + 1920F, exactly as a
  rational, at F = 0, 1 and 90 000, and at the last n of a 4809 s run;
- the interval and fraction split at n = 3 (u = 1920F exactly, fraction
  0) and at n = 2 (the interval before it).

The response tests (A4's `DeviationFollowsThePreEmphasisResponse`) are
repeated at PAL Fm. The independent check (plan Task 6.4) repeats the
NTSC sweep and multitone on a PAL audio disc
(`scripts/projects/pal_audio_round_trip_videosynth.yaml`, CAV 55 mm, DdD
capture). Result (`verify_stages.py --standard pal`, 2026-12-05): the sweep's deviation, demodulated from the RF by
the reference demodulator, within 0.024 dB of 100 kHz·|1 + jωt₁| from
20 Hz to 20 kHz (0.0013 dB from 500 Hz up). Each multitone tone is
within 0.0006 dB and 0.38° of 100 kHz·(1 + jωt₁)·X.

### Diagnostic tap

None of its own, as NTSC.

### Open items

None for PAL. The NTSC open item (the NTSC Figure 5 transcription) does
not arise: the PAL figure is complete.
