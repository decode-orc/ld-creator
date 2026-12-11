# Disc model — stage notes

Developer notes for the physical disc model that ld-creator implements. The
work is planned in
[../ntsc-video-modulation-plan.md](../ntsc-video-modulation-plan.md), and the
architecture is in
[../../design/high-level-design.md](../../design/high-level-design.md) §3.

PAL (IEC 60856) is implemented for every stage
([PAL plan](../pal-parity-plan.md)): each note ends with a "PAL (IEC 60856)"
section, and the constants both standards use are under
[Standards](#standards). PAL video (S1–S5, S7–S14), PAL analogue audio
(A1–A4, and S6 with the subcarriers) and PAL EFM (E1, E2, and S6's EFM level
and its PAL exclusivity rule) are implemented, as the HLD's stage table
shows.

Each pipeline stage has one note. A note states what the stage models, where
each equation and value comes from, and what the stage's implementation must
satisfy. Nothing in a note is *implemented* until the HLD marks that stage
implemented.

| Document | Contents |
|----------|----------|
| [s01-cvbs-input.md](s01-cvbs-input.md) … [s14-rf-sample-writer.md](s14-rf-sample-writer.md) | One note per stage |
| [a01-audio-input.md](a01-audio-input.md) … [a04-audio-subcarrier-modulator.md](a04-audio-subcarrier-modulator.md), [e01-efm-input.md](e01-efm-input.md), [e02-efm-signal-shaper.md](e02-efm-signal-shaper.md) | The audio (A) and EFM (E) source branches that feed S6 ([plan](../ntsc-audio-and-efm-plan.md)); implemented, A2 (CX) included |
| [parameter-register.md](parameter-register.md) | Every parameter, its value, tolerance, source, status and project key |
| [project-file-schema.md](project-file-schema.md) | How the project YAML relates to the model; keys reserved for later phases. The key-by-key reference is [docs/reference/project-file.md](../../../docs/reference/project-file.md) |
| [examples/](examples/) | Example projects: the ideal CAV disc on each standard, and a project with every key set |
| [rf-occupancy.md](rf-occupancy.md) | Instantaneous-frequency range, occupied bandwidth and residual above the capture Nyquist frequency for each test pattern (plan Task 6.3) |
| [secondary-sources.md](secondary-sources.md) | Sources beyond the IEC standard, what each establishes, and what is still unsourced |
| [source-acquisition.md](source-acquisition.md) | Sources still to acquire, in order of importance, with links |
| [../ntsc-round-trip-metrics.md](../ntsc-round-trip-metrics.md) | How an NTSC round trip is aligned, measured and judged, and its results |
| [../pal-round-trip-metrics.md](../pal-round-trip-metrics.md) | How a PAL round trip is aligned, measured and judged, and its results |

## Stages

| # | Note | Module | Input → output |
|---|------|--------|----------------|
| S1 | [s01-cvbs-input.md](s01-cvbs-input.md) | `cvbs_input` | `.cvbs` + `.meta` → D1 |
| S2 | [s02-video-rate-converter.md](s02-video-rate-converter.md) | `video_rate_converter` | D1 → D2 |
| S3 | [s03-group-delay-predistorter.md](s03-group-delay-predistorter.md) | `group_delay_predistorter` | D2 → D2 |
| S4 | [s04-video-pre-emphasis.md](s04-video-pre-emphasis.md) | `video_pre_emphasis` | D2 → D2 |
| S5 | [s05-fm-phase-modulator.md](s05-fm-phase-modulator.md) | `fm_phase_modulator` | D2 → D3 |
| A1 | [a01-audio-input.md](a01-audio-input.md) | `audio_input` | `_audio_<pair>.wav` → DA1 |
| A2 | [a02-audio-compressor.md](a02-audio-compressor.md) | `audio_compressor` | DA1 → DA1 (CX; off by default) |
| A3 | [a03-audio-pre-emphasis.md](a03-audio-pre-emphasis.md) | `audio_pre_emphasis` | DA1 → DA1′ |
| A4 | [a04-audio-subcarrier-modulator.md](a04-audio-subcarrier-modulator.md) | `audio_subcarrier_modulator` | DA1′ → DA2 |
| E1 | [e01-efm-input.md](e01-efm-input.md) | `efm_input` | `.efm` + `.efm.meta` → DE1 |
| E2 | [e02-efm-signal-shaper.md](e02-efm-signal-shaper.md) | `efm_signal_shaper` | DE1 → DE2 |
| S6 | [s06-recording-signal-combiner.md](s06-recording-signal-combiner.md) | `recording_signal_combiner` | D3 (+ DA2, DE2) → D3 |
| S7 | [s07-recording-limiter.md](s07-recording-limiter.md) | `recording_limiter` | D3 → D4 |
| S8 | [s08-disc-cutter.md](s08-disc-cutter.md) | `disc_cutter` | D4 → D5 |
| S9 | [s09-disc-replicator.md](s09-disc-replicator.md) | `disc_replicator` | D5 → D6 |
| S10 | [s10-playback-mechanics.md](s10-playback-mechanics.md) | `playback_mechanics` | D6 → D7 |
| S11 | [s11-optical-readout.md](s11-optical-readout.md) | `optical_readout` | D7 → D8 |
| S12 | [s12-player-front-end.md](s12-player-front-end.md) | `player_front_end` | D8 → D9 |
| S13 | [s13-rf-capture.md](s13-rf-capture.md) | `rf_capture` | D9 → D10 |
| S14 | [s14-rf-sample-writer.md](s14-rf-sample-writer.md) | `rf_sample_writer` | D10 → `.ddd.flac` or `.s16` + resolved project |

## Data representations

Two time axes run through the model:

- **Recording time `t`** (S1–S8): the time at which the mastering chain
  processes the signal. `t = 0` is 0H of frame line 1 of the first input
  frame, on both standards.
- **Playback time `τ`** (S10–S14): the time at which the player reads the
  disc. On the ideal disc the player is locked to the recorded syncs, so
  `τ = t` (S10). With eccentricity or a time-base error, `τ` differs from
  `t` by the disc's time-base error. With playback events, each segment
  of the playback adds its own recording-time offset, which changes at
  each track jump (S10, "Playback events").

| D | Produced by | Contents | Units | Representation |
|---|-------------|----------|-------|----------------|
| D1 | S1 | Composite video | IRE (NTSC); mV (PAL) | `double` samples at 4fsc. Sample *n* is at `t = (n + 57/90) / 4fsc` on NTSC and `t = (n + ½) / 4fsc` on PAL (S1) |
| D2 | S2–S4 | Composite video | IRE (NTSC); mV (PAL) | `double` samples at the modelling rate `Fm`, same time origin |
| D3 | S5–S6 | Carrier phase φ, its frequency f = φ′/2π, slice level *s* and its slope s′ | rad; Hz; dimensionless; s⁻¹ | Four `double` sequences at `Fm`, one sample more than D2 (the end of the run). *s* ≡ s′ ≡ 0 for video only (S6). With EFM, s′ is the right-hand slope, and each EFM transition is a slice break: its interval and fraction, *s*, and the one-sided slopes |
| DA1 | A1–A3 | Audio channels I and II | full scale = ±1 | `double` sample pairs at 48 kHz, indexed by WAV sample, at the times t_m (A1); A3's DA1′ is the pre-emphasised pair (X + t₁x, y) at any t |
| DA2 | A4 | Subcarrier phases θ_I, θ_II and their slopes | turns in [0, 1); Hz (θ′/2π) | `double` at `Fm`, on the D3 grid, pulled by S6 for each D3 block |
| DE1 | E1 | EFM runs | bits; ±1 | Ordered runs: exact start (integer bit index on the f_bit grid), length, NRZ level ±1; a gap between stretches is a level-0 run |
| DE2 | E2 | Filtered EFM e and e′, and each transition with its value and one-sided slopes | dimensionless; s⁻¹ | `double` at `Fm` on the D3 grid, pulled by S6 for each D3 block, plus the transitions in its intervals |
| D4 | S7 | Recorded transitions | s | Ordered list of (`t_k`, polarity), `double`. Polarity alternates pit-start/pit-end |
| D5 | S8 | Cut pit map | m | Ordered list of pit edges as (arc length `x_k` along the spiral, radius `r_k`, polarity), plus the cutting trajectory `x(t)`, `r(t)` |
| D6 | S9 | Pressed pit map | m | D5 after replication (equal to D5), plus the disc-wide pit cross-section (width, depth, wall slope) when S9 sets one |
| D7 | S10 | Scan trajectory and pits | m, s | D6 plus the readout spot's track position `x_s(τ)` and radial offset `ρ(τ)`, and the static focus error and tilt. The tap writes each edge with its playback time |
| D8 | S11 | Detector photocurrent | normalised: unpitted land = 1 | `double` samples at the readout rate `Fr` = 80 MHz (S11) |
| D9 | S12 | Player RF output (test point, unequalised by default) | normalised, as D8 (land = 1) | `double` samples at `Fr` |
| D10 | S13 | Captured RF | ADC codes | Integer codes at 40 MHz (10-bit for the DomesdayDuplicator profile) |

Precision of the edge lists: a `double` resolves 4.5 × 10⁻¹³ s at
`t` = 3600 s (a full CLV side), which is well inside the 4 ps edge-time
budget of S7. Arc length on a full CLV side (≈ 41 km) is resolved to about
10⁻¹¹ m.

## Standards

Every frequency and clock below is an exact rational multiple of the line
frequency fH; none is a rounded constant. The PAL column
([PAL plan](../pal-parity-plan.md) Task 1.2) was checked with exact
rational arithmetic; the stages use it on PAL runs.

| Quantity | NTSC (IEC 60857) | PAL (IEC 60856) |
|----------|------------------|-----------------|
| fH | 4.5 MHz/286 = 15 734.27 Hz | 15 625 Hz |
| Frame rate | fH/525 = 30000/1001 Hz | fH/625 = 25 Hz |
| fsc | 455/2 fH = 315/88 MHz | (1135/4 + 1/625) fH = 4 433 618.75 Hz |
| 4fsc | 910 fH = 14 318 181.8 Hz | 709 379/625 fH = 17 734 475 Hz |
| 4fsc samples per line | 910, line-locked | 1135.0064 on average; not line-locked |
| 4fsc samples per frame | 477 750 | 709 379 |
| D1 sample origin | `t = (n + 57/90)/4fsc` | `t = (n + ½)/4fsc` |
| Video level unit | IRE: blanking 0, white 100, sync −40 | mV: blanking 0, white 700, sync −300 |
| CVBS codes, blanking and white | 240, 800 (the CVBS spec's NTSC preset; see S1) | 256, 844; 25/21 mV per code |
| Fm = 6 × 4fsc | 945/11 MHz = 85 909 090.9 Hz | 106 406 850 Hz |
| Fm samples per frame | 2 866 500 | 4 256 274 |
| S2 phases, u_m in input samples | (15m − 57)/90 | (m − 3)/6 |
| Fr/Fm (Fr = 80 MHz) | 176/189 | 1 600 000/2 128 137 |
| 40 MHz/Fm | 88/189 | 800 000/2 128 137 |
| Blanking carrier | 8.1 MHz (§9.2.2) | 7.1 MHz (§9.2.2) |
| Deviation | 1.7 MHz from sync tip to white, 1.7/140 MHz = 12.14 kHz per IRE (§9.2.3) | 800 kHz from blanking to white, 8/7 kHz per mV (§9.2.3) |
| Video pre-emphasis | Figure 9 | Figure 12: t₁ = 400 ns, t₂ = 100 ns |
| Pilot burst | none | 240 fH = 3.75 MHz on sync, 600 mV p-p (§9.1.2) |
| Video band (S2 passband, S9/S11 SNR) | 4.2 MHz (SMPTE 170M) | 5.5 MHz (System I) |
| Audio channel I | 146.25 fH = 2.301 MHz | 43.75 fH = 683 593.75 Hz |
| Audio channel II | 178.75 fH = 2.812 MHz | 68.25 fH = 1 066 406.25 Hz |
| f_I/Fm, f_II/Fm | 3/112, 11/336 | 109 375/17 025 096, 56 875/5 675 032 |
| WAV samples per frame (48 kHz) | 8008/5 = 1601.6 | 1920 |
| EFM frames per frame (7350 Hz) | 245.245 | 294 |
| Channel bits per frame (f_bit = 4.3218 MHz) | 144 204.06 | 172 872 |
| Fm/f_bit | 75 000/3773 | 709 379/28 812 |
| Analogue audio with EFM | both, analogue at −30 dB (§13.4) | never: analogue subcarriers not recorded (Amendment 2 §13.4) |
| CAV rotation | 30000/1001 rev/s | 25 rev/s (§4.7) |

Every int64 product the ratios need stays below 10¹⁸ over a 3600 s side;
each stage note gives its own check.

## Stage-note template

Every note uses these headings, in this order. A heading with nothing to say
says so; unknowns are listed under **Open items**, never left blank.

1. **Physical process** — what happens on the real disc, in plain words.
2. **Sources** — the documents, sections and figures the note relies on.
3. **Model and equations** — every equation cited or derived.
4. **Parameters** — a table that points to the
   [parameter register](parameter-register.md) rows.
5. **Assumptions and approximations** — each with the reason and an error
   bound.
6. **Input/output contract** — the D-representation in and out, units and
   time origin.
7. **Project YAML block** — keys, types, ranges and defaults. The
   authoritative definition is [docs/reference/project-file.md](../../../docs/reference/project-file.md).
8. **Ideal setting** — what the stage does when its block is omitted.
9. **Verification** — how the implementation is checked against this note.
10. **Diagnostic tap** — what the tap writes.
11. **Open items** — anything unsourced or undecided.

## Decisions

Decisions taken in Phase 1 (plan Task 1.6). Each is recorded in full in the
note named.

| Question | Decision | Recorded in |
|----------|----------|-------------|
| Is the §9.2.3 deviation measured before or after pre-emphasis? | The question does not arise: the §9.2.4 pre-emphasis has unity DC gain, so the static levels that define the deviation are the same before and after it | [S4](s04-video-pre-emphasis.md), [S5](s05-fm-phase-modulator.md) |
| Is pre-emphasis overshoot clipped before the limiter? | No. §9.2.4 is a linear transfer function and no source documents a clipper. A clipper is added only if a source documents one | [S4](s04-video-pre-emphasis.md) |
| Is group-delay pre-distortion on by default? | Yes. §9.1.7 says it "shall" be applied. Disabling it is an out-of-tolerance setting | [S3](s03-group-delay-predistorter.md) |
| What is the reference capture front end? | The DomesdayDuplicator, modelled from its schematics and test data. An `ideal` profile stays available for bisecting faults | [S13](s13-rf-capture.md) |
| How does a sweep go outside an IEC tolerance? | A top-level `allow_out_of_tolerance` list of key paths | [project-file-schema.md](project-file-schema.md) |
| Where do physical dropouts belong? | In ld-creator, as an RF-domain disc defect ([HLD open-points plan](../hld-open-points-plan.md), Phases 1–3), so that ld-decode's RF dropout detection can be measured. videosynth's CVBS dropouts are not used in round-trip inputs | HLD §1.1, [S9](s09-disc-replicator.md) |
| Does the disc have a default format, radius and track pitch? | No. IEC 60857 gives ranges, not nominal values, so `disc_cutter` is a required block. The example projects document their choices | [S8](s08-disc-cutter.md) |

Decisions taken in Phase 8, with the user:

| Question | Decision | Recorded in |
|----------|----------|-------------|
| Does the modelled player correct the once-per-revolution time-base error? | No. The spindle turns at the nominal speed with no tangential correction, as when §4.18 and §4.19 are measured. The RF carries the disc's whole time-base error | [S10](s10-playback-mechanics.md) |
| What is the cutting spot when the exposure model is on? | BBC RD 1986/01 §3.6's 0.6 µm, read as the Gaussian FWHM, with US 4,456,914's half-peak threshold. Swept 0.3–0.8 µm | [S8](s08-disc-cutter.md) |
| Does the pit geometry have a default width? | No. The sources give 0.4, 0.6 and 0.8 µm, so `pit_width_um` is required to set any geometry; the sweep covers the range | [S9](s09-disc-replicator.md) |

Decisions taken in Phase 9, with the user:

| Question | Decision | Recorded in |
|----------|----------|-------------|
| How is crosstalk switched on? | With `optical_readout.adjacent_tracks: recorded`, which needs the S9 pit width (stripes span every track). A static `playback_mechanics.tracking_offset_um` is added, since crosstalk depends on it | [S11](s11-optical-readout.md), [S10](s10-playback-mechanics.md) |
| How is the noise level given? | As the carrier-to-noise ratio in 30 kHz of the ideal disc's carrier at a fixed reference (802 pits/mm, 10.1 m/s), so one key means one disc at any radius; the 1/speed trend follows from the model | [S9](s09-disc-replicator.md) |
| Can noise be combined with the diagnostic inverse equaliser? | No: a validation error. The equaliser stays a noiseless diagnostic, with no gain limit to choose | [S12](s12-player-front-end.md) |
| How does BBC Fig. 8 become a player profile? | Digitised with a stated reading error, fitted by a low-order response taken as minimum phase: `bbc_vlp830`, off by default | [S12](s12-player-front-end.md) |

Decisions taken with the user before the audio and EFM work
([plan](../ntsc-audio-and-efm-plan.md), Task 1.5):

| Question | Decision | Recorded in |
|----------|----------|-------------|
| What WAV level is 100 % modulation? | A low-frequency full-scale signal (±1.0, where the Figure 5 pre-emphasis has unity gain) is ±100 kHz. Key `audio_subcarrier_modulator.deviation_khz_at_full_scale`, default 100. A full-scale 1 kHz sine then gives ±110.5 kHz, and full scale reaches ±150 kHz at 2.37 kHz | [A4](a04-audio-subcarrier-modulator.md), [A1](a01-audio-input.md) |
| What happens to over-deviation? | A pre-emphasised peak beyond ±150 kHz (§8.1) is a validation error naming the first frame, unless the key is in `allow_out_of_tolerance`; then the audio is recorded unclipped. Nothing is ever clipped | [A4](a04-audio-subcarrier-modulator.md) |
| Which subcarrier polarity? | Key `audio_subcarrier_modulator.polarity`, `positive` (default) or `negative` (§8.2). `negative` with EFM is outside Amendment 2 §13.5, so out of tolerance | [A4](a04-audio-subcarrier-modulator.md) |
| When does the −30 dB analogue level apply? | When the run has any EFM input, audio or data, for the whole run, gaps included (§13.4); −26 dB otherwise (§7.2.2). Key `recording_signal_combiner.analogue_level_db`, ±1 dB about whichever default applies | [S6](s06-recording-signal-combiner.md) |
| Where are the IEC levels measured? | On the cut pit pattern (D4), as line ratios in the spectrum of the pit waveform, independent of radius and readout. Readout-side levels are a prediction for Task 8.3 | [S6](s06-recording-signal-combiner.md) |
| How is EFM checked in the round trip? | Three instruments: `scripts/efm_compare.py` for the t-value error rate, an independent C1 check from IEC 60908 for BLER (§13.1.6), and decode-orc, pinned in `flake.lock`, for byte-level PCM and sector comparison (its tests skip when it is absent). decode-orc failures are triaged separately from ld-decode's | [metrics](../ntsc-round-trip-metrics.md#audio-and-efm) |
| Is CX compression modelled? | Deferred, with the slot kept, until plan Phase 7, after the Phase 6 baselines. Phase 7 models it: `audio_compressor.enabled` (default off) and `mode` | [A2](a02-audio-compressor.md) |

Decisions taken with the user while implementing the audio and EFM stages
(plan Phases 3 and 4):

| Question | Decision | Recorded in |
|----------|----------|-------------|
| What does A3 use for WAV samples outside the run? | The file's own samples, 21 on each side of the run; only samples beyond the file are 0, so a run that starts mid-programme has no click | [A1](a01-audio-input.md), [A3](a03-audio-pre-emphasis.md) |
| The Figure 23 network misses §13.1.2 at two points (+0.509 dB passband, −49.6 dB stop band). Use it? | Yes, as drawn; the two points are recorded departures, not corrected | [E2](e02-efm-signal-shaper.md) |
| How are a_E, and a_A with EFM, calibrated? | On committed statistics of a reference digital-silence stream (P_RBW and 64 bins of \|e\|), from which run setup solves both levels for any key | [S6](s06-recording-signal-combiner.md#levels-with-efm) |
| Where do E2's filters start? | At rest 40 slowest time constants before t = 0 (3 ms), from the EFM before the run's first frame, as A1 reads the WAV around the run | [E2](e02-efm-signal-shaper.md), [E1](e01-efm-input.md) |

Modelling choices made in plan Phase 7 (A2, CX) where IEC 60857 Appendix B
is silent. US 4 376 916, the CX patent, settles each; they are declared in
the A2 note for review:

| Question | Choice | Recorded in |
|----------|--------|-------------|
| How do the stereo channels feed the one control path? | The larger rectified signal (the patent's shared diode line) | [A2](a02-audio-compressor.md#the-control-path-figure-b2-detail-control-path) |
| Do the slow blocks pass the whole difference beyond θ_s, or the excess? | The excess (a diode's forward drop) | [A2](a02-audio-compressor.md#the-control-path-figure-b2-detail-control-path) |
| Is the attack compensator's 0.52 V_CR on its input or after its 30 ms high-pass? | After the high-pass (the patent's diode follows its RC) | [A2](a02-audio-compressor.md#open-items) |
| Where does the compressor start? | At rest at WAV sample 0, so a run's recorded programme does not depend on its first frame | [A2](a02-audio-compressor.md#start) |
| How is the round trip judged with CX? | Against A2's output (its `audio_compressor` tap), since ld-decode does not expand CX | [metrics](../ntsc-round-trip-metrics.md) |

Decisions taken with the user in plan Phase 8 (audio and EFM):

| Question | Decision | Recorded in |
|----------|----------|-------------|
| How is the §13.1.2 low-pass swept, when Figure 23 gives no component tolerances? | A key `efm_signal_shaper.low_pass_cutoff_mhz` (default 1.75) scales the whole network in frequency; its tolerance, 1.7497–1.7578 MHz, is the range that keeps every §13.1.2 point the nominal network meets inside its limit | [E2](e02-efm-signal-shaper.md) |

Decisions taken with the user before the PAL work
([PAL plan](../pal-parity-plan.md), Task 1.5):

| Question | Decision | Recorded in |
|----------|----------|-------------|
| What is the PAL video level unit? | mV: blanking 0, white 700, sync −300, at 25/21 mV per CVBS code. NTSC keeps IRE. Each stage takes its unit and its deviation per unit as standard data | [S1](s01-cvbs-input.md#pal-iec-60856), [S5](s05-fm-phase-modulator.md#pal-iec-60856) |
| What is the PAL modelling rate? | Fm = 6 × 4fsc = 106 406 850 Hz; edge-time bound 1.49 ps | [S2](s02-video-rate-converter.md#pal-iec-60856) |
| What is the PAL video band? | 5.5 MHz (System I), for S2's passband and the S9/S11 SNR band | [S2](s02-video-rate-converter.md#pal-iec-60856), [S9](s09-disc-replicator.md#pal-iec-60856), [S11](s11-optical-readout.md#pal-iec-60856) |
| What is the aperture corrector's PAL delay? | 33 ns × 8.1/7.1 = 37.65 ns, the same phase at the blanking carrier; declared | [S8](s08-disc-cutter.md#pal-iec-60856) |
| Can a PAL disc carry analogue audio and EFM? | No. Amendment 2 §13.4: a project with both is a validation error that `allow_out_of_tolerance` cannot waive | [S6](s06-recording-signal-combiner.md#pal-iec-60856) |
| Which PAL VITS does the round trip measure? | Lines 19, 20, 332 and 333, with thresholds derived from IEC 60856 and the PAL predictions | [PAL metrics](../pal-round-trip-metrics.md) |
| Which PAL captures are used? | GGV1011, both sides, only | [PAL plan](../pal-parity-plan.md) Phase 9 |
| What is the PAL level threshold, and so the S7 edge budget? | ±7 mV (NTSC's ±1 IRE); budget 2.6 ps, met by 6 × 4fsc with 89–96 % used | [S7](s07-recording-limiter.md#pal-iec-60856), [S2](s02-video-rate-converter.md#pal-iec-60856) |
| Which encodings does S1 accept on PAL? | `CVBS_U10_4FSC` and `CVBS_S16_4FSC`; the others clip the pilot burst | [S1](s01-cvbs-input.md#pal-iec-60856) |
| Is the surface-noise reference per standard? | No: 802 pits/mm, 10.1 m/s, 30 kHz on both, so one key means one disc surface | [S9](s09-disc-replicator.md#pal-iec-60856) |
