# S11 — Optical readout (`optical_readout`)

## Physical process

A focused laser spot scans the track through the transparent substrate. The
pits are shallow reliefs in the reflective layer; light reflected from a pit
and from the surrounding land interferes, so less light returns into the
objective when the spot is over a pit. The reflected beam falls on a
photodiode, whose current follows the pit pattern blurred by the spot.

## Sources

- IEC 60857-1986 §11.1: λ = 632.8 nm; NA = 0.40 ± 0.01; circular beam with a
  Gaussian intensity profile whose rim intensity is 23 ± 1 % of the centre;
  first diffraction ring < 2 % of the central peak.
- §11.2: "the readout spot is projected on a photodiode", with adequate
  bandwidth.
- §12.3.1 and Figure 17: HFMI = (V₂ − V₃)/V₁, where V₁ is the reading on an
  unpitted area, V₂ the maximum between pits and V₃ the minimum on pits.
  Figure 18 (replaced by Amendment 2, same limits): HFMI limits against track
  pitch, at a spatial frequency of 802 ± 26 pits/mm.
- BBC RD 1986/01 §1.2: spatial cut-off `fc = 2N/λ`; §3.6: measured cut-off
  ≈ 1 250 cycles/mm, agreeing with the theory; §3.3: the main
  high-frequency loss is the aperture loss of the reading spot.
- Philips Technical Review 33 (1973) pp. 186–189 (Bouwhuis & Burgstede):
  Gaussian pupil filling using about 80 % of the laser power; half-intensity
  spot diameter ≈ 0.9 µm; maximum modulation when the pit-bottom light is
  180° out of phase with the land light.
- Isailović 1985 §5.4.2 (eqs 5-87, 5-88), §5.6 (Fig. 5-38) and §3.1
  ([Isailović 1985](secondary-sources.md#isailović-videodisc-and-optical-memory-systems-1985)): with one objective both illuminating and collecting,
  the response "falls gradually" to a cut-off at `2NA/λ`; the
  diffraction-limited transfer is the overlap of two displaced pupils; the
  cut-off at 55 mm is 13.2 MHz (NA 0.4, λ 0.63 µm, 30 Hz). §3.4, App. 3.2
  and §6.3.2: the MTF's unequal attenuation of the FM sidebands changes the
  demodulated signal, depending on radius in CAV.
- Crosstalk ([secondary sources](secondary-sources.md)): Kondo (1993),
  780 nm, NA 0.5: −40 dB at 1.4 µm spacing, about −50 to −55 dB at
  1.65 µm; Satoh et al. (1990): about −40 dB at the carrier at 1.16 µm
  pitch, and "not monotonic in pitch" (side-lobes). Scaled by `λ/NA` to
  LaserVision, about −40 to −50 dB on the track. PTR 33 p. 187: crosstalk
  < −30 dB, −50 dB measured for 1 µm tracks. IEC 60857 §4.7.2 (Figure 4
  notes) lets CLV discs hold the angular velocity constant in short
  stretches "to minimize the effect of cross-talk from adjacent tracks".
- Disc noise: see the S9 note, "Surface noise" (Isailović §6.5, BBC Fig.
  9(f), Badger & Allen).
- To confirm (not yet read; [secondary sources](secondary-sources.md)): H.H.
  Hopkins, JOSA 69 (1979) 4–24; Bouwhuis et al. 1985, chapter "Read-out of
  optical discs"; Velzel, *Appl. Opt.* 17 (1978) 2029 (crosstalk).

## Model and equations

### Pupil

With the pupil radius normalised to 1, the Gaussian intensity across the
pupil is `exp(−β·ρ²)`. §11.1.3 sets the rim-to-centre ratio to 0.23, so

```
β = −ln 0.23 = 1.4697,   pupil amplitude a(ρ) = exp(−β·ρ²/2) for ρ ≤ 1
```

Cross-check: the fraction of a Gaussian beam's power inside the pupil is
`1 − e^(−β) = 0.77`, which agrees with PTR's "about 80 % of the laser power".

Derived spot properties (numerical evaluation of the Hankel transform of
`a(ρ)`):

| Property | Value | Check |
|----------|-------|-------|
| Half-intensity spot diameter | 0.871 µm | PTR: ≈ 0.9 µm |
| First diffraction ring | 0.72 % of peak | §11.1.4: < 2 % (uniform pupil: 1.75 %) |

### Detection and transfer function

§11.2 projects the whole returned spot onto one photodiode, so the detector
integrates all light the objective collects. For this arrangement, the
component of the signal that is linear in the disc's reflectance pattern has
the transfer function

```
H(ν) = ∫ a(η) a(η − ν) dη / ∫ a(η)² dη
```

the normalised autocorrelation of the pupil amplitude, with ν the spatial
frequency normalised to NA/λ. Derivation: the zero-order light reaching pupil
point η came from illumination direction η (amplitude a(η)); the first-order
light diffracted by a grating of frequency ν into η came from direction η − ν
(amplitude a(η − ν)); the detector integrates their interference over the
pupil. H is zero for ν ≥ 2, so the cut-off is

```
fc = 2·NA/λ = 1 264.2 cycles/mm
```

matching BBC §1.2 and the ≈ 1 250 cycles/mm that BBC §3.6 measured. The
inverse transform of H, the line-spread function, is the spot's intensity
profile integrated across the track, so it is **non-negative**, and the edge
response (its integral) rises monotonically.

Temporal cut-off `fc·v` for the scanning speeds of S8:

| Case | v | Cut-off |
|------|---|---------|
| CAV, 55 mm | 10.36 m/s | 13.09 MHz |
| CAV, 145 mm | 27.30 m/s | 34.52 MHz |
| CLV | 10.1–11.4 m/s | 12.77–14.41 MHz |

Pre-emphasis overshoot can take the instantaneous carrier to about 12.2 MHz
(S4). On CLV discs and at the inner CAV radius that lies close to the
cut-off, so those excursions are strongly attenuated by the readout itself.
This was a prediction for Phase 6 to check. Measured
([rf-occupancy.md](rf-occupancy.md)), the test patterns peak at 8.7–11.5 MHz,
where H at 55 mm is 2–19 dB below its value at the blanking carrier.

### Linear readout model (initial model)

The pit pattern along the track is `p(x)` = 1 on a pit, 0 on land. Written
with the D7 edges (`σ_k` = +1 at a pit start, −1 at a pit end) and the
line-spread function LSF with edge response ESF:

```
i(τ) = 1 − m · Σ_k σ_k · ESF(x_s(τ) − x_k)
```

`i` is normalised so that unpitted land reads 1 (V₁ = 1). `m` is the
modulation contrast of the pits.

**Setting m from the HFMI.** HFMI is defined on a pit train at
V = 802 pits/mm. Its third harmonic (2 406 cycles/mm) is above fc, so only the
fundamental of the 50 % square wave survives. The fundamental's peak-to-peak
amplitude is `(4/π)·H(V)`, so

```
HFMI = m · (4/π) · H(802 pits/mm),   H(802 pits/mm) = 0.21317   (ν/fc = 0.634)
```

The implementation (`src/optical_readout/readout_transfer.cpp`) evaluates
`H` by integrating across the track analytically (an erf) and along it with
64-point Gauss–Legendre quadrature after the substitution `x = cos θ`. It
reproduces the uniform-pupil closed form to 10⁻¹², and gives 0.21317 here.

**Physical limit of the linear model.** Because the LSF is non-negative,
`i` lies in [1 − m, 1]. On long pits, which the outer CAV radii resolve
fully, `i` reaches 1 − m. Intensity cannot be negative, so `m ≤ 1`, which
limits the linear model to

```
HFMI ≤ (4/π) · 0.21317 = 0.27142
```

Figure 18's band at the example pitch of 1.667 µm is about 0.17–0.41, with
midpoint 0.29. The linear model can therefore reach only the lower 40 % or so
of the band, and not the midpoint. This is a known limitation: a phase pit does not act
like a dark mark. Its signal comes from interference between pit and land
light (PTR p. 186), which the phase-pit model of plan Task 10.1 represents.

**Decision for the ideal baseline.** `m = 1`, giving HFMI = 0.27142. This is
the largest modulation the linear model represents without unphysical
intensity, and it lies inside the Figure 18 band at every pitch from 1.4 to
2.0 µm. The project may set a lower `hfmi`; a value that implies `m > 1` is a
validation error for the linear model.

### Readout rate

H is exactly zero above fc, so `i(τ)` is band-limited to `fc·v`. The largest
speed in range is CAV at the 150 mm disc edge (28.25 m/s → 35.7 MHz). S11
evaluates `i` at

```
Fr = 80 MHz
```

whose Nyquist frequency (40 MHz) is above every case, so sampling `i`
introduces no aliasing. Fr is twice the 40 MHz capture rate, so S13 can
sample by exact decimation after its anti-alias filter.

### Rendering

Implemented in `src/optical_readout/` (`ReadoutLineSpread`,
`MakeReadoutEdgeResponse`, `EdgeSumRenderer`, `LinearOpticalReadout`).

**Line-spread function.** `LSF(u) = 2∫₀^fc H(ν)·cos(2πνu) dν`, computed with
ν = fc·(1 − t²), which makes H's (fc − ν)^(3/2) behaviour at the cut-off
smooth in t, and 32 panels of 16-point Gauss–Legendre quadrature. H is
evaluated once, at the 512 nodes.

**Why the kernel cannot simply be truncated.** H has a corner at ν = 0
(`H ≈ 1 − c·|ν|`, as for every circular pupil), so the LSF falls only as
1/u² and `1 − ESF` as 1/u: 2.2 × 10⁻³ at 10 µm and 1.1 × 10⁻³ at 20 µm.
Cutting it off at any practical width would leave errors far above 10⁻⁶.

**Far field from the pattern's mean.** Write the pit pattern as
`p = ½ + d`. Inside the record `d = ±½` is the limited FM carrier, which
has no baseband content (the limiter's output is Σ odd harmonics of φ, with
no constant term), so the slowly varying far tail of the LSF sees only its
mean ½, which it passes with gain H(0) = 1. Only `d` needs the near
kernel:

```
i(τ) = 1 − m·[½ + ∫ k(x_s(τ) − x)·d(x) dx]
k = LSF·w,  w = 1 for |u| ≤ 10 µm, raised cosine to 0 at 20 µm
```

(register `S11.kernel_window`). The implemented transfer function is then
exact at DC and equals the kernel's transform K elsewhere, which matches H
within **1.1 × 10⁻⁴** at every spatial frequency of 110 cycles/mm or more
(unit tests; 110 cycles/mm is 3 MHz at the outer CAV speed, below the FM
spectrum's lower edge). The error peaks near the cut-off, where the window
smears H's corner, and falls only slowly with a wider window (6 × 10⁻⁵ at
±25 µm, 2.5 × 10⁻⁵ at ±40 µm), and not at all with a smoother taper, so
±20 µm is used. A pit pattern with content below 110 cycles/mm, such as
long pits from a future slice level (S6), would see K's DC mass,
1 − 0.00305, instead of 1; this must be revisited when audio or EFM exists.

**Edges.** With E the edge response of k, tabulated at 5 nm on [−W, W]
with Hermite interpolation (register `S11.kernel_table_spacing`):

```
i(τ) = 1 − m·[½ + M·d_left + Σ_window Δ_j·E(x_s(τ) − x_j)]
```

d steps by Δ = ±1 at each D7 edge; the steps within ±W of the spot are
summed and older ones are folded into `d_left`, the value of d just before
the window; M = E(W) = 0.99695 is the kernel's mass. The table's
interpolation error is below 1e-10 per edge (unit test against direct
integration), so below 1e-8 for the ≤ 64 edges in a window.

**The record's ends** (register `S11.record_boundary`, declared). The
record begins at arc length 0 (τ = 0) and ends at the cutting position of
the last frame. Outside it nothing is known about the track, so the pattern
there is taken as its mean, d = 0: the start adds a step `p₀ − ½`, with
`p₀` the state the first edge leaves (1 if it ends a pit, as S7 gives for
φ = 0), and the end a step `½ − p_end`. Only samples within 20 µm (2 µs at
the inner radius) of either end see these steps.

**Precision.** Arc lengths are doubles from the start of the run; at the
end of an hour (40 km) their spacing is 7 pm, 0.6 ps of track time, which
is within S7's 4 ps edge-time budget.

**Cost.** About 64 edges per sample at the inner radius, at 80 MHz.

**Host independence.** H is computed with the portable exp, log, erf,
arccos, sine and cosine of `src/dsp/portable_math.cpp`, and the
Gauss–Legendre rules with portable cosine, so the tables, and the RF, are
the same on every host (HLD §2.3).

### Aberrations (focus error and tilt)

Plan Task 8.4. S10 gives a static focus error `Δz` and tilts. The spot is
then aberrated, and the readout's transfer function becomes the normalised
autocorrelation of the **generalised pupil** `P(η) = a(η)·exp(i·2π·W(η)/λ)`:

```
H(ν) = ∫ P(η)·P*(η − ν) dη / ∫ |P(η)|² dη
```

This is the Fourier transform of the spot's intensity, with the
`e^{−2πiνx}` convention.

**Derivation.** As in "Detection and transfer function", the zero order
reaching pupil point η left the objective at η, and the first order
diffracted into η left at η − ν. Each carries the aberration of its
incident path, `W(η)` and `W(η − ν)`. Both then return to the same
point η and share the return path's aberration, which cancels from their
interference. The detector integrates the interference over the pupil.
So W enters once, through the incident pupil, as the Gaussian does.

**The aberration.** η is the pupil coordinate, normalised to the rim, with
x along the track and y across it. By the sine condition, the ray in air
has direction cosines `s = (NA·η, √(1 − NA²|η|²))`. With the nominal
substrate (n = 1.525, d = 1.225 mm, Figure 1a):

- **Defocus.** The information plane is `Δz` behind the focus inside the
  substrate:

  ```
  W_d = Δz·(√(n² − NA²|η|²) − n)
  ```

- **Tilt.** The optical path through a plane plate for a ray at angle ψ to
  its normal is `d·(n·cos ψ′ − cos ψ)`, with `sin ψ = n·sin ψ′` (Snell's
  law), that is `d·(√(n² − 1 + c²) − c)` with `c = cos ψ = s·N`. The
  objective is corrected for the untilted plate, so the tilt's aberration is

  ```
  W_t = d·(√(n² − 1 + c_N²) − c_N) − d·(√(n² − 1 + c_z²) − c_z)
  ```

  with N the tilted normal `(t_tan, t_rad, 1)/‖·‖` and `c_z = s_z`.

The value and gradient of W at η = 0 are removed. A linear term in W only
shifts the spot. Along the track the shift is a constant delay of the whole
RF; across it, the tracking servo takes it up. At 10 mrad the removed
shift is 4.2 µm, `d·t·(1 − 1/n)` to first order.

**Checks.**

- *Coma coefficient.* The part of `W_t` odd in the tilt's direction is
  third-order coma, `−W₃₁·ρ²·η_t`, with
  `W₃₁ = (d/2)·((n² − 1)/n³)·t·NA³`: 0.2315 λ at 10 mrad. A degree-5 fit of
  the exact `W_t` gives 0.2297 λ for the cubic term, and the unit test
  checks the leading order within 0.2 %. The even part is of order t², a
  defocus 10⁴ times smaller.
- *Defocus near the axis.* `W_d → −Δz·NA²ρ²/(2n)`, as the paraxial form.
- *Symmetry.* Defocus and radial tilt are symmetric along the track, so H
  is real. Only a tangential tilt makes H complex, and the spot asymmetric
  along the track.

**The edge kernel when H is complex.** The spot at `x_s` sees the pattern
at `x` through `LSF(x − x_s)`, so the edge kernel is the mirrored line
spread `k(u) = LSF(−u)`:

```
LSF(u) = 2∫₀^fc [Re H(ν)·cos(2πνu) − Im H(ν)·sin(2πνu)] dν
```

It is computed on the same 512 nodes and window as the reference kernel.
The edge-response table is built without mirroring when H is complex; its
Fourier transform is `H(ν)*`. The LSF is the line-integrated intensity of
the aberrated spot, so it stays non-negative, and the m ≤ 1 limit of the
linear model holds as before.

**Quadrature.** `AberratedTransfer` integrates the lens of overlap in the
frame of the shift. Along the shift it uses x = cos θ on each half (40
points); across it, 32 Gauss–Legendre points over the chord. It equals the
unaberrated H within 10⁻¹². Against an independent Cartesian integration
(200 × 200 points, `std::` functions) it agrees within 2·10⁻⁷, for focus
errors of 1.3 and −2.5 µm, tilts of 10 mrad and their combinations, from
0.2 to 1.8 NA/λ. Every function is portable (HLD §2.3).

**The change in the MTF, derived.** For a small aberration,
`H_ab(ν) ≈ H(ν) − ½⟨Δ²⟩` (and `+ i⟨Δ⟩`). Here
`Δ = 2π(W(η) − W(η − ν))/λ`, and `⟨·⟩` is the integral weighted by
`a(η)·a(η − ν)`, normalised by `∫a²`. For focus errors of 0.05 µm the
computed change equals this second-order term within 0.2 % (unit test;
plan Task 8.4 acceptance). At the IEC limits, relative to the in-focus
H at the 55 mm carrier:

| Case | H at the 8.59 MHz carrier (55 mm) | Demodulated change at 3.58 MHz | Chroma–luma delay |
|------|-----------------------------------|------------------------------------|-------------------|
| Focus ±1.3 µm | −0.41 dB | −0.01 dB | 0 |
| Focus 0.65 µm | −0.10 dB | 0.00 dB | 0 |
| Radial tilt 10 mrad | −0.14 dB | −0.08 dB | 0 |
| Tangential tilt 10 mrad | −0.29 dB | −0.27 dB | +23.2 ns |
| Tilt 7.07 + 7.07 mrad | −0.22 dB | −0.18 dB | +16.6 ns |

The demodulated change uses the narrow-band gain `(b + ā)/2` (open items),
with the temporal transfer `H*`. The spot at `x_s` sees the pattern through
`LSF(x − x_s)`, so a spatial frequency ν reaches the photocurrent as
`H(ν)*`. The delay is the group delay, the slope of the gain's phase. The
tangential tilt also advances the demodulated video as a whole, by about
39 ns, which is the coma's phase slope about the carrier left after the
spot's shift is removed. In the round trip ld-decode reads chroma–luma
delays of +29.2 and +20.9 ns for the two tilts, and its line alignment
absorbs the common advance ([metrics](../ntsc-round-trip-metrics.md),
"Disc impairments"). Focus within §11.3.2 leaves the
demodulated video almost unchanged, because it lowers the carrier and its
sidebands nearly alike. Only the RF level falls.

### Pit cross-section

Plan Task 8.3. With a pit width set in S9, the readout is no longer a
stripe. The two-dimensional transfer function is the radially symmetric
`H(√(ν² + ν_y²))` in focus, or `AberratedTransfer(ν, ν_y)` otherwise. It is
integrated across the track against the pit's cross-track spectrum Q, and
multiplied by the walls' along-track transfer S (S9 note):

```
H_eff(ν) = S(ν) · ∫ H₂(ν, ν_y)·Q(ν_y) dν_y
```

The integral uses `ν_y = Y(1 − t²)` on each half (32 points), which makes
the edge of H₂'s support smooth. It agrees with the S11 finite-width
integral of "Assumptions" within 2·10⁻⁶. The pairing `H₂(ν, ν_y) + H₂(ν, −ν_y)`
is `2·Re H₂` when the spot is symmetric along the track, and `2·H₂` when it
is symmetric across it (no radial tilt). Both halves are integrated only
when both tilts are set.

The DC gain `G₀ = H_eff(0)` is below 1: it is the part of the spot's light
that falls on a long pit. The far field passes the pattern's mean ½ with
gain G₀, so the rendering becomes

```
i(τ) = 1 − m·[½·G₀ + M·d_left + Σ_window Δ_j·E(x_s(τ) − x_j)]
```

The mean photocurrent is `1 − m·G₀/2`, and S13 subtracts that mean. For the
reference readout, G₀ = 1 exactly and the original code path is used, so
the ideal disc's RF is unchanged bit for bit.

### Adjacent tracks (crosstalk)

Plan Task 9.2. The spot's tails reach the neighbouring tracks, one track
pitch p (S8) either side, and their pits add a weak copy of the
neighbours' signal: crosstalk. With `adjacent_tracks: recorded` the readout
reads the run's own neighbouring revolutions. Crosstalk needs the S9 pit
geometry: pits read as stripes span every track, so there is no separate
neighbour to read.

**Transfer.** A pit track centred at `y₀` across the track, relative to the
spot, is read through

```
H(ν; y₀) = S(ν) · ∫ H₂(ν, ν_y)·Q(ν_y)·e^(2πi·ν_y·y₀) dν_y
```

(derivation: the spot at the origin reads `∫ I(u, y)·q(y − y₀) dy` along the
track; writing q through its spectrum Q gives the factor `e^(2πi ν_y y₀)`).
The followed track has `y₀ = −δ` for a tracking offset δ (S10, positive
outward), the inner neighbour `−p − δ` and the outer `+p − δ`. Pairing ν_y
with −ν_y as before: a spot symmetric along the track gives
`2·Re(H₂·e^(iθ))`, one symmetric across it `2·cos θ·H₂`, θ = 2πν_y·y₀.
Without radial tilt the two neighbours have the same transfer; a radial
tilt (positive outward) throws the coma's light to one side.

**Which pits.** A neighbour is the spiral one revolution in or out. The
point beside the spot on it is at the same disc angle, at arc length
`X_k(x)` = `CuttingTrajectory::NeighbourArcLength(x, k)` for k = ∓1: in CAV
`x(t ± 1/fr)`, in CLV the time at which the radius is `r ± p`. Over the
kernel's ±20 µm the tracks are taken as straight and parallel: their
curvature moves a track by at most 3.6 nm (20 µm at 55 mm), and the
neighbour's arc length differs from the followed track's by `p/r`
(3·10⁻⁵). The eccentricity and time-base error of S10 move the spot along
the spiral and do not change its neighbours.

```
i(τ) = 1 − m·[½·Σ_k G_k + Σ_k (M_k·d_left,k + Σ_j Δ_j·E_k(X_k(x_s) − x_j))]
```

for k over the followed track and its neighbours, each with its own kernel
E_k (from `H(ν; y₀)`, same window and table as the followed track's) and
DC gain `G_k = H(0; y₀)`. Every track reads the same pit pattern along the
spiral; the record's ends are padded with its mean as before
(`S11.record_boundary`), so the first revolution's inner neighbour and the
last revolution's outer one contribute only their mean, `½·m·G_k`: about
−3.8·10⁻³ each at 1.67 µm. The capture's mean (S13) includes them.

In CAV one revolution is one frame, so the neighbour beside any line is the
same line of the previous or next frame: crosstalk is line-locked, a faint
copy of the neighbouring frames' picture in place. In CLV the revolution
time changes with radius, so the neighbour's lines slide past the
followed track's.

**Levels.** The crosstalk of each neighbour at the blanking carrier,
`|H(ν; p)/H(ν; 0)|`, with 0.8 µm pits and 45° walls at the optimum depth
(vertical walls differ by 0.3 dB or less):

| Radius (CAV) | ν (cycles/mm) | p = 1.4 µm | 1.6667 µm | 2.0 µm |
|--------------|---------------|-----------|-----------|--------|
| 55 mm | 782 | −46.0 dB | −56.6 dB | −62.8 dB |
| 145 mm | 297 | −50.0 dB | −52.3 dB | −72.0 dB |

The two neighbours together are 6 dB higher where they are in phase. These
are within the −40 to −55 dB that Kondo and Satoh give scaled to
LaserVision. As Satoh notes, they are not monotonic: the spot's side-lobes
make H(ν; y₀) oscillate in y₀. A tracking offset therefore does not simply
raise the crosstalk. At 55 mm and 1.6667 µm, with the offset towards the
outer neighbour:

| Offset | Followed track | Nearer neighbour | Farther neighbour | Both |
|--------|----------------|------------------|-------------------|------|
| 0 | 0 dB | −56.6 dB | −56.6 dB | −50.6 dB |
| 0.05 µm | −0.05 dB | −53.1 dB | −67.5 dB | −51.6 dB |
| 0.1 µm | −0.19 dB | −51.7 dB | −60.5 dB | −55.7 dB |
| 0.2 µm | −0.75 dB | −52.2 dB | −47.7 dB | −55.5 dB |

("Both" adds the two in phase, as for identical frames in CAV; H(ν; y₀) can
be negative, so they partly cancel.) Kondo's "about 4 dB per 0.1 µm"
comes from a different spot and pitch; this model does not reproduce a
steady rate.

**Kernel accuracy.** The neighbour kernels' transforms match `H(ν; y₀)`
within 1.6·10⁻⁵ from 110 cycles/mm at pitches 1.4–2.0 µm (unit test), a few
per cent of the crosstalk at its weakest. The offset transfer itself equals
an independent Simpson integration within 10⁻¹².

**Cost.** Three tracks are read for every sample, and the samples wait one
revolution for the outer neighbour's edges, which keeps about two
revolutions of edges (about 18 MB) in memory. A run with crosstalk takes
about 2.6 times as long as one without.

### Disc noise

Plan Task 9.1. The disc's surface noise (S9 note, "Surface noise") is
rendered here, because it is read through the spot. Its spectrum along the
track is `ρ·R(ν)`, `R(ν) = ∫ |H₂(ν, ν_y)|² dν_y`, with the run's optics
(numerical aperture, rim intensity, focus and tilt): roughness is read as it
is, whatever the pits' shape, so the pit geometry and tracking offset do not
enter.

**Rendering.** The noise is generated on a grid fixed to the disc, every
δ = 0.25 µm along the track (register `S11.noise_rendering`):

```
n(x) = √(ρ·δ) · Σ_j g_j · k(x − j·δ)
```

with `g_j` independent standard normal values and k the zero-phase kernel
whose transform is √R. A sum of `g_j·k(x − jδ)` has the average spectrum
`|K(ν)|²/δ`; it is stationary because K is zero above
`1/(2δ)` = 2 000 cycles/mm, beyond the cut-off and the window's spread.
So n has the spectrum `ρ·R(ν)`. The value at the spot's position is added
to i(τ).

- **Kernel.** `k(u) = 2∫₀^fc √R(ν)·cos(2πνu) dν` on the readout kernel's
  512 nodes (√R behaves as `(fc − ν)^1.75` at the cut-off, smooth in the
  node map's t), windowed: unchanged to ±5 µm, raised cosine to zero at
  ±10 µm. Its transform matches √R within 1.2·10⁻⁴ of √R(0) from
  110 cycles/mm (unit test), so the noise spectrum is right to well under
  0.01 dB wherever the FM signal has content. R has a weaker corner at
  ν = 0 than H (a `ν²·ln ν` term), so a shorter window suffices.
- **Generator** (register `S11.noise_generator`): `g_j` is
  `GaussianSequence(seed)(j)` (`src/dsp/counter_noise.cpp`), addressed by
  the grid index: SplitMix64 (Steele, Lea & Flood 2014) at stream positions
  2j + 1 and 2j + 2 from the mixed seed, then Box–Muller with the portable
  logarithm and cosine. A value depends only on the seed and j, so the noise
  is independent of block size, thread count and host (HLD §2.3), and
  belongs to the place on the disc: a run that starts elsewhere reads the
  same disc.
- **Cost.** 80 grid points per sample. A run with surface noise takes about
  twice as long as one without.

**Cost.** Building the kernel evaluates H at 512 nodes:

| Case | Cost per kernel |
|------|-----------------|
| Focus error or tilt | about 0.1 s |
| Pit width, in focus | about 0.1 s |
| Pit width with an aberration | about 1–2 s |

A disc run builds the kernel once per pass.

## Parameters

| Register row | Value |
|--------------|-------|
| `S11.wavelength` | 632.8 nm (fixed) |
| `S11.numerical_aperture` | 0.40 ± 0.01 |
| `S11.rim_intensity` | 0.23 ± 0.01 |
| `S11.hfmi` | 0.27142 (derived: m = 1) |
| `S11.hfmi_reference_frequency` | 802 ± 26 pits/mm |
| `S11.readout_rate` | 80 MHz (derived) |
| `S11.kernel_window` | LSF unchanged to ±10 µm, raised cosine to 0 at ±20 µm (declared) |
| `S11.kernel_table_spacing` | 5 nm (declared) |
| `S11.record_boundary` | pattern = its mean outside the record (declared) |
| `S11.aberration_model` | generalised pupil, W on the incident path only; exact plate path; piston and tilt removed (derived/declared) |
| `S11.aberration_quadrature` | 40 × 32 points per half lens; cross-track 32 points (declared) |
| `S11.adjacent_tracks` | `blank` (ideal); `recorded` reads the neighbouring revolutions (needs S9 pit width) |
| `S11.neighbour_geometry` | same disc angle on the spiral, tracks straight and parallel over ±20 µm (declared) |
| `S11.noise_rendering` | grid 0.25 µm; kernel √R unchanged to ±5 µm, raised cosine to 0 at ±10 µm (declared) |
| `S11.noise_generator` | SplitMix64 + Box–Muller, addressed by grid index (declared) |

## Assumptions and approximations

- **Linear model.** Pit edges add linearly. Error: unknown until the
  phase-pit model exists; plan Task 10.1 quantifies it.
- **Pits as stripes across the track** (the ideal setting; with S9 geometry,
  "Pit cross-section" replaces it). The model uses the one-dimensional
  slice `H(νₓ, 0)`, which treats each pit as infinitely wide. A pit narrower
  than the spot (PTR: 0.8 µm against 0.87 µm) has a different effective
  transfer function. For the linear model the two-dimensional transfer is
  radially symmetric, so a centred pit of width w has
  `H_w(ν) = ∫ H(√(ν² + η²))·w·sinc(wη) dη`. For w = 0.8 µm (unit test):
  `H_w(0) = 0.72`, so a long pit reads 72 % as deep as a stripe; with m
  set from the HFMI at 802 pits/mm, the shape `H_w/H` differs by +8.7 % at
  300 cycles/mm, +3.7 % at 700, −5.2 % at 900, −13 % at 1000 and −18.9 % at
  0.833·fc. Across the carrier's sync-to-white range at 55 mm
  (734–898 cycles/mm) the difference is within ±5 %. This is the largest
  known error of the ideal readout; the width is itself unsourced (S9), and
  the phase-pit model (plan Task 10.1) replaces both.
- **Kernel window and far field.** Error 1.1e-4 in the transfer function
  above 110 cycles/mm (Rendering).
- **Focus and tilt.** At the ideal setting the disc is at the Figure 1a
  design point, in focus and untilted. With S10's focus error and tilt the
  spot is aberrated as in "Aberrations". The objective is ideal for the
  nominal substrate; its own aberrations and the substrate's tolerance are
  not modelled.
- **Adjacent tracks.** Blank at the ideal setting. With
  `adjacent_tracks: recorded`, the neighbouring revolutions are read
  linearly through the offset transfer; only the two nearest neighbours are
  read. The next ones, at 2p, are at least 12 dB below the nearest at 55 mm
  (−63 dB at 1.4 µm) and below −86 dB at 145 mm in the table's cases. The
  measured LaserVision crosstalk is not known (open items).
- **No noise** at the ideal setting. The disc's surface noise is rendered
  here when S9 sets it; detector noise is added in S12.
- The edge-response table's interpolation error is below 10⁻¹⁰ per edge,
  so below 10⁻⁸ in `i` (Rendering).
- **The record's ends** are padded with the pattern's mean (Rendering).

## Input/output contract

- **In:** D7. **Out:** D8 — `i(τ)` at Fr = 80 MHz, `τ = n/Fr` from the D1
  origin, normalised so land = 1.

## Project YAML block

`optical_readout`:

| Key | Type | Default | Range | IEC tolerance |
|-----|------|---------|-------|---------------|
| `numerical_aperture` | float | 0.40 | 0.30–0.60 | 0.39–0.41 (§11.1.2) |
| `rim_intensity` | float | 0.23 | 0.05–1.0 | 0.22–0.24 (§11.1.3) |
| `hfmi` | float | the largest value with m ≤ 1 (0.27142 at nominal optics) | > 0, and m ≤ 1; unset with S9 pit geometry | inside the Figure 18 band at the configured track pitch |
| `adjacent_tracks` | string | `blank` | `blank`, `recorded` (needs `disc_replicator.pit_width_um`) | — |

The wavelength is fixed at 632.8 nm (§11.1.1 gives no tolerance). The focus
error and tilt are `playback_mechanics` keys (S10); the pit geometry is in
`disc_replicator` (S9), and with it the pit contrast follows from the depth
instead of `hfmi`.

## Ideal setting

IEC §11 reference optics, m = 1, adjacent tracks blank, no noise. A run
with neither crosstalk nor surface noise is rendered by
`LinearOpticalReadout`, so the ideal disc's RF does not depend on those
settings' code.

## Verification

`tests/unit/test_readout_transfer.cpp` and
`tests/unit/test_optical_readout.cpp`: the computed H matches the
uniform-pupil closed form; the kernel's transfer matches H within 1.1e-4
from 110 cycles/mm; the LSF is non-negative; the table matches direct
integration within 1e-10; constant-frequency pit trains at 500, 802 and
1000 pits/mm give the predicted fundamental, `(2/π)·m·H`, within 1.1e-4 and
the mean level 1 − m/2; at 802 pits/mm the peak-to-peak is the HFMI,
inside Figure 18; the output does not depend on block size; and the
finite-width bound above. The spot diameter and ring level were computed
for this note (Pupil).

**Independent check.** `scripts/verify_stages.py` (plan Task 6.2) checks the
taps of real runs with tools written independently of the implementation
([scripts/README.md](../../../scripts/README.md)). H is recomputed from this
note's pupil by adaptive quadrature (`rf_analysis.readout_transfer`; it
reproduces the uniform-pupil closed form to 10⁻¹⁰ and 0.21317 at
802 pits/mm). In each constant-level window of one frame (as for
[S5](s05-fm-phase-modulator.md)), the photocurrent (D8) is fitted with a
constant and harmonics 1–5 of the carrier measured from φ, and compared with
`(2/π)·m·H(V)`, `(2/(3π))·m·H(3V)` and the mean `1 − m/2`, where
V = f/v with v from the S8 geometry and m from the resolved `hfmi`
(m = 1):

| Run | v (m/s) | Blanking: cycles/mm | ν/fc | Fundamental | 3rd harmonic | Worst error, all levels |
|-----|---------|---------------------|------|-------------|--------------|-------------------------|
| CAV 55 mm | 10.357 | 782.1 | 0.619 | 0.14699 | 0 (above fc) | 1.1 × 10⁻⁷ |
| CAV 80 mm | 15.065 | 537.7 | 0.425 | 0.31214 | 0 | 2.4 × 10⁻⁷ |
| CAV 110 mm | 20.714 | 391.0 | 0.309 | 0.42154 | 0.00252 | 2.2 × 10⁻⁶ |
| CAV 144.99 mm | 27.303 | 296.7 | 0.235 | 0.48828 | 0.03033 | 2.8 × 10⁻⁶ |
| CLV 10.1 m/s | 10.100 | 802.0 | 0.634 | 0.13572 | 0 | 1.1 × 10⁻⁸ |
| CLV 11.4 m/s | 11.400 | 710.5 | 0.562 | 0.19074 | 0 | 1.0 × 10⁻⁷ |

Measured and predicted amplitudes agree to the digits shown at all three
levels (sync tip, blanking, white). The worst error over all levels and
harmonics is 2.8 × 10⁻⁶, a twenty-fifth of the (2/π)·m·1.1 × 10⁻⁴ =
7.0 × 10⁻⁵ that the kernel's transfer error allows. The mean level is
1 − m/2 to 1.1 × 10⁻¹⁰. At CLV 10.1 m/s the blanking carrier is at
801.98 pits/mm, and its measured peak-to-peak, 0.27144, is the HFMI
(0.27142 at exactly 802 pits/mm) to the slope of H over that 0.02 pits/mm.

**Demodulated video gain.** The analytic signal of the photocurrent (1–18 MHz
band) is demodulated, and each FCC multiburst packet (line 18, on a 40 IRE
pedestal) is fitted at its frequency. Its deviation, divided by k times the
packet's amplitude in the `video_pre_emphasis` tap, is the readout's effect
on the demodulated video. The narrow-band estimate is `(a + b)/2` (open
items) at the packet's measured mean carrier:

| f (MHz) | Index | 55 mm: measured | estimate | 144.99 mm: measured | estimate |
|---------|-------|-----------------|----------|---------------------|----------|
| 0.5 | 0.97 | +0.09 dB | +0.09 dB | −0.00 dB | −0.00 dB |
| 1.25 | 0.57 | +0.55 dB | +0.54 dB | −0.02 dB | −0.01 dB |
| 2.0 | 0.42 | +1.33 dB | +1.31 dB | −0.04 dB | −0.04 dB |
| 3.0 | 0.30 | +2.65 dB | +2.62 dB | −0.11 dB | −0.08 dB |
| 3.58 | 0.26 | +3.45 dB | +3.44 dB | −0.14 dB | −0.12 dB |
| 4.1 | 0.23 | +4.25 dB | +4.19 dB | −0.20 dB | −0.15 dB |

The carrier is 8.58 MHz, so the 3.58 MHz gain lies between the +2.7 dB
(8.1 MHz) and +4.8 dB (9.3 MHz) predicted below. The estimate holds to
0.06 dB even at a modulation index near 1.

**Aberrations and pit cross-section** (`tests/unit/test_readout_optics.cpp`):

- The unaberrated generalised-pupil integral is H within 10⁻¹², in any
  direction.
- The aberrated integral matches an independent integration within
  2·10⁻⁷.
- The plate's coma and the defocus have their leading-order forms.
- The second-order MTF change holds for small focus errors.
- Defocus lowers H at every frequency.
- The tangentially tilted kernel's transform is `H*` within 1.1·10⁻⁴, with
  an imaginary part above 0.01.
- Rendered pit trains with focus error, tilt and pit geometry give the
  fundamental `(2/π)·m·|H_eff|` within 1.1·10⁻⁴ and the mean
  `1 − m·G₀/2`.

`scripts/verify_stages.py` also checks one frame at CAV 55 mm with a 1.3 µm
focus error and one with a 10 mrad tangential tilt. It compares the
photocurrent's fundamental and 3rd harmonic at the three levels with
`rf_analysis.readout_transfer_aberrated`, an independent integration of the
note's pupil. The worst error is 4.4·10⁻⁷. The blanking fundamental falls
from 0.14699 in focus to 0.13969 (−0.44 dB) with the focus error and to
0.14149 (−0.33 dB) with the tilt. A third run with 0.8 µm, 45° pits is
compared with `rf_analysis.readout_transfer_pit`, a separate integration
of the S9 cross-section, within 2·10⁻⁸; the mean is `1 − m·G₀/2`. The
blanking fundamental falls to 0.10290 (−3.1 dB).

**Adjacent tracks and noise** (`tests/unit/test_adjacent_tracks.cpp`,
`tests/unit/test_readout_noise.cpp`):

- The neighbour is one pitch out or in at the same angle, in CAV and CLV.
- `H(ν; y₀)` equals an independent Simpson integration within 10⁻¹²;
  mirroring a radial tilt mirrors the neighbours.
- Plan Task 9.2 acceptance, rendered: on a spiral whose pattern repeats each
  revolution (so the neighbours are in phase, as in CAV with a still
  picture), the crosstalk's fundamental equals
  `(2/π)·m·(H(ν_in; −p) + H(ν_out; +p))` within 10⁻⁶ relative, in phase
  with the followed track's, and the mean moves by `−½·m·(G_in + G_out)`.
- The surface noise: see the S9 note.

**Independent check** (`scripts/verify_stages.py`). Three CAV frames at
55 mm with 0.8 µm, 45° pits are read with and without
`adjacent_tracks: recorded`. In CAV the neighbours of the middle frame are
the frames either side, so the difference must equal the followed track's
own photocurrent one frame earlier plus one frame later, filtered by
`C(ν) = H(ν; p)/H(ν; 0)` (equal for both neighbours without radial tilt).
The transfer measured between them is compared with C from
`rf_analysis.readout_transfer_pit` at offset p, from 6 to 11 MHz, including
a zero of C near 9 MHz: within 0.3 % relative. The mean moves by
−7.585·10⁻³, as predicted. The round trips through ld-decode are in the
[metrics document](../ntsc-round-trip-metrics.md), "Noise, crosstalk and
the player".

## Diagnostic tap

`optical_readout`: D8 as `float64` at Fr with a descriptor. With crosstalk
or surface noise it carries them.

## Open items

- **Resolved: the Gaussian pupil weighting applies once.** van de Nes,
  Braat & Pereira (2006) §2.3, eqs (4)–(7)
  ([secondary sources](secondary-sources.md#open-access-sources-from-the-wider-search))
  write the reflected pupil field from the incident pupil field `A` and
  integrate it over the exit pupil with no further weighting, so the beam
  profile enters the transfer function once, as this note's model does.
  Kondo (1993) models an optical head the same way. The structure and the
  `2NA/λ` cut-off are also confirmed by Isailović §5.4.2 and §5.6. The
  literal `g = f` in Braat, Dirksen & Janssen §6.2 would apply the weighting
  twice; it is read as covering the lens's own aperture and aberrations,
  since the Gaussian is the incoming beam's profile and not a property of
  the lens. Checks ([approximate figures](secondary-sources.md#approximate-figures-from-the-final-search)): the integration gives the
  analytic uniform-pupil value (0.2507), and Toshiba's calculated roll-off
  for a 1990 Hi-Vision videodisc agrees with the model within about 1–2 dB
  at the same normalised frequency. Hopkins (1979) would still be a welcome
  direct check. The
  choice mattered. At 55 mm on the 8.1 MHz carrier, the uncompensated chroma
  error at 3.58 MHz (narrow-band estimate below) is +1.2 dB with a uniform
  pupil, +2.7 dB with the Gaussian applied once (this note's model), and
  +4.6 dB with it applied on both paths. HFMI at 802 pits/mm is 0.250, 0.213
  and 0.168 respectively.
- **Effect on demodulated video (prediction for Phase 6; confirmed, see
  Verification).** With the FM
  narrow-band approximation of Isailović eqs 6-17 and 6-18, a component at
  video frequency `f_m` demodulates with gain `(a + b)/2`, where `a` and `b`
  are `H` at `f_c − f_m` and `f_c + f_m` relative to `H` at `f_c`. That form
  holds for a real H. For a complex H (a tangentially tilted spot) the
  lower sideband enters conjugated, and the gain is `(b + ā)/2`: its phase
  is the demodulated video's phase shift. With this
  note's `H` at 55 mm and an 8.1 MHz carrier, the gain is +0.3 dB at 1 MHz,
  +1.0 dB at 2 MHz and +2.7 dB at 3.58 MHz (+4.8 dB at 3.58 MHz on a
  9.3 MHz carrier). At 145 mm it stays within −0.12 dB. So, without
  equalisation, chroma comes out larger at the inner radius, as Isailović
  App. 3.2 states. These are estimates, valid only for small modulation
  index. This effect is real and stays in the RF: the ideal disc's RF is
  test-point RF, and ld-decode compensates the MTF itself. The round trip
  therefore tests that compensation against this model; the S12 diagnostic
  equaliser separates the two when they disagree
  ([S12](s12-player-front-end.md)).
- The linear model cannot represent the upper part of the Figure 18 band
  (above). With S9 pit geometry it predicts an HFMI below the band for
  pits narrower than about 0.69 µm (S9 note). Both are to be resolved by
  the phase-pit model (plan Task 10.1).
- The objective's own aberrations, and a substrate thickness or index away
  from the Figure 1a design point (spherical aberration), are not
  modelled.
- Measured LaserVision crosstalk against pitch and tracking offset, in CAV
  and CLV (Velzel 1978, paywalled; or from captures, plan Task 10.2). The
  linear model's crosstalk depends on the pit width, which S9 leaves
  unsourced.
- The phase-pit model (plan Task 10.1) will need the crosstalk and the
  noise rendered through it.
