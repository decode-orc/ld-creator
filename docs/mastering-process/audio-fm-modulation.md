# Audio FM Modulation

Step 9 of 20 · Analogue audio · previous: [Audio pre-emphasis](audio-pre-emphasis.md) · next: [EFM input](efm-input.md)

## In real mastering

Each pre-emphasised sound channel frequency-modulates its own oscillator, a subcarrier locked to the video's line rate: on NTSC channel I at 2.30 MHz and channel II at 2.81 MHz (IEC 60857 §8), on PAL channel I at 0.684 MHz and channel II at 1.066 MHz (IEC 60856 §8). Full modulation swings it ±100 kHz, and no peak may reach ±150 kHz (§8.1 in both standards). Both subcarriers have the same polarity, which §8.2 allows to be positive (a higher signal gives a higher frequency) or negative.

On NTSC the subcarriers sit in the gap between the EFM below them and the video carrier's lower sidebands above. On PAL they sit well below the video carrier's band, and a PAL disc carries them or the EFM, never both (IEC 60856 Amendment 2 §13.4); [Signal combination](signal-combination.md#the-level-with-efm-pal) draws the low band of a PAL disc with EFM.

![Where the EFM, the audio subcarriers and the video carrier sit (NTSC)](images/low-band.svg)

![Where the audio subcarriers and the video carrier sit on PAL: the subcarriers at 0.684 and 1.066 MHz, 26 dB below the carrier, with their ±150 kHz bands; the third-order lines at −84 dB; and the video carrier's band from 6.76 to 7.9 MHz](images/low-band-pal.svg)

The PAL figure is computed from the [signal combination](signal-combination.md)'s closed form: the subcarrier lines at −26 dB, the third-order lines \(2f_I - f_{II}\) (0.301 MHz) and \(2f_{II} - f_I\) (1.449 MHz) at −84.0 dB, and the video carrier's swing from sync tip to white, 6.76–7.9 MHz ([FM modulation](fm-modulation.md)).

## What ld-creator does

Each channel's phase \(\theta_c\) is the subcarrier's own phase plus the integral of the deviation, computed in closed form from the [audio pre-emphasis](audio-pre-emphasis.md). [Signal combination](signal-combination.md) turns the two phases into the slice level.

The oscillators are ideal: exactly line-locked, sinusoidal, with no residual FM or phase noise. No document gives a real oscillator's departures (No source yet).

The model is the same on NTSC and PAL; only the subcarrier frequencies, the polarity rule and the modelling-rate grid differ.

Before the run, and with `--validate`, the run's pre-emphasised programme (compressed first with CX on) is scanned for the §8.1 limit, and every modelling-rate sample is checked again during the run. A programme that reaches ±150 kHz is an error naming the channel and the first frame that reaches it, unless `audio_subcarrier_modulator.deviation_khz_at_full_scale` is listed in `allow_out_of_tolerance`; the audio is then recorded as given. Nothing is ever clipped.

### The equations

The phase advances at the subcarrier's frequency, plus the deviation, which is the pre-emphasised programme \(y_c\) scaled to hertz (IEC 60857 §8, §8.1; IEC 60856 §8, §8.1; the phase is the integral of the frequency, so this is Derived):

\[
\frac{\theta_c(t)}{2\pi} = f_c\,t + \sigma k_d\Bigl(P_c(t) - P_c(0)\Bigr), \qquad \frac{\theta_c'(t)}{2\pi} = f_c + \sigma k_d\,y_c(t), \qquad P_c = X_c + t_1 x_c
\]

| Symbol | Meaning | NTSC | PAL | Source |
|--------|---------|------|-----|--------|
| \(f_I\) | Channel I subcarrier | \(146.25\,f_H = 2\,301\,136.36\ldots\) Hz | \(43.75\,f_H = 683\,593.75\) Hz, exact | IEC 60857 §8; IEC 60856 §8 |
| \(f_{II}\) | Channel II subcarrier | \(178.75\,f_H = 2\,812\,500\) Hz | \(68.25\,f_H = 1\,066\,406.25\) Hz, exact | IEC 60857 §8; IEC 60856 §8 |
| \(f_H\) | Line rate | 4.5 MHz / 286 | 15 625 Hz | SMPTE 170M-2004; CVBS spec `PAL` preset ([Programme input](programme-input.md)) |
| \(k_d\) | Deviation for a full-scale low-frequency sample (100 % modulation) | 100 kHz | 100 kHz | §8.1 of each standard (±100 kHz for 100 % modulation); that full scale is 100 % is a Model choice ([Audio input](audio-input.md)) |
| — | Peak deviation limit | < 150 kHz | < 150 kHz | §8.1 of each standard |
| \(\sigma\) | Polarity: +1 when a higher sample value raises the frequency | +1 | +1 | §8.2 of each standard allows either. NTSC: IEC 60857 Amendment 2 §13.5 requires +1 on a disc with EFM, and +1 without EFM is a Model choice. PAL: IEC 60856 has no counterpart of that clause, and a PAL disc with the subcarriers has no EFM (Amendment 2 §13.4), so −1 is within tolerance; +1 is a Model choice |
| \(\theta_c(0)\) | The phases at \(t = 0\) | 0 | 0 | Model choice: no document gives them, and their relative phase does not change the decoded audio |
| \(P_c\), \(X_c\), \(x_c\) | The integral of channel \(c\)'s pre-emphasised programme, and its parts | — | — | [Audio pre-emphasis](audio-pre-emphasis.md) |

The NTSC standard's "2 812 499 Hz nominal" for channel II is a rounding of 2 812 500 Hz. With the pre-emphasis's \(t_1\) = 75 µs, the same on both standards, a full-scale sine deviates the subcarrier by ±110.5 kHz at 1 kHz and reaches the ±150 kHz limit at 2.37 kHz ([Audio pre-emphasis](audio-pre-emphasis.md)).

### Numerical settings

| Setting | Value | Why |
|---------|-------|-----|
| Carrier term (NTSC) | At modelling-rate sample \(n\), \(3n/112\) cycles for channel I and \(11n/336\) for channel II, in integers | Derived: \(f_I/F_m = 146.25/5460\) and \(f_{II}/F_m = 178.75/5460\), with \(F_m = 5460\,f_H\) ([Rate conversion](rate-conversion.md)). The subcarriers are exact rational multiples of the modelling rate, so the term never drifts |
| Carrier term (PAL) | At modelling-rate sample \(n\), \((109\,375\,n \bmod 17\,025\,096)/17\,025\,096\) cycles for channel I and \((56\,875\,n \bmod 5\,675\,032)/5\,675\,032\) for channel II, in integers | Derived: \(F_m\) = 106 406 850 Hz = \((4\,256\,274/625)\,f_H\) is not a whole multiple of \(f_H\), but both subcarriers are quarter-line multiples, so \(f_I/F_m = 109\,375/17\,025\,096\) and \(f_{II}/F_m = 56\,875/5\,675\,032\) exactly. The term repeats every 17 025 096 and 5 675 032 modelling-rate samples and never drifts; reducing \(n\) first keeps every product in 64 bits for any run length |
| §8.1 scan | \(y\) of the run's programme, compressed first with CX on, on a grid of 16 points per 48 kHz sample, on both standards. On PAL grid point \(g/16\) lies in file frame \(\lfloor (709\,379\,g + 15\,360)/21\,792\,122\,880 \rfloor\), the frame the error names | Model choice. Between grid points a single tone's peak falls at most \(1 - \cos(\pi\cdot 24/768)\) = 0.48 %. The frame mapping is Derived from the [audio pre-emphasis](audio-pre-emphasis.md)'s PAL position |
| Run-time check | \(\lvert k_d\,y\rvert < 150\) kHz at every modelling-rate sample | Model choice. Catches a peak that falls between the scan's points; between modelling-rate samples a 24 kHz peak falls at most \(1 - \cos(\pi \cdot 24\ \text{kHz}/F_m)\): \(3.9 \times 10^{-7}\) on NTSC, \(2.5 \times 10^{-7}\) on PAL |

## Settings

| Block | Keys |
|-------|------|
| [`audio_subcarrier_modulator`](../reference/project-file.md#audio_subcarrier_modulator) | `deviation_khz_at_full_scale` (100), `polarity` (`positive`; on NTSC `negative` is out of tolerance on a disc with EFM, IEC 60857 Amendment 2 §13.5; on PAL `negative` is within tolerance, IEC 60856 §8.2, and needs no `allow_out_of_tolerance` entry) |

## Checking it

The `audio_subcarrier_modulator` [diagnostic tap](../reference/diagnostic-taps.md) writes each subcarrier's deviation in hertz, at the modelling rate of either standard (on PAL 106 406 850 Hz, 4 256 274 samples per frame).

## Technical detail

[A4 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/a04-audio-subcarrier-modulator.md){target="_blank"}: the phases, the §8.1 checks and their grid.
