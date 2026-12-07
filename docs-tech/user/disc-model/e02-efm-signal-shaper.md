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

**Realisation.** H_E is rational, of order 23:
7 + 2 + 4 × 2 + 2 × 2 + 1 + 1. Its relative degree is 1, since
the odd-order elliptic falls as 1/ω, so e(t) is continuous and e′(t) jumps
at each NRZ transition. Its 23 poles are simple and well apart, so H_E is
exactly a sum of partial fractions,

```
H_E(s) = Σ r_i / (s − p_i),     g = lim s·H_E(s) = Σ r_i
```

with 13 modes: the front's real pole, ten conjugate pairs (four of the
front, six of the all-pass sections), −1/t₁ and −1/t₂. The NRZ u(t) is
piecewise constant, so each mode z′ = p·z + u propagates exactly between
events, the level changes and the Fm samples:

```
z(t + Δ) = e^{pΔ}·z(t) + u·(e^{pΔ} − 1)/p,
e = Σ w·Re(r·z),   e′ = Σ w·Re(r·(p·z + u)),   w = 2 for a pair, 1 if real
```

This is exact apart from rounding, and it never samples the 4.32 Mbit/s
NRZ.

- **Poles.** The front section (the ladder and the bridged-T, 9 states:
  the node voltages and the currents in L1–L4, with the resistive node of
  R1–R3 eliminated) is a pencil s·M − A. Its nine poles are the roots of
  det(s·M − A), found together by the Aberth–Ehrlich iteration, whose
  Newton step is 1/trace((s·M − A)⁻¹·M), so no polynomial is formed. The
  all-pass poles follow from their quadratics.
- **Residues.** Each by the trapezoidal rule on a circle about its pole, a
  quarter of the way to the nearest other pole (64 points): exact for the
  pole's own term, and (1/4)⁶⁴ for the rest. The sum reproduces the factors
  to 10⁻¹² at 1 kHz–5 MHz, and g = 14 500.73 s⁻¹. A key that puts t₁ or t₂
  within 0.1 % of another pole is refused, since the partial fractions would
  lose accuracy there.
- **Conditioning.** Σ|r_i/Re p_i| = 160, so the modes' terms cancel to e
  with a rounding error of about 10⁻¹⁴ (measured: 3 × 10⁻¹³ at the end of a
  4.7 ms step response). The plan's dense e^{AΔ} realisation would cost
  O(23²) per sample against O(13) here.
- **The grid.** Every event lies on a grid of 1/(18 865·Fm) = 0.62 ps: bit b
  is at grid position 71 687 + 375 000·b − 18 865·2 866 500·F, since the
  datum is 19/5 Fm samples after 0H and Fm/f_bit = 75 000/3773 (E1 note,
  "Run times", whose 1/(3773·Fm) grid is offset by 0.8 of a sample). Each
  step's Δ is an exact integer, and e^{pΔ} is formed from it with the
  portable exponential, sine and cosine (one evaluation per mode per
  transition, about 0.9 million per second of disc). The step of one Fm
  interval is computed once.

**Cutoff tolerance (audio and EFM plan Task 8.2, decided with the user).**
Figure 23 gives no component tolerances, so the network's shape has none.
For the tolerance sweep, `low_pass_cutoff_mhz` = F_c scales the whole
network in frequency: ω = 1 moves to 1.7302 MHz × F_c/1.75 MHz, and so the
point the nominal network puts at −3 dB (1.75 MHz) moves to F_c. The
tolerance is the range of F_c that keeps every §13.1.2 point the nominal
network meets inside its limit: the 1.75 MHz and 2 MHz levels relative to
0.5 MHz, and the five group-delay points. The two points the network misses
as drawn, the passband peak and the stop band, are accepted departures and
take no part. Each point's range is found by bisection on the netlist
(`scripts/audio_efm_derivations.py lowpass-cutoff`, searching ±10 %
about 1.75 MHz):

| §13.1.2 point | Limit | F_c that keeps it inside |
|---------------|-------|--------------------------|
| 1.75 MHz level | −3 ± 0.5 dB | 1.74278–1.75788 MHz |
| 2 MHz level | −26 ± 2 dB | 1.74968–1.78113 MHz |
| Delay at 0.1 MHz | 0 ± 20 ns | 1.66465 MHz to beyond +10 % |
| Delay at 0.8 MHz | −50 ± 20 ns | beyond −10 % to 1.88809 MHz |
| Delay at 1.0 MHz | −100 ± 50 ns | beyond ±10 % on both sides |
| Delay at 1.2 MHz | −180 ± 50 ns | 1.65887–1.86734 MHz |
| Delay at 1.4 MHz | −350 ± 75 ns | 1.69359–1.82475 MHz |

The intersection is 1.74968–1.75788 MHz, rounded inwards to 0.1 kHz:
**1.7497–1.7578 MHz**. The 2 MHz point sets the lower edge: the nominal
network reads −27.957 dB there, only 0.043 dB inside −28 dB, so the
tolerance below F_c is 0.3 kHz. The 1.75 MHz point sets the upper edge. At
the two edges:

| F_c | Passband to 1.6 MHz | 1.75 MHz | 2 MHz | Above 2.3 MHz | Delay at 0.1 / 0.8 / 1.0 / 1.2 / 1.4 MHz |
|-----|---------------------|----------|-------|---------------|------------------------------------------|
| 1.7497 MHz | −0.214 … +0.509 dB | −3.02 dB | −28.00 dB | −49.6 dB | +16.5 / −39.8 / −87.7 / −174.2 / −346.0 ns |
| 1.75 MHz | −0.214 … +0.509 dB | −3.00 dB | −27.96 dB | −49.6 dB | +16.5 / −39.8 / −87.7 / −174.0 / −345.6 ns |
| 1.7578 MHz | −0.212 … +0.511 dB | −2.50 dB | −26.93 dB | −49.6 dB | +16.2 / −39.2 / −85.9 / −170.2 / −336.7 ns |

The network's own two departures are unchanged at both edges. At the
default F_c the scale factor is exactly 1, so the RF is unchanged.

An earlier derivation used the 1.75 MHz point alone and gave 1.743–1.757
MHz. Its lower edge reads −28.93 dB at 2 MHz, outside §13.1.2, so the
audio and EFM plan's Task 8.2 run at 1.743 MHz tested an out-of-tolerance
setting (metrics, "Tolerance sweep with audio and EFM").

**Before the run (decided with the user).** The 75 µs high-pass remembers
the EFM for milliseconds, so a run that starts mid-disc needs the stream
before its first frame, as A1 reads the WAV around the run. E2 starts at rest
40 slowest time constants (40·t₁ = 3 ms at the default) before t = 0, and E1
gives it the runs from there (`EfmInput`'s lead-in): the start's transient
has then decayed by e⁻⁴⁰ = 4 × 10⁻¹⁸. A run from frame 0 starts with the
stream itself, from rest at bit 0.

**The kink, and what S7 needs.** At a transition, e′ jumps by g·Δu: 2·g
inside a stretch, g at the start or end of one. After S6's a_E = 1.84 (S6
note), that is a jump in s′ of 5.3 × 10⁴ s⁻¹. A cubic Hermite interpolant
across it would err by about Δs′·h/4 ≈ 1.5 × 10⁻⁴ in s within one Fm
interval (h = 11.6 ns). That is about 5 ps of edge time, beyond the 4 ps S7
budget. So E2 also outputs each transition with e's value and one-sided
slopes there, and S7 splits the interval at it (S7 note). There is at most
one transition per Fm interval: runs are ≥ 3 bits = 694 ns.

**Bound on |e|.** For the digital-silence stream (60 NTSC frames from the
pinned videosynth, after the high-pass has settled), the whole netlist
gives peak |e| = 0.359 and rms 0.130. The worst case over all NRZ sequences, ‖h_E‖₁ = 1.53, is not
reachable under the EFM run-length and DSV rules. S6 therefore checks |s|
at run time instead of relying on a bound.

## Parameters

| Register row | Value |
|--------------|-------|
| `E2.lowpass` | Figure 23 netlist as drawn, 1 Ω terminations, k = 1, ω = 1 at 1.7302 MHz (whole filter −3 dB at F_c = 1.75 MHz) |
| `E2.lp_cutoff` | 1.75 MHz, tolerance 1.7497–1.7578 MHz (derived above) |
| `E2.hp_t1` | 75 µs ± 5 µs |
| `E2.pe_t2` | 5 µs ± 0.1 µs |
| `E2.pe_t3` | 318 ns ± 6 ns |
| `E2.propagation` | exact modal propagation (13 modes) between events on the 1/(18 865·Fm) grid |
| `E2.lead_in` | 40 slowest time constants before t = 0 (decided with the user) |

## Assumptions and approximations

| Approximation | Bound |
|---------------|-------|
| Ideal components with the Figure 23 values, tightly coupled coils | Each all-pass is exactly all-pass, which confirms the reading. Component tolerances are not given |
| Each all-pass section exactly constant-resistance, from its series coil and bridge (type A: T and C9; type B: L9 and C17) | The table's dual pairs agree to four digits (C11 = 1.2598, L6 = 1.2599; C12 = 8.7066, T2 = 8.7065), so the drawn type-A sections are all-pass only to about 10⁻⁴, and their interaction adds near-cancelled modes. The drawn network differs from the model by at most 7 × 10⁻⁵ in H (−83 dB) from 0.1 to 6 MHz; with exact duals, by 10⁻¹² (unit test) |
| Exact propagation | Rounding only, about 10⁻¹⁴ in e |
| Start at rest 40 slowest time constants before the run | e⁻⁴⁰ = 4 × 10⁻¹⁸ |

## Input/output contract

- **In:** DE1, from kEfmLeadInTimeConstants slowest time constants before
  t = 0.
- **Out:** **DE2**: e and its right-hand slope e′(t⁺) at the Fm grid
  t_n = n/Fm, and for each transition the interval (t_n, t_{n+1}] that
  holds it, its fraction of the interval, e there and the one-sided slopes
  e′(t⁻) and e′(t⁺). A change exactly on a sample is the end (fraction 1) of
  the interval before it.

## Project YAML block

`efm_signal_shaper`:

| Key | Type | Default | Range | IEC tolerance |
|-----|------|---------|-------|---------------|
| `high_pass_t1_us` | float | 75 | 1–1000 | 70–80 |
| `pre_emphasis_t2_us` | float | 5 | 0.1–100 | 4.9–5.1 |
| `pre_emphasis_t3_ns` | float | 318 | 10–5000 | 312–324 |
| `low_pass_cutoff_mhz` | float | 1.75 | 1.0–3.0 | 1.7497–1.7578 |

`pre_emphasis_t2_us` × 1000 must be greater than `pre_emphasis_t3_ns`.
The low-pass is the Figure 23 network, scaled in frequency by
`low_pass_cutoff_mhz`/1.75 MHz (above, "Cutoff tolerance"). S6 solves a_E
from the reference stream through the nominal filters, so a filter key away
from its default changes the recorded EFM level slightly; that is part of
the edge.

## Ideal setting

The nominal Figure 23 and Figure 24 responses.

## Implementation

`src/efm_signal_shaper/efm_low_pass.cpp`: the Figure 23 table, the front
pencil, `EfmLowPassNormalisedResponse`, `EfmLowPassUnitFrequencyHz` (the
bisection for 1.7302 MHz) and `EfmLowPassNormalisedPoles` (Aberth–Ehrlich).
`src/efm_signal_shaper/efm_signal_shaper.cpp`: `EfmShaperResponse` (H_E,
its modes and residues, g) and `EfmSignalShaper`, the stage, which pulls
DE1 from E1 and is pulled by S6 for each D3 block.

## Verification

- Unit tests (`tests/unit/test_efm_signal_shaper.cpp`):
  - the model against an independent nodal analysis of the netlist, written
    in the test (centre-tapped coils as their T-equivalent, so k = 1
    exactly), at 0.1–6 MHz: within 7 × 10⁻⁵ as drawn, 10⁻¹² with exact
    duals;
  - ω = 1 at 1.7302 MHz, and −3 dB at 1.75 MHz to 10⁻⁹ dB;
  - `low_pass_cutoff_mhz` = 1.757 scales the low-pass alone in frequency
    (to 10⁻¹²), and puts 1.75 MHz at −2.553 dB, as the script finds;
  - at the tolerance's edges, 2 MHz at −27.997 dB (1.7497 MHz) and 1.75
    MHz at −2.505 dB (1.7578 MHz), and both just outside 0.1 kHz beyond;
  - the §13.1.2 table, with the two departures at their recorded values;
  - the partial fractions against the nodal analysis with Figure 24, to
    10⁻¹², and g against lim s·H_E(s);
  - a single step against its closed form Σ w·Re(r·(e^{pt} − 1)/p), to
    10⁻¹², with its transition at fraction 0.8 of interval 3 (19/5 samples
    after 0H);
  - the periodic steady state for T3/T11, to 10⁻¹⁰, and for a random
    40-run pattern, to 5 × 10⁻⁸ (the Fourier reference's own truncation),
    each against a Fourier series built from the nodal analysis, with the
    g/s term summed in closed form;
  - identical output for blocks of 1, 7, 4096 and the whole run, and the
    jump of g·Δu at each transition.
- On the reference digital silence (a disc run's tap), e peaks at 0.3595
  with rms 0.1298, against 0.3593 and 0.1299 from the script's independent
  FFT shaper.
- Independent check (plan Task 5.4; `scripts/efm_measure.py`, run by
  `scripts/verify_stages.py`). The ideal disc at CAV 55 mm:
  - **E2's input recovered from the pit pattern.** b is averaged exactly
    over cells of 1/(32 f_bit) from the D4 edges. Its baseband is low-passed
    to 3.5 MHz and inverted through the arcsin (S6), then low-passed to
    2 MHz. Figure 24 is undone: its shelf divided out, its 75 µs
    high-pass inverted by integration per stretch. The result is sampled
    at the truth's bit centres plus the delay of best correlation
    (3536–3543 ns, against the netlist's group delay of 3537.1 ns at
    0.72 MHz), and sliced at zero. Every t-value equals the truth:

    | Run (video blanked) | t-values | Wrong | Eye |
    |---|---|---|---|
    | Digital silence, frames 62–71 | 282 257 | 0 | 0.368 |
    | Programme audio (ToneI), frames 135–138 | 117 784 | 0 | 0.342 |
    | Data across the gap, frames 125–149 | 300 871 | 0 | 0.372 |
    | The same two from the captured DdD RF | 117 784, 300 871 | 0, 0 | 0.216, 0.180 |

    The eye is the smallest bit-centre sample, signed by the truth, over
    the mean. From the RF, only Figure 24 is undone. The DdD's 3.18 kHz
    AC coupling and its amplifier shelf are left in, and the EFM is still
    decoded exactly (rf-occupancy.md, "With audio and EFM").
  - **With the programme video** (75 % bars on the same frames;
    reported), one bit in 568 076 is wrong, both from D4 and from the RF
    (two t-values), with the eye at −0.009. Data on the bars and multiburst
    of its own project is exact, eye 0.028. The baseband term of b,
    −(2/π)·arcsin s, holds no video. The carrier term's FM sidebands do
    reach the EFM band, however, and they are what closes the eye: the
    same frames with blanked video have an eye of 0.342. It is part of
    the recorded signal, so it is not corrected. Phase 6 judges it through
    BLER (open items).
  - **Spectrum.** The spectrum of b on digital silence, in 30 kHz bands
    every 10 kHz over 50 kHz–1.5 MHz, against |H_E|² times the truth
    NRZ's spectrum (`audio_efm_derivations.efm_shaper`), is flat to
    0.22 dB rms and 0.94 dB worst. The level is −27.015 dB (S6 note).

## Diagnostic tap

`efm_signal_shaper`: e at Fm (`float64`, unit `e`), from the run's D3
grid.

## Open items

- The netlist's two marginal departures from §13.1.2: the passband at
  +0.509 dB, and the stop band at −49.9 dB (3.0 MHz) and −49.6 dB
  (7.8 MHz). They are kept, not corrected.
- The component tolerances of Figure 23 are not given. The tolerance sweep
  moves the whole network in frequency (`low_pass_cutoff_mhz`), which
  covers §13.1.2's corner point but not a change of the network's shape.
- The video carrier's FM sidebands in the EFM band close an ideal zero
  slicer's eye on 75 % bars: one bit in 568 076 (Verification). Phase 6's
  BLER (§13.1.6) measured whether that matters to a decoder: ld-decode
  decodes the programme video discs with 1 to 40 erroneous blocks in
  46 600 to 73 572 (BLER at most 8.6 × 10⁻⁴, inside the recommended
  3 × 10⁻²), and the carrier diagnostic, which has no pits, with none
  (metrics document, "Audio and EFM baselines"). C2 corrects them all:
  decode-orc's PCM is identical to the truth's. With the run-in after a
  restart and the run-out before a stop counted apart (outliers plan
  Tasks 1.4 and 6.1), the data discs keep 0, 6, 22 and 4 such blocks in
  46 348 (carrier, CAV 55 mm, CAV 145 mm, CLV), the video sidebands' and
  nothing else. A CLV capture cannot show them: the best reads
  3.1 × 10⁻⁴ (Cinderella), above the model's 8.6 × 10⁻⁵ on CLV. The recorder's J2
  compensation that would remove part of them is left out by the user's
  decision (S6 note).

## PAL (IEC 60856)

Implemented ([PAL plan](../pal-parity-plan.md) Phase 5, Task 5.3). E2
needed no new code: `EfmGridFor` derives the PAL grid from the run's
`StandardTiming` (Phase 2), and the filters are IEC 60857's.
`efm_signal_shaper.cpp` checks at compile time that each IEC 60856 EFM
value (t₁, t₂, t₃, the cut-off and the −27 dB level) equals the IEC 60857
value the shaper and the project defaults use.

### Physical process

As NTSC. On PAL the low-pass keeps the EFM below a band that holds no
analogue subcarriers, since they are not recorded with EFM (IEC 60856
Amendment 2 §13.4); the filter is the same all the same.

### Sources

IEC 60856 Amendment 2 §13.1 and Figures 23–26. The figure numbers are
IEC 60857 Amendment 2's plus one:

| Content | IEC 60857 Amd 2 (NTSC) | IEC 60856 Amd 2 (PAL) |
|---------|------------------------|-----------------------|
| Signal processing encoding | Figure 22 (plate IEC 433/97) | Figure 23 (IEC 672/97) |
| Recommended low-pass filter part values | Figure 23 (IEC 434/97) | Figure 24 (IEC 434/97) |
| High-pass filter and pre-emphasis | Figure 24 (IEC 435/97) | Figure 25 (IEC 435/97) |
| Level of EFM signal | Figure 25 (IEC 436/97) | Figure 26 (IEC 673/97) |

The low-pass and the high-pass/pre-emphasis figures carry the same IEC
plate numbers in both amendments: they are the same drawings. The other
two are redrawn because PAL has no analogue audio with EFM: PAL Figure 23
has no audio I and II branches (video FM and the EFM chain into the
adder, then the limiter), and PAL Figure 26 has no "F.M. audio" lines.
The EFM chain in Figure 23 is NTSC Figure 22's: digital encoder, low-pass,
pre-emphasis, high-pass, adder.

**§13.1, value by value.**

| Clause | IEC 60857 Amd 2 | IEC 60856 Amd 2 |
|--------|-----------------|-----------------|
| §13.1.1 chain | low-pass (§13.1.2), high-pass and pre-emphasis (Figure 24), double-edge PWM (Figure 22) | the same, citing Figures 25 and 23 |
| §13.1.2 a) magnitude, re 0.5 MHz | to 1.6 MHz ±0.5 dB; 1.75 MHz −3 ± 0.5 dB; 2 MHz −26 ± 2 dB; > 2.3 MHz < −50 dB | the same four values |
| §13.1.2 b) group delay, re 0.5 MHz | < 0.5 MHz 0 ± 20 ns; 0.8 MHz −50 ± 20 ns; 1 MHz −100 ± 50 ns; 1.2 MHz −180 ± 50 ns; 1.4 MHz −350 ± 75 ns | the same five values, and the same note (a pre-distortion for the player's low-pass) |
| §13.1.3, §13.1.4 | pre-emphasis and high-pass "according to figure 24" | "according to figure 25" |
| §13.1.5 | double-edge PWM; −27 ± 1 dB re the unmodulated main carrier during digital silence (Figure 25) | the same (Figure 26) |
| §13.1.6 | BLER over any 10 s ≤ 8 × 10⁻², recommended ≤ 3 × 10⁻²; burst errors per IEC 60908 Amendment 1 §11.1.3 | the same |

**The low-pass, part by part** (PAL Figure 24 against NTSC Figure 23,
both transcriptions, normalised values; the schematics are the same
plate):

| Part | NTSC | PAL | | Part | NTSC | PAL |
|------|------|-----|-|------|------|-----|
| C1 | 0.7436 | 0.7436 | | L1 | 1.3817 | 1.3817 |
| C2 | 0.1272 | 0.1272 | | L2 | 1.3645 | 1.3645 |
| C3 | 1.5438 | 1.5438 | | L3 | 0.7020 | 0.7020 |
| C4 | 0.3534 | 0.3534 | | L4 | 15.201 | 15.201 |
| C5 | 1.3275 | 1.3275 | | L5 | 1.248 | 1.248 |
| C6 | 0.8921 | 0.8921 | | L6 | 1.2599 | 1.2599 |
| C7 | 0.2969 | 0.2969 | | L7 | 1.2668 | 1.2668 |
| C8 | 15.201 | 15.201 | | L8 | 1.2761 | 1.2761 |
| C9 | 1.2480 | 1.2480 | | L9 | 1.5116 | 1.5116 |
| C10 | 17.4938 | 17.4938 | | L10 | 1.3114 | 1.3114 |
| C11 | 1.2598 | 1.2598 | | L11 | 0.9584 | 0.9584 |
| C12 | 8.7066 | 8.7066 | | L12 | 1.4283 | 1.4283 |
| C13 | 1.2668 | 1.2668 | | T1 | 17.4938 | 17.4938 |
| C14 | 4.2967 | 4.2967 | | T2 | 8.7065 | 8.7065 |
| C15 | 1.2761 | 1.2761 | | T3 | 4.2967 | 4.2967 |
| C16 | 2.4248 | 2.4248 | | T4 | 2.4248 | 2.4248 |
| C17 | 0.9335 | 0.9335 | | R1 | 0.0575 | 0.0575 |
| C18 | 0.7558 | 0.7558 | | R2 | 0.0575 | 0.0575 |
| C19 | 0.7558 | 0.7558 | | R3 | 8.266 | 8.266 |
| C20 | 1.1887 | 1.1887 | | F_c | 1.75 MHz | 1.75 MHz |
| C21 | 0.4792 | 0.4792 | | Note | C1–C7, L1–L3 for the player | the same |
| C22 | 0.4792 | 0.4792 | | | | |

All 41 values are equal, including the four-digit near-duals the NTSC
note records (C11 1.2598 against L6 1.2599; C12 8.7066 against T2
8.7065).

**Figure 25 (PAL) against Figure 24 (NTSC).**

| Value | NTSC Figure 24 | PAL Figure 25 |
|-------|----------------|---------------|
| High-pass | jωt₁/(1 + jωt₁), t₁ = 75 ± 5 µs | the same |
| Pre-emphasis | (1 + jωt₃)/(1 + jωt₂), t₂ = 5 ± 0.1 µs | the same |
| | t₃ = 318 ± 6 ns | the same |
| Plot | rises at 1/t₁, flat, falls from 1/t₂, flat from 1/t₃ | the same plate |

**Figure 26 (PAL) against Figure 25 (NTSC).** −27 dB EFM level, read in
400–500 kHz against the unmodulated main carrier at 0 dB, with "RBW
30 kHz, VBW 30 kHz", in both.

So H_E is the same on both standards, and the PAL plan's premise holds:
the filters are equal.

### Model and equations

**Transfer function, normalisation, realisation.** As NTSC: the Figure 24
(PAL) netlist as drawn, ω = 1 at 1.7302 MHz, Figure 25's t₁, t₂, t₃, the
13 modes and residues, g = 14 500.73 s⁻¹. None of it depends on Fm or the
standard; only the event grid does.

**The grid.** The datum is ½ of a 4fsc period = 3 Fm samples after 0H,
an integer, and Fm/f_bit = 106 406 850/4 321 800 = 709 379/28 812 (E1,
PAL). So every event lies on a grid of 1/(28 812·Fm) = 0.326 ps: bit b is
at grid position

```
86 436 + 709 379·b − 28 812·4 256 274·F  =  28 812·3 + 709 379·(b − 172 872·F)
```

and Fm sample n at 28 812·n (28 812·4 256 274 = 709 379·172 872 =
122 631 766 488 per frame). Each step's Δ is an exact integer, as NTSC.

**int64 headroom.** On the longest PAL side, 4809 s (CLV from 55 to 145 mm at 8.4 m/s; [S7](s07-recording-limiter.md#pal-iec-60856)), b ≤ f_bit·4809 = 2.08 × 10¹⁰ and
F ≤ 120 225, so each term is at most 709 379·2.08 × 10¹⁰ = 1.47 × 10¹⁶, a
factor 626 below 2⁶³ (NTSC: 375 000·b ≤ 5.8 × 10¹⁵, factor 1580). Formed
as 709 379·(b − 172 872·F), relative to the run, the product is bounded by
the run's own length.

**Before the run.** As NTSC: 40·t₁ = 3 ms, from E1's lead-in (one frame
back at most on PAL).

**The kink.** At a_E = 1.835808 (S6, PAL, EFM alone) the jump in s′ is
2·g·a_E = 5.32 × 10⁴ s⁻¹. Over one Fm interval, h = 9.40 ns, a cubic
Hermite interpolant errs by about Δs′·h/4 = 1.25 × 10⁻⁴ in s (NTSC
1.55 × 10⁻⁴). As an edge time, δs/(2πf·√(1 − s²)): 2.8 ps at 7.1 MHz and
s = 0, 3.9 ps at the 6.757 MHz sync tip with |s| = 0.66 (the PAL silence
peak), 4.1 ps at the pilot burst's trough, 6.41 MHz. That exceeds the PAL
S7 budget of 2.6 ps ([S7](s07-recording-limiter.md#pal-iec-60856)), so on
PAL the transition list is required, not only kept as on NTSC. Runs are ≥ 3 bits
= 694 ns = 73.9 Fm samples, so there is still at most one transition per Fm
interval.

**Bound on |e|.** On the PAL digital-silence reference (S6, PAL; the
script's FFT shaper): peak |e| = 0.3593, rms 0.12999 (NTSC 0.3593,
0.12989).

### Parameters

| Register row | NTSC | PAL |
|--------------|------|-----|
| `E2.lowpass` | IEC 60857 Amd 2 Figure 23 netlist, ω = 1 at 1.7302 MHz | IEC 60856 Amd 2 Figure 24 netlist: the same values, the same ω = 1 |
| `E2.lp_cutoff` | 1.75 MHz, 1.7497–1.7578 MHz | the same (§13.1.2 is the same) |
| `E2.hp_t1`, `E2.pe_t2`, `E2.pe_t3` | Figure 24: 75 ± 5 µs, 5 ± 0.1 µs, 318 ± 6 ns | Figure 25: the same |
| `E2.propagation` | 13 modes on the 1/(18 865·Fm) grid | 13 modes on the 1/(28 812·Fm) grid (derived) |
| `E2.lead_in` | 40 slowest time constants | the same |

### Assumptions and approximations

As NTSC.

### Input/output contract

As NTSC, on the PAL Fm grid.

### Project YAML block

As NTSC: the same keys, defaults and tolerances, since §13.1.2 and
Figure 25 equal IEC 60857's.

### Ideal setting

The nominal Figure 24 and Figure 25 (PAL) responses.

### Verification

Unit tests (`test_efm_signal_shaper.cpp`, PAL; plan Task 5.3):

- the response from the IEC 60856 values equals the NTSC response
  exactly: the same g, slowest time constant and 13 modes, and H_E equal
  bit for bit from 1 kHz to 3 MHz;
- the modal propagation exact on the PAL grid: a single step at bit 0 lies
  at the end (fraction 1) of interval 2 and follows its closed form at PAL
  Fm to 10⁻¹² (sampled every 997th sample over 400 000 samples);
- the periodic steady state of T3/T11 and of a random 40-run pattern on
  the PAL grid against its Fourier series, to 10⁻¹⁰ and 5 × 10⁻⁸, as NTSC;
- identical output for blocks of 1, 7, 4096 and the whole run;
- int64 headroom: the same runs placed at frame 10⁶ − 1 (the longest run
  E1 holds, 1.7 × 10¹¹ bits in) give the same values, slopes and
  transitions, bit for bit, as at frame 0. The grid's own headroom at
  10⁶ frames is checked when it is built (`StandardDerivationsTest`).

Functional (`test_efm_disc_output.cpp`, `PalEfmDiscOutputTest`): the DE2
tap of one PAL frame holds 4 256 274 samples and peaks at |e| between 0.3
and 0.4 (the reference's 0.3593).

The independent checks (t-values from the pit pattern, the spectrum
against |H_E|²) are repeated on PAL (plan Task 6.4). Result (`verify_stages.py --standard pal`, 2026-12-05): at CAV
55 mm with the video blanked, every t-value equals the truth with an
ideal clock:

| Run | Source | t-values | Bits | Eye | Delay |
|---|---|---|---|---|---|
| Digital silence, frames 5–14 | D4 | 338 723 | 1 719 980 | 0.378 | 3537.3 ns |
| Digital silence, frames 5–14 | DdD RF | 338 723 | 1 719 980 | 0.324 | 3600.8 ns |
| Data across the gap, frames 3–11 | D4 | 216 606 | 1 028 492 | 0.340 | 3537.3 ns |
| Data across the gap, frames 3–11 | DdD RF | 216 606 | 1 028 492 | 0.163 | 3606.4 ns |

The netlist's group delay at 0.72 MHz is 3537.1 ns. The recorded
spectrum follows |H_E|² times the truth NRZ's within 0.93 dB (rms
0.22 dB) over 50 kHz–1.5 MHz. The truth is placed by the PAL contract of
E1 (294 EFM frames per frame), so these runs check E1's placement as
well.

### Diagnostic tap

As NTSC.

### Open items

As NTSC (the two marginal departures, no component tolerances). On PAL
the carrier is lower (6.757–7.9 MHz) and the video band wider (5.5 MHz):
the first-order lower sidebands reach down to about 6.757 − 5.5 = 1.26 MHz,
inside the EFM band, against about 7.6 − 4.2 = 3.4 MHz on NTSC. The round
trip judges their effect on the eye through BLER (§13.1.6): 0 on the
carrier diagnostic and 2.8–4.2 × 10⁻⁴ on the CAV and CLV discs, far inside
the 3 × 10⁻² recommendation
([PAL metrics](../pal-round-trip-metrics.md#audio-and-efm-results-plan-task-75)).
