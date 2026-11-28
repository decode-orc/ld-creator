# Signal Combination

Step 6 of 14 · Mastering signal processing · previous: [FM modulation](fm-modulation.md) · next: [Recording limiter](recording-limiter.md)

!!! warning "Planned"
    ld-creator does not yet model audio or EFM, so this step passes the video carrier through unchanged.

## In real mastering

On a disc with sound, the two analogue audio subcarriers, and on later discs the EFM digital audio, are added to the video carrier by **symmetrical double-edge pulse-width modulation** (IEC 60857 §7.2.1; Amendment 2 §13.1.5). They do not add to the carrier like a mixer. Instead they shift its zero crossings, moving each rising and falling crossing of a cycle by equal amounts in opposite directions. That changes the ratio of pit length to land length (the duty cycle) and leaves the pit spacing, which carries the video, untouched.

## What ld-creator does

The [recording limiter](recording-limiter.md) places each pit edge where the carrier crosses a **slice level**, which travels with the carrier phase from the [FM modulator](fm-modulation.md). This step is where audio and EFM will set it:

- video only: the slice level is exactly zero, and this step passes the carrier phase, its frequency and the slice level through unchanged, so the pits occupy half of the track;
- with audio or EFM (planned): the slice level follows their signals, at the §7.2.2 level of −26 dB for audio and −27 dB for EFM.

### The equations

With video only, the step is the identity on every sample \(m\) of the carrier:

\[
\varphi_m^{\text{out}} = \varphi_m, \qquad f_m^{\text{out}} = f_m, \qquad s_m^{\text{out}} = s_m = 0
\]

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| \(\varphi_m\), \(f_m\) | Carrier phase and frequency at sample \(m\) of the modelling rate | — | [FM modulation](fm-modulation.md) |
| \(s_m\) | Slice level | 0, exactly | [register row `S6.slice_level`](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/parameter-register.md){target="_blank"} |

The slice level sets the duty cycle. The limiter cuts a pit while \(\cos\varphi > s\), so within each carrier cycle the pit spans the phases \(-\arccos s < \varphi < \arccos s\) (modulo \(2\pi\)), a fraction

\[
d = \frac{\arccos s}{\pi}
\]

of the cycle. With \(s = 0\), \(\arccos 0 = \pi/2\) and \(d = \tfrac{1}{2}\) exactly: the edges fall at \(\varphi = (k + \tfrac{1}{2})\pi\), and pit and land each take half a cycle. A slowly varying \(s\) would move the two edges of a pit by equal amounts in opposite directions, which is the symmetrical double-edge pulse-width modulation of IEC 60857 §7.2.1.

### Numerical settings

| Setting | Value | Why |
|---------|-------|-----|
| Slice level | 0.0, stored exactly | The limiter's edge condition becomes \(\varphi = (k + \tfrac{1}{2})\pi\), which it solves directly; it rejects any non-zero slice level, so audio or EFM cannot reach it before a solver for \(\cos\varphi = s\) exists |
| Arithmetic | None: the samples are copied | The step adds no rounding, so the carrier phase reaches the limiter bit for bit as the FM modulator wrote it |

## Settings

None yet.

## Technical detail

[S6 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s06-recording-signal-combiner.md){target="_blank"}.
