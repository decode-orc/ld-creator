# Playback Mechanics

Step 16 of 20 · Player · previous: [Replication](replication.md) · next: [Optical readout](optical-readout.md)

## In real playback

The player spins the disc, and its servos keep the reading spot focused and on the track. Mechanical imperfections move the spot relative to the pits. A disc's track may not be centred on its hole, the disc may sit slightly tilted, and the focus is never perfect.

## What ld-creator does

This step decides which point of the track is under the reading spot at each moment of playback. It also passes the focus, tilt and tracking offset to the [optical readout](optical-readout.md).

At the ideal setting the player is locked to the disc: playback time equals recording time, and the spot follows the track exactly as it was cut (**Model choice**: the ideal player). With [playback events](#playback-events), each stretch read between jumps is offset in recording time by the jump.

The player model for the effects below has no tangential correction. The spindle turns at its nominal speed, which is how IEC 60857 §4.18 and §4.19 (IEC 60856 §4.18 and §4.19 on PAL) are measured, so the RF carries the disc's whole time-base error (**Model choice**: a real player phase-locks its motor to the replayed syncs and corrects the rest with a tangential mirror, BBC Research Report RD 1986/01 §3.2.1). A decoder's time-base correction has to remove it.

### Eccentricity and time-base error

If the track's centre is a distance *e* from the spindle axis, the track passes the spot faster on one side of the disc and slower on the other, once per revolution:

![An off-centre track, and the time error and carrier shift it gives over one revolution](images/eccentricity.svg)

- Every frequency in the RF, the carrier and the line rate alike, swings by ±*e*/*r*. At 55 mm and 51.7 µm that is ±0.094 %, ±7.6 kHz on the 8.1 MHz blanking carrier, or ±0.63 IRE at the 12 143 Hz/IRE of [FM modulation](fm-modulation.md#the-equations) (from the track-speed equation below). On PAL, at 55 mm and 51.8 µm, it is ±6.69 kHz on the 7.1 MHz blanking carrier, or ±5.85 mV at 800 kHz per 700 mV.
- The time at which each part of the track is read swings by \(2r\arcsin(e/r)/v\) peak to peak: 9.66 µs for 50 µm at 55 mm on an NTSC CAV disc, from the time-base equation below. A PAL CAV disc turns more slowly, at 25 rev/s (IEC 60856 §4.7.1), so the same 50 µm gives 11.57 µs.

A further **time-base error**, the `time_base` block, carries what real players show besides eccentricity (measured on captures including GGV1069 on the LD-V4300D, LD-V4400 and CLD-V2800):

- **Harmonics of the rotation rate**, each with an amplitude linear in radius. The once-around part that eccentricity does not give behaves as a spindle speed error at the rotation rate, of 1.7–6.7 × 10⁻⁴ on one player and none on another; the 2nd harmonic, 0.07–0.72 µs p-p, rises with radius on most CAV captures.
- **Servo wander**, a random-looking error below about 30 Hz whose density falls as \(f^{-\alpha}\), with α 0.7–3.3 (median 2.1) and 24–1400 ns rms on captures.
- **A speed offset and drift** of the spindle, −6.8 to +8 ppm on captures.
- **A sinusoid** at any frequency, for any other cause.

Which components a player has, and how large, is a **Model choice** taken from captures; no source gives a player's spectrum.

The total is checked against §4.19.1 of the run's standard. On NTSC, IEC 60857 §4.19.1 gives 10 µs peak to peak at 55 mm, and 4 µs (CAV) or 10 µs (CLV) at 145 mm, with a 12 dB per octave roll-off above 30 Hz (10 Hz at 145 mm on CLV). In CAV this limit is reached before the §4.18.1 radial-deviation limit of 160 µm per revolution: at 55 mm it allows *e* up to 51.78 µm, and at 145 mm up to 54.61 µm (from the time-base equation below), so 51.7 µm and 54.6 µm are the largest values to 0.1 µm that pass.

On PAL, IEC 60856 §4.19.1 gives 12 µs peak to peak at 55 mm, and 4.6 µs (CAV) or 12 µs (CLV) at 145 mm, with the roll-off above 25 Hz (9 Hz at 145 mm on CLV). These describe nearly the same eccentricity as NTSC's: 12 µs is 10 µs × 30/25. In CAV the limit allows *e* up to 51.84 µm at 55 mm and 52.39 µm at 145 mm, so 51.8 µm and 52.3 µm are the largest values to 0.1 µm that pass. The [project file reference](../reference/project-file.md#playback_mechanics) gives the exact rule.

### Focus error and tilt

The reading spot is focused through the 1.2 mm substrate. If the information plane is out of focus, or the disc is tilted against the optical axis, the spot spreads:

![The reading cone in focus, out of focus, and through a tilted disc](images/focus-and-tilt.svg)

- A **focus error** blurs the spot, lowering the readout's response a little, more at high spatial frequencies. IEC 60857 §11.3.2 and IEC 60856 §11.3.2 both allow ±1.3 µm at the inner radius (CAV) and ±2.5 µm at the outer, and ±1.3 µm on CLV.
- A **tilt** makes light cross the substrate at a slant, which gives the spot a comet-shaped aberration (coma). Tilt across the track (radial) and along it (tangential) are set separately. A tangential tilt makes the spot lopsided along the track, so it delays the RF slightly as well as blurring it. IEC 60857 §11.3.1 and IEC 60856 §11.3.1 allow a combined tilt of 10 mrad.

Both are static over a run. Focus changes during playback, the vertical deviation of §4.16, are followed by the player's focus servo and are not modelled (**Model choice**: the servo's residual is the static focus error). IEC 60856 §4.16.4 adds a maximum vertical velocity of 0.18 m/s on PAL, which for the same reason is not modelled. The focus and tilt limits (§11.3.1, §11.3.2) are the same on both standards. The [optical readout](optical-readout.md) page shows how much each one changes the response. A positive radial tilt tilts the disc normal outward.

### Tracking offset

The tracking servo keeps the spot on the track, but a real player holds it slightly off the centre. `tracking_offset_um` sets a static offset, positive outward. It moves the spot off its own pits, so the signal falls slightly (−0.19 dB at 0.1 µm with 0.8 µm pits, computed by the [optical readout](optical-readout.md) model; S11 note), and towards one neighbour and away from the other, which changes the [crosstalk](optical-readout.md#crosstalk).

Pits read as stripes span every track, so the offset needs [pit geometry](replication.md#pit-geometry). Neither IEC 60857 nor IEC 60856 sets a limit on it (Amendment 1 §12.1.4.5 of each bounds only the servo's noise during a measurement); the range is half the track pitch, 0.83 µm at 1.6667 µm (**Model choice**: beyond it the spot is nearer the next track than its own, and the servo would hold that one).

### Playback events

A player does not always read the disc once from start to end. It can hold a still frame, step, play slowly, fast or in reverse, and a player with a fault skips or sticks. Each of these is a **track jump**: the spot leaves its track and lands on another, the same disc angle some revolutions further in or out. The `playback` block sets where the spot starts and its jumps (**Model choice**: an explicit list of jumps, not named modes).

- **Start.** `start_frame` and `start_field` choose the disc field the spot starts on, and `start_offset_us` moves the start further along the track, for a start at any disc angle. `field_count` sets how many fields are played; that is the length of the RF.
- **Commanded jumps** are the jumps of the modes of play. Each is placed at the start of a field of the playback, inside the field blanking, as a player does (BBC Research Report RD 1986/01 §1.1). They are allowed on CAV only: IEC 60857 and IEC 60856 say CLV does not allow still pictures.
- **Unintended jumps** happen at any time, given in seconds, on CAV or CLV.
- Either kind can **repeat**, every so many fields or seconds.

On CAV a revolution is a frame, so a jump of *n* tracks moves the spot exactly *n* frames. On CLV the revolutions grow longer with radius, so a jump lands *n* track pitches further out at the same disc angle, which is not a whole number of frames.

| Play (CAV) | Jumps |
|------------|-------|
| Still frame | back 1 track at field 2, repeated every 2 fields |
| Slow, half speed | back 1 track every 4 fields |
| Fast, 3× | on 2 tracks every 2 fields |
| Reverse | back 2 tracks every 2 fields |
| A sticking player | an unintended jump back 1 track, repeated every revolution |

By default the jump itself is instantaneous: the spot crosses no tracks between and the servos do not settle (**Model choice**). A jump can instead take time to cross, below. The spindle keeps turning through a jump, so the eccentricity and the rotation harmonics, which are fixed to the disc, carry on at the disc's angle, and the sinusoid, the wander and the speed error, which are the spindle's, carry on in playback time.

A read back needs the pits already read, so ld-creator holds the cut pit edges of every stretch of disc that is read again. The project is refused if that would take more than 4 GB, about 8.5 s of recording on NTSC and 10.5 s on PAL (**Model choice**): a reverse play over 100 frames holds about 1.3 GB.

With a playback, ld-creator writes what was played beside the RF: the fields in playback order, each splice, the dropouts as read, and the audio and the EFM as played ([RF output](../reference/rf-output.md#the-playback-truth)).

### Loss of tracking and start-up

A real player does not always hold the spot on a track. During a jump it opens the tracking loop and throws the mirror across the tracks (Philips VP415 service guide); with the loop open the tracks drift past the spot; and when it starts, it finds focus and runs the turntable up to speed before it closes the loop (VP415 service guide, "Start-up sequence"). In each case the RF loses the picture for a while. ld-creator models all three, so a decoder can be judged on what it does when no field is there to read. None is on by default, and each needs [pit geometry](replication.md#pit-geometry) and the [recorded neighbouring tracks](optical-readout.md#crosstalk), so that the readout reads the tracks the spot passes:

![A crossing of two tracks and the carrier's envelope through it, the tracking servo's settling, and the spindle's speed through a start-up](images/loss-of-tracking.svg)

- **A crossing** (`crossing_us`). The spot moves across the tracks from the jump's instant: it reaches its crossing speed almost at once, holds it, and brakes over the last 15 % of the crossing, arriving at rest (**Calibrated**: no source gives the path, so it is measured on real players' jumps, which last about 1.28 ms plus 60 µs per track crossed). Each time it passes half a pitch the carrier dips, by about 12 dB with 0.8 µm pits, as the two tracks either side are read equally. A commanded jump of one track must cross within the field blanking: 1272.6 µs on NTSC, 1612 µs on PAL (ITU-R BT.1700); real players' jumps of many tracks take longer.
- **Settling** (`residual_um`, `tracking_servo`). A jump can land off the track's centre. The tracking servo then pulls the spot in as a damped spring, overshooting by about a third and settling over some tens of milliseconds (Isailović 1985 §3.7.3: damping 0.35, natural frequency 250 rad/s).
- **An open loop** (`open_loop`). The spot holds its distance from the spindle while the disc turns under it. The spiral carries the tracks outward past the spot, one pitch a revolution, and the eccentricity swings them in and out by twice its size each revolution, so at 50 µm the spot crosses about 60 tracks each way, every revolution (**Derived** from the spiral and the eccentricity, with no new setting). When the loop closes, the spot is held by the nearest track, and settles.
- **A start-up** (`start_up`). The disc starts turning at a fraction of its speed while the focus servo pulls the focus in, at a set rate, with the spot held over the first track. Then the turntable runs up to speed with the tracking loop open, accelerating evenly for 85 % of the run-up and then easing into its speed; then the loop closes. The VP415 gives the order and the motor's three regimes, but not the times or the curve, so the curve is measured on real players' starts (**Calibrated**), whose run-ups take about 2–12 s; the focus path is a **Model choice**. Throughout the run-up every frequency the disc carries is read slow: the carrier, the line rate, the audio carriers and the EFM, in proportion to the speed. While the focus error is beyond what the [optical readout](optical-readout.md#loss-of-tracking) renders (10 µm at the standard's pitch and aperture), the RF has no signal.

The [playback truth](../reference/rf-output.md#the-playback-truth) lists each of these spans, marks each field read on or off the track, and names the splice where the loop closes; a span with no signal is a dropout in the [dropout truth](../reference/rf-output.md#dropout-truth).

### The equations

**Where the spot is.** At playback time \(\tau\) the spot reads the point of the track that was cut at recording time \(t'\), shifted along the track by the eccentricity. The time-base error moves \(t'\) (**Model choice**, as above):

\[
t'(\tau) = \tau + \Delta + \frac{A}{2} \sin\bigl(2\pi\,(f_w \tau + \phi_w)\bigr)
+ \sum_k \frac{A_k(r)}{2} \sin\bigl(2\pi\,(k\,n(\tau + \Delta) + \phi_k)\bigr)
+ \sum_{i=1}^{64} a_i \sin\bigl(2\pi\,(f_i \tau + \theta_i)\bigr)
+ \varepsilon\,\tau + \frac{d}{2}\,\tau^2,
\qquad A_k(r) = A_k + s_k\,(r - 55\ \text{mm})
\]

with \(r\) the radius at \(\tau + \Delta\). \(\Delta\) is the recording-time offset of the stretch being read: 0 on a forward read, and changed at each [track jump](#playback-events) by the time the jump skips (CAV: whole revolutions; CLV: the time at which the spiral has grown by the tracks jumped). The wander's frequencies \(f_i\) are drawn one in each of 64 bands equal in log frequency between `low_hz` and `high_hz`, and its phases \(\theta_i\) uniformly, from `seed`; its amplitudes follow \(a_i^2 \propto f_i^{-\alpha}\,\Delta f_i\), scaled so that \(\sum a_i^2/2\) is `ns_rms` squared. Every term is explicit in \(\tau\), so the inverse is exact.

The spot stays at a fixed place in the player, on the track, at radius \(r\) from the track's centre. Seen from the disc, the spindle axis is a distance \(e\) from that centre, at the disc angle \(\psi\). The law of sines, in the triangle formed by the spindle axis, the track centre and the spot, gives the angle \(\gamma\) by which the point under the spot moves along the track, \(r \sin\gamma = e \sin\psi\). So the spot's arc length is (**Derived**: plane geometry)

\[
x_s(\tau) = x(t') + r(t') \arcsin\!\left(\frac{e}{r(t')} \sin\psi\right), \qquad \psi = 2\pi\,\bigl(n(t') + \phi_e\bigr)
\]

At the ideal setting, \(e = 0\) and \(A = 0\), this is \(x_s(\tau) = x(\tau + \Delta)\): on a forward read, playback time equals recording time.

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(x(t)\), \(r(t)\) | Arc length and radius of the cut spiral | — | [Disc cutting](disc-cutting.md#the-equations) |
| \(n(t)\) | Revolutions since the start, \((r(t) - r_0)/p\) | — | [Disc cutting](disc-cutting.md#the-equations) |
| \(e\) | Distance of the track's centre from the spindle axis, `eccentricity_um` | 0 | Model choice: the ideal; at most 80 µm, half the §4.18.1 radial deviation of 160 µm per revolution (IEC 60857, IEC 60856), and within §4.19.1 (below). Real players measured 17.6–69.5 µm, median 56.6 µm (10 CAV captures on eight players, including GGV1069 on the LD-V4300D, LD-V4400 and CLD-V2800) |
| \(\phi_e\) | Disc angle of the offset at \(t = 0\), in turns: `eccentricity_phase_deg`/360 | 0 | Model choice: any phase is valid; 0 reproduces the committed results ([register `S10.eccentricity_phase`](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/parameter-register.md){target="_blank"}) |
| \(A\) | Peak-to-peak sinusoidal time-base error, `time_base.sinusoid.us_pp` | 0 | Model choice: the ideal; within §4.19.1 (IEC 60857, IEC 60856) with the eccentricity (below) |
| \(f_w\) | Its frequency, `time_base.sinusoid.hz` | NTSC: 30 Hz. PAL: 25 Hz | Model choice: the §4.19.1 roll-off corner at 55 mm (IEC 60857, IEC 60856), where the limit is unweighted |
| \(\phi_w\) | Its phase in turns, `time_base.sinusoid.phase_deg`/360 | 0 | Model choice: any phase is valid; 0 reproduces the committed results ([register `S10.time_base_error`](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/parameter-register.md){target="_blank"}) |
| \(k, A_k, s_k, \phi_k\) | Harmonic order, its p-p amplitude at 55 mm, the amplitude's slope per mm, its phase in turns: `time_base.rotation_harmonics[]` `.order`, `.us_pp`, `.us_pp_per_mm`, `.phase_deg`/360 | none | Model choice: the ideal; per player from captures ([register `S10.rotation_harmonics`](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/parameter-register.md){target="_blank"}) |
| \(\alpha\) | The wander's slope, `time_base.wander.slope`, with its total `ns_rms` and band `low_hz`–`high_hz` | 0 ns rms; 2, 0.5–30 Hz | Model choice: the ideal; the band and slope as measured on captures |
| \(\varepsilon, d\) | Speed offset and drift, `time_base.speed_offset_ppm`, `.speed_drift_ppm_per_s` | 0 | Model choice: the ideal; \(\lvert\varepsilon\rvert + \lvert d\rvert\,T \le\) 100 ppm over a run of length \(T\) |

**The track speed.** The speed at which the track passes the spot is the derivative of \(x_s\) (**Derived**). With \(v = dx/dt\) the cut track speed, \(\dot r = dr/dt\), and \(q = (e/r)\sin\psi\):

\[
\frac{dx_s}{d\tau} = \frac{dt'}{d\tau}
\left(v + \dot r \arcsin q + \frac{r\,\dot q}{\sqrt{1 - q^2}}\right), \qquad
\dot q = -\frac{e\,\dot r}{r^2}\sin\psi + \frac{e}{r}\cos\psi \cdot \frac{v}{r}
\]

all evaluated at \(t'\). The disc turns at \(v/(2\pi r)\) revolutions per second. To first order in \(e/r\) the speed is \(v\,(1 + (e/r)\cos\psi)\), so every frequency in the RF swings by \(\pm e/r\) once per revolution. The factor \(dt'/d\tau\) is 1 plus each component's rate: \(\pi A f_w\) for the sinusoid, about \(\pi A_k k f_\text{rot}\) for a harmonic, \(2\pi a_i f_i\) for a wander line, and \(\varepsilon + d\tau\). The sum of the swings must stay below 0.5, so that the spot always moves forward (**Model choice**).

**The time-base error of the eccentricity.** The edge cut at \(t\) is read when \(x_s(\tau) = x(t)\), so it is read early or late by the arc offset divided by the speed. Over one revolution this swings by (**Derived**)

\[
\text{TBE}_\text{pp} = \frac{2 r \arcsin(e/r)}{v}
\]

which in CAV, with \(v = 2\pi f_r r\), is \(\arcsin(e/r)/(\pi f_r)\): 9.66 µs for 50 µm at 55 mm on NTSC (\(f_r\) = 30000/1001 Hz), 11.57 µs on PAL (\(f_r\) = 25 Hz).

**The §4.19.1 check.** IEC 60857 §4.19.1 (NTSC) and IEC 60856 §4.19.1 (PAL) state the limit at 55 mm and 145 mm, with a roll-off of 12 dB per octave above a corner frequency. ld-creator weights each component by \(W\) (the 12 dB per octave roll-off, as \((f_\text{c}/f)^2\)), adds the eccentricity's component, at the rotation rate \(f_\text{rot} = v/(2\pi r)\), to the sinusoid's and each harmonic's, and adds the wander as \(2\sqrt2\) times its weighted rms, a p-p reading of a random signal. The speed offset and drift are not counted: they are not a time-base error the standard measures. The total is checked at the run's first and last radius, and at every whole mm between when harmonics are set, since their amplitude changes with radius (**Model choice**: the standard gives the limit and roll-off, not how components combine; adding them is the conservative reading):

\[
\text{TBE}_\text{pp}\, W(f_\text{rot}) + A\, W(f_w) + \sum_k \lvert A_k(r)\rvert\, W(k f_\text{rot}) + 2\sqrt2\,\sqrt{\textstyle\sum_i \tfrac12 \bigl(a_i W(f_i)\bigr)^2} \le L(r), \qquad
W(f) = \begin{cases} 1 & f \le f_\text{c}(r) \\ \bigl(f_\text{c}(r)/f\bigr)^2 & f > f_\text{c}(r) \end{cases}
\]

The limit \(L\) and the corner \(f_\text{c}\) are interpolated linearly in radius between 55 and 145 mm and held beyond them. In CAV this limit binds before §4.18.1: \(\arcsin(e/r) \le \pi f_r L\) allows \(e\) up to 51.78 µm at 55 mm and 54.61 µm at 145 mm on NTSC, and 51.84 µm and 52.39 µm on PAL, so 51.7 µm and 54.6 µm (NTSC) and 51.8 µm and 52.3 µm (PAL) are the largest values to 0.1 µm that pass.

| Standard | Format | \(L\) at 55 mm | \(L\) at 145 mm | \(f_\text{c}\) at 55 mm | \(f_\text{c}\) at 145 mm | Source |
|----------|--------|----------------|-----------------|--------------------------|---------------------------|--------|
| NTSC | CAV | 10 µs | 4 µs | 30 Hz | 30 Hz | IEC 60857 §4.19.1 |
| NTSC | CLV | 10 µs | 10 µs | 30 Hz | 10 Hz | IEC 60857 §4.19.1 |
| PAL | CAV | 12 µs | 4.6 µs | 25 Hz | 25 Hz | IEC 60856 §4.19.1 |
| PAL | CLV | 12 µs | 12 µs | 25 Hz | 9 Hz | IEC 60856 §4.19.1 |

In CLV the rotation rate \(v/(2\pi r)\) can lie above the corner, so the weighting applies. On PAL the eccentricity allowed at the limit is 50.40 µm at 55 mm and 8.4 m/s (24.31 Hz, below the corner), 68.92 µm at 55 mm and 9.5 m/s (27.49 Hz), 52.89 µm at 145 mm and 8.4 m/s (9.22 Hz) and 76.51 µm at 145 mm and 9.5 m/s (10.43 Hz).

The interpolation between the two radii is a **Model choice**, and matters only between them ([register `S10.time_base_weighting`](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/parameter-register.md){target="_blank"}): the standard states the limit only at the two radii.

**Focus error and tilt.** ld-creator passes these to the [optical readout](optical-readout.md) as an aberration \(W(\eta)\) of the spot's wavefront, over the pupil coordinate \(\eta\) normalised to the pupil's radius. A focus error \(\Delta z\) in the substrate, and the extra path through a substrate whose normal is tilted, give (**Derived**: the optical path of a ray refracted into the substrate, by Snell's law, through a plane plate; the S11 note gives the derivation and checks the tilt term against third-order coma):

\[
W_\text{focus}(\eta) = \Delta z \left(\sqrt{n^2 - \text{NA}^2 \lvert\eta\rvert^2} - n\right), \qquad
W_\text{tilt}(\eta) = d \left(\sqrt{n^2 - 1 + c_N^2} - c_N\right) - d \left(\sqrt{n^2 - 1 + c_z^2} - c_z\right)
\]

Here a ray leaves the objective in the direction \(\mathbf{s} = \bigl(\text{NA}\,\eta,\ \sqrt{1 - \text{NA}^2 \lvert\eta\rvert^2}\bigr)\), \(c_N = \mathbf{s} \cdot \mathbf{N}\) is its direction cosine with the tilted disc normal \(\mathbf{N} = (\theta_t, \theta_r, 1)/\sqrt{1 + \theta_t^2 + \theta_r^2}\), and \(c_z\) the one with the untilted normal, whose path the objective is designed for. The value and gradient of \(W\) at \(\eta = 0\) are removed (**Derived**): a constant is no aberration, a shift along the track is a constant delay, and one across it is taken up by the tracking servo. The limits are checked over the run's radii:

\[
\lvert\Delta z\rvert \le \text{DOF}(r), \qquad \sqrt{\theta_r^2 + \theta_t^2} \le 10\ \text{mrad}
\]

with the depth of focus DOF 1.3 µm at 55 mm rising linearly to 2.5 µm at 145 mm for CAV, and 1.3 µm for CLV, on both standards (IEC 60857 §11.3.2 and IEC 60856 §11.3.2, at 110 and 290 mm diameter; the linear rise between is a **Model choice**). The 10 mrad tilt limit is §11.3.1 of either standard; IEC 60857 Amendment 2 §4.16.4 (IEC 60856 Amendment 2 §4.16.5 on PAL) allows the disc ±1° of radial tilt, but the disc is specified only within §11.3.1, so that is the tolerance.

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(\Delta z\) | Focus error in the substrate, `focus_error_um`; positive is the information plane behind the focus | 0 | Model choice: the ideal; DOF from IEC 60857 §11.3.2 and IEC 60856 §11.3.2 (±1.3 µm at 110 mm diameter, ±2.5 µm at 290 mm), linear in radius between (Model choice) |
| \(\theta_r\), \(\theta_t\) | Radial and tangential tilt of the disc normal, `radial_tilt_mrad`, `tangential_tilt_mrad`; positive radial tilt is outward | 0, 0 | Model choice: the ideal; combined at most 10 mrad, IEC 60857 §11.3.1, IEC 60856 §11.3.1 |
| \(n\) | Substrate refractive index | 1.525 | IEC 60857 §5.1, IEC 60856 §5.1, Figure 1a |
| \(d\) | Substrate (protective layer) thickness | 1.225 mm | IEC 60857 §4.1.1, IEC 60856 §4.1.1, Figure 1a |
| \(\text{NA}\) | Numerical aperture, `optical_readout.numerical_aperture` | 0.40 | IEC 60857 §11.1.2, IEC 60856 §11.1.2 (Amendment 2 in both) |

**Tracking offset.** A static offset \(\delta\), `tracking_offset_um` (positive outward), places the centre of the pit track at \(y_0 = -\delta\) across the spot, and the neighbouring tracks at \(\mp p - \delta\). The [optical readout](optical-readout.md) then reads each track through the pit's cross-track spectrum \(Q\) ([replication](replication.md#the-equations)) shifted to \(y_0\) (**Derived**: a shift across the track is a phase in its spectrum):

\[
H(\nu; y_0) = S(\nu) \int_{-Y}^{Y} H_2(\nu, \nu_y)\, Q(\nu_y)\, e^{2\pi i \nu_y y_0}\, d\nu_y
\]

For pits read as stripes the integral is \(H_2(\nu, 0)\) and \(y_0\) has no effect, which is why the offset needs pit geometry. The default is 0, the ideal, and the range, half the pitch, is a **Model choice**: it keeps the spot nearer its own track than a neighbour ([register `S10.tracking_offset`](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/parameter-register.md){target="_blank"}).

**Loss of tracking.** The spot's offset \(q(\tau)\) across the tracks, from the centre of the track being read, adds to \(\delta\). A crossing of \(n\) tracks from \(\tau_a\) over a time \(T\), landing with a residual \(r\) (**Calibrated**: a trapezoid of cross-track speed, accelerating over \(a = 1\,\%\) of the crossing and braking over \(b = 15\,\%\), with peak \(v = 1/(1 - a/2 - b/2)\)):

\[
q(\tau) = q_a + (n p + r - q_a)\, S\!\left(\frac{\tau - \tau_a}{T}\right), \qquad
S(s) = \begin{cases} v s^2 / (2a) & s \le a \\ v (s - a/2) & a < s \le 1 - b \\ 1 - v (1 - s)^2 / (2b) & s > 1 - b \end{cases}
\]

The settling from \(r\), with damping \(\zeta\) and natural frequency \(\omega_n\) (Isailović 1985 §3.7.3), \(\omega_d = \omega_n \sqrt{1 - \zeta^2}\) and \(t = \tau - \tau_a\):

\[
q(\tau) = r\, e^{-\zeta \omega_n t} \left(\cos \omega_d t + \frac{\zeta}{\sqrt{1 - \zeta^2}} \sin \omega_d t\right)
\]

It ends when its envelope falls to 0.1 nm. With the loop open, the track under a spot fixed at its radius has radius \(R\), from the spiral's radius \(r(t')\) and the eccentricity \(e\) at the disc angle \(\alpha\) (**Derived**: the triangle of the spindle axis, the track's centre and the spot):

\[
R(t') = e \cos \alpha + \sqrt{r(t')^2 - e^2 \sin^2 \alpha}, \qquad q(\tau) = q_a + R(t'_a) - R(t'(\tau))
\]

and the loop closes on the track \(m = \mathrm{round}(q/p)\), settling from \(q - m p\).

**Start-up.** The focus error moves from \(z_0\) to the static one at the rate \(\dot z\), over \(T_h = \lvert z_0 \rvert / \dot z\), while the disc turns at \(s_0\) of its speed; then the speed rises over \(T_r\) (**Calibrated** shape: even acceleration for \(k = 0.85\) of it, then even deceleration into nominal):

\[
s(d) = s_0 + (1 - s_0)\, f(x), \qquad x = \frac{d - T_h}{T_r} \in [0, 1], \qquad
f(x) = \begin{cases} c x & x \le k \\ 1 - \dfrac{c (1 - x)^2}{2 (1 - k)} & x > k \end{cases}, \quad c = \frac{2}{1 + k}
\]

and the spot reads recording time \(t' = t_0 + W(\tau)\), the integral of the speed: with \(R(x) = \int_0^x f\) and \(L = 1 - R(1) = 0.4635\), \(W(d) = s_0 d\) during the focus path, \(s_0 d + (1 - s_0) T_r R(x)\) during the run-up, and \(d - (1 - s_0)(T_h + L\,T_r)\) after it. Every frequency read is scaled by \(s\).

### Numerical settings

| Setting | Value | Why |
|---------|-------|-----|
| Inverse \(\tau(x)\) | Newton's method on \(x_s(\tau) = x\), from the locked inverse \(\tau = t(x)\); stops at a step below \(4 \times 10^{-16}\) of \(\lvert\tau\rvert\) (or of 1 s, if larger) or after 8 steps | Model choice: the speed varies by under 0.5 %, so convergence is quadratic and takes 3–4 steps; the result is within \(10^{-15}\) s, a few units in the last place |
| Locked trajectory | Used whenever \(e = 0\) and \(A = 0\) | Model choice: the ideal player's RF is exactly that of the cut spiral |
| \(\arcsin\), \(\sin\), \(\cos\) | \(\arcsin q = \arctan\bigl(q/\sqrt{1 - q^2}\bigr)\), with portable sine, cosine and arctangent | Model choice: the RF is the same on every host; the eccentric offset matches the triangle solved directly within \(10^{-12}\) m |
| Gradient of \(W\) at \(\eta = 0\) | Central difference with a step of \(10^{-4}\) of the pupil radius | Model choice: \(W\) is smooth there, so the \(O(h^2)\) error shifts the spot by far less than a nanometre |
| Tilted normal | \(\tan\theta \approx \theta\) | Model choice: the relative difference is \(3 \times 10^{-5}\) at 10 mrad, and only relabels the tilt |
| Aberrated transfer | Quadrature over the pupil, 40 × 32 points per half lens | Model choice, set by the [optical readout](optical-readout.md); within \(2 \times 10^{-7}\) of an independent integration |
| Key ranges | \(A \le 50\) µs, \(f_w \le 2000\) Hz, \(e \le 200\) µm | Model choice: they keep \(x_s\) strictly increasing: the rate swing is at most \(\pi \cdot 2000\ \text{Hz} \cdot 50\ \mu\text{s} = 0.31\), and \(e/r\) at most 0.5 % |

## Settings

| Block | Keys |
|-------|------|
| [`playback_mechanics`](../reference/project-file.md#playback_mechanics) | `eccentricity_um`, `eccentricity_phase_deg`, `time_base` (`sinusoid`, `rotation_harmonics`, `wander`, `speed_offset_ppm`, `speed_drift_ppm_per_s`), `focus_error_um`, `radial_tilt_mrad`, `tangential_tilt_mrad`, `tracking_offset_um`, `playback` (`start_frame`, `start_field`, `start_offset_us`, `field_count`, `jumps` with `crossing_us` and `residual_um`, `open_loop`, `start_up`, `tracking_servo`). All 0 or empty by default, with no `playback` (one forward read of the run), except `time_base.sinusoid.hz` (30 Hz on NTSC, 25 Hz on PAL; it matters only when `time_base.sinusoid.us_pp` is set) and the wander's band and slope (0.5–30 Hz, 2; they matter only when `time_base.wander.ns_rms` is set) |

Focus error, tilt, tracking offset and a playback cannot be combined with the diagnostic `player_front_end.mtf_equaliser: inverse`, which inverts the nominal readout of one forward read only.

## Checking it

The `playback_mechanics` [diagnostic tap](../reference/diagnostic-taps.md) writes the playback time at which the spot reaches each pit edge. With a playback, the [playback truth](../reference/rf-output.md#the-playback-truth) lists the fields played and each splice, and `scripts/verify_stages.py` checks the RF's carrier against the frames it names. It also checks the readout at tracking offsets up to half the pitch against a prediction from the cross-track transfer, a slow crossing against those static reads, and the RF carrier through a run-up against the speed, which it matches to 2 × 10⁻⁷ (NTSC) and 4 × 10⁻⁷ (PAL).

## Technical detail

[S10 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s10-playback-mechanics.md){target="_blank"}: the eccentric geometry, the reading of §4.19.1, the limits, the tracking offset, the playback events and the loss of tracking.
