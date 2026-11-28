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

**Edges.** With |s| < 1 (S6 guarantees |s| < 0.999), the solutions of
cos φ = s on carrier cycle k are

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

If it is not, the stage stops with an error naming the D3 sample. With digital
silence at |s| ≤ 0.83 (S6), |s′| is about 10⁷ s⁻¹, so the left side is
about 1.8 × 10⁷ s⁻¹ against φ′ ≥ 4.8 × 10⁷ s⁻¹ at the 7.6 MHz sync tip.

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
for |s| ≤ 0.83 (digital silence; 1/√(1 − s²) ≤ 1.8) and at the S6 limit
|s| < 0.999 (1/√(1 − s²) ≤ 22.4), which programme EFM approaches only at
its rare peaks (S6 note, "Bound on |s|"):

| Source | δs | δt, \|s\| ≤ 0.83 | δt, \|s\| < 0.999 |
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
bracket, bisection fallback) and `CheckSliceSlope`. The Hermite interpolant
of s is `HermiteValue` in `dsp/hermite_phase.h`, shared with the carrier
diagnostic. An interval that holds a `SliceBreak` (an EFM transition) is
split there: `SliceInterpolant` holds one Hermite piece on [0, u_b] and one
on [u_b, 1], each on its own end values and one-sided slopes, and
`CheckSliceSlope` bounds each piece. Without a break the first piece is the
whole interval, computed exactly as before, so audio-only edges are
unchanged (checked against the previous build's RF). The carrier diagnostic
interpolates s in the same two pieces.

## Parameters

| Register row | Value |
|--------------|-------|
| `S7.edge_budget` | 4 ps (derived) |
| `S7.pit_polarity` | pit where cos φ > s (declared) |
| `S7.root_solver` | Newton in the bracket, bisection fallback; 2ε step, 64 iterations |
| `S7.monotone_slope_ratio` | 3 (Fritsch & Carlson 1980) |

## Assumptions and approximations

- An ideal limiter: zero rise time and no hysteresis. The physical rise time
  of the cut appears as the cutting-spot exposure profile in S8, where it
  belongs, not here.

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
  identical for blocks of 1, 7, 4096 and the whole run; a slice level that
  changes faster than the carrier is rejected.
- With slice breaks: a triangle-wave s (±0.3, slope ±2 × 10⁶ s⁻¹), whose
  kinks lie off the sample grid and are given as breaks. Each piece is
  linear, which the split Hermite reproduces exactly, so every edge is the
  analytic root to 10⁻¹⁶ s, for blocks of 1, 7 and 4096. Without the
  breaks the same s errs by more than 1 ps.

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
