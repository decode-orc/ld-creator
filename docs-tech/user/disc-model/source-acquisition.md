# Sources to acquire

What the disc model still lacks, most important first. For each item: the
best figure available now, what is still missing, and how to get it. The
sources behind the figures are in
[secondary-sources.md](secondary-sources.md), mostly under
[Approximate figures](secondary-sources.md#approximate-figures-from-the-final-search).
When an item is resolved, its entry is removed.

**Nothing here blocks Phase 5.** The two questions that affected the ideal
disc are answered: the Gaussian pupil weighting applies once (Hopkins 1979;
[S11](s11-optical-readout.md#open-items)), and the DdD taps the
LD-V4300D before its RF EQ AMP ([S12](s12-player-front-end.md#sources)).

Most remaining gaps are best closed by measurement: DdD captures (plan
Task 10.2) for items 1, 2, 7 and 9, and a microscope image of a disc for
items 5 and 6. Of the papers still unread, two come first: de Haan &
Velzel (item 1) and Legierse (item 6).

## The largest open disagreement

### 1. The video replica below the carrier (S8, S11)

- **Now:** real discs carry it 3–13 dB weaker than 0.4 µm phase pits give
  (outliers P8). Velzel and Bouwhuis & Braat (1978, read) say the recorder
  can cancel such products through the duty cycle. A constant pit length
  bias, the pits 0.13–0.14 µm short, reproduces GGV1069's level and slope
  with 0.5 µm pits
  ([S11](s11-optical-readout.md#calibration-against-measured-data)). It is
  a candidate: no source gives a disc's bias.
- **Missing:** the duty cycle LaserVision discs were cut with, against
  radius, and the recorder's rule for setting it.
- **Get:** de Haan & Velzel, *Philips Res. Rep.* 32 (1977), "Nonlinear
  frequency mixing in optical videorecording" (p. 341 or 436: the two
  citations disagree); de Haan, IERE Conf. on Video and Data Recording,
  Birmingham, July 1976. Or measure it: the products at f_c ± f_I and the
  carrier's second harmonic on GGV1069's outer pictures, and a microscope
  image of the disc (item 5).

## Phase 5 (check, not blocking)

### 2. LD-V4300D pickup OEIC (PA0037) response

- **Now:** −3 dB at roughly 15–25 MHz, inferred from pickup OEICs of the
  period (Sharp, 1997: 18–21 MHz). It must pass at least about 14 MHz for the
  player to work. Modelled as flat; a single pole at 15–20 MHz would droop a
  few tenths of a dB at 8–9 MHz.
- **Missing:** the actual response.
- **Get:** measure it (Task 10.2: compare the captured carrier level against
  the S11 prediction over radius). No datasheet has been found, nor
  anything under the pickup's part numbers (DWY1016, DXX1684), in outliers
  plan Task 5.2 ([S12](s12-player-front-end.md#open-items)). The LD-V8000
  service manual, from which the LD-V4300D's was copied, is sold by
  Photofact.

### 3. ADS825

- **Resolved** from the datasheet; recorded in
  [S13](s13-rf-capture.md#open-items). It gives no per-code transition data,
  so S13's declared quantiser stands, with the datasheet's DNL and INL as
  its error bounds.

## Phase 8 (deterministic disc impairments)

Phase 8 is implemented with the approximate figures below. The cutting
spot, threshold, pit width, wall angle and depth transfer are keys, swept
across these ranges, so the sources below would narrow the sweeps, not
change the model.

### 4. Resist exposure constants (S8)

- **Now:** recorder line argon 457.9 nm (Sony US 4,152,726; Philips
  LHH0400). AZ 1350J Dill constants at 436 nm (Kim 1984: A = 0.55 µm⁻¹,
  B = 0.045 µm⁻¹, C = 0.013 cm²/mJ, with a development-rate fit) and at
  404.7 nm (Dill & Shaw 1977). Development nonlinearity γ = 2–2.5 for
  AZ1350B at 442 nm (RCA 1978). Legierse & Pasman (1989, read): a
  development rate ∝ exposure², an NA 0.6 Airy spot, and development
  stopped at a set first-order intensity; absorbance at 458 nm in
  arbitrary units only.
- **Missing:** constants at 457.9 nm. Jacobs (1978, read) used 350 nm, and
  Dil & Wesdorp (1979, read) give no constants, but a development rate
  linear in the exposure, against Legierse & Pasman's square.
- **Get:** Beesley & Castledine, *Appl. Opt.* 9, 2720 (1970), cited by
  Jacobs, for laser-line exposure; Widmann & Binder, *IEEE Trans. Electron
  Devices* 22, 467 (1975), and Dill et al., the same volume, 445 and 456,
  for the development and exposure models. Otherwise use the 436 nm set and
  declare it.

### 5. Pit width and wall angle (S9)

- **Now:** masters are measured (Dil & Wesdorp 1979, read): top width
  625 ± 15 nm, depth 130 nm, walls about 45°, so about 0.495 µm at half
  depth. Bouwhuis & Braat and Bögels state that pressing changes the pits
  negligibly, without data. Other figures: depth 0.12 µm. Wall angle 45–50° from the normal (Philips design
  value, acceptable range 30–65°; US 4,230,915). Width 0.4–0.6 µm,
  decreasing with radius (the patent's example: 800 nm inner, 500 nm
  outer). With 45° walls, the land-plane and half-depth widths differ by
  0.12 µm, which may account for the 0.4 vs 0.6 µm disagreement.
  Legierse & Pasman (1989, read) give an SEM of a LaserVision replica:
  apparent top width 0.53 ± 0.05 µm measured from it (0.41 µm at half
  depth with 45° walls), and steep walls for pits developed to the glass,
  with no angle.
- **Missing:** a measurement of a pressed LaserVision disc's profile
  (depth, wall angle, half-depth width). Only the master's is known.
- **Get:** AFM of a disc. Dil & Jacobs, *J. Opt. Soc. Am.* 69 (July 1979),
  has the rigorous diffraction by grooves of these sizes, checked by
  experiment (cited by Dil & Wesdorp). It also bears on the scalar model's
  error (outliers G5, R5).

### 6. Replication fidelity (S9)

- **Now:** moulding (NTSC) transfers 72–96 % of the stamper depth (CD data,
  Hougum 1996), poorer at the outer radius. 2p (European discs) shrinks by
  at most about 15 % by volume (PTR 1982), so at most about 6–18 nm of a
  0.12 µm pit.
- **Missing:** LaserVision measurements; any figure for electroforming.
  Legierse & Pasman (1989, read) have none.
- **Get:** AFM of a disc, as item 5. Otherwise Legierse, *Trans. Inst.
  Metal Finishing* 65, 13 (1987) (paywalled; no open copy found, [secondary
  sources](secondary-sources.md#not-read)).

## Phase 9 (noise, crosstalk, timing)

Phase 9 implements items 7 and 8 with the figures below: crosstalk from the
readout of the neighbouring tracks (the linear model, and since Task 10.1
the phase-pit model too), checked against the scaled Kondo and Satoh
levels (S11 note, "Adjacent tracks"), and surface noise
shaped by the readout model with its level from Badger & Allen (S9 note,
"Surface noise"). Both levels are keys, so the sources below would confirm
the model's shapes and narrow the typical values, not change the model.
Item 9 stays open; the time-base error remains the single sinusoid of
Phase 8.

### 7. Crosstalk

- **Now:** Bögels (1976, read) measured −39.4 dB at 1.667 µm in focus,
  6 dB less at 1.9 µm and about 3 dB more per µm of defocus. The model
  gives −45 to −79 dB per neighbour for 0.4–0.6 µm pits in focus and on
  track, and reaches −40 dB with a 0.2 µm tracking offset
  ([S11](s11-optical-readout.md#calibration-against-measured-data)). Real
  CLV discs bound it below −45 dB per neighbour. Velzel's (1978, read) is a
  calculation.
- **Missing:** the conditions of Bögels's measurement (radius, frequency,
  pit width, tracking error, one neighbour or both); LaserVision values
  against off-track error, for CAV and CLV.
- **Get:** the SMPTE version of Bögels's paper (*SMPTE J.* 86(2), 1977),
  which may state them; or measure it from captures.

### 8. Noise spectrum

- **Now:** carrier-to-noise 58–63 dB in 30 kHz; Heemskerk (1978, read)
  calls that bandwidth customary and gives about 60 dB for a pressed disc.
  Bögels (1976, read) measured the disc noise's density from 2 to 12 MHz at
  two diameters: at 290 mm the model's shape agrees within 1 dB; at 110 mm
  the measured noise falls more slowly with frequency than the model's and
  is 9 dB above the outer diameter's at 2 MHz, where the model has 3.5 dB
  ([S9](s09-disc-replicator.md#open-items)). Preamplifier and receiver
  noise lie 13–15 dB below the disc's in the 1970s players. Diode-laser RIN
  below −132 dB/Hz (Hitachi 1986), well under disc noise.
- **Missing:** what makes the inner radius noisier than white roughness
  does; the detector noise of a player that was captured.
- **Get:** a capture's noise floor against frequency at several radii. No
  unread paper is known to cover it.

### 9. Timing error above 30 Hz (S10)

- **Now:** uncorrected about 20 µs per revolution, falling about
  −12 dB/oct above the rotation rate to about 1 kHz. The tangential servo
  gives 70 dB at 30 Hz and about 1.6 kHz bandwidth (Isailović Fig. 3-47;
  Bögels 1976, read, gives the same slope, 66–70 dB and 1.6 kHz).
  Residuals: about 1 µs after the mirror, 80 ns from sync and 5 ns from burst
  after a TBC (Pioneer; Olympus). A 60 Hz line from the vertical interval.
- **Missing:** magnitudes at harmonics of 30 Hz.
- **Get:** measure them from captures (phase of the burst against line
  number).

## Other

### 10. PWM spectrum for a sinusoidal carrier (S6, audio)

- **Now:** derived exactly for the LaserVision case, a limited sine whose
  crossings the slice level shifts (S6 note, "The recorded waveform,
  exactly"), and checked against a numerical spectrum of a pit train to
  10⁻⁴ dB. The triangle-carrier form (Sun 2012) is the analogue.
- **Missing:** nothing.

### 11. DE0-Nano oscillator (S13)

- **Now:** ±50 ppm, typical of 3.3 V 50 MHz SMD oscillators (range ±20 to
  ±100 ppm). Terasic's schematic marks Y1 only "50MHZ". The DdD clock is
  exactly 50 MHz × 8/5 ÷ 2, so the error passes straight to the sample rate.
- **Missing:** the part.
- **Get:** read the marking on a board, or measure CLOCK_50. Outliers plan
  Task 5.4 found no bill of materials naming Y1, and had no board.

### 12. EFM level reading (S6)

- **Now:** the EFM is read in rms power (decision 6); a peak or quasi-peak
  reading would record it 2.2–2.5 dB lower (outliers plan R2). Immink,
  Hoogendijk & Kahlman (1983, read) give "approximately -22 dB" with no
  detector; Bouwhuis et al. (1985), the Philips and Pioneer patents and
  Pioneer's *Tuning Fork* give none either. The J2 compensation's method is
  sourced; its depth is not stated anywhere found, and the model leaves it
  out (outliers plan, accepted deviations). rms is kept by the user's
  decision; this item would only reopen it.
- **Missing:** the Figure 25 detector.
- **Get:** Vaanholt (1982) p. 356, which mentions a spectrum analyser:
  interlibrary loan of IERE *Selected Papers from the First–Fourth
  International Conferences on Video and Data Recording* (1984,
  ISBN 0903748541). Then the IEC drafts behind Amendment 2, from a
  standards library. Bögels (1976) and Kenney & Hoogendijk (1974), both
  read, name no detector.

### 13. PAL discs, players and recorders

- **Now:** one PAL disc, GGV1011, on one unrecorded player
  ([PAL metrics](../pal-round-trip-metrics.md#ggv1011-plan-task-93)). It
  gives the PAL values of `S9.noise_cnr (PAL discs)`,
  `S10.time_base_error (PAL)` and `S11.player_readout_fit (PAL)`. The PAL
  aperture-corrector delay, `S8.corrector_delay (PAL)`, is NTSC's patent
  value scaled to the 7.1 MHz blanking carrier.
- **Missing:** a second PAL disc on the same player, or that player's
  identity (separates the readout's gain from the player's RF path, G3);
  the noise's shape against RF frequency on a PAL disc (checks S9's noise
  shape on a real disc; the video SNR the decoders read is placed in
  [HLD open-points plan](../hld-open-points-plan.md) Task 5.3); and any
  PAL recorder's documentation
  of its aperture corrector.
- **Get:** DdD captures of further PAL discs on a recorded player, and a
  PAL laser beam recorder's service documentation
  ([register](parameter-register.md#unsourced-and-open-rows)).
