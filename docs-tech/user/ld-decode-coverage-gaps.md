# ld-decode coverage gaps

What ld-decode is built to cope with, set against what ld-creator can put on
a modelled disc. The question is: which conditions that ld-decode is
designed to handle can ld-creator not generate, so that round-trip testing
cannot exercise them?

## Provenance and how to use this note

- **Source-derived.** Unlike [ld-decode-findings.md](ld-decode-findings.md),
  this survey comes from reading ld-decode's source, at the user's request
  (2026-12-11). ld-creator's design rule still holds: a model is built from
  IEC 60856/60857, player and service documentation and measured captures,
  never from ld-decode's internals. Otherwise the harness would mirror the
  thing it judges. Use this note only as a **checklist of real-world
  conditions**. Each gap needs its own source before it is modelled. The
  thresholds and algorithms ld-decode uses to detect a condition are not
  given here and must not be used as model parameters.
- **Revision.** The pinned ld-decode in `flake.lock`: `d6055b3`,
  package version 8.0.0pre1, Python package `lddecode/`. This build differs
  a lot from upstream. It writes CVBS output by default, and it adds an MTF
  servo, chroma differential-gain correction, RF echo cancellation, removal
  of the LD-V4300D clock spur, a timing-recovery EFM demodulator, AC3-RF
  demodulation and `ld-find-start`.
- **ld-creator side.** From the [disc model](disc-model/README.md), the
  [project file reference](../../docs/reference/project-file.md) and
  [HLD §1.1 and §7](../design/high-level-design.md).

Status used below:

- **Covered**: ld-creator can generate the condition from a project file.
- **Partial**: some of it can be generated, or it depends on what the input
  (videosynth) carries.
- **Not simulated**: no project setting produces it.

## Summary

| # | Condition ld-decode handles | ld-decode mechanism (module / option) | ld-creator | Where |
|---|-----------------------------|---------------------------------------|------------|-------|
| 1 | Loss of sync: RF with no valid sync, a broken vblank, the spot crossing tracks | `field.py` vblank state machine, "skip ahead one field / one second"; `decoder.py` chain validation | **Partial**: jumps are instantaneous, with no crossing | [Sync loss](#1-sync-loss-track-crossing-scan-and-spin-up) |
| 2 | Spin-up, focus acquisition, seeking and settling before the programme | `start_finder.py` / `ld-find-start` (pre-roll search, rejects "settling or seeking" runs) | **Not simulated** (HLD §7) | [Sync loss](#1-sync-loss-track-crossing-scan-and-spin-up) |
| 3 | Multipath reflections ("ghost") in the player or capture cabling | `--rf_echo_cancel`, `--rf_echo` | **Not simulated** | [Player and capture artefacts](#2-player-and-capture-artefacts) |
| 4 | The LD-V4300D's 8.4672 MHz digital-audio clock spur, with ±88.2 kHz satellites (PAL) | `--V4300D_coherent_subtract` | **Not simulated** | [Player and capture artefacts](#2-player-and-capture-artefacts) |
| 5 | The NTSC audio carriers' intermodulation (2.30 and 2.81 MHz) in video; audio interference in reds | `--audio_carrier_cancel`, `-N/--NTSC_color_notch_filter` | **Partial**: recording-side products only | [Player and capture artefacts](#2-player-and-capture-artefacts) |
| 6 | Laser rot and RF noise bursts, which the RF high-pass excursion test catches as well as demod out-of-range samples | `field.dropout_detect_demod`, `pulses.dropout_flags` | **Partial**: losses of signal only, with no excess RF noise | [Defects](#3-defect-classes) |
| 7 | Dropouts: reflectivity loss, missing pits, defocused defects | dropout detector (`--noDOD`) | **Covered** | [Covered](#covered) |
| 8 | Wow, flutter, eccentricity, CLV speed error | line-location TBC, wow level adjustment | **Covered** | [Covered](#covered) |
| 9 | Still frames, pause, step, slow, reverse (parity repeats, field-phase breaks) | `buildmetadata` decode faults | **Covered** (commanded jumps, CAV) | [Covered](#covered) |
| 10 | Player skips (unintended track jumps) | "possible player skip" checks | **Covered** (unintended jumps) | [Covered](#covered) |
| 11 | MTF falling with radius (CAV), fixed on CLV; soft 2T pressings | readout MTF model, 2T and staircase servos | **Covered** | [Covered](#covered) |
| 12 | Discs recorded a little hot or cold, or off nominal carrier and deviation | level detection, `--vits_white_level` | **Covered** | [Covered](#covered) |
| 13 | PAL discs without analogue carriers (EFM only) | per-block check that the audio carriers are present | **Covered** | [Covered](#covered) |
| 14 | EFM run-length jitter, asymmetry, sync loss, timing drift | `efm_demod.py`, `efm_pll.py`, `--tbc_efm` | **Covered** | [Covered](#covered) |
| 15 | Lead-out detection (stop decoding) | `--ignoreleadout` | **Covered** (programme frames, clause 10 codes from the input) | [Covered](#covered) |

## Gaps in detail

### 1. Sync loss, track crossing, scan and spin-up

ld-decode has paths for fields whose sync cannot be found. Its vblank
state machine rejects broken equalising and broad-pulse sequences, falls
back to half-confidence line-0 estimates, and then skips one field or one
second. It also validates the field chain (parity repeat, line 0 off by
more than two lines) and discards speculative fields. `ld-find-start`
looks for a second of clean VBI addresses, so that it skips the player
settling or seeking.

ld-creator's jumps are instantaneous. The spot leaves one track and reads
the same angle on the next, with no crossing and no servo settling. There
is no scan or search, no spin-up and no focus acquisition (HLD §1.1
non-goals and §7). So every field of an ld-creator RF has intact sync, and
these recovery paths are exercised only by unintended jumps that land
mid-field.

- **Impact.** The paths most likely to fail on real captures (start of
  capture, search, damaged sync) have no known-truth test.
- **To model it.** Already an open point in HLD §7: a capture of a real
  player's jumps with the field blanking resolved, servo documentation for
  the jump pulse and settling time, and captures of spin-up, focus
  acquisition and scan. A simpler first step needs no servo model:
  synthetic **sync-destroying events**, such as blanking the RF to noise
  for a set time or reading a blank (unrecorded) area. That would exercise
  the recovery and start-finder logic without claiming player realism. It
  needs a declared model choice, since there is no source for its exact
  RF.

### 2. Player and capture artefacts

ld-decode has opt-in cancellers for three artefacts that come from the
player or the capture setup, not the disc:

- **Multipath echo.** Reflections in the RF cabling or player output.
  ld-decode estimates the echo taps from the RF cepstrum.
- **LD-V4300D clock spur.** The 8.4672 MHz digital-audio master clock
  leaks into the RF on PAL digital-audio captures, with ±88.2 kHz
  satellites.
- **Audio-carrier intermodulation in NTSC video.** Lines at 2.30 and
  2.81 MHz (the carriers' difference and sum products folded into the
  video band), and interference in saturated reds.

ld-creator models the IEC reference player and the BBC-measured VLP830
response (`player_front_end.profile`), with no spurs, no reflections and
no player-side nonlinearity. Intermodulation arises only on the recording
side (the S7 limiter and pulse-width combination). How much of the
2.30/2.81 MHz content real discs show comes from the player rather than
the recorder is not known.

- **Impact.** ld-decode's cancellers can only be tested for doing no harm
  (switching themselves off on clean RF). Whether they remove the artefact
  correctly cannot be tested.
- **To model it.** A measured capture of each artefact, for example the
  real-disc validation captures on the LD-V4300D, where the spur can be
  measured directly. Then a `player_front_end` or `rf_capture` impairment
  block: additive spurs (frequency, level, sidebands), an echo tap list
  (delay, gain), and possibly a memoryless player nonlinearity. These
  would be **calibrated** rows in the register.

### 3. Defect classes

ld-decode flags a sample as a dropout on three tests: the demodulated
video leaves a plausible range; the RF high-pass leaves about ±3σ, which
catches bursts of RF noise as from laser rot; or the raw demod shows an
impossible frequency.

ld-creator's defects (`disc_replicator.defects`) are spots, scratches and
defocused defects. Each is a **reflectivity loss** (keeping 1 − δ of the
signal) or a **modulation loss** (pits never pressed). Both reduce the
signal. Nothing adds RF energy, the way corrosion of the aluminium layer
(laser rot), pinholes or debris give a noisy, "sparkly" carrier.

- **Impact.** The RF-excursion branch of the dropout detector, and
  long-duration rot (whole tracks of raised noise, often at the outer
  radius), are untested. Every ld-creator dropout is a fade.
- **To model it.** A source on how laser rot looks in RF (a capture survey
  like the one the spot sizes came from). Then a defect class with a
  local noise-to-carrier ratio, a spatial extent and a radial
  distribution, in the disc's fixed cells as the other defects are.

## Covered

ld-creator already generates these ld-decode targets from a project file,
with the truth to judge them:

- **Dropouts** of every surveyed size, depth and class, with the dropout
  truth file (S9).
- **Time-base error**: eccentricity, a time-base sinusoid, rotation
  harmonics changing with radius, wander, speed offset and drift (S10).
  This drives ld-decode's line-location TBC and wow level correction.
- **Modes of play** on CAV (still, step, slow, fast, reverse, picture stop)
  and **unintended jumps** on CAV and CLV (S10 playback events). These
  drive the parity-repeat, field-phase and "player skip" paths.
- **Readout MTF** changing with radius, focus, tilt and tracking offset;
  pit geometry and the cutting exposure (S8, S9, S11). These drive the MTF
  model, the 2T and staircase servos and the inverse-MTF chroma correction.
- **Carrier, deviation, pre-emphasis and level** away from nominal, within
  or outside IEC tolerance (`allow_out_of_tolerance`). These drive the AGC,
  de-emphasis and white-level paths.
- **CAV and CLV**, lead-in and lead-out around the programme, NTSC and PAL,
  the PAL pilot, and both standards' field phase sequences (with the input's
  VITS and VBI).
- **Analogue audio**: stereo or bilingual, with or without CX (IEC 60857 Appendix B), and
  PAL EFM-only discs with no analogue carriers.
- **EFM**: the pulse-width mixing, asymmetry from the cutting threshold and
  pit geometry, noise and dropouts. These test both EFM demodulators.
- **Noise**: surface noise and detector noise, which drive the noise-related
  paths (`--lowband`, metrics).
- **The two player responses** and **the DdD capture**, so ld-decode's
  defaults are tested against the device it is used with.

## Suggested order

1. **Sync-destroying events and capture start** (gap 1). These are the
   most common failure modes on real captures. A declared, non-servo model
   (RF blanked or noise-only spans, unrecorded areas) could come before any
   player source.
2. **Player artefacts and laser rot** (gaps 2 and 3). Each needs a
   measured capture first. The LD-V4300D spur can be measured from the
   existing real-disc captures.
