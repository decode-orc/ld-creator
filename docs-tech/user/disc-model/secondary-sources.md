# Secondary sources

Sources beyond IEC 60857 and the BBC report, what each establishes for each
stage, and what is still unsourced (plan Task 1.4). "Read" means the content
was examined directly. "Not read" means only the citation or abstract was
seen, and **nothing from that source is used in the model** until it is read.

## Read

### DomesdayDuplicator repository

github.com/simoninns/DomesdayDuplicator, commit `0f015fa0c5d7`. It is owned
by the project's maintainer and may be used freely.

| Stage | Location | What it establishes |
|-------|----------|---------------------|
| S13 | `hardware/pcb/RF Amplifier.kicad_sch` (rev 3.0.2) | Every front-end component value: termination, AC coupling, OPA690 gain network, the elliptic low-pass (two inductors, five capacitors, 47 Ω terminations) |
| S13 | `hardware/pcb/ADC.kicad_sch` | ADS825 10-bit ADC and its reference divider |
| S13 | `hardware/doc/DdD Gain and filter calculations.xlsx` | Measured amplitude response 10 kHz–21.5 MHz (sheet 1); measured phase 0–16 MHz (sheet 2), both from a real board, and the data the filter fit uses (S13.filter_fit); gain table and clip level for all 15 switch settings (sheet 3) |
| S13 | `docs/content/development/hardware-guide.md` | Input impedance, gain theory, filter design (elliptic, −3 dB ≈ 13.8 MHz, < −35 dB at 20 MHz measured), 2 V p-p ADC window, working level 75 % of full scale, 40 MHz clock from an 80 MHz PLL |
| S13 | `docs/content/development/fpga-decimation-filter.md` | Rationale that frequency-dependent group delay disperses FM; the 20 MSPS decimator (not used for LaserDisc) |
| S14 | `docs/content/capture-gui/capture-files.md`; `ddd-gui/tests/unit/test_sample_format.cpp` | Capture sample format: signed 16-bit LE mono; 10-bit code *c* stored as (c − 512) × 64 |
| S13 | `docs/content/development/hardware-testing.md` | The 75 % working level is read on the capture application's amplitude readout, √2 × RMS of the captured signal; headroom "so that signal peaks do not clip" |
| S13 | `RF Amplifier.kicad_sch`; `Domesday Duplicator.kicad_pcb` | The OPA690 runs from a single +5 V supply, in the SOIC-8 package |
| S12 | hardware guide, "Filter stage" | Players "often employ a filter which has a stop-band of 13.2 MHz" (not used in the reference model; recorded for the player profiles) |

**Proposed upstream:** none. The repository is maintained separately and is
the right home for this material.

### Texas Instruments OPA690 datasheet (SBOS223H, revised 2024)

www.ti.com/lit/ds/symlink/opa690.pdf. Table 6.8 (OPA690ID, VS = 5 V):
gain-bandwidth product 250 MHz typical for G ≥ 10; small-signal bandwidth
25 MHz typical at G = 10. No minimum is given. With the DdD's noise gain of
8.5, the closed-loop pole is at 29.4 MHz (S13.amplifier_bandwidth).

### Philips Technical Review vol. 33 (1973), no. 7 — the VLP issue

A free scan of the 1973 volume is hosted at worldradiohistory.com
(`Philips-Technical-Review-1973.pdf`). The papers were reprinted in J. SMPTE
83(7), 1974.

- (a) K. Compaan & P. Kramer, "The Philips 'VLP' system", pp. 178–180.
- (b) W. van den Bussche, A.H. Hoogendijk & J.H. Wessels, "Signal processing
  in the Philips 'VLP' system", pp. 181–185.
- (c) G. Bouwhuis & P. Burgstede, "The optical scanning system of the Philips
  'VLP' record player", pp. 186–189.
- (d) P.J.M. Janssen & P.E. Day, "Control mechanisms in the Philips 'VLP'
  record player", pp. 190–193.

**Caution.** These describe the 1973 VLP prototype, not the LaserVision
format standardised in IEC 60856/60857. The prototype had a 4.75 MHz carrier,
chroma moved down to 1 MHz and sound on 250 kHz. Use these papers for
**physical mechanisms and orders of magnitude**, and never for LaserVision
parameter values, which come from IEC 60857.

| Stage | Location | What it establishes |
|-------|----------|---------------------|
| S6, S7 | (b) pp. 181–182, Fig. 3; (a) p. 181 | Signals summed then **symmetrically limited**; colour and sound carried as "symmetrical displacements of the zeros" (duty-cycle modulation); pits occupy on average half the track |
| S6 (level reference) | (b) p. 182 | Brightness, colour and sound "are combined in an amplitude ratio of 10 : 2 : 1"; limiting synthesises the missing sidebands, so "the amplitude ratio therefore becomes 20 : 2 : 1 after limiting". A weak carrier is set before the limiter and comes out 6 dB lower in the pit pattern (outliers plan Task 3.1) |
| S7, S8 | (a) p. 179 | Real-time laser cutting into a prepared glass disc; a "highly non-linear" photographic process, so the recording is two-level |
| S9 | (a) pp. 178–179 | Moulds made by electroplating; pressing roughness ≤ 0.01 µm; evaporated metal reflective layer |
| S9, S11 | (a) p. 178; (c) pp. 186, 189 | Prototype pits 0.8 µm wide and 0.16 µm deep (≈ λ/4); NA 0.4 "requires a width of 0.8 µm"; residual intensity rises with the square of the depth error |
| S11 | (c) pp. 186, 188 | NA 0.4, λ 0.63 µm, half-intensity spot ≈ 0.9 µm; Gaussian pupil filling using ≈ 80 % of the laser power. **Cross-checks** the IEC 23 % rim intensity (1 − 0.23 = 0.77) and the model's 0.87 µm spot |
| S11 | (c) pp. 186–187, Figs 1, 3, 5 | Maximum modulation when pit-bottom light is 180° out of phase with, and equal in intensity to, land light; modulation against period for focus errors of 0, 2.5 and 6 µm (Phase 8 focus) |
| S11 (Phase 9) | (a) p. 180; (c) p. 187, Fig. 4 | Crosstalk < −30 dB; −50 dB measured for 1 µm tracks; off-track errors up to ≈ 0.2 µm give no noticeable crosstalk |
| S11, S12 (Phase 9) | (a) p. 178; (c) p. 187 | Design aims for a thermal-noise-limited detector; low HeNe laser noise at MHz frequencies (no numbers) |

**Proposed upstream:** a transcription of the four VLP papers for
`analogue-video-specifications` (under `docs/laserdisc/`), subject to the
scan's copyright status, which is not established. This is a proposal only;
the submodule is not edited here.

### Braat, Dirksen & Janssen, "Diffractive read-out of optical discs"

J. Braat, P. Dirksen, A.J.E.M. Janssen, "Diffractive read-out of optical
discs", book chapter, author's version dated 2008 (PDF title
"FocusonMicroscopyBraatetalVersion2008"):
[nuhagphp.univie.ac.at/janssen/data/p119.pdf](https://nuhagphp.univie.ac.at/janssen/data/p119.pdf).
Braat wrote the readout chapter of Bouwhuis et al. (1985). The chapter is
mostly about CD and DVD, but its readout theory applies to any reflective
disc. Section numbers below are the chapter's.

| Stage | Location | What it establishes |
|-------|----------|---------------------|
| S11 | §3.1, Figs 4–6 | Reflective readout is a scanning microscope in which one objective illuminates and collects, so the coherence factor γ = NA_D/NA = 1. Maximum detectable frequency `2NA/λ`; in practice detectable to 90–95 % of it, with electronic equalisation. **Confirms** the S11 cut-off and the incoherent-limit (pupil-overlap) form |
| S11 | §6.2, eqs 17–21 | The detector signal in Hopkins's formulation (the section states it "uses the material presented in" Hopkins 1979 and Bouwhuis et al. 1985): a sum over diffracted orders `ρ_m ρ*_m′` times an overlap integral of displaced pupil functions. The incident "lens function" `f` carries "pupil shape, gaussian filling factor of the incoming beam" and aberrations. **Confirms** that the Gaussian filling enters the transfer function through the incident pupil amplitude |
| S11 | §6.2, before eq 18 | For a reflective system the collecting lens function is set to `g(X′,Y′) = f(−X,−Y)`. Read literally, that applies the Gaussian weighting on the return path too. Physically the Gaussian is the incoming beam's profile, not a transmission of the lens, so S11 applies it once (incident) with a uniform collecting aperture. The chapter does not settle this; see the S11 open item |
| S11 (Task 10.1) | §6.2–6.3, eqs 18–23 | Harmonic-coefficient method for periodic (synthetic-period) pit patterns, with the imaging integral computed once and reused. A candidate method for the phase-pit model |

### Bouwhuis et al., *Principles of Optical Disc Systems* (1985)

G. Bouwhuis, J. Braat, A. Huijser, J. Pasman, G. van Rosmalen,
K. Schouhamer Immink, Adam Hilger, 1985, ISBN 0-85274-785-3, read through
archive.org controlled lending. Its figure data were digitised into a
private extract kept outside the repository (the book is not ours to
republish); `scripts/bouwhuis_tables.py` turns the extract's tables into
CSV and `scripts/compare_bouwhuis.py` compares them with the book's
equations and with the model. Page numbers are the book's.

| Stage | Location | What it establishes |
|-------|----------|---------------------|
| S11 | p. 30, eq. 2.47; p. 39 | Gaussian pupil amplitude `t(r) = exp(−σr²/2)`, rim intensity `e^{−σ}`; σ = 1.5 (rim 0.22) is the LaserVision compromise. **Confirms** S11's `β = −ln(rim intensity)` |
| S11 | p. 28, eqs. 2.41, 2.42; p. 29, Fig. 2.15 | Detector field as a sum of shifted pupil copies weighted by the disc's diffraction orders, integrated over the detector; the detector drawn the size of the pupil (γ = 1). **Confirms** S11's detection model |
| S11 | p. 36, eqs. 2.51–2.53; p. 37, Fig. 2.20 | Orders of rectangular phase pits and the phase ψ₁₀ between zeroth and first order. Fig. 2.20 re-traced agrees with eq. 2.53 within ±0.015π |
| S11 | p. 31, Fig. 2.16 | Spot amplitude against σ, u in λ/NA (axis checked to about 1 %); eq. 2.47 reproduces it |
| S11 | p. 41, eq. 2.56; p. 43, eq. 2.60; p. 44, eq. 2.61 | Defocus `Δz = 2W₂₀λ/NA²` (Δz as a displacement in air: S11's focus error, measured in the substrate, gives W₂₀ smaller by n), substrate spherical aberration and tilt coma. S11's tilt gives W₃₁ within 1 % of eq. 2.61 at its own n and d, once fifth-order coma is separated |
| S11 | p. 115, eq. 3.20; Figs. 3.21, 3.22 | CA and push-pull signals from two diffraction orders; with Fig. 3.21's vector orders it reproduces Fig. 3.22's push-pull within 0.003–0.023 |
| S11 | pp. 40–47, Figs. 2.22–2.29 | Frequency response against σ, NA and aberrations. **Not reproduced**: the book does not state the pit geometry behind these curves, and both of S11's models depart from them by more than the book's own spread (S11 note, "Calibration against measured data") |
| S11 | pp. 120–123, Figs. 3.27, 3.28 | Vector theory of LaserVision pits (W measured at the top, aligned neighbours, M of the CA signal). **Disagrees** with S11's scalar phase-pit model for wide pits (S11 note, open items) |
| S11 | p. 49–52, Figs. 2.31–2.34 | Five-track crosstalk model, −34 dB acceptable against the carrier; crosstalk at 1.67 µm with 0.2 µm tracking error and a comatic spot about −29 dB at NA 0.40 |
| S9, S8 | pp. 34–35, Fig. 2.18; pp. 189–203 | Pit model (length at the surface, round ends, wall slope); production pits about 0.6 µm wide, master resist about 0.12 µm; video-disc pit widths usually 0.5–0.7 µm (p. 51) |
| S6–S8 | pp. 55–58, eqs. 2.62–2.70; Figs. 2.37, 5.2 | Asymmetry and intermodulation of duty-cycle-modulated pits against recording level; exposure tolerance about ±10 % |
| S6 | p. 54; p. 55 | The limited signal carries ν₁ ± 2ν₂ always, ν₁ ± ν₂ only when the clipping level is off the mean (citing de Haan & Velzel 1977). "A typical value of the factor ε, the relative strength of the sub-carrier, is 0.10 (−20dB level)" in the drive. **Supports** decision 5 |
| S6, S8 | p. 199 | "standard audio carriers only modulate the duty cycle between 45% and 55%". Consistent with decision 5, too loose to discriminate (S6 note) |
| S6 | pp. 232–233, §7.1.4, Figs. 7.2, 7.4, 7.5 | The subcarriers are "linearly added to the output of the video fm modulator and then applied to a limiter"; "The level of the audio carriers is −26 dB below the unmodulated video carrier for both the pal and ntsc systems"; deviation 150 kHz. Fig. 7.2 draws A1, A2 about 24 dB below J0 (read off the graph, ±3 dB). Before or after the limiter is not stated |
| S6, E2, S5 | pp. 234–236, §7.1.5, Figs. 7.6–7.8 | EFM "low-pass filtered to suppress interference in the video picture, pre-emphasis is added and forwarded to the pulsewidth input"; CD audio needs about 1.4 MHz; the NTSC J2 sideband below 2 MHz is cancelled by a compensation circuit (Coleman 1977; not modelled, outliers plan accepted deviations). Fig. 7.8 draws the NTSC EFM flat to about 1.75 MHz, about 18 dB below J0 and 4 dB above A1, A2, in an unstated measure. No filter, pre-emphasis or level values, no detector. Summarises Immink, Hoogendijk & Kahlman 1983 |
| S9, S11 | pp. 65–70, eqs. 2.73–2.89 | Shot noise (CNR = m²i/(4Be)) and substrate roughness noise: roughness scatters coherently with the pits as an additive background; 3 nm rms roughness measured as 64 dB CNR in 30 kHz at 10 m/s |

### Rigorous coupled-wave analysis (validation plan Task 2.5)

| Stage | Source | What it establishes |
|-------|--------|---------------------|
| S11 | M.G. Moharam, E.B. Grann, D.A. Pommet, T.K. Gaylord, "Formulation for stable and efficient implementation of the rigorous coupled-wave analysis of binary gratings", JOSA A 12, 1068–1076 (1995) | The method of `scripts/rcwa_grating.py`, implemented from the standard formulation (not read) |
| S11 | P. Lalanne, G.M. Morris, JOSA A 13, 779–784 (1996); L. Li, "Use of Fourier series in the analysis of discontinuous periodic structures", JOSA A 13, 1870–1876 (1996) | The TM factorisation that makes a metal grating converge |
| S11 | D. Song, Y.Y. Lu, "High order finite difference modal method for diffraction gratings", author's version (personal.cityu.edu.hk/mayylu/papers/dawei3r.pdf), §6, Fig. 1(a), Tables 1–2 | Benchmark: period 1 µm, depth 1 µm, ridge 0.5 µm, ε = (0.22 + 6.71i)², λ = 1 µm, 30°, TM; R₀ = 0.848484 (citing Song, Yuan & Lu, JOSA A 28, 613 (2011)). **Reproduced**: within 1e-4 at each truncation of their FMM column, 9e-6 extrapolated |
| S11 | A.D. Rakić, Appl. Opt. 34, 4755–4767 (1995); K.M. McPeak et al., ACS Photonics 2, 326–333 (2015), as tabulated in the refractiveindex.info database (CC0) | Aluminium n, k at 632.8 and 780 nm: 1.448 + 7.537i and 2.654 + 8.465i (Rakić, primary); 1.153 + 6.690i and 2.232 + 7.604i (McPeak, second film) |

### Legierse and Pasman, "Materials for mastering and replication processes" (1989)

P.E.J. Legierse & J.H.T. Pasman, "Materials for mastering and replication
processes in optical video, audio and data disc production", in K.L. Mittal
(ed.), *Polymers in Information Storage Technology*, Plenum, 1989,
pp. 155–172, doi:10.1007/978-1-4613-0843-0_11; read through archive.org
controlled lending. As with Bouwhuis et al., the extract and its digitised
figures are kept outside the repository. Page numbers are the chapter's.
"SEM" values were measured from the chapter's micrographs, not stated in it.

The chapter is about **mastering**. It gives no pressed-disc depth, wall
angle, replication transfer, 2p shrinkage, metal thickness, substrate optics
or dropout figures, and no resist constants.

| Stage | Location | What it establishes |
|-------|----------|---------------------|
| S8, S9 | p. 161; p. 155; Fig. 1, p. 156 | Master pit depth "some 0.12 µm, as determined by the resist layer thickness"; resist "about 0.1 µm"; pit lengths 0.5–3.5 µm; track pitch "of the order of 1.6 µm"; master pit width "~0.5 µm" (schematic). **Confirms** S9's production depth |
| S9 | Fig. 3, p. 158 (SEM) | LaserVision **replica** surface at 10,000×, tilted. Apparent top width 0.53 ± 0.05 µm (interquartile 0.49–0.57); track pitch 1.59 ± 0.08 µm, which checks the scale. Edge contrast only: an opening width at the land, not the half-depth width S9 uses. Moulding method and radius not stated |
| S8 | pp. 164, 169–171; Fig. 19B | The development rate is "a quadratic function of the exposure": depth ∝ intensity² below the glass (log–log slope 1.92 read from Fig. 19B); development time ∝ I^−1.7 to I^−2.4 (Fig. 21) |
| S8 | pp. 167–170; Fig. 19B | Undeveloped-through grooves are roughly Gaussian; once the glass is reached "development can only take place in the lateral direction, thus causing wider grooves" (Wr 358 → 475 nm at constant depth as intensity goes 119 → 187 %), and the walls steepen towards a trapezoid or rectangle. LaserVision pits reach the glass (depth = resist thickness), so their walls are steep: inferred, not stated, and no angle is given |
| S8 | p. 170, eqs. 3, 4; Fig. 19C | Airy recording spot; expected groove FWHM = 0.36 λ/NA (275 nm at 457.9 nm, NA 0.6; 251 ± 6 nm measured). **Checked:** 0.356 λ/NA is the FWHM of the squared line spread of an Airy spot, so eq. 4 is the quadratic law applied to the spot |
| S8 | pp. 163, 165, 155, 162 | Ar⁺ 458 nm (or He-Cd 442 nm) exposure of a positive novolak/diazoquinone resist; NA 0.6 in the LaserVision exposure calculation (Fig. 15: 550 nm pits, 1100 nm period, 50 % duty cycle); "some 70 ns per pit"; LaserVision recording at 8–27 m/s |
| S8 | pp. 165–166, 171 | Development is stopped when the first diffraction order reaches a set level, which "automatically" compensates small process drifts; +10 % developer concentration shortens it by 40–50 % |
| S8 | Fig. 13, p. 164 | Resist absorbance at 458 nm about 12–15 % of the 400 nm band, arbitrary units only: **no** Dill constants |
| S9 | p. 156 | LaserVision discs: PMMA, 1.25 mm, 300 mm, by injection moulding or by 2p on PMMA; Al reflector (an example); two halves glued |

### Philips papers on the optical video disc (1974–1979)

Nine papers, held in the analogue-video-specifications submodule (commit
`6314481`) and read in full; Korpel's is from Zenith, the others from
Philips. They describe the VLP system as it was being developed into
LaserVision, so their coding parameters are not always IEC 60857's; the
optics, the disc and the mastering are LaserVision's. Figure values were
read by eye from the scans (about ±0.5 dB, ±0.01 in a transfer).
`scripts/compare_vlp_papers.py` holds the points it compares with the
model; the results are in
[S11](s11-optical-readout.md#calibration-against-measured-data).

- (a) H.H. Hopkins, "Diffraction theory of laser read-out systems for
  optical video discs", JOSA 69(1), 4–24 (1979): [text](../../analogue-video-specifications/docs/laserdisc/JOSA-69-1-4-Diffraction-Theory-of-Laser-Read-Out-Systems-for-Optical-Video-Discs/JOSA-69-1-4-Diffraction-Theory-of-Laser-Read-Out-Systems-for-Optical-Video-Discs.md).
- (b) C.H.F. Velzel, "Laser beam reading of video records", Appl. Opt.
  17(13), 2029–2036 (1978): [text](../../analogue-video-specifications/docs/laserdisc/AO-17-13-2029-Laser-Beam-Reading-of-Video-Records/AO-17-13-2029-Laser-Beam-Reading-of-Video-Records.md).
- (c) G. Bouwhuis & J. Braat, "Video disk player optics", Appl. Opt.
  17(13), 1993–2000 (1978): [text](../../analogue-video-specifications/docs/laserdisc/AO-17-13-1993-Video-Disk-Player-Optics/AO-17-13-1993-Video-Disk-Player-Optics.md).
- (d) J.P. Bögels, "System coding parameters, mechanics and
  electro-mechanics of the reflective video disc player", IEEE Trans.
  CE-22 (1976): [text](../../analogue-video-specifications/docs/laserdisc/System-Coding-Parameters-Mechanics-and-Electro-Mechanics-of-the-Reflective-Video-Disc-Player/System-Coding-Parameters-Mechanics-and-Electro-Mechanics-of-the-Reflective-Video-Disc-Player.md).
- (e) J.P.J. Heemskerk, "Noise in a video disk system: experiments with an
  (AlGa)As laser", Appl. Opt. 17(13), 2007–2012 (1978): [text](../../analogue-video-specifications/docs/laserdisc/AO-17-13-2007-Noise-in-a-Video-Disk-System/AO-17-13-2007-Noise-in-a-Video-Disk-System.md).
- (f) B.A.J. Jacobs, "Laser beam recording of video master disks", Appl.
  Opt. 17(13), 2001–2006 (1978): [text](../../analogue-video-specifications/docs/laserdisc/AO-17-13-2001-Laser-Beam-Recording-of-Video-Master-Disks/AO-17-13-2001-Laser-Beam-Recording-of-Video-Master-Disks.md).
- (g) J.G. Dil & C.A. Wesdorp, "Control of pit geometry on video disks",
  Appl. Opt. 18(18), 3198 (1979): [text](../../analogue-video-specifications/docs/laserdisc/AO-18-18-3198-Control-of-Pit-Geometry-on-Video-Disks/AO-18-18-3198-Control-of-Pit-Geometry-on-Video-Disks.md).
- (h) G.C. Kenney & A.H. Hoogendijk, "Signal processing for a video disc
  system (VLP)", IEEE Trans. BTR-20, 217–229 (1974): [text](../../analogue-video-specifications/docs/laserdisc/Signal-Processing-for-a-Video-Disc-System-VLP/Signal-Processing-for-a-Video-Disc-System-VLP.md).
- (i) A. Korpel, "Simplified diffraction theory of the video disk", Appl.
  Opt. 17(13), 2037–2042 (1978): [text](../../analogue-video-specifications/docs/laserdisc/AO-17-13-2037-Simplified-Diffraction-Theory-of-the-Video-Disk/AO-17-13-2037-Simplified-Diffraction-Theory-of-the-Video-Disk.md).

| Stage | Location | What it establishes |
|-------|----------|---------------------|
| S11 pupil | (a) eqs 3.1, 3.4, 3.15, 5.31 | The incident pupil carries the Gaussian amplitude `exp(−½σr²)`; the detector integral has no second weighting. **Confirms** that the pupil weighting applies once |
| S11 phase pits | (a) §§ III–V | The bilinear (partially coherent) form of the detector signal, as S11 uses it. Scalar; a full boundary-value solution "would merely alter" the disc's Fourier coefficients (the introduction to § VI's calculation) |
| S11 | (a) Figs. 13, 14 | Calculated signal against tracking error, and f₀ ± f₁ against the pit duty cycle: compared with the model in S11 |
| S11 | (b) p. 2029 ff. | 77 % of the incident flux inside the pupil, edge intensity 23 % of the centre: the IEC §11.1 filling |
| S11 crosstalk | (b) § V, Fig. 9 | A **calculation** (square pupil), −24 dB at worst and strongly dependent on the mean reflectance; "In practice we try to keep the cross talk below −35 dB"; grows rapidly with defocus. No measurement, and nothing on CAV or CLV |
| S11 replica, S8 | (b) eq. 20 and the text on it | Components at the video frequency itself, below the carrier, proportional to the video frequency and falling as 1/radius. One such band can be made zero "by carefully monitoring the average duty cycle in the writing process", which needs "considerable care in the fabrication" |
| S11 | (c) Fig. 3 | The measured signal against spatial frequency "virtually coincide[s]" with the calculated curve B |
| S11 crosstalk | (c) | Calculated: negligible in focus, "the just acceptable value of -40 dB" at about twice the depth of focus (Fig. 4). "The calculations and experiments also showed" that the spot must be less than 0.2 µm off track |
| S11 replica, S8 | (c) | The optics' own contribution to the carrier–colour cross products "can be largely canceled by precorrecting during recording of the master disk" |
| S9 replication | (c), (d) | Replication: "the loss in modulation depth may be neglected" against the player's MTF (c); pressing leaves pit geometry and asymmetry "unaffected" (d). Statements, without data |
| S9, S11 noise | (c) | Disc noise against frequency "went down in much the same way as the signal"; CNR better than 60 dB in 30 kHz |
| S11 crosstalk | (d) Fig. 17 | **Measured** crosstalk, NA 0.40, at pitches 1.5 / 1.6 / 1.667 / 1.8 / 1.9 µm: −35.6 / −37.7 / −39.4 / −43.1 / −45.4 dB in focus; −32.6 / −34.6 / −36.3 / −40.6 / −43.5 at 1 µm defocus; −29.0 / −31.2 / −33.1 / −38.0 / −41.3 at 2 µm; — / −28.4 / −30.2 / −35.7 / −39.7 at 3 µm. −35 dB is acceptable. Radius, frequency, pit width, tracking error, and whether one neighbour or both are counted are not stated |
| S11 | (d) Fig. 12 | Measured signal against frequency at diameters 110, 200 and 290 mm |
| S9 noise | (d) Fig. 14 | **Measured** disc noise in 30 kHz, re the low-frequency signal. 110 mm diameter: −56 dB at 2 MHz, −63 at 6.8, −66 at 8.6, −73.5 at 10.8, −79 at 12. 290 mm: −65 dB flat to 7 MHz, −66 at 8.6, −68 at 12 |
| S12 noise | (d) Fig. 14; (e) Fig. 4 | Preamplifier noise flat at −80 dB in 30 kHz on the same scale, so 14–15 dB below the disc noise at 8.6 MHz (d); receiver noise about 13 dB below the disc noise at 6 MHz (e) |
| S9 noise | (e) | CNR about 60 dB in 30 kHz on a typical pressed disc, limited by the disc; 60 dB in 30 kHz, "as is customary", is 35 dB in 10 MHz. "in general no clear difference in disk noise is observed, whether or not information is present". No density against radius |
| S8 | (f) | An early recorder: krypton 350 nm, NA 0.7, resist AZ 1350 (60 mJ/cm² at 350 nm), development stopped at a preset first-order intensity; intensity set against radius. A two-threshold development model, the origin of Isailović App. 2.2. No constants at 457.9 nm |
| S8 duty cycle | (f) | Duty cycle 0.4–0.6 keeps intermodulation to −24 dB. Masters measured: intermodulation −27 dB (inner) and −30 dB (outer), CNR 58 and 68 dB (bandwidth not stated), at most one dropout per frame |
| S8 duty cycle | (d) | Pit-to-land ratio typically 55:45, 60:40 at most; at 60:40, f₀ ± f_a −36 dB, chroma products −26 dB |
| S8 | (g) | The production recorder: argon 457 nm, NA 0.7, resist AZ 1350 of 100–170 nm, a spot "between an Airy disk and a Gaussian"; development rate linear in the exposure |
| S8, S9 pit shape | (g) | **Measured on masters** through the diffraction orders: top width 625 ± 15 nm, depth 130 nm (±10 nm between masters), pitch 1670 nm; optimum wall slope about 45°, set by stopping development 10 % past the first orders' ratio maximum. With 45° walls that is 0.495 µm at half depth (*derived*). No pressed disc was measured. "the playback picture quality of a video disk is very sensitive to the duty cycle" |
| S6 level reference | (d) | Sound carriers 20 dB below the unmodulated carrier before limiting, −26 dB after. **Supports** S6 decision 5. No analyser or detector named |
| S5, S6 | (d) | At the format's chroma deviation J₂ is −38 dB re the carrier; its coding system has no J₂ compensation |
| A3 | (d) | Audio pre-emphasis 75 µs. **Agrees** with `A3.t1` (IEC 60857 Figure 5) |
| S10 | (d) | Eccentricity 100 µm in all gives 10 µs at 30 Hz; the time error's spectrum falls 12 dB/oct above it; tangential servo gain at least 66 dB at 30 Hz, about 70 dB at most, bandwidth about 1.6 kHz; focus error ±0.5 µm inner, ±1.5 µm outer (typical) |
| S6 | (h) | An earlier coding (6.5 MHz carrier, colour at 1.68 MHz); carriers summed then symmetrically limited. No level method or detector |
| S11 | (i) | A semi-quantitative single-track model; signal greatest at phase π and pits half the spot wide. States that it does not suit crosstalk |

### Isailović, *Videodisc and Optical Memory Systems* (1985)

J. Isailović, *Videodisc and Optical Memory Systems*, Prentice-Hall, 1985,
ISBN 0-13-942053-3. A Markdown transcription is in the
`analogue-video-specifications` submodule (commit `c3f6737`):
[Videodisc-and-Optical-Memory-Systems.md](../../analogue-video-specifications/docs/laserdisc/Videodisc-and-Optical-Memory-Systems/Videodisc-and-Optical-Memory-Systems.md).
Section numbers below are the book's.

**Caution.** The author worked at MCA DiscoVision, so the NTSC optical
material describes the format that IEC 60857 later standardised (§1.9.1's
carrier frequencies and pre-emphasis agree with IEC). Even so, much of the
book is a general survey covering several systems, and the transcription
contains errors: §2.3.1.4 gives 2.5 × 10⁻³ J per hole where 20 mW at
8 × 10⁶ holes/s is 2.5 × 10⁻⁹ J; Appendix 2.2 prints `E(u,0) = 4P(π d_eff s)`
for `4P/(π d_eff s)`. As with PTR, use it for **mechanisms, orders of
magnitude and bounds**, never for parameter values that IEC 60857 sets.

| Stage | Location | What it establishes |
|-------|----------|---------------------|
| S4, S5 | §1.9.1 | NTSC carriers 7.6 / 8.1 / 9.3 MHz, maximum instantaneous 11.3 MHz; pre-emphasis 320 ns / 120 ns. **Cross-checks** IEC 60857 |
| S6, S7 | §1.4, Fig. 1-10; §2.6.1 | Video and audio FM carriers are linearly summed then hard-limited; the 50 % duty cycle minimises the carrier's second harmonic; the photoresist threshold "acts as a (hard) limiter", so the laser drive need not be a clean pulse |
| S7 | §2.3.1.6 | Duty-cycle acceptance: on an 8.1 MHz carrier pulse-width modulated by 2.5 MHz, the IM products at f₀ ± fₐ appear when the average duty cycle departs from 50 %, and must stay below −29 dB, "between 40 and 60 %" duty cycle at playback (stated, not derived). Typical master at the inner radius: CNR 58 dB, IM −30 dB |
| S8 | §2.3.1.4 | Metal-film cutting: holes are the positive half-cycles of the FM signal, "the ends of the holes mark the zero crossings"; short on/off transitions make the hole ends insensitive to the melting threshold. Leadscrew advance 1.66 µm per turn |
| S8 | §2.3.1.2–2.3.1.3, Fig. 2-5 | Photoresist 1100–1500 Å thick on glass; minimum developed hole ≈ 0.4 µm; edges "distorted approximately 0.1 µm", causing "proportional and fixed-length asymmetry". Pit wall slope and duty cycle are set by exposure and development, adjusted empirically per master |
| S8 | App. 2.2 | **Exposure model:** `E(u,v) = (1/s)∫ I(u′) h(u − u′, v) du′`, with `s` the track speed. Two development thresholds, E₂ (etching starts) and E₁ (full depth), give the minimum and maximum pit widths (from the contour across the track) and lengths (along it); the difference sets the wall slope. Example: AZ 1350 needs 60 mJ/cm² for d_eff = 0.5 µm |
| S8 | §2.3.1.2, §2.6.1; §2.3.1 | CAV exposure ∝ 1/R, so laser power is raised in proportion to radius; recording spot `w = λ/(2NA)` at half intensity, NA ≈ 0.75 (§2.6.2: spot < 0.5 µm, focus held to ±0.1 µm) |
| S8 | §2.6 | The recorder may include an aperture corrector that keeps the black-level carrier exposure constant with radius and white-level amplitude equal to sync-tip amplitude. Group-delay pre-distortion belongs in mastering because "it is easier to compensate … once during recording than in each player" (agrees with S3) |
| S9 | §2.3.1.3 | Optimum pit depth for readout through the substrate `d ≥ λ/(4n)`: 103 nm for n = 1.54 (104 nm for the IEC n = 1.525) |
| S9 | §2.3.2–2.3.3, §2.5, §6.2 | Master → mother → submother → stamper → injection-moulded replica → aluminium (700–1500 Å) → overcoat. "Ideally, each replication step will be an exact reproduction" of the master. Departures, without numbers: bumps "from almost Gaussian to T shapes" (phase jitter); metallization blurs pit edges like a low-pass filter, and unequal blurring of the two edges gives jitter |
| S9 (dropouts) | §6.2.2, §6.5.2, §6.6 | Dropout lengths: one pit on metal-film masters, one to two pits on photoresist masters, up to about six pits for an inclusion in the plastic. Count against duration fitted by `a·e^(−bx)`, `a/x²` or `a·e^(−b√x)`; totals vary "by several orders" with plastic quality. Stamper 2–9× the master's dropout rate; replica about 4× the stamper's. In CAV the same particle gives a longer dropout at the inner radius; a uniform defect density gives a rate proportional to radius |
| S10 | §3.5; §3.7.1; App. 3.3 | 100 µm eccentricity at 55 mm gives a 10 µs timing error at 30 Hz; 5 ns is acceptable; higher-frequency timing error falls about 12 dB per octave; adjacent-track timing ±25 ns. **Cross-checks** §4.19. Eccentricity as `R(t) = R + ΔR cos ω_d t`, giving phase modulation of index `(f_s/f_d)(ΔR/R)` on a recorded tone |
| S11 | §3.1; §5.4.2, eqs 5-87, 5-88; §5.6, Fig. 5-38 | When one objective both illuminates and collects, the response "falls gradually" and cuts off at `2NA/λ` (Fig. 5-38); the diffraction-limited transfer is the overlap of two displaced pupils (eq. 5-87). §3.1 computes the cut-off at 55 mm as 13.2 MHz. NA 0.4 half-intensity spot 0.9 µm. **Confirms** the structure and cut-off of the S11 transfer function for a uniform pupil (the Gaussian weighting is not covered) |
| S11 | §3.2.1 | λ/4 pits: best contrast when the power returned from the pit equals that from the land (as PTR); λ/8 pits need differential detection |
| S11, S12 | §3.4, App. 3.1, App. 3.2; §6.3.2, eqs 6-15 to 6-18 | The readout MTF attenuates the FM sidebands unequally, which distorts the demodulated signal; in CAV it is radius-dependent, and at the inner radius chroma demodulates **larger** relative to luma. Players compensate with a cosine equaliser `1 − 2a cos ωτ` (example: τ ≈ 35 ns, peak boost at 14.4 MHz, a < 0.5), sometimes made radius-dependent from the burst amplitude |
| Phase 9 | §3.3; §6.2.1, §6.3, §6.5 | Disc noise dominates; photodiode noise is 10–20 dB below it; He-Ne laser noise white within 10 dB from dc to 20 MHz. Measured disc noise: approximately Gaussian, white before the readout MTF; carrier SNR about 60 dB in 30 kHz (about 35 dB in 10 MHz). Surface roughness is a signal-independent phase noise |

**Proposed upstream:** none; the transcription is already in the submodule.

### US 4 376 916

J. B. Glaberson (CBS Inc.), "Signal compression and expansion system",
granted 1983-03-15; read at patents.google.com/patent/US4376916A. This is
the CX compressor that IEC 60857 Appendix B condenses, and the one
US 4 485 483 cites. The description (about the first 80 000 of its 137 000
characters) was read; the claims only in summary, and nothing is taken from
them.

| Stage | Location | What it establishes |
|-------|----------|---------------------|
| A2 | Description of Figure 2 (rectifier 18) | The rectifier diodes share one line, which takes the largest signal: stereo channels combine by maximum. A diode from a DC threshold terminal holds the line at V_C when no signal exceeds it: the knee is a floor. The diodes are ideal (no forward drop) |
| A2 | Description of Figure 3 (smoothing filter 20) | Diode-steered RC: attack about 1 ms, decay about 10 ms, decaying towards the filter's input |
| A2 | Description of Figure 2 (network 21) | Common capacitor fed by a resistor with no diode (about 2 s), and by two diode-and-resistor paths poled oppositely (about 30 ms rising, about 200 ms falling) that conduct once the difference exceeds the diode drop. A separate series capacitor and resistor (about 30 ms decay) through a diode passes large rapid changes; the two branches are summed for the control voltage |
| A2 | Description of Figure 1 (multipliers 62, 64) | The VCA is a two-quadrant multiplier: output = input × control ÷ the control voltage for unity gain at the zero level |
| A2 | Description of Figure 4 | Its compressor threshold is −40 dB, for records; LaserDisc's is Figure B1's, so this value is not used |

### Open-access sources from the wider search

Found by searching for the missing information rather than for specific
titles (November 2026). Every source was opened and the quotes are from its
text. The S11 entry (van de Nes et al.), the PTR pit dimensions and the
US 4,456,914 threshold rule were re-checked against the text before being
recorded.

| Stage | Source | Location | What it establishes |
|-------|--------|----------|---------------------|
| S11 | A.S. van de Nes, J.J.M. Braat, S.F. Pereira, "High-density optical data storage", *Rep. Prog. Phys.* 69, 2323–2363 (2006). [TU Delft repository](https://repository.tudelft.nl/file/File_02b1f8da-23fc-4e6a-9b5d-14fad73174f9) | §2.3, eqs (4)–(7), pp. 2332–2333 | `A(X,Y)` is the Fourier transform of the scanning spot, that is the incident pupil field (a top-hat only "in the case of a perfect diffraction-limited scanning spot"). "One collects all the light captured within the exit pupil of the objective on the way back from the disc. The detector current is then proportional to iD ∝ ∫ \|B(X,Y)\|² dXdY", with no further weighting. So the beam profile enters the transfer function **once**, through `A`. **Resolves** the S11 pupil-weighting question in favour of the S11 model |
| S11 | M. Kondo, "Truncation coefficient optimization for elliptical laser Gaussian beams on optical head", *Rev. Laser Eng.* 21(6), 634 (1993). [J-STAGE](https://www.jstage.jst.go.jp/article/lsj1973/21/6/21_6_634/_pdf) | p. 636, eqs (8)–(11) | Optical-head model citing Hopkins 1979: the truncated Gaussian sets the focal field, and the reflected light is integrated uniformly over the objective aperture. Agrees with the entry above |
| S8 | US 4,456,914 (MCA DiscoVision). [Google Patents](https://patents.google.com/patent/US4456914A/en) | Description | LaserVision recorder: argon-ion laser, "0.75 NA" objective, "0.8 micron diameter" recording spot, focus "plus or minus 0.3 micron", "2.00 microns per turn". "The peak intensity of the writing beam is adjusted so that one-half of the peak intensity is equal to the threshold power level", held by "an average intensity biasing servo or a second harmonic biasing servo" toward a "50/50 duty cycle" |
| S8 | US 4,422,904 (MCA DiscoVision). [Google Patents](https://patents.google.com/patent/US4422904A/en) | Description | Resist "Shipley AZ 1350" thinned 3:1, "about 1150 to 1350 Å"; developer of "about 0.14 to 0.16" normality for "about 60 seconds" gives "unexpectedly steeper sidewalls". No wall angle |
| S8 | US 4,616,356 (Optical Disc Corporation; Wilkinson, Dakin), "Aperture compensation signal processor for optical recording". [Google Patents](https://patents.google.com/patent/US4616356A/en) | Description, Figs. 4–6 | The recorder's aperture corrector (outliers plan Task 5.3): a gain "substantially the inverse of the modulation transfer function of the optical system of the recording apparatus over the range of frequencies recorded", by "a linear phase filter. A cosine equalizer is a presently preferred device". Undelayed and twice-delayed signals against the once-delayed one, the ratio set by a speed signal so the slope varies with track speed; "the gain of the system at the carrier frequency remains unchanged"; the audio FM carriers are summed after it. "For an NTSC video disc with a video carrier frequency of approximately 8 MHz, this can be achieved by using a delay line having a period of approximately 33 ns." A 0.55 NA lens is preferred under a plastic window (0.65 or more for spatial frequencies over 1200 cycles/mm). The drive is a triangle wave into a modulator with a sinusoidal transfer: linear, not on/off, recording |
| S8 | US 4,225,873 (MCA DiscoVision), "Recording and playback system". [Google Patents](https://patents.google.com/patent/US4225873A/en) | Description | The recorder US 4,616,356 incorporates: a 0.75 NA objective and a "0.8 micron diameter" spot (as US 4,456,914); the Pockels cell biased "to its half power point" by a second-harmonic servo; 50/50 duty preferred, "sixty-forty to forty-sixty" commercially acceptable. No aperture corrector |
| S8 (analogous) | US 6,728,196 B2 (Imation). [Google Patents](https://patents.google.com/patent/US6728196B2/en) | Description | CD/DVD-era recorder: Gaussian spot "SS=0.57λ/NA (FWHM)"; resist development rate `R = R₀(1−M)^q + R_b`, "Typical values… q=3, 10<R₀<200 [nm/sec]", depth dependence of exposure negligible for thin resist. No exposure constant for AZ 1350 |
| S9 | Philips Technical Review 39(2), p. 37 (1980). [worldradiohistory.com](https://www.worldradiohistory.com/Archive-Company-Publications/Philips-Technical-Review/) | p. 37 | "pitch of 1.66 µm and consisting of pits 0.6 µm wide and 0.12 µm deep" |
| S9 | Haverkorn van Rijsewijk, Legierse, Thomas, Philips Technical Review 40(10), pp. 287–297 (1982). Same archive | pp. 287–288, Fig. 2 | "small pits 0.12 µm deep and 0.4 µm wide", lengths "between about 0.5 and 2.0 µm", pitch "1.6 µm to 2.0 µm"; SEM of a production disc. The European discs (Mullard, Blackburn) are made by the **2p photopolymerisation process**, not injection moulding; Al mirror about 60 nm. Repeated in PTR 42(5) p. 150 (1985) |
| S9 | US 4,500,392 (MCA DiscoVision). [Google Patents](https://patents.google.com/patent/US4500392A/en) | Description | Stamper bumps "approximately 0.6 microns wide" and "on the order of 0.15 microns in height"; chrome plating gives "a rounding off of the bumps" (no numbers). Dropouts on a deliberately poor stamper: "approximately 260 dropouts per frame", background "about 15 counts per frame"; after chroming "about 50 dropouts per frame… on the borderline of being acceptable" |
| S12 | Pioneer LD-V4300D Service Manual. [domesday86.com](https://www.domesday86.com/wp-content/uploads/2018/09/Pioneer-LD-V4300D-Service-Manual-DD86_2.pdf) | PDF pp. 23, 24, 93, 94 | The DdD reference player's RF chain, recorded in [S12](s12-player-front-end.md#sources) |
| S6, S7 | US 4,683,502 (Pioneer). [Google Patents](https://patents.google.com/patent/US4683502A/en) | Description | The limiter output "is cut around the zero crossing level… to obtain a pulse-width-modulated signal"; "the level of the audio subcarriers is usually set at around one tenth the video carrier level, and may be further lowered by 6 dB by passage through the limiter". Fig. 7 embodiment: the EFM pulses "are limited in level to about one tenth the level of the video main carrier and are added to the outputs of the filter 8a and the modulators 2 and 2a", that is before the limiter. US 4,864,427 and CA 2,011,542 (Pioneer) repeat "approximately 1/10 or less" before the slicer. So −20 dB set before the limiter, −26 dB recorded (outliers plan Task 3.1) |
| S6 | US 4,499,502 (MCA DiscoVision). [Google Patents](https://patents.google.com/patent/US4499502A/en) | Description | A compressed-bandwidth format, not LaserVision: "the amplitude of f a1 relative to unmodulated carrier after limiting is 23 dB, while that of f a2 is 28.5 dB". A recorder's level stated after the limiter |
| S6 | US 3,911,476 (RCA). [Google Patents](https://patents.google.com/patent/US3911476A/en) | Description | The limited sum of picture and sound carriers is a pulse train with "a duty cycle which varies cyclically about a 0.5 value" at the sound-carrier frequency, with components at `2f_p ± f_s`. RCA CED, same mechanism |
| S6 (analogous) | J. Sun, "Pulse-width modulation", ch. 2 in Vasca & Iannelli (eds), *Dynamics and Control of Switched Electronic Systems*, Springer 2012. [Free PDF](https://www.elektronika.ftn.uns.ac.rs/racunarska-elektronika/wp-content/uploads/sites/21/2018/03/2012-BkCh-PWM.pdf) | Eqs (2.15), (2.17), Table 2.1 | Spectrum of naturally sampled double-edge PWM: sideband at `m·f_c + n·f₁` has amplitude `(2/mπ)·J_n(mπM/2)`. Derived for a triangle carrier; LaserVision limits a sinusoidal carrier, so this gives the form, not the LaserVision values. Substitute for Panter p. 542 |
| S6 | P.F. Panter, *Modulation, Noise, and Spectral Analysis*, McGraw-Hill, 1965, cited by IEC 60857 §7.2.1; archive.org loan (`modulationnoises0000pant`) | pp. 542–543, eq. 17-113 | Double-edge PWM of a pulse train: the k-th harmonic's first-order sidebands carry cos(kω_rτ/2), its second-order sin(kω_rτ/2), so at 50 % duty the fundamental has only even-order sidebands and the second harmonic has f ± f_m. **Agrees** with S6's derivation; no carrier waveform for the recorders |
| S7, S8 | US 3,988,532 (Zenith, Korpel). [Google Patents](https://patents.google.com/patent/US3988532A/en) | Description | A duty-cycle error gives spurious components with "a triangular amplitude-frequency characteristic with a slope of 6 db/octave", whose amplitude "is proportional, both in sign and magnitude, to the percentage error in duty cycle" |
| S6, E2, S5 | K.A. Schouhamer Immink, A.H. Hoogendijk, J.A. Kahlman, "Digital audio modulation in the PAL and NTSC LaserVision video disc coding formats", IEEE Trans. CE-29(4), 543–551 (1983); also AES 74th Convention preprint 1997 and JAES 32(11), 883–888 (1984), same text. The authors' copies on ResearchGate (publications 3182902, 240626528, 294488050), linked from turing-machines.com/refs.html | pp. 544–549, Figs. 3, 6, 7, 9 | Sound carriers "-26 dB relative to the main carrier" (p. 544); EFM "approximately -22 dB" (p. 547), no detector or bandwidth; EFM low-pass "approximately 1.75 MHz"; pre-emphasis 500 kHz roll-off, 30 kHz flat, 23 dB (pp. 546–547), **cross-checks** Amd 2 Figure 24 (31.8 kHz, 500 kHz, 23.9 dB); J2 compensation by the chroma's second harmonic (p. 545); visibility of sinusoidal PWM in the picture, Fig. 6 (about −23 dB at 0.45–1 MHz, −38 dB at 1.7 MHz) |
| S5, S6 | C.H. Coleman, "Moire interference reducing circuit for FM video recorders", US 4,052,740 (Ampex, 1977). [Google Patents](https://patents.google.com/patent/US4052740A/en) | Description | The modulating signal's second harmonic added at set phase and amplitude before FM cancels the J2 sideband, "virtually zero"; no dB figure. Tape recorders |
| S5, S6 | E. de Boer, US 4,223,282 (Philips, 1980). [Google Patents](https://patents.google.com/patent/US4223282A/en) | Description | J2 cancelled by adding the first-order lower sideband before a symmetrical limiter |
| E2 | US 4,660,097 (Philips; Immink, Aarts, Kahlman). [Google Patents](https://patents.google.com/patent/US4660097A/en) | Description | EFM low-pass 1.5–2 MHz (1.75 MHz), pre-emphasis at 500 kHz, 23 dB; no EFM level |
| S6 | US 4,864,427 (Pioneer). [Google Patents](https://patents.google.com/patent/US4864427A/en) | Description | EFM "at a level under approximately 1/10 or less" of the video carrier; no method |
| S6 | J. Isailović, *Videodisc Systems: Theory and Applications*, Prentice-Hall, 1987; archive.org loan | pp. 236, 255, 384 | Sound carriers −26 dB, "6 dB higher before limiting: 20 dB below the unmodulated carrier"; one-sided components "reduced 6 dB in the limiting process". **Supports** decision 5. p. 384: digital audio "26 dB below the main carrier", citing Immink, who gives −22 dB |
| S6 | Pioneer, *Tuning Fork* service magazine Nos. 6–8, archive.org `pioneer-tuning-fork` (open) | No. 6 p. 50, Fig. 5; No. 7 Figs. 35, 36; No. 8 p. 23 | "The adding rate of video carrier and sound carriers has been set at 10:1"; the carriers drawn 26 dB below the video. EFM "a little higher than the analog sound carriers"; a measured EFM spectrum in mV (no RBW or detector) |
| S6 | Badger & Allen 1982, as below | p. 2 | "The audio subcarriers are symmetrically double-edge pulsewidth modulated on the main carrier at a level of 20 to 26 db below the unmodulated video carrier". The range is read here as the setting before the limiter and the recorded line after it (*inferred*; their Figs. 4 and 5 are not legible in the scan) |
| Phase 9 | R. Badger, J. Allen (Pioneer Video), "The audio side of the laser videodisc", AES 72nd Convention, preprint 1935 (1982). [PDF](https://vidachestvo.ru/images/1/19/Pioneer._The_Audio_Side_of_the_Laser_Videodisc.pdf) | §4, pp. 6–8 | "Typical discs have peak to unweighted peak video carrier to noise ratios (VCNR) between 58 and 63 db, producing a video signal to noise ratio between 38 and 43 db"; "ACNR and VCNR vary slightly depending on disc format and the track radius". Measurement bandwidth not stated. Wow and flutter "typically below .1%" |
| S10 | US 4,422,103 and US 4,425,583 (Universal Pioneer). [Google Patents](https://patents.google.com/patent/US4422103A/en), [Google Patents](https://patents.google.com/patent/US4425583A/en) | Description | Time-base variation "as much as 20 μs… during one revolution"; requirement "10 ns or less"; after the tangential mirror, residual "no more than 1 μs" |

### Approximate figures from the final search

Where no LaserVision figure exists, these give an exact figure for a
neighbouring case (another wavelength, system or disc type) or a design
range. Each row says how it carries over. Quotes were read in the source;
figure readings are by eye and good to about ±2 dB. Values marked
*derived* are worked out here, not stated by the source.

| Stage | Source | Location | Figure | Carry-over to LaserVision |
|-------|--------|----------|--------|---------------------------|
| S11 | H. Satoh, K. Ikeda, Y. Kinoshita, T. Odaka, O. Sasaki (Toshiba), 「高精細ビデオディスクの信号伝達特性」 (Signal characteristics of high-definition video discs), *J. ITE Japan* 44(10), 1376–1382 (1990). J-STAGE | p. 1377; Fig. 2 p. 1378; p. 1379 | 670 nm, NA 0.6, 1.16 µm pitch. Aberration-free calculated signal about −7 dB at 2 MHz and −17 to −18 dB at 15 MHz (Fig. 2); measured "−16から−23dB" over 11–15 MHz, "約3dB低い" than the calculation | 15 MHz is `ν/fc` = 0.62, close to the 802 /mm point (0.634). Calculated roll-off 2→15 MHz about −10.5 dB; S11 model −12.2 dB (−10.6 dB uniform). Agrees within the reading error; cannot separate uniform from Gaussian-once |
| S11 | Goodman, *Introduction to Fourier Optics*, circular-pupil incoherent OTF | — | Uniform pupil `(2/π)[acos x − x√(1−x²)]` = 0.2507 at x = 0.634 (*derived*) | Matches the S11 integration for a uniform pupil (0.2507), so the method is right; the Gaussian-once value 0.2136 follows from the same integration |
| S12 | Sony CXA1753M "I-V Photo IC for CD Player", datasheet E93537A79-TE | p. 2 | −3 dB 2.5–3.0 MHz typ | CD-only class; too slow for the 7.6–9.3 MHz carrier, so a lower bound on what PA0037 is *not* |
| S12 | N. Fukunaga, M. Yamamoto, M. Kubo, N. Okabayashi (Sharp), "Si-OEIC (OPIC) for optical pickup", *IEEE Trans. Consum. Electron.* 43(2), 157–164 (1997), doi:10.1109/30.585534 | Abstract only | Cut-off 18.4 MHz at 780 nm, 21.1 MHz at 635 nm | PA0037 must pass at least the 13–14 MHz inner-radius cut-off; parts of this era suggest a −3 dB point of roughly 15–25 MHz (*derived*). As a single pole at 15–20 MHz: a few tenths of a dB at 8–9 MHz |
| Phase 9 crosstalk | M. Kondo (1993), as above | Abstract; Figs 3, 4b pp. 638–639 | 780 nm, NA 0.5: "minimum cross talk level was −40 dB" at 1.4 µm spacing; about −50 to −55 dB at 1.65 µm; slope about −37 dB/µm. "The average information track spacing in CD and LD is 1.6 to 1.67 µm" | `λ/NA` is 1.56 µm there and 1.58 µm for LaserVision, so 1.67 µm pitch ≈ 1.65 µm in Kondo: about −50 dB on track, about +4 dB worse per 0.1 µm off-track (*derived*). Long pits, elliptical beam, truncation below LaserVision's |
| Phase 9 crosstalk | Satoh et al. (1990), as above | p. 1379; Figs 6–9 pp. 1379–1380 | At the carrier: calculated "−42dB以下" and measured "−40dB以下" relative to the read signal at 1.16 µm pitch. Pit width 0.2–0.4 µm and ±10 % depth change it by under 1 dB. Not monotonic in pitch (sidelobes) | `pitch·NA/λ` is 1.04 there and 1.06 for LaserVision: about −40 dB relative to the carrier on track |
| Phase 9 noise | IEC 60857 Amendment 2 §13.1.5, Figure 25 | Figure notes | "RBW 30 kHz VBW 30 kHz" for RF spectrum levels | The only LaserVision document naming an RBW. Badger & Allen's 60 dB VCNR read in 30 kHz gives 34.8 dB in 10 MHz (*derived*), matching Isailović §6.5.1's "about 35 dB in 10 MHz"; so 30 kHz is taken as their bandwidth (inferred) |
| Phase 9 noise | BBC RD 1986/01 Fig. 9(f), "Spectrum off flat silvered disc – no data recorded (noise)" | Fig. 9(f) | About −13 to −20 dB (arbitrary reference) from 0 to 5 MHz, then about −2 dB/MHz to −63 dB at 24 MHz; frequency scale assumed 5 MHz/div from Figs 9(a)/(b) | Disc noise through a real LaserVision pickup falls with the readout MTF, reaching the `2NA·v/λ` cut-off near 20–25 MHz: consistent with spatially white roughness filtered by S11. Then the temporal noise density scales as 1/v, about 4.2 dB higher at 55 mm than at 145 mm (*derived*, unsourced) |
| Phase 9 noise | Isailović 1985 §6.5.1, Figs 6-11, 6-14 | §6.5.1 | Noise slope about 0.7–0.9 dB/MHz (schematic lines). "The slope of the curve can be considered to be the result of the MTF of the read lens" | Trend only |
| Phase 9 noise | M. Ojima, A. Arimoto, N. Chinone, T. Gotoh, K. Aiki (Hitachi), "Diode laser noise at video frequencies in optical videodisc players", *Appl. Opt.* 25(9), 1404–1410 (1986), doi:10.1364/AO.25.001404. [Abstract](https://opg.optica.org/ao/abstract.cfm?uri=ao-25-9-1404) | Abstract | RIN limit below 6×10⁻¹⁴ Hz⁻¹ (−132.2 dB/Hz) in a practical player | For a diode-laser player. Laser-limited C/N about 78 dB in 30 kHz at modulation 0.5 (*derived*), about 18 dB below disc noise. No HeNe RIN found (the LD-V4300D uses a diode) |
| S10 | Isailović 1985 §3.7.4, Fig. 3-47 "Tangential open loop gain" | Fig. 3-47 | 50 dB plateau from about 3 Hz, 70 dB peak at the 30 Hz rotation rate, −12 dB/oct above the mirror resonance, 0 dB at a few kHz; band "Statistical amplitude of time errors" falling about −12 dB/oct to about 1 kHz. "Bandwidth… limited in practice to approximately 1.6 kHz" | Residual = error/(1+G). 10 µs at 30 Hz → about 3 ns after 70 dB. If the −12 dB/oct envelope is anchored at 10 µs at 30 Hz: 2.5 µs at 60 Hz, 0.63 µs at 120 Hz, about 10 ns at 1 kHz before correction (*derived*; the anchor is not stated) |
| S10 | US 4,005,260 (US Philips, 1977). [Google Patents](https://patents.google.com/patent/US4005260A/en) | Description | Mirror response flat below "a first limit frequency, corresponding to the speed of the record carrier", then "-12 dB/octave"; line frequency "strongly damped" | Shape only |
| S10 | US 4,468,709 (Olympus, 1984). [Google Patents](https://patents.google.com/patent/US4468709A/en) | Description | CCD TBC "variable delay time from 35 μsec. to 70 μsec." (±17.5 µs); residual "about 80 nsec" with H-sync control, "about 5 nsec" with burst | An electronic TBC's range and residual for an optical videodisc player |
| S10 | US 4,425,583 (Universal Pioneer), as above | Description | Mirror errors "can occur at the repetition rate of the vertical retrace time (60 Hz…)" | A 60 Hz residual line from the burst-less vertical interval |
| S8 | F.H. Dill, J.M. Shaw, "Thermal effects on the photoresist AZ1350J", *IBM J. Res. Dev.* 21(3), 210–218 (1977). [bitsavers](http://bitsavers.trailing-edge.com/pdf/ibm/IBM_Journal_of_Research_and_Development/213/ibmrd2103B.pdf) | p. 212; Figs 1, 2 | At 404.7 nm, 70 °C prebake: A = 0.89 µm⁻¹, B = 0.077 µm⁻¹, C printed as 0.28 cm²/mJ. Development rate about 100 nm/s fully exposed to about 0.1 nm/s at M = 1 (Fig. 2, log scale) | Wrong wavelength (the recorder used about 458 nm, below). C may be a ×10 misprint: Fig. 1's bleaching time fits about 0.028 (*derived*) |
| S8 | D.J. Kim, *Characterization and Modeling of Positive Photoresist*, PhD dissertation, UC Berkeley, UCB/ERL M84/65 (1984). [PDF](https://www2.eecs.berkeley.edu/Pubs/TechRpts/1984/ERL-m-84-65.pdf) | App. C Table IV p. 127; eq. 3.2.4 p. 44; p. 4 | 1350J at 436 nm, 70 °C prebake: A = 0.55 µm⁻¹, B = 0.045 µm⁻¹, C = 0.013 cm²/mJ; `R = R1(1 − M·e^{−R3(1−M)}) + R2·M·e^{−R3(1−M)}`, R3 = 7.4 (R1 about 0.2 µm/s; R1, R2 last digits illegible). Unexposed "below 1 nm/sec", exposed "above 200 nm/sec" | The nearest measured set to the recorder line. Absorption at 458 nm is lower, so A and the clearing dose differ |
| S8 | A.H. Firester et al., "Optical recording techniques for the RCA VideoDisc", *RCA Review* 39(3), 427–457 (1978). [PDF](https://www.americanradiohistory.com/ARCHIVE-RCA/RCA-Review/RCA-Review-1978-Sep.pdf) | pp. 437, 445, 452 | AZ1350B, He-Cd 442 nm: development nonlinearity γ = 2 to 2.5; R1 = 100–200 nm/min, erosion R2 = 2–10 nm/min, "typical VideoDisc recording conditions" | Same resist family and a similar line; model inputs given as typical, not fitted |
| S8 | US 4,152,726 (Sony, 1979). [Google Patents](https://patents.google.com/patent/US4152726A/en) | Description | Video master at 1800 rpm, one NTSC frame per turn: "argon gas laser… wavelength of 4579 angstroms" on "AZ-1350J" 1.0 µm thick | Recorder line: argon 457.9 nm. DiscoVision (US 4,456,914) says only "argon ion laser"; the Philips LHH0400 CD master recorder also uses 457.9 nm (product literature, [dutchaudioclassics](https://dutchaudioclassics.nl/philips_lhh0400-cdmaster-recording-system/)). Isailović App. 2.2's 60 mJ/cm² clearing dose is at 350 nm (krypton) |
| S9 | US 4,230,915 (US Philips; Dil, Jacobs; priority 1978). [Google Patents](https://patents.google.com/patent/US4230915A/en) | Description, Figs 2, 3, 7 | Wall angle, from the normal to the surface: "of the order of 45° to 50°… acceptable… 30° to 65°". `w_eff = w − d_g·tanθ` (width at the land plane minus the slope), example w = 625 nm, θ = 45°, d_g = 135 nm → 490 nm. Width "at the inner area… for example 800 nm, at the outer area, for example 500 nm" (per US 4,118,734, variable-width tracks) | A Philips design value, not a measurement. With 0.12 µm depth and 45°, top and floor widths differ by 0.24 µm: 0.6 µm at the land is about 0.48 µm at half depth (*derived*). The 0.4/0.6 µm conflict may be width measured at different heights or radii |
| S9 | US 4,930,116 (US Philips). Google Patents | Description | Repeats 45–50°; "the wall steepness increases with an increase of the developing time" | Links wall angle to S8 development time |
| S9 (analogous) | JVC US 4,655,876; Toshiba US 5,459,712. Google Patents | Description | Glass master pits about 0.1 µm deep, walls "45 degrees with the horizontal" (JVC); "actual pit in the range of 30° to 60°" (Toshiba, DVD era) | Same range as the Philips patent |
| S9 | Kloosterboer, Lippits, Meinders, "Photopolymerizable lacquers for LaserVision video discs", PTR 40(10), 298–309 (1982). [PDF](https://www.americanradiohistory.com/Archive-Company-Publications/Philips-Technical-Review/80s/Philips-Technical-Review-1982.pdf) | p. 302; p. 290 | The base diacrylate gives "strong polymerization shrinkage, amounting to about 15% of the volume"; production mixes add a low-shrinkage monomer. 2p cures at room temperature, so "no thermal shrinkage after curing" | 2p (European discs): at most about 5 % (isotropic) to 15 % (all normal to the layer) of the 120 nm relief, 6–18 nm, as an upper bound (*derived*) |
| S9 (analogous) | C. Hougum et al. (GE Plastics), "Addressing issues in the manufacture of optical discs", *SVC 39th Annual Technical Conference Proceedings*, 313–315 (1996). [PDF](https://www.svc.org/clientuploads/directory/resource_library/96_313.pdf) | Table 1 | CD stamper bumps 157.2 nm (30 mm) and 150 nm (50 mm); moulded pit depths 107.5–148.1 nm over six conditions: 72–96 % depth transfer, poorer at the outer radius except when optimised | Injection moulding (NTSC discs): 5–25 % depth loss plausible; LaserVision's wider, shallow pits fill more easily (*derived*) |
| S13 | TI ADS825 datasheet, SBAS069B (2002). [ti.com](https://www.ti.com/lit/gpn/ADS825) | pp. 2–4, 8–9, 12 | Recorded in [S13](s13-rf-capture.md#open-items) | Exact |
| S13 | Cyclone IV Device Datasheet CYIV-53001-1.3 (2010), Table 1–25 | p. 1–24 | PLL regular-I/O output jitter 75 mUI peak-to-peak (10⁻¹² probability, "14 sigma") for FOUT < 100 MHz | At 80 MHz, about 0.94 ns p-p, about 67 ps rms (*derived*, worst-case bound) |
| S13 (analogous) | ECS-3225MV and SiTime SiT8008 oscillator datasheets | Stability tables | 3.3 V SMD 50 MHz class: ±20 to ±100 ppm total stability, ±50 ppm typical option | DE0-Nano Y1 has no part number in Terasic's schematic ("50MHZ" only); ±50 ppm adopted as approximate |

**Not found in any accessible source, even approximately:** a pressed
LaserVision pit's wall angle or width profile (masters are measured: Dil &
Wesdorp, above); AZ 1350 constants at 457.9 nm; pit-scale change from
electroforming; crosstalk measured against tracking offset; magnitudes at
harmonics of the rotation rate; the PA0037 datasheet. Each is measurable (a
DdD capture for timing and the OEIC; an AFM of a disc for the pit).

## Not read

The order in which to acquire these, with links, is in
[source-acquisition.md](source-acquisition.md).

| Source | Access | Expected to cover | Resolves |
|--------|--------|-------------------|----------|
| J.H.T. Pasman, J.F. Olijhoek, W. Verkaik, "Developments in optical disk mastering", Proc. SPIE 529, p. 62 (1985), doi:10.1117/12.946433 | Paywalled; on archive.org loan (`thirdinternation0529inte`), checked only for LaserVision levels (none: DOR pregroove mastering) | Mastering | S8, S9 |
| P.E.J. Legierse, "Mastering technology and electroforming for optical disc systems", Trans. Inst. Metal Finishing 65, 13 (1987) | Paywalled | Mastering and electroforming (cited by Legierse & Pasman) | S9 replication fidelity |
| F.H. Dill, W.P. Hornberger, P.S. Hauge, J.M. Shaw, "Characterization of positive photoresist", IEEE Trans. Electron Devices 22(7), 445 (1975) | Paywalled | The A, B, C exposure model | S8 resist constants (method only; the constants depend on the resist and wavelength) |
| J.F. Olijhoek, T.H. Peek, C.A. Wesdorp, "Mastering technology for the Philips optical disc systems", Electro '81 | Citation only | Mastering | S8, S9 |
| H. Vaanholt, "The coding format for composite PAL video signals and stereo sound in the LaserVision optical videodisc system", 4th Int. Conf. on Video and Data Recording, Southampton (IERE, 1982), pp. 351–365; reprinted in *Selected Papers from the First–Fourth International Conferences on Video and Data Recording*, IERE 1984, ISBN 0903748541 | Snippet view only (Google Books 1cAsAQAAIAAJ); "spectrum analyser" on p. 356 | Subcarrier levels and limiting (PAL); possibly the analyser reading (decision 6) | S6 |
| M.R. de Haan & C.H.F. Velzel, "Nonlinear frequency mixing in optical videorecording", Philips Res. Rep. 32 (1977); cited as p. 341 by Velzel and p. 436 by Jacobs | Not sought; the citations' page numbers disagree | Intermodulation and the video-band products against the duty cycle | S11 replica (outliers P8, PAL-R3); S8 exposure (P4) |
| M.R. de Haan, IERE Conf. on Video and Data Recording, Birmingham (July 1976) | Not sought; may be reprinted in the IERE *Selected Papers* (ISBN 0903748541), as Vaanholt | Choice of carrier and subcarrier frequencies to avoid cross products (Bouwhuis & Braat) | S8; S11 replica |
| J.G. Dil & B.A.J. Jacobs, J. Opt. Soc. Am. 69 (July 1979), cited as in press | Not sought | Rigorous diffraction by grooves the size of a video disc's: orders and phase depth in both polarisations, "experimentally verified" (Dil & Wesdorp) | S11 vector departure (outliers G5, R5); S9 pit shape |
| M.J. Beesley & J.G. Castledine, Applied Optics 9, 2720 (1970) | Not sought | Exposure of positive photoresist by laser lines (cited by Jacobs) | S8 resist constants |
| D.W. Widmann & H. Binder, IEEE Trans. Electron Devices 22, 467 (1975) | Not sought | Development rate against exposure (Dil & Wesdorp's linear rate) | S8 development |
| Laub, IEEE Trans. CE-22, 258 (1976); Bricot et al., IEEE Trans. CE-22, 304 (1976) | Not sought | Other optical video-disc systems in Bögels's issue | S11 cross-check |
| W.R. Roach et al., RCA Review 39, 472 (1978) | Not sought; the volume is on worldradiohistory.com | Diffraction of light by rectangular pits (cited so by Dil & Wesdorp) | S9 pit shape (method) |
| Player service manuals | Varies | RF test-point response, player RF low-pass filter | S12 player profiles |

**Sought and not obtained.** Legierse 1987 and Pasman et al. 1985: no open
copy found on publisher pages, Scilit, author and institutional
repositories or archive.org (outliers plan Task 5.1). Pasman et al. is in
SPIE 529 on archive.org loan, checked and without LaserVision levels.
Isailović's "MTF compensator for digital videodisc recording systems"
(Optica '80, Budapest, 1980; his §2.6 reference [10]) was not found. For
recorder documentation, US 4,616,356 and US 4,225,873 were found and read
(above); no Philips or Pioneer LaserVision master recorder's manual was
found, and the Philips LHH series pages found cover CD mastering (LHH0400)
only. Task 5.2 found no PA0037 datasheet and no LD-V4400, CLD-V2800 or
LD-V8000 service manual online ([S12](s12-player-front-end.md#open-items)).

None of these is needed to implement the ideal disc. Each `unsourced-ideal`
row in the [parameter register](parameter-register.md) names its candidate
here.
