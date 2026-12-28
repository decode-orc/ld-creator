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

### Time-base spectrum

Real players add more than one sinusoid
([metrics](../ntsc-round-trip-metrics.md#the-time-base-spectrum-hld-open-points-plan-task-41)):
- harmonics of the rotation rate, among them a speed error at the
  rotation rate itself (R9);
- a band-limited wander from the spindle servo;
- a speed offset and a slow drift.

Each is a closed form in the playback time `τ`, so `t′(τ)` stays explicit
and the Newton inverse stays exact (HLD open-points plan, decision D6a):

```
t′(τ) = τ + (A/2)·sin(2π·(f_w·τ + φ_w))                      sinusoid
          + Σ_k (A_k(r(τ))/2)·sin(2π·(k·n(τ) + φ_k))          rotation harmonics
          + Σ_i a_i·sin(2π·(f_i·τ + θ_i))                      wander
          + ε·τ + (d/2)·τ²                                     speed offset, drift
A_k(r) = A_k + s_k·(r − 55 mm)
x_s(τ) = x(t′) + r(t′)·asin((e/r(t′))·sin(2π·(n(t′) + φ_e)))
```

**Rotation harmonics.** Order `k` (1–10) at `k` times the rotation rate,
with its phase `φ_k` in turns of the disc angle `n(τ)`, as the
eccentricity's. In CAV, `n` advances one turn per frame, so a harmonic is
fixed to the disc. In CLV it follows the rotation rate `v/(2πr)` as it
falls with radius.

The amplitude is linear in radius: `A_k` at 55 mm and the slope `s_k` per
mm. This expresses the two measured laws:
- A relative speed error `δ` at `k·f_rot` gives `δ/(π·k·f_rot)` p-p. On
  CAV that is a constant (`s_k = 0`). On CLV it is proportional to r
  (`A_k = s_k·55 mm`), which is R9.
- The 2nd harmonic of most CAV captures rises linearly in r (PAL-R5).

Order 1 is a once-around term besides the eccentricity. It is the
radius-independent part of the CAV fits.

**Wander.** A seeded sum of `N` sinusoids whose power follows the measured
density `S(f) ∝ f^−α` between `f_lo` and `f_hi`, scaled to `σ` rms:

- the band `[f_lo, f_hi]` is split into `N` bins equal in log f; `f_i` is
  drawn uniformly within bin `i`, and `θ_i` uniformly in [0, 1);
- `a_i ∝ √(S(f_i)·Δf_i)`, with `Δf_i` the bin's width, scaled so that
  `Σ a_i²/2 = σ²`;
- the draws are `SplitMix64Mix` of the seed and `(i, draw)`, the
  counter-based generator of `dsp/counter_noise.h`, so they do not depend
  on block size, thread count or host.

`N` is 64. With f_lo 0.5 Hz, the bins are 6 % wide at f_hi 30 Hz. Over
an excerpt of 40 frames (1.3 s) a sum of 64 lines in 0.5–30 Hz is not
told apart from a continuous spectrum by `timebase_spectrum.py`, whose
resolution is 0.75 Hz.

**Speed offset and drift.** The spindle turns at `(1 + ε + d·τ)` times the
nominal rate. ε is in ppm, d in ppm per second. On a long run the drift
accumulates: the validator bounds `|ε| + |d|·T` over the run's length `T`.

**Signs and phases against a capture.** `timebase_spectrum.py` fits a line's
error `0H − n·H = (A_k/2)·cos(2π·k·f_rot·t + φ_m)`, with `t` from frame
line 1. The spot reads at `τ` the edge cut at `t′`, so the line arrives
`t′ − τ` early: the error is `−(t′ − τ)`. With `n(τ)` counted from the
run's first frame line 1, `φ_k = φ_m − 90°`. The independent check
(Verification) confirms the sign on RF.

**§4.19.1 as implemented (declared).** The standard gives each limit "at 30
Hz roll-off with 12 dB/octave" at two radii. ld-creator reads it as follows
(decision D6b):

- A component of p-p `A_i` at `f_i` counts as `A_i·w(f_i)`, with `w = 1` up
  to the corner and `(corner/f)²` above.
- The deterministic components add linearly:
  - the eccentricity at the rotation rate `v/(2πr)`;
  - each rotation harmonic, `|A_k(r)|` at `k·v/(2πr)`;
  - the sinusoid.
- The wander counts as `2√2` times its weighted rms,
  `√(Σ (a_i·w(f_i))²/2)`. That is the p-p of a sinusoid with the same rms,
  and adds to the rest.
- The speed offset and the drift are speed, not time-base error (§4.7).
  They are bounded by their ranges and not counted.
- Between 55 and 145 mm both the limit and the corner (CLV: 30 Hz to
  10 Hz) are interpolated linearly in radius, and held beyond.
- The total is checked at the run's first and last radius and at every
  millimetre between. `|A_k(r)|` changes direction where `A_k(r)` crosses
  zero, so the ends alone could miss the largest total.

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

### Playback events

Without `playback`, the spot reads the run's frames once, forward, from
the start of the first. With it, the player starts on a given field and
jumps between tracks: still and step frames, slow, fast and reverse play,
and the unintended jumps of a player that skips or sticks (register
`S10.playback`; [playback-events plan](../playback-events-plan.md), D1–D4).

**Start.** The spot starts at recording time

```
t₀ = F·T_frame + (f − 1)·T_field + Δt
```

for input frame `F` (counted from `input.first_frame`), field `f` (1 or 2)
and a further `Δt` (`start_offset_us`, less than a field) for a start at any
disc angle. The playback lasts `field_count` fields; that is the RF's
length. Its fields are counted from the playback's start, so a commanded
jump at field `N` is at playback time

```
τ_N = N·T_field − Δt
```

where `T_field = 1/(2·fr)` is formed from the exact frame rate.

**Jumps.** A jump of `n` tracks (outward positive) moves the spot to the
same disc angle `n` revolutions away, instantaneously (D4). The playback is
then a set of forward reads, the segments: segment `k` covers playback
times `[τ_k, τ_{k+1})` and reads recording time `τ + Δ_k`, with `Δ_0 = t₀`.
At a jump at `τ`:

- **CAV.** A revolution is a frame, so `Δ ← Δ + n/fr`, exact.
- **CLV.** The spiral's radius grows by one pitch per revolution, so the
  spot lands where it is `n·p` further out:
  `t′ = π((r(t) + n·p)² − r₀²)/(p·v)` with `t = τ + Δ`, and `Δ ← t′ − τ`
  (`CuttingTrajectory::NeighbourTime`).

A **commanded** jump is placed at the start of field `N` of the playback,
inside its field blanking (BBC RD 1986/01 §1.1): these are the modes of
play, and the validator refuses them on CLV, which IEC 60857 and IEC 60856
say does not allow still pictures (D3). An **unintended** jump gives its
playback time in seconds, at any instant, on either format. Either may
repeat, every `every_fields` fields or every `every_s` seconds. Jumps at
the same instant are applied in the order listed, as one splice whose
track count is their sum. Jumps at or before the start, or at or after the
end, are ignored, and the validator refuses them.

Examples, with `T_frame` a revolution on CAV:

| Play | Jumps |
|------|-------|
| Still frame | back 1 track at field 2, repeated every 2 fields |
| Step forward | none: one frame, then the next |
| Slow, ×½ | back 1 track every 4 fields |
| Fast, ×3 | on 2 tracks every 2 fields |
| Reverse, ×1 | back 2 tracks every 2 fields |
| Sticking | an unintended jump back 1 track, repeated every revolution |

**Trajectory.** Each segment is the trajectory of the sections above
(locked, or with eccentricity, time-base error and the rest) with its
offset: `x_s(τ) = x(t′(τ + Δ_k))` within the segment. The eccentricity and
the rotation harmonics, which are fixed to the disc, are evaluated at the
disc time `τ + Δ_k`, so the disc's rotation phase carries across a jump, as
it does on a player whose spindle keeps turning. The sinusoid, the wander
and the speed offset and drift are the spindle's, and run on playback
time `τ`. Within a segment the trajectory is strictly increasing, so
the Newton inverse applies unchanged. Over the whole playback the spot's
arc length steps at each jump, and two functions replace the inverse's
role:

- the first playback time at which the spot reads at or beyond an arc
  length (S11 renders a sample once the edges up to it have arrived); a
  jump over the arc length returns the instant just before the jump;
- the lowest arc length the spot reads at or after a playback time, which
  is the lowest of its own position and every later segment's start (S11
  keeps every edge from there on).

**Read intervals.** The schedule is known before the run, so S10 passes on
only the edges within the arc intervals the spot reads. Each segment's
span is widened by a revolution either side, for the neighbours the
crosstalk reads, and by the 2 mm the defect map is widened by; overlapping
intervals merge. S1–S9 still process every frame of the run, so a jump far
ahead costs their time over the frames between.

**What the validator checks** (besides the ranges in the YAML block below):

- every read lies within the run's frames;
- the edges held for reads back stay within their bound (S11 note,
  "Playback events");
- taps of S10 and later stages lie within the playback's frames, which are
  counted from the playback's start;
- `player_front_end.mtf_equaliser: inverse` is refused, because the
  diagnostic equaliser rebuilds the RF from the edges along one forward
  read.

The truths of a playback (the played fields and splices, the dropouts as
read, the played audio and EFM) are written beside the RF
([RF output](../../../docs/reference/rf-output.md#the-playback-truth)).

### Loss of tracking

Signal-loss plan Phase 1 ([plan](../signal-loss-and-artefacts-plan.md),
D1 and D2). Without the keys of this section a jump is instantaneous, as
above, and nothing below applies: the RF, taps and resolved project are
byte-identical to a run without them.

The spot can leave the track in three ways: a jump that takes time to
cross the tracks (`crossing_us`), the residual offset a jump lands with
(`residual_um`), and a span with the tracking loop open (`open_loop`). Each
moves the spot across the tracks by a cross-track offset `q(τ)`, measured
from the centre of the track the segment reads, positive outward, on top of
the static `tracking_offset_um` δ. S11 reads the tracks around `δ + q(τ)`
(S11 note, "Loss of tracking"). Between these spans `q = 0`.

**Crossing** (register `S10.crossing`, calibrated shape). A jump at `τ_a`
with `crossing_us` = T > 0 throws the spot across `n` tracks. The VP415
opens the radial loop and drives the mirror with a course pulse (VP415
service guide, "Radial"); no source gives the path. The captures' jumps
give it (signal-loss plan Task 2.1; findings,
["Capture artefacts"](../ld-decode-findings.md#capture-artefacts)): over
2 024 crossings of 5–60 tracks, the crossing rate over the first third is
0.99 of the middle third's and over the last third 0.78 of it. The spot
reaches its crossing speed at once and brakes more slowly. The model's
cross-track speed is a trapezoid, rising over the first a = 1 % of T,
holding, and falling to rest over the last b = 15 %, which reproduces
both ratios:

```
q(τ) = q_a + (q_b − q_a)·S((τ − τ_a)/T)
S(s) = v·s²/(2a)              for 0 ≤ s ≤ a
     = v·(s − a/2)            for a < s ≤ 1 − b
     = 1 − v·(1 − s)²/(2b)    for 1 − b < s ≤ 1
v    = 1/(1 − a/2 − b/2) = 1.087
q_b  = n·p + r
```

with `q_a` the offset at the jump (0, or where a settling under way has
got to), `p` the pitch and `r` the residual (`residual_um`). The peak speed
across the tracks is `v·(q_b − q_a)/T`. The captures' durations follow
T ≈ 1.278 ms + 59.5 µs·n (median 21 tracks in 2.43 ms; 10th and 90th
percentiles 6 tracks in 1.15 ms and 47 in 4.32 ms); `crossing_us` is the
project's to set, and this law is a guide to a realistic value. Until the spot lands at `τ_a + T` it
reads the old segment's track and its neighbours; at the landing the new
segment starts, with its offset found as for an instantaneous jump at that
instant, and `q` is then `r` from the new track. Jumps at the same instant
cross once: the tracks are summed, and the last jump's `crossing_us` and
`residual_um` apply.

Bounds: a commanded jump of one track crosses within the field blanking,
which the validator checks: 20H + 1.5 µs = 1272.6 µs on NTSC,
25H + 12 µs = 1612 µs on PAL (ITU-R BT.1700 Table 2 item j). A commanded
jump of more tracks may take longer, as the captures' do: their crossings
of 5 tracks and more come a field or a frame apart in about half the gaps
and outlast the blanking. An unintended jump may take up to 100 ms. `|r|` is at most half the pitch, or the servo would capture the
neighbour.

**Settling** (register `S10.tracking_servo`; Isailović 1985 §3.7.3; the
captures do not resolve it, as the envelope recovers within the survey's
1 ms). The
tracking mirror is close to a second-order system, ζ ≈ 0.35 and
ω_n ≈ 250 rad/s. From a residual `r` at rest at `τ_a`:

```
q(τ) = r·e^(−ζω_n·t)·(cos ω_d·t + ζ/√(1 − ζ²)·sin ω_d·t),   t = τ − τ_a
ω_d  = ω_n·√(1 − ζ²)
```

Its first overshoot, at `t = π/ω_d`, is `−r·e^(−πζ/√(1 − ζ²))`: −0.31·r at
the defaults. The settling ends when the envelope `|r|·e^(−ζω_n·t)/√(1 − ζ²)`
reaches 0.1 nm (`kSettledOffsetM`), after `ln(|r|/(0.1 nm·√(1 − ζ²)))/(ζω_n)`:
80 ms from 0.1 µm at the defaults. An event before then starts from the
offset the settling has reached, and ends it. The keys bound ζ to
0.05–0.95 and ω_n to 10–10000 rad/s.

**Open loop** (register `S10.open_loop`, derived; D2). From `time_s` for
`duration_ms` the tracking loop is open, and the spot holds its distance
from the spindle axis while the disc turns under it. The track under a
spot fixed at radius R (with the eccentricity `e` and its phase φ_e, the
track's centre `e` from the axis) has radius

```
R(t′) = e·cos α + √(r(t′)² − e²·sin² α),   α = 2π·(n(t′) + φ_e)
```

with `r(t′)` and `n(t′)` the S8 radius and turns at the recording time
read. So

```
q(τ) = q_a + R(t′_a) − R(t′(τ))
```

The spiral alone moves the tracks outward under the spot by one pitch per
revolution: `q` falls by `p` each turn, inward. The eccentricity adds a
swing of `2e` each turn, which crosses many tracks at the §4.18.1 limit
(160 µm). At the end the loop closes on the nearest track,
`m = round(q/p)`: a new segment starts there, `m` revolutions away, with a
settling from `q − m·p`. The open loop needs no new parameter.

The spot's offset is resolved, span by span, into the schedule's tracking
spans: `crossing`, `settling`, `open_loop` and, below, `focus`. The readout
(S11) and the truths read them from there.

### Start-up

Register `S10.start_up` (D3 and D4; model choice). `start_up` begins the
playback as a player starts (VP415 service guide, "Start-up sequence"):
focus is found, the turntable runs up to speed, then the radial loop
closes. Before then the spot is out of focus, off track and at the wrong
speed.

**Focus path** (model choice: the captures' carrier rises over 0.054 /
0.92 / 8 s, 10th / 50th / 90th percentile, but with the speed, so focus
acquisition cannot be told apart from the run-up). The disc turns at `s₀ = speed_fraction` of nominal while
the focus servo pulls in from `focus_start_um` = z₀ to the static focus
error, at `focus_rate_um_per_ms` = ż:

```
Δz(τ) = z₀ − sgn(z₀)·ż·τ,   0 ≤ τ < T_h = |z₀|/ż
```

The cross-track offset is held at 0, so the spot reads the base track and
its neighbours while it is defocused (a model choice: the VP415 sequence
closes the radial loop only after the run-up). Where `|f + Δz|` (f the
static `focus_error_um`) is beyond S11's focus limit, the readout has no
signal (S11 note, "Loss of tracking"); the truth names that span. With
z₀ = 0 there is no focus path.

**Run-up** (calibrated shape). The spindle then accelerates to nominal
over `run_up_ms` = T_r. The VP415 runs the turntable up in three regimes
(acceleration at minimum duty, frequency control from 1500 rpm, then
phase lock: VP415 service guide, "Motor control: three regimes"); no
source gives the speed against time. The captures' starts give it
(Task 2.1): over 78 run-ups, normalised to the time from 0.1 to 0.9 of
nominal, 0.25, 0.5 and 0.75 of nominal fall at 0.165, 0.462 and 0.773 of
it, and 0.9 → 0.99 takes another 0.154 of it. Constant acceleration for
the first k = 0.85 of T_r, then constant deceleration into nominal with
zero slope at the end, fits these marks:

```
s(d) = s₀                              for d ≤ T_h
     = s₀ + (1 − s₀)·f(x)              for x = (d − T_h)/T_r in (0, 1]
     = 1                               beyond
f(x) = c·x                             for x ≤ k
     = 1 − c·(1 − x)²/(2(1 − k))       for x > k,    c = 2/(1 + k)
```

over the time `d` from the playback's start. The recording time read is
its integral, `t′(τ) = t₀ + W(τ)`, with R(x) = ∫₀ˣ f and L = 1 − R(1) =
0.4635:

```
W(d) = s₀·d                                       for d ≤ T_h
     = s₀·d + (1 − s₀)·T_r·R(x)                   during the run-up
     = d − (1 − s₀)·(T_h + L·T_r)                 beyond
```

From 0.1 to 0.9 of nominal takes 0.74·T_r for s₀ near 0. The captures take
1.34 / 5.59 / 9.15 s for it (10th / 50th / 90th percentile), so T_r of
about 1.8 / 7.6 / 12.4 s; their speed starts at about 0.007 of nominal
(median), below the 0.05 the key allows. Their overshoot past nominal,
0.1 / 1 / 6 %, is not modelled.

So the carrier, the audio subcarriers and the EFM are all read at `s(d)`
times their recorded frequencies. The time-base terms that are fixed to
the disc (the eccentricity, the rotation harmonics) follow `t′`, and those
of the spindle (the sinusoid, the wander, the speed offset) follow `τ`, as
in a segment at nominal speed. The tracking loop is open throughout the
focus path and run-up, so `q` drifts as for an open loop, more slowly at
first: over the hold and run-up the disc turns
`fr·(s₀·T_h + (s₀ + (1 − s₀)·(1 − L))·T_r)` revolutions. At its end the loop closes on the nearest track and settles,
as above.

Bounds: `speed_fraction` 0.05–0.99; `run_up_ms` 1–20000; `focus_start_um`
±100; `focus_rate_um_per_ms` 0.001–100; the static focus error within the
focus limit, where the path ends. The start-up comes first; every other
event must start after it.

**What the validator checks** for these keys, besides their ranges:

- they need `disc_replicator.pit_width_um` and
  `optical_readout.adjacent_tracks: recorded`, so that the readout reads
  the tracks the spot crosses;
- a commanded crossing of one track is no longer than the field blanking,
  and a residual no more than half the pitch;
- each event (a jump with its crossing, an open loop, the start-up) ends
  before the playback does and before the next starts;
- with a focus path, the static focus error lies within S11's focus limit;
- every read, including where an open loop or the start-up closes the loop,
  lies within the run's frames (as above).

## Parameters

| Register row | Value |
|--------------|-------|
| `S10.lock` | playback time = recording time (ideal) |
| `S10.player_model` | nominal spindle speed, no tangential correction (declared) |
| `S10.eccentricity` | 0 (ideal); ≤ 80 µm (§4.18.1) and within §4.19.1 |
| `S10.eccentricity_phase` | 0 |
| `S10.time_base_error` | 0 µs p-p at 30 Hz, phase 0 (ideal) |
| `S10.rotation_harmonics` | none (ideal); measured per player (Task 4.4 profiles) |
| `S10.wander` | 0 ns rms (ideal); 0.5–30 Hz, α = 2, 64 lines |
| `S10.speed_offset` | 0 ppm, 0 ppm/s (ideal) |
| `S10.time_base_error_limit` | §4.19.1 table; weighting and interpolation declared |
| `S10.time_base_weighting` | D6b: deterministic components add, the wander as 2√2 × its weighted rms; speed not counted (declared) |
| `S10.focus_error` | 0 (ideal); within §11.3.2 |
| `S10.tilt` | 0 radial, 0 tangential (ideal); total ≤ 10 mrad (§11.3.1) |
| `S10.tracking_offset` | 0 (ideal); no IEC limit (declared range: half the pitch) |
| `S10.playback` | none: one forward read of the run (ideal) |
| `S10.crossing` | 0 µs, 0 µm (ideal: an instantaneous jump onto the track centre); with a crossing, the measured trapezoid (1 % accelerating, 15 % braking); a commanded one-track crossing within the field blanking (BT.1700) |
| `S10.open_loop` | none (ideal); the drift derived from S8 and the eccentricity |
| `S10.tracking_servo` | ζ = 0.35, ω_n = 250 rad/s (Isailović 1985 §3.7.3) |
| `S10.start_up` | none (ideal); with it, the measured run-up shape (k = 0.85) over a keyed duration, and a declared focus path |
| `S10.radial_deviation_limit` | 160 µm per revolution (§4.18.1) |
| `S10.adjacent_track_shift_limit` | ±25 ns (§4.19.2, CAV) |

## Assumptions and approximations

- Radial tracking is perfect apart from the static `tracking_offset_um`
  and the loss of tracking above, and there is no tangential correction
  (above). The servo's noise while on track is not modelled.
- The eccentric arc offset is exact for a circular track. Over one
  revolution the spiral's radius changes by one pitch (1.7 µm in 55 mm, or
  3·10⁻⁵), which `r(t)` follows.
- The eccentricity's phase is fixed to the disc, as `n(t)` is. In CAV,
  consecutive tracks have the same phase, so §4.19.2's adjacent-track shift
  is zero: `x_s` is continuous.
- Focus and tilt are static over the run.
- Without `crossing_us` a track jump is instantaneous: the spot leaves one
  track and reads the same disc angle on the other. With it, the crossing's
  path is the trapezoid measured on the captures' jumps (whose players
  are mostly not recorded), and the settling the second-order response of
  Isailović §3.7.3, not a measured player's.
- An open loop holds the spot's distance from the spindle exactly. A real
  mirror drifts and the spot wobbles with the disc's vertical deviation;
  neither is modelled.
- The start-up's run-up shape is measured on the captures' starts, and its
  duration is keyed; overshoot past nominal is not modelled. The focus
  path is a declared shape; no source or capture gives a player's. The cross-track offset is held at
  0 while focus is found. The spindle's own time-base terms run on
  playback time through the run-up, as at nominal speed.
- The rotation harmonics' phases are fixed to the disc angle `n(τ)` of the
  playback time, not of `t′`. The two differ by at most the time-base
  error times the rotation rate, 50 µs × 30 Hz = 1.5·10⁻³ turns, so `t′`
  stays explicit in τ.
- The wander is a sum of 64 lines, so it is periodic only over the least
  common period of its frequencies, far beyond a disc side. Within a
  40-frame excerpt it reads as a continuous density (above).
- Where the CAV fixed-rate part and R9 come from (the disc's cutting or
  the player's spindle) is not settled
  ([metrics](../ntsc-round-trip-metrics.md#the-time-base-spectrum-hld-open-points-plan-task-41)).
  The model places them in playback, which reads the same either way.

## Input/output contract

- **In:** D6. **Out:** D7 — D6 plus the spot trajectory `x_s(τ)`, and the
  focus error, tilt and tracking offset for S11.

## Project YAML block

`playback_mechanics` (all keys optional; the defaults are the ideal player):

| Key | Type | Default | Range | IEC tolerance |
|-----|------|---------|-------|---------------|
| `eccentricity_um` | float | 0 | 0–200 | §4.18.1 and §4.19.1 (above) |
| `eccentricity_phase_deg` | float | 0 | −360–360 | — |
| `focus_error_um` | float | 0 | −10–10 | §11.3.2 |
| `radial_tilt_mrad` | float | 0 | −50–50 | §11.3.1 (total) |
| `tangential_tilt_mrad` | float | 0 | −50–50 | §11.3.1 (total) |
| `tracking_offset_um` | float | 0 | at most half the pitch (−2.5–2.5); needs `disc_replicator.pit_width_um` | — |
| `time_base.sinusoid.us_pp` | float | 0 | 0–50 (`A`) | with the rest, §4.19.1 |
| `time_base.sinusoid.hz` | float | 30 | 0.1–2000 (`f_w`) | — |
| `time_base.sinusoid.phase_deg` | float | 0 | −360–360 (`φ_w`) | — |
| `time_base.rotation_harmonics` | list of maps | empty | at most 10, distinct orders | with the rest, §4.19.1 |
| `time_base.rotation_harmonics[].order` | int | required | 1–10 (`k`) | — |
| `time_base.rotation_harmonics[].us_pp` | float | required | 0–50 (`A_k` at 55 mm) | — |
| `time_base.rotation_harmonics[].us_pp_per_mm` | float | 0 | −1–1 (`s_k`); `\|A_k(r)\|` ≤ 50 over the run | — |
| `time_base.rotation_harmonics[].phase_deg` | float | 0 | −360–360 (`φ_k`) | — |
| `time_base.wander.ns_rms` | float | 0 | 0–5000 (`σ`) | with the rest, §4.19.1 |
| `time_base.wander.low_hz` | float | 0.5 | 0.1–1000, below `high_hz` (`f_lo`) | — |
| `time_base.wander.high_hz` | float | 30 | 0.2–2000 (`f_hi`) | — |
| `time_base.wander.slope` | float | 2 | 0–4 (`α`) | — |
| `time_base.wander.seed` | int | 0 | any | — |
| `time_base.speed_offset_ppm` | float | 0 | −100–100 (`ε`) | — |
| `time_base.speed_drift_ppm_per_s` | float | 0 | −10–10 (`d`); `\|ε\| + \|d\|·T` ≤ 100 ppm over the run | — |
| `playback.start_frame` | int | 0 | 0 or more; every read within the run | — |
| `playback.start_field` | int | 1 | 1 or 2 | — |
| `playback.start_offset_us` | float | 0 | 0 to below a field period | — |
| `playback.field_count` | int | required | 1 or more | — |
| `playback.jumps` | list of maps | empty | see below | — |
| `playback.jumps[].kind` | string | required | `commanded` (CAV only), `unintended` | — |
| `playback.jumps[].field` | int | required for `commanded` | after the start, before the end | — |
| `playback.jumps[].time_s` | float | required for `unintended` | after the start, before the end | — |
| `playback.jumps[].tracks` | int | required | any; outward positive | — |
| `playback.jumps[].repeat` | int | 0 | 0 or more; every repeat before the end | — |
| `playback.jumps[].every_fields` | int | required when a `commanded` jump repeats | 1 or more | — |
| `playback.jumps[].every_s` | float | required when an `unintended` jump repeats | more than 0 | — |
| `playback.jumps[].crossing_us` | float | 0 | 0–100000; a `commanded` one-track jump's within the field blanking | — |
| `playback.jumps[].residual_um` | float | 0 | −1–1, and at most half the pitch | — |
| `playback.open_loop` | list of maps | empty | each within the playback, none overlapping another event | — |
| `playback.open_loop[].time_s` | float | required | after the start | — |
| `playback.open_loop[].duration_ms` | float | required | 0.001–10000 | — |
| `playback.start_up.speed_fraction` | float | required | 0.05–0.99 | — |
| `playback.start_up.focus_start_um` | float | 0 | −100–100 | — |
| `playback.start_up.focus_rate_um_per_ms` | float | required when `focus_start_um` is not 0 | 0.001–100 | — |
| `playback.start_up.run_up_ms` | float | required | 1–20000 | — |
| `playback.tracking_servo.damping` | float | 0.35 | 0.05–0.95 (ζ) | — |
| `playback.tracking_servo.natural_frequency_rad_s` | float | 250 | 10–10000 (ω_n) | — |

`crossing_us`, `residual_um`, `open_loop` and `start_up` need
`disc_replicator.pit_width_um` and `optical_readout.adjacent_tracks:
recorded`. Without any of them the resolved project writes none of the
loss-of-tracking keys, `tracking_servo` included.

A `commanded` jump takes `field` and `every_fields`, and an `unintended`
one `time_s` and `every_s`; the keys of the other kind are refused.

The ranges keep `x_s` strictly increasing:
- the sinusoid's rate modulation is at most `π·2000 Hz·50 µs` = 0.31;
- `e/r` is at most 0.5 %.

With the spectrum the validator also checks the sum of the terms' rate
modulations, which must stay below 0.5:
- the sinusoid, `π·f_w·A`;
- each harmonic, `π·k·f_rot·|A_k(r)|`;
- the wander, `Σ 2π·f_i·a_i`;
- `e/r`;
- `|ε| + |d|·T`.

Each component that is set needs its key in `allow_out_of_tolerance` when the
§4.19.1 total is over the limit: `playback_mechanics.time_base.sinusoid.us_pp`,
`playback_mechanics.time_base.rotation_harmonics` or
`playback_mechanics.time_base.wander`.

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

Time-base spectrum (`TimeBaseSpectrumTest`, same file):

- With every key at its default, or a harmonic of zero amplitude and
  slope, the trajectory is the locked one, exactly. The sinusoid alone is
  the former formula bit for bit.
- A rotation harmonic follows the disc angle `n(τ)` on CAV and CLV. Its
  swing at 120 mm is `A_k + s_k·65 mm`, and on CLV, with `A_1 = s_1·55 mm`,
  it is `s_1·r` (R9).
- The wander's lines:
  - each lies in its own log-f bin;
  - they hold `σ` exactly, and their power per octave falls as the slope
    sets (a factor of 2 per octave for α = 2);
  - they depend only on their configuration, and another seed draws other
    lines.
- The trajectory's wander is the sum of its lines, with an rms within
  20 % of `σ` over 20 s.
- The speed offset and drift give `ε·τ + d·τ²/2`, and `dt′/dτ` is
  `1 + ε + d·τ`.
- With every component at once, on CAV and CLV and on both standards,
  `SpeedAt` is the derivative of `ArcLengthAt` within 10⁻⁷. The inverse
  returns τ within 10⁻¹⁵ s. It still does at the largest permitted
  amplitudes (sinusoid 50 µs at 2 kHz, 10th harmonic 50 µs, wander 5 µs
  rms to 2 kHz, 100 ppm).
- The stage's watermark is the same whatever the block size.

Validator (`TimeBaseSpectrumValidationTest`,
`tests/unit/test_project_validator.cpp`):
- harmonics count at their weight `(corner/(k·f_rot))²` and add to the
  eccentricity;
- a harmonic linear in radius is checked where it is largest;
- the wander counts as `2√2` × its weighted rms;
- the per-key ranges, the speed bound over the run and the summed rate
  modulation;
- PAL's limit applies on PAL.

**Independent check.** `scripts/verify_stages.py` runs one frame at CAV 55 mm with
e = 51.7 µm and compares the `playback_mechanics` (D7) tap with the
`recording_limiter` (D4) tap. The ratio Δt/Δτ − 1 of successive pit starts,
fitted with a sinusoid at the rotation rate, has amplitude 9.3999·10⁻⁴,
against the derived `e/r` = 9.4000·10⁻⁴: 7.61 kHz at blanking, 0.63 IRE.
The playback time error swings by 9.984 µs p-p, against 9.984 µs derived.

**Independent check of the spectrum.** `scripts/verify_stages.py` runs one
frame at CAV 55 mm on each standard with the following time base:
- three rotation harmonics: 3.8 µs p-p at 60°, 0.25 µs + 0.009 µs/mm at
  −40°, and 0.4 µs at 10°;
- 200 ns rms of wander (seed 3);
- 5 ppm of speed offset and 0.5 ppm/s of drift.

**Timing.** Each D7 edge is matched to its D4 edge by arc length (D5). For
every edge (567 036 on NTSC, 586 752 on PAL), t − τ is compared with the
note's t′(τ) − τ, recomputed in NumPy with the wander's lines drawn by the
same SplitMix64 rule. The worst difference is 3.5·10⁻¹⁷ s on both
standards.

**From the RF.** `line_lock.py` measures the line timing, the wander's and
the speed's predicted parts are added back, and `timebase_spectrum.py`
fits the harmonics from frame line 1. All three orders come back at their
amplitude (3 decimals) and at the phase φ_m − 90° = φ_k to 0.1°, on both
standards.

Tracking offset (`tests/unit/test_adjacent_tracks.cpp`): the offset lowers
the transfer, equally either way across a symmetric spot. Independently,
`scripts/verify_stages.py` reads one frame at CAV 55 mm with 0.8 µm, 45°
pits and a 0.1 µm offset and compares the fundamental and 3rd harmonic with
`rf_analysis.readout_transfer_pit` at that offset: within 2·10⁻⁸; the
blanking fundamental falls from 0.10290 on the track to 0.10070.

### Playback-event checks

Unit tests (`tests/unit/test_playback_schedule.cpp`):

- A still frame reads the same recording interval in each segment, to
  10⁻¹⁵ s; commanded jumps fall at their fields' starts to 10⁻¹⁵ s, and
  `start_offset_us` moves them.
- A CAV jump of `n` tracks changes `TurnsAt` by exactly `n` and the radius
  by `n` pitches; a CLV jump changes them by `n` (10⁻⁹) and `n` pitches
  (10⁻¹⁵ m).
- Jumps at one instant make one splice, in list order; jumps outside the
  playback are ignored.
- The read intervals merge and are widened by a revolution; a reverse play
  holds the frames it reads back, a forward read two revolutions.
- The scheduled trajectory is each segment's locked trajectory at its
  offset; with one segment it equals the trajectory without a schedule;
  its first-reach inverse and lowest-arc function behave as above.

Runs (Task 1.3 of the [plan](../playback-events-plan.md)):

- With a `playback` of the whole run and no jumps, and with a jump of 0
  tracks at a field's blanking, the RF is byte-identical to the run
  without `playback` (NTSC CAV, PAL CLV, NTSC phase-pit readout with
  crosstalk).
- A PAL still frame of one revolution read twice gives two spans of
  photocurrent equal to 2.1·10⁻¹⁰ (linear readout), 2.7·10⁻¹⁰ (phase-pit
  with crosstalk) and 2.8·10⁻¹⁰ (with surface noise). Not 0: the segments'
  arc lengths differ by about 10⁻¹⁶ m of rounding, times the edge response's
  slope of about 10⁶ per metre.

`scripts/verify_stages.py` (`playback_checks.py`, sharing no code with
ld-creator) runs a CAV disc with commanded and unintended jumps and a CLV
disc with unintended ones, and checks:

- the truth's segment offsets against the geometry: CAV exact, CLV within
  1.4·10⁻¹³ s;
- the RF carrier's phase against the S5 phase at the recording time the
  truth names, sample by sample: coherence 0.96–1.000 in every segment
  (lowest on the colour bars, where the MTF passes the FM sidebands
  unequally, the same on a forward read), the same mean in every segment
  within 3·10⁻⁵ rad, and 0.01–0.06 with the previous segment's offset in
  its place;
- the splices' frames, fields and lines, from the segments.

Its audio and EFM section (`audio_efm_checks.py`) runs the EFM data disc
with a playback on each standard: a still frame in the first data, a step
on a track, and an unintended jump that lands in the gap in the stream
(PAL) or reads out of it into the second data (NTSC). It places the input
`.efm` and its index by the E1 timing contract (`efm_measure.read_truth`)
and checks:

- each segment's channel bits against the geometry's offsets: exact;
- the played t-values, segment by segment, against the input's runs that
  lie wholly within those bits: all equal, on NTSC (129 620 t-values) and
  PAL (182 030, with no t-values in the segment within the gap).

Unit tests (`tests/unit/test_playback_truth.cpp`): a PAL still frame reads
one frame's 172 872 channel bits three times and writes the same t-values
each time; a forward jump of one track leaves out the frame's bits it
skips and the runs it cuts; a gap writes no t-values.

### Loss-of-tracking and start-up checks

Unit tests (`tests/unit/test_tracking_spans.cpp`):

- Without loss of tracking the schedule has no tracking spans.
- A crossing starts and ends on its tracks, passes the midpoint at half
  its duration and reaches S(¼) = ⅛; jumps at one instant take the last
  crossing.
- The settling span's overshoot equals the closed form, and it ends when
  the envelope reaches 0.1 nm; a following event cuts it short.
- An open loop on a CAV disc moves the residual at −p·f_r·t and closes on
  round(q/p), here −2 tracks with a residual of −0.25 p; with eccentricity,
  the residual over one revolution follows R = e cos α +
  √(r² − e² sin² α).
- The start-up warp is continuous with its inverse; the focus path, run-up
  and closing of the loop (on track −1) fall where the closed forms put
  them; a start-up in focus has no focus span.

`tests/unit/test_tracking_readout.cpp`: the node grid and focus limit;
identical nodes reproduce the static read; the blend lies between the
narrow and wide kernels and is the same on 1 and 4 threads, for both
readout models.

`tests/unit/test_playback_truth.cpp`: the disturbance kinds and their
sample spans in order (focus, no_signal, run_up, open_loop, settling); the
no-signal dropouts; the `on_track` flags across a crossing; the
`loop_closed` splice. `tests/unit/test_project_validator.cpp`: each
validation rule above.

`scripts/verify_stages.py` (`playback_checks.py`, sharing no code with
ld-creator):

- Run-up: the carrier phase of a start-up with s₀ = 0.5 and a 10 ms ramp,
  read through the script's own integration of the measured run-up shape,
  has a coherence of 0.9999 against the S5 phase (0.008 read at nominal
  speed), and the carrier frequency in 200 µs windows is within 2.0·10⁻⁷ of
  the predicted one (PAL: 0.9995, 0.013 and 4.1·10⁻⁷; 2026-12-12).
- The readout checks of the [S11 note](s11-optical-readout.md#loss-of-tracking).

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
- **Time-base spectrum.** `DiscTimeAt` sums the sinusoid, the rotation
  harmonics (at `CuttingTrajectory::TurnsAt` and `RadiusAt` of τ), the
  wander's lines and the speed terms. `DiscTimeRateAt` is their
  derivative. A component that is not set adds no term, so the sinusoid
  alone computes exactly what it did before the spectrum.
  - `WanderLines` (`time_base_spectrum.h`) draws the lines once, at
    construction.
  - The validator recomputes the lines for its §4.19.1 total and its
    rate bound.
  - Each RF sample evaluates every line: 64 portable sines more per sample
    when the wander is set.
- **Choice of trajectory.** `MakeSpotTrajectory` chooses the locked
  trajectory when there is no timing error, so the ideal disc's RF is
  byte-identical to before.
- **Playback events.** `PlaybackSchedule`
  (`playback_mechanics/playback_schedule.h`) resolves the start and the
  jumps into segments, with their offsets, read intervals and the
  recording time held for reads back. `ScheduledSpotTrajectory` holds one
  trajectory per segment, made by `MakeSpotTrajectory` with the segment's
  offset, and finds the segment by binary search. A schedule of one
  segment from recording time 0 gives the same trajectory as no schedule,
  and a jump of 0 tracks gives the same RF, byte for byte.
- **Watermark.** Both stages pass on the D6 arc-length watermark beside the
  playback time (`ScanBlock.complete_until_m`); after a jump the time no
  longer orders the edges, and S11 waits on the arc length.
- **Loss of tracking.** `PlaybackSchedule` builds the tracking spans
  (`TrackingSpan`: focus, open loop, crossing, settling) with the segments,
  and gives the state at any playback time (`TrackingStateAt`) and the
  range of offsets the spans reach, which sizes S11's nodes. A start-up
  segment carries its speed profile; `PlaybackSegment::DiscTimeAt` gives
  `t′` and `PlaybackTimeAt` its inverse (Newton's method on the warped part),
  and `WarpedSpotTrajectory` evaluates the segment's trajectory at the
  warped time. A segment at nominal speed computes exactly `τ + Δ`, so a
  run without the keys is unchanged. The open loop's range of `q` is found
  by sampling it 256 times a revolution.

## Diagnostic tap

`playback_mechanics`: D7, the edges the spot reads, as binary records
(`float64` playback time, `float64` arc length, `int8` polarity) with a
descriptor. The playback time of each edge is the trajectory's inverse at
its arc length, so its difference from the edge's D4 time is the time-base
error there. Frames are selected by playback time.

## Open items

- Time-base error at harmonics of the rotation rate: implemented as the
  time-base spectrum, with the captures' values in the
  [metrics](../ntsc-round-trip-metrics.md#the-time-base-spectrum-hld-open-points-plan-task-41).
  What remains open:
  - Where the speed error at the rotation rate (R9, and the CAV
    fixed-rate part) comes from: the disc's cutting or the player's
    spindle. The next candidate is the same CLV disc on a second player.
  - Why the 2nd harmonic rises with radius on CAV (PAL-R5): no geometric
    cause found.

  The approximate shape of a corrected player is also unsourced
  ([approximate figures](secondary-sources.md#approximate-figures-from-the-final-search)):
  - residuals of about 80 ns from sync and 5 ns from burst after an
    electronic TBC (US 4,468,709);
  - a 60 Hz line from the vertical interval (US 4,425,583);
  - before correction, 10 µs at 30 Hz for 100 µm of eccentricity, falling
    12 dB/oct above it; a tangential servo of 66–70 dB at 30 Hz and about
    1.6 kHz bandwidth (Bögels 1976, [secondary sources](secondary-sources.md#philips-papers-on-the-optical-video-disc-19741979)).
- Servo residuals while on track (radial tracking error and focus error
  that change over time) and a player with tangential correction, if a
  source gives their spectra. A static tracking offset is modelled; its
  typical size in a player is not sourced.
- The crossing's path and duration, the start-up's ramp and focus rate:
  model choices until a capture resolves a jump or a start-up
  (signal-loss plan Task 2.1).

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

**Time-base spectrum.** Unchanged in form:
- The rotation harmonics turn at PAL's rate (25 Hz on CAV, `v/(2πr)` on
  CLV).
- The §4.19.1 total weighs every component with PAL's corners.
- GGV1011's values are in the
  [PAL metrics](../pal-round-trip-metrics.md#the-time-base-spectrum-hld-open-points-plan-task-41):
  - a fixed-rate once-around part of 2.6 and 5.6 µs p-p (δ = 2.1 and
    4.4·10⁻⁴);
  - a 2nd harmonic of 0.50 → 0.88 and 0.93 → 1.47 µs p-p over 55–94 mm;
  - 24–39 ns rms of wander, with α 1.0–1.3.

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

As NTSC, except the default of `time_base.sinusoid.hz`: 25 on PAL (30 on
NTSC), the §4.19.1 corner at 55 mm of the run's standard (plan Task 2.6).
It matters only when `time_base.sinusoid.us_pp` is set. The ranges are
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
  The spectrum keys express all of it. The rise of the 2nd harmonic is
  seen on NTSC players too and has no geometric cause found
  ([PAL metrics](../pal-round-trip-metrics.md#the-time-base-spectrum-hld-open-points-plan-task-41)).
