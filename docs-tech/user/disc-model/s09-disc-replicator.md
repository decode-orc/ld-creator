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
- Dil & Wesdorp (1979), Heemskerk (1978), Bögels (1976) and Bouwhuis &
  Braat (1978) ([secondary sources](secondary-sources.md#philips-papers-on-the-optical-video-disc-19741979)):
  the pit profile of masters, measured; disc noise, measured; and
  statements that pressing leaves the pits unchanged.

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
  ([secondary sources](secondary-sources.md), inferred). Heemskerk (1978)
  supports it: he measures over 30 kHz "as is customary", and finds about
  60 dB on a pressed disc.
- Heemskerk (1978): "in general no clear difference in disk noise is
  observed, whether or not information is present on the disk", so the
  noise does not depend on the pits.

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

**The map.** The recorded area is divided into fixed polar cells: rings
1 mm wide, each cut into ⌈2π·r_mid / 1 mm⌉ sectors (4 in ring 0, 349 at
55 mm). Every draw is addressed by `seed`, the class, the ring, the sector
and the draw's index, through SplitMix64. So the map depends neither on the
run's frames nor on block size or threads, and two runs that overlap share
their defects. Only the rings within reach of the run's radii are drawn,
including the neighbour tracks before and after the record. In each cell
the count of each class is Poisson: spots and defocused defects with mean
density × the cell's area; scratches with mean `count_per_side` × the
cell's area over that of the 55–145 mm programme area (§4.12 of both
standards). A spot has:

- a centre uniform in its cell;
- a length along the track from the size law, between `size_min_um` and
  `size_max_um` (inverted exactly for `exponential` and `inverse_square`,
  by bisection for `exp_sqrt`);
- a width across the track of length × an aspect ratio drawn from
  `aspect_ratio`;
- a depth δ drawn uniformly from `depth`.

A scratch is a strip with a length, width, angle to the track (either
sign) and depth, each uniform in its range, held by the cell of its centre
and found from every ring it reaches. A defocused defect is a disc with a
diameter, a distance z from the layer and a depth, each uniform in its
range. A spot or scratch is a modulation loss with probability
`modulation_share`, otherwise a reflectivity loss. Every transcendental
function is the portable one, so the map is the same on every host.

**Crossings.** The spiral advances one pitch p per turn, so its point at
radius r lies at disc angle frac(r/p) turns. The tracks that pass a defect
at angle a are those at r_k = p·(k + a), and each meets it at arc length
x_k, the cutting trajectory's arc length at turn (r_k − r₀)/p. Over one
defect the track is the circle of radius r_k: its radial drift across 5 mm
is under 0.03 µm. With v = r_k − r_c, the offset from the defect's centre:

- spot (ellipse, semi-axes A along and B across): the straight chord
  |s| ≤ A·√(1 − (v/B)²). The curvature error is A²/(2r), 6 nm at
  A = 25 µm and 55 mm;
- defocused defect (disc of radius R): exact on the circle,
  |s| ≤ r_k·2·asin(√((R² − v²)/(4·r_k·r_c)));
- scratch: the roots of the signed distance from the strip's centre line
  along the circle, bracketed on 64 intervals and bisected, each with the
  strip's straight chord through it, clipped at the strip's ends.

The crossing is [x_k + s_a, x_k + s_b]. Neighbour tracks query the same
map at their own arc length, so recurrence on consecutive revolutions and
the defect in the neighbours' crosstalk follow from the geometry (D3). A
crossing becomes a cutting-time interval through the trajectory's inverse.
S10 reads it at the playback time its trajectory gives, so eccentricity
and time-base error move the dropout as they move the pits.

**Rendering** (D2). A *modulation loss* removes the pits: S9
(`DefectReplicator`) drops every edge on the spiral inside the union of
the modulation crossings. A pit open at a crossing's start is closed there
and reopened at its end, so D6 is land over the crossing. Neighbours read
the same spiral, so every S11 model sees the loss on every track it
crosses. A *reflectivity loss* scales the readout in S11 by
g = Π(1 − δ·w) over the defects within reach (S11 note, "Disc defects").
For a spot or scratch, w is the crossing's indicator convolved with the
readout spot's line-spread. For a defocused defect it is convolved with
the beam's footprint at z, a disc of radius z·tan(asin(NA/n)) (0.2718·z
with the §11 optics), projected on the track. That projection's cumulative
profile, ½ + (ũ√(1 − ũ²) + asin ũ)/π, takes 1.374 footprint radii from
10 % to 90 %, as the survey measured. A defocused defect is a reflectivity
loss only.

The split is drawn per defect, since one defect is either a pit-free area
or an opaque one: `modulation_share` is the expected share of spots (or
scratches) that are modulation losses. A modulation loss removes the
carrier whatever δ, so the truth gives it a depth of 1.

**The bound** (D4). The validator takes the largest defect's longest chord
along the track, over the slowest track speed in the run. More than
100 µs is an error unless the key is in `allow_out_of_tolerance`. A
defocused defect's chord includes its footprint.

**The truth.** A run with defects writes `<name>.dropouts.meta` beside
the RF, in the CVBS dropout extension's schema (`dropout_run`,
user_version 5). Each row is a run of samples of the input CVBS:

- its frame and its 4fsc samples (NTSC origin 57/90, PAL ½), those whose
  time lies in the crossing's cutting-time interval, with no time-base
  error. A crossing shorter than a sample takes the nearest one;
- `severity` the depth in % (100 for a modulation loss);
- overlapping dropouts merged, keeping the larger severity; rows split at
  frame boundaries.

A crossing of a neighbour track only is not a row: the followed track
never meets it. The resolved project records the file's SHA-256
(`resolved.dropouts_sha256`). The run's log gives the defects met, the
dropouts, the longest and the share of the run in dropout.

**Keys** (decided with the user):

| Key | Default when the block is present | Range | From |
|-----|-----------------------------------|-------|------|
| `defects.seed` | 0 | 0 or more | — |
| `defects.spots.density_per_cm2` | 10 | 0–10 000 | median capture |
| `defects.spots.size_law` | `exponential` | `exponential`, `inverse_square`, `exp_sqrt` | per-disc fits |
| `defects.spots.size_b_per_um` | 0.25 | 0.001–100 | Dragon's Lair and Thayer's Quest copies |
| `defects.spots.size_min_um`, `size_max_um` | 1.0, 50 | 0.5–1 000 | one pit length; 99th percentile 26 µm |
| `defects.spots.aspect_ratio` | [0.3, 1.0] | 0.05–1 | 70 % on one track |
| `defects.spots.depth` | [0.75, 1.0] | 0–1 | censored measurement |
| `defects.spots.modulation_share` | 0 (a reflectivity loss) | 0–1 | decided with the user: not measurable on captures |
| `defects.scratches.count_per_side` | 0 (a mean over 55–145 mm) | 0–10 000 | none seen |
| `defects.scratches.length_mm` | [0.5, 5.0] | 0.01–20 | declared |
| `defects.scratches.width_um` | [2, 20] | 0.1–1 000 | declared |
| `defects.scratches.angle_deg` | [10, 60] | 5–90 | declared |
| `defects.scratches.depth` | [0.75, 1.0] | 0–1 | as spots |
| `defects.scratches.modulation_share` | 0 | 0–1 | as spots |
| `defects.defocused.density_per_cm2` | 0 | 0–10 000 | most discs have none |
| `defects.defocused.diameter_um` | [130, 680] | 10–5 000 | 10th–90th percentile |
| `defects.defocused.distance_mm` | [0.2, 1.2] | 0–1.225 | edges |
| `defects.defocused.depth` | [0.75, 1.0] | 0–1 | censored measurement |
| `defects.rot.coverage` | 1 (with `rot` set; absent: no rot) | 0–1 | Dragon's Lair 1983 disc B: rotted everywhere surveyed |
| `defects.rot.cnr_db` | 68.5 | 20–100, and the local key at 145 mm within it | calibrated (Laser rot) |
| `defects.rot.cnr_db_per_mm` | −0.204 | −2 to 2 | calibrated (Laser rot) |
| `defects.rot.loss_db` | 0 | 0–40, and the loss at 145 mm within it | declared (Laser rot) |
| `defects.rot.loss_db_per_mm` | 0.032 | −2 to 2 | calibrated (Laser rot) |

### Laser rot (`disc_replicator.defects.rot`)

[Signal-loss plan](../signal-loss-and-artefacts-plan.md) D7 and Task 2.4.
Laser rot is corrosion of the reflective layer, by oxidation through the
lacquer or a poor bond. It is told apart from a dropout by adding noise
rather than only taking signal away.

**Measured** (Task 2.1; findings,
["Capture artefacts"](../ld-decode-findings.md#capture-artefacts)). The
catalogue holds three copies of one title, Dragon's Lair 1983, discs A, B
and C, of which B shows rot; C agrees with A within 1 dB everywhere. Over
120 positions from the start to the end of each side (frames 168–40 258,
57–122 mm), the survey measured the carrier, the background between the
audio subcarriers (NTSC 2.45–2.66 MHz, where the disc carries no
programme), the share of the envelope below half its median, the
envelope's fluctuation, and the video SNR of the blank lines 11–15:

- B's background stays at −47 to −49 dB re carrier from the inner to the
  outer radius, where A's and C's fall from −48 to −57 dB: B carries extra
  noise, relatively stronger outward (B − A: +3.4 dB at 59 mm, +10.2 dB at
  118 mm).
- B's blank lines read 32–36 dB against A's 37–38 dB (2.8 dB lower at the
  start, 4.5 dB at the end).
- The envelope's low share and fluctuation are unchanged: the rot is spread
  evenly at the survey's resolution, not patchy.
- B's carrier falls against both sound copies, more so outward. Each
  capture's level is its own, so only the change along the radius is
  meaningful; C − A stays within 0.45–1.0 dB throughout, so the sound
  copies agree with each other:

  | Radius (mm) | 59 | 68 | 76 | 84 | 93 | 101 | 110 | 118 |
  |---|---|---|---|---|---|---|---|---|
  | B − A (dB) | −0.22 | −1.24 | −1.65 | −1.82 | −1.98 | −2.09 | −2.09 | −2.06 |
  | B − C (dB) | −1.23 | −1.76 | −2.14 | −2.42 | −2.55 | −2.62 | −2.54 | — |

  **The rot takes signal away**: the plan's D7 loss 1 − δ, about 2 dB
  more at the outer radius than at the inner.

MACH3 disc E (a 3M pressing with rot) reads 6 dB above disc C (Pioneer) at
its end, but the manufacturer differs and it has no measurable blank
lines, so it calibrates nothing.

**Model.** The defect map's 1 mm cells (`DefectSectorCount`) are each
rotted with probability `coverage`, drawn from the defects' seed and the
cell alone (`src/disc_replicator/rot_map.cpp`). A rotted cell adds surface
noise as the disc's own (Surface noise above), from an independent seeded
field, at the local key

```
k(r) = cnr_db + cnr_db_per_mm·(r − 55 mm)
```

so where the spot reads rot the photocurrent carries a second roughness
noise of density ρ(k(r))·R(ν), read through the same kernel
(`src/optical_readout/rot_noise.cpp`; S11 note, "Disc noise"). A rotted
cell also keeps 10^(−L(r)/20) of the reflectivity,

```
L(r) = max(0, loss_db + loss_db_per_mm·(r − 55 mm))
```

applied as one more factor of the defects' reflectivity, 1 − δ·w, with
δ = 1 − 10^(−L/20) and w the rot spans smoothed by the spot's line spread
(`src/optical_readout/defect_reflectivity.cpp`; S11 note, "Disc
defects"). The rot's
spans along the followed track go to the dropout truth in a table of their
own, `ld_creator_truth_span`, with class `rot` (RF output reference,
"Dropout truth"), so a decode can be judged on rot apart from the losses.

**Calibration** (register `S9.defect_rot`, `calibrated`). Model runs at
57, 100 and 140 mm with `noise_cnr_db` = 60 and without noise, measured by
the survey's own background measure, put the noise of key 60 at −41.3,
−50.4 and −53.2 dB re carrier in that band. B's excess over A, converted
position by position through those runs, is a key of 65.7 dB at 59 mm,
66.5 at 68, 65.5 at 76, 64.0 at 84, 61.4 at 93, 58.3 at 101, 56.6 at 110
and 55.6 at 118 mm. A line fitted over 57–122 mm gives
**68.5 dB at 55 mm and −0.204 dB per mm**; the points lie within 2.5 dB of
it, flat to 80 mm and steeper beyond. `coverage` is 1: every position of B
carries the excess.

The loss's growth is fitted on B − A and B − C, each taken relative to its
first bin: **0.032 dB per mm**, through zero at 55 mm, with residuals within
±0.7 dB. The level at 55 mm cannot be measured, as the captures' gains
differ, so `loss_db` is declared 0 there. The noise key above was
converted without the loss. Counting it, if A's background were all player
noise that the loss does not scale, would raise the key by at most 0.3 dB
at 118 mm, inside the fit's 2.5 dB scatter, so it is not applied. The
players of the three captures are not recorded, so a difference between
players cannot be ruled out; C − A's steadiness bounds it at about 0.5 dB.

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
| `S9.defect_rot` | absent (no rot); with `rot`: coverage 1, key 68.5 dB at 55 mm, −0.204 dB/mm; loss 0 dB at 55 mm, +0.032 dB/mm (calibrated on Dragon's Lair 1983 disc B) |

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
  the whole disc, and read linearly, like the pits. Bögels's measured
  density agrees with the shape at the outer radius and not at the inner
  one (open items); the shape follows from the readout model and BBC Fig. 9(f)'s
  trend, and the level from Badger & Allen's range.
- Disc defects, when set: a spot is an ellipse aligned with the track, a
  scratch a straight strip, a defocused defect a disc. Positions are
  uniform in their cells, and sizes (other than a spot's length), angles
  and depths uniform in their ranges and independent: the captures give
  their ranges, not their joint law. The readout sees a defect only where
  it crosses a line the model reads (the followed track, and the
  neighbours in the multi-track and phase-pit models; S11 note). The
  scratch defaults are declared: the captures have no scratch long enough
  to cross many tracks.
- Laser rot, when set, is the surface-noise model at a local key, linear
  in radius, in whole 1 mm cells, with a carrier loss growing linearly
  outward from none at 55 mm (the level there declared). It is
  calibrated on one rotted disc against two sound copies of the same
  title; its spectrum is taken as the surface noise's, which the survey
  measured in one band only.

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

Disc defect unit tests:

- The map (`tests/unit/test_defect_map.cpp`): the spot count against the
  density; the lengths against each size law (Kolmogorov–Smirnov); the
  share of modulation losses; the same defects for any interval of the
  spiral; another seed, other defects; two runs that overlap, on CAV and
  CLV and both standards, share their defects. The crossings of a placed
  spot, defocused disc and scratch on CAV and CLV equal the closed forms
  above (the disc's by the law of cosines), and `CrossingsIn` finds every
  crossing that overlaps an interval.
- S9 (`tests/unit/test_disc_replicator.cpp`): no edge inside a modulation
  loss; land across it whether a pit is open or not; the same edges for
  any block size; an exact copy with no crossings; overlapping crossings
  as their union.
- The readout (`tests/unit/test_defect_readout.cpp`): a spot keeps 1 − δ
  and half its depth at its edge; a defocused edge takes 1.374 footprint
  radii from 10 % to 90 %; overlapping defects multiply; a modulation
  loss has no reflectivity loss. A placed defect is read where the
  impaired spot trajectory meets it, under eccentricity and time-base
  error, on both standards. The multi-track and phase-pit samples scale by
  g where every track is covered, and the phase-pit readout gives the same
  samples on one thread and four.
- The truth (`tests/unit/test_dropout_truth.cpp`): rows against known
  crossings on both standards, split at frames, merged, and the nearest
  sample for a short one; the database's bytes read back by SQLite; a
  neighbour's crossing before the record is not a row; the summary.
- The keys: the parser, the validator (every range, the D4 bound with its
  message and `allow_out_of_tolerance`) and the resolved project
  (`tests/unit/test_project_*.cpp`, `test_resolved_project.cpp`).

**Independent check** (`scripts/defect_checks.py`, run by
`scripts/verify_stages.py`). Two CAV frames at 80 mm, with 51.7 µm of
eccentricity and 1 µs p-p of time-base error at 7 Hz, are read with and
without a dense defect block (spots 10 000 per cm² with b = 0.05 per µm
and `modulation_share` 0.2; 3 000 scratches; defocused defects 10 per cm²,
300–600 µm, 0.2–0.4 mm). The ratio of the two RF carrier envelopes is the
signal the defects leave. Both runs are captured at a quarter of the
converter's range (`rf_capture.level_fraction` 0.25). The capture's level
is measured without the defects (S13 note, "Level"), and the block's deep
defects step the mean level past the default 75 %'s headroom. At a
quarter no sample clips, which the check asserts. The ratio is taken
relative to its median, which is then 1. Result (2026-12-07):

- The truth file has the extension's schema, and its 1 238 rows are those
  rebuilt from the tap's crossing times.
- 571 isolated dropouts (504 spots, 52 scratches, 15 defocused): the
  50 % points of each are at the truth rows' ends, carried to playback
  time by the S10 model, within 0.105 µs (one 4fsc sample is 0.070 µs).
  Against the exact crossing times the worst is 0.074 µs. Without the
  time-base model the ends would be off by up to 3.9 µs. The capture
  chain's delay, common to all, is 0.060 µs.
- The 50 % durations equal the chords over the speed within 0.101 µs. The
  plateaus of the 100 dropouts of 2.5 µs or more equal 1 − δ, and 0 for
  the 19 modulation losses among them, within 0.011. Shorter plateaus
  are filled by the band filter's response to the mean level's steps.
- The 15 defocused edges take 2·u₉₀·ρ_f/v from 10 % to 90 % within
  1.73 % (u₉₀ = 0.6870), and the distances recovered from them lie in
  the keys' range.
- Outside every crossing's reach the ratio stays within 0.0129 of 1, the
  10-bit capture's quantisation at a quarter of the range. No sample
  clips.
- The map, over 1.005 m of track: 1 135 spot crossings against ρ·E[w]·L =
  1 069.5 (z = +1.42, the variance at most 2μ, each defect being crossed on
  up to two turns); 113 scratch crossings against 81.5 (+2.47; eight
  more seeds at 10 000 scratches give +1.05); 52 defocused against 45.2
  (+0.71). The spot chords follow the law's length-biased chord
  distribution (KS p = 0.76), and 136 of 650 spots are modulation losses
  (z = +0.59 at 0.2).

## Diagnostic tap

`disc_replicator`. Without defects D6 equals D5 and the tap is the same as
`disc_cutter`'s. With them, D6 has no edges inside a modulation loss, and
the tap also writes `<path>.defects.csv`, one row per dropout of the
followed track in the tapped frames:

- the defect (`ring:sector:index`), its class (`spot`, `scratch`,
  `defocused`) and loss (`modulation`, `reflectivity`);
- its centre (`radius_m`, `angle_turns`), `length_m`, `width_m`,
  `angle_deg` (scratches), `distance_m` and `footprint_radius_m`
  (defocused), and `depth`;
- the crossing: `track_radius_m`, `start_arc_m`, `end_arc_m`, and its
  cutting times `start_time_s`, `end_time_s`.

The geometry's, the noise's and the reflectivity loss's effects are in the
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
  without giving an angle.
  Dil & Wesdorp (1979) measured LaserVision **masters** through their
  diffraction orders: top width 625 ± 15 nm, depth 130 nm (±10 nm from
  master to master), with development stopped at a wall slope of about 45°,
  known to ±2°. That is 0.495 µm at half depth, between PTR 40's 0.4 µm and
  PTR 39's 0.6 µm. Bögels and Bouwhuis & Braat state that pressing leaves
  the pits unchanged, or changes them negligibly for the readout, without
  data. No pressed disc's profile has been measured, so no default is
  adopted.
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
- The surface noise at the inner radius. Bögels's Fig. 14 (1976) gives the
  disc noise's density in 30 kHz at two diameters, against the model
  (`scripts/compare_vlp_papers.py`; dB re 8.6 MHz):

  | Diameter | 2 MHz | 4 | 6.8 | 10 / 10.8 | 12 MHz |
  |---|---|---|---|---|---|
  | 290 mm, measured | +1.0 | +1.0 | +1.0 | −1.0 | −2.0 |
  | 290 mm, model | +1.9 | +1.6 | +0.7 | −0.7 | −1.8 |
  | 110 mm, measured | +10.0 | +7.5 | +3.0 | −7.5 | −13.0 |
  | 110 mm, model | +13.7 | +11.5 | +5.8 | −11.7 | −24.0 |

  The shape holds within 1 dB at the outer radius. At the inner one the
  measured noise falls more slowly, and at 2 MHz it is 9 dB above the outer
  radius's where the model has 3.5 dB. The carrier-to-noise ratio therefore
  rises more with radius than the model's: 11.5 dB from 55 to 145 mm at
  8.6 MHz against 3.7 dB. GGV1069 shows the same: 6.5 dB from 55.5 to
  96.2 mm against 2.0 dB. (Bögels's Fig. 15 gives only 6 dB between the same
  diameters, so his own figures differ by about 5 dB.) What makes the inner
  radius noisier, and whether the roughness is isotropic, are open.
- The surface noise's level. Badger & Allen's bandwidth is inferred
  (supported by Heemskerk's). Captures give the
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
  the rate is a project choice (`disc_replicator.defects`). §12.2.1 bounds the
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
- Disc defects: the same independent check
  (`verify_stages.py --standard pal`, 2026-12-07). The map is the same
  as NTSC's, since the defects belong to the disc. 656 isolated
  dropouts' ends are at the truth's within 0.095 µs. Durations are within
  0.135 µs, and the plateaus of 178 dropouts of 2.5 µs or more (36
  modulation losses) within 0.020 of 1 − δ. The 15 defocused edges are
  within 1.49 %, and the ratio outside every reach within 0.0126 of 1.
  No sample clips.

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
  counted. The gap is the decoders' reading of one sideband, not the
  disc: this note's prediction is a two-sideband receiver's
  ([PAL metrics](../pal-round-trip-metrics.md#ggv1011-plan-task-93);
  [HLD open-points plan](../hld-open-points-plan.md) Task 5.3).
- IEC 60856 Figures 15–17 (RMI set-up and RMI and RRI limits) are not in
  the specification submodule's transcription or its images; that they
  equal IEC 60857 Figures 14–16 is assumed. The model does not use them.
