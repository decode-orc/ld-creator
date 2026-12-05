# S2 — Video rate converter (`video_rate_converter`)

## Physical process

None on the real disc: mastering electronics are analogue, and the signal is
continuous. This stage exists because the model represents that continuous
signal by samples at a **modelling rate** `Fm` that is high enough for S3–S7.
Its only job is to add no error of its own beyond a stated bound.

## Sources

- Sampling theorem: D1 is a 4fsc sampling of a signal band-limited below
  2fsc ≈ 7.16 MHz, so it determines a unique band-limited continuous signal.
- S5 and S7 notes, which set the accuracy that `Fm` must support.

## Model and equations

`x(t)` is the band-limited signal defined by the D1 samples. S2 produces
`x(t_m)` at `t_m = m / Fm` (same time origin as D1) by band-limited
interpolation, against two requirements:

1. **Passband:** magnitude error below 0.01 dB and group-delay error below
   0.1 ns from 0 to 6 MHz. This is a tenth of S3's ±0.1 dB, a fifth of
   S4's 0.05 dB allowance and far inside the §9.1.7 delay tolerances
   (±15 ns and wider), so S2 never dominates them.
2. **Edge timing:** the edge-time error that S2, S5 and S7 add together is
   inside the 4 ps budget derived in [S7](s07-recording-limiter.md).

### The modelling rate

**Fm = 24 fsc = 6 × 4fsc = 945/11 MHz ≈ 85.909 MHz**, so there are exactly 6
D2 samples per D1 sample and 2 866 500 per frame.

The rate is set by requirement 2. S7 finds pit edges, and the carrier
diagnostic renders the carrier, from φ between D3 samples. D3 carries φ and
its slope 2πf at every sample (S5), and φ between them is the **cubic
Hermite interpolant** of those values. Its error on an interval of length
h = 1/Fm is at most (de Boor, *A Practical Guide to Splines*, ch. II)

```
|φ(t) − φ_H(t)| ≤ h⁴/384 · max |φ⁗|
```

φ⁗ = 2π·Δf‴, where Δf(t) = f(t) − f_b = k·v(t) is the frequency deviation.
Δf is band-limited to B = 2fsc = 7.16 MHz, because the D1 input is a 4fsc
sampling and S3–S4 are linear filters. For video between sync tip and white, its
largest value is the pre-emphasis overshoot of a sync-to-white step,
4.05 MHz (12.15 MHz − 8.1 MHz; see [S4](s04-video-pre-emphasis.md)). Bernstein's inequality for a signal
band-limited to B gives |Δf‴| ≤ (2πB)³·max|Δf|, so

```
max |φ⁗| ≤ 2π · (2π · 7.16 MHz)³ · 4.05 MHz = 2.32 × 10³⁰ rad/s⁴
```

| Fm | Phase error bound | Edge-time error at 12.15 MHz | Share of the 4 ps budget |
|----|-------------------|------------------------------|--------------------------|
| 4 × 4fsc = 57.27 MHz | 5.6 × 10⁻⁴ rad | 7.4 ps | 184 % |
| 5 × 4fsc = 71.59 MHz | 2.3 × 10⁻⁴ rad | 3.0 ps | 75 % |
| **6 × 4fsc = 85.91 MHz** | **1.1 × 10⁻⁴ rad** | **1.45 ps** | **36 %** |

The edge-time error is δφ/(2πf). 6 × 4fsc is the lowest integer multiple of
4fsc that leaves more than half of the budget for S2's own error and S5's
integration and rounding, which are below. The bound is the worst case the
4fsc input allows. For video band-limited to 4.2 MHz (SMPTE 170M), it is a
factor of (4.2/7.16)³ = 0.2 smaller. The §9.2.3 deviation tolerance,
±35 kHz (2.9 IRE), is 29 times looser than the 0.1 IRE behind the edge
budget, so the edge budget is the requirement that sets Fm.

An integer multiple of 4fsc keeps the time grids exactly rational:
output sample m sits at u_m = (15m − 57)/90 input samples, so the
interpolator has 6 fixed phases. Fm/40 MHz = 189/88 is also exact, so the
capture grid is (S13 and the carrier diagnostic).

### The interpolation kernel

A Kaiser-windowed sinc with its cut-off at the input Nyquist frequency 2fsc:

```
k(x) = sinc(x) · I₀(β·√(1 − (x/20)²)) / I₀(β),   |x| ≤ 20,   β = 9
```

x is in input sample periods (Kaiser, 1974). Output sample m is
Σⱼ k(u_m − n_j)·x[n_j] over the 40 input samples nearest u_m. Each phase's
40 weights are divided by their sum, so the DC gain is 1 to rounding. sin
and I₀ are computed from basic arithmetic only (`src/dsp/`), so the weights
are the same on every host. Samples outside the run are taken as 0 IRE.
That is blanking, the level that ends line 525 before line 1.

Measured responses of the 6 phases, and of the combined interpolator for its
images:

| Property | Requirement | Realised |
|----------|-------------|----------|
| Magnitude, 0–6 MHz | ≤ 0.01 dB | ≤ 0.0005 dB |
| Group delay, 0–6 MHz | ≤ 0.1 ns | ≤ 0.079 ns |
| Images, 8.32 MHz (4fsc − 6 MHz) upwards | — | ≥ 91.5 dB down |

An image 91.5 dB below a 140 IRE signal is 0.004 IRE. After the
pre-emphasis gain of at most 2.67 it shifts the carrier by at most 120 Hz,
a tenth of the 1 214 Hz behind the edge budget.

Cost: 40 multiply-adds per output sample.

## Assumptions and approximations

- The 4fsc input has no content above 2fsc. videosynth generates at 4fsc, so
  this holds by construction. Content between 6 MHz and 2fsc is attenuated
  by the kernel's transition band; NTSC video has none (SMPTE 170M, 4.2 MHz).
- The finite interpolation kernel is the only error source. Its realised
  error is in the table above.

## Input/output contract

- **In:** D1 (IRE at 4fsc).
- **Out:** D2 (IRE at `Fm`), same time origin. Output sample 0 is at `t = 0`;
  there are exactly 6 output samples per input sample.

## Project YAML block

None. The stage has no settings.

## Ideal setting

The stage is always the ideal resampler.

## Verification

`tests/unit/test_video_rate_converter.cpp`:

- sinusoids at 0.5, 3.58 and 4.2 MHz at 4fsc, converted to `Fm`, fitted
  by least squares: gain within 0.01 dB, delay within 0.1 ns, and residual
  below 10⁻⁴ of the amplitude (plan Task 3.1);
- unit DC gain of every phase, and a constant level reproduced;
- identical output for block sizes from 1 sample upwards.

## Diagnostic tap

`video_rate_converter`: D2 as `float64` with a descriptor.

## Open items

None.

## PAL (IEC 60856)

Implemented ([PAL plan](../pal-parity-plan.md) Task 3.1). The stage, the
kernel and the requirements are the same; the rate, the phases and the
bound change. Unit tests: sinusoids at 0.5 MHz, fsc and 5.5 MHz meet
requirement 1 at Fm = 106 406 850 Hz; the six phases have unit DC gain and
phase 3 copies its input sample (to 10⁻¹⁵); the output does not depend on
the block size. PAL samples are in mV (blanking 0, white 700,
sync −300; plan Task 1.5, decision 1).

### Physical process

As NTSC.

### Sources

- The same as NTSC: the sampling theorem; S5 and S7 notes.
- IEC 60856 §9.1.2: the 240 fH pilot burst on sync, peak-to-peak 6/7 of
  blanking-to-white (600 mV).
- IEC 60856 §9.2.2–§9.2.4: 7.1 MHz at blanking, 800 kHz to white, and the
  Figure 12 pre-emphasis, t₁ = 400 ns, t₂ = 100 ns.
- CVBS spec, PAL preset: 4fsc = 17 734 475 Hz, 709 379 samples per frame,
  sample origin midway between two samples.

### Model and equations

D1 sample n is at `t = (n + ½)/4fsc`, with `t = 0` at 0H of line 1
([S1](s01-cvbs-input.md#pal-iec-60856)). S2 produces `x(t_m)` at
`t_m = m/Fm` against the NTSC requirements: passband 0–6 MHz, which covers
the PAL video band of 5.5 MHz (plan Task 1.5, decision 3), and the S7 edge
budget.

**Fm = 6 × 4fsc = 106 406 850 Hz** (plan Task 1.5, decision 2): 6 D2
samples per D1 sample, 4 256 274 per frame. Output sample m sits at

```
u_m = m/6 − 1/2 = (m − 3)/6 input samples
```

so the interpolator has 6 fixed phases, as on NTSC. The exact ratios to the
other grids, all checked with exact rational arithmetic:

| Ratio | Value | Used by |
|-------|-------|---------|
| Fm / 4fsc | 6 | S2 |
| Fm / frame rate | 4 256 274 | disc run |
| Fr / Fm (Fr = 80 MHz) | 1 600 000 / 2 128 137 | S11 |
| 40 MHz / Fm | 800 000 / 2 128 137 | S13, carrier diagnostic |

2 128 137 is odd and not a multiple of 5, so both fractions are in lowest
terms. Over the longest PAL side, 4809 s (CLV from 55 to 145 mm at 8.4 m/s;
[S7](s07-recording-limiter.md#pal-iec-60856)), `m` reaches 5.1 × 10¹¹ and
`m · 1 600 000` reaches 8.2 × 10¹⁷, inside int64's 9.2 × 10¹⁸.

**The bound.** As on NTSC, the cubic Hermite interpolant of φ errs by at
most h⁴/384 · max|φ⁗|, with |φ⁗| ≤ 2π(2πB)³ max|Δf| (Bernstein).

- B = 2fsc = 8.867 MHz, the band of a 4fsc input.
- The largest |Δf| is a pre-emphasised step from the pilot burst's trough
  to white. The burst puts sync between −600 and 0 mV. The Figure 12
  pre-emphasis passes a step with gain t₁/t₂ = 4 at its leading edge
  ([S4](s04-video-pre-emphasis.md#pal-iec-60856)), so a step from −600 to
  700 mV peaks at −600 + 4 · 1300 = 4600 mV: 7.1 MHz + 4600 · 8/7 kHz =
  12.36 MHz, and Δf = 5.26 MHz. The reverse step reaches −4500 mV,
  Δf = −5.14 MHz. Without the burst, sync-to-white gives 4.23 MHz.

```
max |φ⁗| ≤ 2π · (2π · 8.867 MHz)³ · 5.26 MHz = 5.71 × 10³⁰ rad/s⁴
```

| Fm | Phase error bound | Edge-time error at 12.36 MHz | Share of the PAL 2.6 ps budget |
|----|-------------------|------------------------------|--------------------------------|
| 4 × 4fsc = 70.94 MHz | 5.9 × 10⁻⁴ rad | 7.6 ps | 289 % |
| 5 × 4fsc = 88.67 MHz | 2.4 × 10⁻⁴ rad | 3.1 ps | 118 % |
| **6 × 4fsc = 106.41 MHz** | **1.16 × 10⁻⁴ rad** | **1.49 ps** | **57 %** |
| 7 × 4fsc = 124.14 MHz | 6.3 × 10⁻⁵ rad | 0.80 ps | 31 % |

The edge time is converted at the peak frequency, as on NTSC. The PAL
budget is tighter than NTSC's 4 ps. It is derived the same way, from a
tenth of the level threshold: 0.7 mV is 800 Hz of carrier, against NTSC's
1214 Hz for 0.1 IRE ([S7](s07-recording-limiter.md#pal-iec-60856)).
6 × 4fsc meets it, but it does not leave half the budget as it does on
NTSC. With S5's phase rounding (0.39 ps) and the edge-time rounding at
4809 s (0.45 ps), the video-only total is 2.34 ps, 89 % of the budget;
with EFM it is 2.52 ps, 96 %. 5 × 4fsc fails on S2's error alone. The
user kept 6 × 4fsc with this margin (plan Task 1.5). The bound is a worst case:
real video does not step from the burst's trough to white, since the back
porch lies between them.

**The kernel** is NTSC's, unchanged: the Kaiser-windowed sinc with x in
input sample periods, 40 taps, β = 9 and each phase normalised to unit DC
gain. In input-normalised frequency the PAL passband (6 MHz / 4fsc = 0.34)
lies further below the cut-off than NTSC's (0.42), and its images begin
higher (0.66 against 0.58). Computed from the kernel's definition, for the
6 phases and the combined interpolator:

| Property | Requirement | Computed (PAL) | Computed (NTSC, same method) |
|----------|-------------|----------------|------------------------------|
| Magnitude, 0–6 MHz | ≤ 0.01 dB | ≤ 0.0003 dB | ≤ 0.0005 dB |
| Group delay, 0–6 MHz | ≤ 0.1 ns | ≤ 0.016 ns | ≤ 0.07 ns |
| Images, 11.73 MHz (4fsc − 6 MHz) upwards | — | ≥ 96.8 dB down | ≥ 91.5 dB down (from 8.32 MHz) |

An image 96.8 dB below 1000 mV is 0.015 mV. After the pre-emphasis gain of
at most 4, it moves the carrier by at most 66 Hz.

Samples outside the run are taken as 0 mV, blanking: the level that ends
line 625, after its second equalising pulse, before line 1.

Cost: 40 multiply-adds per output sample, as on NTSC. A PAL second has
1.239 times NTSC's Fm samples, and a PAL frame 1.485 times.

### Parameters

Register rows `S2.modelling_rate` and `S2.kernel`, PAL values.

### Assumptions and approximations

As NTSC. The 4fsc input has no content above 2fsc = 8.87 MHz. PAL content
between 6 MHz and 2fsc is attenuated by the kernel's transition band; the
PAL video band is 5.5 MHz.

### Input/output contract

- **In:** D1 (mV at 4fsc, sample n at `t = (n + ½)/4fsc`).
- **Out:** D2 (mV at `Fm`), same time origin, 6 output samples per input
  sample. Output sample 0 is at `t = 0`.

### Project YAML block

None.

### Ideal setting

As NTSC.

### Verification

As NTSC, with PAL cases in `tests/unit/test_video_rate_converter.cpp`:
sinusoids at 0.5, 4.43 and 5.5 MHz at PAL 4fsc, fitted against the same
limits, and the 6 PAL phases' unit DC gain (plan Task 3.1). The
computed responses above become measured ones.

### Diagnostic tap

As NTSC; the descriptor records the standard and the PAL `Fm`.

### Open items

None. The user kept 6 × 4fsc at the 2.6 ps budget, with the ±7 mV PAL
level threshold (plan Task 1.5). 7 × 4fsc would use 31 % for S2, at about
17 % more cost.
