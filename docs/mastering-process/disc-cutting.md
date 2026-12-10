# Disc Cutting

Step 14 of 20 · Laser beam recorder · previous: [Recording limiter](recording-limiter.md) · next: [Replication](replication.md)

## In real mastering

The laser beam recorder writes the programme into a layer of photoresist on a rotating glass master. A focused laser spot moves steadily outward while the master turns, tracing a spiral, so recording time becomes position on the disc. Where the laser was on, the developed resist washes away and leaves a pit.

## What ld-creator does

### The spiral track

Each laser switching time from the [recording limiter](recording-limiter.md) becomes a pit edge at a position along the spiral, its arc length, and at a radius:

![The spiral track and the CAV and CLV speed laws, with the NTSC and PAL track speeds](images/cutting-spiral.svg)

| Format | Rotation | Radius after time \(t\) |
|--------|----------|---------------------|
| CAV | One revolution per frame (IEC 60857 §4.7.1, IEC 60856 §4.7.1), so the track passes the spot faster at larger radii. NTSC turns at 30000/1001 rev/s: 10.4 m/s at 55 mm, 27.3 m/s at 145 mm. PAL turns at 25 rev/s: 8.6 m/s at 55 mm, 22.8 m/s at 145 mm | \(r_0 + p f_r t\) |
| CLV | Constant track speed: 10.1–11.4 m/s on NTSC (IEC 60857 §4.7.2, Figure 19), 8.4–9.5 m/s on PAL (IEC 60856 §4.7.2, Figure 20); the disc slows as the radius grows | \(\sqrt{r_0^2 + p v t/\pi}\) |

Everything else about the spiral (the 55–145 mm programme area, the 1.4–2.0 µm pitch, the CLV angular-acceleration limit) is the same clause for clause in IEC 60857 §4 and IEC 60856 §4.

The track speed matters later. The [optical readout](optical-readout.md) loses more of the signal where the pits are packed closer together, which in CAV is the inner radius. PAL's slower track outweighs its lower carrier, so its pits are packed slightly closer than NTSC's: the 7.1 MHz PAL blanking carrier (IEC 60856 §9.2.2) at CAV 55 mm is 821.8 pits per mm, against 782 for NTSC's 8.1 MHz.

At the ideal setting each switching time becomes a perfectly sharp pit edge, with no change in length: the cut edges mark the zero crossings of the limited signal (Isailović, *Videodisc and Optical Memory Systems* (1985) §2.3.1.4), and production recorders held the duty cycle at 50/50 with a biasing servo (US 4,456,914). The spiral itself is perfect, with a constant pitch and an exact turntable speed (**Model choice**: the disc's eccentricity and time-base error are added at [playback](playback-mechanics.md), referred to the spindle, so they include any cutting error).

### Cutting exposure

A real cutting spot is not a point. Its light spreads, so the resist's exposure rises and falls gradually around each switching time, and a pit forms only where the exposure passes the resist's development threshold. With `exposure_model: gaussian_spot`, ld-creator models that: a Gaussian spot of 0.6 µm full width at half maximum by default (BBC Research Report RD 1986/01 §3.6 gives an effective spot of "about 0.6 µm"; reading it as the FWHM is a **Model choice**), and a threshold at half of a long pit's exposure by default (the half-peak rule of US 4,456,914).

![The laser pattern, the exposure it gives, and the pits cut at two thresholds](images/cutting-exposure.svg)

What changes:

- **At the default threshold, ½**, a long pit keeps its length. Pits and lands that are short compared with the spot, or much shorter or longer than their neighbours, move slightly, because the exposures of neighbouring pits overlap.
- **A lower threshold** lengthens every pit and shortens every land by the same amount: +64 nm at 0.45 and +129 nm at 0.4 with the 0.6 µm spot (from the length-bias equation below). The pits then occupy more than half the track, which adds a second harmonic to the carrier. A higher threshold does the opposite.
- **A pit or land too short to develop** is not cut, and both its edges vanish. A setting that would lose one edge of a pit without the other stops the run with an error.

Neither IEC 60857 nor IEC 60856 gives a tolerance for the cutting spot or threshold. The exposure depends only on arc length, the spot and the threshold, so it is the same on both standards; the spot's 0.6 µm comes from a disc mastered at 1500 r.p.m., which is PAL's 25 rev/s (BBC RD 1986/01 §2.4).

### The equations

**The spiral.** Recording time \(t\) is counted from the start of the run. In CAV the disc turns once per frame, and the radius grows by one track pitch per revolution. The arc length is the track speed \(2\pi f_r r\) integrated over time (**Derived** from IEC 60856 §4.7.1 and §4.15 for PAL, IEC 60857 §4.7.1 and §4.15 for NTSC):

\[
\text{CAV:}\quad r(t) = r_0 + p f_r t, \qquad x(t) = 2\pi f_r \left(r_0 t + \tfrac{1}{2} p f_r t^2\right), \qquad \frac{dx}{dt} = 2\pi f_r\, r(t)
\]

In CLV the track speed is constant. Each revolution covers a ring one pitch wide, so the area swept per second is \(p v\), and \(2\pi r\,dr = p v\,dt\) (**Derived** from IEC 60856 §4.7.2 and §4.15 for PAL, IEC 60857 §4.7.2 and §4.15 for NTSC):

\[
\text{CLV:}\quad r(t) = \sqrt{r_0^2 + \frac{p v t}{\pi}}, \qquad x(t) = v t, \qquad \frac{dx}{dt} = v
\]

Each recorded switching time \(t_k\) from the [recording limiter](recording-limiter.md) becomes a laser edge at arc length \(x_k = x(t_k)\) and radius \(r_k = r(t_k)\).

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(t\) | Recording time from the start of the run | — | [Recording limiter](recording-limiter.md) |
| \(r_0\) | Radius at the first frame, `start_radius_mm` | required; the run must end at or inside 145 mm | IEC 60856 §4.10–4.12, IEC 60857 §4.10–4.12 |
| \(p\) | Track pitch, `track_pitch_um` | required; 1.4–2.0 µm in tolerance on both standards | IEC 60856 §4.15, IEC 60857 §4.15 |
| \(f_r\) | CAV rotation rate, one revolution per frame | NTSC: 30000/1001 Hz ≈ 29.97 Hz. PAL: 25 Hz | IEC 60857 §4.7.1, IEC 60856 §4.7.1; the frame rate |
| \(v\) | CLV track speed, `linear_velocity_m_s` | required for CLV; in tolerance 10.1–11.4 m/s on NTSC, 8.4–9.5 m/s on PAL | IEC 60857 §4.7.2, IEC 60856 §4.7.2 |
| \(x\) | Arc length along the track from the cutting position at \(t = 0\) | — | the equations above |

The CAV speeds quoted above follow from \(2\pi f_r r\): 10.36 m/s at 55 mm and 27.30 m/s at 145 mm on NTSC; 8.639 m/s at 55 mm and 22.777 m/s at 145 mm on PAL.

The run must end at or inside 145 mm on both standards (§4.12). In CAV a side of 54 000 frames at 1.6667 µm from 55 mm ends at 145.0 mm on either standard. In CLV the end radius depends on the speed: a 64-minute PAL side from 55 mm at 1.6667 µm ends at 141.9 mm at 8.4 m/s, but at 149.6 mm at 9.5 m/s, which ld-creator refuses. A pure CLV spiral always meets the angular-acceleration limit, −0.32 rad/s² (§4.7.3): the worst case allowed by the speed and pitch tolerances is −0.270 rad/s² on NTSC and −0.188 rad/s² on PAL (**Derived**: \(-p v^2 / 2\pi r^3\) at the largest speed and pitch and the 53.5 mm lead-in radius).

Later steps also need the spiral read the other way. The time at which the spot reaches arc length \(x\) is, in CAV, the root of the quadratic above, written in a form that does not lose precision to cancellation; in CLV it is \(x/v\) (**Derived**: the quadratic's root multiplied above and below by its conjugate):

\[
\text{CAV:}\quad t(x) = \frac{2x}{a + \sqrt{a^2 + 2 b x}}, \qquad a = 2\pi f_r r_0, \quad b = 2\pi f_r^2 p
\]

The number of revolutions since the start is \(n(t) = (r(t) - r_0)/p\): \(f_r t\) in CAV, and \(v t / \bigl(\pi\,(r(t) + r_0)\bigr)\) in CLV, the same quantity in a form that does not cancel. The radius changes at \(dr/dt = p f_r\) (CAV) or \(p v / (2\pi r)\) (CLV). All of these are **Derived** from the spiral above. The [playback mechanics](playback-mechanics.md) use \(n\) and \(dr/dt\) for the eccentricity.

The point on a neighbouring track at the same disc angle, \(N\) revolutions further out (negative: further in), which the [optical readout](optical-readout.md#crosstalk) reads as crosstalk, is at (**Derived**: \(N\) revolutions on in CAV, and the CLV spiral solved for the radius \(r + Np\))

\[
\text{CAV:}\quad x' = x\!\left(t + \frac{N}{f_r}\right), \qquad
\text{CLV:}\quad x' = v\,\frac{\pi\,(r' - r_0)(r' + r_0)}{p v}, \quad r' = r(t) + N p
\]

**The cutting exposure** (`exposure_model: gaussian_spot`). The spot is a circular Gaussian. Along the track centre, its exposure from a laser that switches on (\(\sigma_j = +1\)) and off (\(\sigma_j = -1\)) at arc lengths \(x_j\) is a sum of smoothed steps, normalised so that a long pit gives 1 (neither IEC 60856 nor IEC 60857 covers this; the form is that of Isailović 1985 App. 2.2). One threshold, read on the track centre only, with a Gaussian spot, is a **Model choice**: a development curve only moves which contour of \(E\) is cut, which \(\theta\) already sets, and the resist constants that would give the curve have not been found:

\[
E(u) = E_0 + \sum_j \sigma_j\, \Phi\!\left(\frac{u - x_j}{s}\right), \qquad s = \frac{w}{2\sqrt{2\ln 2}}
\]

The pit is where \(E(u)\) exceeds the threshold \(\theta\). Each laser edge \(k\) gives the pit edge at the crossing

\[
E(u_k) = \theta
\]

between the midpoints to its neighbouring laser edges, rising for a pit start and falling for a pit end. If \(E\) does not cross \(\theta\) there, the pit or land is too short to develop, and the edge is dropped. A run in which an edge would be dropped without its partner stops with an error. Each pit edge's radius is \(r\) at the time the spot reaches its crossing.

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(w\) | Cutting spot's full width at half maximum, `cutting_spot_fwhm_um` | 0.6 µm | BBC Research Report RD 1986/01 §3.6, an effective spot of "about 0.6 µm"; reading it as the FWHM is a Model choice, as no source gives the spot's profile ([register `S8.cutting_spot`](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/parameter-register.md){target="_blank"}) |
| \(s\) | Spot's standard deviation, \(w / 2.35482\) | 0.2548 µm | Derived: the Gaussian's FWHM is \(2\sqrt{2\ln 2}\,s\) |
| \(\theta\) | Development threshold, `exposure_threshold`, as a fraction of a long pit's exposure | 0.5 | US 4,456,914: "one-half of the peak intensity is equal to the threshold power level" |
| \(\Phi\) | Standard normal distribution function | — | Derived: the integral of the Gaussian spot across an edge |
| \(E_0\) | Laser state before the first edge: 1 if the first edge switches the laser off, otherwise 0 | 0 or 1 | [Recording limiter](recording-limiter.md) polarity |
| \(u\) | Arc length along the track | — | — |

The exposure is the same at every radius: the recorder raises its laser power in proportion to radius to hold it constant over the disc (Isailović §2.3.1.2, §2.6.1), so \(\theta\) does not depend on radius.

For a long, isolated pit the crossings are at \(x + s\,\Phi^{-1}(\theta)\) (start) and \(x - s\,\Phi^{-1}(\theta)\) (end), so every long pit is lengthened, and every long land shortened, by the **length bias** (**Derived** from the crossings above)

\[
b = 2 s\, \Phi^{-1}(1 - \theta)
\]

It is 0 at \(\theta = \tfrac12\), +64.0 nm at 0.45 and +129.1 nm at 0.4 with the 0.6 µm spot, the figures quoted above. Shorter pits move by other amounts, because their neighbours' exposures overlap.

### Aperture corrector

A recorder can boost the high frequencies of its laser drive to make up for the cutting spot's blur. Isailović §2.6 describes such an aperture corrector, and US 4,616,356 gives its form: a linear-phase cosine equaliser whose gain is the inverse of the recording lens's modulation transfer function, biased at half power (US 4,225,873, which it incorporates). Its delay line is about 33 ns for an NTSC carrier of about 8 MHz. No PAL value is published: ld-creator's PAL default scales the delay by the ratio of the blanking carriers, \(\tau = 33\ \text{ns} \times 8.1 / 7.1 = 37.65\ \text{ns}\), so that the taps have the same phase at the PAL blanking carrier as at NTSC's (**Model choice**). Set `aperture_corrector: cosine` (with `gaussian_spot`) to cut through it. The laser drive \(P(x)\), 1 while the laser is on, becomes

\[
P_\text{eq}(x) = \max\bigl(0,\; P(x) - k\,(P(x - d) + P(x + d) - 1)\bigr), \qquad d = \tau v, \qquad k = 4\pi \frac{s^2 f_c^2}{v^2}, \qquad f_c = \frac{1}{4\tau}
\]

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(\tau\) | Corrector delay, `aperture_corrector_delay_ns` | NTSC: 33 ns. PAL: 37.65 ns | NTSC: US 4,616,356, "a delay line having a period of approximately 33 ns". PAL: Model choice, \(33 \times 8.1/7.1\) ns |
| \(v\) | Track speed | 10.36 m/s (NTSC) or 8.639 m/s (PAL) at CAV 55 mm | the spiral above |
| \(f_c\) | Crossover, where the gain is unchanged | NTSC: 7.58 MHz. PAL: 6.64 MHz | Derived: \(1/(4\tau)\), where the cosine equaliser's taps cancel |
| \(k\) | Strength: the inverse Gaussian MTF's slope at \(f_c\) | NTSC: 0.44 at 55 mm, 0.063 at 145 mm. PAL: 0.482 at CAV 55 mm, 0.069 at 145 mm, 0.399 at CLV 9.5 m/s (0.6 µm spot) | Model choice: US 4,616,356 gives the gain as the inverse of the lens MTF but no strength; matching the Gaussian spot's MTF slope at \(f_c\) follows that aim |

The drive is biased at half power, and clipped at zero where a land is flanked by pits at \(\pm d\) (**Model choice**: laser power cannot be negative; the patent gives no clipping). A carrier at \(f_c\) passes unchanged. A long run is exposed to \(k\) or \(1 - k\), so ld-creator requires \(k < \theta < 1 - k\) and \(k < \tfrac12\) at the slowest track speed (**Derived**: otherwise a long pit or land would not develop). The 0.8 µm spot at 55 mm is refused. On PAL the constraint binds harder, because \(k\) grows as \(f_c^2/v^2\) and PAL's slowest speeds have fallen further than its crossover: with the 0.6 µm spot \(k\) reaches ½ at 8.48 m/s, so the corrector is refused on CLV discs slower than that, including 8.4 m/s (\(k = 0.510\)), and at CAV 55 mm it leaves only \(0.482 < \theta < 0.518\). The corrector would also cancel the audio and EFM carried in the duty cycle, which the patent avoids by adding the audio after it, so it is refused for runs with audio or EFM (**Model choice**). Whether a LaserVision recorder used such a corrector is not documented: the patent is for linear recording with the audio added afterwards. Its effect on the chroma is in the [round-trip metrics](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/ntsc-round-trip-metrics.md#recorder-aperture-corrector-outliers-plan-task-53){target="_blank"}: it does not cancel the spot's effect on the decoded chroma.

### Numerical settings

| Setting | Value | Why |
|---------|-------|-----|
| CAV inverse \(t(x)\) and CLV neighbour position | The forms above, \(2x/(a + \sqrt{\cdot})\) and \((r' - r_0)(r' + r_0)\) | Model choice: the textbook forms subtract nearly equal numbers; these keep full double precision, so a pit edge's position is exact to a few units in the last place (\(2.2 \times 10^{-16}\) m against an independent check) |
| Reach of the spot | \(\Phi\) replaced by its step beyond \(\pm 8s\) (±2.04 µm at 0.6 µm) | Model choice: there \(1 - \Phi < 7 \times 10^{-16}\), below double-precision rounding of the exposure |
| Table of \(\Phi\) | Tabulated over \(\pm 8s\) at about 2 nm (1020 intervals each side at 0.6 µm), built with a 5-point Gauss–Legendre rule on each interval and read by cubic Hermite interpolation | Model choice: the interpolation error is at most \((h/s)^4 \max\lvert\phi'''\rvert/384\) of a long pit's exposure: \(1.4 \times 10^{-11}\) at 0.6 µm and \(1.8 \times 10^{-8}\) at the smallest allowed spot, 0.1 µm, which moves a crossing by less than \(2 \times 10^{-15}\) m |
| Crossing solver | Newton's method from the isolated-edge crossing, bisection when a step leaves the bracket; stops at a step or bracket of \(10^{-15}\) m, or after 200 iterations | Model choice: far below the [recording limiter's](recording-limiter.md) edge-time budget, which is \(4 \times 10^{-11}\) m for NTSC's 4 ps at 10 m/s and \(2.2 \times 10^{-11}\) m for PAL's 2.6 ps at 8.4 m/s; Newton converges in a few steps |
| \(\Phi^{-1}(\theta)\) | 60 bisection steps of the table over \(\pm 8s\) | Model choice: gives the solver's starting point; the bracket shrinks by \(2^{-60}\), to far below \(10^{-15}\) m |
| Block independence | A laser edge is resolved once every laser edge within \(8s\) of its bracket is known | Model choice: the cut is the same whatever the block size |

## Settings

| Block | Keys |
|-------|------|
| [`disc_cutter`](../reference/project-file.md#disc_cutter) | `format`, `start_radius_mm`, `track_pitch_um` (1.4–2.0 µm in tolerance, §4.15), `linear_velocity_m_s` (CLV only; 10.1–11.4 m/s in tolerance on NTSC, 8.4–9.5 m/s on PAL), `exposure_model`, `cutting_spot_fwhm_um`, `exposure_threshold`, `aperture_corrector`, `aperture_corrector_delay_ns` (default 33 ns on NTSC, 37.65 ns on PAL), `first_programme_frame`, `last_programme_frame` |

The programme must end at or inside 145 mm (§4.12); ld-creator checks this against the input's length before it starts. A run can also hold the end of a lead-in and the start of a lead-out around its programme: `first_programme_frame` and `last_programme_frame` name the programme's frames, and ld-creator then checks that the programme starts at 55 mm or further out (§4.11), ends at or inside 145 mm, and that the lead-out is at least 2 mm wide (§4.14). The cutter cuts every area the same way; the areas differ in the codes the input carries ([project file](../reference/project-file.md#disc_cutter)).

The exposure model adds about 10–15 % to a run's time.

## Checking it

The `disc_cutter` [diagnostic tap](../reference/diagnostic-taps.md) writes each pit edge's arc length, radius and direction.

## Technical detail

[S8 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s08-disc-cutter.md){target="_blank"}: the spiral equations and the derivation of the exposure model.
