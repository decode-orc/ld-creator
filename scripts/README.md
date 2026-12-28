# scripts

Analysis tools, independent verification and the round trip (TESTING.md,
"Independent verification" and "Round-trip verification"). Scripts run
inside the Nix dev shell, use the pinned `videosynth`, `ld-decode` and
decode-orc (`orc-cli`) and the
built `ld-creator`, and write all generated media beneath the build
directory, never into the source tree.

Run them with `python3 -E -B`. The pinned ld-decode package exports a
`PYTHONPATH` for its own Python 3.12 into the dev shell, and without `-E` the
analysis interpreter would load that environment's NumPy and fail. `-B`
keeps Python's bytecode cache out of the source tree.

| File | Contents |
|------|----------|
| `rf_analysis.py` | The tools: tap reader, RF reader (`read_rf_words`: a `.ddd.flac` or an `.s16`, the same words), analytic-signal instantaneous frequency, phase-slope frequency over a window, sinusoid and harmonic fits, sub-sample level and phase crossings, Welch spectra, transfer functions and group delay, occupied band, the spectral measurement library of the real-disc validation plan (Task 1.4: Welch PSD, cross-spectra, coherence, the H1 transfer function and the residual spectrum, each with its confidence interval; per-line carrier-band power; the dropout detector and its good-sample and good-line masks), the readout transfer H(ν), the aberrated readout transfer (focus and tilt), the pit transfer at a cross-track offset (crosstalk, tracking offset), the surface-noise spectrum and calibration, the detector-noise density, the predicted video signal-to-noise ratio and audio noise (AU4) of an FM subcarrier with additive noise, the `bbc_vlp830` response, the S8 disc geometry, the line amplitudes and cell averages of the recorded pulse train integrated exactly from D4 edges, and the phase-pit photocurrent of a pit train, by pupil integration (`phase_pit_train`) and by a brute-force field simulation of the exact pit (`phase_pit_train_brute`). The standard-dependent values (frame and line period, levels, carrier, pre-emphasis, video and carrier bands, subcarriers, the CAV spiral) are a `VideoStandard`, `NTSC` or `PAL` (IEC 60856), and `standard_of_cvbs` reads which one from a CVBS `.meta` (PAL plan Task 6.1) |
| `test_rf_analysis.py` | Self-tests on synthetic signals (plan Task 6.1; PAL cases, PAL plan Task 6.1), including the exact pulse-train transforms of a D4 tap, the seeded Monte Carlo coverage of the spectral confidence intervals and the dropout detector on a synthetic FM carrier |
| `verify_stages.py` | Stage-by-stage checks and the RF occupancy survey (plan Tasks 6.2 and 6.3), the disc-impairment checks (plan Phase 8), the phase-pit readout check (plan Task 10.1), the noise, crosstalk and player checks (plan Phase 9), and the audio and EFM checks of `audio_efm_checks.py`, the disc defect checks of `defect_checks.py`, and the playback-event checks of `playback_checks.py`; `--standard pal` runs them on PAL from IEC 60856, with the pilot-burst and reference-demodulator checks (PAL plan Phase 6) |
| `projects/` | The videosynth projects `verify_stages.py` runs (`pal_*` for `--standard pal`); `projects/end_to_end/` holds the programme and disc projects `end_to_end.py` runs |
| `defect_checks.py` | The disc defect checks `verify_stages.py` runs (S9 and S11 notes, "Disc defects"): the dropout truth's schema and rows, each isolated dropout's ends against the truth through the S10 model, its length and depth against the keys, the defocused edge against the footprint, nothing outside the crossings, and the map's crossings in the `disc_replicator` tap against the density, size and share laws |
| `test_defect_checks.py` | Self-tests of the defect checks: the truth rows rebuilt from crossings, the projected footprint's edge, the playback time under eccentricity and time-base error, and the measurement of a synthetic dip |
| `playback_checks.py` | The playback-event checks `verify_stages.py` runs (S10 note, "Playback events"): on a CAV disc with commanded and unintended track jumps and a CLV disc with unintended ones, the playback truth's segment offsets against the disc geometry, the RF carrier in every segment against the S5 phase at the recording time the truth names, and the splices recomputed from the segments; on an EFM disc (run with the audio and EFM checks), each segment's channel bits and the played t-values against the input `.efm` |
| `audio_efm_checks.py` | The audio and EFM checks `verify_stages.py` runs (audio and EFM plan, Phase 5): the projects' validation, the S6 lines and the subcarrier frequencies from the D4 edges, the A4 deviation from its tap, the A3 pre-emphasis of the sweep from the RF, the reference demodulator's audio against the WAV, the EFM checks of `efm_measure.py`, and the audio and EFM occupancy. `run_pal_checks` is the PAL counterpart (PAL plan Task 6.4): analogue audio and EFM on separate discs, as IEC 60856 Amendment 2 §13.4 requires |
| `audio_efm_test_media.py` | Seeded media the audio and EFM videosynth projects read (audio and EFM plan Tasks 5.1 and 7.2): a one-second stereo multitone WAV, the same 20 dB down for the CX programme, and an EFM data sector image whose every sector holds its own address. Writes into a given directory, which must be the projects' output root; `--standard pal` gives the sector image PAL's addresses (picture p at 3p + 150) |
| `efm_measure.py` | The EFM recovered from the pit pattern (D4) or the captured RF with an ideal clock, against the `.efm` truth placed by the E1 timing contract; the Figure 25 EFM level; the recorded EFM spectrum against \|H_E\|² times the truth NRZ's (audio and EFM plan Task 5.4). The contract is the standard's (`EfmClock`, NTSC or PAL), from the run's CVBS `.meta` |
| `dropout_compare.py` | The dropout comparator (HLD open-points plan Task 3.1): ld-decode's `.dropouts.meta` against the disc's dropout truth on the truth's axis, each event matched within a tolerance of the spot's edge and the time-base error (DO1–DO3, by depth and length), the line control of touched and untouched lines (DO4), clicks in the decoded audio at the defects (DO5) and the EFM blocks a defect can touch (DO6), and its self-check; and, for laser rot (signal-loss plan Phase 3), the truth's rot spans and the decode's dropouts inside and outside them, away from the losses (R1), with its own check |
| `test_dropout_compare.py` | Self-tests of the comparator: events across frames and lines, matching, the self-check, the judged class, the PAL line lattice, the line control, a click, the EFM bound, the command line, and the rot spans and R1 |
| `playback_compare.py` | The playback comparator (playback-events plan Task 2.1): a decode of a playback against what the player read, from ld-creator's `.playback.json`. The decode's fields are aligned with the reads by their VBI codes and test-signal parity (J1, the field sequence), each whole read's content is compared with the reference's forward decode (J2) and its VBI with the truth (J4), the lines to recover after each splice are counted (J3), and the audio and EFM are judged away from the splices against `.played.wav` and `.played.efm` (J5, J6, with decode-orc); and its self-check. For the signal-loss plan's Phase 3, a read the truth marks off the track is disturbed and pairs like a partial read, a decoded field beside one is counted in the disturbance rather than invented, the reads after each disturbance are counted until one decodes right (J7), and the decode's and ld-find-start's start are placed against the first programme read (J8) |
| `test_playback_compare.py` | Self-tests of the playback comparator: field identity and parity, the alignment's missing, invented and wrongly paired fields and the decoder's start and end, disturbed reads and the fields beside them, J7's merged disturbances and count, J8's placement, the EFM segments found in a decode, and each audio segment's gain, delay and level error |
| `test_efm_measure.py` | Self-tests of its truth placement: the NTSC 44.1 kHz sequence, the PAL spans of 294 EFM frames and their datum, frame spans and a gap |
| `cvbs_compare.py` | The round-trip comparator: CVBS reader, IEC 60857 §10 VBI decoders, frame alignment and the measurements of `docs-tech/user/ntsc-round-trip-metrics.md`; it hands a PAL truth to `cvbs_compare_pal.py` |
| `test_cvbs_compare.py` | Self-tests of the comparator on synthetic lines |
| `cvbs_compare_pal.py` | The PAL comparator (PAL plan Task 7.2), which `cvbs_compare.py` uses for a PAL truth: PAL's exact sample lattice (four 1136-sample lines a frame), the IEC 60856 §10 biphase codes, the measurements of `docs-tech/user/pal-round-trip-metrics.md` on the §9.1.3 test signals, the truth's conformance to IEC 60856 Figures 7–10, and the comparator's floor from requantising the truth |
| `test_cvbs_compare_pal.py` | Self-tests of the PAL comparator on synthetic PAL frames: the lattice, the subcarrier phase and 4-frame sequence, the biphase codes, the levels and the PAL standard burst |
| `round_trip.py` | The round-trip runner: videosynth, ld-creator, ld-decode, the reference demodulator and the comparator (plan Tasks 7.2 and 7.4), and the A/B runs and sweeps of the disc impairments, noise and crosstalk, the phase-pit readout and the IEC tolerance edges (plan Tasks 8.5, 9.4, 10.1 and 10.3); with `--audio`, the audio and EFM discs scored by `audio_compare.py`, `efm_compare.py` and decode-orc, and the CX discs (audio and EFM plan, Phases 6 and 7); with `--audio-impairments` and `--audio-tolerance`, the audio programme on impaired discs and at each new key's tolerance edges (audio and EFM plan, Tasks 8.1 and 8.2); with `--standard pal`, the PAL baselines decoded with ld-decode's defaults and with its servos off, and the PAL analogue audio, EFM audio and EFM data discs (PAL plan Task 7.3), and the PAL A/B projects, sweep points, audio and EFM impairments and tolerance edges at the IEC 60856 limits (PAL plan Phase 8); and on both standards the disc defect pair, sweep and, with `--audio-dropouts`, the audio and EFM discs with defects, scored by `dropout_compare.py` (HLD open-points plan Task 3.2); and with `--playback`, the playback-event runs (still, step, slow, fast and reverse play, a picture stop, unintended jumps and sticking on CAV and CLV, a random start, the lead-in and lead-out, and the audio programme with jumps), each scored by `playback_compare.py` against its forward read (playback-events plan Task 2.2); and with `--signal-loss`, the signal-loss plan's Phase 3 runs: crossings, an open tracking loop and a player's start on a disc with pits and recorded neighbours (J1–J8, with `ld-find-start`), laser rot (A/B, R1, R2) and the measured spurs with ld-decode's options for them (A1–A3) |
| `test_round_trip.py` | Self-tests of the runner's tables: each committed A/B project is its baseline plus the effect's keys alone, on both standards; the PAL references resolve, the Figure 11 edges, no PAL disc with both analogue audio and EFM, and the dropout runs: each pair and sweep point is its baseline plus the defect keys alone, sweep sizes within the §12.2.1 bound but the one beyond it, and the tolerance; and the playback runs: each mode's jump list reads the frames the mode should, in whole frames within the programme, the unintended jumps mid-field and sticking every revolution, the random start seeded, and the lead-in and lead-out discs' programmes starting at 55 mm; and the signal-loss runs: one-track crossings within the field blanking, the scan's crossing by the captures' law, the start-up's length, each run's disc and reference, the rot and spur runs differing from their baselines only in their keys, and A2's rows |
| `impairment_predictions.py` | The PAL disc impairments' predicted effect before the runs (PAL plan Task 8.1): the S11 narrow-band estimate through pit geometry, focus, tilt, the player and the phase-pit readout; the S10 time base; the S9 and S12 video SNR; the S11 crosstalk |
| `audio_compare.py` | The analogue audio comparator (audio and EFM plan Task 6.1): the decoded WAV aligned to the truth by cross-correlation and the multitone's phase slope, and measurements AU1–AU7 of the metrics document; `--standard pal` reads a PAL programme at 1920 samples a frame. `audio_efm_checks.py` scores the reference demodulator's audio with the same measurements |
| `test_audio_compare.py` | Self-tests on synthetic audio: the truth against itself, +0.5 dB, ld-decode's scale, sign and delay, a lost treble and crosstalk |
| `efm_compare.py` | The EFM comparator (audio and EFM plan Task 6.1): t-values aligned by a unique 1000-run window and a banded edit distance (EF1); BLER from an independent 14-to-8 demodulation and C1 syndrome check written from IEC 60908 (EF2), with the run-in after a restart and the run-out before a stop counted apart; subcode Q with its CRC (EF5); and decode-orc's PCM and sectors from the truth's and the decode's `.efm` (EF3, EF4); `--standard pal` takes PAL's 294-frame run-in and decode-orc's PAL source |
| `test_efm_compare.py` | Self-tests on a synthetic EFM stream from an encoder written in the test (C1 parity, interleave, inversion, subcode, merging bits): no block errors, a wrong byte, one t-value in 10³, the Q CRC, the run-in after a restart and the run-out before a stop, slips, the settling run, the sector and PCM comparisons; and the EFM table against the IEC 60908 transcription |
| `end_to_end.py` | Runs a programme of stills and moving clips through videosynth, ld-creator and ld-decode on five discs, for viewing: leaves the original and decoded CVBS side by side for decode-orc, with the comparator's measurements of each. NTSC only: it is a viewing aid, and the PAL round trip's decodes can be viewed the same way |
| `reference_decoder.py` | Runs the reference demodulator, a decoder written from IEC 60857, and for PAL from IEC 60856, alone (the C++ tool `tools/reference_demod`, built as `reference-demod`; TESTING.md, "Independent verification"): `decode_video` writes CVBS the comparator scores, `decode_audio` and `demodulate_audio` recover analogue channels I and II by §8 to a WAV aligned sample for sample with the truth's, and `demodulate_block` decodes one block of RF samples for `chroma_prediction.py`. The executable is `$REFERENCE_DEMOD` when set, else `build/tools/reference_demod/reference-demod` |
| `laservision_standard.py` | The IEC 60857 and IEC 60856 values and filters the scripts share with the reference demodulator: carrier frequencies, de-emphasis, the §9.1.7 playback equaliser, the video low-pass, the RF band and the capture filter's inverse |
| `vits_measure.py` | Absolute VITS measurements without a truth file: burst level and timing, VIRS, the NTC-7 composite and combination lines, found by content. Measures a decoded `.cvbs` (a PAL one by the PAL comparator's truth-conformance measurements, against IEC 60856 Figures 7–10), or raw RF through a line-locked IEC 60857 demodulation with an optional FM sideband fit, per line and averaged coherently over the lines (each sideband referred to its carrier and its modulation phase removed, so a real disc's noise averages out); used on real captures. `rf --standard pal` measures PAL RF frame-locked through the IEC 60856 chain (`line_lock.frame_locked_video`) with the PAL comparator's windows, adding the burst and the carrier envelope's ratios from sync tip to blanking and blanking to white (PAL plan Task 9.2) |
| `standard_burst.py` | Copies an NTSC truth with every colour burst replaced by the BT.470-6 burst (5.3 µs, 9 cycles), or a PAL truth with the BT.1700 burst (5.6 µs, 10 cycles), for the burst bisection of `docs-tech/user/ld-decode-findings.md`. The pinned videosynth's burst is already standard, so it matters only for truths from earlier videosynth versions |
| `test_vits_measure.py` | Self-tests of both on synthetic lines and synthetic FM, including the coherent sidebands under noise at random modulation phases |
| `burst_noise_bias.py` | Predicts, from the noise alone (a noisy run's decode minus the noiseless baseline's, in the burst window), the chroma change of a decoder that sets its chroma gain from the rms burst level, as ld-decode does (outliers plan Task 2.5, finding U7). NTSC only: it reads NTSC lines in IRE, and no PAL finding asks for it |
| `capture_survey.py` | Cuts, decodes and measures the same excerpt of several captures (and ld-creator RF) and tabulates them side by side, for the multi-disc comparison of `docs-tech/user/ld-decode-findings.md` ("Other discs"); `--standard pal` cuts with `ld-cut -p`, decodes with `ld-decode --PAL` and measures with `vits_measure.py --standard pal`. Its `excerpt` mode (real-disc plan Task 1.2) cuts an excerpt by catalogue label and picture or capture frame, records its SHA-256, VBI and radius in `excerpts.json`: on CAV from the picture number, cross-checked by the carrier envelope ratio against the model's over radius; on CLV from the programme time and the rotation rate of the line-timing error; PAL excerpts with `--standard pal` |
| `capture_catalogue.py` | The capture catalogue (real-disc plan Task 1.1): for every capture in the untracked manifest, its length, three excerpts, the line standard and sample rate from the demodulated sync, the VBI (CAV picture numbers, CLV time code, lead-in and lead-out) and whether EFM and the analogue audio carriers are present, from the spectrum; an excerpt without a 525- or 625-line frame is marked not locked and left out of the format and levels; writes `catalogue.md` by label. PAL (PAL plan Task 9.1): the standard from which chain finds sync (IEC 60856's on the 7.1 MHz carrier, IEC 60857's on 8.1 MHz), the §10 VBI from frame-locked 625-line frames, the subcarriers at 43.75 fH and 68.25 fH, EFM at 0.1–0.45 MHz, which of test lines 19, 20, 332 and 333 carry a signal, and a flag for a capture carrying both subcarriers and EFM (§13.4) |
| `test_capture_catalogue.py` | Self-tests on synthetic RF: PAL named by its own sync chain and NTSC finding no PAL line; the PAL subcarriers without EFM, and EFM without the subcarriers |
| `line_lock.py` | Line timing and line-locked RF without a truth file (real-disc plan Task 1.3): each line's 0H from the sync edge, refined by the burst's phase (the subcarrier runs continuously), and the RF resampled to 2730 samples per line by windowed-sinc interpolation; `--check-taps` compares the timing with an ld-creator run's D4, D5 and D7 taps. `--standard pal` (PAL plan Task 9.2): sync found below the pilot burst, the burst's V-switch taken out by one constant per line parity, and the RF frame-locked (12 fsc, 2 128 137 samples per frame, every third sample on the CVBS PAL lattice), frame line 1 found from the phase of the broad pulses (on 0H in field 1, mid-line in field 2); `frame_locked_video` gives the video and envelope on the CVBS lattice |
| `test_line_lock.py` | Self-tests on synthetic FM lines of known timing: a sinusoidal time-base error, the burst's gain over the sync edge, line numbering across gaps, the gap fill, the interpolator and the line-locked grid; on PAL, timing below the pilot through the V-switch, frame line 1 from the broad pulses with and without a sixth equalising pulse, the frame-locked lattice and video, and a delay undone by frame-locked RF |
| `readout_radius.py` | The readout response against radius on GGV1069 (outliers plan Task 4.1, real-disc plan Task 3.2): burst, VIRS chroma, multiburst and carrier envelope ratio, capture minus model; extra FM deviation against readout curvature and tilt from the multiburst packets' first sidebands; the second lower sidebands; and fits of the effective NA and pit width per player on some radii, checked on the rest, with `S11.vlp830_equivalent_optics` checked on the same data; `--pairs` for other discs, and `--apply NA,CURVATURE` to score fixed values on them (a held-out check). `--pal SPEC.json` (PAL plan Task 9.3): the burst, D2 and the envelope ratios of PAL excerpts against the model at their radii, fitted with NA and a gain about 7.1 MHz, each `--apply` pair held fixed, and the `S12.vlp830_fit` front end |
| `test_readout_radius.py` | Self-tests of the deviation and curvature split and of the readout change against the model's, on NTSC and PAL; the PAL gain's centre, the VLP830 response against Fig. 8, and the PAL table reader |
| `timebase_spectrum.py` | The spectrum of a capture's line-timing error (outliers plan Task 4.4, real-disc plan Task 3.6): the rotation rate and ten harmonics (µs p-p, and the eccentricity the fundamental implies), the period offset and drift, the residual in bands and its spectral density per octave with a power-law slope fitted over 1–32 Hz, each harmonic's phase relative to the fundamental and, on CAV, from frame line 1 (HLD open-points plan Task 4.1), and the IEC 60857 §4.19.1 weighted total against its limit at the excerpt's radius; `--standard pal` with PAL's line timing, bands to 7.8 kHz and IEC 60856 §4.19.1's limits (12 → 4.6 µs, corner 25 Hz; CLV 12 µs, 25 → 9 Hz) |
| `test_timebase_spectrum.py` | Self-tests on synthetic timing series: harmonics and period offset, a CLV rotation rate, the residual bands, the §4.19.1 limit and weighting, and the eccentricity inversion; PAL's limits and bands |
| `dropout_survey.py` | The dropouts of real captures (HLD open-points plan Task 1.1), NTSC and PAL: for each catalogued capture, 30-frame excerpts at the catalogue's three positions; events on the carrier envelope (below 0.2 of its median, a filled core, quiet guards, so the chroma ripple of saturated colour is not counted); each event's length and depth by inverting the envelope's calibrated response, its edges, its half-depth duration and the baseband step per unit of carrier loss (the split of D2); its place on the disc from the line timing; on CAV, events on consecutive revolutions linked into defects classed as spots, scratches or soft-edged defocused defects (with their distance from the information layer, from the edge and the §11 optics); the density per cm² of quiet track, the sizes along and across the track, §12.2.1's 100 µs bound, and the fit of Isailović's three size laws |
| `test_dropout_survey.py` | Self-tests on synthetic carriers with known dropouts: positions, length and depth through the inversion, soft and sharp edges, a chroma-rate train rejected, nothing on a clean carrier, the baseband split, PAL's band; linking on consecutive revolutions, a drifting chain as a scratch with its angle, the defocused class and its distance, the density; the three size laws recovered from seeded samples |
| `artefact_survey.py` | The capture survey of the signal-loss plan (Task 2.1), with no decoder: the players' starts (silent lead, run-up of the disc's speed read from the RF spectrum, the audio carriers and the line period; lines in the silent lead and their level in play), track crossings in the first seconds, the audio subcarriers' products, an echo at the sync edges, and the carrier and noise along the disc for laser rot. Names captures by label only |
| `test_artefact_survey.py` | Self-tests on synthetic signals: a speed recovered from a stretched spectrum and refined from the audio carriers; a start's silent lead and run-up; a line and its power; a square law's products and none from linear RF; an echo's delay and gain, and none below −40 dB; a crossing counted and timed; the rot measures' low share and background |
| `baseband_replica.py` | The baseband replica of the video below the carrier (outliers plan Task 4.2, real-disc plan Task 3.1, finding U8): the H1 transfer from the RF's instantaneous frequency to the RF below 2 MHz per MHz of deviation, its coherence, phase and profile, the incoherent floor, and the line-rate structure, the same way on ld-creator's RF and a capture; `--standard pal` with PAL's carrier band, bands clear of the subcarriers (0.1–0.5, 0.8–0.95, 1.2–1.75 MHz) and line rate |
| `test_baseband_replica.py` | Self-tests on synthetic RF with a known replica, its sign, none, added noise, line-rate lines and dropouts; the replica on PAL's bands and line rate |
| `crosstalk_noise.py` | Crosstalk and surface noise on real captures (outliers plan Task 4.3, real-disc plan Tasks 3.3 and 3.4), on line-locked RF: `noise` (VITS lines averaged coherently over the frames; the residual's CNR in 30 kHz and its phase part against its amplitude part), `clv` (the blank lines' residual regressed on the signal read one revolution earlier and later), `stills` (CAV still-run boundaries against their run-mates) and `scan` (finds the still runs). Long excerpts are filtered in float32 at a fast FFT length, about 4 GB for 100 frames. `--standard pal` works on frame-locked RF with PAL's carrier band, blank lines and four-frame colour sequence |
| `test_crosstalk_noise.py` | Self-tests on synthetic carriers: the CNR from the in-phase part, slow phase wander as a quadrature excess, additive noise that does not follow the envelope, the neighbour coefficient at a still boundary, the CLV lag search, and frame starts from the vertical-interval gaps; on PAL, frame starts, averaging over four-frame colour sequences and the frame's analytic signal |
| `chroma_prediction.py` | Carries the truth's VIRS and NTC-7 composite lines through pre-emphasis, FM, the limiter, the cutting exposure, the readout transfer of the actual pit train (pit geometry, focus, tilt) and the reference demodulator's decode, and predicts each disc impairment's C1, B1, C1b, F3g and F3d change against the ideal disc (outliers plan Task 2.4), and the cut through the recorder's aperture corrector (Task 5.3). NTSC only: the PAL predictions use the narrow-band estimate of `impairment_predictions.py`, and the full chain's PAL port waits on PAL metrics open item 16 |
| `test_chroma_prediction.py` | Self-tests of the aperture corrector's laser pattern: a carrier at its crossover unchanged, the segment levels against the pattern evaluated directly, and its strength |
| `fit_ddd_filter.py` | Fits the DomesdayDuplicator anti-alias filter's effective component values to the measured board (register S13.filter_fit); prints the values the model uses and the residuals. `response(f)` is the fitted chain, which the reference demodulator divides out and `chroma_prediction.py --capture-filter` applies |
| `fit_vlp830_response.py` | Fits the `bbc_vlp830` player profile to the digitised BBC RD 1986/01 Fig. 8 (register S12.vlp830_fit); holds the digitised points and describes how they were read; prints the poles and the residuals |
| `compare_bbc_fig6.py` | Compares the readout model's attenuation at 17 MHz against radius with the digitised BBC RD 1986/01 Fig. 6 (register S11.vlp830_equivalent_optics): holds the points and describes how they were read; fits the reference optics, an offset, and an offset with an effective NA |
| `compare_vlp_papers.py` | Compares the readout and noise models with the figures of the Philips video-disc papers (Hopkins 1979 Figs. 13 and 14; Bögels 1976 Figs. 12, 14 and 17; Bouwhuis & Braat 1978 Fig. 3) and the duty-cycle products of Jacobs 1978 and Bögels, whose points it holds; and fits a constant pit length bias to the video replica measured on captures (outliers register P8, R5, G7, G8). Its phase-pit readout takes any duty cycle, focus error, and tracks of different pit frequency |
| `bouwhuis_tables.py` | Parses the digitised figure tables of a Bouwhuis et al. (1985) extract (kept outside the repository) into one long-form CSV per table, keeping each cell as printed with its flags (≈, merged, gaps, bounds, ranges), and an index with each table's page and reading error (validation plan Task 2.4) |
| `compare_bouwhuis.py` | Checks the book's analytic results (eqs. 2.14, 2.21, 2.25, 2.47, 2.48, 2.51–2.53, 2.56, 2.60, 2.61, 3.20), implemented independently, and the readout model at each figure's parameters against those CSVs; reports residuals against each figure's reading error and marks presumed parameters (validation plan Task 2.4) |
| `readout_probe.cpp` | Development probe for `compare_bouwhuis.py`, which compiles it against `build/libld_creator_core.a`: the linear readout transfer, the pupil aberration, and a phase-pit train of any duty cycle on any tracks through the model's `PhasePitPupilField` (checked against `PhasePitPeriodicResponse` at 50 %). Not part of the build |
| `phase_pit_convergence.py` | Refines each discretisation of the phase-pit readout in turn (pupil quadrature, Q table, frequency grid, mode and track-part floors, kernel table, window, and `PhasePitPeriodicResponse`'s own quadrature) and estimates the default's error in rendered pit trains by Richardson extrapolation, against the S11 note's tolerances (validation plan Task 2.3); writes `build/phase_pit_convergence/report.md` |
| `phase_pit_convergence.cpp` | Development probe for `phase_pit_convergence.py`, which compiles it against `build/libld_creator_core.a`: renders the unit tests' pit trains and three-track spiral at any discretisation through the settings structs of `phase_pit_optics.h` and `phase_pit_renderer.h`. Not part of the build |
| `rcwa_grating.py` | An independent rigorous coupled-wave analysis of a 1-D lamellar grating (Moharam et al. 1995; TM with the Lalanne–Morris/Li factorisation), checked against a published metal-grating benchmark, and the bound it puts on the scalar phase-pit readout: diffraction orders of the cross-track and along-track pit gratings on aluminium at 632.8 and 780 nm, and the read signal's fundamental and mean against pit frequency, rigorous against scalar (validation plan Task 2.5). Writes `build/rcwa_grating/report.md` |
| `pit_sensitivity.py` | Sweeps the unsourced pit geometry (top width 0.48–0.58 µm from Legierse & Pasman's replica SEM, walls 0–65°, depth λ/(4n) to 0.12 µm) through the phase-pit readout via `readout_probe.cpp`, and reports the change in carrier level, HFMI, mean and second harmonic, to rank the unknowns (S9 note, open items). Optional argument: a Markdown output path |
| `audio_efm_levels.py` | The analogue subcarrier and EFM levels and the subcarriers' video-independent products (2f_I − f_II, 2f_II − f_I) in any 40 MSPS RF, against the carrier's envelope at blanking, measured the same way on ld-creator's RF and on a capture (audio and EFM plan Task 8.3); and the carrier's envelope from sync tip to blanking, the recorded subcarrier level from the carrier's AM at f_II − f_I, the second-harmonic products 2f_c − f_I and 2f_c − f_II, the carrier on EFM peaks and the video SNR of lines 11–15 (outliers plan Tasks 3.1–3.4). `--standard pal` measures PAL RF: the IEC 60856 subcarriers, the sync-to-white band, lines 8–15 and 320–327 for the SNR, and sync found below the pilot burst (PAL plan Task 6.4) |
| `level_decomposition.py` | Splits GGV1069's subcarrier levels, capture minus model, into a constant, a readout term estimated from each capture's own sync tip → blanking ratio, and a per-player term, fitted on some radii and checked on the rest (outliers plan Task 3.2). NTSC only: GGV1069's IEC 60857 subcarriers and 30 rev/s; GGV1011's PAL levels are `audio_efm_levels.py --standard pal`'s |
| `cx_model.py` | A second model of the CX compressor (A2), written from the A2 note alone: the steady state of a tone, for the static curve. It draws the CX figure and checks A2 (A2 note, Verification) |
| `audio_efm_derivations.py` | The derivations behind the audio and EFM stage notes (audio and EFM plan, Phase 1): the Figure 23 EFM low-pass by nodal analysis against the Amendment 2 §13.1.2 table (`lowpass`); the analogue subcarrier level in closed form against an exact pit-train spectrum (`levels`); the EFM level from a digital-silence `.efm`, as Figure 25 measures it (`efm-level`); the tolerance of `efm_signal_shaper.low_pass_cutoff_mhz` and the §13.1.2 table at its edges (`lowpass-cutoff`); and the reference statistics S6 calibrates its levels on, P_RBW and the distribution of \|e\| (`efm-statistics`). Both run on the output of `tests/functional/projects/ntsc_efm_digital_silence_videosynth.yaml`, the reference digital-silence stream, whose EFM and WAV are both silent; `pal_efm_digital_silence_videosynth.yaml` is PAL's. `levels` and `level-readings` take `--standard pal` (PAL plan Task 6.4). `audio-floor` derives the AU4 noise floor with EFM from the `.efm` of `ntsc_audio_efm_round_trip_videosynth.yaml` (NTSC only: a PAL disc has no analogue audio with EFM) (its Silence section: each subcarrier amplitude-modulated by 1/√(1 − x_E²), whose frame-rate lines at f_II − f_I fall in the other channel's band), at the nominal levels and the Task 8.2 edges, against the reference demodulator; `audio-floor-measure` splits a reference-demodulator WAV's AU4 into those lines and the rest (outliers plan Task 2.6); `level-readings` gives the recorded levels under each reading of "in the recorded frequency spectrum" and the Figure 25 EFM level as rms, sample, peak and quasi-peak detectors read it (outliers plan Task 3.1) |
| `regression_hashes.py` | The regression check of one standard, `--standard ntsc` (the default) or `pal`: `record` runs every committed ld-creator project of that standard (in `tests/functional/projects/`, `scripts/projects/` and `docs-tech/user/disc-model/examples/`) on its videosynth input (kept between runs until `videosynth --version` changes), as committed (or its first 10 frames, outside `FULL_LENGTH_PROJECTS`) and as a two-frame run with every stage it has tapped, and keeps the SHA-256 of the RF's samples (as `.s16` bytes, whether it is `.ddd.flac` or `.s16`), each tap file and the resolved project (without its build version and its RF file hash) in `build/ntsc_hashes/hashes.json` or `build/pal_hashes/hashes.json`; `check` reruns them and reports each difference, resolved projects line by line. `--only` limits either mode to some projects, `--jobs N` runs N at once (default: the cores / 6), `--ld-creator` runs another binary, and `check --ignore-video-standard` drops the `resolved.video_standard` line, for a record made before it existed |
| `test_regression_hashes.py` | Self-tests of `regression_hashes.py`: which projects and programmes each standard takes (PAL and NTSC programmes share file names), that every committed project has one standard and an input a programme of its standard writes, the tap run's project, the resolved project's name beside either RF format and what its normalisation drops, and that an input is made again when the videosynth version changes |
| `doc_diagrams.py` | Draws the SVG figures of the published site's Mastering Process pages (`docs/mastering-process/images/`) from the stage notes' equations, the readout functions in `rf_analysis.py`, the EFM filters of `audio_efm_derivations.py` and the CX model of `cx_model.py`; `--check` fails if a committed figure is stale. The one script that writes into the source tree: its output is documentation, not generated media |

## Independence

The tools are written from the stage notes' equations and first principles.
They import nothing from ld-creator and nothing from ld-decode, so a check
built on them does not share the implementation's errors. The comparator
decodes the VBI itself, from IEC 60857 §10, and uses nothing from ld-decode
but its output files. For example, the
readout transfer is integrated by adaptive quadrature rather than the
implementation's Gauss–Legendre rule, and the S7 reference edges come from
φ alone rather than from the Hermite interpolant on φ and f.

## Regression hashes

A change that is not meant to move a standard's output must leave every
committed project of that standard byte-identical. Record the hashes once
per standard, on the unchanged tree, and check them after each change:

```bash
nix develop "git+file://$PWD" --command python3 -E -B scripts/regression_hashes.py record
nix develop "git+file://$PWD" --command python3 -E -B scripts/regression_hashes.py check
nix develop "git+file://$PWD" --command python3 -E -B scripts/regression_hashes.py --standard pal record
nix develop "git+file://$PWD" --command python3 -E -B scripts/regression_hashes.py --standard pal check
```

Each standard has its own work root and record: `build/ntsc_hashes/` and
`build/pal_hashes/`. A videosynth project's standard is its preset; an
ld-creator project is PAL if it is named `pal_*`, reads a `pal_*` input or
reads a file only a PAL programme writes. PAL and NTSC programmes share some
file names (`round_trip.cvbs`, `efm_data_round_trip.cvbs`,
`cx_round_trip.cvbs`), so a project reading one of those is NTSC unless it
is named `pal_*`.

`record` with `--ld-creator <copy>` runs a saved binary, so the build can
change while it runs. Two inputs are written by no videosynth project, and
the script links a programme of the same standard under each name: the NTSC
example projects' `{output}/ntsc_cav.cvbs` is the audio and EFM round-trip
programme, and `ideal-pal-cav.yaml`'s `{output}/pal_cav.cvbs` is the three
frames of PAL bars. A project runs at its committed length only if it is
one of the script's `FULL_LENGTH_PROJECTS`, which with every project's
two-frame tap run reach every line and branch that full-length runs of all
the projects do (measured with gcov); the others run their first 10
frames. `--jobs N` runs N projects at once (default: the cores / 6; cap the
memory, AGENTS.md §5), and `--only <text>` limits a run to the projects
whose path contains it.

## Self-tests

```bash
nix develop "git+file://$PWD" --command python3 -E -B -m unittest discover -s scripts -p 'test_*.py'
```

Acceptance (plan Task 6.1): a synthetic tone, quantised as the Domesday
Duplicator would quantise it, is recovered to within 1 kHz, and synthetic
edges to within 0.1 ns. The phase-crossing test is tighter, at 0.1 ps,
because S7's check uses it against a 4 ps budget.

Acceptance (real-disc validation plan Task 1.4): on white and AR(1) noise,
and on y = h∗x plus independent noise through a known FIR filter, the
intervals of the Welch PSD, coherence, H1 gain, phase and joint region and
the residual spectrum cover the truth at their stated level: 400 seeded
records, ten independent bins each, within three binomial standard
deviations. The dropout detector finds dropouts inserted into a synthetic
FM carrier, and flags their lines, with none on the clean carrier. On
ld-creator disc RF the clean envelope falls to 0.45 of its reference only
for under 0.25 µs at black-to-white steps, and to 0.55–0.6 over white
lines at the inner radius (0.36, briefly, with 50 dB surface noise), which
sets the 30 % default threshold.

## Stage checks and occupancy survey

```bash
nix develop "git+file://$PWD" --command cmake --build build
nix develop "git+file://$PWD" --command python3 -E -B scripts/verify_stages.py
```

Options:

- `--build-dir <dir>`: the build tree. The default is `build`; the script
  uses `<dir>/ld-creator` and writes to `<dir>/verification/`.
- `--skip-patterns`: leave out the occupancy survey (Task 6.3).
- `--skip-impairments`: leave out the disc-impairment checks (Phase 8).
- `--skip-noise`: leave out the noise, crosstalk and player checks
  (Phase 9).
- `--skip-audio`: leave out the audio and EFM checks.
- `--skip-defects`: leave out the disc defect checks.
- `--skip-playback`: leave out the playback-event checks (their played-EFM
  check runs with the audio and EFM checks).
- `--only-audio`: run only the audio and EFM checks.

The script does the following:

1. It runs videosynth on `projects/vits_videosynth.yaml`: one frame of a
   photograph, with NTC-7 and FCC test lines.
2. It runs that frame through ld-creator at CAV 55, 80, 110 and 144.99 mm
   and CLV 10.1 and 11.4 m/s, with the taps each check needs. It writes
   each run's project as JSON, which is valid YAML.
3. It checks:
   - S3 and S5;
   - S4 against its analytic transfer function;
   - S7 edges against φ;
   - S8 track positions against the note's formulas;
   - S11 modulation depth and demodulated video gain against the note.
   - The disc impairments, each on the same frame at 55 mm:
     - S10 eccentricity at 51.7 µm. The `playback_mechanics` (D7) tap's
       playback times against the `recording_limiter` (D4) times: the
       carrier's modulation at the rotation rate against e/r, and the
       timing swing against 2r·asin(e/r)/v.
     - The S10 time-base spectrum (HLD open-points plan Task 4.3): three
       rotation harmonics, one rising with radius, 200 ns rms of wander,
       5 ppm of speed offset and 0.5 ppm/s of drift. The D7 times, matched
       to D4 by arc length (D5), against
       the spectrum recomputed in NumPy (the wander's lines drawn by the
       same SplitMix64 rule), to 1e-12 s; then the harmonics' amplitude and
       phase from the RF, line-locked and fitted with
       `timebase_spectrum.analyse` after the other parts are removed,
       against the keys (2 % + 0.02 µs, 5°).
     - S8 cutting exposure (0.6 µm spot, threshold 0.4). The D5 edges
       against the exposure crossings recomputed from D4 in NumPy, to
       1e-12 m.
     - S11 with 1.3 µm focus error and with 10 mrad tangential tilt. The
       photocurrent's harmonics against `rf_analysis.readout_transfer_aberrated`,
       a separate integration of the aberrated pupil.
     - S9 pit geometry (0.8 µm, 45° walls), read by the linear model. The
       photocurrent's harmonics and mean against
       `rf_analysis.readout_transfer_pit`.
   - The phase-pit readout (plan Task 10.1): 0.4 and 0.8 µm pits with 45°
     walls at 55 mm and 0.4 µm pits at 144.99 mm. The photocurrent's mean
     and first three harmonics in each constant-level window against
     `rf_analysis.phase_pit_train`.
   - Noise, crosstalk and the player (Phase 9), each as an A/B pair of runs
     whose taps are subtracted:
     - S9/S11 surface noise at 55 dB, at 55 and 144.99 mm: the noise's
       density in 1 MHz bands against `rf_analysis.surface_noise_density`,
       and the video SNR demodulated on the blank VBI lines (IEC 60857
       §12.2.2) against `rf_analysis.predicted_video_snr_db`.
     - S11 crosstalk on three CAV frames of the test patterns at 55 mm with
       0.8 µm pits: the difference against the followed track's own
       photocurrent one frame either side, whose transfer must be
       `H(ν; p)/H(ν; 0)` from `rf_analysis.readout_transfer_pit`.
     - S11 tracking offset 0.1 µm: harmonics against the offset transfer.
     - S12 detector noise at 60 dB: its level and flatness; and the
       `bbc_vlp830` profile: the D8 → D9 transfer against the fitted
       response.
4. The disc defect checks (`defect_checks.py`). Two CAV frames of
   `projects/patterns_videosynth.yaml` at 80 mm, with 51.7 µm of
   eccentricity and 1 µs p-p of time-base error at 7 Hz, are run with and
   without a dense `disc_replicator.defects` block (spots at 10 000 per
   cm², a fifth of them modulation losses; 3 000 scratches; defocused
   defects at 10 per cm²), with the `disc_replicator` tap. 80 mm keeps the
   track clear of the 55 mm edge of the scratches' area. The ratio of the
   two RF carrier envelopes, relative to its median (the capture scale
   differs between the runs), is the signal the defects leave. It checks:
   - the `.dropouts.meta`: the extension's schema (`dropout_run`,
     user_version 5), and its rows equal to those rebuilt from the tap's
     crossing times on the input's 4fsc clock;
   - each isolated dropout's 50 % points against the truth rows' ends,
     carried to playback time by the eccentricity and the time-base
     error, within ±0.15 µs after one common delay;
   - its 50 % duration against the chord over the speed, and, for those
     of 2.5 µs or more, its plateau against 1 − δ (0 for a modulation
     loss) within 0.03, inside the keys and the D4 chords;
   - the defocused edges' 10–90 % time against 2·u₉₀·ρ_f/v within 5 %,
     and the distance recovered from it inside `distance_mm`;
   - that the ratio stays within 0.02 of 1 outside every crossing's reach;
   - the tap's crossings against the law: the spot, scratch and defocused
     counts against ρ·E[w]·L, (N/A)·E[l]·E[|sin α|]·L and ρ·E[D]·L (3σ
     with a variance of 2μ, each defect being crossed on up to two turns),
     the spot chords against the law's length-biased chord distribution
     (two-sample Kolmogorov–Smirnov, p ≥ 0.001), the modulation share,
     and every defect's values inside its keys.
5. The playback-event checks (`playback_checks.py`). Frames of
   `projects/patterns_videosynth.yaml` are run on a CAV disc at 55 mm,
   read from frame 1 for 12 fields with a jump back a track, a jump on a
   track and an unintended jump mid-field, and on a CLV disc for 6 fields
   with two unintended jumps. From the S5 phase tap and the RF alone it
   checks:
   - each segment's recording-time offset in `.playback.json` against
     the disc geometry (CAV: whole revolutions; CLV: the time at which
     the spiral's radius has grown by the tracks jumped);
   - the RF carrier, sample by sample in every segment, against the S5
     phase at the recording time the truth names: the same constant
     phase difference in every segment, lost if the previous segment's
     offset is used instead;
   - each splice's frame, field and line, recomputed from the segments.

   With the audio and EFM checks, an EFM disc with jumps is checked too:
   each segment's channel bits, and `.played.efm` against the input
   `.efm` placed by the E1 timing contract and cut at those spans.
6. It runs videosynth on `projects/patterns_videosynth.yaml`, and each
   legal-range pattern (100 % bars and the full-range ramp are left out)
   through ld-creator three times: at 55 mm and 144.99 mm with the
   DdD profile, and at 144.99 mm with the ideal profile. It records each
   pattern's frequency range, occupied band and residual above 20 MHz.
7. The audio and EFM checks (audio and EFM plan, Phase 5;
   `audio_efm_checks.py`). It writes the seeded media of
   `audio_efm_test_media.py`, then runs videosynth and ld-creator
   `--validate` and videosynth on the two committed projects,
   `tests/functional/projects/ntsc_audio_efm_round_trip_videosynth.yaml`
   (analogue test audio on pair 0, EFM digital audio on pair 1) and
   `ntsc_efm_data_round_trip_videosynth.yaml` (EFM data with a gap). All runs
   are CAV at 55 mm. It checks:
   - The S6 lines on 10 frames of the Silence section, with the video
     replaced by blanking so that the carrier is one line: with analogue
     audio only, the subcarriers at −26 dB, their frequencies, and the
     intermodulation and carrier sidebands against the S6 closed form;
     with EFM as well, the subcarriers at −30 dB and the EFM beside them.
     Each line is integrated exactly from the D4 edges.
   - The A4 deviation of the 1 kHz tone, from its tap, against
     100 kHz·A·(1 + jωt₁) fitted to the WAV.
   - The A3 pre-emphasis of the sweep, demodulated from the RF of the
     programme (Silence to Multitone), against 100 kHz·|1 + jωt₁|.
   - The reference demodulator's audio from the same RF against the WAV:
     level, response, THD+N, noise, crosstalk, polarity and delay.
   - `efm_measure.py`: the EFM t-values from D4 with an ideal clock on
     digital silence, programme audio and data across the gap, and from
     the captured RF; the Figure 25 level and the spectrum's shape.
   - The RF spectrum below 3.5 MHz, the residual above 20 MHz with and
     without audio and EFM, and the DdD capture chain's transfer over the
     EFM band against its AC coupling and shelf (S13).

The results go to `<dir>/verification/results.md` and `results.json`, and
the tool commands and their output to `runs.log`. The exit status is 1 if
any check fails. A full run takes about a quarter of an hour, the audio
and EFM checks about half of it.

The recorded results are in the stage notes' Verification sections
(`docs-tech/user/disc-model/s03…s11`, `a03`, `a04`, `s06`, `e01`, `e02`; the
defect checks in `s09`)
and in `docs-tech/user/disc-model/rf-occupancy.md`.

### PAL

```bash
nix develop "git+file://$PWD" --command python3 -E -B scripts/verify_stages.py --standard pal
```

The same checks from IEC 60856 (PAL plan Phase 6), written to
`<dir>/verification/pal/`. The options are as above. The differences:

- The frame is `projects/pal_vits_videosynth.yaml`: a photograph with the
  §9.1.2 pilot burst and the §9.1.3 test lines (`vits17` on line 19,
  `laserdisc-multiburst` on line 20, ITU composite and combination on 332
  and 333). The runs are at CAV 25 rev/s and CLV 8.4 and 9.5 m/s.
- S3 is checked against Figure 11, S4 against Figure 12, and S5 at sync
  tip, blanking, white and the pilot burst. The pinned videosynth's pilot
  is a triangle, so its check fits the fundamental with the aliases of its
  odd harmonics at 4fsc and compares continuous reconstructions.
- The eccentricity is 51.8 µm and the surface noise 63 dB. Bands beyond
  the readout cut-off (10.92 MHz at 55 mm) are not measured.
- The reference demodulator (PAL plan Task 6.3) decodes the carrier
  diagnostic and the 145 mm disc with the ideal capture, and is scored
  against the truth CVBS on the levels, the line-20 multiburst (F1) and
  the chroma (C1, C4) of the metrics document; the DdD and 55 mm decodes
  are reported.
- The survey and the defect checks run `projects/pal_patterns_videosynth.yaml`.
  The defects are the same as on NTSC: they belong to the disc.
- `run_pal_checks` replaces the audio and EFM checks. A PAL disc carries
  analogue audio or EFM, never both, so:
  - the analogue checks run on `projects/pal_audio_round_trip_videosynth.yaml`:
    the S6 lines at −26 dB, the subcarrier frequencies, the A4 deviation,
    and the reference demodulator's deviation, level, crosstalk and noise;
  - the EFM checks run on the PAL digital silence and data gap of
    `tests/functional/projects`: t-values from D4 and from the DdD RF, and
    the Figure 26 level, −27 dB.

The results are in the stage notes' PAL sections and in the PAL section
of `docs-tech/user/disc-model/rf-occupancy.md`.

### Standalone tools

`efm_measure.py` and the reference demodulator's audio mode also run on
their own, on any run's resolved project and taps (either standard):

```bash
python3 -E -B scripts/efm_measure.py <run>/rf.resolved.yaml <run>/taps/recording_limiter \
    [--begin S] [--end S] [--level] [--rf <run>/rf.ddd.flac] [--json out.json]
build/tools/reference_demod/reference-demod audio <rf.ddd.flac> <rf.resolved.yaml> <out.wav> \
    [--deviation out.f64] [--threads N]
```

## Round trip

```bash
nix develop "git+file://$PWD" --command cmake --build build
nix develop "git+file://$PWD" --command python3 -E -B scripts/round_trip.py
```

Options:

- `--build-dir <dir>`: the build tree (default `build`); the script uses
  `<dir>/ld-creator`.
- `--output-dir <dir>`: where to write (default `<build-dir>/round_trip`).
- `--baselines <name>…`: the baselines to run. The default is the plan's
  four: `carrier`, `cav_inner`, `cav_outer` and `clv`. `cav_inner_equalised`
  is the MTF bisection run of the metrics document, run by name.
- `--no-reference`: skip the reference demodulator.
- `--threads <n>`: ld-creator's thread count; the RF does not depend on it.
- `--variants [<name>…]`: the committed A/B projects
  (`ntsc_round_trip_cav_inner_<effect>.yaml`); all of them when none is
  named.
- `--sweep [<name>…]`: the sweep points of `SWEEPS`, each written as a
  project into `<output>/sweep/` and run there; all of them when none is
  named. `sweep_eccentricity_90` and `sweep_eccentricity_90_145mm` go
  beyond §4.19.1, to the largest eccentric part measured on real discs
  (outliers plan R10), with `allow_out_of_tolerance`.
- `--audio [<name>…]`: the audio and EFM discs of `AUDIO_RUNS` (below); all
  of the Phase 6 and 7 discs when none is named. Each one's video-only
  reference is run too. `--baselines --audio` runs them without the video
  baselines.
- `--standard pal`: the PAL round trip (below), into
  `<build-dir>/round_trip_pal` by default.
- `--audio-impairments [<name>…]`, `--audio-tolerance [<name>…]`: the audio
  programme on the impaired discs, and at each new toleranced key's edges
  (below); all of them when none is named. Each run's reference, and its
  references in turn, are run first.
- `--audio-dropouts [<name>…]`: the audio and EFM discs with disc defects
  (Dropouts, below); all of them when none is named.
- `--playback [<name>…]`: the playback-event runs (Playback events, below);
  all of them when none is named.
- `--reuse`: keep each run's existing RF and decode instead of rerunning
  ld-creator and ld-decode, and score them again.

A/B runs also run the baselines they compare with. A run whose effect needs
a setting the baseline lacks (crosstalk and tracking offset need the pit
geometry) is judged against the run its `reference` names, which is run
first. Each A/B run is scored
like a baseline, then compared with its baseline frame by frame. A
measurement's A/B verdict is confirmed when every paired frame changed by no
more than the measurement's threshold.

The script does the following (on NTSC; `--standard pal` does the same with
the PAL projects and `ld-decode --PAL`, below):

1. It logs the tool versions: the ld-creator commit and build, the
   videosynth and ld-decode versions with their `flake.lock` pins, and
   decode-orc's pin.
2. It runs videosynth on
   `tests/functional/projects/ntsc_round_trip_videosynth.yaml`: 100 NTSC CAV
   frames with LaserVision VITS and VBI codes.
3. It checks the comparator against itself: the truth against itself must
   be confirmed, and the truth against the truth + 2 IRE refuted.
4. For each baseline, it runs ld-creator on
   `tests/functional/projects/ntsc_round_trip_<baseline>.yaml`, decodes the RF
   with `ld-decode --NTSC` (adding `-m 0` for RF with no readout MTF), and
   compares the decoded CVBS with the truth.
5. It decodes the same RF with the reference demodulator (with the playback
   equaliser, and for disc RF the inverse readout transfer) and compares
   that too. If the reference decoder recovers the truth, the RF carries the
   IEC 60857 signal. On RF captured through the Domesday Duplicator
   (`rf_capture.profile: domesday_duplicator`) it also divides by the
   DdD's anti-alias filter and amplifier, from the netlist
   `fit_ddd_filter.py` fits to the board's measured response (register
   S13.filter_fit). Both inverses apply where the readout transfer H is
   at least 0.02 (`MIN_TRANSFER`); the filter's is taken up to 14 MHz,
   the top of the fit band, and held at its value there above, where the
   filter's stopband would otherwise raise the noise.

The results go to `<output-dir>/results.md` and `results.json`, and the tool
commands, their output and their run times to `runs.log`. The exit status is
0 when every judged prediction is confirmed, 1 when one is refuted, and 2
when a tool or the comparator's own check fails; the exit status follows
ld-decode's verdicts only. The four baselines take about eight minutes.

The comparator also runs on its own:

```bash
python3 -E -B scripts/cvbs_compare.py <truth.cvbs> <decoded.cvbs> [--json out.json]
```

and so does the reference demodulator:

```bash
build/tools/reference_demod/reference-demod <rf.ddd.flac> <truth.cvbs> <out.cvbs> \
    [--playback-equaliser] [--mtf <resolved project>] [--threads N]
```

The recorded results are in `docs-tech/user/ntsc-round-trip-metrics.md`
("Results"), and the discrepancies in `docs-tech/user/ld-decode-findings.md`.

### PAL

```bash
nix develop "git+file://$PWD" --command python3 -E -B scripts/round_trip.py --standard pal
```

runs `tests/functional/projects/pal_round_trip_videosynth.yaml` and the
`pal_round_trip_<baseline>.yaml` baselines (`carrier`, `cav_inner`,
`cav_outer`, and `clv` at 8.4 m/s) into `<build-dir>/round_trip_pal`. Each
RF is decoded by `ld-decode --PAL` twice, with its defaults and with
`--no_mtf_servo --no_chroma_dg --no_auto_chroma`, and once by the reference
demodulator from IEC 60856. The comparator's own check adds 2 % (14 mV)
to the truth. `results.md` adds the truth's conformance to IEC 60856 and
the comparator's floor. `--audio` runs the PAL programmes of
`PAL_AUDIO_RUNS`: `analogue_<g>`, `efm_audio_<g>` and `efm_data_<g>`, each
with its video-only reference, on each geometry `<g>`. `--variants`
runs the committed `pal_round_trip_cav_inner_<effect>.yaml` projects and
`--sweep` the points of `PAL_SWEEPS`, at the IEC 60856 limits and
tolerance edges (PAL plan Tasks 8.1 and 8.3). Each is decoded both ways
and each decode is judged against the same decode of its reference.
`--audio-impairments` and `--audio-tolerance` run `PAL_IMPAIRMENTS` and
`PAL_TOLERANCES` on the analogue disc and, separately, the EFM audio disc
(PAL plan Tasks 8.2 and 8.3). The CX runs (`cx_<g>`, `cx_off_<g>`) record
`pal_cx_round_trip_videosynth.yaml` with analogue audio alone, A2 on
against A2 off, as on NTSC.
The recorded results are in `docs-tech/user/pal-round-trip-metrics.md`.

### Audio and EFM

With `--audio`, after the video runs:

1. `audio_efm_test_media.py` writes the seeded multitones and sector image
   into the output directory, and videosynth runs the programmes the
   chosen discs need there: `ntsc_audio_efm_round_trip_videosynth.yaml`,
   `ntsc_efm_data_round_trip_videosynth.yaml` and
   `ntsc_cx_round_trip_videosynth.yaml`.
2. The audio and EFM comparators check themselves: the truth WAV against
   itself is confirmed and at +0.5 dB refuted; the truth `.efm` has no
   block errors, and one t-value in 10³ changed gives a BLER above zero.
3. Each disc of `AUDIO_RUNS` is recorded: for each baseline geometry, the
   audio programme's video alone (`audio_video_<g>`), with the analogue
   audio (`audio_<g>`), with analogue and EFM audio (`audio_efm_<g>`), the
   data programme's video alone (`data_video_<g>`) and with its EFM data
   (`efm_data_<g>`). The projects are written into `<output>/audio/`;
   `audio_efm_cav_inner` and `efm_data_cav_inner` are the committed
   `ntsc_audio_efm_round_trip.yaml` and `ntsc_efm_data_round_trip.yaml`.
   On the carrier diagnostic and the inner CAV disc, the CX programme is
   recorded with A2 off (`cx_off_<g>`) and on (`cx_<g>`, its A/B against
   the former), each with an `audio_compressor` tap of the recorded
   programme.
4. ld-decode decodes each with its baseline's options. The video is
   compared with the truth, and with the video-only disc as an A/B (AV1).
   The analogue audio (`<run>_decoded_audio_0.wav`) goes to
   `audio_compare.py`, as does the reference demodulator's
   (`<run>_reference_audio.wav`); the EFM (`<run>_decoded.efm`) to
   `efm_compare.py`; and both `.efm` through decode-orc (`orc-cli`, a
   two-stage project of CVBS source and EFM decoder sink written beside the
   run), whose PCM or sectors are compared byte for byte.

A CX run's audio truth is its tap, the compressed programme, since
ld-decode does not expand CX. Its CX section reports the truth's programme
status code (CX0) and checks that the decode's level against the
uncompressed WAV is A2's own gain (CX1).

A disc's verdict is confirmed when AU1 and AU2 (analogue), EF2, EF5 and EF3
or EF4 (EFM), CX1 (with A2 on), and its AV1 A/B are.

With `--audio-impairments`, the audio programme with analogue audio and EFM
is recorded on the impaired discs of `IMPAIRMENTS` (surface noise at the
§12.2.2 limit at 55 mm and on CLV, the two time-base errors, 0.8 µm pits
with and without crosstalk, and 0.4 and 0.8 µm phase pits); with
`--audio-tolerance`, at both edges of each key in `TOLERANCES`. Each is an
A/B against the same programme without the change: AU1 and AU2 are judged
by their change, AU3–AU5 reported before and after (AU4 also as the noise
added, and for a noise run against `rf_analysis.predicted_audio_noise_db`),
BLER against the recommended 3 × 10⁻² of Amendment 2 §13.1.6, and EF3 and
EF5 as on the baselines. The video A/B is reported, not judged. Both
comparators also run on their own:

```bash
python3 -E -B scripts/audio_compare.py <truth_audio_0.wav> <decoded_audio_0.wav> \
    [--gain-db G] [--polarity positive|negative] [--frame-offset F] [--json out.json]
python3 -E -B scripts/efm_compare.py <truth.efm> <decoded.efm> [--json out.json]
python3 -E -B scripts/efm_compare.py --bler <file.efm>
```

### Dropouts

The committed pairs `ntsc_round_trip_cav_inner_dropouts.yaml` and
`pal_round_trip_cav_inner_dropouts.yaml` add 10 spots per cm² to the inner
CAV disc. The `sweep_dropouts_*` points vary the spots' depth (0.5 to full,
and modulation loss), their size (up to the §12.2.1 bound, and one
defocused defect beyond it), their density, scratches across and along the
track, and the radius (145 mm and CLV). ld-creator writes the defects' truth
beside the RF (`<rf>.dropouts.meta`), and ld-decode its own list beside the
decode; `dropout_compare.py` matches the two and scores DO1–DO4 of the
metrics documents' Dropouts section. On frames with no defect the run is an
A/B against its baseline, as for the other variants. With
`--audio-dropouts`, the audio programme is recorded with defects at three
densities and on CLV with defocused defects, and the clicks in the decoded
audio (DO5) and the EFM block errors against the bound of the blocks the
defects touch (DO6) are added. The comparator also runs on its own:

```bash
python3 -E -B scripts/dropout_compare.py <truth.dropouts.meta> <decoded.dropouts.meta> \
    --standard ntsc|pal [--frame-offset F] [--tolerance-us T] [--json out.json]
```

### Time-base profiles

The `sweep_time_base_profile_*` points (HLD open-points plan Task 4.5) add
a real player's time-base profile (`TIME_BASE_PROFILES`, fitted in the
metrics' "Player profiles") to a baseline, with the eccentricity at 0:
LD-V4300D unit 1 and the CLD-V2800 at 55 mm, 145 mm and on CLV, the
LD-V4400 and LD-V4300D Banana1 at 55 mm, and on PAL GGV1011's player at
the three. On CLV the speed error at the rotation rate takes its CLV form,
linear in radius through the centre. `_eccentric` adds the fitted disc's
eccentricity (the CLD-V2800's 69.6 µm, beyond §4.19.1 with
`allow_out_of_tolerance`), and `sweep_time_base_profile_dropouts` is
`sweep_dropouts_density_70` with a profile, for the dropout comparator. It
is judged against the same profile without defects, so its A/B and DO4
measure the dropouts and not the time-base error.

```bash
systemd-run --user --scope -p MemoryMax=12G -p MemorySwapMax=0 \
    nix develop "git+file://$PWD" --command python3 -E -B scripts/round_trip.py \
    --output-dir build/round_trip_profiles --baselines cav_inner cav_outer clv \
    --sweep sweep_time_base_profile_v4300d sweep_time_base_profile_v4300d_145mm \
    sweep_time_base_profile_v4300d_clv sweep_time_base_profile_v2800 \
    sweep_time_base_profile_v2800_145mm sweep_time_base_profile_v2800_clv \
    sweep_time_base_profile_v4400 sweep_time_base_profile_banana1 \
    sweep_time_base_profile_v2800_eccentric sweep_time_base_profile_dropouts
```

On PAL, `--standard pal --output-dir build/round_trip_pal_profiles` with
`sweep_time_base_profile_ggv1011`, `…_ggv1011_145mm`, `…_ggv1011_clv`,
`…_ggv1011_eccentric` and `sweep_time_base_profile_dropouts`.

### Playback events

The `--playback` runs (playback-events plan Task 2.2) read a disc as a
player does when it does not play forward: still, step, slow, fast and
reverse play and a picture stop on CAV, unintended jumps of 3 tracks and a
sticking player on CAV and CLV (`clv_…`), a random start, reads from the
lead-in into the programme and from the programme into the lead-out on
both disc types, and the audio programme with jumps (`audio_skips`; on
PAL `analogue_skips` and `efm_audio_skips`, since a PAL disc carries one
or the other). Each mode is written as `playback_mechanics.playback` on
a baseline, decoded by ld-decode, and scored by `playback_compare.py`
against the run's `.playback.json` and the decode of its forward read
(J1–J6, metrics document, "Playback events"). The comparator first checks
itself on a decode built from the truth, with fields removed, doubled and
swapped.

```bash
systemd-run --user --scope -p MemoryMax=12G -p MemorySwapMax=0 \
    nix develop "git+file://$PWD" --command python3 -E -B scripts/round_trip.py \
    --baselines cav_inner clv --output-dir build/round_trip_playback --playback
```

`--standard pal --output-dir build/round_trip_playback_pal` runs PAL's.
`--reuse` scores the existing decodes again in a few minutes. One decode
can be scored on its own:

```bash
nix develop "git+file://$PWD" --command python3 -E -B scripts/playback_compare.py \
    <truth.cvbs> <name.playback.json> <decoded.cvbs> <reference.cvbs> [--json out.json]
```

### Signal loss and artefacts

The `--signal-loss` runs (signal-loss plan Phase 3; metrics document,
"Signal loss and artefacts") are of three kinds:

- **Loss of tracking.** One-track crossings within the field blanking
  (`crossing_still`), two jumps of 10 tracks that cross into the next field
  (`crossing_scan`), the tracking loop open for 45 ms on CAV and CLV
  (`open_loop`, `clv_open_loop`), and a player's start into the lead-in
  (`start_up`). They run on a disc with pit geometry and recorded
  neighbours, against forward reads of the same disc
  (`tracking_forward`, `tracking_clv_forward`, `tracking_lead_forward`).
  `playback_compare.py` scores them, and `ld-find-start` runs on the
  start-up's RF.
- **Laser rot.** The calibrated rot at 55 and 145 mm, patchy at coverage
  0.5, and with the dropout sweep's spots (`rot_…`). Each is an A/B against
  the disc without rot, with R1 from `dropout_compare.py`.
- **Spurs.** LD-V4300D's and CLD-V2600's measured lines with the capture's
  10 MHz line (`spurs_…`), and ld-decode's `--V4300D_coherent_subtract` and
  `--rf_echo_cancel` on the disc with and without the artefact.

```bash
systemd-run --user --scope -p MemoryMax=12G -p MemorySwapMax=0 \
    nix develop "git+file://$PWD" --command python3 -E -B scripts/round_trip.py \
    --baselines cav_inner cav_outer --signal-loss --output-dir build/round_trip_signal_loss
```

`--standard pal --output-dir build/round_trip_signal_loss_pal` runs PAL's.
Name runs after `--signal-loss` to run only those, with what they need.

## End to end

```bash
nix develop "git+file://$PWD" --command python3 -E -B scripts/end_to_end.py
```

Where `round_trip.py` measures, this script is for looking at the result.
Its programme and discs are NTSC; the PAL round trip's decodes in
`build/round_trip_pal/` open in decode-orc the same way.
videosynth makes `projects/end_to_end/ntsc_programme_videosynth.yaml`: a
30-frame lead-in, 44 frames of stills (SMPTE bars, two photographs,
tartan, green-magenta edges, multiburst, the two zone plates and a grey
step) and 40 of moving clips (scrolling 75 % bars, and a film counter with
2:3 pulldown), each programme frame with its picture number. ld-creator
turns it into one RF per disc project in `projects/end_to_end/`, and
ld-decode decodes each with its defaults:

| Project | Disc |
|---------|------|
| `ideal_cav.yaml` | Ideal disc, CAV, from 55 mm |
| `ideal_clv.yaml` | Ideal disc, CLV, 10.1 m/s from 55 mm |
| `outer_cav.yaml` | Ideal disc, CAV, ending at 145 mm |
| `domestic_player.yaml` | Gaussian-spot exposure, 0.6 µm pits with 45° walls (read as phase pits), surface noise 60 dB, crosstalk, `bbc_vlp830`, detector noise 75 dB |
| `worst_case.yaml` | As `domestic_player`, with eccentricity, focus error and tilt at their IEC limits, a 0.1 µm tracking offset, and surface noise just inside the §12.2.2 limit |

Everything goes to `build/end_to_end/`: the original `programme.cvbs`, each
disc's `<disc>.ddd.flac` and `<disc>_decoded.cvbs` (all with their `.meta`), and
`results.md` with the comparator's measurements of each decode, from the
same VITS as the round trip. The script ends by printing the decode-orc
command for each CVBS file (`orc-gui build/end_to_end/programme.cvbs`).

Options: `--discs <name>…` runs only the named discs; `--reuse` keeps the RF
and decodes already there and only rescores them; `--build-dir`,
`--output-dir` and `--threads` as for `round_trip.py`.

## Real captures

A real capture has no truth, so it is measured against the test signals'
nominal values. `vits_measure.py` finds the NTC-7 composite, the NTC-7
combination and VIRS by their content, because discs carry them on
different lines.

Cut an excerpt from a DomesdayDuplicator capture with ld-cut, which writes
raw 16-bit RF at 40 MSPS (the format ld-creator writes), into the build
directory:

```bash
nix develop "git+file://$PWD" --command ld-cut -n -s <file frame> -l <frames> \
    <capture.ldf> build/<dir>/<excerpt>.s16
```

Then decode it with ld-decode as the round trip does, and measure the decode,
or the RF itself:

```bash
python3 -E -B scripts/vits_measure.py cvbs <decoded.cvbs> [--frames N]
python3 -E -B scripts/vits_measure.py rf <rf.ddd.flac> [--frames N] \
    [--playback-equaliser] [--sidebands] [--rf-band LOW HIGH]
```

The RF mode demodulates as the reference demodulator does (IEC 60857 carrier
frequencies, de-emphasis, optionally the §9.1.7 playback equaliser), but
with no readout or capture compensation, and resamples each line to 4fsc
from its own sync. Its default RF band starts at 4 MHz, above the analogue
audio carriers a real disc carries. On ld-creator's carrier diagnostic it
reproduces the truth within 0.4 % in chroma and 0.03 dB in the multiburst.
`--sidebands` fits the burst's and each multiburst packet's first and second
FM sidebands relative to the carrier.

Running the same measurements on ld-creator RF at an excerpt's radius
shows where ld-creator's RF and the real disc differ, independently of
ld-decode. The recorded comparison is in
`docs-tech/user/ld-decode-findings.md` ("The real capture").

The analogue subcarrier and EFM levels of a capture are measured the same
way on ld-creator's RF at the excerpt's radius, which is the prediction:

```bash
python3 -E -B scripts/audio_efm_levels.py "<label>=<rf.ddd.flac>" ... [--standard pal] [--json out.json]
```

The recorded comparison is in `docs-tech/user/ntsc-round-trip-metrics.md`
("Audio and EFM levels on real captures"). With one `--json` per excerpt
(GGV1069 named `phase3__ggv1069_<player>_p<picture>.json`, the model
`levels_radius_model__ggv_p<picture>.json`), the radius and player
decomposition is

```bash
python3 -E -B scripts/level_decomposition.py <json dir> [--fit 300,6000,12000,18000,24700]
```

("Levels, BLER and products on real discs (outliers plan Phase 3)").

To compare several captures at once:

```bash
nix develop "git+file://$PWD" --command python3 -E -B scripts/capture_survey.py \
    --output-dir build/captures --start 1000 --frames 40 \
    "<label>=<capture.ldf or .raw.oga or .s16>" ...
```

It cuts each capture (an `.s16` is used as it is), decodes it with
`ld-decode --NTSC` (`--PAL` and `ld-cut -p` with `--standard pal`) and
with `--no_auto_chroma`, measures both decodes and
the RF, reads ld-decode's calibration and lock from its log, and writes one
column per source to `<output-dir>/survey.md`. Steps whose output exists
are skipped. The recorded survey is in the findings document ("Other
discs").

The burst bisection:

```bash
python3 -E -B scripts/standard_burst.py build/round_trip/round_trip.cvbs \
    build/<dir>/round_trip.cvbs
```

writes a copy of the truth whose bursts start at 5.3 µs and last 9 cycles at
their 50 % points (for a PAL truth, at 5.6 µs and 10 cycles, BT.1700), with the original amplitude and phase and 300 ns edges.
Running ld-creator's round-trip projects with `--output-root build/<dir>`
then uses it.

### Catalogue, excerpts, line lock and readout against radius

The real-disc validation plan's tools (its Phase 1; outliers plan Phase 4).
The captures' paths live only in the untracked `build/captures/manifest.yaml`,
one line per capture, `<catalogue label>: "<path>"`; everything committed
names a capture by its label.

```bash
# Task 1.1: the catalogue (resumes; --only <text> limits it to some labels)
python3 -E -B scripts/capture_catalogue.py [--rf "<label>=<ld-creator.ddd.flac>"]
# Task 1.2: an excerpt by label, with its hash and radius
python3 -E -B scripts/capture_survey.py excerpt --label "<label>" \
    (--picture N | --capture-frame N) [--frames 40] \
    [--model-table build/captures/excerpts/model_envelope_cav.json]
python3 -E -B scripts/capture_survey.py excerpt --label x --picture 1 \
    --model-table T.json --write-model-table <radius mm>=<model.ddd.flac> ...
# Task 1.3: line timing and line-locked RF
python3 -E -B scripts/line_lock.py <rf.ddd.flac> --timing <t.csv> [--locked <l.f32>] \
    [--check-taps <D4> <D5> <D7>]
# Outliers plan Task 4.1: the readout against radius
python3 -E -B scripts/vits_measure.py rf <rf.ddd.flac> --frames 20 --playback-equaliser \
    --sidebands > build/readout_radius/<player>_p<picture>.md   # and model_p<picture>.md
python3 -E -B scripts/readout_radius.py build/readout_radius
python3 -E -B scripts/readout_radius.py --pairs build/readout_radius/testdiscs/pairs.json \
    --apply 0.430,1.25
# Outliers plan Tasks 4.2–4.4: replica, crosstalk and noise, time base
python3 -E -B scripts/baseband_replica.py --help
python3 -E -B scripts/crosstalk_noise.py {noise,clv,stills,scan} <line-locked.f32> [--frames N] [--rotation-hz F] [--radius-mm R]
python3 -E -B scripts/timebase_spectrum.py --help
# PAL plan Phase 9: the same tools on PAL (capture_catalogue.py finds the standard
# from each capture; readout_radius.py takes --pal)
python3 -E -B scripts/capture_catalogue.py --only GGV1011 --output-dir build/captures/catalogue_pal
python3 -E -B scripts/capture_survey.py excerpt --label "<label>" --picture N --frames 15 \
    --standard pal --output-dir build/captures/excerpts_pal
python3 -E -B scripts/vits_measure.py rf <rf.ddd.flac> --standard pal --frames 10 --playback-equaliser
python3 -E -B scripts/readout_radius.py --pal build/readout_radius_pal/spec.json \
    --fit 55.5,65,75,85,94.17 --apply 0.445,1.52 0.430,1.25 0.437,0.59
```

Run long measurements under a memory cap, with concurrency set from one
job's measured peak, not the core count (a 100-frame excerpt is 135 M
samples): `systemd-run --user --scope -p MemoryMax=6G -p MemorySwapMax=0 …`.

The catalogue tells EFM from its absence by the mean density in
0.3–1.5 MHz over that in 1.9–2.15 MHz (EFM discs read 20–28 dB, discs
without it and ld-creator's RF −6 to +11 dB; the threshold is 14 dB), and an audio carrier by its line
over the local floor. A picture seek (`ld-cut -S`) close to the start of a
capture can fail; `--capture-frame` then cuts from a capture frame.

`line_lock.py`'s acceptance runs are ld-creator projects at 55 mm, one with
40 µm of eccentricity and 0.3 µs p-p of time-base error at 210 Hz and one
ideal, each tapping `recording_limiter`, `disc_cutter` and
`playback_mechanics` over frames 1–10. The D7 edges are matched to their
recording time by arc length (D5), because D7 is selected by playback time
and starts at other edges than D4.

### Dropout survey

The HLD open-points plan's Task 1.1. `dropout_survey.py` reads the manifest
and the catalogue's `catalogue.json` (NTSC and PAL), cuts 30 frames at each
of the catalogue's start, middle and end, and writes `survey.json`, the
events of each excerpt (`events/*.npz`) and `survey.md` under
`build/captures/dropouts/`. It resumes; `--report-only` rewrites the tables.

```bash
systemd-run --user --scope -p MemoryMax=12G -p MemorySwapMax=0 \
    nix develop "git+file://$PWD" --command python3 -E -B scripts/dropout_survey.py --jobs 4
```

Each capture takes about 40 s and 1.5 GB. An event is a dip of the
carrier envelope below 0.2 of its 256 µs median (−14 dB), with at least
half its core below 0.5, and r above 0.6 for 2 µs either side. The chroma
ripple of saturated colour (the player's response unbalances the FM
sidebands) dips as short and nearly as deep, but in trains, so it fails
the fill or the guards. Densities are taken over the quiet part of the
track only. The envelope's response to a loss of length L and depth δ is
calibrated on a synthetic carrier at the blanking frequency, averaged over
four carrier phases. Its inversion gives L to about ±20 % and δ to ±0.1
below 0.5 µs, and within a few per cent above 2 µs. A full loss shorter
than 0.14 µs (NTSC) or 0.10 µs (PAL) does not reach the depth threshold.
The split k is the baseband's loss area over the carrier's, in carrier
amplitudes, for events up to 2 µs on discs without EFM. The S11 model
predicts −3.7 for a reflectivity loss and +3.7 for a modulation loss, but
the player's RF polarity and low-frequency gain are unknown, so k is
reported as measured.


On CAV, events at the same angle on consecutive revolutions (within half
their lengths plus 0.5 µs) are one defect. A defect whose edges take over
1 µs is *defocused*: its edge is the beam's footprint at its distance z
from the information layer, 1.37·z·tan(asin(0.40/1.525)) from 10 % to
90 % with the §11 optics, so the edge gives z. Dirt on the surface
(z = 1.225 mm) would give edges of 0.46 mm. A sharp defect on three or
more revolutions whose crossing moves along the track by over half its
length per revolution, or which spans five times more across the track
than along it, is a scratch; the rest are spots. CLV excerpts are not
linked.

### Capture artefacts survey

The signal-loss plan's Task 2.1. `artefact_survey.py` reads the manifest
and the catalogue, one mode at a time, and writes `<mode>.json` and
`<mode>.md` under `build/captures/artefacts/`:

```bash
systemd-run --user --scope -p MemoryMax=12G -p MemorySwapMax=0 \
    nix develop "git+file://$PWD" --command python3 -E -B scripts/artefact_survey.py start
```

- `start`: the first seconds of each capture (`--seconds`, default 15):
  per 20 ms block the RF power and the disc's speed, the silent lead, the
  onset, the run-up's marks and overshoot; the lines of the silent lead
  and their level in play.
- `jumps`: dips of the envelope that cross tracks in the first seconds,
  with their duration, the tracks crossed and the crossing rate over each
  third.
- `products`, `echo`: on the catalogue's excerpts (and ld-creator RF given
  as `--rf LABEL=FILE.s16`), the subcarriers' products, coherent with the subcarriers'
  measured phases, and the beat after each leading sync edge that an echo
  would make.
- `rot`: the carrier, the background between the audio subcarriers, the
  envelope's low share and fluctuation along the disc.

Its spectral steps hold full-rate double-precision copies of the signal,
about 150–250 bytes per input sample, so `products` and `echo` read at
most 2²³ samples (210 ms) of any recording, and `start` and `jumps` read
captures through memory maps a block at a time. Each mode peaks at
1–4 GB on the catalogue; keep the cap. The results are in the
[findings](../docs-tech/user/ld-decode-findings.md#capture-artefacts).
