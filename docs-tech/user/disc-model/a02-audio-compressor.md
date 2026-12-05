# A2 — Audio compressor (`audio_compressor`)

## Physical process

The programme maker may compress the audio before pre-emphasis with the CX
noise-reduction system, which a decoding player expands again
(IEC 60857 §8.4). A disc says so in its programme status code (§10.1.8,
Appendix C).

CX is a **feedback compressor**. A voltage-controlled amplifier (VCA) sets
the gain of each channel. The control path that drives the VCA is fed from
the compressor's own *output*, through a high-pass filter (Figure B2). A
decoder fed with that output can derive the same control voltage and apply
the inverse gain.

## Sources

- **IEC 60857-1986:**
  - §8.4: compression is optional, and when used is the Appendix B system.
  - Appendix B, B2 1)–8): the block parameters.
  - Figure B1: the compression curve.
  - Figures B2 and B3: the stereo and bilingual encoders and the detail of
    the control path.
  - Appendix C: the programme status code (CX on "DC", off "BA").
- **IEC 60857 Amendment 2:** the replacement Figure B.3, whose control path
  is the same as the original's, and C.1.
- [US 4 485 483](../../analogue-video-specifications/docs/laserdisc/US4485483-2-FM-Stereophonic-System-Incorporating-Companding-of-Difference-Signal/us4485483.md)
  (Torick and Keller, CBS, 1984). It describes the compressor only in
  outline: a variable-gain device, and a rectifier feeding "at least three
  signal paths having differing time constants". All but one of those paths
  conduct "only in response to the rectified signal exhibiting a change in
  amplitude sufficient to exceed a predetermined voltage", and one conducts
  for any difference. For the circuit it cites US 4 376 916.
- **US 4 376 916** (Glaberson, CBS, 1983), "Signal compression and expansion
  system": the circuit Appendix B condenses. It is read on Google Patents,
  is not in the specification submodule, and is listed in
  [secondary-sources.md](secondary-sources.md#us-4-376-916). It settles the
  points Appendix B leaves open (below). Its time constants agree with
  Appendix B; its compressor threshold (−40 dB, for records) is not
  LaserDisc's, which Figure B1 gives.

## Model and equations

### Units

The CX blocks hold voltages. A2 measures every voltage in units of
**V_ref**, the steady control voltage of a 1 kHz tone at 100 % modulation
(Figure B1's 0 dB) at the compressor's output. Figure B1 gives the rest in
these units:

| Quantity | Figure B1 / Appendix B | In units of V_ref |
|----------|------------------------|-------------------|
| 0 dB | 100 % modulation, 100 kHz at 1 kHz | 1 |
| V_CR | steady control voltage at ±40 kHz (B2 5)) | 0.4 |
| Knee V_K | the threshold, at 8 kHz output (Figure B1) | 0.08 |
| θ_s | slow-block threshold, 0.26 V_CR (B2 5)) | 0.104 |
| θ_a | attack-compensator threshold, 0.52 V_CR (B2 6)) | 0.208 |

Full scale of DA1 (±1.0) is 100 % modulation (decision 1), so DA1's units
are Figure B1's.

### The compressor

Each channel's output is its input divided by the control voltage:

```
y(t) = x(t) / V_c(t)
```

The VCA is a linear multiplier in the feedback loop of an amplifier.
US 4 376 916 states the multiplier's output as "the product of the input
signal and the control signal … divided by a constant", the constant being
the control voltage for unity gain at the zero level. V_c follows the
level of y, so in steady state |y|² ∝ |x|. That is the 2:1 slope of
Figure B1 with no logarithm anywhere.

### The control path (Figure B2, "Detail control path")

```
h  = y − P,             P' = (y − P)/τ_h                  high-pass, B2 1)
r  = max(k·|h|, V_K)                                       rectifier and knee, B2 2)
F' = (r − F)/τ_fa  if r > F,  else  (r − F)/τ_fr           fast attack/release, B2 3)
C' = (F − C)/τ_i + (F − C − θ_s)⁺/τ_sa − (C − F − θ_s)⁺/τ_sr
                                                           common capacitor, B2 4), 5)
L' = (F − L)/τ_ac,   A = (F − L − θ_a)⁺                     attack compensator, B2 6)
V_c = C + A                                                adder, B2 7)
```

Here (u)⁺ = max(u, 0). The symbols:

| Symbol | Meaning | Value | Source |
|--------|---------|-------|--------|
| τ_h | High-pass time constant, 1/(2π·500 Hz) | 318.3 µs (500 Hz ± 5 %) | B2 1): 6 dB/oct, so first order |
| k | Rectifier scale | 1.271940 (1/k = 0.786201) | calibrated, below |
| V_K | Knee | 0.08 | Figure B1 |
| τ_fa, τ_fr | Fast attack, fast release | 1 ms, 10 ms ± 5 % | B2 3) |
| τ_i | Integrator | 2 s ± 5 % | B2 4) |
| τ_sa, τ_sr | Slow attack, slow release | 30 ms, 200 ms ± 5 % | B2 4) |
| θ_s | Slow-block threshold | 0.104 (0.26 V_CR ± 10 %) | B2 5) |
| τ_ac | Attack-compensator decay | 30 ms ± 5 % | B2 6) |
| θ_a | Attack-compensator threshold | 0.208 (0.52 V_CR ± 10 %) | B2 6) |

**Stereo (Figure B2).** Each channel has its own high-pass and rectifier.
They feed one control path, whose V_c drives both VCAs, and the rectifier
line takes the larger of the two: r = max(k·|h_I|, k·|h_II|, V_K).

**Bilingual (Figure B3, Amendment 2 B.3).** Each channel has its own
complete control path.

**Settled by US 4 376 916.** Appendix B leaves these points open, and the
patent settles each:

- **Rectifiers combined.** The rectifier diodes share one line, "serving to
  select for application to output line A the largest of the signals".
  This gives the stereo max above.
- **The knee.** A diode from a DC threshold terminal also feeds that line,
  so below the threshold "the output on line A will be the voltage VC". It
  is a floor on the rectified signal, as B2 2) words it.
- **The slow blocks.** Each is a diode in series with its resistor to the
  common capacitor. It conducts once the difference exceeds the diode's
  drop, so its current is proportional to the difference beyond the
  threshold: the (·)⁺ terms. It is not a switch that passes the whole
  difference.
- **The fast block.** A diode-steered RC: attack about 1 ms, decay about
  10 ms. The decay returns to the filter's input, so it falls towards r,
  not towards zero.
- **The attack compensator.** A series capacitor and resistor with a decay
  of about 30 ms (a high-pass of F), then a diode with its forward drop
  (the threshold θ_a). Its output is summed with the capacitor's voltage.
- **Ideal diodes.** The rectifier and the fast block need diodes with no
  forward drop, which the patent builds with operational amplifiers.

**The attack compensator's threshold.** B2 6) says the compensator "is
active for the input level of this block with more than 0.52 V_CR". In the
patent the threshold diode follows the high-pass, so A2 applies θ_a to the
high-passed F, F − L. This is *declared*: an absolute threshold on F would
also be "the input level of this block". It is listed under open items.

### Calibration of k

k makes Figure B1's 0 dB point exact. With y a unit 1 kHz sine, V_c
settles to the time average of F. F's ripple is about 1.5 % of its mean,
below θ_s and θ_a, so the slow blocks and the compensator stay off and the
integrator holds C at mean(F). So k = 1/mean(F) for that sine. A2 computes
it once, on its own step grid. It runs the high-pass and the fast block for
300 ms, which is 30 of the slowest time constants, then averages one
period. The result is 1/k = 0.786201.

Every other Figure B1 point then follows from the model, not from fitting.

### Start

A2 starts **at rest** at WAV sample 0, with silence before it:

- F = C = L = V_K, so V_c = V_K and the gain is 1/0.08 = 12.5 (+21.94 dB);
- P = 0.

A run from frame F reads the WAV from sample 0 and compresses everything
before the run, so the recorded programme does not depend on which frames a
run covers. The integrator's 2 s memory makes that necessary.

A1 then reads from sample 0 to W samples past its usual end (A1 note,
"Extent"). A2 emits exactly the samples A1 would emit without it, the run
and 21 samples of context on each side, so A3 sees the same extent either
way.

### Discretisation

A2 runs the control path on a grid of M = 8 steps per 48 kHz sample
(384 kHz, step Δ = 2.604 µs). At sub-step s of sample n:

1. **The input.** x(n + s/M) is interpolated with A3's kernel κ:
   x = Σ_i x_{n+W−i}·κ_i(z_s), z_s = 2s/M − 1 (A3 note, "The band-limited
   signal"). At s = 0 it is x_n exactly.
2. **The output.** y = x/V_c, with V_c from the state at the step's start
   (explicit). At s = 0, this y, rounded to the 2⁻²³ code grid, is output
   sample n.
3. **The high-pass.** h = y − P, then P ← y + (P − y)·e^{−Δ/τ_h}.
4. **The states.** Each state is advanced over Δ by the exact solution of
   its linear ODE, with its input held at its value at the start of the
   step (exponential integration):
   - F ← r + (F − r)·e^{−Δ/τ}, with τ_fa or τ_fr as r > F or not.
   - C: the regime (attack, release, or integrator only) is chosen by
     F − C at the step's start. In it, C' = (C_∞ − C)·ρ, with
     ρ = 1/τ_i + 1/τ_sa and C_∞ = F − θ_s/(τ_sa·ρ) in attack (likewise
     for release), so C ← C_∞ + (C − C_∞)·e^{−Δρ}.
   - L ← F + (L − F)·e^{−Δ/τ_ac}.

Every time constant is therefore exact for a held input. The scheme is
first order in Δ. The error comes from the held inputs and from the
control's one-step lag in the loop.

**Rounding.** A3 forms X(t) as an exact prefix sum of integer codes, so A2
rounds each output sample to the nearest 2⁻²³. The error is at most
2⁻²⁴ ≈ 6 × 10⁻⁸ of full scale (−144 dB). Nothing is clipped. A transient
beyond full scale stays as computed, and the §8.1 scan (A4, decision 2)
judges it.

### Error bound

The method was checked against the same scheme on a grid 64 times finer
than 48 kHz (a stand-in for the continuous system, since the scheme is
first order). The test signals were tone bursts from a quiet level to
0 dB, with the error taken as the largest output difference over the
burst, relative to its peak:

| Burst | M = 4 | **M = 8** | M = 16 |
|-------|-------|-----------|--------|
| −40 → 0 dB, 1 kHz (peak 4.44 FS at the onset) | 3.1 % | **1.2 %** | 0.54 % |
| −40 → 0 dB, 10 kHz | 0.74 % | **0.31 %** | 0.14 % |
| −10 → 0 dB, 1 kHz | 2.0 % | **0.93 %** | 0.38 % |

In steady state the grid changes the output by under 0.001 dB at 100 Hz to
15 kHz between M = 8 and M = 16. The worst case is the first millisecond of
a large step from rest, where the loop is stiff: its effective time
constant there is τ_fa·V_c²/|x|, about 6 µs. M = 8 keeps that within the
Appendix B ±5 %, at about four times the cost of M = 2.

### What the model gives

**Figure B1 at 1 kHz** (A2's output after 12 s, against the drawn curve):

| Input | Output | Figure B1 | Difference |
|-------|--------|-----------|------------|
| 0 dB | −0.002 dB | 0 dB | −0.002 dB |
| −10 dB | −5.006 dB | −5 dB | −0.006 dB |
| −20 dB | −10.020 dB | −10 dB | −0.020 dB |
| −30 dB | −15.066 dB | −15 dB | −0.066 dB |
| −40 dB | −20.234 dB | −20 dB | −0.234 dB |
| −43.88 dB (the knee) | −22.371 dB | −21.94 dB | −0.431 dB |
| −50 dB | −28.062 dB | −28.06 dB | 0.000 dB |
| −60 dB | −38.062 dB | −38.06 dB | 0.000 dB |

The curve is 2:1 above the knee and +21.94 dB below it, as drawn. Near
the knee the model is softer than Figure B1's sharp corner. A tone just
above the knee spends part of each cycle with k·|h| below V_K, and the
floor raises the mean of F there. The largest difference is −0.43 dB, at
the knee itself.

**Figure B1 at the knee.** The −0.431 dB is 0.011 dB beyond the ±5 %
(±0.42 dB) of the curve. Two checks settle it.

*The readings Appendix B leaves open.* `scripts/cx_model.py knee`
recomputes the threshold (−43.88 dB in, −21.94 dB out) under each:

| Reading | −20 dB in | −40 dB in | At the knee |
|---------|-----------|-----------|-------------|
| Knee a floor on k·\|h\| (A2) | −10.020 dB | −20.234 dB | −0.430 dB |
| Knee a floor on F, after the fast block | −10.000 dB | −20.000 dB | −0.015 dB |
| Knee a floor on V_c | −10.000 dB | −20.000 dB | 0.000 dB |
| θ_a on F itself, k recalibrated for 0 dB | −8.300 dB | −18.277 dB | 0.000 dB |

A floor on F or on V_c gives the sharp corner. Both contradict
US 4 376 916, whose knee diode feeds the rectifier line ("the output on
line A will be the voltage VC"), and B2 2), which feeds the knee's level
to "the following block", the fast block. θ_a on F itself puts the
compensator on at every level above 0.208 V_ref and breaks the 2:1 law by
1.7 dB at −20 dB. The rectifier scale has no free reading: the 0 dB point
fixes k, and the +21.94 dB below the knee fixes V_K in the rectifier's
units. A2 keeps its reading.

*The figure's reading error.* On the standard's scan of Figure B1
(515 × 537 px), the input axis is 6.80 px/dB and the output axis
6.89 px/dB, with the tick marks on a straight line to 0.13 dB. The drawn
corner is at −44.06 dB in and −21.92 dB out, on the asymptotes'
intersection to 0.18 dB and 0.02 dB. The curve is drawn 3 px (0.44 dB)
thick, and its centre follows the asymptotes to within 0.17 dB from −55
to −5 dB in. A point is therefore read from the figure to ±0.22 dB, half
the line's width.

The 0.011 dB excess is within that. The unit test checks the knee to
±0.64 dB (±5 % plus the reading error), and that the model is below the
corner, not above it.

**Other frequencies.** The high-pass weights the control path. At 10 and
15 kHz, −20 dB in gives −10.50 dB out: the rectified signal has more ripple
than at 1 kHz, so its mean is higher. At 100 Hz, −20 dB in gives −3.48 dB
out, and −40 dB in gives −18.06 dB, the knee's +21.94 dB of gain. Low
frequencies are compressed less because the high-pass hides them from the
control path. That is CX's design.

**Transients.** The loop reacts within the 1 ms attack, so a large step
overshoots before the gain falls. From rest, a 1 kHz step to 0 dB peaks
at 4.44 times full scale at its onset. With the 75 µs pre-emphasis that is
far beyond the §8.1 ±150 kHz, and the §8.1 scan, which runs on the
compressed programme, reports it. CX programmes must rise gradually or be
recorded lower. The round trip's CX programme is recorded 10–30 dB below
the uncompressed one for this reason.

**Settling.** Inside θ_s only the 2 s integrator moves C, so a level change
of less than θ_s (0.104 V_ref) settles with 2 s. A 1 kHz tone at −30 dB
reaches −13.6 dB after its first second, against −15 dB when settled. This
is Appendix B's design (B2 4), 5)), not a numerical effect.

## Parameters

| Register row | Value |
|--------------|-------|
| `A2.enabled` | off by default |
| `A2.mode` | stereo by default |
| `A2.high_pass` | 500 Hz |
| `A2.fast_attack`, `A2.fast_release` | 1 ms, 10 ms |
| `A2.slow_attack`, `A2.slow_release`, `A2.integrator` | 30 ms, 200 ms, 2 s |
| `A2.slow_threshold` | 0.26 V_CR |
| `A2.compensator_decay`, `A2.compensator_threshold` | 30 ms, 0.52 V_CR |
| `A2.v_cr`, `A2.knee` | 0.4, 0.08 of the 0 dB reference |
| `A2.rectifier_scale` | 1/0.786201, calibrated |
| `A2.sub_steps` | 8 per 48 kHz sample |

The Appendix B constants are fixed, not keys. Their tolerances (±5 %,
±10 %) are the encoder maker's, and no plan task sweeps them.

## Assumptions and approximations

- **Ideal components.** The model has ideal diodes, buffers and an ideal
  multiplier, as US 4 376 916 builds them. The compensator's diode does not
  load its RC network.
- **One reference frequency.** k is calibrated at 1 kHz, Figure B1's
  frequency.
- **Start.** The compressor is at rest at WAV sample 0.
- **Output grid.** The output is rounded to 2⁻²³, as above.
- **Band limit.** The output is the 48 kHz samples of y = x/V_c. V_c varies
  slowly except during attacks, so y's band exceeds x's 24 kHz only by V_c's
  own bandwidth. The part above 24 kHz aliases. During a steady programme it
  is the gain ripple's sidebands (about 1.5 % of F, smoothed by the 2 s
  integrator, so far smaller in V_c).

## Input/output contract

- **In:** DA1 from A1, read from WAV sample 0.
- **Out:** DA1, compressed. It covers the samples A1 would deliver without
  A2 (the run and 21 samples of context each side), in 4096-sample blocks.
  The samples lie on the 2⁻²³ grid.
- **Off:** with `enabled: false`, A2 is absent from the chain and the RF is
  byte-identical to a run without the block.

## Project YAML block

```yaml
audio_compressor:
  enabled: false   # true records the CX-compressed programme (§8.4)
  mode: stereo     # stereo (Figure B2) or bilingual (Figure B3)
```

The block is valid only with `input.audio_pair`.

## Ideal setting

Off, which §8.4 allows ("may be compressed").

## Verification

`tests/unit/test_audio_compressor.cpp` checks each item to the Appendix B
tolerance (Task 7.1 acceptance):

- **Each time constant.** Each is checked to ±5 %: fast attack, fast
  release, slow attack, slow release and the integrator (each separated
  from the integrator it acts in parallel with), and the compensator's
  decay.
- **The thresholds.** The slow blocks start at θ_s, and the compensator
  stays off below θ_a.
- **The high-pass corner.** It is 500 Hz ± 5 %.
- **The Figure B1 static curve.** It holds at 0, −20, −40, −55 and −70 dB
  to ±5 %, and at the threshold (−43.88 dB) to ±0.64 dB, below the corner
  ("Figure B1 at the knee").
- **Behaviour.** The tests also cover:
  - the gain from rest, 12.5;
  - the code grid;
  - output independent of block size and of where emission starts;
  - stereo's shared control path against bilingual's separate ones.

`tests/unit/test_run_setup.cpp` checks that the §8.1 scan judges the
compressed programme.

`scripts/cx_model.py` is a second model, written in Python from this note
alone and sharing no code with ld-creator. It finds a tone's steady state
directly: it holds C, lets the fast states settle into their periodic
state, and solves for the C at which C′ averages zero over a cycle. Its
k is 1/0.786201, and at 1 kHz it gives −0.002, −5.006, −10.020, −15.066,
−20.234, −22.371 (the knee), −28.062 and −38.062 dB for the inputs of
"What the model gives", and −3.483 dB for −20 dB at 100 Hz: the same as
A2's output after 12 s, to 0.001 dB. With the argument `knee` it computes
the threshold under each reading Appendix B leaves open. It draws the
published site's CX figure (`scripts/doc_diagrams.py`).

The round trip compares ld-decode's output with A2's output, the recorded
signal (plan Task 7.2).

## Diagnostic tap

`audio_compressor`: DA1 after A2, two channels as fractions of full scale,
on the audio_input tap's sample index (WAV samples). With A2 off it holds
A1's samples unchanged. The round trip takes the CX truth from it.

## Open items

- **The compensator's threshold.** Is θ_a on the high-passed F (the
  patent's diode after its RC, as modelled) or on F itself (one reading of
  B2 6))? A capture of a CX encoder's control voltage, or the patent's
  figure with component values, would settle it.
- **No validator check of the programme status code.** When A2 is on, the
  programme status code should say CX on ("DC"), and "BA" when it is off.
  The code comes from videosynth, and ld-creator does not decode the VBI. The
  round trip reads the truth's code and reports whether it agrees (Task 7.2);
  the validator does not check it.
- **Real-disc check.** Compare A2's output for a known programme with a CX
  disc's (Task 8.3).

## PAL (IEC 60856)

Implemented ([PAL plan](../pal-parity-plan.md) Phase 4, Task 4.3). A2 has one
set of constants, IEC 60857's; `audio_compressor.cpp` checks at compile time
that each of IEC 60856's (`iec_60856.h`) equals it, and a unit test reads the
same WAV samples through A1 on both standards' constants and gets the same A2
output, sample for sample.

### Physical process

As NTSC. IEC 60856 §8.4 is word for word IEC 60857 §8.4: compression is
optional, and when used is the Appendix B system.

### Sources

- IEC 60856-1986 §8.4, Appendix B (B1, B2 1)–8)), Figures B1, B2 and B3.
- IEC 60856 Amendment 2: the replacement Figure B.3, and C.1 (programme
  status code: CX on "DC", off "BA"; mode 2, X41–X44 = 0010, "Audio
  subcarriers off").
- US 4 376 916, as NTSC.

**IEC 60856 Appendix B against IEC 60857 Appendix B.** Compared line by
line on the two transcriptions, and figure by figure on the scans:

| Item | IEC 60857 (NTSC) | IEC 60856 (PAL) |
|------|------------------|-----------------|
| B2 1) high-pass | 500 Hz ± 5 %, 6 dB/oct | 500 Hz ± 5 %, 6 dB/oct |
| B2 2) rectifier and knee | full-wave; knee level fed to the following block | the same text |
| B2 3) fast attack, fast release | 1 ms, 10 ms ± 5 % | 1 ms, 10 ms ± 5 % |
| B2 4) slow attack, slow release, integrator | 30 ms, 200 ms, 2 s ± 5 % | 30 ms, 200 ms, 2 s ± 5 % |
| B2 5) slow-block threshold | 0.26 V_CR ± 10 % | 0.26 V_CR ± 10 % |
| B2 5) V_CR | steady control voltage at ±40 kHz, at the common capacitor | the same |
| B2 6) attack compensator | 30 ms ± 5 %; above 0.52 V_CR ± 10 % | 30 ms ± 5 %; above 0.52 V_CR ± 10 % |
| B2 7), 8) adder; attack and release | identical weights; attack raises the control voltage | the same |
| Figure B1 | 0 dB = 100 % modulation, 100 kHz deviation; threshold at 8 kHz output; 2:1; f = 1 kHz | the same drawing, plate 155/86 in both |
| Figure B2 | stereo encoder and "Detail control path" | the same drawings, plates 156/86 and 157/86 in both |
| Figure B3 | bilingual encoder, "Detail control path 1 or 2" | the same drawings, plates 158/86 and 159/86 in both |

The texts differ only in wording ("level(s)" against "levels", "The three
blocks" against "These three blocks") and in the page numbers they cite.
The 100 kHz of Figure B1 is the same §8.1 100 % deviation in both
standards (IEC 60856 §8.1, IEC 60857 §8.1).

**Amendment 2's Figure B.3.** IEC 60856 Amendment 2 replaces Figure B3
with the same two drawings, relabelled: the control path's ports read
"1 or 2" and "3 or 4" where the original reads "1,2" and "3,4". Each
channel still has its own complete control path (rectifier, fast block,
slow blocks, integrator, common capacitor, compensator and adder), as in
IEC 60857 Amendment 2's Figure B.3 (plate IEC 437/97). Nothing in the
model changes: bilingual mode is already one control path per channel.

### Model and equations

Every equation, constant and choice in this note applies to PAL
unchanged:

- The units (V_ref, V_CR = 0.4, V_K = 0.08, θ_s, θ_a) come from Figure B1
  and B2 5)–6), which are the same, and from the 100 kHz full-scale
  deviation (decision 1), which is the same on PAL (A4).
- k = 1/0.786201 is calibrated on a 1 kHz sine at 48 kHz through the
  high-pass and fast block; nothing in it depends on the standard.
- The five modelling choices declared from US 4 376 916 (stereo max,
  knee on the rectifier line, slow blocks passing the excess, the
  compensator's threshold after its high-pass, start at rest at WAV
  sample 0) settle points Appendix B leaves open; IEC 60856 leaves the
  same points open in the same words, so the same choices stand.
- The discretisation (M = 8 per 48 kHz sample), the rounding to 2⁻²³ and
  the error bound are on the 48 kHz grid, which is the same on PAL.
- Start: A1 reads from WAV sample 0 on PAL too, and A2 emits the run and
  21 samples of context each side ([A1](a01-audio-input.md#pal-iec-60856)).

The A2 constants are therefore not per-standard data.

### Parameters

As NTSC: every `A2.*` row has the same value and tolerance on PAL
(IEC 60856 Appendix B).

### Assumptions and approximations

As NTSC.

### Input/output contract

As NTSC.

### Project YAML block

As NTSC. The block needs `input.audio_pair`; on PAL that excludes
`input.efm_path` (Amendment 2 §13.4), so CX and EFM never meet on a PAL
run.

### Ideal setting

Off.

### Verification

The NTSC unit tests, unchanged: nothing they check depends on the
standard. Plan Task 4.3 runs them with A1 on the PAL constants
(1920 samples per frame), and checks that a PAL run with CX gives the same
A2 output as an NTSC run for the same WAV samples.

### Diagnostic tap

As NTSC.

### Open items

- As NTSC (the compensator's threshold, the status-code check, a real
  disc). For PAL, the status-code check adds nothing: CX on "DC" is
  coded the same way (Amendment 2 C.1).
