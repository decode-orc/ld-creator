# S10 — Playback mechanics (`playback_mechanics`)

## Physical process

The player spins the disc and its servos keep the readout spot focused and on
the track. The spindle is phase-locked to the syncs read from the disc, so
the playback rate tracks the recording. Mechanical imperfections of the disc
(eccentricity, warp) and of the player move the spot relative to the pits.

## Sources

- IEC 60857-1986 §4.7: rotation speeds (as S8).
- §4.16: vertical deviation (up to +0.9/−1.2 mm static; 100 m/s² below
  1.1 kHz; ±2 µm above 1.1 kHz). Amendment 2 §4.16.4: radial tilt ±1°.
- §4.18: radial deviation 160 µm during one revolution; ±0.1 µm above
  2.2 kHz; 20 m/s² below 2.2 kHz.
- §4.19: time base error at 55 mm 10 µs p-p (30 Hz roll-off, 12 dB/oct); at
  145 mm 4 µs p-p (CAV, 30 Hz) or 10 µs p-p (CLV, 10 Hz); shift between
  adjacent CAV tracks ±25 ns.
- §12.1.3 and Amendment 1 §12.1.4.5: residual radial tracking error.
- BBC RD 1986/01 §3.2.1: the player phase-locks the disc motor to replayed
  syncs against a quartz reference, and uses a tangential mirror for fine
  time-base correction.

## Model and equations

S10 gives the spot's position on the track as a function of playback time
`τ`: arc length `x_s(τ)` and radial offset `ρ(τ)` from the track centre.
It also states the static focus error and tilt under which S11 reads.

At the ideal setting the player is locked to the disc and tracks perfectly:

```
x_s(τ) = x(τ)      (the S8 cutting trajectory, evaluated at τ)
ρ(τ) = 0
```

So playback time equals recording time, and the photocurrent at `τ` is the
pit pattern that was cut at `t = τ`. This is exact for an ideal disc read by
a locked player.

### Player model for the impairments

**Decision** (plan Task 8.1, confirmed with the user). The spindle turns at
the nominal angular velocity, and the player has no tangential correction.
This is the measurement condition of §4.18 and §4.19, which are measured
"at playback speed" and "at nominal velocity" with the optical stylus. The
RF therefore carries the disc's whole time-base error, as a capture from a
player without tangential correction would. A decoder's time-base
correction has to remove it.

The alternative was the residual after a tangential servo. Isailović
Fig. 3-47 shows about 70 dB of open-loop gain at 30 Hz, so 10 µs would leave
about 3 ns. That would make the effect too small to measure, and would add
an unsourced servo model.

The radial servo tracks perfectly (`ρ = 0`), and so does the focus servo,
down to the static focus error below. Servo dynamics are an HLD §1.1
non-goal.

### Eccentricity

The track is a spiral cut about its own centre. On the player the centre
sits a distance `e` from the spindle axis. The spot stays at a fixed place
in the player, on the track (radial servo), at radius `r` from the track
centre. Seen from the disc, the spindle axis is at `e` from the track
centre, at disc angle `ψ`. In the triangle formed by the spindle, the track
centre and the spot, the law of sines gives the angle `γ` between the spot
and the nominal direction, seen from the track centre:

```
r·sin γ = e·sin ψ   ⇒   γ = asin((e/r)·sin ψ)
```

The track point under the spot is therefore `r·γ` further along the track
than on a centred disc:

```
x_s(τ) = x(τ) + r(τ)·asin((e/r(τ))·sin(2π·(n(τ) + φ_e)))
```

Here `n(τ) = (r(τ) − r₀)/p` is the number of revolutions (the radius gains
one pitch per revolution, in CAV and CLV alike) and `φ_e` is the offset's
phase in turns (`eccentricity_phase_deg`/360). The unit test checks the
formula against the triangle solved directly with atan2, within 10⁻¹² m.

**Track speed and carrier modulation.** To first order in `e/r`,

```
dx_s/dτ = v·(1 + (e/r)·cos ψ)
```

A carrier recorded at frequency `f` is read at `f·(dx_s/dτ)/v`. So every
frequency in the RF, the carrier and the line rate alike, is modulated at
the rotation rate with relative amplitude `e/r`. At 55 mm and
e = 51.7 µm this is 9.40·10⁻⁴: ±7.61 kHz on the 8.1 MHz blanking carrier,
or ±0.63 IRE at 12.14 kHz/IRE.

**Time-base error.** The edge cut at `t` is read when `x_s(τ) = x(t)`, so
`τ − t ≈ −r·asin((e/r)·sin ψ)/v`. Its swing is

```
TBE_pp = 2r·asin(e/r)/v
```

This is 9.66 µs for e = 50 µm at 55 mm (CAV), Isailović's "10 µs" for a
radial deviation of 100 µm. In CAV, `v = 2π·fr·r`, so `TBE_pp ≈ e/(π·fr·r)`
falls with radius.

**Limits.** §4.18.1 allows a radial deviation of 160 µm per revolution,
`2e ≤ 160 µm`. §4.19.1 allows a time-base error of 10 µs p-p at 55 mm (CAV
and CLV) and 4 µs (CAV) or 10 µs (CLV) at 145 mm. In CAV, §4.19.1 binds
first: 10 µs at 55 mm is reached at e = 51.78 µm, and 4 µs at 145 mm at
e = 54.61 µm, both below §4.18.1's 80 µm. A CAV disc with the full §4.18.1
eccentricity would fail §4.19.1 at every radius. The A/B runs use 51.7 µm
at 55 mm and 54.6 µm at 145 mm.

### Time-base error

A sinusoidal time-base error of `A` µs p-p at frequency `f_w` and phase `φ_w`:

```
t′(τ) = τ + (A/2)·sin(2π·(f_w·τ + φ_w))
x_s(τ) = x(t′) + r(t′)·asin((e/r(t′))·sin(2π·(n(t′) + φ_e)))
```

The spot reads at playback time `τ` the track point cut at `t′`. This is
the §4.19 tangential deviation in its own terms: a time error, whatever its
cause (cutting speed error, spindle speed error, or the eccentricity of
another track centre). Its rate modulation is `π·f_w·A`: 9.3·10⁻⁴ for 9.9 µs
at 30 Hz, about the same as the eccentricity at its limit.

**§4.19.1 as implemented (declared).** The standard gives each limit "at 30
Hz roll-off with 12 dB/octave" at two radii. ld-creator reads it as follows:

- A component of p-p `A_i` at `f_i` counts as `A_i·w(f_i)`, with `w = 1` up
  to the corner and `(corner/f)²` above.
- The weighted components add: the eccentricity at the rotation rate
  `v/(2πr)` plus the sinusoid.
- Between 55 and 145 mm both the limit and the corner (CLV: 30 Hz to
  10 Hz) are interpolated linearly in radius, and held beyond.
- The total is checked at the run's first and last radius.

The standard states the limit only at the two radii, so the interpolation
is a modelling choice. It matters only between them.

### Focus and tilt

The disc's information plane is at the Figure 1a design point, so the
reference objective is corrected for the nominal substrate. The player's
focus servo holds the spot within a static `focus_error_um` of the plane,
measured in the substrate. The disc is read at a static tilt: radial, which
tilts the normal across the track, and tangential, along it. S11 turns
these into the spot's aberration (S11 note, "Aberrations").

- §11.3.2 depth of focus: CAV ±1.3 µm at 110 mm diameter to ±2.5 µm at
  290 mm, interpolated linearly in radius (declared, as above); CLV
  ±1.3 µm.
- §11.3.1: the optical axis within 10 mrad of the normal, checked on the
  combined tilt √(radial² + tangential²). Amendment 2 §4.16.4 allows the
  disc a radial tilt of ±1° (17.5 mrad), but the disc's parameters are
  specified only within the §11.3.1 condition. So §11.3.1 is the tolerance,
  and larger tilts need `allow_out_of_tolerance`.
- The vertical deviation of §4.16 is followed by the focus servo. The
  servo's residual is the static focus error, and its dynamics are not
  modelled.

The tilts' signs: a positive radial tilt tilts the disc normal outward
(towards larger radius), and a positive tangential tilt along the track
(S11 note, "Aberrations"). They matter only together with the neighbouring
tracks (S11 note, "Adjacent tracks").

### Tracking offset

Plan Task 9.2. The radial servo holds the spot on the track, but with a
static offset `tracking_offset_um`, positive outward. The offset moves the
spot towards one neighbour and away from the other, so it changes the
crosstalk, and it moves the spot off its own pits, so it lowers the
signal. S11 applies it through the pit track's position across the
spot (S11 note, "Adjacent tracks").

With pits read as stripes, which span every track, the offset has no
effect, so the key needs `disc_replicator.pit_width_um`. IEC 60857 sets no
limit on a static offset; Amendment 1 §12.1.4.5 bounds the servo's noise
(≤ 0.03 µm rms tracking error, 2.2–100 kHz) for a measurement, which is not
a static offset. The range, ±0.5 µm, keeps the spot nearer its own track
than a neighbour at the smallest pitch.

## Parameters

| Register row | Value |
|--------------|-------|
| `S10.lock` | playback time = recording time (ideal) |
| `S10.player_model` | nominal spindle speed, no tangential correction (declared) |
| `S10.eccentricity` | 0 (ideal); ≤ 80 µm (§4.18.1) and within §4.19.1 |
| `S10.eccentricity_phase` | 0 |
| `S10.time_base_error` | 0 µs p-p at 30 Hz, phase 0 (ideal) |
| `S10.time_base_error_limit` | §4.19.1 table; weighting and interpolation declared |
| `S10.focus_error` | 0 (ideal); within §11.3.2 |
| `S10.tilt` | 0 radial, 0 tangential (ideal); total ≤ 10 mrad (§11.3.1) |
| `S10.tracking_offset` | 0 (ideal); no IEC limit (declared range ±0.5 µm) |
| `S10.radial_deviation_limit` | 160 µm per revolution (§4.18.1) |
| `S10.adjacent_track_shift_limit` | ±25 ns (§4.19.2, CAV) |

## Assumptions and approximations

- Radial tracking is perfect apart from the static `tracking_offset_um`,
  and there is no tangential correction (above). A tracking error that
  changes over time (the servo's residual) is not modelled.
- The eccentric arc offset is exact for a circular track. Over one
  revolution the spiral's radius changes by one pitch (1.7 µm in 55 mm, or
  3·10⁻⁵), which `r(t)` follows.
- The eccentricity's phase is fixed to the disc, as `n(t)` is. In CAV,
  consecutive tracks have the same phase, so §4.19.2's adjacent-track shift
  is zero: `x_s` is continuous.
- Focus and tilt are static over the run.

## Input/output contract

- **In:** D6. **Out:** D7 — D6 plus the spot trajectory `x_s(τ)`, and the
  focus error, tilt and tracking offset for S11.

## Project YAML block

`playback_mechanics` (all keys optional; the defaults are the ideal player):

| Key | Type | Default | Range | IEC tolerance |
|-----|------|---------|-------|---------------|
| `eccentricity_um` | float | 0 | 0–200 | §4.18.1 and §4.19.1 (above) |
| `eccentricity_phase_deg` | float | 0 | −360–360 | — |
| `time_base_error_us_pp` | float | 0 | 0–50 | with the eccentricity, §4.19.1 |
| `time_base_error_hz` | float | 30 | 0.1–2000 | — |
| `time_base_error_phase_deg` | float | 0 | −360–360 | — |
| `focus_error_um` | float | 0 | −10–10 | §11.3.2 |
| `radial_tilt_mrad` | float | 0 | −50–50 | §11.3.1 (total) |
| `tangential_tilt_mrad` | float | 0 | −50–50 | §11.3.1 (total) |
| `tracking_offset_um` | float | 0 | −0.5–0.5; needs `disc_replicator.pit_width_um` | — |

The ranges keep `x_s` strictly increasing: the rate modulation is at most
`π·2000 Hz·50 µs` = 0.31, and `e/r` is at most 0.5 %.

## Ideal setting

`x_s(τ) = x(τ)`, on the track centre, in focus, no tilt.

## Verification

Identity unit tests (`tests/unit/test_disc_replicator.cpp`): the spot
trajectory equals the S8 trajectory at every τ for CAV and CLV; the S8
trajectory's inverse `TimeAtArcLength` and speed `SpeedAt` are checked
against `ArcLengthAt`.

Impairment unit tests (`tests/unit/test_playback_mechanics.cpp`):

- With no timing error the trajectory is the locked one, exactly.
- The eccentric offset equals the triangle solved directly (atan2) within
  10⁻¹² m, for CAV at 55 and 144 mm and for CLV.
- `TurnsAt` gains one pitch of radius per revolution, and `RadialSpeedAt`
  is `dr/dt`.
- `SpeedAt` is the derivative of `ArcLengthAt` within 10⁻⁷, and the
  Newton inverse returns τ within 10⁻¹⁵ s, with eccentricity and
  time-base error together.
- 50 µm at 55 mm gives a 9.66 µs p-p time-base error, equal to
  `2r·asin(e/r)/v` within 2 ns.
- A 10 µs p-p, 30 Hz time-base error moves the disc time sinusoidally.
- Plan Task 8.1 acceptance: the carrier's read frequency, measured from
  the playback times of the pit edges over one revolution, has relative
  modulation `e/r` within 0.2 %, at 55 and 145 mm.

**Independent check.** `scripts/verify_stages.py` runs one frame at CAV 55 mm with
e = 51.7 µm and compares the `playback_mechanics` (D7) tap with the
`recording_limiter` (D4) tap. The ratio Δt/Δτ − 1 of successive pit starts,
fitted with a sinusoid at the rotation rate, has amplitude 9.3999·10⁻⁴,
against the derived `e/r` = 9.4000·10⁻⁴: 7.61 kHz at blanking, 0.63 IRE.
The playback time error swings by 9.984 µs p-p, against 9.984 µs derived.

Tracking offset (`tests/unit/test_adjacent_tracks.cpp`): the offset lowers
the transfer, equally either way across a symmetric spot. Independently,
`scripts/verify_stages.py` reads one frame at CAV 55 mm with 0.8 µm, 45°
pits and a 0.1 µm offset and compares the fundamental and 3rd harmonic with
`rf_analysis.readout_transfer_pit` at that offset: within 2·10⁻⁸; the
blanking fundamental falls from 0.10290 on the track to 0.10070.

## Implementation

`LockedPlaybackMechanics` and `PlaybackMechanics` (`src/playback_mechanics/`)
pass the edges on and convert the D6 arc-length watermark to the playback
time at which the spot reaches it, through the trajectory's inverse. S11
and S12 read the trajectory through `ISpotTrajectory` (arc length, speed and
inverse).

- **Locked trajectory.** For CAV the inverse is the root of
  x = a·t + b·t²/2 in the form t = 2x / (a + √(a² + 2bx)), which does not
  cancel.
- **Impaired trajectory.** `ImpairedSpotTrajectory` evaluates the formulas
  above, with portable sine, arctangent and square root, so the RF is the
  same on every host. Its inverse is Newton's method from the locked
  inverse. It converges in 3–4 steps and stops at a step of 4·10⁻¹⁶ of τ.
- **Choice of trajectory.** `MakeSpotTrajectory` chooses the locked
  trajectory when there is no timing error, so the ideal disc's RF is
  byte-identical to before.

## Diagnostic tap

`playback_mechanics`: D7, the edges the spot reads, as binary records
(`float64` playback time, `float64` arc length, `int8` polarity) with a
descriptor. The playback time of each edge is the trajectory's inverse at
its arc length, so its difference from the edge's D4 time is the time-base
error there. Frames are selected by playback time.

## Open items

- Time-base error at harmonics of the rotation rate. Isailović §3.5 and
  App. 3.3 give the dominant shape, eccentricity at the rotation rate, and
  a fall of about 12 dB per octave above it (also §4.19). Magnitudes at
  harmonics are not given there; captures measure them
  ([metrics](../ntsc-round-trip-metrics.md#readout-outliers-on-real-discs-outliers-plan-phase-4)): on eight players the eccentric part is 17.6–69.5 µm
  (median 56.6 µm) and changes with each clamping of one disc, the 2nd
  harmonic 0.07–0.72 µs p-p, the 3rd–10th ≤ 0.52 µs, and the servo wander
  24–710 ns rms in 0.5–30 Hz. One LD-V1000 capture is already time-base
  corrected. 8 of 25 excerpts exceed the weighted §4.19.1 limit (worst
  15.51 µs against 10.0 µs), with eccentric parts to 88 µm; the round
  trip decodes 90 µm at 55 and 145 mm unchanged but for U4's single-frame
  scatter ([metrics](../ntsc-round-trip-metrics.md#rerun-outliers-plan-task-63)).
  On CLV the once-around error rises with radius, which no fixed
  eccentricity gives (outliers plan R9). The sinusoidal key can place one component
  at any frequency within the §4.19.1 envelope. Approximate shape
  ([approximate figures](secondary-sources.md#approximate-figures-from-the-final-search)):
  - residuals of about 80 ns from sync and 5 ns from burst after an
    electronic TBC (US 4,468,709);
  - a 60 Hz line from the vertical interval (US 4,425,583).
- Servo residuals (radial tracking error and focus error that change over
  time) and a player with tangential correction, if a source gives their
  spectra. A static tracking offset is modelled; its typical size in a
  player is not sourced.

## PAL (IEC 60856)

Implemented ([PAL plan](../pal-parity-plan.md) Task 3.3). The trajectory,
eccentricity, focus, tilt and tracking models are the same. The rotation
rate, the §4.19.1 limits and corners, and the default time-base error
frequency change. Unit tests: eccentricity gives the derived 11.57 µs p-p,
the carrier is modulated at the rotation rate by e/r at 7.1 MHz, the
neighbour track is one frame away, and the validator applies each
§4.19.1 limit at both radii.

### Physical process

As NTSC. BBC RD 1986/01 §3.2.1, cited above, describes a PAL player (the
VLP830): its fine time-base loop locks "a 4 MHz burst in the bottom of the
line sync pulse", the IEC 60856 §9.1.2 pilot burst (240 fH = 3.75 MHz).

### Sources

IEC 60856 against IEC 60857, value by value:

| Clause | IEC 60857 (NTSC) | IEC 60856 (PAL) |
|--------|------------------|-----------------|
| §4.7 rotation | as S8 | as S8 (25 rev/s CAV; 8.4–9.5 m/s CLV) |
| §4.16.1 static vertical position | +0.9 / −1.2 mm | same |
| §4.16.2 vertical acceleration | 100 m/s² below 1.1 kHz | same |
| §4.16.3 vertical deviation | ±2 µm above 1.1 kHz | same |
| §4.16.4 maximum vertical velocity | — (no such clause) | 0.18 m/s |
| Radial tilt (Amendment 2) | §4.16.4: ±1° | §4.16.5: ±1° |
| §4.18.1–§4.18.3 radial deviation | 160 µm per revolution; ±0.1 µm above 2.2 kHz; 20 m/s² below | same |
| §4.19.1 time-base error, CAV, 55 mm | 10 µs p-p, 30 Hz, 12 dB/octave | 12 µs p-p, 25 Hz, 12 dB/octave |
| §4.19.1 CAV, 145 mm | 4 µs p-p, 30 Hz | 4.6 µs p-p, 25 Hz |
| §4.19.1 CLV, 55 mm | 10 µs p-p, 30 Hz | 12 µs p-p, 25 Hz |
| §4.19.1 CLV, 145 mm | 10 µs p-p, 10 Hz | 12 µs p-p, 9 Hz |
| §4.19.2 adjacent CAV tracks | ±25 ns; CLV not applicable | same |
| §11.3.1 tilt | ≤ 10 mrad | same |
| §11.3.2 depth of focus | CAV ±1.3 µm (110 mm dia.) to ±2.5 µm (290 mm); CLV ±1.3 µm | same |
| §12.1.3 RNR; Amendment 1 §12.1.4.5 | ≤ −28 dB; ≤ 0.03 µm, 2.2–100 kHz, servo 1.5 kHz | same |

The §4.19.1 values were checked against the IEC 60856 transcription's
table. §4.16.4's velocity limit is new on PAL; S10 leaves the vertical
deviation to the focus servo, so it is recorded and not modelled.

### Model and equations

Unchanged, with the PAL rotation. In CAV, `fr` = 25 Hz and
`TBE_pp ≈ e/(π·25·r)`: 50 µm at 55 mm gives 11.57 µs (NTSC 9.66 µs).

**Carrier modulation.** `e/r` is the same; the carrier is 7.1 MHz and
the deviation 8/7 kHz per mV (S5). At the §4.19.1 limit at 55 mm
(e = 51.84 µm, `e/r` = 9.425·10⁻⁴) this is ±6.69 kHz on the blanking
carrier, or ±5.86 mV.

**Limits.** In CAV, §4.19.1 binds before §4.18.1's 80 µm, as on NTSC:

| Case | Rotation rate | Limit | Eccentricity at the limit |
|------|---------------|-------|---------------------------|
| PAL CAV 55 mm | 25 Hz | 12 µs p-p | 51.84 µm |
| PAL CAV 145 mm | 25 Hz | 4.6 µs p-p | 52.39 µm |
| NTSC CAV 55 mm | 29.97 Hz | 10 µs p-p | 51.78 µm |
| NTSC CAV 145 mm | 29.97 Hz | 4 µs p-p | 54.61 µm |

In CLV the rotation rate `v/(2πr)` crosses the corner, so the weighting
applies (with the NTSC reading of the corner, below):

| Case | Rotation rate | Weight (corner/f)² | Eccentricity at the limit |
|------|---------------|--------------------|---------------------------|
| PAL CLV 55 mm, 8.4 m/s | 24.31 Hz | 1 | 50.40 µm |
| PAL CLV 55 mm, 9.5 m/s | 27.49 Hz (corner 25 Hz) | 0.827 | 68.92 µm |
| PAL CLV 145 mm, 8.4 m/s | 9.22 Hz (corner 9 Hz) | 0.953 | 52.89 µm |
| PAL CLV 145 mm, 9.5 m/s | 10.43 Hz | 0.745 | 76.51 µm |

The PAL values describe nearly the same eccentricity as NTSC's: 12 µs is
10 µs × 30/25, and 12 µs × 55/145 = 4.55 µs against the 4.6 µs given, as
NTSC's 10 µs × 55/145 = 3.79 µs against 4 µs. The A/B runs use 51.8 µm at
55 mm (11.99 µs) and 52.3 µm at 145 mm (4.59 µs).

**Time-base error.** Unchanged. The rate modulation `π·f_w·A` is
9.35·10⁻⁴ for 11.9 µs at 25 Hz.

**§4.19.1 as implemented (declared).** The NTSC reading, with the PAL
corners: 25 Hz at both CAV radii and at 55 mm CLV, 9 Hz at 145 mm CLV,
the CLV corner interpolated linearly in radius from 25 Hz to 9 Hz (NTSC
30 Hz to 10 Hz), and the CLV limit 12 µs at both radii.

**Focus, tilt and tracking offset.** Unchanged: §11.3.1, §11.3.2 and
Amendment 1 §12.1.4.5 are identical. The tilt key's tolerance cites
Amendment 2 §4.16.5 on PAL (§4.16.4 on NTSC).

### Parameters

| Register row | NTSC | PAL |
|--------------|------|-----|
| `S10.time_base_error` default frequency | 30 Hz | 25 Hz (the 55 mm corner, declared) |
| `S10.time_base_error_limit` | CAV 10 / 4 µs p-p (30 Hz); CLV 10 µs p-p (30 / 10 Hz) | CAV 12 / 4.6 µs p-p (25 Hz); CLV 12 µs p-p (25 / 9 Hz) (IEC 60856 §4.19.1) |
| `S10.eccentricity` limit at 55 mm CAV | 51.78 µm | 51.84 µm (derived) |
| `S10.vertical_deviation_limit` | §4.16.2–§4.16.3 | §4.16.2–§4.16.4, with 0.18 m/s (not modelled) |
| `S10.tilt` (disc radial tilt) | Amendment 2 §4.16.4 | Amendment 2 §4.16.5 |

`S10.radial_deviation_limit`, `S10.radial_hf_limit`,
`S10.adjacent_track_shift_limit`, `S10.depth_of_focus` and
`S10.tilt_limit` are the same on both standards.

### Assumptions and approximations

As NTSC. The CLV corner's interpolation (25 → 9 Hz) is a declared reading,
as NTSC's.

### Input/output contract

As NTSC.

### Project YAML block

As NTSC, except the default of `time_base_error_hz`: 25 on PAL (30 on
NTSC), the §4.19.1 corner at 55 mm of the run's standard (plan Task 2.6).
It matters only when `time_base_error_us_pp` is set. The ranges are
unchanged.

### Ideal setting

As NTSC.

### Verification

As NTSC, with PAL cases (plan Task 3.3):

- 50 µm at 55 mm CAV gives 11.57 µs p-p, equal to `2r·asin(e/r)/v` at
  25 rev/s within 2 ns.
- The carrier's read frequency has relative modulation `e/r` within 0.2 %
  at 55 and 145 mm.
- Each §4.19.1 limit at both radii: CAV 51.84 µm at 55 mm and 52.39 µm at
  145 mm pass and are refused 0.1 µm above; CLV at 8.4 and 9.5 m/s at the
  eccentricities in the table above, the same way.
- The neighbour's arc length at 25 rev/s (S11) is `x(t ± 1/25)` in CAV.

Independent check (`scripts/verify_stages.py`): one PAL frame at CAV 55 mm
with e = 51.8 µm; the fitted modulation is `e/r` = 9.418·10⁻⁴ (±6.69 kHz,
±5.85 mV at blanking) and the playback time error 11.99 µs p-p.
Result (`verify_stages.py --standard pal`, 2026-12-05): modulation 9.4180 × 10⁻⁴ against 9.4182 × 10⁻⁴,
swing 11.991 µs against 11.992 µs.

### Diagnostic tap

As NTSC.

### Open items

- Time-base error of PAL players. One PAL player is measured, on GGV1011
  (plan Phase 9; the player is not recorded). The eccentric part is 22.8
  and 15.4 µm on its two sides. A once-around part of 2.6 and 5.2 µs p-p
  does not depend on radius, and the 2nd harmonic rises with radius to
  1.47 µs p-p. Every excerpt is inside §4.19.1 ([PAL metrics](../pal-round-trip-metrics.md#ggv1011-plan-task-93); outliers PAL-R5).
