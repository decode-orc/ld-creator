# NTSC model outliers — register and investigation plan

Every place where the NTSC implementation does not agree with its
prediction, its own mathematics, the IEC standard, a source, or a real
disc capture, and the phased plan to settle each one.

The evidence stays where it is recorded:

- results: [ntsc-round-trip-metrics.md](ntsc-round-trip-metrics.md);
- decoder discrepancies: [ld-decode-findings.md](ld-decode-findings.md);
- stage notes, open items and parameter register: [disc-model/](disc-model/README.md).

This document indexes those records and does not repeat the derivations.
It covers the whole NTSC chain: video (S1–S14), analogue audio (A1–A4) and
EFM (E1–E2).

Scope: NTSC, with PAL in its own section of the register ([PAL](#pal)).
The `.lds`/`.ldf` outputs, run time, and the HLD non-goals (player servo
dynamics, CVBS-domain impairments) are not outliers.

---

## Classes

| Class | Meaning |
|-------|---------|
| **M** | Mathematics or standard: the implementation, or a value derived for it, departs from the IEC standard or from its own derivation |
| **P** | Prediction: a result on model RF that the stage notes predicted wrongly, or that is still unattributed |
| **R** | Real disc: the model disagrees with a real capture, or with a measured figure in the literature |
| **G** | Gap: a number or a piece of physics that no source supplies, so the stage uses an ideal value, a declared reading or a single-source value |
| **D** | Documentation: two documents, or a document and the code, disagree |

An outlier is **open** until it is explained, corrected, or recorded as a
`calibrated` register row checked on data it was not fitted to. Deviations
accepted by a recorded decision are listed separately ("Accepted
deviations") and are not reopened unless a later result depends on them.

---

## Register

### M — mathematics and the standard

| ID | Stage | Outlier | Evidence | Settled by |
|----|-------|---------|----------|------------|
| M5 | S11 | The real-disc plan's Phase 2 is done: the Bessel null (2.1), the readout invariants (2.2), convergence (2.3; the neighbour-crosstalk tolerance corrected from 1.3 to 1.4 %) and the RCWA bound (2.5) are recorded in the S5, S7 and S11 notes. Task 2.4 has read Hopkins 1979: the pupil weighting applies once, as modelled; his Fig. 13 is reproduced within 0.0035 rms, and Fig. 14 within 0.015 for duty cycles of 0.45–0.62 but not below (null at 0.34 against 0.38). The RCWA bound exceeds the plan's thresholds (up to 3.6 dB in the fundamental, +8 to +96 % in the mean's slope) and the user accepted the scalar model with the bound recorded | [S11 note](disc-model/s11-optical-readout.md), "Bound on the scalar approximation", "Convergence", "Against the Philips papers" | Why the model's intermodulation null lies at a lower duty cycle than Hopkins's (his pit profile, or tracks of the same period) |

### P — predictions refuted or unattributed on model RF

The decoder classes and their evidence are in
[ld-decode-findings.md](ld-decode-findings.md). The items below are listed
because settling each one decides whether the **model** has to change.

| ID | Stage | Outlier | Evidence | Settled by |
|----|-------|---------|----------|------------|
| P1 | S6, S11 | AV1, video unchanged by audio and EFM, is refuted on every model disc and confirmed on the carrier diagnostic (CAV 55 mm with EFM: C3a +7.2 %, C3p −6.0°, F3d +25 ns; CAV 145 mm analogue: P1 +1.06 IRE), from the 2f_c ± f_a sidebands and deep slice levels. On real discs the 2f_c − f_I and 2f_c − f_II products are seen, 2–11 dB below the model beyond 65 mm, but their effect on the video is not: the captures' blank lines (video SNR 35.8–44.9 dB) are cleaner than the model's ideal disc with EFM (36.9–38.2 dB), and the carrier falls 0.0–0.4 dB on EFM peaks against the ideal disc's 2.7 dB. Candidates: shallower slice levels on real discs (R2), or a readout of the duty cycle unlike the linear model's. The readout tested (HLD open-points plan Task 5.4): phase pits of 0.4–0.8 µm move the carrier on programme EFM peaks from −0.31 to +2.76 dB (stripes −2.69 dB), so 0.4 µm pits match the captures' −0.01 to −0.41 dB, but every phase-pit readout leaves the blank lines noisier than the stripes (34.1 dB at 0.4 µm, 36.9 dB stripes), never the captures' 35.8–44.9 dB. The video effect is not the readout's | metrics "Levels, BLER and products on real discs (outliers plan Phase 3)"; S6 note, item 3 | R2 (the slice levels real discs are recorded with) |
| P3 | S9, E2 | At the §12.2.2 noise limit, BLER is 7.0 × 10⁻² (CAV 55) and 4.75 × 10⁻² (CLV): beyond the recommended 3 × 10⁻², inside the 8 × 10⁻² limit. No capture is near that limit: every capture is at or past the model's noiseless floor (video SNR 35.8–44.9 dB), where the model reads 0–2.2 × 10⁻⁴, and reads 3.1 × 10⁻⁴ to 1.8 × 10⁻² (7.0 × 10⁻² on the Highlander opening): errors the model's noise does not make. **Narrowed by the defects** (HLD open-points plan Task 3.2): each dropout adds about one errored block, about 4 × 10⁻³ of BLER per dropout a frame. At the captures' rates that accounts for Bambi (4 × 10⁻³ at 0.92 a frame, against its 1.0–14 × 10⁻³), and not for Dolby (1 × 10⁻³ against 1.1–1.8 × 10⁻²), Cinderella (4 × 10⁻⁵ against 2.5 × 10⁻³) or the Highlander opening (1.3 × 10⁻⁴ against 7.0 × 10⁻²): their errors are the player's, or defects shallower than the survey's 0.2 threshold | metrics "Impairments with audio and EFM"; metrics "Levels, BLER and products on real discs (outliers plan Phase 3)"; metrics "Dropouts (HLD open-points plan Task 3.2)" | A capture near the §12.2.2 noise limit; for the discs defects do not explain, the same disc on a second player, or a dropout survey below the 0.2 threshold |
| P4 | S8 | U5, cutting exposure. Through the full readout (Task 2.4), the RF's burst-referred chroma (reference demodulator) is +4.4 to +5.2 % at every threshold and ld-decode follows it only at θ ½ and 0.45; With the reference fitting the FM and both sides compared as ratios (HLD open-points plan Task 5.7), the derivation predicts the reference's C1 within 0.4 % at θ ½ and 0.45 and for both cutting spots, and 0.5–2.6 % too high at θ 0.4, 0.55 and 0.6; C1b within 0.32 % at θ ½ and 0.45 and up to 1.7 % elsewhere. The recorder aperture corrector of US 4,616,356 (S8 `aperture_corrector: cosine`, Task 5.3) does not remove it: at 55 mm, θ ½, the RF's C1 goes from +12.4 to −7.9 % and its C1b stays +3.8 % (reference demodulator; −7.4 and +6.3 % predicted), while ld-decode reads C1 +4.3 % and, at θ 0.45, B1 −39 % | metrics "Disc impairments through the full readout", "Recorder aperture corrector", metrics "The fitted reference demodulator"; findings U5 | A capture of a disc whose mastering parameters are known; recorder documentation of the corrector (Jacobs 1978 and Dil & Wesdorp 1979, read, do not mention one) |
| P5 | S9, S10, S11 | U6, pit geometry and focus. With the reference dividing by S13's DdD filter (HLD open-points plan Task 5.2), the derivation predicts the reference's C1 for the four pit geometries within 0.15 % and their delay within 1.7 ns; the 3.3–4.5 % of Task 5.7 was the capture filter the reference left in. S11 realises the linear H to 0.1 % up to 12.75 MHz, and S13 the netlist's filter to 0.01 % | metrics "Disc impairments through the full readout"; findings U6 | Settled: the [HLD open-points plan](hld-open-points-plan.md), Task 5.2 |
| P6 | — | The reference demodulator departs from its own algorithm and from the model RF in three places (HLD open-points plan Tasks 5.2, 5.3, 5.8). Under tilt its frame decode reads the chroma–luma delay 9.5 ns longer than `Demodulate` on the same pit edges as a periodic line (NTSC 10 mrad: +38.9 against +29.4 ns; ld-decode +29.2 ns, the model RF's), and scatters ±5 ns from frame to frame on a noise-free disc. On PAL at 55 mm both decoders read 2.5–2.7 ns more than the periodic-line derivation (+26.9 and +19.8 ns against +24.2 and +17.3), within 0.2 ns of each other. On NTSC surface noise at 145 mm (46 dB) it fails line by line (per-line rms 4.2 IRE at the median, 16 IRE at the 90th percentile; video SNR 20.7 against 30.1 dB predicted), where PAL's 145 mm run reads the prediction. Its fit adds 11–16 % to the noise below 0.5 MHz of video against the instantaneous frequency (NTSC CLV), and its SNR falls 0.7–1.7 dB short of the one-sideband model at 55 mm | HLD open-points plan, Results of Tasks 5.2, 5.3 and 5.8. Measured on the demodulator's Python implementation; the C++ `reference-demod` that replaced it has not been measured on these runs | The three measurements repeated with `reference-demod`; then a frame-length RF of one repeated line, and `DecodeFrame`'s padding (`kPadS`) and rate varied, which are constants of `reference-demod` and need a rebuild to vary; the 145 mm noisy decode traced line by line |
| P8 | S11 | U8: the scalar phase-pit model overstates the video replica. Real EFM-free discs carry it with the model's sign but 2.8–12.6 dB below 0.4 µm phase pits on GGV1069 (5.6–15.4 dB below 0.5 µm), falling with radius at a fifth to a half of the model's rate; other discs read −16 to −48 dB re carrier per MHz, one with the opposite sign. The RCWA bound moves the replica the other way. ld-decode's width-dependent chroma (C1 +0.9 % at 0.4 µm to −36.9 % at 0.8 µm) is its response to a replica real discs do not carry at that strength; GGV1069's replica is about 11 dB below the 0.6 µm RF's. Candidate cause: a pit length bias set by the recorder, which Velzel 1978 and Bouwhuis & Braat 1978 give as a way to cancel such products. With 0.5 µm pits one constant bias of −134 to −144 nm per capture gives GGV1069's level and slope to 0.4–1.7 dB rms (7.6–8.4 without) and Dragon's Lair DS1's to 0.7 dB; it does not explain Computer Graphics Special's sign | metrics "Readout outliers on real discs (outliers plan Phase 4)", Task 4.2; findings U8; [S11 note](disc-model/s11-optical-readout.md#calibration-against-measured-data) | The duty cycle of a disc: RF cut at θ near 0.6 with 0.5 µm phase pits against GGV1069, and the products at f_c ± f_I on captures; de Haan & Velzel 1977. The pit shape: an AFM of a pressed disc, or Legierse 1987; a crossed-grating calculation |
| P11 | — | The decoder-side items: U1–U4 (chroma level, chroma-to-luma delay, 3–4.2 MHz, differential phase), A1 (audio response above 10 kHz, a decoder characteristic) and A2 (THD+N and noise 4–13 dB above the reference). The catalogue's four test-signal discs (GGV1001, Video Essentials, vidtuningfork2, GGV1069 side 2) carry the VITS but document no recorded values, so none attributes U1–U4; the findings record what disc would settle each | findings, "Unattributed discrepancies"; metrics "Readout outliers on real discs (outliers plan Phase 4)", Task 4.4 | A test disc that documents its recorded values (Task 6.3's rerun leaves the items as recorded) |
| P12 | — | The reference demodulator at the §9.2.2 blanking edge 8.15 MHz read C1 26.3 % low against its own baseline (55 mm): its inverse readout's floor cut the VIRS chroma's upper sideband, and without S13's filter divided out the edge's reading depended on the floor. Dividing by the filter, with a floor of 0.02, the edge reads within 0.05 % of 8.10 MHz. PAL's edges read as its nominal carrier | [HLD open-points plan](hld-open-points-plan.md), Task 5.1 | Settled: the [HLD open-points plan](hld-open-points-plan.md), Tasks 5.1 and 5.2 |

### R — real discs and measured literature

| ID | Stage | Outlier | Evidence | Settled by |
|----|-------|---------|----------|------------|
| R1 | S6, S11, S12 | Analogue subcarrier levels, capture minus model (Task 8.3: −1.2 to −4.3 dB; tolerance ±1.5 dB). Phase 3 explains it on the discs with EFM: the recorded level, read from the carrier's AM, is within 0.1–1.1 dB of the standard on Bambi, Cinderella, The Great Pyramid and Dolby, and the readout is flatter than the IEC reference, by 2.5 dB (read minus recorded) and about 3 dB (sync tip → blanking) on CLV. On GGV1069 it is not: the disc records about 2.2 dB low on all five captures (decomposition constant −2.18 ± 0.32 dB; AM −2.2 to −3.4 dB), and the remaining readout term (k = 0.46 ± 0.12 of what the capture's own carrier-band slope implies; held out within 0.43 dB rms) is not explained by one readout: the two readout estimates differ by up to 1.3 dB, and an NA fitted to the levels fails the chroma. Players: LD-V4300D repeatable within 0.2 dB over 2019–2025; LD-V4400 +0.53, CLD-V2800 −0.65 dB. Task 4.1 fits the chroma per player with an NA and a curvature about the carrier (`S11.player_readout_fit`, 0.23–0.28 dB held out). Applied to the model, that readout halves the levels' spread over radius and players (SD 0.82 to 0.40 dB): its NA_eff carries the radius dependence. It leaves a constant that depends on the players' response between 2.3 and 4.5 MHz, below the fit's range: −4.3 dB with the gain extended to the subcarriers, −1.2 dB without it, −1.8 dB (SD 0.37 dB) less the recorded level from the AM | metrics "Levels, BLER and products on real discs (outliers plan Phase 3)"; metrics Task 8.3; metrics "Readout outliers on real discs (outliers plan Phase 4)"; [HLD open-points plan](hld-open-points-plan.md), Task 5.6 | A measured player response from 2.3 to 4.5 MHz (G3) |
| R2 | S6, E2, S12 | The EFM, against the subcarriers recorded on the same disc, is 3.5–4.2 dB below the model on every CLV disc (Bambi, Cinderella at every playing time, The Great Pyramid, Terminator 2, the Highlander opening) and 1.7–1.8 dB on CAV (Dolby, cat-a-log). The model's readout reads 0.45 and 2.3 MHz nearly alike. A peak or quasi-peak Figure 25 detector would record the EFM 2.2–2.5 dB below the rms reading, but Immink, Hoogendijk & Kahlman's "approximately -22 dB" lies nearer the rms reading, and the user kept rms (decision 6; accepted deviations). That leaves the EFM recorded low against the subcarriers, or a player roll-off from 2.3 to 0.45 MHz, not yet separated | metrics "Levels, BLER and products on real discs (outliers plan Phase 3)" | A player's measured response from 0.45 to 2.3 MHz (G3), or a recorder's EFM level record; Task 5.2 found neither |
| R5 | S11 | Literature not reproduced: Bouwhuis Figs. 2.22–2.29 (about 1 dB above and 3–4 dB below; best 0.65 dB rms) and Fig. 3.28 (625 nm pits: model about 0.9, book 0.5–0.7, with the opposite trend in width), which the RCWA bound puts in the vector departure's direction (rigorous fundamental falling with width, up to 3.6 dB). Bouwhuis pp. 49–52 crosstalk: −29 dB in the book, −33.9 dB at best in the model (−40.1 dB without coma); Fig. 2.34 off by 14–37 dB rms with presumed parameters. Real CLV discs bound the crosstalk below −45 dB at 100–111 mm, so the book's −29 dB does not describe LaserVision discs; reproducing the figure is still open. Satoh's 2–15 MHz roll-off −10.5 dB against −12.2 dB; Kondo's "about 4 dB per 0.1 µm" not reproduced. Bögels 1976 measured crosstalk of −39.4 dB at 1.667 µm, falling smoothly with pitch and rising 3 dB per µm of defocus; the model on track gives −45 to −79 dB per neighbour, not monotonic, and reaches his level with a 0.2 µm offset. His measured roll-off is 0.06–0.13 below the model's in relative modulation; Bouwhuis & Braat 1978's is within 0.024 rms of the linear transfer | [S11 note](disc-model/s11-optical-readout.md), "Against Bouwhuis", "Bound on the scalar approximation"; [secondary sources](disc-model/secondary-sources.md); metrics "Readout outliers on real discs (outliers plan Phase 4)", Task 4.3 | The conditions of Bögels's crosstalk measurement (perhaps in SMPTE J. 86(2), 1977); Dil & Jacobs 1979 for the vector departure |
| R6 | S13 | The DdD filter: from 6.8 to 12.1 MHz the nominal netlist is 0.5–2.9 dB off one board's measurement, outside part tolerances. The model uses effective components fitted to that board (C404 1.77× nominal, C406 0.64×, C407 1.47×; the amplifier pole moved to 15.7 MHz against the datasheet's 29.4 MHz). The cause is unknown, and no second board has been measured | [S13 note](disc-model/s13-rf-capture.md#open-items); HLD §7 | A second board measured with a network analyser (requested in Task 5.4; none available) |
| R7 | S12, S13 | Calibrated rows checked on no held-out data: `S12.vlp830_fit` (all 24 points of Fig. 8) and `S13.filter_fit` (one board). `S11.vlp830_equivalent_optics`, held out on GGV1069, leaves 0.67–0.87 dB rms on four players (its own fit: 0.76 dB on BBC Fig. 6): a VLP830 does not describe these players, and `S11.player_readout_fit` does | [parameter register](disc-model/parameter-register.md); metrics "Readout outliers on real discs (outliers plan Phase 4)", Task 4.1 | `S13.filter_fit`: a second board (R6); `S12.vlp830_fit`: a measured player response (G3) |
| R8 | S5, S6, S11 | The FM's coherent second lower sideband is 13–18 dB below the model on the burst (0.94 MHz) and 3–19 dB on the 3.58 MHz packet (1.55 MHz), on every GGV1069 capture and radius. Something below 2 MHz removes it: a recorder's J2 compensation (accepted deviations) or the player; the player's low band is flat within ±1.5 dB from 20 kHz to 1.5 MHz (Task 4.2) | metrics "Readout outliers on real discs (outliers plan Phase 4)", Task 4.1 | A recorder's J2 compensation depth, or a player's measured response below 2 MHz; Tasks 5.1 and 5.2 found neither; Bögels 1976 describes the coding system without a J2 compensation |
| R9 | S10 | On CLV the once-around time-base error rises with radius (Bambi, LD-V4300D unit 1: 3.96, 5.43, 6.74 µs p-p at 58, 96, 124 mm). A fixed eccentricity on CLV gives 2e/v at every radius, so S10's geometry explains it with no single e. Explained on three of four players as a speed error δ at the rotation rate (Bambi side 1's five radii leave 0.009 µs), the same term as CAV's fixed-rate part; vidtuningfork2's player has none. The time-base model now carries a speed error at the rotation rate, which on CLV gives 2δr/v, linear through r = 0 (`time_base.sinusoid.us_pp_per_mm`). Its δ is fitted per player but does not hold from disc to disc: LD-V4300D unit 1's δ is −23 % and −54 % on Bambi's two sides and +86 % and −19 % on Cinderella's. Round trips with it on CLV change no mean beyond 0.11 % or 0.6 ns on either standard | metrics "Readout outliers on real discs (outliers plan Phase 4)", Task 4.4; metrics "Player profiles (HLD open-points plan Task 4.4)" and "Round trip with player profiles" | Where δ comes from (its angle on GGV1069 holds over three clampings but differs between players): the same CLV disc on a second player |
| R12 | S11, S12 | The readout of GGV1001 (player unknown) is not explained by an NA and a curvature about the carrier (0.71 dB rms, 1.36 dB worst; its curvature −1.49 dB against +0.6 to +1.5 dB on the known players), and Video Essentials fits only at NA 0.50, the fit's bound | metrics "Readout outliers on real discs (outliers plan Phase 4)", Task 4.1 | GGV1001's player identified, or its measured response (G3) |

### G — missing numbers and physics

These are the gaps that could explain an R or P outlier. Each names the
outliers it bears on. The gaps that explain no outlier stay as declared
ideals and are listed under "Accepted deviations".

| ID | Stage | Gap | Bears on | Settled by |
|----|-------|-----|----------|------------|
| G3 | S12 | The player's RF response. The PA0037 OEIC (LD-V4300D) is undocumented and modelled flat. BBC Fig. 8 falls below 50 kHz (−6.5 dB at 12 kHz), which is not modelled. The cosine equaliser of real players is not modelled. Measured on GGV1069 (Phase 3): the subcarriers' per-player term is +0.53 dB (LD-V4400) and −0.65 dB (CLD-V2800) against the LD-V4300D, whose three captures agree within 0.2 dB; the response from 2.3 to 0.45 MHz is not measured. Task 4.1 finds a symmetric gain about the carrier of +0.6 to +1.5 dB at ±3.58 MHz per player (`S11.player_readout_fit`), which a cosine equaliser would give; readout and player are not separated. On the LD-V4300D (+1.5 dB) the DdD taps before the RF EQ AMP, so there the gain is the readout's or the OEIC's, not the equaliser's (Task 5.2; S12 note); the other players' tap points are undocumented. Below 1.5 MHz the players are flat within ±1.5 dB (Task 4.2) | R1, R2, R8, R12 | A measured response: a modulated-laser test at the photodiodes (BBC Fig. 8's method), or the LD-V8000 service manual (the LD-V4300D's parent; sold by Photofact). Task 5.2 found no datasheet or manual online |
| G4 | S9 | Pit width: the sources give 0.4, 0.6 and 0.8 µm, and a SEM top width of 0.53 µm. On GGV1069 a width falling with radius (US 4,230,915) fits the readout no better than a constant width (within 0.01 dB), and no width brings the replica to the measured level. Wall angle (0° default, against a design 45–50°), depth transfer (1, against 0.72–0.96 for moulded CDs) and production depth (0.12 µm, against λ/4n = 103.7 nm) are unsourced for pressed discs. Masters are measured (Dil & Wesdorp 1979): 625 ± 15 nm at the top, 130 nm deep, walls about 45°, so 0.495 µm at half depth; Bögels 1976 states, without data, that pressing leaves the pits unchanged | R1, P1, P5, P8 | An AFM of a pressed disc; Legierse 1987 (not obtained in Task 5.1) |
| G5 | S11 | Scalar diffraction, with the walls' even part neglected (up to 0.013 of land at 802 pits/mm). A 1-D RCWA bound (validation plan Task 2.5) gives the vector departure for pressed pits read through the substrate: up to 3.6 dB in the fundamental and +8 to +96 % in the mean's slope, itself approximate (separable 2-D orders, normal incidence, vertical walls). Real discs carry the replica 3–13 dB below the scalar model at the source widths, the opposite way to the bound. Hopkins 1979 is scalar too, and gives no bound | R5, P8 | A crossed-grating calculation; Dil & Jacobs 1979 (rigorous grating theory checked by experiment; not yet sought) |
| G6 | S8 | Cutting: the spot (0.6 µm read as FWHM), the threshold (½), the recording NA and the resist constants at 457.9 nm are not separately sourced; Dil & Wesdorp 1979 give 457 nm and NA 0.7. The duty cycle is typically 55:45, 60:40 at most (Bögels 1976), and 0.05–0.07 from ½ on Jacobs's 1978 masters (derived), its sign not stated. Development nonlinearity and the second threshold are not modelled. The aperture corrector is an S8 option (off by default) in US 4,616,356's form; its 33 ns delay is the patent's NTSC figure, its gain is the inverse of the modelled spot's MTF, and no LaserVision recorder is known to have used it | P4 | Recorder documentation; de Haan & Velzel 1977 for the duty cycle |
| G7 | S9, S12 | Noise: Badger & Allen's VCNR bandwidth is inferred as 30 kHz, which Heemskerk 1978 calls customary. Measured on captures: the additive part is 60.9–69.2 dB CNR in 30 kHz, rising 6.5 dB from 55.5 to 96.2 mm on GGV1069, with a phase-only part on that disc (accepted deviations). The density's shape is measured by Bögels 1976: within 1 dB of the model at 145 mm; at 55 mm it falls more slowly, and the carrier-to-noise ratio rises 11.5 dB from 55 to 145 mm at 8.6 MHz against the model's 3.7 dB. GGV1069's 6.5 dB compares with 2.0 dB in the model. Disc noise does not depend on the pits in the model, as Heemskerk observed. Preamplifier or receiver noise was 13–15 dB below the disc's in the 1970s players (Heemskerk; Bögels); in a captured player it is unknown | P3, P7 | A capture's noise floor against frequency at several radii; a player's detector-noise measurement |
| G8 | S11 | Crosstalk against tracking offset is not measured; against pitch and defocus it is (Bögels 1976, conditions not stated; R5). Real CLV discs bound it (below −46.2 and −45.3 dB per neighbour at 100 and 111 mm) without detecting it; at 58 mm a CLV revolution is two fields, and on CAV still runs the time-base wander between reads sets a −14 to −18 dB floor on the per-line regression. Only the two nearest neighbours are read. The CAV adjacent-track shift (§4.19.2) is always zero, because the eccentricity phase is fixed to the disc | R5 | The conditions of Bögels's measurement; a time-base-corrected run-mate fit |
| G9 | S10 | Time-base error at harmonics of the rotation rate: measured on 25 excerpts (`S10.eccentricity_captured`, `S10.time_base_error`): 2nd harmonic 0.07–0.72 µs p-p, 3rd–10th ≤ 0.52 µs, servo wander 24–710 ns rms in 0.5–30 Hz. S10 now models them: `time_base.rotation_harmonics` (orders 1–10, the amplitude linear in radius), `time_base.wander` (64 lines, 1/f^α) and `time_base.speed_offset_ppm`, with five player profiles (four NTSC, one PAL), all `declared`. Held out on other discs and clampings, orders 3–10 hold to within ×2 on 8 of 10 sets and the wander's slope on the CAV discs; the speed error, the 2nd harmonic and the wander's level do not, since they depend on the disc and its clamping. ld-decode follows every profile without eccentricity with no mean change beyond 0.12 % or 0.6 ns, and U4 does not move | P11 (U4), R9 | Profiles that hold from disc to disc: the cause of the speed error per clamping (S10.profile, all players) |
| G11 | S9 | Dropouts and defects. Implemented: spots, scratches and defocused defects, with the shape and rates of the captures' survey (S9 note, "Disc defects"). The round trip with defects (metrics "Dropouts") confirms that a disc decodes as the ideal disc away from its defects, and that every carrier lost whole for 0.5 µs or more is detected; ld-decode's handling of the rest is in the [findings](ld-decode-findings.md#dropouts), D1–D7 | P3 | Settled: the [HLD open-points plan](hld-open-points-plan.md), Phases 1–3 |
| G13 | S10 | Loss of tracking and start-up ([signal-loss plan](signal-loss-and-artefacts-plan.md) Task 2.1; [findings](ld-decode-findings.md#capture-artefacts)). Measured and modelled: the crossing's shape (a trapezoid, 1 % accelerating, 15 % braking) and its duration against tracks, and the run-up's shape (k = 0.85) and times. Not resolved by the captures, so still model choices: the settling after a crossing (the envelope recovers within the survey's 1 ms), focus acquisition (confounded with the run-up), and the run-up's overshoot (0.1 / 1 / 6 %, not modelled). Most captures' players are not recorded | — | A capture of a known player's jump with its tracking error, or a player's servo documentation |
| G14 | S12, S13 | Player and capture artefacts (signal-loss plan Tasks 2.2 and 2.3). Spurs are modelled per player where a line holds in play at its lead level; most are unattributed (only 8.4682 and 4.2341 MHz, from 16.9344 MHz, and the DdD's 10 MHz). The 2.256 MHz line changes level between lead and play and is not modelled. No echo and no player nonlinearity are observed; the echo check is weaker on discs with EFM (floor about −20 dB). The unidentified players' line family and PAL GGV1011's lines are not calibrated, as their players are unknown | — | Captures with their players recorded; service documentation of the clocks |
| G15 | S9 | Laser rot (signal-loss plan Task 2.4). Calibrated on one rotted disc (Dragon's Lair 1983 disc B) against two sound copies, players not recorded. Its carrier loss is measured only as a growth with radius: the level at 55 mm is declared 0. The noise key was converted without the loss (at most 0.3 dB at 118 mm). Its spectrum is taken as the surface noise's, measured in one band. Rot is even on that disc; patchy rot is modelled through `coverage` but not calibrated | — | A second rotted disc with a sound copy, on a known player |
| G12 | A3 | The formula and t₁ of NTSC Figure 5, garbled in the specification transcription. The printed figure gives A = 1 + jωt₁, t₁ = 75 ± 1.5 µs, as PAL's | — | Settled: read from the printed IEC 60857 Figure 5 ([A3](disc-model/a03-audio-pre-emphasis.md)). The transcription's correction is [analogue-video-specifications#3](https://github.com/decode-orc/analogue-video-specifications/issues/3) |

### D — documentation

None open.

### Accepted deviations

Each is recorded with its decision or its bound and is not reopened by this
plan.

| Stage | Deviation | Record |
|-------|-----------|--------|
| E2 | Figure 23 as drawn: +0.509 dB passband peak (limit ±0.5 dB), −49.6 dB stop band (limit −50 dB) | Phase 3–4 decision; E2 note |
| A2 | Appendix B's silent points settled from US 4 376 916; θ_a after the high-pass | Phase 7 decisions; A2 note |
| A3, A4 | No pole in Figure 5 (≤ 0.043 dB at 24 kHz); f_II = 2 812 500 Hz; ideal oscillators | A3, A4 notes |
| S3 | Smooth target through the §9.1.7 points; the delay above 4.2 MHz held | S3 note |
| S4, S5, S7 | No clipper; ideal linear modulator; ideal limiter | S4, S5, S7 notes |
| S8 | Pure CLV, not stepped (−0.27 rad/s² against −0.32) | S8 note |
| S9 | Exact copy at the ideal setting; linear readout below Figure 18 for widths under about 0.69 µm (the phase-pit model meets it) | S9 note |
| S10 | Locked player, no tangential correction; §4.19.1 and §11.3.2 interpolated linearly between 55 and 145 mm; the §4.18.1/§4.19.1 tension is the standard's own | S10 note |
| S11 | Wavelength fixed at 632.8 nm; objective aberrations not modelled | S11 note |
| S1, S2, S14 | Exact conversions within their stated bounds | stage notes |
| S6 | The Figure 25 EFM level read in rms power. No source states the detector; Immink, Hoogendijk & Kahlman's "approximately -22 dB" before the limiter lies nearer the rms reading (−21.5 dB) than a peak or quasi-peak one (−23.7 to −24.0 dB). A log-averaged display would read 1.48 dB low, a positive peak 2.36–2.48 dB high, a quasi-peak 2.16 dB high | Decision 6, kept by the user after Phase 3's sources; S6 note |
| S5, S6 | No J2 compensation in the recorder. The method is sourced (Immink, Hoogendijk & Kahlman 1983 p. 545; US 4,052,740; US 4,223,282), its depth is not, and IEC 60857 does not mention it. What it would remove on the ideal disc (EF2 0–1 × 10⁻⁴ on the audio discs; on the data discs, with the run-in and run-out apart (Task 6.1), 0–4.7 × 10⁻⁴, the most at 145 mm) is at or below the best capture's rate on CLV (3.1 × 10⁻⁴, Cinderella; model 8.6 × 10⁻⁵) | The user's decision after Phase 3; S6 note |
| S9 | Surface noise purely additive. Every GGV1069 capture adds a phase-only noise of 0.3–0.9 times the additive density on an unmodulated carrier (PM − AM +1.2 to +2.8 dB, model −0.1 ± 0.5 dB) and 0.9–1.8 times on VITS lines; Bambi shows none. Pit-edge jitter and player phase noise are not separated, and one disc shows it | The user's decision after Phase 4; S9 note |
| S13 | An ideal capture: no ADC noise, DNL or INL, clock interference, amplifier noise, oscillator offset or PLL jitter. The ADS825's datasheet figures and the oscillator's approximate ±50 ppm are recorded; no board was available to measure (Task 5.4), so there is nothing to fit | The user's decision in Task 6.2; S13 note |

### PAL

Every PAL result from the [PAL plan](pal-parity-plan.md)'s Phases 6–9 that
disagrees with its prediction, IEC 60856, a source or the GGV1011 captures,
in the same classes (PAL plan Task 9.4). The evidence is in the
[PAL metrics](pal-round-trip-metrics.md) and the
[findings](ld-decode-findings.md#pal). A row shared with NTSC cites the
NTSC row above and adds only what PAL changes. Refutations the PAL metrics
classify as noise, a disc effect explained by the model, or the run's
design are not repeated here.

#### M — mathematics and the standard

| ID | Stage | Outlier | Evidence | Settled by |
|----|-------|---------|----------|------------|
| PAL-M1 | S1 (the truth) | The PAL round trip's truth departs from IEC 60856 in its D1 step inequality (0.85 %, against Figure 7d's < 0.5 %) and its D2 differential phase (0.30°, against Figure 9's ≤ 0.2°). Both come from quantising exact levels to 10 bits, inside the comparator's quantisation floor, and videosynth keeps them ([videosynth#39](https://github.com/decode-orc/videosynth/issues/39)). At `a7c0467` and earlier its 4-frame sequence breaks at frames 50 and 63, the starts of the project's Bars75 and LumaRamp sections. Those revisions key the colour sequence on the disc frame index, which is PN − 1 in a section whose picture number has a `start_value` and the schedule position elsewhere. Only Bars75 gives one (1, the default), so the index falls back by 50, the lead-in's length, at frame 50 (49 to 0) and returns at frame 63 (12 to 63): the sequence shifts two positions at each. NTSC's period, 2 frames, divides 50, so NTSC's sequence is continuous. The pinned `5d5e5a6` fixes it ([videosynth#40](https://github.com/decode-orc/videosynth/issues/40)): the sequence is keyed on PN − 1 of every frame that carries a picture number, and the lead-in counts back from the first, so the truth's sequence is continuous through all 100 frames. None moves a verdict, because each decode is measured against its own truth frame. Field 1's sixth post-equalising pulse on line 6 and the 150 ns 2T pulse (K 0.96 %) are fixed in the pinned `a7c0467`: line 6 starts with a normal sync, and the 2T pulse measures 199.9 and 199.8 ns with K 0.01 %. The PAL round-trip baselines are rerun at `a7c0467` (PAL metrics, "Baselines at videosynth `a7c0467`"); the other PAL runs and the GGV1011 model RF were made at `657aff5`, which has both. Its sixth pulse put the model's frame-locked RF a field late, until `line_lock.py` found field 1 from the broad pulses | PAL metrics open item 13 and Truth conformance; PAL metrics "GGV1011", Frame locking; [videosynth#39](https://github.com/decode-orc/videosynth/issues/39), [videosynth#40](https://github.com/decode-orc/videosynth/issues/40) | The breaks: settled by videosynth `5d5e5a6` ([videosynth#40](https://github.com/decode-orc/videosynth/issues/40)). The quantisation: kept by videosynth ([videosynth#39](https://github.com/decode-orc/videosynth/issues/39)), inside the comparator's floor, and reported, not judged (PAL-M2) |
| PAL-M2 | — | L4i: Figure 7d's "step inequality < 0.5 %" does not say relative to what. Read as (largest − smallest step) / mean step, the conventional luminance non-linearity: the truth reads 0.85 % (PAL-M1's quantisation). L4i is reported, not judged | PAL metrics open item 3 | Settled: the [HLD open-points plan](hld-open-points-plan.md), Task 5.5 |

#### P — predictions refuted or unattributed on model RF

| ID | Stage | Outlier | Evidence | Settled by |
|----|-------|---------|----------|------------|
| PAL-P1 | S6 | Video with audio and EFM. AV1 (analogue audio) is refuted on every disc, as NTSC's [P1](#p--predictions-refuted-or-unattributed-on-model-rf), and on the carrier diagnostic only at the comparator's floor. AV2 (EFM) is refuted on all 8 EFM discs. PAL's EFM band (to about 1.75 MHz) meets the carrier's lower sideband, so its products fall inside the 5.5 MHz video band: −30 dB of N1 through the reference decoder's declared band, −24.5 dB through ld-decode's. AV2's derivation left them out. Derived now from the EFM in the RF and each decoder's band and weighing of the sidebands: the fitted reference's N1 within 1.2 dB at two band edges (predicted before the decodes), ld-decode's change within 0.6 dB; every decoder stays above §12.2.2's 30 dB, and Amendment 2 sets no other video requirement with EFM. GGV1011 carries no EFM, so no real disc tests it | PAL metrics "Audio and EFM results", open item 14; [HLD open-points plan](hld-open-points-plan.md), Task 5.4 | A PAL disc with EFM (PAL-G1) |
| PAL-P2 | S11 | The tilt's chroma-to-luma delay through the full readout. The PAL derivation reads +24.2 and +17.3 ns (10 mrad tangential, 7.07 + 7.07 mrad) at 55 mm, where ld-decode reads +26.9 and +19.8 ns on the same pictures, so the RF carries the delay; at 145 mm it is about −1 ns. The 2.6 ns both decoders read beyond the periodic-line derivation is P6's | PAL metrics open item 16 | Settled: the [HLD open-points plan](hld-open-points-plan.md), Task 5.2 |
| PAL-P3 | S4 | F1 at 2.3 MHz departs from its prediction in ld-decode alone: under t₂ 98 ns the reference decoder reads +0.114 dB at 145 mm (S4's +0.12 dB), and under surface noise it moves by −0.007 dB, where ld-decode rises 0.31 dB. The RF carries S4's response and no rise | PAL metrics open item 17 | Settled (ld-decode's): the [HLD open-points plan](hld-open-points-plan.md), Task 5.3 |
| PAL-P4 | S9 | The video SNR under surface noise reads 5.9 dB (CAV 55 mm) and 7.0 dB (CLV) above S9's prediction, in ld-decode and the reference alike, with the RF carrying the predicted noise. S9's formula is a two-sideband receiver's; the decoders divide by the readout's transfer and read one sideband above about 3.5 MHz of video, and a one-sideband model gives the reference's SNR within 0.1 dB on all four runs. The prediction stays as stated for its receiver. On NTSC the reference reads the same kind of gap, 0.7–1.7 dB smaller than that model gives (P6) | PAL metrics open item 6; PAL metrics "GGV1011", Surface noise | Settled: the [HLD open-points plan](hld-open-points-plan.md), Task 5.3 |
| PAL-P5 | — | The decoder-side items: PAL-U1 to PAL-U5 and PAL-A2, PAL-A3 unattributed, PAL-A1 a decoder characteristic, as NTSC's [P11](#p--predictions-refuted-or-unattributed-on-model-rf). GGV1011 attributes none. Its test lines carry no line 20 multiburst and no line 333 chroma reference E, and it documents no recorded values. Its blanking carrier, 7.0905–7.0919 MHz, lies 30 kHz above where ld-decode loses lock (PAL-U5) | [findings, PAL](ld-decode-findings.md#pal); PAL metrics "GGV1011" | What each finding names: a PAL test disc with documented recorded values and IEC 60856 Figures 8 and 10, a capture whose carrier is below 7.06 MHz, ld-decode's PAL filters read at the pin |
| PAL-P6 | EF4 | Sector 331, the last before the data gap, is lost on every EFM data disc, the carrier diagnostic included. ld-decode's run-out before the gap spoils its last C1 words. EF4 now lists, and does not score, every sector within the CIRC interleave's reach of a stop (111 EFM frames): PAL's EF4 is 355 of 355 with run-out 331 on all four discs, and NTSC's counts are unchanged | PAL metrics "Audio and EFM results", open item 15; NTSC metrics EF4 | Settled: the [HLD open-points plan](hld-open-points-plan.md), Task 5.5 |

#### R — real discs and measured literature

| ID | Stage | Outlier | Evidence | Settled by |
|----|-------|---------|----------|------------|
| PAL-R1 | S11, S12 | GGV1011's readout against radius (player not recorded). The model leaves 1.20–1.21 dB rms. No NTSC player's `S11.player_readout_fit` values describe it, leaving 0.68–1.18 dB rms against 0.23–0.28 dB on NTSC. Refitted in the row's form it gives NA 0.452–0.454 and c +2.47 to +2.51 dB, 0.35–0.39 dB held out: beyond every NTSC player. The fit leaves the burst 0.8–1.1 dB below D2 at every radius, the disc's recorded D2 against its burst. `S12.vlp830_fit` as the front end leaves 1.16 dB, the model's: it does not describe this player ([R7](#r--real-discs-and-measured-literature)) | PAL metrics "GGV1011", The readout against radius | The GGV1011 player identified, or its measured response ([G3](#g--missing-numbers-and-physics)); a second PAL disc on the same player |
| PAL-R2 | S6, S11, S12 | Subcarrier levels, capture minus model: −2.7 dB at 55.5 mm to +0.6 dB at 94.2 mm, outside ±1.5 dB at 55.5 and 60 mm, as NTSC's [R1](#r--real-discs-and-measured-literature). The fitted NA accounts for 2.2 dB of the 3.0 dB slope. That leaves +1.0 dB and 0.33–0.34 dB rms, still moving 0.9 dB with radius. The fitted gain, extended below the 2.7–11.5 MHz it was fitted over, makes it worse (0.54 dB). The recorded level read from the carrier's AM (−27.3 to −28.8 dB against the model's −26.0 dB) moves with the readout, so it is not separated. NTSC's R1 splits the same way under its players' fit (HLD open-points plan Task 5.6): NA_eff takes the radius dependence, and the constant left depends on the response below the fit's range | PAL metrics "GGV1011", Subcarrier levels | A player's measured response from 0.5 to 2.7 MHz ([G3](#g--missing-numbers-and-physics)); a recorder's subcarrier level record |
| PAL-R3 | S11 | The video replica on GGV1011 has the model's sign and lies 5.9–7.6 dB below 0.4 µm phase pits, inside NTSC's [P8](#p--predictions-refuted-or-unattributed-on-model-rf) range. It falls 8.3–8.7 dB from 55.5 to 94.2 mm against the model's 9.7–9.9 dB, where GGV1069 fell at a fifth to a half of the model's rate | PAL metrics "GGV1011", The video replica | As P8: the duty cycle the disc was cut with (not fitted on GGV1011), and the pit shape (an AFM of a pressed disc; Legierse 1987) |
| PAL-R4 | S9 | GGV1011's noise has an additive CNR of 57.2–65.2 dB in 30 kHz, rising 8 dB with radius: below `S9.noise_cnr`'s NTSC captures at the inner radii. In the key's terms that is about 60.5 to 63 dB. A phase-only part stands 2.1–5.8 dB above the additive part at low offsets and 0.3–2.5 dB at high ones, more than GGV1069's. That is the accepted S9 deviation (accepted deviations, S9), now on a second disc and player, as [G7](#g--missing-numbers-and-physics) | PAL metrics "GGV1011", Surface noise | As G7; a second PAL disc or player, to tell the disc's phase noise from the player's |
| PAL-R5 | S10 | GGV1011's time base. The eccentric part is 22.8 and 15.4 µm, the two sides being two clampings. The radius-independent once-around part is 2.6 and 5.2 µs p-p, against NTSC's ±2.6 µs. The 2nd harmonic rises with radius to 0.88 and 1.47 µs p-p, against NTSC's 0.07–0.72 µs. Every excerpt is inside IEC 60856 §4.19.1. S10 now carries the 2nd harmonic linear in radius ([G9](#g--missing-numbers-and-physics)). GGV1011's profile (fitted on side 1) holds on side 2 for orders 3–10, the wander and the offset, but not for δ (+113 %) or the 2nd harmonic (0.56 µs rms); round trips with it change no mean beyond 0.12 % or 0.6 ns. The 2nd harmonic also rises with radius on four of GGV1069's five NTSC captures, less steeply; neither an elliptic track nor a saddle warp explains a rise on CAV | PAL metrics "GGV1011", Time base; PAL metrics "Player profile (HLD open-points plan Task 4.4)" and "Round trip with the profile" | A disc whose warp or strain is measured, or GGV1011 on a second player |

#### G — missing numbers and physics

| ID | Stage | Gap | Outliers | Settled by |
|----|-------|-----|----------|------------|
| PAL-G1 | — | PAL real-disc coverage. Phase 9 uses GGV1011 alone (PAL plan decision 6): CAV, no EFM, 55–94.2 mm, the player not recorded. PAL CLV, PAL EFM-only discs (§13.4), the outer radius and any second player are untested on a real disc. GGV1011's test lines carry no line 20 multiburst and no line 333 (IEC 60856 Figures 8 and 10), so F1 and the chroma reference E cannot be measured on it | PAL-P1, PAL-P5, PAL-R1 | Further PAL captures: a CLV disc, an EFM disc, one reaching 145 mm, a disc on a recorded player. Taking them up is the user's decision, outside decision 6 |

#### D — documentation

None open.

---

## Ground rules

The ground rules of the [modulation plan](ntsc-video-modulation-plan.md#ground-rules)
and the [real-disc plan](real-disc-validation-plan.md#ground-rules) apply
unchanged:

- the prediction is written first;
- captures are named by catalogue label only;
- the judge is the IEC reference demodulator, not ld-decode;
- a fit becomes a `calibrated` row only if it is checked on data it was not fitted to.

In addition:

- Each task closes outliers by ID. Closing one means editing the record that
  holds its evidence (stage note, register, metrics, findings) and this
  register's row. A closed row is removed here; the git history keeps it.
- A task that refutes its own hypothesis records the refutation and leaves
  the outlier open, with the next candidate.
- Where this plan runs a real-disc plan task, that task's acceptance applies
  as well as the outlier's.

---

## Phase 1 — Corrections

Errors that need no new data.

### Task 1.1 — EFM low-pass cutoff tolerance (M1, D1)

- Derive the tolerance from every §13.1.2 point that the nominal network
  meets, not from the 1.75 MHz point alone. The 2 MHz point puts the lower
  edge at 1.7497 MHz. The two points the network already misses (the
  passband peak and the stop band) are excluded, as accepted departures.
- Change `kEfmLowPassCutoffToleranceMhz`, the validator's message test, the
  E2 note's table and text, the register row `E2.lp_cutoff`, project-file
  docs and the EFM signal shaping page.
- Rerun the Task 8.2 low-cutoff edge at the new value, and record that the
  old 1.743 MHz run was out of tolerance.
- **Acceptance:**
  - `audio_efm_derivations.py lowpass-cutoff` reports every included point at both edges;
  - unit tests cover the new edges;
  - the metrics table carries the rerun.

### Task 1.2 — Programme EFM past the slice limit (M2)

- **Decided with the user: model it.** Where \|s\| ≥ 1, the carrier no
  longer crosses the slice level, so S7 records no edge there: the pit and
  the land on either side merge, as a real recorder would cut them. The
  run completes, and the merged edges are counted in the run summary.
- In the S7 note, before coding:
  - derive where the crossings vanish and reappear: \|s\| passing 1
    between two carrier extrema;
  - derive the changes to the edge budget, the root solver and the
    slice-branch logic, and their error at the transition;
  - replace the declared \|s\| < 0.999 limit (`S6.slice_limit`) with the
    bound the new solver needs. Keep a refusal only where the solver's
    accuracy cannot be held, and say where that is.
- Check against an independent recomputation of the crossings from φ and
  s (as S7's existing check does), including runs through \|s\| = 1.
- Rerun the six edges with audio and EFM, scored as in Task 8.2. Record the
  merged edges per run and their effect on BLER and AU4.
- **Acceptance:**
  - the six edges record, and their results are in the metrics document;
  - the independent check matches the solver to its stated budget through
    \|s\| = 1;
  - the S6 and S7 notes, register, signal-combination page,
    troubleshooting and HLD describe the new behaviour.

### Task 1.3 — Documentation inconsistencies (D2–D12)

- Correct each D row against its source: the code, the register, or the
  table the text summarises.
- **Acceptance:** each D row's two places agree; `mkdocs build --strict`
  and `doc_diagrams.py --check` pass.

### Task 1.4 — EFM run-in after a restart (P10)

- Give the round-trip programme a run-in of EFM after the data gap. Its
  length comes from the largest relock measured (2641 runs), with margin.
- **Acceptance:** EF4 and EF5 are confirmed on the four data discs, or a
  relock beyond the run-in is recorded in finding E1 with its length.

---

## Phase 2 — Mathematics without captures

### Task 2.1 — CX knee (M3)

- Recompute Figure B1 at the knee with `scripts/cx_model.py`, under each
  reading the patent leaves open: θ_a placement, the knee as a floor, and
  the rectifier scale.
- Read Figure B1's knee point again from the source scan, with its
  reading error.
- **Acceptance:** either a reading puts the knee within ±0.42 dB, and the A2
  note says which and why, or the 0.011 dB excess is shown to be within
  the figure's reading error, and the unit test checks the knee with that
  bound.

### Task 2.2 — Kernel DC mass under audio and EFM (M4)

- Compute the S11 kernel's error at the subcarrier and EFM spatial
  frequencies at 55 mm, 145 mm and on CLV, as levels in dB and as BLER-
  and AU4-relevant changes.
- Widen the window if any error exceeds a tenth of its threshold.
- **Acceptance:** the S11 note's flag is resolved, with the numbers.

### Task 2.3 — The real-disc plan's Phase 2 (M5, R5, G5)

- Carry out real-disc plan Tasks 2.1, 2.2, 2.3 and 2.5 as written, and
  finish Task 2.4 with Hopkins 1979 (read; the S11 note has the result).
- Add the Bouwhuis pp. 49–52 crosstalk case (1.67 µm pitch, 0.2 µm offset,
  comatic spot, −29 dB) to Task 2.4.
- **Acceptance:** each real-disc task's acceptance. For R5, the
  non-reproduced figures are either reproduced, or bounded by the RCWA
  result (Task 2.5) as a departure of the scalar model, with its size.

### Task 2.4 — Predictions for exposure, geometry, focus and tilt (P4, P5, P6, G6)

- Derive, before any run, the burst-referred chroma change for each Phase 8
  impairment through the full readout. Use the S11 transfer of the actual
  pit train, not the narrow-band estimate, and include the change of the
  mean (S13 capture mean).
- Apply it to the reference demodulator's reading, then to ld-decode's.
- Where the derivation still disagrees with the reference demodulator,
  bisect between the RF and the derivation: synthesise the same pit
  train's RF from the derivation and compare it sample by sample.
- **Acceptance:** for each of P4–P6, either the reference demodulator's
  change is predicted within 0.5 % (chroma) and 2 ns (delay), or the
  model's departure from its note is found and fixed (Model class). The
  decoder's reading is then triaged against a correct prediction.

### Task 2.5 — Chroma under noise with the reference demodulator (P7)

- Run the reference demodulator on the Phase 9 noise RFs and compute its
  A/B change in burst-referred chroma.
- Measure the burst-referred gain against a known burst under the same
  noise, from the noise statistics alone.
- **Acceptance:** U7 is attributed: either the reference shows the same
  fall, and the noise derivation is corrected to include it, or it does
  not, and U7 is a property of ld-decode's burst estimator, recorded in
  the findings.

### Task 2.6 — The audio floor with EFM (P9)

- Derive the AU4 floor with EFM in closed form: the EFM's cubic-term
  intermodulation into the subcarrier bands (S6), through the reference
  demodulator and de-emphasis, as a function of a_A and a_E.
- Predict the Task 8.2 level edges from it.
- **Acceptance:** the predicted floor matches the reference's −71.6 dB
  within 1 dB at nominal, and the level edges within 0.5 dB; the S6 note
  holds the derivation.

---

## Phase 3 — Subcarrier and EFM levels on real discs (R1, R2)

The difference has two parts:

- one that does not depend on radius (about −1 to −2.5 dB on every disc);
- one that grows towards the inner radius (−3.5 dB at 55 mm, −1.2 dB at
  96.3 mm on GGV1069).

A recording-level reference (G1, G2) can only move the first part. The
readout and the player (G3, G4) can move the second. The tasks separate
the two parts before fitting anything.

### Task 3.1 — The recorded level reference (G1, G2)

- Obtain Panter p. 542 (loan-only; see [source acquisition](disc-model/source-acquisition.md))
  and US 4,683,502's full text, and any recorder documentation for the
  §7.2.2 and §13.1.5 level settings and the Figure 25 detector.
- Derive the levels on D4 that each reading of "in the recorded frequency
  spectrum" gives: b(t) before the MTF (decision 5), the carrier before
  the limiter, and the read signal. Derive the same for the rms, peak and
  quasi-peak detectors behind Figure 25.
- **Acceptance:** a table of the level each reading gives against the
  prediction. Either one reading accounts for the radius-independent part
  of R1 and R2 on every disc, and decision 5 or 6 is reopened with the
  user, or none does, and the readings are recorded as excluded.

### Task 3.2 — Radius and player dependence of the levels (G3)

- Measure the subcarrier and EFM levels with `scripts/audio_efm_levels.py`
  at five or more radii on GGV1069 and on one CLV disc with EFM. Use every
  player the catalogue holds for that disc.
- Measure the carrier envelope slope at the same radii (real-disc Task
  3.2), so that the readout's ratio H(2.3–2.8 MHz)/H(8.1 MHz) is
  estimated from the capture itself.
- **Acceptance:**
  - the difference is decomposed into a constant, a term in the readout
    ratio, and a per-player term, each with a confidence interval;
  - the decomposition is checked on held-out radii;
  - the per-player term is compared with the LD-V4300D/LD-V4400
    difference of 0.6 dB.

### Task 3.3 — BLER on real discs (P2, P3)

- Decode the EFM of the Phase 8 real captures, and of every catalogued
  disc with EFM, with decode-orc. Record BLER against radius, and the
  capture's CNR measured as for S9.
- **Acceptance:** real discs' BLER against CNR is tabulated against the
  model's (P3). For P2, whether real discs at high CNR show the same
  video-sideband errors, or none.

### Task 3.4 — Products and the second harmonic (P1)

- Run real-disc plan Task 3.5 on the captures with audio. Measure the
  2f_c ± f_I and 2f_c ± f_II lines where the readout passes them (outer
  radius, CAV), and the carrier line's depth on programme EFM peaks.
- **Acceptance:** real-disc Task 3.5's acceptance. For P1, the products'
  level against the model's −26.1 dB within 3 dB, or an upper bound that
  excludes it.

### Task 3.5 — Fit or explain (R1, R2)

- With Tasks 3.1–3.4, either explain each part of the difference, or fit
  the remaining parameter(s) on part of the data. Admissible parameters are
  the recorded levels, the player's low-frequency response, and pit
  geometry against radius.
- Check any fit on held-out discs, radii and players, and on the video
  chroma (burst, VIRS and the 3.58 MHz multiburst). The NA-only fit failed
  that chroma check.
- **Acceptance:** Task 8.3's acceptance of the audio and EFM plan. Each
  difference is within ±1.5 dB, either by explanation or by a `calibrated`
  register row with its held-out residual.

---

## Phase 4 — Readout outliers on real discs

These tasks run the real-disc plan's Phase 1 and Phase 3 tasks, with the
outliers' acceptance added.

### Task 4.1 — Readout response against radius (R3, P8, G4, R7)

- Run real-disc plan Tasks 1.1–1.4 (catalogue, excerpts, line lock,
  spectral library), and then Task 3.2.
- Add pit width against radius as a fitted parameter. The candidates are
  constant, and the US 4,230,915 profile.
- Add the second-sideband test that separates extra FM deviation from a
  readout curvature (findings, "Through the IEC chain").
- **Acceptance:**
  - real-disc Task 3.2's acceptance;
  - R3 is explained by deviation, curvature or width against radius, or a
    `calibrated` row records it;
  - `S11.vlp830_equivalent_optics` is checked against this data, held out
    from its fit.

### Task 4.2 — The video replica (R4, P8, G5)

- Run real-disc plan Task 3.1 on the confirmed EFM-free discs.
- Include the line-rate structure measure from Task 8.3 (+1.5/+8.2 dB
  against the model's +11.2 dB).
- **Acceptance:** real-disc Task 3.1's acceptance; U8 and R4 are settled one
  of its three ways; HLD §7's replica question is closed.

### Task 4.3 — Crosstalk and noise (G7, G8, R5)

- Run real-disc plan Tasks 3.3 and 3.4.
- **Acceptance:** their acceptances. The S9 and S12 noise rows and the S11
  crosstalk rows become `calibrated` or `sourced`, or the model's values are
  shown within the measurement's interval.

### Task 4.4 — Time base, and the decoder-side items (G9, P11)

- Run real-disc plan Task 3.6 (time base per player).
- Search the catalogue's test-signal discs for one whose VITS chroma-luma
  timing or differential phase is known (U2, U4).
- **Acceptance:**
  - real-disc Task 3.6's acceptance;
  - for each of U1–U4, either real-disc evidence attributes it (Model or
    Decoder finding), or the finding records which disc would settle it
    and that none is held.

---

## Phase 5 — Sources and missing numbers

Acquisition and reading. Each item has a named outlier, or has a gap that
blocks one.

### Task 5.1 — Mastering and disc sources (G4, G5, G6, G12)

- In [source-acquisition.md](disc-model/source-acquisition.md)'s order,
  obtain and read:
  - Dil & Wesdorp 1979 (read);
  - Legierse 1987 (not obtained);
  - Jacobs 1978 (read);
  - Pasman et al. 1985 (not obtained);
  - Hopkins 1979 (read);
  - any recorder documentation.
- Raise the missing NTSC Figure 5 text (G12) with the
  analogue-video-specifications repository. Never edit the submodule.
- **Acceptance:** each source is read and its numbers entered in
  secondary-sources.md and the register, or recorded as unobtainable with
  where it was sought. Every G row it touches is updated.

### Task 5.2 — Player documentation (G3)

- Search for the PA0037 datasheet, LD-V4300D and LD-V4400 service manuals,
  and any other measured player RF response.
- **Acceptance:** the S12 open items are updated with what was found; any
  measured response becomes a profile, with the register row's status.

### Task 5.3 — The recorder aperture corrector (P4, G6)

- From Isailović §2.6 and any recorder documentation, derive the corrector's
  response and model it as an S8 option only if a source gives it.
- **Acceptance:** U5 is re-predicted with and without it (Task 2.4's
  method), or the S8 note records that no source gives the corrector's
  response.

### Task 5.4 — The capture chain (R6, G10, R7)

- Measure a second DomesdayDuplicator board's filter with a network
  analyser, if one is available.
- Read the DE0-Nano oscillator's part marking, or measure CLOCK_50.
- **Acceptance:** `S13.filter_fit` is checked on the second board, or held
  open with the request recorded; the clock row is sourced.

---

## Phase 6 — Close-out

### Task 6.1 — Register, notes and HLD

- For every outlier closed in Phases 1–5:
  - update the stage note, register, metrics and findings;
  - remove its row here.
- Update HLD §7.
- **Acceptance:** each row left in this register names its remaining
  evidence and what would settle it; HLD §7 and this register agree.

### Task 6.2 — Gaps not tied to an outlier (G11)

- Decide with the user which gaps to model next: dropouts (S9), time-base
  harmonics (S10), and capture non-idealities (S13). Write each as a plan of
  its own; this plan does not implement them.
- **Acceptance:** each is either planned or recorded as a declared ideal.

### Task 6.3 — Rerun and documentation

- Rerun the video baselines, the audio and EFM baselines and the Phase 8
  sets with every change made, and compare them with the recorded results.
- Update TESTING.md and the user docs for every behaviour change.
- **Acceptance:**
  - no previously confirmed row is refuted without an explanation;
  - `mkdocs build --strict`, `doc_diagrams.py --check` and all tests pass.
