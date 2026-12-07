# S7 — Recording limiter (`recording_limiter`)

## Physical process

The cut is binary: at any point on the track there is either a pit or land.
So the recorder drives its laser with a **limited** (two-level) version of
the modulated carrier, and the information is carried entirely by the times
at which the level changes.

## Sources

- IEC 60857-1986 §7.2.1: pulse-width modulation "on the main carrier" needs a
  two-level carrier whose pulse widths can be modulated.
- BBC RD 1986/01 §1.2: video modulates pit spacing, and sound modulates the
  ratio of pit length to the space between pits.
- IEC 60857-1986 Amendment 1, Figure 21: pits drawn as discrete depressions
  in a flat information surface.
- Philips Technical Review 33 (1973) p. 179 (Compaan & Kramer): the laser
  recording is a "highly non-linear" photographic process, so the recording is
  two-level only; p. 181: on average a pit occupies exactly half the track.
- F. N. Fritsch and R. E. Carlson, "Monotone piecewise cubic
  interpolation", *SIAM J. Numer. Anal.* 17(2) 238–246 (1980): the slope
  condition under which a cubic Hermite segment is monotone (root finding,
  below).

## Model and equations

Pit-edge times are the solutions of

```
cos φ(t) = s(t)
```

With *s* ≡ 0 (video only) the solutions are φ(t_k) = (k + ½)π. The pit is
present while `cos φ(t) > s(t)`.

**Polarity (declared decision).** Which half-cycle becomes a pit is not
stated by any source. FM demodulation is unaffected by inverting the signal,
so the choice cannot change the decoded video. The pit is assigned to
`cos φ > s`, and the choice is recorded here so it is not implicit.

**Edge-time budget.** The edge times are the recorded information, so the
error in finding them must be negligible against the round-trip tolerance.
An error δt in one edge changes the length of one half-cycle, and so the
frequency estimated from that half-cycle by

```
δf = 2 f² · δt
```

Requiring δf below 0.1 IRE (1 214 Hz), which is a tenth of the ±1 IRE
round-trip level threshold ([metrics](../ntsc-round-trip-metrics.md)), gives

| Carrier | Allowed δt |
|---------|-----------|
| 8.1 MHz (blanking) | 9.3 ps |
| 9.31 MHz (white) | 7.0 ps |
| 12.15 MHz (largest overshoot) | 4.1 ps |

The budget for S2 + S5 + S7 together is therefore **4 ps** per edge. A
demodulator averages over several half-cycles, so this bound is conservative.

**Root finding.** Within each `Fm` interval, φ is the cubic Hermite
interpolant on φ and 2πf ([S5](s05-fm-phase-modulator.md)). Fm was chosen
so that this interpolant's error is at most 1.45 ps of edge time, 36 % of
the budget ([S2](s02-video-rate-converter.md)). Each crossing is found by
bracketing the target phase between samples and solving on the
interpolant:

- **Bracketing.** Crossing k belongs to the interval [t_m, t_m+1] for which
  φ_m < (k + ½)π ≤ φ_m+1. The target is always evaluated as
  `(k + ½)·π` in double precision, so a crossing that falls exactly on a
  sample is assigned to exactly one interval.
- **Monotonicity.** A cubic Hermite segment is monotone when both end
  slopes lie between 0 and 3 times the secant (Fritsch & Carlson, *SIAM J.
  Numer. Anal.* 17 (1980) 238–246). Then each target is crossed exactly once
  in its interval. The stage checks this in every interval and stops with an
  error if it fails. At Fm the carrier frequency changes by well under 1 %
  per interval, so the ratios are close to 1.
- **Solver.** Newton's method on `φ(u) − φ_m = (k + ½)π − φ_m`, u ∈ [0, 1],
  from the linear estimate. The bracket narrows with each iterate, and a
  step that would leave it is replaced by bisection. The solver stops when a
  step is below 2ε in u (5.2 × 10⁻²⁴ s), or after 64 iterations. The
  interpolant is nearly linear, so Newton converges in 3–4 steps.
- **Time.** `t_k = (m + u) / Fm`.

**Edge-time error.** For a run of up to one hour (a full CLV side), at the
12.15 MHz worst-case carrier:

| Source | Bound |
|--------|-------|
| Hermite interpolant ([S2](s02-video-rate-converter.md)) | 1.45 ps |
| D3 phase and target rounding: 2 × ½ ulp of φ ≈ 1.8 × 10¹¹ rad (3.05 × 10⁻⁵ rad) | 0.40 ps |
| Edge time rounding: ½ ulp of 3600 s | 0.23 ps |
| Solver | < 10⁻²³ s |
| **Total** | **2.1 ps**, inside the 4 ps budget |

Measured on a linear frequency sweep, where the interpolant is exact, the
worst edge differs from the analytic root by 4 × 10⁻¹⁹ s. On a 9 MHz carrier
with ±2 MHz sinusoidal FM at 1 MHz, the worst is 2.7 fs. The 1.45 ps S2 bound
is a worst case over the whole video band, which these signals do not reach.

**Slice level.** An interval where s and s′ are 0 at both ends is solved
exactly as above, so a video-only disc's edges are bit for bit those of the
video-only solver. Any other interval takes the slice-level solver below.

### With a slice level

**Edges.** With |s| < 1, the solutions of cos φ = s on carrier cycle k
are

```
pit end:   φ(t) = 2πk + arccos s(t)
pit start: φ(t) = 2π(k + 1) − arccos s(t)
```

With s = 0 these are (2k + ½)π and (2k + 1½)π, the crossings above.

**Monotone branches.** Each edge is a root of
g±(t) = φ(t) − ψ±(t), where ψ± = 2πk ± arccos s(t). Since
ψ±′ = ∓s′/√(1 − s²), g± is increasing, so each edge is found exactly once
in its bracket, while

```
|s′(t)| / √(1 − s(t)²)  <  φ′(t) = 2π f(t)
```

The stage checks a sufficient form of it on every interval with a slice
level, from the two Hermite interpolants: φ′(u) and s′(u) are quadratics
in u, so their least and largest values on [0, 1] are found exactly (the
ends and the vertex), and |s(u)| is bounded by
max(|s₀|, |s₁|) + (4/27)·h·(|s′₀| + |s′₁|), since the end-value weights
of a Hermite cubic lie in [0, 1] and the slope weights within ±4/27. The
interval is accepted when

```
max |s′(u)| / √(1 − max s(u)²)  <  min φ′(u)
```

If it is not, the interval is cut by the sign of cos φ − s instead ("Past
the carrier's peak", below). With digital silence at |s| ≤ 0.78 (S6),
|s′| is about 10⁷ s⁻¹, so the left side is about 1.6 × 10⁷ s⁻¹ against
φ′ ≥ 4.8 × 10⁷ s⁻¹ at the 7.6 MHz sync tip.

**s between samples.** D3 carries s and s′ at Fm, and the cubic Hermite
interpolant on them gives s between samples, as φ is given. The subcarrier
term (≤ 2.9 MHz) and the smooth part of e (≤ 2.3 MHz before the
stop band) have interpolation error ≤ (ω·h)⁴·|a|/384: ≤ 5 × 10⁻⁷ for the
subcarriers and ≤ 1.5 × 10⁻⁶ for EFM. e′ jumps at each EFM transition
(E2 note), so an interval that holds a transition is split there. Each
part has its own Hermite interpolant, using the transition's value of s
and its one-sided slopes from the S6 event list. There is at most one
transition per interval.

**Bracketing.** As above, by the sample values of g±, with the target
2πk ± arccos s evaluated with `portable_math` arccos on the interpolated
s, and Newton's method on g± with bisection fallback.

**Edge-time error added by s.** An error δs in s moves an edge by
δt = δs/(φ′·√(1 − s²)). At the 7.6 MHz sync tip (φ′ = 4.8 × 10⁷ s⁻¹),
for |s| ≤ 0.78 (digital silence; 1/√(1 − s²) ≤ 1.6) and at
|s| < 0.999 (1/√(1 − s²) ≤ 22.4), which programme EFM at the IEC levels
approaches only at its rare peaks (S6 note, "Bound on |s|"); beyond that,
see "Past the carrier's peak":

| Source | δs | δt, \|s\| ≤ 0.78 | δt, \|s\| < 0.999 |
|--------|----|----|----|
| s interpolation, subcarriers | 5 × 10⁻⁷ | 0.02 ps | 0.23 ps |
| s interpolation, EFM (split at transitions) | 1.5 × 10⁻⁶ | 0.06 ps | 0.70 ps |
| arccos rounding (`portable_math`, a few ulp) | 10⁻¹⁵ | negligible | negligible |

Even at the limit this keeps the total within the 4 ps budget (with the
1.45 ps S2 bound, 2.4 ps). Measured on an 8.1 MHz
carrier with s = −0.1·(sin ω_I t + sin ω_II t) (both subcarriers at about
the −26 dB amplitude, switched on mid-run so that video-only and sliced
intervals meet), the worst edge differs from the root of cos φ = s found by
Newton's method in `long double` on the exact functions by 0.013 ps. For
constant s the pit lasts arccos(s)/π of a carrier period and the land
arccos(−s)/π, both to 10⁻¹². The subcarrier and EFM timing they cause is
the recorded signal itself, as S6 defines it.

**Implementation.** `src/recording_limiter/recording_limiter.cpp`:
`TargetPhaseAt` (kπ + α_k(s), which is exactly (k + ½)π at s = 0, so a
sample with s = 0 brackets edges as the video-only rule does),
`SolveSlicedCrossing` (Newton on G = Δφ(u) − (kπ − φ₀) − α_k(s(u)) in the
bracket, bisection fallback) and `BranchesAreMonotone`, which hands an
interval it cannot accept to `CutAcrossExtremes` (below). The Hermite interpolant
of s is `HermiteValue` in `dsp/hermite_phase.h`, shared with the carrier
diagnostic. An interval that holds a `SliceBreak` (an EFM transition) is
split there: `SliceInterpolant` holds one Hermite piece on [0, u_b] and one
on [u_b, 1], each on its own end values and one-sided slopes, and
the limiter bounds each piece (`bound_piece` in `recording_limiter.cpp`). Without a break the first piece is the
whole interval, computed exactly as before, so audio-only edges are
unchanged (checked against the previous build's RF). The carrier diagnostic
interpolates s in the same two pieces.

### Past the carrier's peak

The cut is defined for every s: a pit while F = cos φ − s > 0. The
arccos branches above are one way to find F's zeros, valid while each
branch is increasing; they fail before |s| reaches 1, since
1/√(1 − s²) grows without bound, and they cannot express a pit or land
that vanishes. An interval where the branch check fails is cut from F
directly. The decision to model the vanished crossing, rather than refuse
the run, is the user's (outliers plan Task 1.2).

**Where crossings vanish and reappear.** Take φ as the variable, with
S(φ) = s(t(φ)) and r = dS/dφ = s′/φ′. Then dF/dφ = −sin φ − r, which is
0 where sin φ = −r. While |r| < 1, F turns once near each carrier
extremum mπ, at an angle arcsin|r| from it, with the value

```
F_turn = (−1)^m·√(1 − r²) − s(t_turn)
```

A pit lies about each carrier maximum (m even) and a land about each
minimum (m odd). The pit about a maximum exists only if F_turn > 0, that
is s(t_turn) < √(1 − r²); the land about a minimum only if
s(t_turn) > −√(1 − r²). When one vanishes, both its edges (m − 1 and m)
go: edges vanish in pairs, polarity still alternates, and the pit and land
on either side merge. They reappear when F_turn returns across 0. The
branch condition, arcsin|r| < arccos|s|, says that every edge is farther
from its extremum than F's turn is, which is why the arccos solver never
meets a vanishing feature. With r ≈ 0.2 (|s′| ≈ 10⁷ s⁻¹ at the sync tip),
a pit can vanish once s exceeds about 0.98, and the shift of the turn
matters: a feature can vanish with |s(mπ)| below 1, or survive with it
above.

**The solver.** On an interval cut this way, F is examined on each smooth
piece of s (the interval, or the two parts either side of an EFM break),
with φ written as mπ + θ, m the multiple of π nearest the interval's
middle, so that cos φ = (−1)^m·cos θ is formed on a small angle. In u,
φ_u is a quadratic and φ_uu linear (S5 Hermite), s_u a quadratic and s_uu
linear on the piece, and θ increases, so exact bounds on each term follow
from the ends and vertices, and bounds on |sin θ| and |cos θ| from the
range of θ. With F_u = −(−1)^m sin θ·φ_u − s_u and
F_uu = −(−1)^m (cos θ·φ_u² + sin θ·φ_uu) − s_uu, a piece is accepted when

```
F_u ≠ 0 on it:          min|sin θ|·min φ_u  >  max|s_u|                     (monotone)
F_uu ≠ 0 on it:         min|cos θ|·(min φ_u)²  >  max|sin θ|·max|φ_uu| + max|s_uu|   (one turn)
```

and the stage stops with an error naming the D3 sample if neither holds.
A piece of the second kind whose F_u changes sign between its ends is split
at that zero, found by Newton's method on F_u (slope F_uu) with bisection
in the bracket. Each part is then monotone and holds at most one edge: one
exactly when the cut's state, pit or land, differs at its two ends. That
edge is found by Newton's method on F in the part, with bisection
fallback, stopping at a step of 2ε in u, as the other solvers. An edge
exactly at a part's end belongs to that part (the state there is the one
after it), which is the bracket rule above, so the two solvers agree at a
sample where they meet.

The acceptance is far from binding. An interval spans at most about 0.9
rad of carrier phase, so a piece that holds a turn has |cos θ| ≥ 0.45; the
second condition then needs |s″| below about 0.45·φ′² ≈ 10¹⁵ s⁻² at the
sync tip, against about 10¹¹–10¹² s⁻² for the EFM between transitions
(a_E·g times the low-pass's corner) and 4 × 10¹³ s⁻² for the subcarriers
at a_A. A piece away from a turn meets the first condition while |s′| is
below φ′·|sin θ|.

**Joining the two solvers.** An interval that passes the branch check is
cut by the arccos solver, computed exactly as before, so a run in which
every interval passes is unchanged bit for bit (checked against the
previous build's RF on the Task 8.2 edge at 1.7497 MHz). After intervals
cut from F, the next one cut on the branches numbers its next edge from its
own start by the startup rule (the first k with kπ + α_k(s₀) > φ₀). That
rule is right at a sample on its edge's branch, which the branch check
guarantees for the interval's start, and the stage checks that the
number's parity matches the cut's state there (an even next edge is a pit
end, so the cut is in a pit).

**Counting.** The half-cycle about mπ (φ within π/2 of it) holds the pit
(m even) or land (m odd) of that extremum. A half-cycle the run passes
whole, cut from F, in which the cut is never in that feature, counts as
one vanished pit or land, merging two edges. The counts are in the run
summary (`Slice level past the carrier's peak: … pits and … lands
vanished`). A half-cycle cut by the arccos solver always has its feature.

**Edge-time error past the peak.** An error δs in s moves a root of F by
δt with F′δt + ½F″δt² = δs to second order, so

```
δt ≤ 2δs / ( |F′| + √(F′² + 2|F″|·δs) )
```

with F′ and F″ in time at the edge. Away from a vanishing feature
|F′| = φ′·√(1 − s²) + O(s′), and this is the bound above. At a feature on
the point of vanishing, F′ → 0 at its edges and δt ≤ √(2δs/|F″|), with
|F″| ≈ φ′²: for the EFM's δs = 1.5 × 10⁻⁶ at the 7.6 MHz sync tip, 36 ps
(23 ps at 12.15 MHz). A feature whose turn lies within δs of 0 may be cut
or not, and is at most 2√(2δs/|F″|) = 72 ps long. The 4 ps per-edge budget
holds for an edge with |F′| ≥ δs/4 ps = 3.8 × 10⁵ s⁻¹, which, with
|F′| = √(2|F_turn|·|F″|) at the edges of a feature with turn value F_turn,
is every feature longer than 2√(2|F_turn|/|F″|) = 0.33 ns at the sync tip.
So the budget is exceeded only at the edges of pits and lands shorter
than a third of a nanosecond, a quarter of a percent of a carrier period,
which the readout's spot (S11) does not resolve: their effect on the
readout is that of their length, ≤ 72 ps. The solver itself adds below
10⁻²³ s, as above; rounding in F is 10⁻¹⁶, which at a double root moves
an edge by √(2·10⁻¹⁶/φ′²) ≈ 3 × 10⁻¹⁶ s.

## Parameters

| Register row | Value |
|--------------|-------|
| `S7.edge_budget` | 4 ps (derived) |
| `S7.pit_polarity` | pit where cos φ > s (declared) |
| `S7.root_solver` | Newton in the bracket, bisection fallback; 2ε step, 64 iterations |
| `S7.monotone_slope_ratio` | 3 (Fritsch & Carlson 1980) |
| `S7.vanished_crossing` | a pit or land vanishes where cos φ − s keeps one sign over its half-cycle; its neighbours merge (decided with the user) |

## Assumptions and approximations

- An ideal limiter: zero rise time and no hysteresis. The physical rise time
  of the cut appears as the cutting-spot exposure profile in S8, where it
  belongs, not here.
- Past the carrier's peak, the ideal limiter cuts whatever cos φ − s gives,
  including pits and lands far shorter than the cutting spot. S8's ideal
  setting copies them; its Gaussian spot does not resolve them, and a
  feature its exposure misses drops both its edges there.

## Input/output contract

- **In:** D3 (φ and *s* at `Fm`; with audio or EFM, also s′ and the EFM
  transition events from S6).
- **Out:** D4 — ordered edge times `t_k` (`double`, seconds from the D1
  origin), with polarity alternating pit-start / pit-end.

## Project YAML block

None. The limiter has no settings: its threshold is *s*(t) from S6, and the
duty-cycle departures of a real cut are an S8 exposure effect.

## Ideal setting

The stage is always the ideal limiter.

## Verification

Unit tests (`tests/unit/test_recording_limiter.cpp`, plan Task 4.2):

- On a constant carrier at 7.614, 8.1, 9.314 and 12.15 MHz, edge intervals
  equal 1/(2f) within the 4 ps budget, and polarities alternate. The same
  holds for S5's output at −40, 0 and 100 IRE.
- On a linear sweep, every edge is within the budget of the analytic root.
- From φ = 0 the first edge is a pit end, at φ = π/2.
- The output is identical for block sizes 1, 2, 7, 4096 and the whole run.
- A phase that does not increase is rejected.
- With a slice level: for constant s, the pit and land fractions are
  arccos(s)/π and arccos(−s)/π to 10⁻¹²; for the two subcarriers, every
  edge is within 0.1 ps of the analytic root (0.013 ps measured); edges are
  identical for blocks of 1, 7, 4096 and the whole run.
- With slice breaks: a triangle-wave s (±0.3, slope ±2 × 10⁶ s⁻¹), whose
  kinks lie off the sample grid and are given as breaks. Each piece is
  linear, which the split Hermite reproduces exactly, so every edge is the
  analytic root to 10⁻¹⁶ s, for blocks of 1, 7 and 4096. Without the
  breaks the same s errs by more than 1 ps.
- Past the carrier's peak (outliers plan Task 1.2), against an independent
  cut written in the test: the turns of the exact F in `long double`
  (sign changes of F′ on a grid of 1/64 of a carrier period, refined by
  bisection), the roots by bisection between them, and the vanished
  half-cycles counted from those edges:
  - a triangle-wave s of ±1.3 with its breaks, so that both solvers and
    their joins are exercised: all 2940 edges and polarities equal, the
    worst edge 8 × 10⁻²⁰ s from the exact root, the same 210 vanished pits
    and 205 lands, and identical edges for blocks of 1, 7 and 4096;
  - the two subcarriers at 0.55 each (|s| to 1.1), where the Hermite
    interpolant of s errs by up to δs = h⁴·max|s⁗|/384: all 10 774 edges
    and polarities equal, the same 135 vanished pits and 135 lands, and
    every edge within the bound above for that δs (the worst 0.44 ps, at
    0.91 of its bound);
  - s = ±1.2 throughout: no edges, and every pit (or land) vanished.
- A slice level that changes faster than the carrier is rejected.

**Bessel null** (`tests/unit/test_carrier_bessel_null.cpp`, validation
plan Task 2.1; S5 note, Verification). S7 cuts at cos φ = 0, so the
limited carrier's fundamental zone is (4/π)·cos φ and the tone's Bessel
spectrum carries over. Each line of the ±1 square wave at
f_b + n·f_m is integrated exactly between S7's edges over one tone period
and divided by 2/π. At the null the carrier is −194 dBc, and J₁–J₄ agree
within 6 × 10⁻⁹ dB; at β = 1.5 and 5, J₀–J₄ within 5 × 10⁻⁸ dB. The other
zones (3f_b ± n·f_m, …) do not reach the fundamental's.

**Independent check.** `scripts/verify_stages.py` (plan Task 6.2) checks the taps of real runs with tools written independently of the implementation ([scripts/README.md](../../../scripts/README.md)). The reference edges are the roots of
φ(t) = (k + ½)π found from the D3 tap alone, on the degree-5 Lagrange
polynomial through the six φ samples around each bracket (no use of f or
of the Hermite interpolant). One frame, at each of CAV 55, 80, 110 and
144.99 mm and CLV 10.1 and 11.4 m/s:

| Quantity | Result | Limit |
|----------|--------|-------|
| Edges up to the last φ sample of the frame | 567 056, as the bracket rule predicts | exact |
| Polarity | pit end at φ = (2n + ½)π, pit start at (2n + 1½)π, every edge | exact |
| Largest edge-time difference | 0.272 ps (rms 0.006 ps) | 4 ps (`S7.edge_budget`) |

The check excludes the first and last 1 µs of the run. There the input steps
to 0 IRE outside the run, and the φ-only polynomial reference (not the
stage) loses accuracy: up to 3.8 ps within 0.3 µs of the end. One edge per
frame falls after the tap's last whole Fm sample and cannot be checked from
it.

## Diagnostic tap

`recording_limiter`: D4 as binary records (`float64` time, `int8` polarity)
with a descriptor.

## Open items

None.

## PAL (IEC 60856)

Implemented ([PAL plan](../pal-parity-plan.md) Task 3.3). The limiter,
its solvers and its checks are NTSC's. The edge-time budget, the error
table and the bounds past the carrier's peak are re-derived at PAL's
carriers, deviation and Fm. Unit tests: constant carriers of 5.39, 6.757,
7.1, 7.9 and 12.36 MHz are cut at half periods within the 2.6 ps budget,
and so is the S5 output at −300, 0 and 700 mV. The pilot-burst case, a
6.71 ± 1.32 MHz carrier at 3.75 MHz with both PAL subcarriers at 0.55,
cuts 9 519 edges, none outside the budget: 145 pits and 140 lands vanish
inside their bound, the worst error is 0.11 ps, and the worst ratio to the
bound past the peak is 0.97.

### Physical process

As NTSC.

### Sources

- As NTSC, with IEC 60856 §7.2.1 for IEC 60857 §7.2.1.
- IEC 60856 §4.7, §4.11, §4.12 and §4.15: the PAL speeds, radii and pitch.
- IEC 60856 Amendment 2 §13.4: with EFM, no analogue subcarriers.

### Model and equations

The edges, the polarity, the bracketing, the monotonicity check, the
solvers, the slice level and the cut past the carrier's peak are the same
equations. Only the numbers below change.

**Edge-time budget.** The NTSC derivation with PAL values. One IRE is 1 %
of blanking-to-white; the PAL equivalent is 7 mV, and a tenth of it is
0.7 mV, or 0.7 · 8/7 kHz = **800 Hz** of carrier (NTSC: 0.1 IRE,
1 214 Hz). With δt = δf/(2f²):

| Carrier | Allowed δt |
|---------|-----------|
| 5.39 MHz (pilot burst trough, S5) | 13.8 ps |
| 7.1 MHz (blanking) | 7.9 ps |
| 7.9 MHz (white) | 6.4 ps |
| 11.73 MHz (step to white from a settled burst, S4) | 2.9 ps |
| 12.36 MHz (step to white from the static pilot trough, S4) | 2.62 ps |

The PAL budget for S2 + S5 + S7 together is therefore **2.6 ps** per edge,
not NTSC's 4 ps: PAL's deviation per unit of the threshold is smaller
(800 Hz against 1 214 Hz) and its worst carrier higher (12.36 MHz against
12.15 MHz). It assumes the PAL round-trip level threshold is ±7 mV; the
budget scales in proportion to that threshold (plan Task 1.5, decision 5;
open item 1).

**Edge-time error.** For a run up to the longest PAL side (CLV, 55 to
145 mm at the 1.4 µm minimum pitch and 8.4 m/s: 4809 s), at the 12.36 MHz
worst-case carrier:

| Source | Bound |
|--------|-------|
| Hermite interpolant ([S2](s02-video-rate-converter.md#pal-iec-60856)), 1.16 × 10⁻⁴ rad | 1.49 ps |
| D3 phase and target rounding: 2 × ½ ulp of φ ≈ 2.2 × 10¹¹ rad (3.05 × 10⁻⁵ rad) | 0.39 ps |
| Edge time rounding: ½ ulp of t; 4809 s is past 4096 s | 0.45 ps (0.23 ps for runs up to 4096 s) |
| Solver | < 10⁻²³ s |
| **Total** | **2.34 ps**, 90 % of the 2.6 ps budget (2.11 ps up to 4096 s) |

S2's bound alone is 58 % of the PAL budget (37 % of 4 ps).

**With a slice level.** PAL records the analogue subcarriers or EFM, never
both (Amendment 2 §13.4). The s-interpolation error scales with (ω·h)⁴:

| Source | δs | Scaling from NTSC |
|--------|----|-------------------|
| Subcarriers (≤ 1.066 MHz) | 4.8 × 10⁻⁹ | (ω_I⁴ + ω_II⁴)·h⁴·a_A/384 at PAL's a_A = 0.099367 and Fm (NTSC's 5 × 10⁻⁷ scaled by (1.066/2.8125 · Fm,NTSC/Fm,PAL)⁴ gives 4.4 × 10⁻⁹) |
| EFM (same content, ≤ 2.3 MHz) | 6.4 × 10⁻⁷ | (Fm,NTSC/Fm,PAL)⁴ = 0.425 |

The subcarrier row is at PAL's a_A (S6); the EFM row assumes NTSC's
amplitude, and PAL's a_E is S6's (open item 2). δt = δs/(φ′·√(1 − s²)):

| Source | Carrier | δt, \|s\| ≤ 0.78 | δt, \|s\| < 0.999 |
|--------|---------|------------------|-------------------|
| Subcarriers | 5.39 MHz | 0.0002 ps | 0.003 ps |
| EFM | 5.39 MHz | 0.03 ps | 0.42 ps |
| EFM | 12.36 MHz | 0.013 ps | 0.18 ps |

At 12.36 MHz the total with EFM at its limit is 2.34 + 0.18 = 2.52 ps,
inside 2.6 ps. At 5.39 MHz, where the slice term is largest, the allowed
δt is 13.8 ps; there the Hermite bound converts to 3.4 ps and the phase
rounding to 0.90 ps, so the total (5.2 ps with the 4809 s time rounding)
is 38 % of what that carrier allows.
NTSC's flat 4 ps covers both carriers; on PAL the budget is checked at each.

**Monotone branches.** The slowest carrier is now the pilot burst's trough,
φ′ ≥ 2π · 5.39 MHz = 3.39 × 10⁷ s⁻¹, against 4.8 × 10⁷ s⁻¹ at NTSC's sync
tip. With NTSC's digital-silence |s′| ≈ 10⁷ s⁻¹ and |s| ≤ 0.78, the left
side is 1.6 × 10⁷ s⁻¹, half of φ′ (NTSC: a third).

**Past the carrier's peak, with the pilot burst's swing.** Every bound
that the NTSC note evaluates at the 7.6 MHz sync tip is evaluated at the
5.39 MHz pilot trough, where the carrier is slowest and the half-cycle
longest; the shortest half-cycle is at 12.36 MHz.

| Quantity | NTSC (7.61 MHz sync tip; 12.15 MHz) | PAL (5.39 MHz pilot trough; 12.36 MHz) |
|----------|--------------------------------------|----------------------------------------|
| r = s′/φ′ at \|s′\| ≈ 10⁷ s⁻¹ | 0.2 | 0.30 |
| s above which a pit can vanish, √(1 − r²) | 0.98 | 0.96 |
| Carrier phase per Fm interval (at the highest carrier) | 0.89 rad | 0.73 rad |
| \|cos θ\| in a piece that holds a turn | ≥ 0.45 | ≥ 0.515 |
| \|s″\| limit for the one-turn test, \|cos θ\|·φ′² | ≈ 10¹⁵ s⁻² | 5.9 × 10¹⁴ s⁻² |
| \|s″\| of the subcarriers at a_A | 4 × 10¹³ s⁻² | 5.7 × 10¹² s⁻² (scaled by (1.066/2.8125)²) |
| δt at a vanishing feature, √(2δs/\|F″\|), EFM | 36 ps; 23 ps | 33 ps; 15 ps |
| Longest feature that may or may not be cut | 72 ps | 67 ps |
| \|F′\| for which the budget holds, δs/budget | 3.8 × 10⁵ s⁻¹ | 2.4 × 10⁵ s⁻¹ |
| Shortest feature with edges inside the budget, 2\|F′\|/φ′² | 0.33 ns (0.25 % of a period) | 0.42 ns (0.23 % of a period) |

So, as on NTSC, the budget is exceeded only at the edges of pits and lands
shorter than about 0.4 ns, about a quarter of a percent of a carrier
period. The EFM slice level's own swing (S6) decides how many pits vanish;
the pilot burst moves where they vanish to the slowest carrier, where r is
largest and a pit vanishes at a lower |s|.

**Pit and land lengths against the cutting spot.** At s = 0 a pit or land
is half a carrier period long. At PAL's speeds (§4.7: CLV 8.4–9.5 m/s;
CAV 25 rev/s, 8.64 m/s at 55 mm and 22.78 m/s at 145 mm):

| Carrier | Half period | At 8.4 m/s | At 22.78 m/s |
|---------|-------------|------------|--------------|
| 12.36 MHz (shortest) | 40.5 ns | 0.34 µm | 0.92 µm |
| 7.1 MHz (blanking) | 70.4 ns | 0.59 µm | 1.60 µm |
| 5.39 MHz (longest) | 92.8 ns | 0.78 µm | 2.11 µm |

NTSC's shortest is 0.42 µm (12.15 MHz at 10.1 m/s). PAL's slower speeds
put blanking-carrier pits at about the 0.6 µm cutting-spot width
([S8](s08-disc-cutter.md)) and the shortest well under it. The features
that vanish or exceed the budget past the carrier's peak are 0.56 nm
(67 ps) to 3.6 nm (0.42 ns) long at 8.4 m/s, far below any spot. As on
NTSC, S7 cuts them and S8's Gaussian spot decides whether they survive.

### Parameters

| Register row | NTSC | PAL |
|--------------|------|-----|
| `S7.edge_budget` | 4 ps (derived) | 2.6 ps (derived, at a ±7 mV level threshold) |
| `S7.pit_polarity` | pit where cos φ > s (declared) | same |
| `S7.root_solver` | Newton, bisection fallback | same |
| `S7.monotone_slope_ratio` | 3 | same |
| `S7.vanished_crossing` | decided with the user | same |

### Assumptions and approximations

As NTSC.

### Input/output contract

As NTSC.

### Project YAML block

None, as NTSC.

### Ideal setting

As NTSC.

### Verification

As NTSC, with PAL carriers: constant carriers at 5.39, 6.757, 7.1, 7.9 and
12.36 MHz give edge intervals of 1/(2f) within 2.6 ps; S5's output at
−300, 0 and 700 mV likewise. Past the carrier's peak, the NTSC
triangle-wave and subcarrier cases are repeated on a carrier that follows
a pre-emphasised pilot burst (5.39–8.03 MHz), against the independent cut,
and the vanished pits are counted (plan Task 3.3).

Independent check (plan Task 6.2): as NTSC, on a PAL frame at CAV 55 and
145 mm (25 rev/s) and CLV 8.4 and 9.5 m/s, with the 2.6 ps limit.
Result (`verify_stages.py --standard pal`, 2026-12-05): 586 773 edges in each of the six runs (CAV
55, 80, 110, 144.99 mm; CLV 8.4 and 9.5 m/s), count and polarity right,
worst 0.095 ps and rms 0.007 ps from φ = (k + ½)π.

### Diagnostic tap

As NTSC.

### Open items

1. Settled with the user (plan Task 1.5): the PAL level threshold is
   ±7 mV, so the budget is 2.6 ps, with Fm = 6 × 4fsc. IEC 60856
   Figure 7a's ±0.5 % is a tolerance on the inserted test signal, checked
   on the truth, not a decoder threshold.
2. The EFM slice-level rows use NTSC's EFM amplitude and NTSC's
   digital-silence |s| ≤ 0.78 and |s′| ≈ 10⁷ s⁻¹. S6's PAL section gives
   a_E = 1.835808 alone; PAL programme |s| is estimated at 0.83–0.92 and is
   measured in plan Task 6.2. The subcarrier rows are settled (PAL plan
   Phase 4): a_A = 0.099367 alone gives δs ≤ 4.8 × 10⁻⁹ and, with
   |s| ≤ 2a_A = 0.20 on a PAL audio run, δt ≤ 0.0002 ps at 5.39 MHz.
