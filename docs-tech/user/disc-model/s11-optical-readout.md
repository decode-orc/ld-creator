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
- Phase-pit readout: Braat, Dirksen & Janssen §6.2, eqs 17–21
  ([secondary sources](secondary-sources.md#braat-dirksen--janssen-diffractive-read-out-of-optical-discs)):
  the detector signal in Hopkins's formulation, a sum over pairs of
  diffracted orders weighted by the overlap of displaced pupils, which is
  the bilinear form below. PTR 33 p. 186: the signal is the interference of
  pit and land light, largest when they are in antiphase.
- Bouwhuis et al. 1985, chapter 2 (read-out), read
  through controlled lending
  ([secondary sources](secondary-sources.md#bouwhuis-et-al-principles-of-optical-disc-systems-1985)):
  its figures are compared with the model below.
- Hopkins, JOSA 69 (1979) 4–24; Velzel and Bouwhuis & Braat, *Appl. Opt.*
  17 (1978) 2029 and 1993; Bögels, IEEE Trans. CE-22 (1976)
  ([secondary sources](secondary-sources.md#philips-papers-on-the-optical-video-disc-19741979)):
  the detector signal's bilinear form with the pupil weighting applied
  once, calculated and measured signal, crosstalk and noise curves. They
  are compared with the model below.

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

### Linear readout model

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
light (PTR p. 186), which the phase-pit model represents ("Phase-pit
readout").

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
±20 µm is used.

**Below 110 cycles/mm.** The subcarriers and EFM move the slice level
(S6), so the pit pattern has content below 110 cycles/mm, which K reads
instead of H. At ν → 0, K is the kernel's mass, 1 − 0.00305. The
difference K − H is at most 3.05 × 10⁻³ (−0.026 dB) at DC, under
1.2 × 10⁻³ above 5 cycles/mm, and changes sign near 10 cycles/mm (unit
test). Over each signal's band, at the slowest and fastest track speeds:

| Band | CAV 55 mm (10.36 m/s) | CAV 145 mm (27.31 m/s) | CLV 10.1–11.4 m/s |
|------|-----------------------|------------------------|-------------------|
| EFM 2–20 kHz | −0.026 to −0.020 dB | −0.026 to −0.024 dB | −0.026 to −0.019 dB |
| EFM 0.02–0.5 MHz | −0.020 to +0.009 dB | −0.024 to +0.008 dB | −0.020 to +0.009 dB |
| EFM 0.5–1.75 MHz | −0.004 to +0.001 dB | −0.004 to +0.009 dB | −0.004 to +0.001 dB |
| Subcarrier I, ±100 kHz | −0.0001 dB | +0.0011 to +0.0014 dB | ±0.0001 dB |
| Subcarrier II, ±100 kHz | 0.0000 dB | +0.0002 to +0.0007 dB | ±0.0001 dB |

What each error moves, against a tenth of its threshold:

- **Subcarrier levels** (±1 dB, `S6.analogue_level`): at most 0.0014 dB.
  The audio's level is the subcarriers' deviation, which the readout's
  gain does not touch, so AU1 and AU2 do not move. AU4 is the audio's
  noise relative to 100 %: the subcarriers' carrier-to-noise moves by at
  most 0.0014 dB, and the noise floor with EFM (P9) is formed in S6, before
  the readout, which is linear, so the readout adds no intermodulation.
- **EFM level** (±1 dB, measured at 400–500 kHz): +0.006 to +0.009 dB at
  145 mm, −0.003 dB at 55 mm.
- **EFM response** (the E2 passband, ±0.5 dB): at most 0.035 dB peak to
  peak across the band, 0.026 dB at its low edge.
- **BLER.** The error is a linear filter, so it adds to the read EFM at
  most 3.05 × 10⁻³ of the EFM's own amplitude: 5 % of the ±6 % (±0.5 dB)
  the E2 passband tolerance allows the recorded EFM, so a BLER change
  from the window is below that of a tenth of the E2 tolerance.

Every change is below a tenth of its threshold, so the window is not
widened. With S9 geometry the low end is better still: a pit of finite
width has a weaker corner at ν = 0, and the kernels of the 0.6 µm linear
model (followed track and neighbours) match H(ν; y₀) within 3.2 × 10⁻⁵
below 110 cycles/mm. The phase-pit kernels' 5–10 µm window gives the
linear kernel 2.3 × 10⁻⁴ of H(0) at DC, and every mode at most 1.2 × 10⁻³
of it, for widths 0.4–0.8 µm.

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

### Playback events

With S10's playback events the spot's arc length steps at each jump: back
over pits it has read, or forward past pits it has not (S10 note, "Playback
events"). The renderers read across a jump from a retained store of edges
(register `S11.retained_edges`; [playback-events plan](../playback-events-plan.md), D7).

**Each step carries its level.** A step holds, beside its arc length and
its Δ, the value of d just after it, `d_after`, set by the edge's polarity
(½ after a pit start, −½ after a pit end). `d_left` for any window is then
the `d_after` of the step before it, found by binary search; after a jump
the window is found again the same way. Steps need not be contiguous: S10
passes only the edges of the arc intervals the spot reads, and the level
across a gap comes from the polarity of the edge before the window, not
from a running sum.

**What is kept.** The renderers keep every step from the lowest arc length
the spot will read again, less the kernel's reach (S10's lowest-arc
function), and drop the rest when more than half the store is unused. For
a forward read that is the window, as before; under reads back it is the
arc span between the lowest later read and the furthest point read so far.
The adjacent tracks and the phase-pit readout read the neighbours from the
same store, at the neighbour's arc length, so after a jump they read the
new track's neighbours.

**When a sample is rendered.** A sample is rendered once the edges up to
its spot position plus the reach have arrived: the renderers wait on the
D6 arc-length watermark (`ScanBlock.complete_until_m`), not its playback
time, which no longer orders the edges. A batch of samples ends at a jump,
which is a step back, or forward by more than 1 mm, in one sample
(`kTrackJumpStepM`), since the spot moves 0.34 µm between samples. A call
renders at most 2²¹ samples; the block chain takes the rest through
`IBlockStage::Drain`, so a block that releases many samples at once (after
a long read back) does not need them all in memory.

**Noise and defects** are functions of the arc length (S11 notes, "Disc
noise" and "Disc defects"), so a pit read twice gives its noise and its
dropout twice.

**Bound.** At 24 bytes an edge (arc length, Δ and `d_after`), the store
holds about 13–14 MB per frame of recording; the measured edge rate is
1.628 × 10⁷ per second on NTSC and 1.415 × 10⁷ on PAL, the same on CAV
inner, outer and CLV. The validator bounds it from the schedule: the
longest recording time held at once (S10, the read intervals), times twice
the highest carrier (`2·(f_blank + Δf)`, two edges per cycle), times 24
bytes, must stay within 4 GB: about 8.5 s of recording on NTSC and 10.5 s on
PAL. A 2× reverse play over 100 frames holds about 1.3 GB; a still frame,
three revolutions.

### Loss of tracking

Signal-loss plan Task 1.2 ([plan](../signal-loss-and-artefacts-plan.md)).
With S10's loss of tracking the spot's offset across the tracks and its
focus error change along the playback (S10 note, "Loss of tracking",
"Start-up"). The readout reads them through the same transfer as a static
offset or focus error, built at nodes and blended between them (register
`S11.tracking_nodes`).

**Which tracks.** At playback time τ the spot is `u = δ + q(τ)` from the
centre of the segment's track (δ the static offset, q from S10). The
nearest track is `j = round(u/p)`, and the spot is `ε = u − j·p` from it,
within ±p/2. The readout reads tracks `j − 1`, `j` and `j + 1` (revolutions
from the segment's track, at the same disc angle), each through the
transfer at its distance: `H(ν; k·p − ε)` for the linear model ("Adjacent
tracks"), or the three tracks as one phase object at `k·p − ε` for the
phase-pit model ("Phase-pit readout"). This is the static readout with δ
replaced by ε and the tracks moved by `j`, so the spot can pass any number
of tracks, and on track (`q = 0`) it is the static readout exactly.

**Nodes.** Building the kernels for every ε would cost too much, so they
are built at nodes: ε every p/32 (0.052 µm at 1.6667 µm), through δ and
covering the residuals the schedule's spans reach, and the focus error
every 0.25 µm within the focus limit below. A sample between two nodes is
the blend of their photocurrents:

```
i(τ) = (1 − w)·i_a(τ) + w·i_b(τ),   w = (ε − ε_a)/(ε_b − ε_a)
```

with `i_a` and `i_b` each the full readout (all three tracks, the mean
level and the defect gains) at the node's offset. The error is of second
order in the node spacing, about `(Δε)²/8·|∂²H/∂ε²|` relative to `H`. At
55 mm with 0.8 µm pits, half-way between two nodes, the three tracks'
transfers blended against the exact ones differ by 1.5·10⁻³ near the
track, 7·10⁻⁴ at 0.27 p and 3.7·10⁻³ at 0.45 p at the blanking carrier
(8.1 MHz). Near half the pitch the followed track's carrier has fallen by
13 dB and the error is relatively larger: up to 6.4·10⁻³ at 5 MHz (the
check below measures it). The
phase-pit model builds each node's joint modes and their kernels, so its
mode count can differ from node to node; the linear model builds three
edge-response tables a node. The nodes are built in parallel, one per
thread.

**Focus.** On the start-up's focus path (S10) the offset is held at 0 and
the focus error `f + Δz(τ)` changes; the readout blends the focus nodes as
above, each the aberrated readout ("Aberrations") at its focus error. The
defocused spot spreads over more tracks than the three read. The readout
renders a focus error up to

```
z_max = min(10 µm, 2·p/tan(asin(NA/n)))
```

(register `S11.focus_limit`): the static range of `focus_error_um`, and no
further than where the geometric blur radius in the substrate,
`Δz·tan(asin(NA/n))` with n = 1.525, reaches the track two pitches out,
which the readout does not read. At 1.6667 µm and NA 0.40 that is 12.3 µm,
so the limit is 10 µm. Beyond it there is no signal: the photocurrent is
the static mean level (`1 − ½·m·G₀` for the linear model, the phase-pit
model's mean), with S12's detector noise if set, and the truth marks the
span "no signal" (S10 plan D3). At 10 µm the defocused carrier is already
small: in the start-up run at 0.6 µm pits the RF steps from about 8 % of
its in-focus peak-to-peak to the mean level, not from full scale.

**Surface noise and defects** are read on track `j`: the noise at the
track's arc length beside the spot, and the defect gains at each track
read, as on track ("Disc noise", "Disc defects").

**When a sample is rendered.** A sample off the track waits for the edges
up to the outer track's arc length plus the reach (`j + 1` revolutions
on), and the store keeps every edge from the lowest track any later span
reaches (S10's `LowestTurnFrom`). A crossing inward of `n` tracks keeps
about `n + 1` revolutions more.

**Prediction** (Task 1.2: before the run). The carrier's envelope against
the offset over one pitch, from the cross-track transfer of "Adjacent
tracks" at the blanking carrier (782 cycles/mm, CAV 55 mm, 1.6667 µm, 0.8
µm pits with 45° walls, linear model). The followed track's transfer
falls as the spot leaves it, and the neighbour's rises; with the two
tracks' carriers uncorrelated (different frames) the power adds:

| Offset | Followed track | Nearer neighbour | Both tracks, power sum |
|--------|----------------|------------------|------------------------|
| 0 | 0 dB | −56.6 dB | 0 dB |
| p/8 (0.21 µm) | −0.82 dB | −48.0 dB | −0.82 dB |
| p/4 (0.42 µm) | −3.34 dB | below −80 dB | −3.34 dB |
| 3p/8 (0.63 µm) | −7.81 dB | −26.3 dB | −7.75 dB |
| p/2 (0.83 µm) | −14.86 dB | −14.86 dB | −11.85 dB |

The envelope is symmetric about half the pitch, where it is lowest:
−11.9 dB for uncorrelated carriers, −8.9 dB for carriers in phase, and
no carrier at all in antiphase. A crossing of one track therefore dips by
about 12 dB at its midpoint and recovers, and a crossing of `n` tracks
dips `n` times. The static `tracking_offset_um` now reaches half the
pitch (S10 note, "Tracking offset"), so the static runs check the
prediction, and the crossing is checked against them (Verification).

**Cost.** Kernels for the nodes the spans reach: for a crossing of one
track, 33 offset nodes. A phase-pit node costs as much as a static
phase-pit readout's kernels; the crossing check run (8 fields, 0.6 µm
pits, phase-pit) took 41 s and 1.1 GB against 15 s for the run without
the crossing. A linear node costs three edge-response tables.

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

**Laser rot** (S9 note, "Laser rot"). The rot's noise is a second
roughness field on the same grid, independent of the disc's own, read
through the same kernel. Node j carries `g_j + w_j·g′_j`, with `g′` a
`GaussianSequence` of its own seed (`RotNoiseSeed`) and
`w_j = c(r(x_j))/c_base` inside a rotted span, 0 outside: c(r) is the
grid scale √(ρ(k(r))·δ) at the rot's local key k(r), and c_base the scale
the renderer multiplies by (the disc's own noise's, or 1 without it), so
the two fields add in power. c is tabulated every 0.1 m of arc, over
which the key moves by about 10⁻⁴ dB (`src/optical_readout/rot_noise.cpp`).
Without rot every node is `g_j` exactly, so a run without it is unchanged.
Rot needs a readout that renders surface noise: it selects the multi-track
or phase-pit path as `noise_cnr_db` does.

### Disc defects

The S9 note ("Disc defects") draws the defects and finds where each line
of the spiral crosses them. A modulation loss is already in D6, so every
model below reads it as land. A reflectivity loss is rendered here as a
factor on the light each line returns, at the spot's arc length x on that
line:

```
g(x) = Π_j (1 − δ_j·w_j(x))
```

over the reflectivity-loss crossings [a_j, b_j] of the line, with:

- spot or scratch: `w(x) = (E(x − a) − E(x − b)) / E(∞)`, E the in-focus
  readout edge response of "Rendering" (the defect's indicator along the
  line, smoothed by the spot's line-spread). Its reach is the edge
  response's half-width;
- defocused defect: `w(x) = F((x − a)/ρ_f) − F((x − b)/ρ_f)`, with
  `F(ũ) = ½ + (ũ√(1 − ũ²) + asin ũ)/π` the cumulative of the footprint
  disc of radius `ρ_f = z·tan(asin(NA/n))` projected on the track. The
  spot's own spread, under 1 µm, is neglected beside ρ_f (54 µm at
  0.2 mm). Its reach is ρ_f.

Overlapping defects multiply. g is 1 outside every reach, so the readout
there is the same bit for bit.

Laser rot's carrier loss is one more factor, `1 − δ(x)·w_rot(x)`, with
w_rot the rot spans smoothed by the spot's line spread as a spot crossing
(summed over the spans in reach, at most 1) and δ = 1 − 10^(−L(r)/20)
from the rot's loss at the line's radius, tabulated every 0.1 m of arc and
interpolated (S9 note, "Laser rot"; `DefectReflectivity::AddRot`). Deep in
a rotted stretch the line keeps 10^(−L/20) of its light, so the rot's
noise is scaled by it too, as the disc's own is.

- **Linear model:** `i = g₀·i_ideal`, g₀ on the followed track: the
  whole photocurrent, mean and modulation, scales with the light returned.
- **Multi-track (linear model with `adjacent_tracks: recorded`):**
  `i = g₀ − m·Σ_k √(g₀·g_k)·(½·G_k + S_k)`, k = −1, 0, +1, with g_k on
  track k at its own arc length.
- **Phase-pit model:** the field of track k is scaled by √g_k, so
  `i = g₀ + 2·Re[c·Σ_k √(g₀·g_k)·u_{k,0}] + |c|²·Σ_j |Σ_k √g_k·u_{k,j}|²`.

The √(g₀·g_k) rule makes both multi-line forms g₀·i when every line has
the same g: a defect wider than the spot dims the pits it covers as the
linear model does. Where the lines differ, the field picture weights the
neighbour's term by the geometric mean of the two returns.

Surface noise is read through the defect, so it is scaled by g₀ too. S12's
detector noise is added after the readout and is not.

### Phase-pit readout

Plan Task 10.1. The default with S9 pit geometry; `model: linear` keeps the
linear model. A pit is a phase object: its floor reflects as much light as
the land, delayed by the round-trip phase φ (S9 note). The signal is the
interference of pit and land light. This model computes it by scalar
diffraction instead of keeping only the term linear in the pit pattern.

**Field and photocurrent.** Pupil coordinates ξ and spatial frequencies
are normalised to NA/λ, as in "Aberrations", with the incident pupil
`P(η) = exp(−β|η|²/2)·exp(i·2π·W(η)/λ)`. The disc's reflectance is

```
R(x, y) = 1 + c·Σ_k a_k(x)·q(y − y_k),   c = e^{iφ} − 1
```

with a_k the pit pattern along track k (1 on a pit), q the cross-track
profile (1 on the floor) and y_k the track's centre relative to the spot,
positive outward (`−δ` for the followed track, `∓p − δ` for its
neighbours, as in "Adjacent tracks"). The objective focuses P onto the
disc; the disc multiplies the field by R; the field returning into the
pupil is P convolved with the spectrum of R (the derivation of "Detection
and transfer function", with R in place of its linear part). Dropping a
phase common to the whole pupil:

```
F(ξ; s) = P(ξ) + c·Σ_k ∫ â_k(f)·G_k(ξ, f)·e^{2πi f s} df
G_k(ξ, f) = ∫ P(ξ − (f, g))·Q(g)·e^{−2πi g y_k} dg
i(s) = ∫_{|ξ|≤1} |F(ξ; s)|² dξ / ∫ |P|² dξ
```

with Q the cross-track spectrum of q. Land reads 1. Expanded:

```
i = 1 + 2·Re[c·Σ_k (h_k ⋆ a_k)] + |c|²·∫ |Σ_k ∫ â_k·G_k·e^{2πifs} df|² dξ / ∫|P|²
H_k(f) = ∫ P*(ξ)·G_k(ξ, f) dξ / ∫|P|²     (the transform of h_k)
```

This is the detector signal of Braat, Dirksen & Janssen §6.2 (eqs 17–21):
pairs of diffracted orders weighted by the overlap of displaced pupils.

- **The linear term is the linear model's.** H_k is the conjugate of
  `ReadoutTransferModel` for track k (the linear model's edge kernel's
  transform), within 1e-6 for any focus, tilt and offset when the walls
  are vertical, so that Q is real (unit test). Its
  coefficient is `2·Re c = −2(1 − cos φ)`, which is `4m` with the linear
  model's `m = (1 − cos φ)/2`. The linear model normalised that term to
  m = 1 at the optimum depth, which keeps a stripe's intensity in [0, 1]
  without the bilinear term. The bilinear term, with coefficient
  `|c|² = 2(1 − cos φ)`, is of the same order: together they keep the
  intensity physical.
- **Small-signal limit** (plan Task 10.1 acceptance). For pits much
  narrower than the spot the bilinear term vanishes against the linear one
  in proportion to the width, and the phase-pit model is the linear model
  with contrast 4m. At 700 pits/mm, vertical walls, optimum depth (unit
  test):

  | Width (µm) | 0.2 | 0.1 | 0.05 | 0.025 |
  |------------|-----|-----|------|-------|
  | Phase-pit fundamental / linear with 4m − 1 | 19.6 % | 9.9 % | 5.0 % | 2.5 % |

- **No stripes.** A phase pit as wide as every track, at 50 % duty and
  φ = π, leaves no zero order, so a pit train reads no fundamental. The
  model needs the S9 pit width; `model: phase_pit` without it is a
  validation error.

**Pit walls** (register `S11.phase_pit_walls`, declared). The complex
contrast is taken as separable, `c·a(x)·q(y)`. Across the track q is
`(e^{iφf} − 1)/(e^{iφ} − 1)` at depth fraction f on the walls, so Q is
complex; its real part at φ = π is the linear model's profile. Along the
track each edge has the same complex rise `r(u)` over the wall run s. With
`e₊ = r − H` its departure from a vertical step, the pattern is
`a = p + Σ_k [e_s + Δ_k·e_a](x − x_k)`, with e_a the odd part of e₊ and e_s
its even part. The signed part is a transfer, as in S9:

```
S(ν) = 1 + 2πν·2∫₀^{s/2} e_a(u)·sin(2πνu) du
```

It equals `AlongTrackWallTransfer` at φ = π and is real at any depth: the
imaginary part of the wall's contrast is the same at a pit's start and end,
so it lies in e_s. e_s, the same at every edge, is neglected; at φ = π it
is a bump `−(i/2)·cos(πu/s)` of area `−i·s/π` per edge. The corners are
the product of the two profiles. A brute-force simulation of the exact
pit, `rf_analysis.phase_pit_train_brute` (the focused field times the
reflectance `exp(iφ·D/d)` of the pit's depth profile D, walls and corners
included, on a 4096² grid about 60 µm wide, transformed back and integrated
over the pupil), bounds both:

| Pit, 45° walls | 400 pits/mm: mean, p-p | 802 pits/mm: mean, p-p |
|----------------|------------------------|------------------------|
| 0.4 µm | +0.0048, −0.0011 | +0.0094, +0.0017 |
| 0.6 µm | +0.0055, +0.0018 | +0.0124, +0.0029 |
| 0.8 µm | +0.0050, +0.0050 | +0.0130, +0.0046 |
| 0.6 µm, vertical (no approximation) | −0.0007, −0.0000 | +0.0014, +0.0046 |

(brute force less the model, land = 1). With vertical walls the differences
are the brute force's own (its grid), so the walls' approximation raises
the mean by about 0.005 at 400 pits/mm and 0.010–0.013 at 802 pits/mm, and
leaves the modulation within the brute force's accuracy. Over the carrier's
range that is about 5 % of the mean's own fall with frequency (below).

**Computing it.** The bilinear term is a sum of coherent systems:

1. **Grid** (register `S11.phase_pit_grid`). The along-track frequencies
   are `f_m = m/Per`, |m| ≤ 80, up to the cut-off 2NA/λ, with
   `Per = 40·λ/NA` (63.3 µm at NA 0.40): the grid represents exactly a
   pattern periodic in Per, and the kernels below are much shorter.
2. **Pupil quadrature** (register `S11.phase_pit_quadrature`). G_k is zero
   where its chord vanishes, `|ξ_along − f| = 1`, with a square-root edge.
   The pupil is cut along the track at every grid frequency (panels 1/40
   of NA/λ wide), so every such edge lies on a cut, and each panel is
   integrated with 6 points in θ (`ξ = a + (b − a)(1 − cos θ)/2`, which
   makes the square roots smooth) and 24 across: 11 520 points. G_k's own
   chord takes 32 Gauss–Legendre points, with Q tabulated at 1/512 of
   NA/λ (cubic Hermite, below 1e-10). The prototype converged to 1e-10 (3·10⁻⁹ on rendered trains)
   against 10 × 32 points per panel and 48 on the chord.
3. **Modes** (register `S11.phase_pit_modes`). `B_mn = ∫ G_m·G_n* dξ / ∫|P|²`
   over every (track, frequency) pair is Hermitian and positive
   semi-definite. A pivoted Cholesky factor (relative tolerance 1e-12) and
   the eigenpairs of its small Gram matrix (cyclic Jacobi,
   `src/dsp/hermitian_eigen.cpp`) give `B ≈ Σ_j L_j·L_jᴴ`; the modes with
   `λ_j ≥ 1e-4·λ₁` are kept: 13 for 0.6 µm pits with 45° walls on one
   track, 37 with both neighbours. After the first four the eigenvalues
   fall only as about `j^−2.5` (the pupil's edges), but the modes left out
   act mainly on the slowly varying level: on an FM-like pattern
   (prototype), the in-band error above 110 cycles/mm is at most 9·10⁻⁵ of
   its peak-to-peak for widths 0.4–1.2 µm, while the level moves by up to
   8·10⁻⁴. A track's part of a mode is dropped when its energy is below
   1e-10·λ₁.
4. **Kernels** (register `S11.phase_pit_rendering`). Each transform, the
   linear `H_k` and every mode's `L_jk`, becomes the kernel
   `ℓ(u) = Δf·Σ_m L_m·e^{2πi f_m u}`, by one inverse FFT of 32 768 points
   (exact for the grid's period). The kernel is windowed (unchanged to
   648 table intervals, 5.0 µm, raised cosine to zero at 1 296, 10.0 µm)
   and tabulated as an edge response at Per/8192 (7.7 nm) by Boole's rule
   on four sub-steps, read by cubic Hermite interpolation. As in
   "Rendering", the far field reads the pattern's mean ½ through the
   kernel's full transform at 0, so the window only has to hold the
   pattern's variation: with the window in place the prototype's output
   changed by at most 1.5·10⁻⁵ of land at 316 and 790 cycles/mm. The
   pupil's sharp edge leaves the kernels falling as about u⁻³.
5. **Rendering.** With `u_k,q = mean_q + M_q·d_left + Σ Δ_i·E_q(X_k − x_i)`
   for every kernel q of track k (read together, from one Hermite basis per
   edge),

   ```
   i = 1 + 2·Re[c·Σ_k u_k,0] + |c|²·Σ_j |Σ_k u_k,j|² (+ surface noise)
   ```

   Each sample is a function of the stored edges alone, so the ready
   samples are shared out over the run's worker threads (`--threads`); the
   RF is the same for any thread count and block size (unit test).

**Accuracy** (`tests/unit/test_phase_pit_readout.cpp`). Rendered pit trains
at 350, 600 and 802 pits/mm, with walls, a shallower pit and with focus
error and tangential tilt, against `PhasePitPeriodicResponse` (the train's
photocurrent by direct pupil quadrature, cut at ±1 and every `m·ν ± 1`, 16
points per panel in θ and 64 across): the first two harmonics within
1e-4 of land (worst 7.5·10⁻⁵), the mean within 2e-4 (worst 1.7·10⁻⁴, a
1 µm pit with focus error and tilt, the modes left out). With both
neighbours, the change their pits make to the fundamental within 1.4 % and
the mean within 3·10⁻⁴.

**Convergence** (validation plan Task 2.3,
`scripts/phase_pit_convergence.py`). Each discretisation was refined in
turn by factors of two, on the rendered trains above (0.4, 0.6 and 0.8 µm
pits with 45° walls, and a 1.0 µm pit with focus error and tilt, at
350–802 pits/mm) and on the three-track spiral. The default's error was
estimated by Richardson extrapolation. The mode floor converges only
slowly, so its error is the difference from a converged run (every mode,
grid 80 and the window ×4), which matches `PhasePitPeriodicResponse`
within 7·10⁻⁶.

The mode floor dominates. Every other discretisation is below 10⁻⁵ of
land.

| Discretisation | Worst estimated error (land = 1) | Neighbours: crosstalk / mean change |
|---|---|---|
| Pupil: θ points, panels (6, 80) | 2.7·10⁻⁹ | 0.00 % / 1.6·10⁻⁹ |
| Pupil: across, chord, Q table (24, 32, 1/512) | < 10⁻¹³ | 0.00 % / 10⁻¹³ |
| Grid (40 per NA/λ) | 1.3·10⁻⁷ | 0.00 % / 5·10⁻⁸ |
| Mode floor (1e-4) | mean 1.8·10⁻⁴, harmonics 3.9·10⁻⁵ | 1.35 % / 2.6·10⁻⁴ |
| Track-part floor (1e-10) | 0 | 0 / 0 |
| Table interval (Per/8192) | 7·10⁻¹⁰ | 0.00 % / 10⁻¹¹ |
| Window (±10 µm) | 7.8·10⁻⁶ | 0.01 % / 1.3·10⁻⁶ |
| Reference quadrature (16 × 64) | 2.5·10⁻¹² | 0.00 % / 2.5·10⁻⁷ |

Each error is within the stated tolerances. The one exception is the
crosstalk with both neighbours, at 1.35 %, so that tolerance is now
1.4 %. Lowering the mode floor to 5·10⁻⁵ would bring it to 0.31 %, at
about 35 % more rendering; that would change the RF.

**What changes from the linear model.**

- **HFMI.** At 802 pits/mm, with the IEC §11 reference optics in focus
  (`PredictedPhasePitHfmi`; the linear model's from the S9 note):

  | Width (µm) | 0.4 | 0.5 | 0.6 | 0.8 |
  |------------|-----|-----|-----|-----|
  | Phase-pit, vertical walls | 0.271 | 0.292 | 0.299 | 0.281 |
  | Phase-pit, 45° walls | 0.266 | 0.287 | 0.294 | 0.277 |
  | Linear, vertical walls | 0.105 | 0.129 | 0.151 | 0.190 |

  Every production width lies inside Figure 18 (0.169–0.409 at
  1.6667 µm), around its midpoint, and the HFMI peaks near 0.6 µm, a pit
  half as wide as the spot. This resolves the S9 finding.
- **The mean falls with the pit frequency.** At higher spatial frequency
  more of the diffracted light leaves the pupil, so a 50 % train reads
  darker on average; in the linear model the mean is `1 − m·G₀/2` at every
  frequency. With 45° walls (`PhasePitPeriodicResponse`; the duty is the
  fraction of the period the photocurrent spends below its mean):

  | cycles/mm | 0.4 µm: mean | fundamental | 2nd harmonic | duty | 0.8 µm: mean | fundamental | 2nd harmonic | duty |
  |-----------|------|------|------|------|------|------|------|------|
  | 300 | 0.478 | 0.476 | −19.5 dB | 52.9 % | 0.452 | 0.395 | −8.8 dB | 58.4 % |
  | 500 | 0.437 | 0.337 | −31.1 dB | 50.9 % | 0.338 | 0.298 | −20.3 dB | 53.0 % |
  | 700 | 0.397 | 0.196 | — | 50.0 % | 0.222 | 0.191 | — | 50.0 % |
  | 782 | 0.384 | 0.144 | — | 50.0 % | 0.181 | 0.149 | — | 50.0 % |
  | 900 | 0.369 | 0.083 | — | 50.0 % | 0.136 | 0.093 | — | 50.0 % |

  An FM carrier sweeps its spatial frequency with the video, so the mean
  follows the video: the RF carries a replica of the video below the
  carrier. At 55 mm (782 cycles/mm at blanking) the mean falls 0.014 per
  100 cycles/mm with 0.4 µm pits and 0.043 with 0.8 µm. In the 100-frame
  round-trip RF the 0–1 MHz band holds −23.7, −18.7 and −14.5 dB of the
  7–9.5 MHz band's power with 0.4, 0.6 and 0.8 µm pits, and the 3–4 MHz
  band −23.8, −18.8 and −14.5 dB (linear model with 0.8 µm pits: −43.3 and
  −35.7 dB). The replica's chroma lies under the FM's lower sidebands.
- **Even harmonics and edge shifts.** Below half the cut-off (the outer
  CAV radii) a 50 % train has a second harmonic, which the linear model
  never gives, and the photocurrent's crossings of its mean move: at
  300 cycles/mm each pit reads 48 nm (0.4 µm) to 140 nm (0.8 µm) longer.
  From about 600 cycles/mm, where the second harmonic is beyond the
  cut-off, the duty is 50 %.

**Neighbouring tracks** (decided with the user). With
`adjacent_tracks: recorded` the three tracks are one phase object: the
grid, B and the modes span every (track, frequency) pair, so the cross
terms between the followed track's field and its neighbours' are
included. Their effect depends on whether the neighbours carry the same
pattern:

- **An unrelated neighbour** leaks into the photocurrent through
  `c·[H_k(f) + c*·Σ_j (½·Σ_t L_jt(0))*·L_jk(f)]`: its linear term plus its
  interference with the light that the mean pits of all three tracks
  diffract. At the optimum depth with 45° walls, the neighbour's carrier
  against the followed track's at the same frequency:

  | Pitch (µm) | 0.4 µm pits: 490 / 774 cycles/mm | 0.6 µm | 0.8 µm |
  |------------|------------------|--------|--------|
  | 1.4 | −49.6 / −45.6 dB | −40.9 / −48.1 dB | −38.9 / −53.2 dB |
  | 1.6667 | −62.4 / −59.6 dB | −66.6 / −44.8 dB | −48.3 / −38.6 dB |
  | 2.0 | −71.6 / −59.9 dB | −59.6 / −50.6 dB | −52.4 / −48.6 dB |

  within or below the −40 to −50 dB of Kondo and Satoh scaled to
  LaserVision, and, as they note, not monotonic in pitch.
- **Aligned neighbours**, the same pattern at the same angle (a CAV still
  frame), form a grating across the tracks whose first orders, at
  `1/p = 0.95·NA/λ`, fall inside the pupil. They change the followed
  track's carrier by far more: −26.3 dB of it in the unit test's spiral
  (0.6 µm pits, 700 pits/mm). This is the effect that makes IEC 60857
  Figure 18's HFMI band depend on the track pitch.

**Disc noise** (decided with the user). The surface noise is added to the
photocurrent as in "Disc noise", read through the linear transfer with its
calibration unchanged. A phase roughness read through the phase-pit model
would make the noise depend on the pits; that is an open item.

**Cost.** Building the spectra and kernels takes a few seconds, shared over
the worker threads, and a run builds them for both of its passes. Rendering reads 14 complex kernels per edge within ±10 µm on one
track (the 13 modes and the linear kernel; over three tracks, up to the 37
modes and the linear kernel per track). The 100-frame CAV 55 mm round trip with
0.8 µm pits renders in 78 s on 32 threads (14 CPU-minutes), against 104 s
for the linear model's single-threaded renderer.

### Calibration against measured data

Plan Task 10.2. BBC RD 1986/01 Fig. 6 plots the attenuation at 17 MHz
against radius for a digital LaserVision disc mastered at 1500 r.p.m. with
34 Mbit/s PRBS data: one curve read from the metal master on a Philips test
player, one from pressed copies on a VLP830 domestic player (the latter
calculated from the spectra of Fig. 9, so Fig. 9 enters through it). At
25 rev/s, 17 MHz is the spatial frequency 17 MHz/(2πr·25): 802 cycles/mm
at 135 mm, 1 196 cycles/mm at 90 mm. A 1010 bit pattern is a 50 % pit train
at half the bit rate, so the model's attenuation is the train's fundamental
against its fundamental at low frequency (1.1 MHz, the PRBS's longest
runs); for the VLP830 the `bbc_vlp830` preamplifier (S12) adds 3.32 dB at
17 MHz.

`scripts/compare_bbc_fig6.py` holds the points, read from the figure's scan
(axes calibrated on the tick marks, curves followed as the
darkness-weighted centroid of their pixels; reading error about ±0.5 dB),
and fits each curve three ways: the IEC §11 reference optics alone; with a
constant offset, since anything electronic in a chain adds the same dB at
17 MHz at every radius; and with an offset and an effective NA, which
scales the optical cut-off. VLP830 points within 10 dB of its 58 dB noise
floor are left out of the fits, because the floor compresses them (10 of
13 kept; all 15 Philips points).

| Model | Player | IEC optics: model − Fig. 6, mean / rms | Offset only: offset / rms / worst | Offset and NA: NA / offset / rms / worst |
|-------|--------|----------------------------------------|-----------------------------------|------------------------------------------|
| Linear, stripes | Philips test player | +2.43 / 2.57 dB | −2.43 / 0.83 / 1.25 dB | 0.392 / −3.61 / 0.69 / 1.31 dB |
| Phase pits 0.4 µm | Philips test player | +2.38 / 2.48 dB | −2.38 / 0.69 / 1.33 dB | 0.400 / −2.40 / 0.69 / 1.34 dB |
| Phase pits 0.6 µm | Philips test player | +0.82 / 1.17 dB | −0.82 / 0.83 / 1.27 dB | 0.395 / −1.66 / 0.75 / 1.45 dB |
| Phase pits 0.8 µm | Philips test player | −1.05 / 1.55 dB | +1.05 / 1.14 / 1.55 dB | 0.389 / −0.62 / 0.84 / 1.58 dB |
| Linear, stripes | VLP830 | −7.42 / 7.79 dB | +7.42 / 2.38 / 3.19 dB | 0.379 / +3.40 / 0.80 / 1.36 dB |
| Phase pits 0.4 µm | VLP830 | −7.38 / 7.59 dB | +7.38 / 1.79 / 2.48 dB | 0.386 / +4.54 / 0.76 / 1.29 dB |
| Phase pits 0.6 µm | VLP830 | −8.97 / 9.24 dB | +8.97 / 2.22 / 2.99 dB | 0.382 / +5.58 / 0.89 / 1.49 dB |
| Phase pits 0.8 µm | VLP830 | −10.88 / 11.21 dB | +10.88 / 2.71 / 3.58 dB | 0.379 / +6.94 / 1.06 / 1.74 dB |

**The Philips test player is explained.** With the IEC §11 reference
optics and no free parameter, 0.6 µm phase pits, the width that BBC's
0.6 µm cutting spot suggests (§3.6), follow the curve within 1.2 dB rms
from 99 to 137 mm, slope included; with a fitted NA the optics come out at
0.39–0.40 for any width, inside §11.1.2's 0.39–0.41. The master on a test
player reads as the reference system does. The linear model reads 2.4 dB
too much attenuation without an offset.

**The VLP830 is calibrated** (register `S11.vlp830_equivalent_optics`).
It reads 7–11 dB more attenuation than the reference optics, and more
towards the cut-off: no offset alone fits it (1.8–2.7 dB rms). An effective
NA of 0.379–0.386 with a further 3.4–6.9 dB of electronic loss at 17 MHz
does (0.76–1.06 dB rms, worst 1.3–1.7 dB, near the reading error). The
pressed copy and the domestic pickup cannot be told apart in this data:
the lower effective cut-off is theirs together (a pickup below the
reference NA, focus or tilt, or a pressing that blurs the pits), and the
loss is in the player's RF path beyond the Fig. 8 preamplifier. With 0.4 µm
phase pits: NA 0.386, +4.5 dB. A project can read a disc as the VLP830 did
with `numerical_aperture: 0.386` (listed in `allow_out_of_tolerance`) and
the `bbc_vlp830` profile; the remaining electronic loss is not modelled.

**Against Bouwhuis et al. (1985)**
([secondary sources](secondary-sources.md#bouwhuis-et-al-principles-of-optical-disc-systems-1985);
`scripts/compare_bouwhuis.py`). The model's linear transfer equals an
independent implementation of the book's Hopkins integral (eqs. 2.41,
2.42, 2.47, 2.48) within 0.01 dB, and its defocus and tilt terms match
eqs. 2.56 and 2.61 (W₂₀ per µm of focus error smaller by n, as the
substrate requires; W₃₁ within 1 %). Two sets of the book's figures are
not reproduced:

- **Frequency response, Figs. 2.22–2.29.** The book's unaberrated curve
  (σ = 1.5, NA 0.40) is 1 dB above the weak-structure transfer at
  600 cycles/mm and 3–4 dB below it near 1130 cycles/mm; it varies by only
  0.24 dB rms between the four figures that show it. The book does not give
  the pit geometry behind these curves. The phase-pit model's fundamental
  comes closest with 0.4 µm pits at 40 % duty and aligned neighbours,
  0.65 dB rms, against 1.16 dB for the weak-structure transfer; neither
  places Fig. 2.24's two defocus nulls (book 437 and 793 cycles/mm; linear
  420 and 892, phase pits 328 and 796).
- **Vector modulation of LaserVision pits, Fig. 3.28** (NA 0.45, 45°
  walls, 60 % duty, Q = 1.67 µm). With the book's geometry the phase-pit
  model matches the vector curves for 525 nm pits 210 nm long (0.58–0.60
  against 0.58), but gives about 0.9 for 625 nm pits where the vector
  results give 0.5–0.7. The model's modulation rises with pit width and the
  vector results' falls.
- **Crosstalk, pp. 49–52, Figs. 2.32 (a) and 2.34.** The book gives about
  −29 dB (±1 dB as read) at 1.67 µm pitch with a 0.2 µm tracking offset and
  a comatic spot at NA 0.40, from a five-track model. The phase-pit model,
  each track read alone at its offset, with 0.6 µm pits of depth λ/(4n) and
  45° walls (presumed: the book does not give them), Fig. 2.29's coma
  (W₃₁ = 0.2, as a radial tilt) and defocus (W₂₀ = 1/8), gives −40.1 dB
  without the coma, −33.9 dB with it on the worse side and −73.1 dB on the
  other: at best 4.9 dB less crosstalk than the book. Fig. 2.34 (crosstalk
  against pitch, 1° disc tilt, 8.6 and 9.5 m/s) is not reproduced either:
  the residuals are 14–37 dB rms, with the presumed frequencies, offset and
  tilt direction. The spot's other Fig. 2.29 aberrations, the pits and the
  bilinear term between tracks of different frequency are not in the
  comparison, so the book's −29 dB is not reproduced and not yet explained.

**Against the Philips papers of 1976–1979**
([secondary sources](secondary-sources.md#philips-papers-on-the-optical-video-disc-19741979);
`scripts/compare_vlp_papers.py`, whose phase-pit readout is independent of
ld-creator's, agrees with `rf_analysis.phase_pit_train` to 10⁻¹⁰, and takes
any duty cycle and tracks of different pit frequency). Figure values are
read by eye.

- **Hopkins Fig. 13**, calculated signal against tracking error (NA 0.45,
  1.67 µm pitch): reproduced within 0.0035 rms of the on-track signal at
  the reference pupil filling (σ = 1.46) and 0.0026 at σ = 2.5. The figure
  does not state its pit period; 1.2 µm fits both.
- **Hopkins Fig. 14**, f₀ ± f₁ against the pit duty cycle: within 0.015 of
  the carrier from 0.45 to 0.62. Below that the model departs: the products
  vanish near a duty cycle of 0.34, against the paper's 0.38.
- **Bouwhuis & Braat Fig. 3**, the signal's roll-off, which their
  measurements "virtually coincide with": the linear transfer is 0.024 rms
  high in relative modulation, phase pits of 0.4–0.6 µm 0.044–0.058.
- **Bögels Fig. 12**, the measured roll-off at three diameters: the model
  is high at all three, by 0.06–0.09 on average for the linear transfer and
  0.08–0.13 for phase pits. The reference optics lose less than his player.
- **Bögels Fig. 17**, measured crosstalk: not reproduced. At 1.667 µm he
  reads −39.4 dB in focus, falling smoothly with pitch and rising about
  3 dB per µm of defocus. On track and in focus the model gives each
  neighbour −45 to −79 dB for 0.4–0.6 µm pits (55 and 145 mm), and is not
  monotonic in either. A tracking offset brings it within reach: 0.5 µm
  pits at 55 mm give −45 dB at 0.1 µm and −40 dB at 0.2 µm; 0.8 µm
  pits, the VLP prototype's, give −38 dB at 55 mm on track. The paper does
  not state the offset, the radius, the pit width, or whether it counts one
  neighbour or both (6 dB if they are in phase).
- **Bögels Fig. 14**, measured disc noise: see
  [S9](s09-disc-replicator.md#open-items).

**A pit length bias as the cause of the weak replica** (outliers P8). Velzel
derives the replica from the readout, and says a band such as it can be
made zero "by carefully monitoring the average duty cycle in the writing
process"; Bouwhuis & Braat say the readout's part of the intermodulation
"can be largely canceled by precorrecting during recording". A bias that
shortens every pit by the same length makes the duty cycle rise towards ½
as the pits lengthen, which opposes the mean's fall with frequency. The
script fits one constant bias per capture to the measured replica gain
(45° walls at λ/(4n), reference optics; captures with a coherence of 0.05
or more at three radii):

| Capture | Radii | 0.4 µm: bias, rms | 0.5 µm: bias, rms | 0.6 µm: bias, rms | rms without bias, 0.4 / 0.5 / 0.6 µm |
|---|---|---|---|---|---|
| GGV1069, LD-V4300D 2019 | 9 | −94 nm, 2.1 dB | −140 nm, 0.6 dB | −180 nm, 1.6 dB | 5.8 / 8.4 / 10.7 dB |
| GGV1069, LD-V4400 | 8 | −88 nm, 1.2 dB | −144 nm, 0.4 dB | −196 nm, 1.8 dB | 5.2 / 7.9 / 10.4 dB |
| GGV1069, CLD-V2800 | 9 | −80 nm, 1.4 dB | −134 nm, 1.7 dB | −182 nm, 3.5 dB | 4.9 / 7.6 / 10.1 dB |
| Dragon's Lair DS1 | 3 | −80 nm, 1.0 dB | −130 nm, 0.7 dB | −172 nm, 2.8 dB | 5.3 / 7.9 / 10.4 dB |

With 0.5 µm pits, half-depth width of the masters Dil & Wesdorp measured,
one number per disc gives both the level and the slope against radius that
no pit width gives.

This is a candidate, not a finding:

- the bias is fitted, and no source gives a disc's;
- −140 nm is a duty cycle of 0.39 at 55 mm, at the edge of the accepted
  40–60 % and beyond Bögels's typical 55:45, while US 4,456,914's recorder
  servos the duty cycle to 50 %;
- it does not explain Computer Graphics Special, whose replica has the
  opposite sign at all three radii (5–15 dB rms at best), or the LD-V1000's
  +54° phase.

It can be tested without new sources. A cut at an `exposure_threshold` near
0.6 with 0.5 µm phase pits carries about this bias, so its RF can be
compared with GGV1069's in replica, chroma and carrier level together; and
on captures the products at f_c ± f_I give the duty cycle separately.

**Bound on the scalar approximation** (validation plan Task 2.5;
`scripts/rcwa_grating.py`). The method is an independent rigorous
coupled-wave analysis of 1-D lamellar gratings: Moharam et al. 1995, with
the Lalanne–Morris/Li factorisation for TM. It reproduces the metal-grating
benchmark of Song & Lu (zeroth TM order 0.848484) to 9·10⁻⁶ after
extrapolation.

The geometry is read through the substrate onto aluminium (Rakić 1995),
with the pits as metal bumps with vertical walls. The script gives the
reflected orders of two gratings, referred to the land plane with
land = 1:

- the cross-track grating of tracks (1.67 µm);
- the along-track grating (1.1–2.0 µm, 50 % duty).

Against the scalar mask this model assumes:

- the cross-track first orders are up to 1.5 dB stronger in TE;
- the zeroth orders move by up to 0.1;
- the 50 % along-track grating has a second order of 0.06–0.40, which the
  scalar mask does not.

These orders are carried through the pupil-overlap readout: NA 0.40,
rim 0.23, aligned neighbours, normal-incidence orders, 2-D orders built
separably from the two gratings, unpolarised. The bound is:

| λ (nm) | Depth (nm) | 0.4 µm: fundamental (dB), mean slope | 0.5 µm | 0.6 µm | 0.8 µm |
|---|---|---|---|---|---|
| 632.8 | 103.74 | −0.9 to −0.2, +61 % | −1.4 to −0.4, +42 % | −2.2 to −0.8, +29 % | −3.6 to −0.9, +8 % |
| 632.8 | 120 | −0.3 to +0.3, +76 % | −0.7 to +0.1, +55 % | −1.2 to −0.1, +40 % | −2.7 to −0.4, +17 % |
| 780 | 103.74 | −1.1 to −0.2, +87 % | −1.4 to −0.4, +56 % | −1.6 to −0.3, +41 % | −3.1 to −0.7, +28 % |
| 780 | 120 | −0.7 to +0.1, +96 % | −1.1 to −0.1, +60 % | −1.4 to −0.1, +42 % | −2.7 to −0.4, +25 % |

The fundamental is rigorous over scalar, across 500–909 cycles/mm. The
slope is the change in d(mean)/d(frequency); the rigorous one is
steeper.

The rigorous fundamental falls with pit width where the scalar one does
not, which is the direction of Bouwhuis Fig. 3.28. The bound exceeds the
plan's thresholds:

- 1 dB in the fundamental, for 0.5–0.8 µm pits;
- 20 % in the mean's slope, for 0.4–0.6 µm pits, and for 0.8 µm at
  780 nm.

It was put to the user before Phase 3 measures U8, as the plan requires.
The user accepted the scalar model with this bound recorded. Results that
depend on the phase-pit readout carry the bound as their model
uncertainty.

The bound is itself approximate:

- the orders change by up to 2.8 dB between normal and pupil-edge
  incidence;
- the 2-D orders are separable;
- the walls are vertical;
- reading the relief as grooves instead of bumps reverses the
  fundamental's sign.

A crossed-grating calculation integrated over the pupil would remove those.

**Against a real capture.** Through the IEC chain without compensation,
0.5–0.6 µm phase pits at 55 mm reproduce the burst, VIRS chroma and the 2
and 3.58 MHz multiburst of the GGV1069 captures within about 0.3 dB, where
the ideal disc carried 0.5–0.8 dB more chroma
([metrics](../ntsc-round-trip-metrics.md), "Phase-pit readout").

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
| `S11.model` | `phase_pit` with S9 pit geometry, `linear` without (decided with the user); `linear` selectable with geometry |
| `S11.phase_pit_walls` | separable complex contrast; the walls' even part e_s neglected (declared; bound by brute force) |
| `S11.phase_pit_grid` | f_m = m/Per, \|m\| ≤ 80, Per = 40·λ/NA (declared) |
| `S11.phase_pit_quadrature` | pupil cut at every grid frequency, 6 × 24 points per panel; chord 32 points; Q at 1/512 NA/λ (declared) |
| `S11.phase_pit_modes` | λ_j ≥ 1e-4·λ₁; a track's part dropped below 1e-10·λ₁ (declared) |
| `S11.phase_pit_train` | periodic-train response: pupil cut at ±1 and every m·ν ± 1, breaks within 1e-12 NA/λ merged, 16 × 64 points per panel, extremes from 4096 points (declared) |
| `S11.vlp830_equivalent_optics` | NA_eff 0.386 with +4.5 dB at 17 MHz (0.4 µm phase pits; 0.379–0.386 over the models), fitted to BBC RD 1986/01 Fig. 6 (calibrated) |
| `S11.phase_pit_rendering` | window 5.0 µm flat, raised cosine to 10.0 µm; tables at Per/8192, Boole's rule on 4 sub-steps (declared) |
| `S11.retained_edges` | edges from the lowest arc length read again, 24 bytes each; at most 4 GB at the edge-rate bound 2·(f_blank + Δf) (declared) |
| `S11.tracking_nodes` | cross-track offset nodes every p/32 from the static offset, focus nodes every 0.25 µm; photocurrents blended linearly between two nodes; tracks j − 1, j, j + 1 about the nearest (declared) |
| `S11.focus_limit` | min(10 µm, 2p/tan(asin(NA/n))), n = 1.525; beyond it no signal, the mean level (declared) |

## Assumptions and approximations

- **Linear model** (without pit geometry, or `model: linear`). Pit edges
  add linearly. Against the phase-pit model it misses the bilinear term:
  for pits much narrower than the spot it is the phase-pit model with its
  contrast m in place of 4m, and the bilinear term grows in proportion to
  the width ("Phase-pit readout", small-signal limit). For 0.4–0.8 µm pits
  it gives an HFMI 2.6 to 1.5 times too small, a mean that does not change
  with the pit frequency, and no even harmonics.
- **Phase-pit model.** Scalar diffraction: at NA 0.40 the pupil's
  directions stay within 23.6° of the axis. The walls' even part is
  neglected and the corners taken as separable (error bounded by the
  brute-force simulation, "Phase-pit readout"); the modes left out move
  the slowly varying level by up to 2e-4 (one track) and 4e-4 (three
  tracks), and the harmonics by under 1e-4.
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
  known error of the ideal readout; the width is itself unsourced (S9).
  With S9 geometry, "Pit cross-section" and the phase-pit model replace
  the stripes.
- **Kernel window and far field.** Error 1.1e-4 in the transfer function
  above 110 cycles/mm, and at most 3.05e-3 (−0.026 dB at DC) below it,
  where the EFM and subcarriers' slice-level content lies (Rendering).
- **Focus and tilt.** At the ideal setting the disc is at the Figure 1a
  design point, in focus and untilted. With S10's focus error and tilt the
  spot is aberrated as in "Aberrations". The objective is ideal for the
  nominal substrate; its own aberrations and the substrate's tolerance are
  not modelled.
- **Adjacent tracks.** Blank at the ideal setting. With
  `adjacent_tracks: recorded`, the neighbouring revolutions are read
  through the offset transfer (linear model) or as one phase object with
  the followed track (phase-pit model); only the two nearest neighbours are
  read. The next ones, at 2p, are at least 12 dB below the nearest at 55 mm
  (−63 dB at 1.4 µm) and below −86 dB at 145 mm in the table's cases. The
  measured LaserVision crosstalk is not known (open items).
- **No noise** at the ideal setting. The disc's surface noise is rendered
  here when S9 sets it, through the linear transfer and added to the
  photocurrent with either model; detector noise is added in S12.
- The edge-response table's interpolation error is below 10⁻¹⁰ per edge,
  so below 10⁻⁸ in `i` (Rendering).
- **The record's ends** are padded with the pattern's mean (Rendering).
- **Loss of tracking** ("Loss of tracking"). Off the track the readout
  reads the three tracks about the nearest, and blends the photocurrents
  of nodes p/32 apart; beyond the focus limit it gives the mean level
  alone. The defocused spot's reach beyond the tracks read, and any
  signal beyond the limit, are not modelled.
- **Disc defects** ("Disc defects"). Across the track the spot sees a
  defect only through the lines the model reads: the followed track, and
  the neighbours with `adjacent_tracks: recorded`. A defect that passes
  within the spot's reach of a line without crossing its centre line
  dims nothing, and one that crosses it dims the whole line-spread
  across the track. The error is largest for spots narrower than the
  spot itself (under 1 µm across); the captures' spots are 2–7 µm long
  and 70 % of them on one track (S9). The edge response is the in-focus
  one, whatever S10's focus and tilt, and a defocused edge neglects the
  spot's spread beside the footprint. Between lines, the √(g₀·g_k) rule
  is declared.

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
| `model` | string | `phase_pit` with `disc_replicator.pit_width_um`, `linear` without | `linear`, `phase_pit` (needs `disc_replicator.pit_width_um`) | — |

The wavelength is fixed at 632.8 nm (§11.1.1 gives no tolerance). The focus
error and tilt are `playback_mechanics` keys (S10); the pit geometry is in
`disc_replicator` (S9), and with it the pit contrast follows from the depth
instead of `hfmi`. The resolved project records the model in use.

## Ideal setting

IEC §11 reference optics, m = 1, adjacent tracks blank, no noise, pits as
stripes and so the linear model. A run with neither crosstalk nor surface
noise is rendered by `LinearOpticalReadout`, so the ideal disc's RF does
not depend on those settings' code. With pit geometry the phase-pit model
(`PhasePitOpticalReadout`) renders it, crosstalk and noise included.

## Verification

`tests/unit/test_readout_transfer.cpp` and
`tests/unit/test_optical_readout.cpp`: the computed H matches the
uniform-pupil closed form; the kernel's transfer matches H within 1.1e-4
from 110 cycles/mm, and within its missing mass (3.05e-3) below it, under
1.2e-3 from 5 cycles/mm; the LSF is non-negative; the table matches direct
integration within 1e-10; constant-frequency pit trains at 500, 802 and
1000 pits/mm give the predicted fundamental, `(2/π)·m·H`, within 1.1e-4 and
the mean level 1 − m/2; at 802 pits/mm the peak-to-peak is the HFMI,
inside Figure 18; the output does not depend on block size; and the
finite-width bound above. The spot diameter and ring level were computed
for this note (Pupil).

**Invariants** (`tests/unit/test_readout_invariants.cpp`, validation plan
Task 2.2). Both models are rendered on 100 seeded pit patterns per case.
Half are FM with the audio subcarriers, and half add EFM, which swings the
duty from 19 % to 81 %. The cases are the round trip's 0.5 and 0.6 µm pits
at λ/(4n), the stripes, the register's range edges (NA 0.39–0.41, rim
0.22–0.24, 0.4–0.8 µm pits, 30–65° walls, 86–120 nm deep, CAV 55 and
145 mm), and 1.3 µm of focus error with 10 mrad of tangential tilt and a
0.5 µm tracking offset.

- The photocurrent stays in [0, 1].
- Shifting the pits and the spot together shifts the output, to 10⁻¹⁴.
- Reversing the track reverses the output, to 3·10⁻¹⁴. Tangential tilt is
  the exception: its coma breaks the symmetry by 0.1–0.25.
- Doubling the speed reads every second sample, exactly.
- Halving every length (pits, walls, λ/NA) with the speed gives the
  phase-pit RF bit for bit. The linear model gives it within half the
  change in the kernel's missing mass plus 2.2·10⁻⁴: 5.1·10⁻⁴ for stripes
  with EFM, the slow-content error bounded under "Below 110 cycles/mm".
- i − 1 falls as φ² and as the width w in both models.
- The phase-pit model's term linear in the pattern, the part odd in
  c = e^{iφ} − 1, is the linear model with contrast 4m (m = (1 − cos φ)/2),
  within 1.1·10⁻⁴, the two kernel windows' error. The rest, |c|²·Σ|ℓ⋆a|²,
  is never negative and falls in proportion to w.
- A pit as wide as every track (an infinite stripe at φ = π) gives a
  photocurrent even in the pattern: no odd signal and no fundamental for a
  50 % train. A 5 µm pit leaves 6 % of odd signal, falling as 1/w.
- Small steps in NA, rim intensity, width and φ change the output in
  proportion: halving the step halves the change, to within 0.24–0.52.

**Bessel null after the disc** (validation plan Task 2.1; S5 and S7 notes,
Verification). The linear readout multiplies the line at f_b + n·f_m by
H((f_b + n·f_m)/v), so the carrier's null stays a null and each sideband
moves by H's tilt across the band. For the 245.45 kHz tone of the S5
check, relative to the carrier:

| n | −4 | −3 | −2 | −1 | +1 | +2 | +3 | +4 |
|---|----|----|----|----|----|----|----|----|
| CAV 55 mm (dB) | +2.93 | +2.25 | +1.54 | +0.79 | −0.83 | −1.70 | −2.62 | −3.60 |
| CAV 145 mm (dB) | +0.41 | +0.31 | +0.21 | +0.11 | −0.11 | −0.22 | −0.34 | −0.45 |

`tests/unit/test_carrier_bessel_null.cpp` renders S7's edges at the null
through the linear readout at both speeds (27 tone periods are exactly
8800 samples at Fr, so each line is an exact DFT bin): the carrier stays at
−194 dBc, as after S7, and J₂–J₄ times this tilt, scaled from J₁, agree
within 3·10⁻⁶ dB (55 mm) and 2.5·10⁻⁵ dB (145 mm). No departure beyond the
documented MTF.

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

**Phase-pit readout** (`tests/unit/test_phase_pit_readout.cpp`,
`tests/unit/test_hermitian_eigen.cpp`):

- The complex wall contrast, cross-track spectrum and wall transfer reduce
  to the linear model's at the optimum depth (real parts) and with
  vertical walls; Q's slope is its derivative.
- The linear part of the spectra is the conjugate of
  `ReadoutTransferModel` within 1e-6, in focus and with focus error and
  both tilts, on the followed track and at offsets of ∓p and p + 0.1 µm.
- The modes kept decrease, all above 1e-4·λ₁, 8–24 of them.
- Rendered pit trains match `PhasePitPeriodicResponse` (harmonics within
  1e-4, mean within 2e-4), and with both neighbours the crosstalk within
  1.4 % and the mean within 3 × 10⁻⁴ ("Phase-pit readout", accuracy).
- Plan Task 10.1 acceptance: the small-signal limit; the departure halves
  with the width.
- The predicted HFMI lies inside Figure 18 for 0.4–0.8 µm.
- The output does not depend on the block size or the thread count, bit
  for bit.
- The eigen-decomposition and the pivoted Cholesky factor rebuild their
  matrices within 1e-13.

**Independent check** (`scripts/verify_stages.py`). One frame at CAV 55 mm
with 0.4 µm and with 0.8 µm pits, and one at 145 mm with 0.4 µm pits (45°
walls, optimum depth), read by the phase-pit model. In each constant-level
window the photocurrent's mean and first three harmonics are compared with
`rf_analysis.phase_pit_train`, written separately from this note's
equations: it cuts the pupil at ±1 and at every m·ν ± 1, integrates each
panel with 24 × 96 points and the chord with 64, and builds Q from its
closed-form floor. It reproduces `PhasePitPeriodicResponse` to the digits
of the tables above. At sync tip, blanking and white the harmonics agree
within 3.0·10⁻⁵ and the mean within 1.3·10⁻⁴ (the 0.8 µm pits; 4·10⁻⁵ with
0.4 µm), against bounds of 1e-4 and 2e-4; at 145 mm the second and third
harmonics (0.051 and 0.029 at blanking) agree to the last digit. The
brute-force
simulation `rf_analysis.phase_pit_train_brute`, which does not use the
bilinear form at all, bounds the walls' approximation ("Phase-pit
readout"). The round trips through ld-decode are in the
[metrics document](../ntsc-round-trip-metrics.md), "Phase-pit readout".

Disc defects (`tests/unit/test_defect_readout.cpp`):

- A spot keeps 1 − δ over its chord and 1 − δ/2 at its ends; a defocused
  edge takes 1.374·ρ_f from 10 % to 90 %; overlapping defects multiply;
  a modulation loss has no reflectivity loss.
- A placed defect is read at the playback time where the impaired spot
  trajectory meets it, under eccentricity and time-base error, on both
  standards.
- The multi-track sample is g times the clean one where every line is
  covered; the phase-pit sample likewise, and the same on one thread and
  four. Without a defect map every renderer is unchanged (a null factor).

**Independent check** (`scripts/defect_checks.py`): the RF carrier
envelope of a run with defects over that of the same run without them,
against the truth and the keys (S9 note, "Verification", with the
results on both standards). Within 0.011 (NTSC) and 0.020 (PAL) the
plateaus are 1 − δ. The defocused edges are within 1.8 % of 2·u₉₀·ρ_f/v,
and the ratio stays at 1 outside every reach.

**Playback events** (`tests/unit/test_readout_jumps.cpp`): the edge-sum
and multi-track renderers, read along a trajectory that jumps back and
then forward, give in each segment the samples of a forward read of that
segment's arc lengths, for any block size and with or without the read
margin: an edge read again after a jump back is read again, and the
window is found again after each jump. No test reads the phase-pit
renderer across a jump. The RF across jumps is checked independently by
`scripts/playback_checks.py` (S10 note, "Playback events").

**Loss of tracking** (`tests/unit/test_tracking_readout.cpp`): the node
grid in residual and focus, the focus limit, the three tracks read about
the nearest one; with identical kernels at every node the blended read
equals the static read; with different kernels it lies between them; the
output is the same on 1 and 4 threads; for the linear and phase-pit
models.

`scripts/verify_stages.py` (`playback_checks.py`) renders static offsets
of 0, p/8, 8.5p/32, 3p/8, 14.5p/32 and p/2 (CAV 55 mm, 0.8 µm pits, 45°
walls, recorded neighbours) and a two-frame crossing of one track, on each
standard, and checks:

- the carrier power from 3 MHz to 12.5 MHz or 0.95 of the optical cut-off,
  whichever is lower (12.44 MHz NTSC, 10.38 MHz PAL), against the
  prediction from the on-track spectra and the cross-track response,
  within 0.2 dB:

  | Offset | NTSC predicted | NTSC measured | PAL predicted | PAL measured |
  |---|---|---|---|---|
  | 0 | 0.00 dB | 0.00 dB | 0.00 dB | 0.00 dB |
  | p/8 | −0.82 dB | −0.82 dB | −0.79 dB | −0.79 dB |
  | 8.5p/32 | −3.78 dB | −3.78 dB | −3.66 dB | −3.66 dB |
  | 3p/8 | −7.73 dB | −7.70 dB | −7.46 dB | −7.43 dB |
  | 14.5p/32 | −10.91 dB | −10.83 dB | −10.46 dB | −10.34 dB |
  | p/2 | −11.73 dB | −11.64 dB | −11.22 dB | −11.08 dB |

- the crossing, at the sample where its offset equals each static run's,
  against that run over ±0.25 µs: at the nodes (0, p/8, 3p/8, p/2) within
  10⁻³ (largest 4.1·10⁻⁴ NTSC, 3.2·10⁻⁴ PAL); midway between nodes
  within twice the predicted blend error, 7.5·10⁻⁴ and 3.5·10⁻³ against
  predicted 9·10⁻⁴ and 5.7·10⁻³ (NTSC; PAL 8.0·10⁻⁴ and 3.7·10⁻³ against
  8.9·10⁻⁴ and 5.6·10⁻³) in the carrier; the mean level is off by the
  predicted 2.9·10⁻⁴ and 5.6·10⁻³, to two figures. At p/2 only the half
  before the centre is compared: there the crossing's nearest track
  changes, and it reads tracks 0, +1 and +2 where the static read keeps
  −1, 0 and +1. Across that change the read differs by the track
  1.5 pitches away, 3.8·10⁻³ of the carrier on PAL and 7.7·10⁻⁴ on NTSC,
  which the three-track read leaves out.

## Diagnostic tap

`optical_readout`: D8 as `float64` at Fr with a descriptor. With crosstalk,
surface noise or disc defects it carries them.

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
  at the same normalised frequency. Hopkins (1979) confirms it directly: his
  incident pupil carries the Gaussian amplitude (eqs 3.1, 3.4) and his
  detector integral adds no second weighting (eqs 3.15, 5.31). The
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
- **Resolved: the Figure 18 band.** The linear model cannot represent the
  upper part of the band, and with S9 pit geometry it predicts an HFMI
  below the band for pits narrower than about 0.69 µm. The phase-pit
  model, the default with pit geometry, puts every production width near
  the band's midpoint ("Phase-pit readout").
- The objective's own aberrations, and a substrate thickness or index away
  from the Figure 1a design point (spherical aberration), are not
  modelled.
- LaserVision crosstalk against tracking offset, in CAV and CLV. Bögels
  (1976) measured it against pitch and defocus, −39.4 dB at 1.667 µm in
  focus, without stating the conditions, and the model does not reproduce
  it on track ("Calibration against measured data"). Velzel's (1978) is a
  calculation. The linear model's crosstalk depends on
  the pit width, which S9 leaves unsourced. Real CLV captures bound it
  below −46.2 dB per neighbour at 100 mm and −45.3 dB at 111 mm without
  detecting it, so the model's −45 to −58 dB is not refuted
  ([metrics](../ntsc-round-trip-metrics.md#readout-outliers-on-real-discs-outliers-plan-phase-4)); CAV still runs cannot measure it with a per-line
  regression, because the time-base wander between two reads of a track
  sets a −14 to −18 dB floor.
- **Resolved: crosstalk in the phase-pit model.** The neighbours are read
  as one phase object with the followed track (decided with the user).
- The surface noise is added through the linear transfer with either
  model (decided with the user). Read as a phase roughness through the
  phase-pit model it would depend on the pits.
- **Measured: real discs carry the video replica, weaker than the model.**
  The phase-pit model's falling mean puts a replica below the carrier
  ("Phase-pit readout"), −24 dB at 0.4 µm and −15 dB at 0.8 µm in 0–1 MHz.
  On GGV1069 it is coherent, with the model's sign, 2.8–12.6 dB below
  0.4 µm pits, and falls with radius at a fifth to a half of the model's
  rate; the RCWA bound moves it the other way ([metrics](../ntsc-round-trip-metrics.md#readout-outliers-on-real-discs-outliers-plan-phase-4)). So the
  scalar model with these pit shapes overstates it. Which part of the pit
  shape (walls, depth transfer) or of the readout makes the difference is
  open (outliers plan P8). A pit length bias set by the recorder is a
  further candidate, and the only one that gives GGV1069's slope against
  radius as well as its level ("Calibration against measured data").
- **Measured: real players' readout.** Through the IEC chain, GGV1069's
  chroma against radius fits an NA_eff of 0.43–0.45 with a symmetric gain
  of +0.6 to +1.5 dB at ±3.58 MHz from the carrier, per player, within
  0.23–0.28 dB rms held out (`S11.player_readout_fit`). The reference
  optics leave up to 1.9 dB, and `S11.vlp830_equivalent_optics` 0.67–0.87 dB
  rms. More FM deviation is excluded (0.0–0.17 dB), and a pit width falling
  with radius does not help. The gain is not implemented, and whether it
  is the readout's or the player's RF path is not separated.
- The scalar phase-pit model departs from Bouwhuis et al.'s vector results
  for wide LaserVision pits (Fig. 3.28: about 0.9 against 0.5–0.7 at
  625 nm), though the book says scalar theory "may also be applied" there
  ("Calibration against measured data"). The RCWA bound ("Bound on the
  scalar approximation") puts the departure at up to 3.6 dB in the
  fundamental and +8 to +96 % in the slope of the mean, falling with pit
  width as Fig. 3.28 does. That exceeds the validation plan's thresholds.
  The user accepted the scalar model with the bound recorded; a
  crossed-grating calculation over the pupil would tighten it.
- The book's frequency-response curves (Figs. 2.22–2.29) are not
  reproduced by either model; the pit geometry they were computed for is not
  stated ("Calibration against measured data").
- The walls' even part, neglected, raises the mean by up to 0.013 of land
  at 802 pits/mm ("Phase-pit readout"); a non-separable wall model would
  remove that error.
- **Settled: the full readout against the derivation** (outliers P5;
  [HLD open-points plan](../hld-open-points-plan.md) Task 5.2). On the
  8.10 MHz ideal disc at 55 mm, D8 is the linear H times the exact pit
  train within 0.1 % and 0.00° from 0.5 to 12.75 MHz (H 0.0048), so the
  readout has no fault near the cut-off. With the reference demodulator
  dividing by S13's filter, the derivation predicts its C1 for four pit
  geometries within 0.15 % and their delay within 1.7 ns, and the tilts'
  C1 within 0.03 %.
- **The tilt's chroma–luma delay** (outliers P6). The model RF carries
  the derivation's delay: ld-decode reads +29.2 ns at 10 mrad tangential,
  the derivation's periodic line +29.4 ns. The reference demodulator's
  frame decode reads 9.5 ns more on the same edges; that departure is the
  reference's, and its next step is a frame-length RF of one repeated line.
  It was measured on the demodulator's Python implementation; the C++
  `reference-demod` that replaced it has not been measured on these runs.

## PAL (IEC 60856)

Implemented ([PAL plan](../pal-parity-plan.md) Task 3.4); the readout
invariant tests (passivity, shift, reversal and speed) run on PAL pit
patterns as well as NTSC's, for both models. The kernel window's
110 cycles/mm is 2.5 MHz at PAL's outer CAV speed (22.78 m/s), so the
sync-tip carrier's lower chroma sideband (6.757 − 4.434 = 2.32 MHz) reaches
102 cycles/mm at 145 mm. It lies in the region below 110 cycles/mm, where
the transfer is within 3.05 × 10⁻³ of H (−0.026 dB at most), as the
subcarriers and EFM do on NTSC. IEC 60856's playback measurement system is IEC 60857's, value by value, so
the pupil, H, the kernels, the aberrations, the pit cross-section, the
crosstalk transfer, the phase-pit model and the HFMI are unchanged: all
are functions of the optics and of spatial frequency. What changes is
where the PAL carrier sits in spatial frequency: 7.1 MHz read at
8.4–23.6 m/s.

### Physical process

As NTSC.

### Sources

| Item | IEC 60857 (NTSC) | IEC 60856 (PAL) |
|------|------------------|-----------------|
| §11.1.1 wavelength | 632.8 nm | same |
| §11.1.2 numerical aperture (Amendment 2 wording) | 0.40 ± 0.01 | same |
| §11.1.3 readout beam | circular, Gaussian, rim 23 ± 1 % | same |
| §11.1.4 first ring | < 2 % | same |
| §11.2 measuring set-up | one photodiode, adequate bandwidth | same |
| §11.3.1 tilt | ≤ 10 mrad | same |
| §11.3.2 depth of focus | CAV ±1.3 to ±2.5 µm; CLV ±1.3 µm | same |
| §12.1.1, §12.1.2 RMI, RRI | Figures 14–16 | Figures 15–17 (not transcribed; S9 open items) |
| §12.1.3.1 RNR | ≤ −28 dB, 2.2–100 kHz, servo 1.5 kHz | same |
| §12.2.1 dropouts | ≤ 100 µs, V₃/V₁ ≤ 0.1 (Figure 17) | same (Figure 18) |
| §12.2.2 video SNR | ≥ 30 dB unweighted at blanking | same |
| §12.3.1 HFMI | (V₂ − V₃)/V₁, Figure 17; limits Figure 18 | Figure 18; limits Figure 19 |
| HFMI limits (Amendment 2 replacement) | 802 ± 26 pits/mm; drawing IEC 432/97 | same drawing, same limits |
| Amendment 1 §12.1.4 push-pull RD signal | 780 ± 10 nm, circular polarisation, NA 0.50 ± 0.01, rim > 50 %, Maréchal; t = 1.8 µs low-pass; magnitude 0.04–0.11 at 0.1 µm, ±15 % per revolution; noise ≤ 0.03 µm, 2.2–100 kHz, servo 1.5 kHz; Figures 20, 21 | same values; Figures 21, 22 |

- BBC RD 1986/01 Fig. 6 ("Calibration against measured data"): its disc
  was mastered at 1500 r.p.m., 25 rev/s, and read on a VLP830, a PAL
  player (S12). `S11.vlp830_equivalent_optics` is therefore a
  measurement at PAL rotation, used unchanged.

### Model and equations

**Temporal cut-off** `fc·v`, fc = 1264.2 cycles/mm:

| Case | v | Cut-off |
|------|---|---------|
| CAV, 55 mm | 8.639 m/s | 10.92 MHz |
| CAV, 145 mm | 22.777 m/s | 28.79 MHz |
| CLV | 8.4–9.5 m/s | 10.62–12.01 MHz |

The PAL pre-emphasised excursion reaches 12.36 MHz (S2), beyond the
cut-off on every CLV disc and at CAV radii below 62.2 mm. The sync tip to
white at 55 mm spans 782.1–914.4 cycles/mm (NTSC 733.8–897.9).

**Readout rate.** The largest PAL speed is CAV at 150 mm, 23.56 m/s, so D8
is band-limited to 29.79 MHz, below the 40 MHz Nyquist frequency of
Fr = 80 MHz. Fr is kept: 3 200 000 samples per PAL frame, Fr/Fm =
1 600 000/2 128 137 ([S2](s02-video-rate-converter.md#pal-iec-60856)).

**One chroma sideband at the inner radii.** A video component at f_m is
read on both sidebands only while `f_c + f_m < fc·v`. At blanking that is
f_m < 3.82 MHz at CAV 55 mm and < 3.52 MHz at CLV 8.4 m/s. The upper
sideband of the 4.43 MHz chroma, 7.1 + 4.434 = 11.53 MHz, is beyond the
cut-off at CAV radii below 58.08 mm and on CLV below 9.12 m/s (on white,
7.9 MHz: below 62.11 mm and 9.76 m/s). There chroma is read on its lower
sideband alone, and the narrow-band gain `(a + b)/2` is `a/2`. On NTSC the
3.58 MHz chroma's upper sideband, 11.68 MHz, is inside the 13.09 MHz
cut-off at 55 mm. Estimated demodulated gain on the ideal disc (blanking
carrier, IEC 60856 Figure 8 multiburst frequencies, and 4.43 MHz):

| f (MHz) | CAV 55 mm | CAV 144.99 mm | CLV 8.4 m/s |
|---------|-----------|---------------|-------------|
| 0.5 | +0.12 dB | −0.00 dB | +0.15 dB |
| 1.3 | +0.80 dB | −0.02 dB | — |
| 2.3 | +2.20 dB | −0.07 dB | — |
| 4.2 | +5.33 dB | −0.23 dB | — |
| 4.43 | +5.68 dB | −0.26 dB | +6.46 dB |
| 4.8 | +6.17 dB | −0.30 dB | — |
| 5.8 | +7.26 dB | −0.44 dB | — |

(NTSC: +2.7 dB at 3.58 MHz on 8.1 MHz at 55 mm.) At 55 mm the 4.43 MHz
gain is +8.24 dB on white and +4.73 dB on the sync tip. The estimate is
for small modulation index; with one sideband it holds within 0.07 dB on
the ideal disc's multiburst at 55 mm (Verification; open items).

**Aberrations** at the IEC limits, CAV 55 mm, the 7.1 MHz carrier, chroma
at 4.43 MHz (computed as on NTSC; the chroma–luma delay is the group delay
of `(b + ā)/2` at 4.43 MHz less that at 0.1 MHz):

| Case | H at 7.1 MHz | Demodulated change at 4.43 MHz | Chroma–luma delay |
|------|--------------|--------------------------------|-------------------|
| Focus ±1.3 µm | −0.41 dB | +0.17 dB | 0 |
| Focus 0.65 µm | −0.10 dB | +0.04 dB | 0 |
| Radial tilt 10 mrad | −0.15 dB | −0.01 dB | 0 |
| Tangential tilt 10 mrad | −0.30 dB | −0.13 dB | +23.9 ns |
| Tilt 7.07 + 7.07 mrad | −0.22 dB | −0.07 dB | +17.2 ns |

The same calculation gives the NTSC table's figures (+23.3 against
+23.2 ns). The tangential tilt advances the demodulated video as a whole by
45.6 ns (NTSC about 39 ns). Focus error raises the chroma here, where it
lowers it on NTSC: with the upper sideband cut off, the gain is the ratio
of H at 2.67 MHz to H at the carrier, and defocus lowers H more at the
carrier's higher spatial frequency.

**Crosstalk** at the PAL blanking carrier, 0.8 µm pits, 45° walls, optimum
depth (`|H(ν; p)/H(ν; 0)|`, linear model, as the NTSC table):

| Disc | ν (cycles/mm) | p = 1.4 µm | 1.6667 µm | 2.0 µm |
|------|---------------|-----------|-----------|--------|
| CAV 55 mm | 821.8 | −43.9 dB | −60.8 dB | −56.3 dB |
| CAV 145 mm | 311.7 | −50.9 dB | −52.8 dB | −75.6 dB |
| CLV 8.4 m/s | 845.2 | −42.8 dB | −69.7 dB | −53.3 dB |
| CLV 9.5 m/s | 747.4 | −48.0 dB | −55.4 dB | −72.4 dB |

(The same calculation gives NTSC's −46.0, −56.6 and −62.8 dB at
782 cycles/mm.) Not monotonic in pitch, as on NTSC. In CAV the neighbour
is one frame, 1/25 s, away (`x(t ± 1/25)`), so PAL crosstalk is again
line-locked; in CLV it slides.

**Kernel below 110 cycles/mm.** PAL's audio subcarriers are 683.59 and
1066.41 kHz (IEC 60856 §8), not NTSC's 2.3 and 2.8 MHz. Channel I lies
below 110 cycles/mm at every PAL speed (79.1 cycles/mm at CAV 55 mm,
30.0 at 145 mm), channel II from 9.69 m/s up (46.8 cycles/mm at 145 mm;
123.4 at CAV 55 mm). K − H, computed from the kernel's definition (the same calculation
gives the NTSC table's −0.026 dB and +0.0011 to +0.0014 dB):

| Band | CAV 55 mm (8.64 m/s) | CAV 145 mm (22.78 m/s) | CLV 8.4–9.5 m/s |
|------|----------------------|------------------------|-----------------|
| EFM 2–20 kHz | −0.026 to −0.018 dB | −0.026 to −0.023 dB | −0.026 to −0.018 dB |
| EFM 0.02–0.5 MHz | −0.018 to +0.009 dB | −0.023 to +0.009 dB | −0.019 to +0.009 dB |
| EFM 0.5–1.75 MHz | −0.003 to +0.001 dB | −0.004 to +0.009 dB | −0.004 to +0.001 dB |
| Subcarrier I, ±100 kHz | −0.001 to +0.001 dB | +0.003 to +0.008 dB | −0.003 to +0.001 dB |
| Subcarrier II, ±100 kHz | −0.000 dB | −0.004 to −0.001 dB | −0.000 to +0.001 dB |

Every entry is below a tenth of its threshold (±1 dB levels, ±0.5 dB EFM
passband), so the window is kept. On PAL the EFM and the analogue
subcarriers are never read together (IEC 60856 Amendment 2 §13.4).

**HFMI, pit cross-section, phase-pit readout, noise.** Unchanged: the HFMI
is defined at 802 pits/mm on both standards, and m = 1 gives 0.27142 inside
Figure 19's band. The phase-pit tables are in cycles/mm and cover the PAL
carrier's 782–914 cycles/mm at 55 mm and 297–347 cycles/mm at 145 mm.
The surface noise is S9's, with its reference unchanged.

### Parameters

All S11 rows are the same on both standards, with the IEC 60856 clause
and figure numbers above, except `S11.player_readout_fit`: NTSC's gain
term is centred on 8.1 MHz and scaled to 3.58 MHz from NTSC captures, and
PAL has its own row, `S11.player_readout_fit (PAL)`, centred on 7.1 MHz and
scaled to 4.43 MHz, fitted on GGV1011 (open items).

### Assumptions and approximations

As NTSC. The narrow-band demodulation estimate is for small modulation
index and two sidebands; with one sideband (PAL inner radii) it is an
estimate, checked within 0.07 dB on the ideal disc's multiburst at 55 mm
(Verification).

### Input/output contract

As NTSC: D8 at Fr = 80 MHz, `τ = n/Fr` from the D1 origin, which on PAL is
½ sample after D1 sample 0 ([S1](s01-cvbs-input.md#pal-iec-60856)).

### Project YAML block

As NTSC; the tolerances cite IEC 60856 §11.1.2, §11.1.3 and Figure 19.

### Ideal setting

As NTSC.

### Verification

As NTSC; the readout-invariant tests run on both standards (plan Task
3.4). PAL cases:

- Independent check at the PAL speeds: blanking fundamental
  `(2/π)·m·H(V)` and 3rd harmonic:

  | Run | v (m/s) | Blanking (cycles/mm) | ν/fc | Fundamental | 3rd harmonic |
  |-----|---------|----------------------|------|-------------|--------------|
  | CAV 55 mm | 8.639 | 821.8 | 0.650 | 0.12489 | 0 |
  | CAV 80 mm | 12.566 | 565.0 | 0.447 | 0.29195 | 0 |
  | CAV 110 mm | 17.279 | 410.9 | 0.325 | 0.40691 | 0.00046 |
  | CAV 144.99 mm | 22.775 | 311.7 | 0.247 | 0.47801 | 0.02382 |
  | CLV 8.4 m/s | 8.400 | 845.2 | 0.669 | 0.11266 | 0 |
  | CLV 9.5 m/s | 9.500 | 747.4 | 0.591 | 0.16761 | 0 |

  Result (`verify_stages.py --standard pal`, 2026-12-05): every fundamental and 3rd harmonic at
  sync tip, blanking and white, in all six runs, within 1.4 × 10⁻⁶ of the
  prediction (tolerance 7.0 × 10⁻⁵).
- Demodulated video gain: the IEC 60856 Figure 8 multiburst (line 20,
  0.5–5.8 MHz) fitted at its measured mean carrier against `(a + b)/2`,
  at CAV 55 and 144.99 mm. Result:

  | f (MHz) | 55 mm measured | 55 mm estimate | 144.99 mm measured | 144.99 mm estimate |
  |---|---|---|---|---|
  | 0.5 | +0.16 dB | +0.17 dB | −0.00 dB | −0.00 dB |
  | 1.3 | +1.02 dB | +1.01 dB | −0.02 dB | −0.02 dB |
  | 2.3 | +2.80 dB | +2.76 dB | −0.08 dB | −0.06 dB |
  | 4.2 | +6.55 dB | +6.50 dB | −0.31 dB | −0.21 dB |
  | 4.8 | +7.51 dB | +7.44 dB | −0.36 dB | −0.28 dB |
  | 5.8 | +8.64 dB | +8.69 dB | −0.45 dB | −0.41 dB |

  At 55 mm the upper sidebands of 4.2–5.8 MHz lie beyond the 10.92 MHz
  cut-off, and the narrow-band estimate still holds within 0.07 dB.
- Bessel null after the disc: S5's PAL tone, through the readout at
  CAV 55 and 145 mm, with each sideband scaled by `H((f_b + n·f_m)/v)`.
  Not yet run: on NTSC it belongs to the validation plan's Task 2.1, not
  to `verify_stages.py`.
- Aberrations and crosstalk: the two tables above, through
  `rf_analysis`. Result (`verify_stages.py --standard pal`, 2026-12-05): focus (1.3 µm), tangential tilt
  (10 mrad) and pit geometry within 4.4 × 10⁻⁷; the phase-pit readout
  (0.4 and 0.8 µm at 55 mm, 0.4 µm at 144.99 mm) within 2.9 × 10⁻⁵ on
  the harmonics and 1.3 × 10⁻⁴ on the mean; crosstalk at 5–9 MHz with
  relative error ≤ 0.001 and mean change −7.585 × 10⁻³ as predicted;
  tracking offset 0.1 µm within 1.7 × 10⁻⁸.

### Diagnostic tap

As NTSC.

### Open items

- Closed (PAL plan Task 6.2): the one-sideband chroma at the PAL inner
  radii. On the ideal disc the narrow-band estimate holds within 0.07 dB
  at 55 mm for the multiburst's 4.2–5.8 MHz packets, read on one
  sideband (Verification).
- `S11.player_readout_fit (PAL)`: refitted on GGV1011 (plan Phase 9)
  with the gain centred on 7.1 MHz and scaled to 4.43 MHz. It gives
  NA_eff 0.452–0.454 and c +2.47 to +2.51 dB, held out within 0.35–0.39 dB
  rms. No NTSC player's values hold there (0.68–1.18 dB). The player is
  not recorded, and readout and player are not separated ([PAL metrics](../pal-round-trip-metrics.md#ggv1011-plan-task-93); outliers
  PAL-R1).
- **Settled: the tilt's delay on PAL** (outliers PAL-P2;
  [HLD open-points plan](../hld-open-points-plan.md) Task 5.2). The PAL
  derivation, from the run's own edges as a periodic line, gives +24.2 and
  +17.3 ns at 55 mm (10 mrad tangential, 7.07 + 7.07 mrad), where
  ld-decode reads +26.9 and +19.8 ns and the reference's frame decode
  within 0.2 ns of it. At 145 mm the delay is about −1 ns: the chroma's
  sidebands lie at low spatial frequencies, where the tilt's phase is
  close to a pure displacement. The 2.6 ns both decoders read beyond the
  derivation is joined to P6.
