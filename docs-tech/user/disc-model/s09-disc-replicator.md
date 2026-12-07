# S9 — Disc replicator (`disc_replicator`)

## Physical process

The developed glass master is electroplated to make a metal master; further
electroforming generations lead to the stamper, which moulds the pits into a
transparent substrate. The substrate is coated with a reflective layer, and
two substrates are bonded information side to information side. The player
reads through the transparent substrate, so it sees each pit as a relief in
the reflective layer.

## Sources

- IEC 60857-1986 Introduction: a transparent substrate carries the
  information under a reflective coating; two substrates are assembled
  information surface to information surface; readout is through the
  substrate.
- Amendment 1 Figure 21: material build-up (substrate, information pits,
  reflective layer, glue and protective layer).
- §5.1 and Figure 1a: substrate refractive index and thickness; the dotted
  line is the nominal disc (n = 1.525, protective layer 1.225 mm) for which
  the player's objective is designed.
- §5.3: reflectivity ≥ 70 % (double pass, unmodulated area).
- §12.1 (RMI, RRI, Figures 15 and 16) and §12.3 (HFMI, Figure 18): the
  measured signals that a finished disc must give.
- BBC RD 1986/01 §2.4: master electroplated, metal master separated and used
  to press copies. §3.7: packing density is limited by the reading optics,
  "not by the mastering or pressing process".
- Philips Technical Review 33 (1973) pp. 178–179: moulds made "by an
  electroplating process"; pressing surface roughness ≤ 0.01 µm; pits 0.8 µm
  wide and 0.16 µm deep in the VLP prototype
  ([secondary sources](secondary-sources.md)).
- Isailović 1985 ([Isailović 1985](secondary-sources.md#isailović-videodisc-and-optical-memory-systems-1985)): §2.5, "ideally, each replication step
  will be an exact reproduction" of the master; §2.3.1.3, optimum pit depth
  `λ/(4n)`; §6.2, departures (edge blur by metallization, bump shape) and
  dropout statistics.
- Legierse & Pasman (1989) ([secondary sources](secondary-sources.md#legierse-and-pasman-materials-for-mastering-and-replication-processes-1989)):
  master pit depth "some 0.12 µm, as determined by the resist layer
  thickness" (p. 161); LaserVision discs injection-moulded in PMMA or made
  by 2p on PMMA, with an Al reflector (p. 156); an SEM of a LaserVision
  replica (Fig. 3), from which an apparent top width of 0.53 ± 0.05 µm was
  measured.

## Model and equations

At the ideal setting the pressed disc is an **exact copy** of the cut pit
map: every edge in D5 appears unchanged in D6.

The justification is BBC §3.7: the measured resolution of real pressed discs
was limited by the readout optics, not by mastering or pressing. That is
evidence that replication error is small against the readout loss modelled
in S11, though not a bound on it.

Pit depth, width and wall slope are not represented at the ideal setting.
In S11's linear model, the whole effect of the pits is then their modulation
contrast, which the HFMI sets (S11).

### Pit geometry (`disc_replicator.pit_width_um` set)

Plan Task 8.3. The pressed pit has a cross-section that S11 reads. The
pressed disc is still an exact copy of the cut map along the track: the
edges in D6 are those of D5. The geometry is a property of the disc as a
whole, the same for every pit.

**Cross-section.**

- `w`, the width at half depth. Required, because the sources give 0.4,
  0.6 and 0.8 µm (open items). The decision to require it was confirmed
  with the user.
- `d = d_master·t`, the pressed depth. The master depth `d_master` defaults
  to the readout optimum `λ/(4n)` = 103.74 nm, and the depth transfer `t`
  defaults to 1.
- `α`, the wall angle from the disc normal, giving each wall a horizontal
  run of `s = d·tan α`. Philips's design is 45–50°, acceptable 30–65°
  (US 4,230,915). The default is 0°, vertical walls.

The floor is `w − s` wide and each wall `s` wide, centred on the half-depth
width.

**Contrast of a depth.** Light reflected from the pit floor has the round
trip phase `φ = 4π·n·d/λ` against the land (the reading beam passes the
substrate, index n). With reflectance `1 + (e^{iφ} − 1)·p(x, y)`, the
detected intensity has a term linear in the pit pattern, with coefficient
`−2(1 − cos φ)`, and a bilinear term with coefficient `2(1 − cos φ)`. The
linear model keeps the linear term. Normalising it to m = 1 at the
optimum φ = π, which is the ideal baseline's m, gives

```
m(φ) = (1 − cos φ)/2
```

It is 1 at λ/(4n), falls with the square of the depth error near it (PTR 33
p. 189: "residual intensity rises with the square of the depth error"), and
is 0.905 for 80 % depth transfer.

**Cross-track profile.** Across a wall the depth falls linearly from `d`
to 0, so the contrast there is the fraction

```
q(f) = (1 − cos φf)/(1 − cos φ)     (f = local depth / d)
```

The pit's profile across the track is `q(y)`: 1 on the floor, `q` on the
walls and 0 outside. Its spectrum is

```
Q(ν_y) = ∫ q(y)·cos(2πν_y y) dy
```

At φ = π the walls average ½, so `Q(0) = w`, the half-depth width.

**Along the track.** Each pit end has the same wall. The contrast rises
across a start as `r(u) = q(u/s + ½)` and falls across an end as `r(−u)`.
Both are taken with the symmetric part of their kernel, which has the
transfer

```
S(ν) = ∫ r′(u)·cos(2πνu) du
```

The odd part, neglected (declared), is a shift of each edge by the
centroid `c` of `r′`, which would shorten every pit by `2c`. `c` is 0 at
φ = π. At 45° it is 4.1 nm for 90 % depth and 6.4 nm for 80 %; at 65° and
72 % depth it reaches 15.6 nm. These are well below the S8 bias scale
(±0.13 µm).

**What S11 reads.** In the linear model, with H₂ the readout's
two-dimensional transfer function (S11 note), the along-track transfer of
the pressed pits is

```
H_eff(ν) = S(ν) · ∫ H₂(ν, ν_y)·Q(ν_y) dν_y
```

with pit contrast `m(φ)`. For `w → ∞` and vertical walls this is the stripe
model's `H(ν)`. `H_eff(0)` is the fraction of the spot's light that falls on
a long pit: 0.72 at 0.8 µm, as the S11 note's finite-width estimate gives.
The mean photocurrent becomes `1 − m·H_eff(0)/2`. The phase-pit model
reads the same geometry with the walls' complex contrast
`(e^{iφf} − 1)/(e^{iφ} − 1)`, whose real part at the optimum depth is q
above (S11 note, "Phase-pit readout").

**Predicted HFMI** (IEC §11 reference optics, nominal focus, vertical walls,
optimum depth, 802 pits/mm). With the linear model,

```
HFMI = m · (4/π) · |H_eff(802 pits/mm)|
```

With the phase-pit model, the default with pit geometry (S11 note,
"Phase-pit readout"), it is the peak-to-peak of the 802 pits/mm train's
photocurrent:

| Width (µm) | 0.4 | 0.5 | 0.6 | 0.7 | 0.8 | 1.0 | 1.2 | stripes |
|------------|-----|-----|-----|-----|-----|-----|-----|---------|
| Linear | 0.105 | 0.129 | 0.151 | 0.171 | 0.190 | 0.221 | 0.244 | 0.271 |
| Phase-pit | 0.271 | 0.292 | 0.299 | — | 0.281 | — | — | — |

Figure 18 at 1.6667 µm pitch is 0.169–0.409. In the linear model, pits
narrower than about 0.69 µm predict an HFMI below the band. That includes
the production widths of 0.4 and 0.6 µm. A real disc with such pits meets
Figure 18, because it is specified to, so this is a limitation of the
linear model, not of the discs. The linear model keeps only the term
linear in the pit pattern, normalised to m = 1 at the optimum depth (a
declared choice), which makes a pit's signal proportional to the part of
the spot it covers. A phase pit's signal is the interference of pit and
land light, and the term linear in the pattern is in fact four times
larger, balanced by the bilinear term the linear model drops. The
phase-pit model keeps both, and puts every production width near the
band's midpoint (0.27–0.30; 45° walls lower it by about 0.005). With
`optical_readout.model: linear`, widths below about 0.69 µm are run with
`allow_out_of_tolerance: [disc_replicator.pit_width_um]`.

### Surface noise (`disc_replicator.noise_cnr_db` set)

Plan Task 9.1. The pressed disc's surfaces are not perfectly smooth: the
substrate and its reflective layer carry a fine random roughness (PTR 33
pp. 178–179: pressing surface roughness ≤ 0.01 µm). The reflected light
picks up a small random phase from it, so the photocurrent carries noise
wherever the spot is, on pits and on land alike.

Sources:

- Isailović 1985 §6.2.1, §6.3 and §6.5: disc noise dominates a player's
  noise; it is approximately Gaussian and white before the readout MTF, and
  surface roughness is a signal-independent phase noise. Photodiode noise is
  10–20 dB below it, and He-Ne laser noise is white within 10 dB from dc to
  20 MHz ([secondary sources](secondary-sources.md)).
- BBC RD 1986/01 Fig. 9(f): the replayed spectrum of a flat silvered disc
  with no pits falls from about 5 MHz at about 2 dB/MHz towards the readout
  cut-off: noise filtered by the spot's MTF.
- Badger & Allen (Pioneer), AES preprint 1935 (1982): "typical discs have
  peak to unweighted peak video carrier to noise ratios (VCNR) between 58 and
  63 db, producing a video signal to noise ratio between 38 and 43 db".
  They state no bandwidth; IEC 60857 Amendment 2 Figure 25 gives RF spectra
  in "RBW 30 kHz", and 60 dB in 30 kHz is about 35 dB in 10 MHz, which is
  Isailović §6.5.1's figure, so 30 kHz is taken as their bandwidth
  ([secondary sources](secondary-sources.md), inferred).

**Model.** In the linear readout (S11), a small change in the disc's
reflectance is read exactly like a pit: through the spot's two-dimensional
transfer function H₂. The roughness is taken as two-dimensional white noise,
the same in every direction, with a correlation length far below the spot
(register `S9.noise_model`, declared). Read along the track, its spectrum in
the photocurrent is then

```
P(ν) = ρ·R(ν),   R(ν) = ∫ |H₂(ν, ν_y)|² dν_y
```

with ν the spatial frequency along the track and ρ a constant of the disc.
R falls with ν to zero at the optical cut-off, as BBC Fig. 9(f) shows. The
noise is fixed to the disc: reading the same place twice gives the same
noise, and the seed (`disc_replicator.seed`) chooses which disc. S11 renders
it (S11 note, "Disc noise").

Read at track speed v, the one-sided density in time is

```
S(f) = 2ρ·R(f/v) / v
```

so the noise density falls as 1/v. At a given spatial frequency the carrier
is unchanged, so there the carrier-to-noise ratio rises with the track speed,
by 4.2 dB from 55 to 145 mm in CAV. At the blanking carrier, whose spatial
frequency falls with radius, a key of 60 dB gives 60.1 dB at 55 mm and
63.9 dB at 145 mm.

**The key.** `noise_cnr_db` is the carrier-to-noise ratio in 30 kHz of the
**ideal disc's** carrier (pit contrast 1, pits as stripes, the IEC §11
reference optics) at the HFMI reference frequency, 802 pits/mm, read at
10.1 m/s: the blanking carrier of the slowest CLV disc, 8.1 MHz (register
`S9.noise_reference`). The reference carrier's amplitude is
`A = (2/π)·H(802 pits/mm)` = 0.13571, so

```
ρ = (A²/2)·v_ref / (2·R_ref(802 pits/mm)·B·10^(CNR/10)),   B = 30 kHz
```

with R_ref from the reference optics. ρ then describes the disc, whatever
the run's radius, speed, pits or optics. A disc whose own carrier is
weaker, for example with narrow pits, has a lower CNR at the same key,
because the noise does not depend on the pits. The ideal disc has no noise;
Badger & Allen's 58–63 dB is the range of typical discs.

### Video signal-to-noise ratio

IEC 60857 §12.2.2 requires an unweighted video signal-to-noise ratio of at
least 30 dB at blanking. With noise far below the carrier, the noise's
quadrature part phase-modulates the carrier, and the demodulated frequency
noise has the density `f²·[S(f_c + f) + S(f_c − f)]/A_c²` at video frequency
f. De-emphasised and integrated over the video band:

```
σ_f² = ∫₀^B f²·|D(f)|²·[S(f_c + f) + S(f_c − f)] / A_c² df
SNR = 20·log10(Δ₁₀₀ / σ_f)
```

with f_c the blanking carrier (S5), A_c its amplitude through the run's
pits and optics in focus (`m·(2/π)·|H_eff(f_c/v)|` in the linear model; with
the phase-pit model the fundamental of the 50 % train at f_c/v), D the
de-emphasis `(1 + jωt₂)/(1 + jωt₁)` of the S4 time constants, Δ₁₀₀ = 100/140
of the S5 deviation (100 IRE), and B = 4.2 MHz (register
`S9.video_snr_band`: NTSC luminance, SMPTE 170M; unweighted, declared). The
receiver is flat: a decoder that compensates the readout MTF reweights the
two sidebands' noise, so its SNR differs. For white noise and no
de-emphasis this is the textbook `σ_f² = 2N₀B³/(3A²)`.

Predicted on the ideal disc at `noise_cnr_db` = 60:

| Disc | v (m/s) | Video SNR | White noise at the carrier's density | Key for 30 dB |
|------|---------|-----------|--------------------------------------|---------------|
| CAV 55 mm | 10.36 | 35.2 dB | 40.3 dB | 54.8 dB |
| CAV 145 mm | 27.30 | 44.1 dB | 44.1 dB | 45.9 dB |
| CLV 10.1 m/s | 10.10 | 34.7 dB | 40.2 dB | 55.3 dB |
| CLV 11.4 m/s | 11.40 | 37.1 dB | 40.6 dB | 52.9 dB |

Badger & Allen's 38–43 dB for 58–63 dB lies within this spread, as their
"VCNR vary slightly depending on disc format and the track radius" allows.
At the inner radii the lower sideband's noise, where R is larger, dominates
the f²-weighted sum, so the SNR there is about 5 dB below what white noise
at the carrier's density would give; at 145 mm R is nearly flat across the
sidebands. The validator predicts the SNR at the run's slower end and
reports `noise_cnr_db` out of tolerance below 30 dB (the last column).
`rf_analysis.predicted_video_snr_db`, written separately, gives the same
values.

### Disc defects (`disc_replicator.defects`)

Physical dropouts (inclusions, pin-holes in the reflective layer, missing
pits, scratches) are disc defects. They belong to this stage and S11 as an
RF-domain impairment, so that a decoder's RF dropout detection can be
measured (HLD §1.1). The block is absent by default, and then the RF, taps
and resolved project are unchanged.

**What the captures show** (HLD open-points plan Task 1.1;
[NTSC metrics](../ntsc-round-trip-metrics.md#dropouts-on-real-discs-hld-open-points-plan-task-11),
[PAL metrics](../pal-round-trip-metrics.md#dropouts-on-ggv1011-hld-open-points-plan-task-11)):

- *Spots*, in focus at the information layer: edges at the survey's
  0.16 µs floor; 3.9 µm long along the track (median; 2.2–7.5 µm from the
  10th to the 90th percentile), and 70 % of them on one track only. A
  median disc has 10 per cm² (quartiles 2 and 28); damaged discs 15–160,
  rotted ones up to 3 800. The exponential law fits a single disc best
  more often than `a·e^(−b√x)`, with b about 0.25 per µm. `a/x²` never
  fits best.
- *Defocused defects*: edges over 1 µs, 130–680 µm along the track,
  0.2–1.2 mm from the layer by their edges (inside the substrate). Most
  discs have none; damaged ones up to 1 200 per cm². They are the only
  dropouts longer than §12.2.1's 100 µs (107–186 µs, on five damaged
  discs).
- *Scratches* long enough to cross many tracks: none in the captures.
- *Depth*: 0.73–1.0, censored below about 0.75 by the detection.
- *The split* between modulation and reflectivity loss (D2) is not
  measurable: the player's RF polarity and its gain below the carrier band
  are unknown. The default is a reflectivity loss, which is how §12.2.1
  defines a dropout (the signal level falls), and the sign most captures
  show if their RF is not inverted (decided with the user).
- GGV1011 (PAL) shows no dropout in 186 revolutions. Defects are
  physical, in µm and per cm², so the same keys and defaults serve PAL.

**The map** (Task 2.1). The recorded area is divided into fixed polar
cells. Each cell's defects are drawn by a counter-based generator
addressed by `seed` and the cell index, so the map depends neither on the
run's frames nor on block size or threads. Only the cells the run's radii
reach are drawn. A spot has:

- a centre uniform in its cell;
- a length along the track from the size law, between `size_min_um` and
  `size_max_um`;
- a width across the track of length × an aspect ratio drawn from
  `aspect_ratio`;
- a depth δ drawn uniformly from `depth`.

The number of spots in a cell is Poisson, with mean density × the cell's
area. A scratch is a strip of a given length, width and angle to the track,
held by the cell of its centre and found from every cell it crosses. A
defocused defect is a disc of a given diameter at a distance z from the
layer.

**Crossings.** Within one defect the track is a straight line at the
track's radius, so a track crosses an ellipse or a strip along a chord in
closed form. Neighbour tracks query the same map at their own radius, so
recurrence on consecutive revolutions and the defect in the neighbours'
crosstalk follow from the geometry (D3).

**Rendering** (Task 2.3, D2). A share `modulation_share` (0 by default)
of each spot's or scratch's loss is a *modulation loss*: S9 removes the edges in the defect,
leaving land. The rest is a *reflectivity loss*: S11 scales each track's
contribution by 1 − δ·(m ⊛ h), with m the defect's indicator along that
track and h the spot's line-spread. A defocused defect is a reflectivity
loss only. Its indicator is convolved with the beam's footprint at z, a
disc of radius z·tan(asin(NA/n)) (0.27·z with the §11 optics). Its edge
is then 1.37 footprint radii from 10 % to 90 %, as the survey measured.

**The bound** (D4). The validator takes the largest defect's longest chord
along the track, over the slowest track speed in the run. More than
100 µs is an error unless the key is in `allow_out_of_tolerance`. A
defocused defect's chord includes its footprint.

**The truth** (Task 2.4): `<name>.dropouts.meta`, as the HLD open-points
plan describes.

**Keys** (decided with the user, HLD open-points plan Task 1.2; implemented in Task 2.1):

| Key | Default when the block is present | Range | From |
|-----|-----------------------------------|-------|------|
| `defects.seed` | 0 | 0 or more | — |
| `defects.spots.density_per_cm2` | 10 | 0–10 000 | median capture |
| `defects.spots.size_law` | `exponential` | `exponential`, `inverse_square`, `exp_sqrt` | per-disc fits |
| `defects.spots.size_b_per_um` | 0.25 | > 0 | Dragon's Lair and Thayer's Quest copies |
| `defects.spots.size_min_um`, `size_max_um` | 1.0, 50 | 0.5–1 000 | one pit length; 99th percentile 26 µm |
| `defects.spots.aspect_ratio` | [0.3, 1.0] | 0.05–1 | 70 % on one track |
| `defects.spots.depth` | [0.75, 1.0] | 0–1 | censored measurement |
| `defects.spots.modulation_share` | 0 (a reflectivity loss) | 0–1 | decided with the user: not measurable on captures |
| `defects.scratches.count_per_side` | 0 | 0 or more | none seen |
| `defects.scratches.length_mm`, `width_um`, `angle_deg`, `depth` | ranges | — | — |
| `defects.defocused.density_per_cm2` | 0 | 0–10 000 | most discs have none |
| `defects.defocused.diameter_um` | [130, 680] | 10–5 000 | 10th–90th percentile |
| `defects.defocused.distance_mm` | [0.2, 1.2] | 0–1.225 | edges |
| `defects.defocused.depth` | [0.75, 1.0] | 0–1 | censored measurement |

## Parameters

| Register row | Value |
|--------------|-------|
| `S9.substrate_index` | 1.525 (Figure 1a nominal) |
| `S9.substrate_thickness` | 1.225 mm (Figure 1a nominal) |
| `S9.reflectivity` | ≥ 70 % (§5.3) |
| `S9.pit_width` | required with geometry; none at the ideal setting |
| `S9.pit_depth` | λ/(4n) = 103.74 nm (`S9.pit_depth_optimum`) |
| `S9.depth_transfer` | 1 |
| `S9.wall_angle` | 0° |
| `S9.depth_contrast` | m = (1 − cos φ)/2, φ = 4πnd/λ (derived) |
| `S9.noise_cnr` | none (noiseless, the ideal); typical discs 58–63 dB (Badger & Allen) |
| `S9.noise_reference` | ideal disc's carrier at 802 pits/mm and 10.1 m/s, noise in 30 kHz (§12.3.1, §4.7.2, Amendment 2 Figure 25) |
| `S9.noise_model` | isotropic two-dimensional white roughness, fixed to the disc, Gaussian (declared) |
| `S9.seed` | 0 |
| `S9.video_snr_band` | 0–4.2 MHz, unweighted, de-emphasised, flat receiver (declared) |

The substrate values are the design point of the IEC §11 reference
objective. Focus and tilt (plan Task 8.4) are referred to that design point,
so the substrate itself stays fixed (S11 note, "Aberrations").

## Assumptions and approximations

- Exact copy along the track: no change to the edges, and no defects. Error
  bound: none available from a source; recorded as unsourced, ideal.
- Pit geometry, when set, is the same for every pit. The cut's width
  varies with pit length and the recorder's power, and US 4,230,915 makes
  it vary with radius; neither is modelled.
- Linear contrast across the walls, q = (1 − cos φf)/(1 − cos φ), and the
  symmetrised wall kernel along the track. Error: an edge shift of at most
  16 nm at 65° and 72 % depth, 0 at the optimum depth.
- Surface noise, when set, is white, isotropic and Gaussian, the same over
  the whole disc, and read linearly, like the pits. Its density against
  frequency and radius has not been measured on a LaserVision disc (open
  items); the shape follows from the readout model and BBC Fig. 9(f)'s
  trend, and the level from Badger & Allen's range.

## Input/output contract

- **In:** D5. **Out:** D6, equal to D5 at the ideal setting.

## Project YAML block

`disc_replicator` (optional; empty or absent is the ideal setting):

| Key | Type | Default | Range | IEC tolerance |
|-----|------|---------|-------|---------------|
| `pit_width_um` | float | required to set any geometry | 0.2–1.5 | predicted HFMI inside Figure 18 at the configured pitch |
| `pit_depth_nm` | float | 103.74 (λ/(4n)) | 20–300 | — |
| `depth_transfer` | float | 1.0 | 0.5–1.0 | — |
| `wall_angle_deg` | float | 0 | 0–70, with `s` below the width | — |
| `noise_cnr_db` | float | unset: no surface noise | 20–100 | predicted video SNR ≥ 30 dB at the run's slower end (§12.2.2) |
| `seed` | integer | 0 | 0 or more | — |

`noise_cnr_db` and `seed` do not need the pit geometry. With geometry,
`optical_readout.hfmi` must be unset. The predicted HFMI
replaces it, and the resolved project records it as a comment. The
geometry and the surface noise cannot be combined with the S12 diagnostic
inverse equaliser, which inverts the noiseless stripe readout only.

## Ideal setting

Exact copy, pits read as stripes.

## Verification

Identity unit test (`tests/unit/test_disc_replicator.cpp`): edges and
watermark pass unchanged. Implemented as `ExactCopyReplicator`
(`src/disc_replicator/`). The geometry is applied in S11, through
`PitCrossSection` and `ReadoutTransferModel`
(`src/optical_readout/readout_optics.cpp`).

Geometry unit tests (`tests/unit/test_readout_optics.cpp`):

- With vertical walls at the optimum depth, `H_eff` equals the S11 note's
  independent finite-width integral within 2·10⁻⁶, and `H_eff(0)` = 0.72 at
  0.8 µm.
- `Q` equals `w·sinc` for vertical walls and `Q(0) = w` with walls at the
  optimum depth.
- `S` equals the closed form of the half-cosine rise,
  `(π/2s)·[sin((a − b)s/2)/(a − b) + sin((a + b)s/2)/(a + b)]` with
  `a = π/s` and `b = 2πν`, within 10⁻¹².
- `m(φ)` is 1 at λ/(4n) and `1 − δ²/4` near it.
- The predicted HFMI rises with width and matches the table above.
- Plan Task 8.3 acceptance: a pit train read with this geometry gives the
  fundamental `(2/π)·m·|H_eff|` within 1.1·10⁻⁴ and the mean
  `1 − m·H_eff(0)/2`.
- The validator checks the predicted HFMI against Figure 18
  (`tests/unit/test_project_validator.cpp`).

**Independent check.** `scripts/verify_stages.py` reads one frame at CAV 55 mm
with 0.8 µm, 45° pits and compares the photocurrent's fundamental and 3rd
harmonic at sync tip, blanking and white with
`rf_analysis.readout_transfer_pit`. That function integrates the
cross-section above independently, with SciPy quadrature across the track.
The worst difference is 2·10⁻⁸, and the mean is `1 − m·G₀/2`.

Surface-noise unit tests (`tests/unit/test_readout_noise.cpp`,
`tests/unit/test_project_validator.cpp`):

- R equals an independent Simpson integration of H² across the track
  within 10⁻⁶, and falls to zero at the cut-off.
- ρ gives the configured CNR at the reference, exactly.
- Rendered noise has the density `2ρ·R(f/v)/v` within ±0.4 dB in 1 MHz
  bands to 12 MHz (64 averaged periodograms), and depends only on the seed
  and the position.
- The predicted video SNR moves 1 dB per dB of the key and is better at the
  outer radius; the validator applies §12.2.2 at the run's slower end.

**Independent check** (plan Task 9.1 acceptance; `scripts/verify_stages.py`).
One frame at CAV 55 and 145 mm is read with and without `noise_cnr_db` =
55, and the difference of the photocurrents is the noise. Its density in
1 MHz bands, and the video SNR demodulated from it on the blank VBI lines at
blanking, are compared with `rf_analysis`'s independent R (SciPy quadrature
of H²), density and SNR formula. The density agrees within 0.05 dB in
every band from 1 to 13 MHz at both radii, and the video SNR at 55 mm is
30.24 dB measured against 30.23 dB predicted, at the §12.2.2 limit. The
round trips through ld-decode are in the
[metrics document](../ntsc-round-trip-metrics.md), "Noise, crosstalk and the
player".

## Diagnostic tap

None: D6 equals D5. The geometry's and the noise's effects are in the
`optical_readout` tap.

## Open items

- How faithfully replication copies pit geometry. The mechanisms are now
  sourced (Isailović §6.2.5): the reflective layer blurs pit edges like a
  low-pass filter, unequal blurring of the two edges gives jitter, and the
  moulded bump varies "from almost Gaussian to T shapes". No magnitudes are
  given. Approximate values ([approximate figures](secondary-sources.md#approximate-figures-from-the-final-search)): moulding
  transfers 72–96 % of stamper depth (CD, Hougum 1996), poorer at the outer
  radius; 2p lacquer shrinks at most about 15 % by volume (PTR 40, 1982), so
  at most about 6–18 nm of a 0.12 µm pit. Electroforming: no figure.
- Pit width and wall slope for the pressed LaserVision disc (now keys; the
  values remain unsourced as a single figure). Depth: the
  readout optimum is `λ/(4n)` = 103.7 nm at the Figure 1a design point
  (Isailović §2.3.1.3; register row `S9.pit_depth_optimum`), and the master
  resist is 1100–1500 Å thick. Production figures
  ([secondary sources](secondary-sources.md#open-access-sources-from-the-wider-search)):
  0.12 µm deep in PTR 39 (1980) and PTR 40 (1982); widths 0.6 µm (PTR 39;
  DiscoVision stamper bumps, US 4,500,392) and 0.4 µm (PTR 40 and 42, with
  an SEM of a production disc). The VLP prototype was 0.8 µm wide (PTR 33).
  The widths still conflict, so no width is adopted. Philips's design
  values (US 4,230,915): wall angle 45–50° from the normal (acceptable
  30–65°), and width decreasing with radius (example 800 nm inner, 500 nm
  outer). With 45° walls the land-plane and half-depth widths differ by
  0.12 µm, which may explain the conflict ([approximate figures](secondary-sources.md#approximate-figures-from-the-final-search)).
  Legierse & Pasman's SEM of a LaserVision replica (Fig. 3) gives an
  apparent top width of 0.53 ± 0.05 µm, measured from edge contrast in a
  tilted view, so an opening width at the land. With 45° walls and
  0.12 µm depth that is 0.41 µm at half depth, close to PTR 40's 0.4 µm;
  with vertical walls it stays 0.53 µm. The disc's radius and moulding
  method are not stated and the wall angle is unknown, so it is not
  adopted as a default either. Their account of development (S8) implies
  steep walls for pits developed to the glass, as LaserVision pits are,
  without giving an angle. No measurement of a LaserVision pit wall has
  been found.
  How much these unknowns matter (`scripts/pit_sensitivity.py`; phase-pit
  readout, §11 reference optics, one track; nominal 0.53 µm top width,
  45° walls, 120 nm deep):
  - Wall angle matters most. From vertical to 65° it moves the carrier by
    +0.2 to −2.0 dB at 55 mm (−1.6 dB at 145 mm) and the HFMI from 0.278 to
    0.215. Within Philips's 45–50° design range the change is under 0.2 dB.
  - Top width over 0.48–0.58 µm moves the carrier by −0.5 to +0.3 dB at
    55 mm and the HFMI over 0.257–0.282.
  - Depth from λ/(4n) to 0.12 µm moves the carrier by under 0.1 dB.
  - Every combination keeps the HFMI (0.187–0.298) inside Figure 18, so
    the HFMI cannot narrow the geometry. The nominal pit gives 0.271,
    beside the ideal disc's 0.27142.
  - The phase-pit readout puts a second harmonic of −14 to −22 dB on a
    50 %-duty carrier at 145 mm, and less at 45 % duty: the pit is read
    asymmetrically, so the duty cycle that cancels the second harmonic is
    below 50 % (Bouwhuis et al. pp. 55–58 relate asymmetry to the recording
    level). At 55 mm twice the carrier is above the cut-off `2NA/λ` and is
    not read. A capture's 16.2 MHz line at the outer radius would test this
    ([validation plan](../real-disc-validation-plan.md) Task 3.5).
- Replication process. Philips's European discs were made by the 2p
  photopolymerisation process (PTR 40, 1982); DiscoVision's by moulding
  from nickel stampers (US 4,500,392). The model does not yet distinguish
  them.
- The surface noise's measured density against frequency (Heemskerk,
  *Appl. Opt.* 17(13) 2007 (1978), paywalled), and whether it is
  isotropic. Badger & Allen's bandwidth is inferred. Captures give the
  level ([metrics](../ntsc-round-trip-metrics.md#readout-outliers-on-real-discs-outliers-plan-phase-4)): the additive part is 60.9–69.2 dB CNR in
  30 kHz, at or above `S9.noise_cnr`'s 58–63 dB, rising 6.5 dB from 55.5 to
  96.2 mm on GGV1069. GGV1069 also carries a phase-only noise of 0.3–0.9
  times the additive density, which the additive model lacks; Bambi does not.
  The user accepted it as a deviation after Phase 4 (outliers plan,
  accepted deviations).
- Pit width against radius (US 4,230,915: 0.8 µm inner to 0.5 µm outer)
  fits GGV1069's readout within 0.01 dB of a constant width, so the
  captures do not resolve it.
- Dropout statistics. Isailović §6.2.2, §6.5.2 and §6.6 give their shape:
  lengths of one to two pits from mastering and up to about six from plastic
  inclusions; count against duration fitted by `a·e^(−bx)`, `a/x²` or
  `a·e^(−b√x)`; rate ∝ radius in CAV for a uniform defect density. They give
  no rate that applies to a typical disc ("several orders" of variation), so
  the rate is a project choice when dropouts are added. §12.2.1 bounds the
  length at 100 µs. A reference point for that choice: about 15 dropouts per
  frame as a background rate and about 50 per frame as "borderline" for a
  repaired poor stamper (US 4,500,392). The captures (Disc defects, above)
  read 0–3 events per frame on most discs and up to 41 on a rotted one.
  The split between modulation and reflectivity loss, and depths below
  about 0.75, are not measurable on them.

## PAL (IEC 60856)

Implemented ([PAL plan](../pal-parity-plan.md) Task 3.4). Replication,
the pit geometry and the surface noise are properties of the disc in
space, so they are the same on both standards. The noise key keeps its
NTSC reference. The video SNR prediction changes: its carrier, deviation,
de-emphasis, band and speeds are PAL's. Unit tests: a key renders the same
noise, sample for sample, on both standards at the same speed, and the
predicted spectrum at PAL's 8.6394 m/s; the predicted PAL SNR matches the
table below within 0.05 dB, 7.8 dB below NTSC's at the same key.

### Physical process

As NTSC.

### Sources

IEC 60856 against IEC 60857, value by value:

| Item | IEC 60857 (NTSC) | IEC 60856 (PAL) |
|------|------------------|-----------------|
| Introduction: substrate, reflective coating, two substrates bonded, read through the substrate | as listed above | same |
| Material build-up | Amendment 1 Figure 21 | Amendment 1 Figure 22 (same drawing, IEC 554/91) |
| §5.1, Figure 1a: design point n = 1.525, 1.225 mm | same | same |
| §5.3 reflectivity | ≥ 70 % | same |
| §5.2 birefringence (double pass) | 20°; Amendment 2: 40° | same |
| §12.1 RMI, RRI | Figures 14 (set-up), 15, 16 | Figures 15, 16, 17 (not in the transcription; open items) |
| §12.2.1 dropouts | ≤ 100 µs; V₃/V₁ ≤ 0.1, Figure 17 | same values, Figure 18 |
| §12.2.2 video SNR | ≥ 30 dB unweighted at blanking ("should be") | same |
| §12.3.1 HFMI | Figure 18 (Amendment 2 replaces it), 802 ± 26 pits/mm | Figure 19 (Amendment 2 replaces it), 802 ± 26 pits/mm; same limits, same drawing (IEC 432/97) |

- IEC 60856 §9.2.2–§9.2.4: 7.1 MHz at blanking, 800 kHz from blanking to
  white (700 mV), Figure 12 pre-emphasis t₁ = 400 ns, t₂ = 100 ns
  ([S4](s04-video-pre-emphasis.md#pal-iec-60856),
  [S5](s05-fm-phase-modulator.md#pal-iec-60856)).
- PAL video band 5.5 MHz (System I; plan Task 1.5, decision 3).
- Badger & Allen's 58–63 dB are for "typical discs", with no standard
  stated; the captures' 60.9–69.2 dB are NTSC discs. No PAL disc's noise
  level is sourced.

### Model and equations

**Exact copy and pit geometry.** Unchanged. The cross-section, the depth
contrast `m(φ)`, `Q`, `S` and `H_eff` depend only on the pit, the optics
(identical, S11) and the spatial frequency. The predicted HFMI table above
is at 802 pits/mm, the same reference on both standards (Figure 19), so it
holds for PAL unchanged.

**Surface noise.** The model `P(ν) = ρ·R(ν)` is spatial and unchanged.
Read at track speed v, `S(f) = 2ρ·R(f/v)/v`. From 55 to 145 mm in CAV the
noise density at a given spatial frequency falls by 10·log₁₀(145/55) =
4.2 dB, as on NTSC. At the 7.1 MHz blanking carrier a key of 60 dB gives
59.4 dB at 55 mm and 63.1 dB at 145 mm (NTSC 60.1 and 63.9 dB).

**The key's reference (decision: standard-neutral).** `noise_cnr_db`
keeps the NTSC reference: the ideal disc's carrier at 802 pits/mm, read at
10.1 m/s, noise in 30 kHz (register `S9.noise_reference`, unchanged).
Reasons:

1. **One key means one disc.** ρ is the roughness of the disc's surface.
   With one reference, the same key is the same surface on both standards,
   and a PAL run can be set from the NTSC captures' measured
   60.9–69.2 dB. A PAL reference would give the same key a different ρ:
   8.4 m/s would make it 10·log₁₀(10.1/8.4) = 0.80 dB rougher, 8.853 m/s
   (below) 0.57 dB.
2. **PAL has no reference of the same kind.** NTSC's reference is two
   things at once: the HFMI frequency and the slowest CLV disc's blanking
   carrier (8.1 MHz/10.1 m/s = 801.98 pits/mm). On PAL these differ: the
   slowest CLV blanking carrier is 845.2 pits/mm, outside 802 ± 26, and
   802 pits/mm at 8.4 m/s is 6.737 MHz, below the sync tip. The nearest
   PAL analogue, the blanking carrier at 802 pits/mm (CAV 56.36 mm,
   v = 8.853 m/s), is a disc radius, not a speed the standard names.
3. **The reference is a unit, not an operating point.** At a fixed
   spatial frequency the CNR is proportional to v, so on a PAL disc the
   blanking carrier at 802 pits/mm (v = 8.853 m/s) reads the key
   − 0.57 dB, as the resolved project can state.

ρ, the reference amplitude A = 0.13571 and the S12 detector-noise
reference are therefore unchanged.

### Video signal-to-noise ratio

The NTSC formula holds with PAL values:

| Symbol | NTSC | PAL |
|--------|------|-----|
| f_c (blanking carrier) | 8.1 MHz | 7.1 MHz (§9.2.2) |
| D (de-emphasis) | t₁ = 320 ns, t₂ = 120 ns | t₁ = 400 ns, t₂ = 100 ns (Figure 12) |
| Δ₁₀₀ (signal) | 100/140 · 1.7 MHz = 1.214 MHz (100 IRE) | 800 kHz (blanking to white, 700 mV; §9.2.3) |
| B (band, register `S9.video_snr_band`) | 4.2 MHz (SMPTE 170M) | 5.5 MHz (System I; decision 3) |
| A_c | `(2/π)·H(f_c/v)` on the ideal disc | same |

Predicted on the ideal disc at `noise_cnr_db` = 60:

| Disc | v (m/s) | Blanking (pits/mm) | Video SNR | White noise at the carrier's density | Key for 30 dB |
|------|---------|--------------------|-----------|--------------------------------------|---------------|
| CAV 55 mm | 8.639 | 821.8 | 27.4 dB | 36.0 dB | 62.6 dB |
| CAV 145 mm | 22.777 | 311.7 | 39.7 dB | 39.7 dB | 50.3 dB |
| CLV 8.4 m/s | 8.400 | 845.2 | 26.5 dB | 35.9 dB | 63.5 dB |
| CLV 9.5 m/s | 9.500 | 747.4 | 30.0 dB | 36.2 dB | 60.0 dB |

(The same calculation reproduces the NTSC table to 0.01 dB.) The PAL
inner radius is 7.8 dB worse than NTSC's at the same key. Changing one
term at a time from NTSC CAV 55 mm (35.2 dB): the 800 kHz signal −3.6 dB;
the PAL de-emphasis +3.2 dB; the 5.5 MHz band −4.6 dB; the 7.1 MHz carrier
(lower spatial frequency, larger A_c) +1.7 dB; 25 rev/s (slower, more noise
per Hz) −4.5 dB. With the 5.0 MHz or 4.2 MHz band the CAV 55 mm figure
would be 29.1 or 32.2 dB. The validator applies §12.2.2 at the run's
slower end, as on NTSC, so a PAL inner-radius run needs a key of about
63 dB, the upper end of Badger & Allen's range (open items).

### Parameters

| Register row | NTSC | PAL |
|--------------|------|-----|
| `S9.noise_reference` | ideal disc's carrier at 802 pits/mm read at 10.1 m/s, 30 kHz, A = 0.13571 | same (standard-neutral, declared above) |
| `S9.video_snr_band` | 0–4.2 MHz, 100 IRE signal, S4 de-emphasis | 0–5.5 MHz, 700 mV (800 kHz) signal, Figure 12 de-emphasis |
| `S9.video_snr_limit` | ≥ 30 dB (§12.2.2) | ≥ 30 dB (IEC 60856 §12.2.2) |
| `S9.dropout_length_limit` | 100 µs (§12.2.1) | 100 µs (IEC 60856 §12.2.1) |

Every other row is the same on both standards.

### Assumptions and approximations

As NTSC. The noise model's level on PAL discs is unsourced (open items).

### Input/output contract

As NTSC.

### Project YAML block

As NTSC. `noise_cnr_db`'s IEC tolerance, predicted video SNR ≥ 30 dB at the
run's slower end, uses the PAL formula on a PAL run. `pit_width_um`'s
tolerance (predicted HFMI inside Figure 19 at the configured pitch) has the
same limits as NTSC's Figure 18.

### Ideal setting

As NTSC.

### Verification

As NTSC for the geometry and the noise calibration, which do not depend on
the standard. PAL cases (plan Task 3.4):

- ρ from a key is the same on both standards (the reference is shared).
- The predicted video SNR equals the table above within 0.05 dB at CAV
  55 and 145 mm and CLV 8.4 and 9.5 m/s, moves 1 dB per dB of the key, and
  the validator applies §12.2.2 at the run's slower end with the PAL
  formula.
- Independent check: one PAL frame at CAV 55 and 145 mm with and without
  `noise_cnr_db`; the noise density in 1 MHz bands and the video SNR
  demodulated on a blank line (IEC 60856 Amendment 2 §9.1.3: lines 22 and
  335 are blanked "to enable disk noise measurements") against
  `rf_analysis` with the PAL band and de-emphasis.
  Result (`verify_stages.py --standard pal`, 2026-12-05): at a key of 63 dB the noise density
  is within ±0.04 dB of the prediction in every 1 MHz band to the readout
  cut-off (1–11 MHz at 55 mm, 1–13 MHz at 145 mm). The video SNR measured
  at blanking at 55 mm is 30.31 dB, against 30.41 dB predicted. The
  measurement uses the blank lines 7–15 and 320–328 of the pinned
  videosynth's frame, which leaves lines 22 and 335 to its test signals.
  The pit geometry (0.8 µm, 45° walls) reads within 1.7 × 10⁻⁸ of
  `readout_transfer_pit`.

### Diagnostic tap

As NTSC.

### Open items

- The noise level of PAL discs. Badger & Allen and the NTSC captures give
  58–69 dB; at 60 dB the model predicts 27.4 dB video SNR at CAV 55 mm,
  below §12.2.2. GGV1011 (plan Phase 9) is not smoother: its additive CNR
  is about 60.5 dB at 55.5 mm in this key's terms, 63 dB at 94.2 mm, with
  a phase-only part 2–6 dB above it. Yet it reads 30.9 dB video SNR at
  55.5 mm in the IEC chain, 3–6 dB above this note's prediction at that
  key, while at 94.2 mm the prediction holds once the phase part is
  counted. So the prediction of video SNR at the slower speeds is in
  question, not the disc ([PAL metrics](../pal-round-trip-metrics.md#ggv1011-plan-task-93); outliers PAL-P4).
- IEC 60856 Figures 15–17 (RMI set-up and RMI and RRI limits) are not in
  the specification submodule's transcription or its images; that they
  equal IEC 60857 Figures 14–16 is assumed. The model does not use them.
