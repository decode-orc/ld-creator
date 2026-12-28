# S8 — Disc cutter (`disc_cutter`)

## Physical process

The laser beam recorder writes the limited signal into photoresist on a
rotating glass master. The focused laser spot moves outward along a spiral
while the disc turns, so recording time becomes position on the disc. Where
the laser is on, the exposed resist is later developed away and leaves a pit.

## Sources

- IEC 60857-1986 §4.7.1: CAV, 1 rotation per TV frame.
- §4.7.2: CLV, linear velocity 10.1–11.4 m/s; §4.7.3 and Figure 19:
  angular acceleration no more negative than −0.32 rad/s².
- §4.6: anti-clockwise rotation seen from the read side.
- §4.10–4.12: lead-in starts at ≤ 53.5 mm; the programme starts at ≥ 55 mm
  and ends at ≤ 145 mm (12-inch). §4.14: the lead-out is at least 2 mm
  wide.
- §4.15: track pitch 1.4–2.0 µm.
- Figure 18 note: pit spatial frequency `V = f / (2πR·fr)` pits/mm.
- BBC RD 1986/01 §2.4: the master is photoresist on glass, exposed by a blue
  laser; §3.6: the effective cutting spot "appears to be about 0.6 µm".
- Philips Technical Review 33 (1973) p. 179: real-time laser cutting into a
  prepared glass disc. B.A.J. Jacobs, "Laser beam recording of video master
  disks", Applied Optics 17(13) 2001–2006 (1978): positive photoresist, an
  electro-optic intensity modulator, a 350 nm line and NA 0.7, and a duty
  cycle of 0.4–0.6 for intermodulation at or below −24 dB. J.G. Dil &
  C.A. Wesdorp, Applied Optics 18(18) 3198 (1979): 457 nm and NA 0.7, and
  the master's pit profile ([secondary sources](secondary-sources.md#philips-papers-on-the-optical-video-disc-19741979)).
- Isailović, *Videodisc and Optical Memory Systems* (1985) ([Isailović 1985](secondary-sources.md#isailović-videodisc-and-optical-memory-systems-1985)):
  §2.3.1.4, the cut edges mark the zero crossings of the limited signal;
  App. 2.2, the exposure model; §2.3.1.2, edge distortion of about 0.1 µm;
  §2.3.1.6, the 40–60 % duty-cycle acceptance limit.
- US 4,456,914 and US 4,422,904 (MCA DiscoVision; [secondary sources](secondary-sources.md#open-access-sources-from-the-wider-search)):
  a LaserVision recorder with a 0.75 NA objective and a 0.8 µm spot, the
  beam's half-peak intensity set equal to the resist threshold, and a
  biasing servo that holds the duty cycle at 50/50. This supports zero
  length bias as the ideal setting: production recorders were servoed to
  remove it.
- Legierse & Pasman (1989) ([secondary sources](secondary-sources.md#legierse-and-pasman-materials-for-mastering-and-replication-processes-1989)):
  an Airy recording spot at 457.9 nm with NA 0.6 in the LaserVision
  exposure calculation (pp. 165, 170); a development rate "a quadratic
  function of the exposure" (p. 169); depth limited by the resist
  thickness, about 0.1–0.12 µm, after which development widens the pit
  laterally (pp. 169–170); development stopped at a set first-order
  diffraction intensity (p. 166).
- Isailović §2.6: a recorder "simple aperture corrector" keeps the
  black-level carrier's peak-to-peak exposure constant with radius, and
  the white level's amplitude equal to the sync tip's, with linear phase.
  No response is given; its reference [10] (Isailović, "MTF compensator for
  digital videodisc recording systems", Optica '80) was not found.
- US 4,616,356 (Optical Disc Corporation, Wilkinson & Dakin;
  [secondary sources](secondary-sources.md#open-access-sources-from-the-wider-search)):
  the corrector's form. Its gain is "substantially the inverse of the
  modulation transfer function of the recording objective lens" over the
  recorded band, realised as a linear-phase cosine equaliser. The
  equaliser sums the undelayed and twice-delayed signals against the
  once-delayed one, through "a delay line having a period of approximately
  33 ns" for an NTSC carrier of about 8 MHz. Its slope varies with track
  speed, and its gain at the crossover is held so that the average
  intensity is unchanged. The audio carriers are summed after it. US
  4,225,873 (which it incorporates) biases the modulator at its
  half-power point.

## Model and equations

The cutter maps each D4 edge time `t_k` to a position on the spiral: arc
length `x` along the track and radius `r`.

**CAV.** The angular velocity is one revolution per frame,
`ω = 2π·fr` with `fr` = 30000/1001 Hz. The radius advances by one track
pitch `p` per revolution:

```
r(t) = r₀ + p·fr·t
x(t) = ∫₀ᵗ ω·r(u) du = 2π·fr·(r₀·t + p·fr·t²/2)
```

**CLV.** The linear velocity `v` is constant. Each revolution covers an
annulus of width `p`, so the area swept per unit time is `p·v`:

```
2π·r·dr = p·v·dt   ⇒   r(t) = √(r₀² + p·v·t/π),   x(t) = v·t
```

The CLV angular acceleration follows from ω = v/r:
`dω/dt = −p·v² / (2π·r³)`. At the worst case allowed by §4.7.2 and §4.15
(v = 11.4 m/s, p = 2.0 µm, r = 53.5 mm), this is −0.27 rad/s², inside the
§4.7.3 limit, so a pure CLV spiral always satisfies §4.7.3. Figure 19 also
permits stepped CLV (constant-*n* stretches) to reduce crosstalk; that is
not modelled.

**Spatial frequency check.** Figure 18's note gives the pit spatial frequency
`V = f / (2πR·fr)` pits/mm for CAV. The HFMI is specified at
V = 802 ± 26 pits/mm. At the 8.1 MHz blanking carrier this is the radius
band 51.9–55.4 mm, so the HFMI reference is the CAV blanking carrier at the
inner edge of the programme area.

**Edge profile.** The cut edge is the exposure threshold contour of the
cutting spot convolved with the laser's on/off signal. At the ideal setting
(`exposure_model: perfect_step`) each D4 edge maps to a perfect step at its
position, with no length bias.

The form of the exposure model is sourced (Isailović App. 2.2). The exposure
along and across the track is

```
E(u, v) = (1/s) ∫ I(u′) · h(u − u′, v) du′
```

with `I` the laser intensity, `h` the cutting-spot intensity profile and `s`
the track speed. Two development thresholds bound the pit: resist starts to
etch at E₂ and is cleared to full depth at E₁. The E₂ contour gives the
pit's outer length and width, the E₁ contour its floor, and the gap between
them the wall slope. In CAV, `E ∝ 1/s ∝ 1/R`, which is why the recorder
raises the laser power with radius (§2.3.1.2, §2.6.1).

### Programme area

A run may hold the end of a lead-in and the start of a lead-out around its
programme, for a player to read across them (register `S8.programme_area`;
[playback-events plan](../playback-events-plan.md), D5). The input's frames
from `first_programme_frame` to `last_programme_frame` are the programme;
those before are lead-in and those after lead-out. The cutter cuts every
frame the same way: the areas differ only in the codes the input carries
(IEC 60857 and IEC 60856 clause 10), and set which limits apply:

- §4.11: the programme starts at a radius of at least 55 mm (`r` at the
  first programme frame);
- §4.12: the programme ends at a radius of at most 145 mm (the end of the
  last programme frame); the lead-out beyond may go further;
- §4.14: the lead-out, from the programme's end to the run's, is at least
  2 mm wide.

Without the keys every frame is programme, and §4.12 applies to the run's
end, as before. A run that holds only part of a lead-out (a few frames)
needs `disc_cutter.last_programme_frame` in `allow_out_of_tolerance`.

### Cutting exposure (`exposure_model: gaussian_spot`)

Plan Task 8.2. The model takes the sourced form above with these choices.

1. **Spot profile.** `h` is a circular Gaussian with full width at half
   maximum `w`. The default is `w` = 0.6 µm, BBC §3.6's "effective spot size
   of the 'cutting' laser … about 0.6 µm", read as the FWHM (a declared
   reading, confirmed with the user). The standard deviation is
   `σ = w / (2√(2 ln 2))` = 0.2548 µm.
2. **One threshold.** The pit is where `E` exceeds one threshold `θ`, so
   E₁ = E₂ and the cut has vertical walls. Wall slope is a pressed-pit
   property, set in S9. The default is `θ = ½` of a long pit's exposure, the
   rule of US 4,456,914: "one-half of the peak intensity is equal to the
   threshold power level".
3. **Constant exposure.** The recorder holds the exposure constant over the
   disc (Isailović §2.3.1.2), and `E` is normalised so that a long laser-on
   interval gives 1 at every radius. `θ` therefore does not depend on
   radius. Within one pit `s` changes by less than 10⁻⁵ (CAV, 1 µm at
   55 mm), which is neglected.
4. **Track centre only.** The pit's length is the contour on the track's
   centre line, v = 0. The cut's width, which the same contour gives
   (`w·√(log₂(1/θ))`, equal to `w` at θ = ½), is not used: S11 reads the pit
   as a stripe unless S9 sets a width.

On the centre line the cross-track integral of the Gaussian factorises out,
and with the laser switching at arc lengths `x_j` (σ_j = +1 on, −1 off),
starting from state `E₀`:

```
E(u) = E₀ + Σ_j σ_j · Φ((u − x_j)/σ)
```

where Φ is the standard normal distribution function. Each laser edge `k`
gives the crossing `E(u) = θ` between the midpoints to its neighbours, in the
direction of its polarity. If `E` does not cross there, the pit or land is
too short to develop, and both its edges vanish.

**Consequences, derived.**

- *Long, isolated pit.* Near its start `E = Φ((u − x)/σ)`, so the cut edge
  is at `x + σ·Φ⁻¹(θ)`; near its end at `x − σ·Φ⁻¹(θ)`. The pit is
  lengthened by

  ```
  b = 2σ·Φ⁻¹(1 − θ)
  ```

  0 at θ = ½, +64.0 nm at 0.45 and +129.1 nm at 0.4 (0.6 µm spot).
- *50 % carrier.* A laser train of period `P` that is on half the time
  has exposure

  ```
  E(u) = ½ + Σ_{n odd} (2/(nπ)) · exp(−2π²σ²n²/P²) · sin(2πnu/P)
  ```

  At θ = ½ the crossings fall exactly on the laser edges, by symmetry, so a
  constant carrier is cut unchanged. At other θ the duty cycle becomes
  `D = (P/2 − 2u₀)/P`, with `E(u₀) = θ`. The pit pattern then has a 2nd
  harmonic of amplitude `|sin 2πD|/π`. At the 8.1 MHz blanking carrier at
  55 mm (P = 1.2786 µm):

  | θ | Pit length | Duty cycle | Long-pit bias | 2nd harmonic of the pattern |
  |---|------------|------------|---------------|-----------------------------|
  | 0.40 | 782.0 nm | 61.2 % | +129.1 nm | 0.205 |
  | 0.45 | 709.5 nm | 55.5 % | +64.0 nm | 0.108 |
  | 0.50 | 639.3 nm | 50.0 % | 0 | 0 |
  | 0.55 | 569.1 nm | 44.5 % | −64.0 nm | 0.108 |
  | 0.60 | 496.6 nm | 38.8 % | −129.1 nm | 0.205 |

  Isailović §2.3.1.6 accepts 40–60 % at playback, so at 55 mm only
  0.41 ≲ θ ≲ 0.59 is acceptable by that criterion. The photocurrent's 2nd
  harmonic is `m·H(2V)·|sin 2πD|/π`. At 55 mm, 2V lies above the readout
  cut-off (16.2 MHz against 13.1 MHz), so it is invisible there; at 145 mm
  it passes.
- *FM carrier at θ = ½.* A pit between longer and shorter neighbours sees
  their exposure tails unequally, so its edges move. The exposure model
  gives this intersymbol effect; it is not a free parameter.

### Aperture corrector (`aperture_corrector: cosine`)

Outliers plan Task 5.3. The corrector equalises the laser drive before the
spot blurs it. The model takes US 4,616,356's cosine equaliser in zero-phase
form (its pure delay τ removed) about the half-power bias. The drive
P(x) is 1 while the laser is on, and the corrected drive is

```
P_eq(x) = max(0, P(x) − k·(P(x − d) + P(x + d) − 1)),   d = τ·v
```

whose transfer about the bias is `1 − 2k·cos(2πfτ)`. The choices:

1. **Delay.** τ = 33 ns, the patent's value (`aperture_corrector_delay_ns`).
   The gain is unchanged at the crossover f_c = 1/(4τ) = 7.58 MHz, the sync
   tip, against Isailović's black level.
2. **Strength.** k makes the gain's log-slope at f_c equal to that of the
   inverse Gaussian MTF, `exp(2π²σ²f²/v²)` (a declared reading of
   "substantially the inverse … over the range of frequencies recorded"):

   ```
   k = 4π·σ²·f_c²/v²
   ```

   For the 0.6 µm spot that is 0.44 at 55 mm and 0.063 at 145 mm (CAV),
   and 0.39 at 11 m/s (CLV). Between the 3.58 MHz chroma's sidebands of
   the blanking carrier (4.5 and 11.7 MHz) the cosine then rises 3.4×
   against the inverse MTF's 4.0× at 55 mm. k is taken at the track
   speed of each laser edge.
3. **Clipping.** The laser cannot go below zero. The drive goes negative
   only where a land is flanked by pits at ±d, so P_eq is clipped there.
   There is no upper limit (1 + k); the modulator's range is not sourced.
4. **Exposure.** With E the uncorrected exposure,
   `E_eq(u) = E(u) − k·(E(u − d) + E(u + d) − 1) + k·C(u)`, where C is the
   blurred indicator of the clipped set. The threshold and the crossing
   search are as above.

**Consequences, derived.**

- *A carrier at f_c* is unchanged: the taps are a quarter period either
  side, so `P(x − d) + P(x + d) = 1`.
- *Long runs.* A run longer than the spot plus 2d is exposed to k (laser
  off) or 1 − k (on), so the threshold must lie between them: at 55 mm only
  0.44 < θ < 0.56 for the 0.6 µm spot. The project validation enforces
  k < θ < 1 − k and k < ½ at the slowest speed; the 0.8 µm spot (k = 0.78
  at 55 mm) is refused.
- *Audio and EFM.* After the limiter they are in the duty cycle, whose
  low frequencies the corrector passes with gain `1 − 2k`, near zero at
  55 mm. US 4,616,356 avoids this by summing the audio after the equaliser,
  which an on/off recorder with a limiter cannot do. The option is
  therefore refused for projects with audio or EFM.

**Bound on the length bias.** A pit length bias `b` moves the duty cycle of
a carrier of frequency `f` at track speed `v` by `b·f/v`. Isailović §2.3.1.6
accepts a playback duty cycle of 40–60 %, which bounds `|b| ≤ 0.1·v/f`. That
is 0.13 µm for the 8.1 MHz blanking carrier at 55 mm (v = 10.36 m/s), the
same order as the "approximately 0.1 µm" of edge distortion in §2.3.1.2.
This is an acceptance limit on the whole recorded chain, not a value for the
cutter alone. With the default spot it corresponds to θ between about 0.41
and 0.59 (table above).

**Implementation.** `DiscCutter` (`src/disc_cutter/`). Φ is tabulated as
the edge response of the Gaussian over ±8σ, beyond which `1 − Φ < 7·10⁻¹⁶`
and Φ is replaced by its step. The table has a spacing of about 2 nm and
Hermite interpolation, so its error is `(h/σ)⁴·max|φ‴|/384`: 1.4·10⁻¹¹ of a
long pit's exposure at 0.6 µm, and 1.8·10⁻⁸ at the smallest allowed spot,
0.1 µm. That moves a crossing by less than 2·10⁻¹⁵ m. Each crossing is found by Newton's method from the
isolated-edge crossing, with bisection when a step leaves the bracket, to
10⁻¹⁵ m. A laser edge is resolved once every laser edge within 8σ of its
bracket is known, which makes the cut independent of block size. The D5
watermark is the start of the next bracket. A crossing pattern that would
break the alternation of pit starts and ends stops the run with an error.
With `perfect_step` the stage is unchanged from the ideal cutter, and its
RF is byte-identical.

## Parameters

| Register row | Value |
|--------------|-------|
| `S8.format` | `cav` or `clv` (required) |
| `S8.start_radius` | required |
| `S8.track_pitch` | required; 1.4–2.0 µm |
| `S8.linear_velocity` | required for CLV; 10.1–11.4 m/s |
| `S8.frame_rate` | 30000/1001 Hz (fixed) |
| `S8.edge_profile` | `perfect_step` (ideal) or `gaussian_spot` |
| `S8.cutting_spot` | 0.6 µm FWHM (BBC §3.6) |
| `S8.exposure_threshold` | ½ of a long pit's exposure (US 4,456,914) |
| `S8.aperture_corrector` | `none` (ideal) or `cosine` (US 4,616,356) |
| `S8.corrector_delay` | 33 ns (US 4,616,356) |
| `S8.length_bias` | derived from the exposure model |
| `S8.programme_area` | every frame (ideal); else the frames given, with §4.11, §4.12 and §4.14 per area |

**Why there are no defaults.** The standard gives ranges, not nominal values,
for the format, radius, pitch and CLV velocity. Choosing a default would be an
undocumented choice, so the block is required and each project states its
values. The example projects use a track pitch of 1.6667 µm, derived as the
programme band (145 − 55 = 90 mm) divided by the 54 000 frames of a one-sided
NTSC CAV disc given in the CVBS specification's file-size table
([index.md](../../cvbs-file-format-specification/docs/index.md)). This lies
inside §4.15.

## Assumptions and approximations

- The cutter's spiral is perfect: constant pitch, no radial or tangential
  error. The disc's eccentricity and time-base error are modelled at
  playback (S10). They are referred to the spindle, so they include any
  cutting error.
- Cutting exposure: one threshold, centre line only, exposure constant
  over the disc, Gaussian spot (above). Development nonlinearity (γ = 2–2.5,
  RCA 1978) and the second threshold are not modelled: with one threshold
  the cut is a contour of `E`, and a development curve only moves which
  contour that is, which `θ` already sets.
- The disc's turntable speed during cutting is exact (§4.7.1/§4.7.2 at the
  configured value).
- Aperture corrector (`cosine`): US 4,616,356's form, with its strength
  matched to the Gaussian spot's MTF slope at the crossover (a declared
  reading), zero-phase, biased at half power, clipped at zero and
  unbounded above. Whether a Philips or Pioneer LaserVision recorder used
  one is not documented: the patent is Optical Disc Corporation's, for
  linear (triangle-wave) recording with the audio added afterwards.
  Isailović §2.6 describes the aim without a response.

## Input/output contract

- **In:** D4 (edge times).
- **Out:** D5 — for each edge, `x_k = x(t_k)`, `r_k = r(t_k)` and polarity,
  plus the trajectory functions `x(t)`, `r(t)` for S10.

## Project YAML block

`disc_cutter` (required):

| Key | Type | Required | Range | IEC tolerance |
|-----|------|----------|-------|---------------|
| `format` | string | Yes | `cav`, `clv` | — |
| `start_radius_mm` | float | Yes | 41.5–150 (clamping area outer radius §4.5.2 to disc radius §4.2) | the programme must end at ≤ 145 mm (§4.12) |
| `track_pitch_um` | float | Yes | 0.5–5.0 | 1.4–2.0 (§4.15) |
| `linear_velocity_m_s` | float | CLV only | 5–20 | 10.1–11.4 (§4.7.2) |
| `exposure_model` | string | No (`perfect_step`) | `perfect_step`, `gaussian_spot` | — |
| `cutting_spot_fwhm_um` | float | No (0.6) | 0.1–2.0 | — |
| `exposure_threshold` | float | No (0.5) | 0.05–0.95 | — |
| `aperture_corrector` | string | No (`none`) | `none`, `cosine` | — |
| `aperture_corrector_delay_ns` | float | No (33) | 10–100 | — |
| `first_programme_frame` | int | No (0) | a frame of the run, at or before `last_programme_frame` | the programme starts at ≥ 55 mm (§4.11) |
| `last_programme_frame` | int | No (the run's last) | a frame of the run | the lead-out is ≥ 2 mm (§4.14) |

`linear_velocity_m_s` on a CAV project is a validation error. The exposure
keys are used only with `gaussian_spot`. `aperture_corrector: cosine` needs
`gaussian_spot`, a video-only project, and k < θ < 1 − k with k < ½ at the
run's slowest track speed ("Aperture corrector").

## Ideal setting

Perfect spiral and perfect edges (`perfect_step`) at the configured format,
radius and pitch.

## Verification

Unit tests (`tests/unit/test_disc_cutter.cpp`, plan Task 4.3):

- CAV: the radius after N = 1, 100 and 54 000 revolutions is `r₀ + N·p`,
  and each revolution's arc length is 2π times its mean radius.
- CLV: over 1800 s, the revolutions counted independently as ∫ v/(2πr) dt
  account for the radius gained at one pitch each, and the arc length is
  `v·t`.
- A constant 8.1 MHz carrier cut through S7 and S8 at 55 mm gives a CAV pit
  spatial frequency equal to the Figure 18 formula, 782.09 pits/mm, at every
  pit.
- Cutting exposure (plan Task 8.2 acceptance):
  - At θ = ½ a constant 8.1 MHz carrier is cut where the laser switches,
    within 10⁻¹³ m away from the record's ends.
  - At θ = 0.3, 0.4 and 0.6, with spots of 0.4 and 0.6 µm, every pit and
    land has the length the Fourier series predicts, within 10⁻¹² m. The
    pattern's 2nd harmonic, measured from the edges, is `|sin 2πD|/π`
    within 10⁻⁶.
  - A 5 µm isolated pit is lengthened by `2σ·Φ⁻¹(1 − θ)` at θ = 0.2, 0.5
    and 0.7.
  - A 0.2 µm pit is not cut by a 0.6 µm spot, and both its edges vanish.
  - The cut of an FM carrier is identical for blocks of 1, 7, 300 and all
    edges.
- Aperture corrector (outliers plan Task 5.3):
  - k = 0.4365 for the 0.6 µm spot at CAV 55 mm, and its log-slope matches
    the inverse MTF's at f_c.
  - A 50 % carrier at f_c = 1/(4τ) is cut where the laser switches, within
    10⁻¹³ m.
  - On an FM carrier (8.1 ± 1.5 MHz, CLV 11 m/s, θ ½), the clipped,
    equalised drive is rebuilt in the test segment by segment from the
    laser edges and its exposure summed with `std::erf`. At every cut edge
    it equals θ within 5 × 10⁻⁹, which is the crossing tolerance of
    10⁻¹⁵ m times the slope. Between edges it lies on the side the polarity
    gives, and the edges differ from the uncorrected cut.
  - The corrected cut is identical for blocks of 1, 7, 300 and all edges.

  The photocurrent's 2nd harmonic follows by the S11 verification:
  `m·H(2V)` times the pattern's harmonic.

**Independent check.** `scripts/verify_stages.py` (plan Task 6.2) checks the taps of real runs with tools written independently of the implementation ([scripts/README.md](../../../scripts/README.md)). Each `disc_cutter` (D5) edge is compared with
the `recording_limiter` (D4) edge of the same index mapped through this
note's formulas (CAV: s = (2π/T)(r₀t + p·t²/2T), r = r₀ + p·t/T; CLV:
s = v·t, r = √(r₀² + p·v·t/π)). One frame at CAV 55, 80, 110 and
144.99 mm and CLV 10.1 and 11.4 m/s: the polarities match at every edge,
the largest arc-length difference is 2.2 × 10⁻¹⁶ m (a few ulp) and the
largest radius difference 2.8 × 10⁻¹⁷ m, below 10⁻⁵ ps of track time
against the 4 ps S7 budget.

The cutting exposure is checked the same way. One frame at CAV 55 mm, with a
0.6 µm spot and θ = 0.4, is recomputed from the D4 tap in NumPy (an erf
sum over ±10 neighbours and bisection). All 567 057 edges are cut, none
vanish, and the D5 edges agree with the recomputation within
1.1 × 10⁻¹⁵ m. Each pit end moves out by 74.4 nm on average, a pit − land
difference of 297.6 nm. That agrees with the table above (2 × 129 nm for a
long pit, less for the shorter FM pits at sync).

## Diagnostic tap

`disc_cutter`: D5 as binary records (`float64` arc length, `float64` radius,
`int8` polarity) with a descriptor.

## Open items

- The spot profile and threshold are sourced only approximately: BBC's
  0.6 µm is an "effective" size read as a FWHM; US 4,456,914 gives the
  threshold rule but a "0.8 micron diameter" spot at NA 0.75, about 0.33 µm
  FWHM if that is the Airy diameter. The sweep covers 0.3–0.8 µm. Resist
  constants at the recorder's 457.9 nm line are still missing
  ([source acquisition](source-acquisition.md)): Jacobs (1978) gives
  60 mJ/cm² at 350 nm only. Approximate values
  ([approximate figures](secondary-sources.md#approximate-figures-from-the-final-search)): AZ 1350J Dill constants at 436 nm (Kim 1984) and 404.7 nm
  (Dill & Shaw 1977); development nonlinearity γ = 2–2.5 (RCA 1978).
  Legierse & Pasman (1989) give a development rate ∝ exposure², which is an
  exponent of the rate, not a contrast γ; no constants. Dil & Wesdorp (1979)
  take the rate as linear in the exposure.
- Legierse & Pasman's NA 0.6 Airy spot is narrower than the default. Its
  line spread has a FWHM of 0.382 µm (computed: 0.50 λ/NA), so a ½
  threshold cuts 0.38 µm. The 0.53 µm top width measured on their
  LaserVision replica (S9) needs the line spread's 0.25 contour, which
  matches their account of over-development widening the pit at the glass.
  BBC's 0.6 µm "effective" spot at ½ gives 0.60 µm. The spot, the threshold
  and the recording NA are therefore not separately sourced; only the
  resulting width is (S9). Dil & Wesdorp (1979) give the production optics
  (457 nm, NA 0.7, a spot "between an Airy disk and a Gaussian") and the
  resulting master, 625 ± 15 nm wide at the top, but no threshold: the
  development is stopped on the diffraction orders, not at a dose.
- The duty cycle discs were cut with. Bögels (1976) gives a pit-to-land
  ratio of typically 55:45 and at most 60:40; Jacobs's (1978) masters read
  f₀ ± f₁ at −27 dB (inner) and −30 dB (outer) for a −14 dB subcarrier,
  which is 0.07 and 0.05 from ½ if the readout adds none (derived). Neither
  says which side of ½. The product law behind both papers' figures,
  subcarrier over carrier × |cos πD|, is this stage's own (−24.2, −36.2 and
  −26.2 dB at D = 0.6 against their −24, −36 and −26). Whether recorders
  offset the duty cycle on purpose, as Velzel (1978) and Bouwhuis & Braat
  (1978) suggest, bears on the video replica
  ([S11](s11-optical-readout.md#calibration-against-measured-data)).
- The second development threshold (wall slope from the cut) is not
  modelled. The pressed pit's wall slope is an S9 key instead. Legierse &
  Pasman give its mechanism: with a rate ∝ E² and a fixed development time,
  depth follows E² until it reaches the resist thickness, so the
  full-depth region is a threshold contour of `E` (this stage's θ) and the
  walls are the E² profile between that contour and the surface. No angle
  is given.
- The aperture corrector (outliers plan Task 5.3) does not remove U5: its
  predicted and measured effect on the chroma is in the metrics
  ([recorder aperture corrector](../ntsc-round-trip-metrics.md#recorder-aperture-corrector-outliers-plan-task-53)).
  No LaserVision recorder's corrector response, or confirmation that one
  was used, has been found.

## PAL (IEC 60856)

Implemented ([PAL plan](../pal-parity-plan.md) Task 3.3). The cutter,
its equations and its exposure model are the same; the rotation rate, the
CLV speeds and the aperture corrector's delay change. Unit tests: CAV
turns at 25 rev/s and CLV holds 8.4 and 9.5 m/s; the 7.1 MHz blanking
carrier at 55 mm is 821.82 pits/mm; the corrector's strength is k = 0.4819
at the inner CAV radius and 0.3986 at 9.5 m/s, and the validator refuses
it at 8.4 m/s, where k ≥ 0.5.

### Physical process

As NTSC.

### Sources

IEC 60856 §4 against IEC 60857 §4, value by value. Only the rotation and
the CLV speeds differ.

| Clause | IEC 60857 (NTSC) | IEC 60856 (PAL) |
|--------|------------------|-----------------|
| §4.2 outer radius | 150 ± 0.5 mm (12-in) | same |
| §4.5.2 clamping area outer radius | 41.5 mm | same |
| §4.6 rotation seen from the read side | anticlockwise | same |
| §4.7.1 CAV | 1 rotation per TV frame: 30000/1001 rev/s | 1 rotation per TV frame: 25 rev/s |
| §4.7.2 CLV linear velocity | 10.1–11.4 m/s (Figure 19) | 8.4–9.5 m/s (Figure 20) |
| §4.7.3 CLV angular acceleration | ≥ −0.32 rad/s² (Figure 19) | ≥ −0.32 rad/s² (Figure 20) |
| §4.10 lead-in start | ≤ 53.5 mm | same |
| §4.11, §4.11.1 programme start | ≥ 55 mm; ≥ 30 tracks | same |
| §4.12 programme end | ≤ 145 mm (12-in), 96 mm (8-in) | same |
| §4.14 lead-out | ≥ 2 mm, CAV and CLV | same |
| §4.15 track pitch | 1.4–2.0 µm | same |
| Spatial frequency formula | Figure 18: `V = f/(2πR·fr)`, 802 ± 26 pits/mm | Figure 19 (Amendment 2: `S_t`, same formula and band) |

- BBC RD 1986/01 §2.4 and §3.6: the disc whose cutting spot "appears to
  be about 0.6 µm" was mastered on Philips equipment at 1500 r.p.m.,
  which is 25 rev/s, the PAL CAV rate. The default spot is therefore
  sourced from a disc cut at PAL speed.
- US 4,616,356 gives the corrector's 33 ns for "an NTSC carrier of about
  8 MHz" only. No PAL value is published. The PAL delay is a declared
  scaling (plan Task 1.5, decision 4).
- CVBS specification, file-size table
  ([index.md](../../cvbs-file-format-specification/docs/index.md)): a CAV
  side is 36 min PAL, 54 000 frames, as on NTSC; a CLV side 64 min.

### Model and equations

**CAV.** The NTSC equations hold with `fr` = 25 Hz exactly (§4.7.1):

```
r(t) = r₀ + 25·p·t,   x(t) = 50π·(r₀·t + 25·p·t²/2)
```

At 55 mm the track speed is 2π · 25 · 0.055 = 8.6394 m/s (NTSC
10.3569 m/s); at 145 mm 22.777 m/s; at the 150 mm disc edge 23.562 m/s.

**CLV.** The NTSC equations hold with v in 8.4–9.5 m/s. The worst
angular acceleration allowed by §4.7.2 and §4.15 is at v = 9.5 m/s,
p = 2.0 µm, r = 53.5 mm: `−p·v²/(2π·r³)` = −0.188 rad/s², inside §4.7.3
(NTSC −0.270 rad/s²). A pure CLV spiral always satisfies §4.7.3.

**End radius (§4.12).** The programme must end at ≤ 145 mm on both standards.
In CAV the end radius is `r₀ + N·p` for N frames, the same in frames as
NTSC: 54 000 frames at 1.6667 µm from 55 mm end at 145.0 mm, which is the
derivation of the example pitch, unchanged. In CLV it is
`√(r₀² + p·v·T/π)`: a 64 min side from 55 mm at 1.6667 µm ends at
141.9 mm at 8.4 m/s and at 149.6 mm at 9.5 m/s, which the validator
refuses.

**Spatial frequency check.** The PAL blanking carrier is 7.1 MHz
(IEC 60856 §9.2.2). Figure 19's band, 802 ± 26 pits/mm, is the CAV radius
band 54.59–58.25 mm at 7.1 MHz (`R = f/(2π·V·25)`; NTSC 51.9–55.4 mm), with
802 pits/mm at 56.36 mm. At 55 mm the blanking carrier is 821.82 pits/mm,
inside the band. On CLV it is `7.1 MHz/v`: 845.2 pits/mm at 8.4 m/s, outside
the band, and 747.4 pits/mm at 9.5 m/s. So on PAL the HFMI reference is
the blanking carrier near the inner edge of a CAV programme, as on NTSC,
but it is not the slowest CLV disc's blanking carrier (NTSC: 8.1 MHz at
10.1 m/s is 801.98 pits/mm). See S9 for what this means for the noise
reference.

**Edge profile and cutting exposure.** Unchanged. The exposure is a
function of arc length, the spot and the threshold, none of which depends
on the standard. The PAL blanking carrier at 55 mm has the period
P = 8.6394/7.1 MHz = 1.2168 µm (NTSC 1.2786 µm). With the 0.6 µm spot,
computed from the Fourier series above:

| θ | Pit length | Duty cycle | Long-pit bias | 2nd harmonic of the pattern |
|---|------------|------------|---------------|-----------------------------|
| 0.40 | 756.4 nm | 62.2 % | +129.1 nm | 0.220 |
| 0.45 | 681.0 nm | 56.0 % | +64.0 nm | 0.117 |
| 0.50 | 608.4 nm | 50.0 % | 0 | 0 |
| 0.55 | 535.8 nm | 44.0 % | −64.0 nm | 0.117 |
| 0.60 | 460.4 nm | 37.8 % | −129.1 nm | 0.220 |

The long-pit bias is the spot's alone and is unchanged. The shorter
period widens the duty-cycle spread a little, so Isailović's 40–60 % holds
for about 0.42 ≲ θ ≲ 0.58 at 55 mm (NTSC 0.41–0.59). The pattern's 2nd
harmonic, 2V = 14.2 MHz at 55 mm, lies above the readout cut-off
(2NA/λ · 8.6394 m/s = 10.92 MHz) and is not read; at 145 mm (cut-off
28.79 MHz) it is.

**Aperture corrector.** The equations are unchanged. The delay is scaled
to the carrier so that the taps have the same phase at blanking as
NTSC's (plan Task 1.5, decision 4; declared):

```
τ = 33 ns · 8.1 MHz / 7.1 MHz = 33 · 81/71 ns = 37.648 ns
2π · 7.1 MHz · τ = 2π · 8.1 MHz · 33 ns = 1.6795 rad
```

The crossover `f_c = 1/(4τ)` = 6.640 MHz, 117 kHz below the PAL sync tip
(6.757 MHz; S5). On NTSC it is 7.576 MHz, 24 kHz below the 7.6 MHz sync
tip. With `k = 4π·σ²·f_c²/v²`, for the 0.6 µm spot (σ = 0.2548 µm):

| Track speed | k, PAL (37.648 ns) | Allowed θ, k < θ < 1 − k |
|-------------|--------------------|--------------------------|
| CAV 55 mm, 8.639 m/s | 0.4820 (0.4819 at the 37.65 ns default) | 0.482–0.518 |
| CAV 145 mm, 22.777 m/s | 0.0693 | 0.069–0.931 |
| CLV 8.4 m/s | 0.5098 | none: k ≥ ½, refused |
| CLV 9.5 m/s | 0.3986 | 0.399–0.601 |

(NTSC: 0.4365 at CAV 55 mm, 0.4590 at 10.1 m/s.) k grows as `f_c²/v²`:
PAL's crossover is 0.877 of NTSC's, its slowest speeds 0.834 (CAV) and
0.832 (CLV) of NTSC's. So the PAL constraint binds harder. At 8.4 m/s
the largest spot with k < ½ is 0.594 µm FWHM, and the 0.6 µm spot is
refused below 8.482 m/s. The 0.8 µm spot is refused at every PAL
inner radius (k = 0.857 at CAV 55 mm). Keeping 33 ns on PAL would make it
worse (k = 0.627 at CAV 55 mm).

Between the PAL chroma sidebands of the blanking carrier
(7.1 ∓ 4.434 MHz = 2.666 and 11.534 MHz) the cosine rises 8.50× against
the inverse MTF's 8.69× at CAV 55 mm (NTSC 3.4× against 4.0×). The upper
sideband lies above the 10.92 MHz readout cut-off there, so the readout
does not pass it whatever the corrector does (S11).

**Bound on the length bias.** `|b| ≤ 0.1·v/f` gives 0.122 µm for the
7.1 MHz carrier at CAV 55 mm and 0.118 µm at CLV 8.4 m/s (NTSC 0.13 µm).

### Parameters

| Register row | NTSC | PAL |
|--------------|------|-----|
| `S8.frame_rate` (`S8.cav_rotation`) | 30000/1001 Hz | 25 Hz (§4.7.1) |
| `S8.linear_velocity` | 10.1–11.4 m/s | 8.4–9.5 m/s (§4.7.2) |
| `S8.clv_acceleration_limit` | ≥ −0.32 rad/s², Figure 19 | ≥ −0.32 rad/s², Figure 20 |
| `S8.corrector_delay` | 33 ns, sourced | 37.65 ns, declared (33 × 81/71) |
| `S8.length_bias` acceptance bound | ≈ ±0.13 µm (55 mm, 8.1 MHz) | ≈ ±0.12 µm (55 mm, 7.1 MHz) |

Every other row (radii, pitch, spot, threshold, exposure reach, the
corrector's form) is the same on both standards.

### Assumptions and approximations

As NTSC. The aperture corrector's PAL delay is a declared scaling: no
source gives a PAL recorder's corrector, or confirms that one was used.

### Input/output contract

As NTSC.

### Project YAML block

`disc_cutter`, with these standard-dependent entries (plan Task 2.6):

| Key | NTSC | PAL |
|-----|------|-----|
| `linear_velocity_m_s` IEC tolerance | 10.1–11.4 (IEC 60857 §4.7.2) | 8.4–9.5 (IEC 60856 §4.7.2) |
| `aperture_corrector_delay_ns` default | 33 | 37.65 |

Ranges are unchanged (`linear_velocity_m_s` 5–20; delay 10–100 ns). The
corrector's validation (k < θ < 1 − k, k < ½ at the run's slowest track
speed) is unchanged in form and uses the PAL speeds and delay.

### Ideal setting

As NTSC.

### Verification

As NTSC, with PAL cases (plan Task 3.3):

- CAV: the radius after N = 1, 100 and 54 000 revolutions is `r₀ + N·p`,
  N revolutions take N/25 s, and each revolution's arc length is 2π times
  its mean radius.
- CLV at 8.4 and 9.5 m/s over 1800 s: revolutions counted as
  ∫ v/(2πr) dt account for the radius gained.
- A constant 7.1 MHz carrier cut at CAV 55 mm has 821.82 pits/mm at every
  pit.
- A CLV 64 min run from 55 mm at 1.6667 µm and 9.5 m/s is refused
  (149.6 mm); at 8.4 m/s it is accepted (141.9 mm).
- Exposure: the θ = 0.4 and 0.6 rows of the table above, within the NTSC
  tolerances.
- Corrector: k = 0.4819 for the 0.6 µm spot at CAV 55 mm with the PAL
  default; a 50 % carrier at 6.640 MHz is cut where the laser switches;
  the validator refuses the 0.6 µm spot at CLV 8.4 m/s and accepts it at
  8.5 m/s.

Independent check: `scripts/verify_stages.py` with T = 1/25 s, one frame at
CAV 55, 80, 110 and 144.99 mm and CLV 8.4 and 9.5 m/s, against the same
bounds as NTSC.
Result (`verify_stages.py --standard pal`, 2026-12-05): every edge's arc length within 1.1 × 10⁻⁷ nm and
radius within 1.4 × 10⁻⁸ nm of the formulas (at most 4.9 × 10⁻⁶ ps of
track time). The cutting exposure (0.6 µm spot, threshold 0.4): 586 773
edges, none dropped, within 1.11 × 10⁻¹⁵ m of the independent exposure
crossings; pit ends move out 76.7 nm on average.

### Diagnostic tap

As NTSC.

### Open items

- The aperture corrector's PAL delay is a declared scaling of an NTSC
  patent value; no PAL recorder's corrector is documented. With the
  default spot it cannot be used on the slowest PAL CLV discs (k ≥ ½
  below 8.482 m/s).
- The PAL default is 37.65 ns, 33 × 81/71 = 37.648 ns to two decimals
  (plan Task 1.5, decision 4).
