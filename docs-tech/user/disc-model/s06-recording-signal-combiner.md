# S6 — Recording signal combiner (`recording_signal_combiner`)

## Physical process

On a disc with sound, the audio subcarriers (and on later discs the EFM
signal) are added to the video carrier by **symmetrical double-edge
pulse-width modulation**. They move the carrier's zero crossings, which
changes the pit-to-land length ratio (duty cycle) without changing the pit
spacing. The recorder adds the signals and then limits the sum (Amendment 2
Figure 22).

## Sources

- IEC 60857-1986 §7.2.1: audio subcarriers are "symmetrical double-edge
  pulsewidth modulated on the main carrier", citing Panter, *Modulation,
  Noise and Spectral Analysis*, p. 542.
- §7.2.2: subcarrier level −26 ± 1 dB "in the recorded frequency spectrum"
  relative to the unmodulated main carrier. On a disc with EFM, Amendment 2
  §13.4 changes it to −30 ± 1 dB.
- Amendment 2 §13.1.5: EFM, symmetrical double-edge PWM, −27 ± 1 dB "when
  no audio signal is present during digital silence (see figure 25)".
- Amendment 2 Figure 22: video FM, audio I FM, audio II FM and the
  filtered EFM are summed, then limited.
- Amendment 2 Figure 25: the EFM level is read on a spectrum analyser
  ("RBW 30 kHz, VBW 30 kHz") at 400–500 kHz, against the unmodulated main
  carrier at 0 dB.
- BBC RD 1986/01 §1.2: "the composite video signal directly modulates the
  spacing of the pits, while the sound channel modulates the duty cycle".
- Philips Technical Review 33 (1973) pp. 181–182: the VLP prototype carried
  colour and sound as "symmetrical displacements of the zeros" of the limited
  carrier ([secondary sources](secondary-sources.md)).
- Sun (2012), eqs (2.15) and (2.17), the PWM spectrum for a triangle
  carrier ([secondary sources](secondary-sources.md#open-access-sources-from-the-wider-search)).
  It is used only for contrast: the derivation below is for the sinusoidal
  carrier.

## Model and equations

### The slice level

The limiter cuts a pit where the Figure 22 sum is positive:

```
cos φ(t) + a_A·(cos θ_I(t) + cos θ_II(t)) + a_E·e(t) > 0
```

That is, where cos φ > s, with the **slice level**

```
s(t) = −[ a_A·(cos θ_I(t) + cos θ_II(t)) + a_E·e(t) ]
s′(t) = a_A·(θ′_I·sin θ_I + θ′_II·sin θ_II) − a_E·e′(t)
```

- θ_I, θ_II and their slopes come from A4.
- e and e′ come from E2.
- A term is absent when its input is not named.
- With neither input, s ≡ 0 exactly, and the stage is the video-only
  pass-through.

### The recorded waveform, exactly (plan Task 1.3)

Let b(t) = +1 on a pit and −1 on land. For any fixed s with |s| < 1,
b as a function of φ is a periodic pulse train. It is +1 for
|φ − 2πk| < α, where α = arccos s, so its Fourier series in φ is

```
F(φ, s) = −(2/π)·arcsin s + Σ_{n≥1} (4/(nπ))·sin(n·arccos s)·cos(nφ)
```

- The mean is 2α/π − 1 = −(2/π)·arcsin s.
- The n-th cosine coefficient is (2/π)∫₀^α 2·cos(nφ)dφ = (4/(nπ))·sin(nα).

b(t) = F(φ(t), s(t)) holds pointwise for any s(t), because the pit
condition depends only on the present φ and s. So this is exact, not a
quasi-static approximation:

- **Baseband.** −(2/π)·arcsin s(t). This is the recorded audio and EFM.
  It is linear in s only to first order:
  arcsin x = x + x³/6 + 3x⁵/40 + …. (With a triangle carrier the baseband
  would be exactly linear; Sun 2012.)
- **Carrier.** (4/π)·√(1 − s²)·cos φ. With s = 0 this is the unmodulated
  carrier's fundamental, 4/π. The slice level amplitude-modulates it by s²,
  giving sidebands at f_c ± 2f_I, f_c ± 2f_II and f_c ± (f_I ± f_II).
- **Second harmonic.** (2/π)·sin(2 arccos s)·cos 2φ = (4/π)·s·√(1 − s²)·cos 2φ.
  This puts the subcarriers and EFM as sidebands of 2f_c. With s = 0 the
  even harmonics vanish, as for any 50 % duty cycle.
- **Intermodulation in the baseband.** The cubic term of arcsin gives,
  for two subcarriers of amplitude a, a line at 2f_I − f_II = 1.79 MHz
  (and 2f_II − f_I = 3.32 MHz) of amplitude a³/8, that is a²/8 relative
  to each subcarrier: −58 dB at −26 dB and −66 dB at −30 dB. With EFM the
  same term mixes the EFM into the subcarrier band; its level is computed
  from the stream below ("EFM in the subcarrier band").

### Where a level is measured (decision 5)

"In the recorded frequency spectrum" is read as the spectrum of b(t) on the
cut pit pattern, D4: before the readout MTF, independent of radius and
player. A level is the ratio of two spectral components of b:

- the subcarrier line (unmodulated subcarriers, silent audio) or the EFM
  band;
- the carrier line, with the video carrier unmodulated (constant
  frequency) and the other signals present.

The carrier is measured in the same spectrum, as an analyser sees it. Its
line is (4/π)·E[√(1 − s²)], slightly below 4/π. Measuring against 4/π
instead (s = 0) would change the analogue level by 0.043 dB at −26 dB and
0.017 dB at −30 dB.

**The recorders' own reference (outliers plan Task 3.1).** Two sources say
where the recorders set the level, and both agree with this reading
([secondary sources](secondary-sources.md)). Philips Technical Review 33
(1973) p. 182: brightness, colour and sound "are combined in an amplitude
ratio of 10 : 2 : 1", and "the amplitude ratio therefore becomes 20 : 2 : 1
after limiting". US 4,683,502 (Pioneer): the subcarriers are "set at
around one tenth the video carrier level, and may be further lowered by
6 dB by passage through the limiter", and the EFM is added "to about one
tenth the level of the video main carrier" before the limiter.
Bouwhuis et al. (1985), in Braat's and Immink's chapters, agree: a
"typical value of the factor ε, the relative strength of the sub-carrier,
is 0.10 (−20dB level)" in the drive (p. 55); the subcarriers are "linearly
added to the output of the video fm modulator and then applied to a
limiter", and their level "is −26 dB below the unmodulated video carrier"
(p. 233, beside the spectra of Figs. 7.2 and 7.8); and the EFM, "low-pass
filtered … pre-emphasis … added", goes to the same pulse-width input
(pp. 234–235, Fig. 7.7). The book does not itself state the 6 dB step. Its
duty-cycle swing of the pits, "between 45% and 55%" (p. 199), lies between
the D4 reading (both subcarriers at −26 dB: ±6.4 % at peak) and the sum's
(±3.2 %), nearer the former; that is too loose to count. Isailović,
*Videodisc Systems* (1987), states the step: the carriers are "chosen about
26 dB below that of the unmodulated main carrier. Because of the effects
of the limiter on the spectrum… these amplitudes should be 6 dB higher
before limiting: 20 dB below the unmodulated carrier" (p. 236), and
"Components that are on only one side of the video or audio carriers are
reduced 6 dB in the limiting process" (p. 255). Pioneer's service magazine
agrees (*Tuning Fork* No. 6, p. 50: "The adding rate of video carrier and
sound carriers has been set at 10:1"; Fig. 5 dimensions them 26 dB below).
So does Bögels of Philips (1976): "the audio carrier's amplitudes before
limiting are chosen 20 dB below that of the unmodulated main carrier"
([secondary sources](secondary-sources.md#philips-papers-on-the-optical-video-disc-19741979)).

**The EFM's level in the source paper.** Immink, Hoogendijk & Kahlman
(1983) p. 547: "The level of the digital audio signal with respect to the
main carrier is approximately -22 dB", with no detector or bandwidth; the
same paper sets the sound carriers at −26 dB "relative to the main
carrier" (p. 544), and its Fig. 9a draws the EFM flat to 1.75 MHz about
5 dB above them. Read as a level before the limiter, −22 dB is −28 dB on
D4 by the 6 dB step. The model's own drive, at −27 dB on D4 by Figure 25
read in rms power, is −21.5 dB re the carrier in 30 kHz at 446 kHz
(a_E² · P_RBW · 2, from the register's a_E and P_RBW); a peak or
quasi-peak reading would put it at −23.7 to −24.0 dB. The paper's
"approximately" does not separate these, though rms is the nearer. Pioneer
(*Tuning Fork* No. 8, p. 23): the EFM is "a little higher than the analog
sound carriers", as the standard's −27 and −30 dB have it. Isailović 1987
p. 384 gives −26 dB, citing Immink, probably the sound carriers' figure. A line set
at −20 dB in the Figure 22 sum is the −26 dB line of the pit pattern: the
closed form below gives −6.00 dB for that step (−6.01 dB at −30 dB, and
−6.02 dB for the EFM, whose carrier line is 4/π and EFM part 2/π of the
sum's 1 and 1). Reading §7.2.2's −26 dB as the sum's level would therefore
record every line 6 dB below the standard's figure, which the sources
exclude. Reading it on the read signal would make the recorded level
depend on the radius or speed it was set at, by −1.9 dB (CAV 145 mm) to
−11.9 dB (CLV 10.1 m/s) through the IEC reference readout
(`scripts/audio_efm_derivations.py level-readings`).

### Analogue level: closed form

With silent audio, θ_I and θ_II advance at incommensurate rates, so the
subcarrier line amplitude is an average over two independent uniform
phases:

```
A_I = (2/π) · β₁(a_A),     β₁(a) = 2·E[ arcsin(a·(cos θ_I + cos θ_II)) · cos θ_I ]
A_c = (4/π) · E[ √(1 − a²·(cos θ_I + cos θ_II)²) ]
L_A = 20·log₁₀(A_I / A_c) = 20·log₁₀( β₁ / (2·E[√(1 − s²)]) )
```

To first order, β₁ = a and the mean is 1, so a_A = 2·10^(L_A/20). The
series gives β₁ = a + 3a³/8 + … for two tones. The exact a_A solves the
equation above, with the expectations by quadrature on a 512 × 512 grid
(exact to rounding for these smooth periodic functions):

| L_A | First-order a_A (its level) | Exact a_A |
|-----|-----------------------------|-----------|
| −26 dB | 0.100237 (−25.923 dB) | 0.099367 |
| −30 dB | 0.063246 (−29.970 dB) | 0.063025 |

**Numerical check (acceptance of Task 1.3).** A synthetic pit train:

- carrier at 514.8 fH = 8.1 MHz, unmodulated;
- both subcarriers unmodulated at the exact a_A;
- every edge solved from cos φ = s by Newton's method to 10⁻²² s;
- line amplitudes integrated exactly from the edges over 20 lines, a
  common period of all three frequencies.

It gives −26.0000 dB and −30.0000 dB for both channels, so the closed form
and the numerical spectrum agree to better than 10⁻⁴ dB. The limit was
0.05 dB. The script is `scripts/audio_efm_derivations.py levels`.

**With EFM present.** The EFM changes both expectations. The subcarrier's
small-signal gain becomes E[1/√(1 − s_E²)], and the carrier E[√(1 − s_E²)],
where s_E = a_E·e. With σ_E = a_E·rms(e) ≈ 0.24 on digital silence, that
raises the analogue level by about σ_E², +0.5 dB. So on a run with EFM,
a_A is solved with the expectation taken over the digital-silence
distribution of s_E as well ("Levels with EFM" below). The two-tone value
above is not used.

### EFM level

Figure 25 reads the EFM on a spectrum analyser with a 30 kHz resolution
bandwidth, in 400–500 kHz, during digital silence, against the carrier
line. To first order the EFM part of b is (2/π)·a_E·e(t), and the carrier
line's power is (4/π)²/2. So

```
L_E = 10·log₁₀( a_E² · P_RBW / 2 ),     a_E = √( 2·10^(L_E/10) / P_RBW )
P_RBW = max over f₀ ∈ [400, 500] kHz of ∫ G_e(f)·|R(f − f₀)|² df
```

- G_e is the one-sided power spectral density of e.
- R is a Gaussian filter with a −3 dB width of 30 kHz.
- The detector is **rms power** (declared). The Figure 25 detector is not
  stated. Computed on the reference digital silence through a Gaussian
  30 kHz RBW and a 30 kHz VBW, at the band's maximum
  (`scripts/audio_efm_derivations.py level-readings`; outliers plan
  Task 3.1), against rms:

  | Detector | Digital silence | Programme |
  |----------|-----------------|-----------|
  | Sample, log-averaged | −1.48 dB | −1.92 dB |
  | Sample, median | +0.05 dB | −1.41 dB |
  | Positive peak, max hold 10 / 100 sweeps | +2.36 / +2.48 dB | +4.57 / +6.48 dB |
  | Quasi-peak (CISPR band B time constants) | +2.16 dB | +4.15 dB |

  Digital silence repeats frame for frame, so in 30 kHz it is a few lines
  7350 Hz apart, not noise: a log-averaged display reads it 1.5 dB low
  (not the 2.5 dB of Gaussian noise), and a peak 2.4–2.5 dB high. A
  detector that reads low would put more EFM on the disc (a_E up to 1.19
  times larger, |s| on silence up to 0.96), one that reads high less, by as
  much.

For the pinned videosynth's NTSC digital silence (60 frames;
`scripts/audio_efm_derivations.py efm-level` on the reference of "Levels
with EFM" below, 1 703 772 t-values):

| E2 low-pass | P_RBW (peak at 446 kHz) | a_E for −27 dB |
|-------------|-------------------------|----------------|
| Figure 23 netlist, ω = 1 at 1.7302 MHz ([E2](e02-efm-signal-shaper.md)) | 1.052 × 10⁻³ | 1.947 |

The spectrum's shape agrees with Figure 25: highest at low frequency,
lobed, and falling to the low-pass edge. In 30 kHz relative to the carrier:

| f | 50 kHz | 100 kHz | 200 kHz | 446 kHz | 600 kHz | 1 MHz | 1.7 MHz | 1.9 MHz |
|---|---|---|---|---|---|---|---|---|
| Level | −21.2 | −27.4 | −24.7 | −27.0 | −36.5 | −52.0 | −45.9 | −71.5 dB |

The arcsin raises the EFM's effective gain by about σ_E²/2 (+0.27 dB) over
this first-order value, and the subcarriers change it by about a_A²
(+0.03 dB). Under decision 5, a_E is therefore solved for the level on the
D4 pit pattern, below. a_E is a constant derived once from the reference
digital-silence stream, not recomputed per run: §13.1.5 defines the level
during digital silence, and programme material is then recorded at that
gain.

### Levels with EFM

On a run with EFM, a_A and a_E are solved together for both levels, on
statistics of a reference digital-silence stream (decided with the user):

- **The reference.** `tests/functional/projects/ntsc_efm_digital_silence_videosynth.yaml`,
  60 frames of programme area with a silent pair 0 recorded as EFM audio
  (1 703 772 t-values), from the pinned videosynth.
  `scripts/audio_efm_derivations.py efm-statistics` shapes it with its own
  FFT realisation of H_E and gives:
  - P_RBW = 1.052320 × 10⁻³, at 446 kHz (register `S6.efm_reference`);
  - |e| as the rms value of each of 64 equal-probability bins, after the
    filters have settled (peak 0.359, rms 0.130). The bins reproduce E[e²]
    exactly and E[e⁴] to 0.2 %.

  Both are committed as constants (`recording_signal_combiner.cpp`). The
  stream itself is generated media, so it is never committed.
- **The closed forms.** With x = a_A·(cos θ_I + cos θ_II) + x_E,
  x_E = a_E·e, the phases uniform (a 64 × 64 periodic rule, exact to
  rounding for a_A ≲ 0.1) and e = ±|e| over the bins:

  ```
  C  = E[√(1 − x²)]                    (carrier line, re 4/π)
  β₁ = 2·E[arcsin(x)·cos θ_I]          (subcarrier line, re 2/π)
  G  = E[x_E·arcsin(x)] / E[x_E²]      (the EFM's gain through arcsin)
  L_A = 20·log₁₀( β₁ / (2C) )
  L_E = 20·log₁₀( a_E·G·√(P_RBW/2) / C )
  ```

  G is the projection of arcsin(x) on x_E. Bussgang's theorem gives
  E[1/√(1 − x²)] instead, which is the same for a Gaussian e, but the EFM is
  less peaked (E[e⁴]/E[e²]² = 2.37, against 3), and that gain reads 0.06 dB
  high: on the pit pattern its a_E gave −27.078 dB. An exact computation of
  the arcsin baseband in the time domain (the script's e, both subcarriers,
  a Welch spectrum) agrees with the projection to 0.006 dB.
- **The solve.** a_A by false position on L_A with a_E held, then a_E on
  L_E with a_A held, in turn until neither moves by 10⁻¹³ (three or four
  rounds, about 0.1 s). The brackets keep 2a_A + a_E·max|e| below the
  calibration's |s| < 0.999 limit on the bins (`S6.slice_limit`, "Bound on
  |s|" below), and a level that needs more is a validation error. Run
  setup solves once, so `--validate` reports it.

| Levels | a_A | a_E |
|--------|-----|-----|
| −30 dB analogue, −27 dB EFM | 0.059260 | 1.836891 |
| −27 dB EFM, no analogue audio | — | 1.843791 |
| −29 dB analogue, −26 dB EFM (the tolerances' upper ends) | 0.065420 | 2.031726 |
| First order (for comparison) | 0.063246 | 1.947 |

**Measured on the pit pattern (plan Task 4.4 acceptance).**
`tests/functional/test_efm_disc_output.cpp` runs the run's own S6 stages
(A1–A4 with the silent WAV, E1–E2 with the reference stream) and S7 over
all 60 frames, with the video replaced by the carrier at blanking,
514.8 fH, so that its line stands alone. From the edges:

| Level | Measured | Requirement |
|-------|----------|-------------|
| EFM, peak over 400–500 kHz in a 30 kHz Gaussian RBW (rms), re the carrier line | −27.016 dB at 446 kHz | −27 ± 0.1 dB (plan); ±1 dB (§13.1.5) |
| Subcarrier I line, re the carrier line | −30.0006 dB | −30 ± 0.1 dB; ±1 dB (§13.4) |
| Subcarrier II line | −30.0006 dB | as I |

The lines are integrated exactly from the edges over 4 ms–2.001 s. The EFM
band is a Welch spectrum of the pit pattern averaged over cells of 2/Fm
(2²⁰-cell Hann segments, half overlapping, the cell average's sinc
response divided out).

**EFM in the subcarrier band.** The arcsin's cubic term mixes the EFM into
the subcarriers' neighbourhood, and the low-pass's stop band passes a little
of it directly. On digital silence (the script's time-domain computation):
in 30 kHz, relative to each subcarrier line, −44 dB at 100 kHz from it and
−47 dB (I) or −50 dB (II) at 200 kHz, against below −190 dB without EFM.
On the pit pattern (plan Task 5.2, "Verification" below) it measures
−42.8/−44.0 dB (I, 100 kHz below/above), −44.1/−43.1 dB (II), and
−46.1 dB (I) and −46.9 dB (II) at 200 kHz below. Phase 6 measures its
effect as analogue noise with EFM on.

### The audio floor with EFM (outliers plan Task 2.6)

On digital silence, the EFM sets the floor in the demodulated audio by
amplitude-modulating the subcarriers. Expand arcsin(a_A·u + x_E) in a_A,
with u = cos θ_I + cos θ_II and x_E = a_E·e kept exact:

```
b = (2/π)·[arcsin x_E + a_A·u·g + (a_A²/2)·u²·k + …]
g = 1/√(1 − x_E²),   k = x_E/(1 − x_E²)^{3/2}
```

- **On a subcarrier's own line**, g is AM, which an FM demodulator
  ignores.
- **On the other subcarrier**, g's sidebands at Δ ∓ ν fall at f_I ± ν,
  with Δ = f_II − f_I = 32.5 fH = 511.36 kHz. That is phase noise
  `S_φ(ν) = [S_g(Δ − ν) + S_g(Δ + ν)]/(4Ḡ²)`, Ḡ = E[g], which does not
  depend on a_A.

Through the frequency demodulator (ν²), the §8.3 de-emphasis and
20 Hz–20 kHz, against a 100 % sine of (100 kHz)²/2:

```
AU4 = ∫ ν²·S_φ(ν) / (1 + (2πν·t₁)²) dν / (10¹⁰/2)
```

Digital silence repeats frame by frame, so S_g has lines at n·7350 Hz. The
floor is therefore a set of tones at |Δ − n·7350 Hz|, the same in both
channels:

| n | 69 | other lines |
|---|----|-------------|
| Tone | 4213.6 Hz | 3136.5, 11 563.8, 10 486.1, 18 913.6 Hz |
| \|g_n\|/Ḡ | 1.21·10⁻² | — |

The other terms are much smaller:

- **The cubic term alone** (g ≈ 1 + x_E²/2, ∝ a_A·a_E²) gives 1.4 dB less
  than the exact g. With σ_E ≈ 0.24, the higher powers of x_E count.
- **The EFM alone** in the subcarrier band (∝ 1/a_A²) is −105 dB.
- **The a_A² terms** are −118 dB or below.

The floor without EFM is added to this, taken from the analogue-only disc
(−88.9 / −84.0 dB at a_A = 0.099367) and scaled as additive interference
by (0.099367/a_A)².

`scripts/audio_efm_derivations.py audio-floor` computes this from the
run's `.efm` (the audio programme's Silence section, through this note's
Figure 23/24 shaper). Against the reference demodulator (I / II):

| Run | a_A, a_E | Predicted | Measured |
|-----|----------|-----------|----------|
| −30 dB analogue, −27 dB EFM | 0.059260, 1.836891 | −71.47 / −71.03 dB | −71.57 / −71.15 dB |
| Analogue −31 dB | 0.052851, 1.838307 | −71.40 / −70.86 dB | −71.53 / −70.98 dB |
| EFM −28 dB | 0.059998, 1.654920 | −73.40 / −72.74 dB | −73.49 / −72.84 dB |
| t₂ 5.1 µs | 0.059260, 1.836891 | −71.79 / −71.31 dB | −71.88 / −71.41 dB |

Every prediction is within 0.13 dB. That is inside the outliers plan's
acceptance: 1 dB at nominal and 0.5 dB at the Task 8.2 edges. Against
nominal, the analogue edge changes the floor by +0.07 dB (measured
+0.04 dB): the floor does not follow the subcarrier level. On programme
EFM, which does not repeat, the lines spread into a continuous floor.

### Bound on |s|

- With digital silence and silent audio: |s| ≤ 2·0.0593 + 1.837·0.359 =
  **0.78**, a duty cycle of 0.21–0.79 (measured: 0.75 on the reference).
- Analogue audio only: |s| ≤ 2·0.0994 = 0.20.
- Programme EFM peaks higher than silence. On the 11 s disc of
  `tests/functional/projects/ntsc_audio_efm_round_trip_videosynth.yaml`
  (plan Task 5.2; the script's FFT shaper on its `.efm`), e peaks at 0.359
  in the lead-in and on digital silence, but at 0.45–0.50 under tones,
  a sweep, a multitone and even the lead-out's silent subcode, with the
  rms unchanged (0.120–0.130). With the actual subcarrier phases, |s|
  reaches **0.988**: above 0.95 in 31 excursions, above 0.9 in 370, never
  at 1. The worst case over all NRZ sequences (a_E·‖h_E‖₁ ≈ 3) is not
  reachable under the EFM rules, so no static bound is useful.
- S6 does not limit s at run time (decided with the user, outliers plan
  Task 1.2). Where |s| reaches the carrier's peak, cos φ = s has no
  solution about that peak: the pit (s near +1) or the land (s near −1)
  there vanishes and its two neighbours merge, as a real recorder would
  cut them. S7 cuts that (S7 note, "Past the carrier's peak") and the run
  summary counts the vanished pits and lands. Programme EFM at the IEC
  levels reaches 0.988 and does not merge. Six tolerance edges pass 0.999
  and three of them vanish features: `efm_level_db` −26 (131 in 11 s),
  `analogue_level_db` −29 (3) and `pre_emphasis_t2_us` 4.9 (1), with no
  measurable change in the audio or the EFM (metrics, "Tolerance sweep
  with audio and EFM").
- The one limit left is the level calibration's (`S6.slice_limit`,
  declared): the closed forms above hold only while no pit or land
  vanishes, so the amplitudes are solved where |s| stays below 0.999 on the
  reference statistics, 2a_A + a_E·max|e| over the 64 bins. A level pair
  that needs more is refused by validation. A programme whose |s| passes 1
  while its digital silence does not is recorded, and its levels are still
  those of its silence.

### Solving a_A for a level

The level the key asks for is solved exactly for a_A, not taken to first
order: L(a) above is increasing in a, so a is found by false position with
the Illinois modification on (0, a_max], to a bracket of 10⁻¹⁴·a.
a_max = 0.4995 is the largest amplitude for which 2a stays below the
calibration's |s| < 0.999 limit, and L(a_max) = −9.25 dB is therefore the highest level
S6 can record without EFM: above the key's range, which ends at −10 dB, so
every level the key accepts can be recorded. By symmetry, cos θ_j = cos θ_{512−j}, so the
512 × 512 rule needs only 257 × 257 points, weighted 1 at j = 0 and 256 and
2 between. arcsin is formed as arctan(x/√(1 − x²)) with the portable
arctangent, so the solve is the same on every host.

### Levels for the run (decision 4)

If the run has any EFM input, audio or data, the analogue default is
−30 dB (§13.4) for the whole run, gaps included. Otherwise it is −26 dB
(§7.2.2). The ±1 dB tolerance is checked against whichever default applies.

### Implementation

`src/recording_signal_combiner/recording_signal_combiner.cpp`:
`AnalogueSubcarrierLevelDb` and `AnalogueSubcarrierAmplitude` (the level
and its solve without EFM),
`ReferenceEfmStatisticsFor` (each standard's reference P_RBW and 64 bins),
`LevelsWithEfmDb` and `RecordingAmplitudesFor` (the levels with EFM and the
joint solve, on the run's reference), the video-only
`PassThroughSignalCombiner`, and `SliceLevelCombiner`, which pulls DA2 from
A4 and DE2 from E2 for each D3 block, forms s and s′ with the portable sine
and cosine, and turns each EFM transition into a `SliceBreak`: s there,
with the subcarrier term from its cubic Hermite interpolant between the
samples, and the one-sided slopes. `src/pipeline/audio_chain.cpp` builds
the stages: the pass-through with neither input, so a video-only RF is
byte-identical to the RF before the audio stages existed. Video-only and
audio-only RF are byte-identical to the previous build's (disc and carrier
diagnostic, with a 1 kHz tone and with silence). Run setup solves the
amplitudes once (`PreparedRun::amplitudes`).

## Parameters

| Register row | Value |
|--------------|-------|
| `S6.slice_level` | s as above; 0 with neither input |
| `S6.analogue_level` | −26 dB, or −30 dB with EFM; ±1 dB |
| `S6.efm_level` | −27 dB ± 1 dB |
| `S6.a_A` | solved for the level: 0.099367 (−26 dB) or 0.063025 (−30 dB) without EFM; 0.059260 at −30 dB with EFM at −27 dB; at most 0.4995 (−9.25 dB) without EFM, derived |
| `S6.a_E` | solved with a_A: 1.836891 at −27 dB with −30 dB analogue, 1.843791 without analogue audio (1.947 first order), derived |
| `S6.efm_reference` | P_RBW = 1.052320 × 10⁻³ and 64 bins of \|e\| from the reference digital silence, derived |
| `S6.level_reference` | line ratio on D4, carrier in the same spectrum (declared, decision 5) |
| `S6.efm_detector` | 30 kHz Gaussian RBW, rms power, peak over 400–500 kHz (declared) |
| `S6.slice_limit` | \|s\| < 0.999 on the reference statistics, for the level calibration only (declared) |

## Assumptions and approximations

| Assumption | Effect |
|------------|--------|
| The video carrier is a sinusoid before the limiter | The arcsin non-linearity and its intermodulation follow from it. A triangle carrier would give a linear baseband. No source states the modulator's waveform, and S5 already models cos φ |
| The subcarrier and EFM phases are independent of each other and of the carrier | Used only in the level expectations. Their frequencies are incommensurate, and the numerical check confirms the result to 10⁻⁴ dB |
| The EFM's gain through arcsin is its projection on x_E, over the reference's amplitude distribution | Agrees with an exact time-domain computation to 0.006 dB; measured on D4 at −27.016 dB |
| The levels are calibrated on one reference digital-silence stream | §13.1.5 defines the level during digital silence; programme EFM is recorded at that gain |

## Input/output contract

- **In:** D3 (φ, f) from S5; DA2 from A4 when audio is named; DE2 from E2
  when EFM is named.
- **Out:** D3 with s and s′ at Fm (s′ the right-hand slope), and a
  `SliceBreak` for each EFM transition (its interval and fraction, s, and
  the one-sided s′), which S7 needs to interpolate s across the kink in e′
  (E2 note). With neither input, s ≡ 0 and s′ ≡ 0, and φ passes through
  unchanged.

## Project YAML block

`recording_signal_combiner`:

| Key | Type | Default | Range | IEC tolerance |
|-----|------|---------|-------|---------------|
| `analogue_level_db` | float | −26, or −30 if the run has EFM | −60 to −10 | default ± 1 |
| `efm_level_db` | float | −27 | −60 to −10 | −28 to −26 |

`analogue_level_db` needs `input.audio_pair`, and `efm_level_db` needs
`input.efm_path`.

## Ideal setting

Pass-through when neither input is named. Otherwise the levels above, at
their IEC nominal values.

## Verification

- Unit tests (`tests/unit/test_recording_signal_combiner.cpp`):
  - s and s′ for given θ against the formulas, with the EFM term and its
    breaks (the subcarrier term at a break from its Hermite interpolant);
  - s ≡ 0 with neither input (identity on D3);
  - s past the peak (−1.2) passed through unchanged, for S7 to cut;
  - the a_A solve against the table above (to 5 × 10⁻⁷), the level it
    gives back (to 10⁻⁹ dB), the first-order −25.923 dB, and the refusal
    above −9.25 dB, with −10 dB accepted;
  - with EFM, both levels given back to 10⁻⁹ dB, the EFM-only solve, the
    unchanged solve without EFM, and the refusal of −20 dB EFM.
- Functional (`tests/functional/test_audio_disc_output.cpp`): on a 1 kHz
  tone, the tap's |s| peaks between 0.19 and 2a_A; a disc run with audio
  differs from the same run without it, and is byte-identical across
  thread counts and from its resolved project.
- Functional (`tests/functional/test_efm_disc_output.cpp`): the levels on
  the pit pattern above; a disc run with EFM differs from the same run
  without it, and is byte-identical across thread counts and from its
  resolved project.
- Independent check (plan Task 5.2 and 5.4; `scripts/verify_stages.py`,
  see `scripts/audio_efm_checks.py`). The ideal disc at CAV 55 mm
  records 10 frames of the Silence section of
  `tests/functional/projects/ntsc_audio_efm_round_trip_videosynth.yaml`,
  with every video sample replaced by blanking so that the carrier is the
  8.1 MHz line. Each line is integrated exactly from the D4 edges,
  Hann-weighted, and set against this note's closed form (the Fourier
  series of b, by a 256 × 256 quadrature over the two phases, a_A solved
  for the level independently of the code). Without EFM (−26 dB,
  a_A = 0.099367):

  | Line | f | Measured | Closed form |
  |---|---|---|---|
  | Subcarrier I, II | 2.301136, 2.812500 MHz | −26.0000 dB | −26.0000 dB |
  | 2f_I − f_II, 2f_II − f_I | 1.789773, 3.323864 MHz | −84.0418 dB | −84.0417 dB |
  | f_c ± 2f_I, f_c ± 2f_II | 3.4977, 12.7023, 2.4750, 13.7250 MHz | −58.0420 dB | −58.0420 dB |
  | f_c ± (f_I + f_II), f_c ± (f_II − f_I) | 2.9864, 13.2136, 7.5886, 8.6114 MHz | −52.0432 dB | −52.0431 dB |
  | 2f_c ± f_I | 13.8989, 18.5011 MHz | −26.1302 dB | −26.1302 dB |

  (The baseband products are a³/8-order, −84 dB re the carrier, which is
  −58 dB re each subcarrier, as the first-order estimate above gives.)
  With EFM (−30 dB and −27 dB): subcarriers I and II at −30.0005 and
  −30.0006 dB. The EFM level, by `scripts/efm_measure.py` as Figure 25
  measures it, is −27.015 dB at 446 kHz (tolerance ±0.1 dB). The EFM
  beside the subcarriers is above ("EFM in the subcarrier band").

## Diagnostic tap

`recording_signal_combiner`: s at Fm (`float64`, unit `carrier amplitude =
1`), from the D3 stream after S6. It can be written without audio (s = 0),
and in a carrier-diagnostic run.

## Open items

- Panter pp. 542–543 (read on loan) gives the spectrum of double-edge PWM
  of a pulse train, eq. 17-113: the k-th harmonic's first-order sidebands
  carry cos(kω_rτ/2) and its second-order ones sin(kω_rτ/2). At a 50 % duty
  cycle the fundamental therefore has no f_c ± f_a lines and the second
  harmonic has them, as the derivation above and Bouwhuis et al. p. 54 have
  it. It names no carrier waveform used by the recorders.
- **The pit pattern's effect on the video (Phase 6, AV1 refuted on disc
  RF).** The level derivation treats the subcarriers and EFM as moving the
  carrier's edges symmetrically, which an FM demodulator ignores. That holds
  for the carrier alone (the carrier diagnostic: no change), not for the
  cut pattern. Its second harmonic carries the subcarriers at 2f_c ± f_I
  and 2f_c ± f_II, −26.1 dB (the lines table), and the nearest, 13.90 MHz,
  is inside the readout's pass band at 145 mm: there the video's picture
  difference rises by about 1.1 IRE with audio, in ld-decode and in the
  reference demodulator alike. And with analogue audio and programme EFM
  together, |s| reaches 0.988, where the carrier line falls by up to 16 dB:
  single frames then change by up to ±2 IRE in level and 25 ns in chroma
  timing on every disc. Both follow from the spectrum above at the
  standard's levels. On real discs (outliers plan Task 3.4,
  [metrics](../ntsc-round-trip-metrics.md#levels-bler-and-products-on-real-discs-outliers-plan-phase-3))
  the second-harmonic products are seen, 2–11 dB below the model beyond
  65 mm, but their effect is not: the captures' blank lines are cleaner
  than the model's ideal disc with EFM, and the carrier falls only
  0.0–0.4 dB on EFM peaks, against 2.7 dB. Either real discs' slice levels
  are shallower (their EFM reads 1.7–4.2 dB low against their
  subcarriers), or their readout of the duty cycle is unlike the linear
  model's. The second is tested: 0.4 µm phase pits match the carrier on
  EFM peaks (−0.31 dB), but every phase-pit readout leaves the blank
  lines noisier than the stripes, so the video effect is not the
  readout's ([HLD open-points plan](../hld-open-points-plan.md)
  Task 5.4).
- **Declared: the Figure 25 detector.** The analyser detector behind
  Figure 25 is not stated. rms power is declared (decision 6), and the user kept it after the sources below were
  read: the source paper's "approximately -22 dB" lies nearer the rms
  reading. A peak or quasi-peak detector would record the EFM 2.2–2.5 dB
  lower ("EFM level"), part of the 1.7–4.2 dB by which real discs' EFM
  reads low against their subcarriers (outliers plan R2). Bouwhuis et al.
  (1985), Immink, Hoogendijk & Kahlman (1983, all three versions), the
  Philips and Pioneer patents, Pioneer's *Tuning Fork*, Bögels (1976) and
  Kenney & Hoogendijk (1974) state no
  detector, bandwidth or "digital silence" ("The EFM's level in the source
  paper" above). Vaanholt (1982) mentions a spectrum analyser on p. 356
  (seen only as a search hit); a statement there would reopen decision 6.
- The recorder's J2 compensation cancels the video FM's second-order
  sideband in the EFM band on NTSC discs with EFM. Immink, Hoogendijk &
  Kahlman (1983) p. 545: "By means of a squarer circuit and bandpass
  filtering the second harmonic is generated. This frequency-doubled chroma
  signal is now added with the correct phase and amplitude to the original
  composite video signal", citing C.H. Coleman, US 4,052,740 (Ampex, 1977,
  "virtually zero"). Philips' own form adds the first-order lower sideband
  before the symmetrical limiter (E. de Boer, US 4,223,282). No depth in dB
  is stated. IEC 60857 does not mention it, and the model leaves it out by the user's
  decision (outliers plan, accepted deviations): what it would remove
  on the ideal disc is below every capture's error rate.
- Real discs' recorded subcarrier level, read from the carrier's AM
  (outliers plan Task 3.1): within 0.1–1.1 dB of −30 dB on Bambi,
  Cinderella, The Great Pyramid and Dolby; about −28 to −29 dB on GGV1069
  (−26 dB specified), on all five captures.

## PAL (IEC 60856)

Implemented ([PAL plan](../pal-parity-plan.md) Phases 4 and 5). A PAL run
with `input.audio_pair` records the subcarriers at −26 dB with
a_A = 0.099367 (Task 4.4); one with `input.efm_path` records the EFM alone
at −27 dB with a_E = 1.835808, solved by run setup on the PAL reference
statistics (Task 5.4); one with both is refused at validation (Task 5.1).
`ReferenceEfmStatisticsFor` holds each standard's reference, and run setup
and the stage builder pass the run's to `RecordingAmplitudesFor`; the NTSC
values and the arithmetic on them are unchanged.

### Physical process

As NTSC, with one difference: a PAL disc carries the analogue subcarriers
or the EFM, never both (IEC 60856 Amendment 2 §13.4).

### Sources

- IEC 60856-1986 §7.2.1: symmetrical double-edge pulse-width modulation,
  citing Panter p. 542, as IEC 60857 §7.2.1.
- §7.2.2: subcarrier level −26 ± 1 dB "in the recorded frequency
  spectrum" re the unmodulated main carrier.
- IEC 60856 Amendment 2:
  - §13.1.5: EFM −27 ± 1 dB "when no audio signal [is] present during
    digital silence (see figure 26)";
  - §13.4: "The analogue audio subcarriers shall not be recorded (status
    code 0010, see appendix C)". IEC 60857 Amendment 2 §13.4 instead sets
    them to −30 ± 1 dB;
  - Figure 23: video FM and the filtered EFM summed, then limited; no
    audio branches;
  - Figure 26: the EFM read at 400–500 kHz, RBW and VBW 30 kHz, against
    the unmodulated carrier; no F.M. audio lines;
  - C.1: mode 2 (X41–X44 = 0010) is "Audio subcarriers off" (IEC 60857
    Amendment 2: "Future use").
- IEC 60856 §9.2.2: the carrier at blanking is 7.1 MHz ± 50 kHz.

### Model and equations

**Slice level.** As NTSC, with at most one of the two terms:

| PAL inputs | s(t) | Levels |
|------------|------|--------|
| Neither | 0 (the video-only pass-through) | — |
| `input.audio_pair` only | −a_A·(cos θ_I + cos θ_II) | analogue −26 ± 1 dB |
| `input.efm_path` only | −a_E·e(t) | EFM −27 ± 1 dB |
| Both | refused at validation | — |

**The exclusivity rule (Amendment 2 §13.4).** A PAL project that names
both `input.audio_pair` and `input.efm_path` is a validation error,
naming both keys and citing IEC 60856 Amendment 2 §13.4. It is not a
tolerance: §13.4 sets no level whose edge a sweep could cross, it forbids
a combination. `allow_out_of_tolerance` therefore cannot waive it,
whatever it lists. NTSC keeps its rule (both inputs, analogue at −30 dB).
Decision 4's "−30 dB if the run has EFM" never applies on PAL, and
`analogue_level_db` defaults to −26 dB on every PAL run that has it. The
validator (`ValidateAudioAndEfmInputs`) applies the rule wherever the
standard's `LaserVisionValues.analogue_audio_with_efm` is false, with the
message

```
Project validation error: input.audio_pair and input.efm_path are both set,
but on a PAL disc with EFM the analogue audio subcarriers shall not be
recorded (IEC 60856 Amendment 2 §13.4); remove one of them.
allow_out_of_tolerance cannot waive this rule
```

and then skips the analogue level's tolerance, which has no value to be
checked against on such a disc.

**The recorded waveform.** The Fourier series of b in φ and s is exact
for any carrier waveform cos φ, so it holds at PAL's carrier unchanged.

**Analogue level at PAL's carrier.** The closed form

```
L_A = 20·log₁₀( β₁(a_A) / (2·E[√(1 − s²)]) )
```

contains no frequency. It needs only that, over the measurement, the
subcarrier phases are jointly uniform and independent of the carrier. On
PAL, f_I : f_II = 43.75 : 68.25 = 25 : 39, so the first joint term that
survives the time average is of order 25 + 39 = 64 in the phases
(NTSC 9 : 11, order 20), negligible at a ≈ 0.1. With the carrier at
blanking, 7.1 MHz = 454.4 fH, a harmonic n of the carrier coincides with
the carrier line through the subcarriers only if
(n − 1)·454.4 = k·43.75 + l·68.25; times 20, (n − 1)·9088 = 875k + 1365l,
and gcd(875, 1365) = 35 does not divide 9088·(n − 1) below n = 36. So
a_A for −26 dB is the NTSC value, **0.099367**.

**Numerical check (plan Task 4.4 acceptance).** The NTSC check redone at
PAL frequencies: carrier 454.4 fH = 7.1 MHz unmodulated, subcarriers
43.75 fH and 68.25 fH at a_A = 0.099367, every edge from cos φ = s by
Newton's method to 10⁻²² s, the lines integrated exactly from the edges
over 20 lines (a common period: 9088 carrier cycles, 875 and 1365
subcarrier cycles). Subcarrier I and II: **−26.0000 dB**, re the carrier
line in the same spectrum.

The same check runs on the model itself as a unit test
(`CutPitPatternLevelTest`, both standards): A4 on silence, S6 at the solved
a_A and S7 cutting the unmodulated carrier at blanking, with the lines
integrated exactly from S7's edges over the same 20 lines. PAL reads
−26.000000 dB on both subcarriers (NTSC −26.00001 and −26.00002 dB), and
2f_I − f_II reads −84.04 dB, each within the 10⁻⁴ dB acceptance (0.01 dB
for the third-order line).

The same run gives the other lines at the NTSC levels, at PAL
frequencies (re the carrier line):

| Line | f (PAL) | Level |
|------|---------|-------|
| Subcarrier I, II | 0.683594, 1.066406 MHz | −26.0000 dB |
| 2f_I − f_II, 2f_II − f_I | 0.300781, 1.449219 MHz | −84.0417 dB |
| f_c ± 2f_I | 5.7328, 8.4672 MHz | −58.0420 dB |
| f_c ± (f_I + f_II), f_c ± (f_II − f_I) | 5.3500, 8.8500, 6.7172, 7.4828 MHz | −52.0431 dB |
| 2f_c ± f_I | 13.5164, 14.8836 MHz | −26.1302 dB |

(2f_c − f_II is 13.1336 MHz.)

**EFM-only level.** With a_A = 0 the closed forms of "Levels with EFM"
reduce to x = x_E = a_E·e and

```
C = E[√(1 − x_E²)],   G = E[x_E·arcsin x_E] / E[x_E²]
L_E = 20·log₁₀( a_E·G·√(P_RBW/2) / C )
```

solved for a_E alone. On the NTSC reference this gives 1.843791, the
register's "no analogue audio" value. Figure 26's band, bandwidths and
reference are Figure 25's, so the detector and the measurement are as
NTSC (rms power, Gaussian 30 kHz, peak over 400–500 kHz; declared).

**Can NTSC's reference statistics be reused?** P_RBW and the 64 bins of
|e| are statistics of e(t) = (h_E ∗ u)(t), the shaped NRZ. Each input:

- **The f_bit grid against Fm.** e is a continuous-time signal; the
  statistics are computed by the script's own FFT shaper at 4 points per
  bit, not on the Fm grid. f_bit is 4 321 800 bit/s exactly on both
  standards (E1). Fm does not enter.
- **The filters.** H_E is the same (E2, PAL: all 41 parts and t₁, t₂, t₃
  equal).
- **The carrier.** The closed forms hold no carrier frequency; the
  carrier enters only as its own line, (4/π)·E[√(1 − s²)]. The carrier
  term's sidebands lie at f_c minus the band of s² (up to 4.6 MHz), so
  above 2.5 MHz on PAL with the carrier unmodulated, and 400–500 kHz
  holds the EFM alone. No subcarrier is present to
  add an a_A term.
- **The stream.** Both references are 60 frames of silent pair 0 as EFM
  audio in the programme area from the pinned videosynth. The audio
  symbols are the same zeros; the streams differ in length (2.4 s against
  2.002 s, 2 040 319 against 1 703 772 t-values), and so in the stretch
  of subcode they carry and, through the DSV, in the merging bits.

Only the stream differs, so the question is numerical. Measured with
`scripts/audio_efm_derivations.py efm-statistics` on a PAL
digital-silence stream from the pinned videosynth (the NTSC reference
project with `video_standard_preset: PAL` and the 720×576 75 % bars;
the script reproduces NTSC's committed P_RBW = 1.052320 × 10⁻³ exactly):

| Statistic | NTSC reference | PAL reference |
|-----------|----------------|---------------|
| P_RBW (peak over 400–500 kHz) | 1.052320 × 10⁻³ at 446 kHz | 1.062501 × 10⁻³ at 446 kHz (+0.042 dB) |
| peak \|e\|, rms e | 0.3593, 0.12989 | 0.3593, 0.12999 |
| E[e²] | 1.687147 × 10⁻² | 1.689655 × 10⁻² (+0.15 %) |
| E[e⁴]/E[e²]² | 2.372 | 2.367 |
| 64 bins of \|e\| | — | within 1.45 % of NTSC's (bin 2 of 64), 0.68 % (bin 5), and 0.42 % or less from bin 9 up |
| a_E, EFM alone, −27 dB | 1.843791 | **1.835808** (G = 1.024486, C = 0.970471) |

NTSC's a_E on the PAL stream would record the EFM at −26.958 dB, 0.042 dB
high. That is inside §13.1.5's ±1 dB but outside the plan's ±0.02 dB
acceptance (Task 5.4). **The NTSC statistics are not reused**: PAL has its
own reference stream, `tests/functional/projects/pal_efm_digital_silence_videosynth.yaml`
(60 frames of PAL 75 % bars with silent pair 0 as EFM audio, no pilot
burst), whose P_RBW and 64 bins are committed as the PAL constants of
`ReferenceEfmStatisticsFor`, and run setup solves a_E from them. Rerun on
the pinned videosynth, the script gives the values above exactly.

**Numerical check (plan Task 5.4 acceptance).** On the cut pit pattern
of the whole PAL reference stream (60 frames, from frame 0), E1, E2, S6
and S7 of the run with the carrier at blanking, 454.4 fH = 7.1 MHz
unmodulated, and the levels read as on NTSC (Welch on the pit pattern
binned at Fm/2, the Figure 26 analyser; the lines integrated exactly from
the edges): the EFM reads **−27.0147 dB** at 446 kHz (NTSC, the same
test: −27.0157 dB). At the subcarrier frequencies the coherent lines read
−81.51 dB (43.75 fH) and −114.75 dB (68.25 fH): the EFM's own spectrum
over 2.4 s, no subcarrier (an analogue disc reads −26 dB there).

**Bound on |s|.**

- Analogue audio only: |s| ≤ 2·0.0994 = 0.20, as NTSC.
- EFM only, digital silence: |s| ≤ 1.8358·0.3593 = 0.66.
- EFM only, programme: NTSC's programme EFM peaks at |e| = 0.45–0.50
  (above), which at the PAL a_E is |s| = 0.83–0.92, with no subcarrier
  term; to be measured on the PAL discs (Phase 6).
- The calibration limit `S6.slice_limit` (|s| < 0.999 on the reference's
  bins) admits a_E ≤ 0.999/0.283984 = 3.5178 alone, so the highest EFM
  level PAL can record is −19.44 dB (NTSC reference, EFM alone:
  −19.50 dB). The analogue limit is NTSC's: a_A ≤ 0.4995, −9.25 dB.

### Parameters

| Register row | NTSC | PAL |
|--------------|------|-----|
| `S6.analogue_level` | −26 dB, or −30 dB with EFM; ±1 dB | −26 ± 1 dB; not recorded with EFM (Amendment 2 §13.4) |
| `S6.efm_level` | −27 ± 1 dB | −27 ± 1 dB (Amendment 2 §13.1.5, Figure 26) |
| `S6.a_A` | 0.099367 (−26 dB), 0.063025 (−30 dB), 0.059260 (−30 dB with EFM) | 0.099367 (−26 dB), derived; checked at PAL frequencies |
| `S6.a_E` | 1.836891 with −30 dB analogue, 1.843791 alone | 1.835808 alone (derived, PAL reference) |
| `S6.efm_reference` | P_RBW = 1.052320 × 10⁻³ and 64 bins, NTSC digital silence | P_RBW = 1.062501 × 10⁻³ and 64 bins, PAL digital silence (derived) |
| `S6.exclusive_inputs` | — (both allowed) | `input.audio_pair` with `input.efm_path` is a validation error, not waivable (Amendment 2 §13.4) |

`S6.slice_level`, `S6.level_reference`, `S6.efm_detector` and
`S6.slice_limit` are the same on both standards.

### Assumptions and approximations

As NTSC. The PAL subcarrier phases are jointly uniform to order 64
(above); the levels are calibrated on the PAL reference stream.

### Input/output contract

As NTSC, with at most one of DA2 and DE2. A slice break exists only on an
EFM run.

### Project YAML block

`recording_signal_combiner`, on PAL:

| Key | Type | Default | Range | IEC tolerance |
|-----|------|---------|-------|---------------|
| `analogue_level_db` | float | −26 | −60 to −10 | −27 to −25 |
| `efm_level_db` | float | −27 | −60 to −10 | −28 to −26 |

`analogue_level_db` needs `input.audio_pair` and `efm_level_db` needs
`input.efm_path`, as NTSC; since a PAL project cannot name both inputs,
at most one of the keys is valid on a PAL run.

### Ideal setting

As NTSC: the pass-through without inputs, otherwise the one level at its
IEC nominal value.

### Verification

- Unit tests:
  - the exclusivity error on PAL, with and without
    `allow_out_of_tolerance` (listing either level key, or both); NTSC
    with both inputs still accepted (plan Task 5.1). Done
    (`PalRefusesAnalogueAudioWithEfm`): the rule is the only error in each
    case, since the analogue level has no tolerance to be checked against
    on a PAL disc with EFM; run setup (`RejectsPalAnalogueAudioWithEfm`)
    and the CLI (`RefusesAnalogueAudioWithEfm`, also with
    `allow_out_of_tolerance`) give the same message;
  - a_A for −26 dB on PAL equal to NTSC's: the same solve, so the same
    value (run setup gives 0.099367 on a PAL run; plan Task 4.4);
  - the subcarrier lines of the pit pattern A4, S6 and S7 cut on PAL,
    against the closed form to 10⁻⁴ dB (plan Task 4.4; done, above, as a
    unit test on silent audio and the unmodulated carrier, since the
    functional disc's tone and video FM spread the lines);
  - a_E alone from the PAL constants: 1.835808, the level given back to
    10⁻⁹ dB; NTSC's a_E on the PAL reference reads −26.958 dB; the
    calibration limit gives −19.44 dB at most (−19.5 dB solves, −19.4 dB
    is refused). Done (`SolvesTheEfmAloneOnThePalReference`), with the NTSC
    register values 0.059260, 1.836891 and 1.843791 now also pinned;
  - run setup on a PAL EFM run: a_E = 1.835808, no analogue level, no
    warning (`PreparesAPalRunWithEfm`).
- Functional: the PAL audio disc (`pal_audio_disc.yaml`) deterministic at
  1, 3, 4 and 7 threads and from its resolved project, with its A1, A4 and
  S6 taps on the PAL grids (plan Task 4.4, done); the PAL EFM disc
  (`pal_efm_disc.yaml`) deterministic at 1, 3 and 7 threads and from its
  resolved project, its S6 tap equal to −1.835808·e from its E2 tap to
  10⁻⁶ and peaking at |s| ≤ 0.67; the cut pit pattern above, the EFM at
  −27 ± 0.02 dB in Figure 26's bandwidth with no subcarrier line (plan
  Task 5.4, done: −27.0147 dB); the NTSC hashes unchanged.
- Independent (plan Task 6.4; `verify_stages.py --standard pal`,
  2026-12-05). Every line is integrated exactly from the D4 edges of a
  PAL disc at CAV 55 mm, its video blanked:
  - the analogue disc reads −26.0000 dB on both subcarriers. Each product
    equals the closed form to 10⁻⁴ dB: 2f_I − f_II and 2f_II − f_I at
    −84.04 dB, f_c ± 2f_a at −58.04 dB, f_c ± f_I ± f_II at −52.04 dB
    and 2f_c ± f_I at −26.13 dB;
  - the EFM disc (digital silence) reads −27.056 dB at 446 kHz in
    Figure 26's analyser, by `efm_measure.py`.

  `scripts/audio_efm_levels.py --standard pal` measures the RF itself. On
  the analogue disc it reads the recorded level from the carrier's AM as
  −25.76 dB. That method reads NTSC's −30 dB as −30.62 dB.

### Diagnostic tap

As NTSC.

### Open items

- **The programme status code.** §13.4 asks for mode 2 (0010) on a PAL
  disc with EFM. The code is in the CVBS VBI, from videosynth, and
  ld-creator does not decode the VBI, so the validator cannot check it.
  The round trip reads the truth's code (Phase 7).
- **The second-harmonic products on PAL.** 2f_c ± f_I and 2f_c ± f_II
  lie at 13.13–15.27 MHz, at −26.13 dB re the carrier on an audio disc;
  2f_c − f_II = 13.13 MHz is lower than NTSC's nearest, 13.90 MHz, so
  deeper inside the readout's pass band. The PAL round trip measures their
  effect as NTSC's (AV1, refuted on disc RF): at 145 mm with analogue audio
  the video's N1 falls 10.1 dB and P1 rises 25.0 mV, against 2.2 dB and
  0.6 mV on the carrier diagnostic
  ([PAL metrics](../pal-round-trip-metrics.md#audio-and-efm-results-plan-task-75)).
  As on NTSC, real discs would settle whether their pit pattern does the
  same.
- **Programme EFM's |s| on PAL** (above): measured on the PAL EFM discs.
- **The video change with EFM on PAL** (outliers PAL-P1). PAL's EFM band,
  to about 1.75 MHz, meets the carrier's lower sideband, so the EFM's
  products with the carrier fall inside the 5.5 MHz video band, on every
  disc and the carrier diagnostic. Derived from the EFM in the RF and each
  decoder's band and weighing of the sidebands, the fitted reference's N1
  is predicted within 1.2 dB and ld-decode's change within 0.6 dB; every
  decoder stays above §12.2.2's 30 dB, and Amendment 2 sets no other video
  requirement with EFM ([HLD open-points plan](../hld-open-points-plan.md)
  Task 5.4). No PAL disc with EFM is captured (outliers PAL-G1), so no real
  disc tests it.
