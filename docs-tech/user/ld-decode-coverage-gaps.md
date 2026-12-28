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
- **Revision.** The survey read ld-decode `d6055b3`, package version
  8.0.0pre1, Python package `lddecode/`. `flake.lock` pins a later revision
  (`f17aa94`), whose source has not been surveyed. The surveyed build differs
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
| 1 | Loss of sync: RF with no valid sync, a broken vblank, the spot crossing tracks | `field.py` vblank state machine, "skip ahead one field / one second"; `decoder.py` chain validation | **Covered and judged**: crossings over a measured duration, an open tracking loop, focus loss (signal-loss plan Phase 1; settling is a model choice). ld-decode invents no field through them ([findings](ld-decode-findings.md#signal-loss-and-artefacts)) | [Sync loss](#1-sync-loss-track-crossing-scan-and-spin-up) |
| 2 | Spin-up, focus acquisition, seeking and settling before the programme | `start_finder.py` / `ld-find-start` (pre-roll search, rejects "settling or seeking" runs) | **Covered and judged**: a measured run-up and a focus path (focus timing is a model choice). ld-decode starts at the first programme field; `ld-find-start` finds the lead-in after the settling ([findings](ld-decode-findings.md#signal-loss-and-artefacts)) | [Sync loss](#1-sync-loss-track-crossing-scan-and-spin-up) |
| 3 | Multipath reflections ("ghost") in the player or capture cabling | `--rf_echo_cancel`, `--rf_echo` | **Not observed** on the catalogued captures, so not simulated. `--rf_echo_cancel` falsely detects an echo on noiseless model RF ([S1](ld-decode-findings.md#s1-echo-cancel-on-noiseless-rf)) | [Player and capture artefacts](#2-player-and-capture-artefacts) |
| 4 | The LD-V4300D's 8.4672 MHz digital-audio clock spur, with ±88.2 kHz satellites (PAL) | `--V4300D_coherent_subtract` | **Covered and judged** as a measured line set per player; the satellites, absent in play on the NTSC captures, are not in the set. On PAL the option removes 88 % of the spurs' picture noise and leaves a clean decode unchanged ([findings](ld-decode-findings.md#signal-loss-and-artefacts)) | [Player and capture artefacts](#2-player-and-capture-artefacts) |
| 5 | The NTSC audio carriers' intermodulation (2.30 and 2.81 MHz) in video; audio interference in reds | `--audio_carrier_cancel`, `-N/--NTSC_color_notch_filter` | **Covered**: the captures' products are the disc's readout, which the model produces; no player nonlinearity is observed | [Player and capture artefacts](#2-player-and-capture-artefacts) |
| 6 | Laser rot and RF noise bursts, which the RF high-pass excursion test catches as well as demod out-of-range samples | `field.dropout_detect_demod`, `pulses.dropout_flags` | **Covered and judged**: laser rot as local surface noise and carrier loss, calibrated on one rotted disc; ld-decode marks none of it as dropout ([findings](ld-decode-findings.md#signal-loss-and-artefacts)); noise bursts are not simulated | [Defects](#3-defect-classes) |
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

**Now covered** ([signal-loss plan](signal-loss-and-artefacts-plan.md)
Phases 1 and 2). A jump can be a crossing: the spot moves across the tracks
over a duration, reading each as it passes, then settles. The tracking loop
can open, and focus can be lost. A playback can start with the spindle's
run-up and focus acquisition. The crossing's shape and duration and the
run-up's shape and time are measured on the catalogued captures
([findings](ld-decode-findings.md#capture-artefacts)); the settling and
focus timing are model choices. The playback truth names each disturbed
span. Phase 3 judges ld-decode's decode of them: no field invented, the
CAV landing matched at once (but at one PAL crossing), and the decode
starting at the first programme field ([findings](ld-decode-findings.md#signal-loss-and-artefacts)).
Scan and search across many tracks, and spin-down, are still not
simulated. The text below is the gap as it stood.

ld-creator's jumps were instantaneous. The spot left one track and read
the same angle on the next, with no crossing and no servo settling. There
was no scan or search, no spin-up and no focus acquisition (HLD §1.1
non-goals and §7). So every field of an ld-creator RF had intact sync, and
these recovery paths were exercised only by unintended jumps that land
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

**Now settled** ([signal-loss plan](signal-loss-and-artefacts-plan.md)
Phase 2; [findings](ld-decode-findings.md#capture-artefacts)). Spurs are
modelled where the captures show them: `player_front_end.spurs` per player
(the LD-V4300D's 8.4682 MHz line and others) and `rf_capture.spurs` for the
DdD's 10 MHz line. No echo and no player nonlinearity are observed on the
catalogued captures, so neither is modelled. Phase 3 runs ld-decode's
options on the disc with and without the spurs: `--V4300D_coherent_subtract`
corrects the LD-V4300D line on PAL and does nothing on NTSC or on a clean
disc, and `--rf_echo_cancel` detects an echo on noiseless model RF that
has none ([findings](ld-decode-findings.md#signal-loss-and-artefacts)).
The text below is the gap as it stood.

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

**Now covered** ([signal-loss plan](signal-loss-and-artefacts-plan.md)
Task 2.4). `disc_replicator.defects.rot` adds laser rot in the defect map's
cells: surface noise at a local key falling outward and a carrier loss
growing outward, calibrated on a rotted disc against two sound copies (S9
note, "Laser rot"). Its spans go to the dropout truth in a table of their
own. Short noise bursts are still not simulated. Phase 3 finds that
ld-decode marks none of the calibrated rot as dropout, and on PAL detects
the losses beside it as without it
([findings](ld-decode-findings.md#signal-loss-and-artefacts)). The text
below is the gap as it stood.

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
- **Track crossings, open loop, focus loss and start-up** (S10, S11).
- **Player and capture spurs** (S12, S13) and **laser rot** (S9).
- **Noise**: surface noise and detector noise, which drive the noise-related
  paths (`--lowband`, metrics).
- **The two player responses** and **the DdD capture**, so ld-decode's
  defaults are tested against the device it is used with.

## Suggested order

Items 1 and 2 are done (signal-loss plan, completed 2026-12-12). The
order as it was suggested:

1. **Sync-destroying events and capture start** (gap 1). These are the
   most common failure modes on real captures. A declared, non-servo model
   (RF blanked or noise-only spans, unrecorded areas) could come before any
   player source.
2. **Player artefacts and laser rot** (gaps 2 and 3). Each needs a
   measured capture first. The LD-V4300D spur can be measured from the
   existing real-disc captures.
