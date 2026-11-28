# E2 — EFM signal shaper (`efm_signal_shaper`)

## Physical process

Before the EFM signal modulates the carrier, it is low-pass filtered to keep
it below the analogue subcarriers, with a group-delay pre-distortion that
compensates the player's own low-pass. It is also high-pass filtered and
given the shelving response of Figure 24.

## Sources

- IEC 60857 Amendment 2:
  - §13.1.1, the chain: low-pass (§13.1.2), high-pass and pre-emphasis
    (Figure 24), then symmetrical double-edge PWM;
  - §13.1.2, the low-pass, with these limits relative to 0.5 MHz:

    | | Requirement |
    |---|---|
    | Magnitude | up to 1.6 MHz ±0.5 dB; 1.75 MHz −3 ± 0.5 dB; 2 MHz −26 ± 2 dB; above 2.3 MHz < −50 dB |
    | Group delay | below 0.5 MHz 0 ± 20 ns; 0.8 MHz −50 ± 20 ns; 1 MHz −100 ± 50 ns; 1.2 MHz −180 ± 50 ns; 1.4 MHz −350 ± 75 ns ("a pre-distortion for the low-pass filter of the player") |

  - Figure 23, "Recommended low-pass filter part values": the schematic,
    the normalised component table, and F_c = 1.75 MHz. Its note says
    "for the low-pass filter in the player parts C1 through C7 and L1, L2
    and L3 are recommended";
  - Figure 24: high-pass A = jωt₁/(1 + jωt₁), t₁ = 75 ± 5 µs;
    "pre-emphasis" A = (1 + jωt₃)/(1 + jωt₂), t₂ = 5 ± 0.1 µs,
    t₃ = 318 ± 6 ns;
  - Figure 22, the order: low-pass, then pre-emphasis, then high-pass.
- Figure 24's plot rises at 1/t₁, is flat, falls from 1/t₂ and is flat
  again from 1/t₃. So the "pre-emphasis" is a falling shelf of
  t₂/t₃ = 15.7 (−23.9 dB) between 31.8 kHz and 500 kHz. The formula with
  t₂ > t₃ matches the plot; it is not a transcription swap.

## Model and equations

**Transfer function.**

```
H_E(s) = H_LP(s) · s·t₁/(1 + s·t₁) · (1 + s·t₃)/(1 + s·t₂)
```

The three are linear and time-invariant, so their order does not matter.
The input is the NRZ level u(t) = ±1 from E1, or 0 outside the EFM. The
output is e(t). Its scale is fixed by H_E as written: the low-pass is 0 dB
in its passband. The level on the disc is set by a_E in S6.

**H_LP from the Figure 23 netlist.** Read as a doubly terminated ladder in
normalised units, with source and load of 1 Ω. The centre-tapped coils
T1–T4 are tightly coupled (k = 1), with the table value the whole coil's
inductance.

**Frequency normalisation.** Figure 23 gives only "F_c = 1.75 MHz", and
§13.1.2 puts the whole filter's −3 dB point at 1.75 MHz. So the frequency
of the table's ω = 1 is the one that puts the whole chain's −3 dB
(relative to 0.5 MHz) at 1.75 MHz: **1.7302 MHz** (derived). Reading ω = 1
as 1.75 MHz itself scales every frequency 1.1 % too high. That puts −3 dB
at 1.77 MHz (−1.82 dB at 1.75 MHz) and appears to break the table. The
elliptic ladder alone is not the reference, since the bridged-T and the
all-pass sections are part of the recorder's filter (Figure 22 has one
low-pass block).

| Part | Elements | What it is |
|------|----------|-----------|
| Elliptic low-pass, order 7 | C1, L1∥C2, C3, L2∥C4, C5, L3∥C6, C7 | Transmission zeros at 2.186 MHz (L3C6), 2.492 MHz (L2C4) and 4.127 MHz (L1C2) |
| Bridged-T | bridge C8; arms R1, R2; shunt R3 + L4 | Not an all-pass: an amplitude equaliser that rises by 0.53 dB from 0.5 to 1.6 MHz. It also corrects the delay near 0.1 MHz |
| Four type-A all-pass sections | C9/T1/C10/L5, C11/T2/C12/L6, C13/T3/C14/L7, C15/T4/C16/L8 | Constant-resistance bridged-T with a centre-tapped coil. Each satisfies the dual pairs (C9 = L5, C10 = T1 and so on); \|H\| = 1 to 10⁻⁶ |
| Two type-B all-pass sections | L9∥C17 with C18, C19, L10; L11∥C20 with C21, C22, L12 | Bridged-T with equal series capacitors (C18 = C19 = L9/2, C21 = C22 = L12/2); \|H\| = 1 to 10⁻⁶ |

The all-pass sections, each (s² − (ω₀/Q)s + ω₀²)/(s² + (ω₀/Q)s + ω₀²),
fitted from the netlist:

| Section | f₀ (MHz) | Q | Delay at DC (ns) |
|---------|----------|---|------------------|
| T1 | 0.3703 | 0.534 | 1609 |
| T2 | 0.5224 | 0.761 | 801 |
| T3 | 0.7416 | 1.086 | 395 |
| T4 | 0.9836 | 1.451 | 223 |
| L9 | 1.2289 | 1.863 | 139 |
| L11 | 1.4788 | 2.442 | 88 |

So the reading of the coils is confirmed by the result: with k = 1 and the
table values, every section is exactly all-pass.

**Check against §13.1.2.** By nodal analysis of the netlist
(`scripts/audio_efm_derivations.py lowpass`), relative to 0.5 MHz. Each
column is normalised so that its own −3 dB falls at 1.75 MHz (ω = 1 at
1.7302 MHz with the bridged-T, 1.7390 MHz without):

| | Requirement | Whole netlist | Without the bridged-T C8/R1–R3/L4 |
|---|---|---|---|
| Passband to 1.6 MHz | ±0.5 dB | −0.21 … +0.509 dB (peak at 1.55 MHz) | −0.04 … +0.004 dB |
| 1.75 MHz | −3 ± 0.5 dB | −3.00 dB (by the normalisation) | −3.00 dB (by the normalisation) |
| 2 MHz | −26 ± 2 dB | −27.96 dB | −27.40 dB |
| Above 2.3 MHz | < −50 dB | stop-band peaks −49.92 dB at 3.00 MHz, −49.63 dB at 7.83 MHz | −50.63 dB at 3.02 MHz, −50.42 dB at 7.86 MHz |
| Delay at 0.1 MHz | 0 ± 20 ns | +16.5 ns | **+26.1 ns** |
| Delay at 0.8 MHz | −50 ± 20 ns | −39.8 ns | −45.7 ns |
| Delay at 1.0 MHz | −100 ± 50 ns | −87.7 ns | −94.8 ns |
| Delay at 1.2 MHz | −180 ± 50 ns | −174.0 ns | −180.2 ns |
| Delay at 1.4 MHz | −350 ± 75 ns | −345.6 ns | −346.4 ns |

The whole netlist meets the table at every delay point, at 1.75 MHz and at
2 MHz. It misses only by amounts the table's four-digit component values
account for:

- the passband peaks 0.009 dB above +0.5 dB;
- the stop band reaches −49.9 and −49.6 dB, 0.1 and 0.4 dB short of −50.

Its ladder alone is a −50.4 dB elliptic design, and the bridged-T's
high-frequency rise of about 0.8 dB uses up that margin. Without the
bridged-T, the delay at 0.1 MHz fails by 6 ns, so the bridged-T is part of
the intended filter. **The model uses the whole netlist as drawn, with
ω = 1 at 1.7302 MHz.** The two marginal points are recorded as departures
of the recommended network, not corrected. A fit to the table would have
no source for its shape between the table points.

**Figure 24.** First-order sections with t₁ = 75 µs, t₂ = 5 µs and
t₃ = 318 ns. The shelf passes the EFM's low-frequency content, which
Figure 25 shows as the strongest part of the EFM spectrum.

**Realisation (candidate).** H_E is rational, of order 23:
7 + 2 + 4 × 2 + 2 × 2 + 1 + 1. Its relative degree is 1, since
the odd-order elliptic falls as 1/ω, so e(t) is continuous and e′(t) jumps
at each NRZ transition. The NRZ is piecewise constant, so with a
state-space realisation (A, B, C) the state propagates exactly between
events, the transitions and the Fm samples:

```
x(t + Δ) = e^{AΔ}·x(t) + A⁻¹(e^{AΔ} − I)·B·u,     e = C·x,     e′ = C·(A·x + B·u)
```

Every event lies on the 1/(3773·Fm) grid (E1), so Δ takes values from a
finite set, and e^{AΔ} is tabulated once per run. This is exact apart from
rounding, and it never samples the 4.32 Mbit/s NRZ. The plan's alternative,
a sum of closed-form step responses, is the same computation in partial
fractions, and is worse conditioned at order 23.

**The kink, and what S7 needs.** At a transition, e′ jumps by 2·g, where
g = lim ω·|H_E(jω)| = 1.45 × 10⁴ s⁻¹. After S6's a_E ≈ 1.95 (S6 note),
that is a jump in s′ of 5.7 × 10⁴ s⁻¹. A cubic Hermite interpolant across
it would err by about Δs′·h/4 ≈ 1.7 × 10⁻⁴ in s within one Fm interval
(h = 11.6 ns). That is about 6 ps of edge time, beyond the 4 ps S7 budget.
So E2 also outputs each transition with s's value and one-sided slopes
there, and S7 splits the interval at it (S7 note). There is at most one
transition per Fm interval: runs are ≥ 3 bits = 694 ns.

**Bound on |e|.** For the digital-silence stream (60 NTSC frames from the
pinned videosynth, after the high-pass has settled), the whole netlist
gives peak |e| = 0.359 and rms 0.130. The worst case over all NRZ sequences, ‖h_E‖₁ = 1.53, is not
reachable under the EFM run-length and DSV rules. S6 therefore checks |s|
at run time instead of relying on a bound.

## Parameters

| Register row | Value |
|--------------|-------|
| `E2.lowpass` | Figure 23 netlist as drawn, 1 Ω terminations, k = 1, ω = 1 at 1.7302 MHz (whole filter −3 dB at F_c = 1.75 MHz) |
| `E2.hp_t1` | 75 µs ± 5 µs |
| `E2.pe_t2` | 5 µs ± 0.1 µs |
| `E2.pe_t3` | 318 ns ± 6 ns |
| `E2.propagation` | exact state-space propagation on the 1/(3773·Fm) grid |

## Assumptions and approximations

| Approximation | Bound |
|---------------|-------|
| Ideal components with the Figure 23 values, tightly coupled coils | Each all-pass is exactly all-pass, which confirms the reading. Component tolerances are not given |
| Exact propagation | Rounding only. e^{AΔ} to 10⁻¹⁴ relative |

## Input/output contract

- **In:** DE1.
- **Out:** **DE2**: e and e′ at the Fm grid t_n = n/Fm, and for each
  transition its time, e and the one-sided slopes e′(t⁻) and e′(t⁺).

## Project YAML block

`efm_signal_shaper`:

| Key | Type | Default | Range | IEC tolerance |
|-----|------|---------|-------|---------------|
| `high_pass_t1_us` | float | 75 | 1–1000 | 70–80 |
| `pre_emphasis_t2_us` | float | 5 | 0.1–100 | 4.9–5.1 |
| `pre_emphasis_t3_ns` | float | 318 | 10–5000 | 312–324 |

`pre_emphasis_t2_us` × 1000 must be greater than `pre_emphasis_t3_ns`.
The low-pass has no keys: it is the Figure 23 network.

## Ideal setting

The nominal Figure 23 and Figure 24 responses.

## Verification

- Unit tests:
  - the state-space response against the nodal analysis of the netlist at
    0.1–6 MHz, to 10⁻⁶, with ω = 1 at 1.7302 MHz;
  - the §13.1.2 table;
  - e for a single step and for a periodic T3/T11 pattern against closed
    forms;
  - identical output for any block split.
- Independent check (plan Task 5.4): the EFM spectrum taken from the RF
  against |H_E|² times the NRZ spectrum.

## Diagnostic tap

`efm_signal_shaper`: e at Fm (`float64`).

## Open items

- The netlist's two marginal departures from §13.1.2: the passband at
  +0.509 dB, and the stop band at −49.9 dB (3.0 MHz) and −49.6 dB
  (7.8 MHz). They are kept, not corrected.
- The component tolerances of Figure 23 are not given, so no tolerance
  sweep of the low-pass is defined.
