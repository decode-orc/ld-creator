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

- passband ripple ≤ 10⁻⁵ (−100 dB) to 20 kHz;
- images ≤ −100 dB from 28 kHz.

By Kaiser's formulas, a transition of 8 kHz at 48 kHz (Δω = 1/6 of the
rate) and 100 dB give β = 0.1102·(100 − 8.7) = 10.06 and
N = (100 − 8)/(2.285·2π/6) ≈ 39 taps, so W = 20 samples (417 µs). The
response is checked by a unit test, and the kernel is tabulated (S2's
method) with the error bound shown there. K and κ′ come from the same
table: K by Gauss–Legendre integration of each table interval, and κ′ in
closed form.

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
| `A3.kernel` | Kaiser-windowed sinc, β = 10.06, W = 20 samples, flat ≤ 10⁻⁵ to 20 kHz |
| `A3.integral` | X by exact integer prefix sum plus 2W kernel-integral terms |

## Assumptions and approximations

| Approximation | Bound |
|---------------|-------|
| No pole in Figure 5 | ≤ 0.043 dB at 24 kHz for any real pole ≥ 240 kHz |
| Kernel passband ripple | ≤ 10⁻⁵ to 20 kHz (−100 dB) |
| Kernel images | ≤ −100 dB from 28 kHz, outside any decoder's audio band |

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

## Verification

- Unit tests: y and the phase pair for a constant, a ramp and a sine at
  1 kHz and 15 kHz, against the closed forms; the kernel's passband and
  stopband against the design targets.
- Independent check (plan Task 5.2): the A4 deviation of a tone sweep,
  measured from the RF, against 100 kHz · |1 + jωt₁|.

## Diagnostic tap

None of its own. The A4 tap writes the deviation y, which is A3's output.

## Open items

- The NTSC Figure 5 transcription lacks its formula and t₁. The value
  comes from Isailović and the tolerance from the PAL figure. To be raised
  with the upstream `analogue-video-specifications` repository (the
  submodule is never edited here).
