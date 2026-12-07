# NTSC time-base error — plan

A time-base error with the shape real players show: harmonics of the
rotation rate and the servo's wander, beside the eccentricity S10 already
models. This plan comes from the outliers plan's Task 6.2 (gap G9; it bears
on R9 and U4). The eccentricity alone is already tested to 90 µm, beyond
the 88 µm measured
([metrics](ntsc-round-trip-metrics.md#rerun-outliers-plan-task-63)); what
this plan adds is the rest of the spectrum.

S10 today carries the eccentricity and one sinusoid
([S10 note](disc-model/s10-playback-mechanics.md), "Time-base error").
Captures measure more
([metrics](ntsc-round-trip-metrics.md#task-44-the-time-base-and-the-decoder-side-items-g9-p11);
register rows `S10.eccentricity_captured` and `S10.time_base_error`):

- eccentric part 17.6–69.5 µm over 10 CAV captures on eight players, up to
  88 µm per excerpt, changing with each clamping of one disc;
- 2nd harmonic 0.07–0.72 µs p-p, 3rd–10th ≤ 0.52 µs;
- servo wander 24–710 ns rms in 0.5–30 Hz, 0.6–7 ns rms above 1 kHz;
- period offset −6.8 to +6.1 ppm, drift ≤ 2.3 ppm/s;
- on CLV (Bambi, one player) a once-around error that rises with radius,
  which no fixed eccentricity gives (R9).

Scope: NTSC and PAL, CAV and CLV, through the run's standard timing
([PAL plan](pal-parity-plan.md), scope). The captures below are NTSC's; on
PAL the limits are IEC 60856's §4.19.1, and GGV1011's time base is
outliers row [PAL-R5](ntsc-model-outliers-plan.md#pal). A player's servo
dynamics stay a non-goal (HLD §1.1): the model reproduces the residual
time-base error, not the servo.

---

## Ground rules

The ground rules of the [modulation plan](ntsc-video-modulation-plan.md#ground-rules)
and the [real-disc plan](real-disc-validation-plan.md#ground-rules) apply
unchanged: the prediction is written first, captures are named by catalogue
label only, the judge is the IEC reference demodulator, and a fit becomes a
`calibrated` register row only if it is checked on data it was not fitted
to. In addition:

- With the new keys at their defaults the RF is byte-identical to today's.
- Random parts are seeded from the project.

---

## Phase 1 — The model

### Task 1.1 — The spectrum to reproduce

- From `scripts/timebase_spectrum.py`'s results on the 25 excerpts, state
  per player the harmonic amplitudes and phases relative to the
  eccentricity, and the wander's spectral density against frequency.
- Settle R9 first: on Bambi, fit the once-around error against radius with
  an eccentricity plus a spindle-speed error at the rotation rate, and say
  which the data support; find a second CLV disc or player in the
  catalogue (real-disc plan Task 4.3).
- **Acceptance:** a table in the metrics document; R9 explained or left
  open with its next candidate.

### Task 1.2 — Choose the model with the user

- Propose the keys: harmonics of the rotation rate (amplitude and phase per
  order), a band-limited Gaussian wander with a given rms and band, and a
  speed offset and drift.
- Decide with the user how §4.19.1's weighting applies to a spectrum rather
  than one sinusoid, and whether out-of-limit values need
  `allow_out_of_tolerance`.
- **Acceptance:** the S10 note's equations, register rows and validator
  rules written before implementation.

---

## Phase 2 — Implementation

### Task 2.1 — S10 time-base components

- Implement the keys in `playback_mechanics`, summed with the eccentricity
  into `t′(τ)`.
- **Acceptance:** unit tests (each component's spectrum; defaults
  byte-identical; deterministic at any thread count); the validator's
  §4.19.1 check over the whole spectrum; user docs and project-file
  reference updated.

### Task 2.2 — Profiles from captures

- Fit a profile per player from Task 1.1 and check each on excerpts it was
  not fitted to (another radius or year).
- **Acceptance:** `calibrated` register rows, or `declared` with the reason
  the held-out check failed.

---

## Phase 3 — The round trip

### Task 3.1 — Runs at the measured spectra

- A/B runs with each player profile at 55 and 145 mm and on CLV, including
  the worst measured excerpt (CLD-V2800, 15.51 µs weighted), with
  `allow_out_of_tolerance` where needed.
- Judge chroma phase (C2, C3p) and the frequency-response rows, and record
  whether U4 (differential phase) moves.
- **Acceptance:** results in the metrics document; decoder findings in
  [ld-decode-findings.md](ld-decode-findings.md); the outliers register
  updated for G9, R9 and U4.
