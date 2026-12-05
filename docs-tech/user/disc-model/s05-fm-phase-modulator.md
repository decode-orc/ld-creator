# S5 — FM phase modulator (`fm_phase_modulator`)

## Physical process

The pre-emphasised video frequency-modulates the main carrier. The
modulator's output is a carrier whose instantaneous frequency follows the
video level.

## Sources

- IEC 60857-1986 §9.2.1: FM, positive modulation.
- §9.2.2: blanking (0 IRE) → 8.1 MHz ± 50 kHz.
- §9.2.3: sync tip (−40 IRE) to white (+100 IRE) deviation 1.7 MHz ± 35 kHz;
  white is the highest frequency.

## Model and equations

**Frequency law.** §9.2.1 makes the modulation linear FM with positive
polarity. §9.2.2 and §9.2.3 fix two points of the straight line: 0 IRE →
f_b, and a 140 IRE span → Δf_dev. So

```
f(t) = f_b + k · v(t),    k = Δf_dev / 140 IRE
```

with nominal f_b = 8.1 MHz, Δf_dev = 1.7 MHz and k = 12 142.857 Hz/IRE.
`v(t)` is the D2 signal in IRE, after S3 and S4.

| Level | IRE | Carrier |
|-------|-----|---------|
| Sync tip | −40 | 7.614 286 MHz |
| Blanking | 0 | 8.100 000 MHz |
| Black (setup) | 7.5 | 8.191 071 MHz |
| White | 100 | 9.314 286 MHz |
| Peak (code 1019) | 139.107 | 9.789 158 MHz |

Pre-emphasis overshoot extends the instantaneous range to about 4.8–12.2 MHz
for the largest steps ([S4](s04-video-pre-emphasis.md)).

**Phase.** The carrier phase is the integral of frequency:

```
φ(t) = φ₀ + 2π ∫₀ᵗ f(u) du
```

S5 outputs φ, not cos φ. Every later stage needs the times at which φ
crosses given values (S7), and these are found far more accurately from φ
than from a sampled cosine.

The requirement comes from the S7 edge-time budget: the phase error must
stay below `2π · f · 4 ps`, which is 3 × 10⁻⁴ rad at 12.2 MHz, over a whole
run.

**Integration rule (plan Task 3.4).** The increment over one Fm interval is
the integral of the degree-5 polynomial through the six samples around it:

```
φ(t_{m+1}) − φ(t_m) = 2π·h · Σⱼ cⱼ · f(t_{m−2+j}),   c = (11, −93, 802, 802, −93, 11) / 1440
```

with h = 1/Fm. The weights integrate the Lagrange polynomial through
m−2 … m+3 over [m, m+1] (exact for degree ≤ 5). For a component e^{jωt} the
rule's response divided by the exact integral is real (the rule is
symmetric about the interval's centre), so it adds no phase. Its gain error
is:

| Frequency | Gain error |
|-----------|------------|
| 0.5 MHz | 8 × 10⁻¹² |
| fsc | 1.0 × 10⁻⁶ |
| 4.2 MHz | 2.6 × 10⁻⁶ |
| 6 MHz | 2.2 × 10⁻⁵ |

That is a gain error of at most 0.0002 dB in the recorded video, well inside
the S2 passband bound. A constant input gives the same increment every
interval, so a constant level gives an exact constant frequency.

**Accumulation.** The phase is accumulated in turns as a whole number of
cycles (64-bit integer) plus a fraction in [0, 1). So the rounding error of
the sum stays at the level of one addition to a number below 1 (10⁻¹⁶ turns)
and does not grow with the run. The output φ = φ₀ + 2π·(cycles + fraction)
is rounded once, to half an ulp of φ: over a full side (3600 s,
φ ≈ 1.8 × 10¹¹ rad) that is 1.5 × 10⁻⁵ rad, or 0.3 ps at 8.1 MHz.

**Phase between samples.** D3 carries f(t_m) as well as φ(t_m). Between
samples, φ is the cubic Hermite interpolant on φ and its slope 2πf. Its
error bound, at most 1.1 × 10⁻⁴ rad, is derived in
[S2](s02-video-rate-converter.md), where it sets Fm. S7 and the carrier
diagnostic both use this interpolant.

The input is 0 IRE outside the run (as S2), so f = f_b there.

## Parameters

| Register row | Value |
|--------------|-------|
| `S5.blanking_frequency` | 8.1 MHz ± 50 kHz |
| `S5.deviation` | 1.7 MHz ± 35 kHz (sync tip → white) |
| `S5.deviation_span` | 140 IRE (fixed: −40 to +100) |
| `S5.initial_phase` | 0 rad |
| `S5.integration_rule` | (11, −93, 802, 802, −93, 11)/1440 |
| `S5.phase_interpolant` | Cubic Hermite on φ and 2πf |

## Assumptions and approximations

- The modulator is perfectly linear. §9.2 defines no linearity tolerance; a
  nonlinear modulator would need a source.
- The initial phase φ₀ is a declared choice. Any value gives a valid disc; 0
  is used so the value is documented, and the key exists so a test can show
  the decoded output does not depend on it.

## Input/output contract

- **In:** D2 (IRE at `Fm`).
- **Out:** D3 — φ(t_m) in radians and f(t_m) in Hz at `Fm`, same time
  origin, with the slice level *s* ≡ 0 (set here; S6 passes it through). For M D2 samples
  there are M + 1 D3 samples: the last is at the end of the run, so the
  interpolant covers every instant of it.

## Project YAML block

`fm_phase_modulator`:

| Key | Type | Default | Range | IEC tolerance |
|-----|------|---------|-------|---------------|
| `blanking_hz` | float | 8 100 000 | 6 000 000–10 000 000 | 8 050 000–8 150 000 |
| `deviation_hz` | float | 1 700 000 | 500 000–3 000 000 | 1 665 000–1 735 000 |
| `initial_phase_rad` | float | 0.0 | −π to π | — |

## Ideal setting

The nominal frequencies, φ₀ = 0.

## Verification

`tests/unit/test_fm_phase_modulator.cpp`:

- constant −40, 0 and 100 IRE inputs give 7.614 286, 8.1 and 9.314 286 MHz,
  measured from the slope of φ, within 1 Hz (plan Task 3.4);
- φ starts at φ₀, and *s* is 0;
- a 4.2 MHz, 50 IRE modulation matches the analytic phase within 10⁻⁶ rad;
- output identical across block sizes.

**Bessel null** (`tests/unit/test_carrier_bessel_null.cpp`, validation
plan Task 2.1). A tone of `f_m` and deviation `Δf` has the spectrum
`Σ J_n(β)·e^{i·n·ω_m·t}` about the carrier, `β = Δf/f_m`, and the carrier
vanishes at the first zero of J₀, β = 2.4048: the classic deviation
calibration. Fm = 945/11 MHz and f_b = 8.1 MHz = 33·Fm/350, so a tone of
Fm/350 (245.45 kHz) makes φ periodic in one tone period and each line
`|c_n|` of `e^{i(φ − 2π f_b t)}` an exact sum over 350 samples. A
golden-section search on the tone's amplitude finds:

| Check | Result | Acceptance |
|-------|--------|------------|
| Null against `2.4048·f_m/k`, k = 1.7 MHz / 140 IRE (§9.2.1–9.2.3) | 1 + 2.9·10⁻¹² | within 0.1 % |
| Carrier at the null | −229 dBc | below −60 dBc |
| J₁–J₄ at the null; J₀–J₄ at β = 0.5, 1.5, 3, 5 | within 10⁻¹⁰ dB | within 0.05 dB |

S7 and the ideal disc are in their notes ([S7](s07-recording-limiter.md),
Verification; [S11](s11-optical-readout.md), Verification).

**Independent check.** `scripts/verify_stages.py` (plan Task 6.2) checks the taps of real runs with tools written independently of the implementation ([scripts/README.md](../../../scripts/README.md)). One frame (a photograph with NTC-7 and FCC test
lines), CAV 55 mm. The carrier is the least-squares phase slope over each
constant-level window, measured three ways: from φ (D3), from the analytic
signal of the photocurrent (D8), and from the captured RF (`.s16`, 40 MHz,
10-bit). Windows start at least 3 µs after a transition, so S3's FIR and
S4's relaxation have settled. Worst window, against `f_b + k·v`:

| Level | Nominal | Windows | φ (D3) | Photocurrent | Captured RF | Limit |
|-------|---------|---------|--------|--------------|-------------|-------|
| Sync tip (broad pulses) | 7.614 286 MHz | 10 | < 0.001 Hz | < 0.1 Hz | +1.2 Hz | ±5 kHz |
| Blanking (VBI lines 10–16, 273–279) | 8.100 000 MHz | 14 | < 0.001 Hz | < 0.1 Hz | +0.8 Hz | ±5 kHz |
| White (NTC-7 bar, line 17) | 9.314 286 MHz | 1 | < 0.001 Hz | < 0.1 Hz | −2.9 Hz | ±5 kHz |

The D1 level in every window is the nominal IRE to 10⁻⁴. The peak and
minimum instantaneous frequency of each test pattern are in
[rf-occupancy.md](rf-occupancy.md).

## Diagnostic tap

`fm_phase_modulator`: φ as `float64` with a descriptor. The carrier
diagnostic mode (`output.mode: carrier_diagnostic`) renders `cos φ − s` from
this representation after S6 (plan Task 3.5; audio and EFM plan Task 3.5).

## Open items

None.

## PAL (IEC 60856)

Implemented ([PAL plan](../pal-parity-plan.md) Task 3.2). The frequency
law, the integration rule, the accumulation and the interpolant are NTSC's;
the two defining points, the unit and the span change. Unit tests: −600,
−300, 0 and 700 mV give 6.414286, 6.757143, 7.1 and 7.9 MHz to < 1 Hz; a
350 mV tone at 5.5 MHz is integrated within 10⁻⁶ rad of the analytic phase;
the output does not depend on the block size; the Bessel null falls at the
IEC deviation (514.72 mV for a tone at Fm/435).

### Physical process

As NTSC.

### Sources

- IEC 60856 §9.2.1: FM, positive modulation.
- §9.2.2: the 30 % blanking level → 7.1 MHz ± 50 kHz.
- §9.2.3: blanking (30 %) to white (100 %) deviation 800 ± 20 kHz; white
  is the highest frequency. Unlike IEC 60857 §9.2.3, the span is
  blanking-to-white, not sync-to-white.
- Plan Task 1.5, decision 1: D2 in mV, blanking 0 and white 700.

### Model and equations

**Frequency law.** `f(t) = f_b + k·v(t)`, with the span fixed by §9.2.3 at
blanking-to-white, 700 mV:

```
k = Δf_dev / 700 mV = 800 kHz / 700 mV = 8/7 kHz/mV = 1142.857… Hz/mV
```

against NTSC's 1.7 MHz / 140 IRE = 12 142.857 Hz/IRE. f_b, Δf_dev, the
span and the unit are standard data; the per-sample loop is the same.

| Level | mV | Carrier | f/Fm (turns per Fm sample) |
|-------|----|---------|----------------------------|
| Pilot trough, static | −600 | 6.414 286 MHz | 898 000/14 896 959 |
| Sync tip | −300 | 6.757 143 MHz (7.1 − 0.3·8/7) | 86 000/1 354 269 |
| Blanking | 0 | 7.100 000 MHz | 142 000/2 128 137 |
| White | 700 | 7.900 000 MHz | 158 000/2 128 137 |
| Peak (code 1019) | 908.333 | 8.138 095 MHz | — |

**Tolerance windows.** Over f_b = 7.1 MHz ± 50 kHz and Δf_dev =
800 ± 20 kHz, the sync tip lies in 6.698 571–6.815 714 MHz and white in
7.830–7.970 MHz.

**The pilot burst's lowest frequency.** After S4
([S4](s04-video-pre-emphasis.md#pal-iec-60856)), a settled 600 mV p-p burst
swings 5.488–8.027 MHz. At its onset it reaches 5.391 MHz (worst phase,
unbounded bandwidth) or 5.427 MHz (band-limited to 2fsc). At the §9.1.2
maximum of 660 mV p-p: 5.361 MHz settled, 5.254 MHz at onset. This is the
lowest carrier frequency PAL video produces short of an instantaneous
white-to-sync step (3.33 MHz, S4), and is the slowest carrier S7's
slice-level bounds use. NTSC's lowest is the 7.614 MHz sync tip without
overshoot.

Pre-emphasis overshoot extends the instantaneous range to 1.96–12.36 MHz
for instantaneous steps (S4).

**Phase.** As NTSC. The S7 requirement is now 2π · 12.36 MHz · δt with
the PAL budget δt = 2.6 ps ([S7](s07-recording-limiter.md#pal-iec-60856)):
2.0 × 10⁻⁴ rad.

**Integration rule.** As NTSC. Its gain error at PAL Fm (h = 1/Fm):

| Frequency | Gain error |
|-----------|------------|
| 0.5 MHz | 2 × 10⁻¹² |
| 3.75 MHz | 3.7 × 10⁻⁷ |
| fsc (4.43 MHz) | 1.0 × 10⁻⁶ |
| 5.5 MHz | 3.7 × 10⁻⁶ |
| 6 MHz | 6.2 × 10⁻⁶ |

The rule adds no phase (symmetric). A constant level gives an exact
constant increment, as NTSC.

**Accumulation.** As NTSC: whole cycles (64-bit) plus a fraction in
[0, 1). None of the increments above is a binary fraction (2 128 137 is
odd), so each addition rounds, at 10⁻¹⁶ turns, as on NTSC, whose
increments (f_b/Fm = 33/350) are not binary fractions either. The output
φ is rounded once: the longest PAL side is a CLV side from 55 to 145 mm at
the 1.4 µm minimum pitch (§4.11, §4.12, §4.15) and 8.4 m/s (§4.7.2), 4809 s,
where φ ≈ 2.2 × 10¹¹ rad lies in the same binade as NTSC's 1.8 × 10¹¹ rad.
Half an ulp is 1.5 × 10⁻⁵ rad: 0.34 ps at 7.1 MHz.

**Phase between samples.** As NTSC. The interpolant's bound at PAL Fm is
1.16 × 10⁻⁴ rad, 1.49 ps at 12.36 MHz
([S2](s02-video-rate-converter.md#pal-iec-60856)).

The input is 0 mV outside the run, so f = 7.1 MHz there.

### Parameters

| Register row | NTSC | PAL |
|--------------|------|-----|
| `S5.blanking_frequency` | 8.1 MHz ± 50 kHz | 7.1 MHz ± 50 kHz (§9.2.2) |
| `S5.deviation` | 1.7 MHz ± 35 kHz, sync tip → white | 800 ± 20 kHz, blanking → white (§9.2.3) |
| `S5.deviation_span` | 140 IRE (−40 to +100) | 700 mV (0 to 700) |
| `S5.deviation_per_unit` | 12 142.857 Hz/IRE | 8/7 kHz/mV (derived) |
| `S5.initial_phase` | 0 rad | 0 rad |
| `S5.integration_rule` | (11, −93, 802, 802, −93, 11)/1440 | same |
| `S5.phase_interpolant` | Cubic Hermite on φ and 2πf | same |

### Assumptions and approximations

As NTSC.

### Input/output contract

- **In:** D2 (mV at Fm).
- **Out:** D3, as NTSC.

### Project YAML block

`fm_phase_modulator`, PAL defaults. The meaning of `deviation_hz` follows
the standard's §9.2.3 span (sync-to-white on NTSC, blanking-to-white on
PAL), so its default and tolerance are per standard:

| Key | Default | Range | IEC tolerance |
|-----|---------|-------|---------------|
| `blanking_hz` | 7 100 000 | 6 000 000–10 000 000 | 7 050 000–7 150 000 |
| `deviation_hz` | 800 000 | 500 000–3 000 000 | 780 000–820 000 |
| `initial_phase_rad` | 0.0 | −π to π | — |

### Ideal setting

The nominal frequencies, φ₀ = 0.

### Verification

Unit tests, as NTSC with PAL values: constant −600, −300, 0 and 700 mV
give 6.414 286, 6.757 143, 7.1 and 7.9 MHz from the slope of φ, within
1 Hz; a 5.5 MHz, 350 mV modulation matches the analytic phase within
10⁻⁶ rad; output identical across block sizes.

**Bessel null.** The NTSC test relies on f_b/Fm = 33/350. At PAL Fm the
nominal f_b/Fm = 142 000/2 128 137, whose period is 2 128 137 samples
(20 ms), too long for the test. The test sets `blanking_hz` to
Fm/15 = 7 093 790 Hz, inside §9.2.2's ± 50 kHz, and a tone of
Fm/435 = 244 613.448… Hz, so that φ is periodic in 435 samples
(f_b · 435/Fm = 29) and each line `|c_n|` is an exact sum over 435
samples. The null is at a tone amplitude of 2.4048·f_m/k = 514.72 mV, with
the NTSC acceptance limits.

Independent check (plan Task 6.2): as NTSC, on a PAL frame, the carrier
from φ, the photocurrent and the captured RF in constant-level windows at
sync tip (broad pulses, between pilot bursts), blanking and white (VITS
line 19 bar), against `f_b + k·v`, limit ±5 kHz; and the pilot burst's
lowest instantaneous frequency on the `fm_phase_modulator` tap against
the S4 prediction for the burst's measured D1 amplitude.
Result (`verify_stages.py --standard pal`, 2026-12-05): sync tip (10 windows) +0.000 Hz from φ, +0.0
from the photocurrent, +4.9 Hz from the RF; blanking (18) −1.4 Hz at
most; white (1, line 19) +44.3 Hz from the RF. The pilot's lowest carrier
mid-burst is 5.6292 MHz, within 1.9 kHz of f_b + k·min of D2b's
components through H. Its lowest anywhere, at a burst's onset, is
5.464 MHz ([RF occupancy](rf-occupancy.md#pal-iec-60856)).

### Diagnostic tap

As NTSC.

### Open items

1. The broad pulses carry a pilot burst too (Figure 6iii): 13.5 periods
   (3.6 µs) from 0.5 µs after the edge, and up to 100 periods (26.7 µs)
   at the producer's option. A sync-tip window for the independent check
   is the rest of each broad pulse (about 23 µs), and does not exist if
   videosynth uses 100 periods (plan Task 1.6).
