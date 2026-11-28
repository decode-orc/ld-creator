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
  from the stream in Task 4.4.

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
where s_E = a_E·e. With σ_E = a_E·rms(e) ≈ 0.25 on digital silence, that
raises the analogue level by about σ_E², +0.54 dB. So on a run with EFM,
a_A is solved with the expectation taken over the digital-silence
distribution of s_E as well (Task 4.4). The two-tone value above is not
used.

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
- The detector is **rms power** (declared). A log-averaged analyser
  display reads a noise-like spectrum 2.5 dB low, which would mean a_E
  1.33 times larger. On digital silence that drives |s| past 1
  (1.33 × 0.70 + 0.13 > 1), which is over-modulation. So that reading is
  rejected.

For the pinned videosynth's NTSC digital silence (60 frames, 1 717 102 t-values;
`scripts/audio_efm_derivations.py efm-level`):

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
(+0.03 dB). Under decision 5, Task 4.4 therefore solves a_E on the actual
D4 pit pattern. a_E is a constant derived once from the reference
digital-silence stream, not recomputed per run: §13.1.5 defines the level
during digital silence, and programme material is then recorded at that
gain.

### Bound on |s|

- With digital silence and silent audio: |s| ≤ 2·0.0630 + 1.947·0.359 =
  **0.83**, a duty cycle of 0.19–0.81.
- Analogue audio only: |s| ≤ 2·0.0994 = 0.20.
- Programme EFM may peak higher than silence, and the worst case over all
  NRZ sequences (a_E·‖h_E‖₁ ≈ 3) is not reachable under the EFM rules, so
  no static bound is useful. S6 checks |s| < 0.95 at every Fm sample, and
  stops with an error naming the time when the check fails (declared
  limit). At |s| ≥ 1, cos φ = s has no solution, and a pit or land would
  vanish (over-modulation). Below 0.95, 1/√(1 − s²) ≤ 3.2 bounds how much
  an error in s moves an edge (S7).

### Solving a_A for a level

The level the key asks for is solved exactly for a_A, not taken to first
order: L(a) above is increasing in a, so a is found by false position with
the Illinois modification on (0, a_max], to a bracket of 10⁻¹⁴·a.
a_max = 0.475 is the largest amplitude for which 2a stays below the
|s| < 0.95 limit; L(a_max) = −10.14 dB is therefore the highest level S6
can record, and a higher `analogue_level_db` (the key's range reaches
−10 dB) is a validation error. By symmetry, cos θ_j = cos θ_{512−j}, so the
512 × 512 rule needs only 257 × 257 points, weighted 1 at j = 0 and 256 and
2 between. arcsin is formed as arctan(x/√(1 − x²)) with the portable
arctangent, so the solve is the same on every host.

### Levels for the run (decision 4)

If the run has any EFM input, audio or data, the analogue default is
−30 dB (§13.4) for the whole run, gaps included. Otherwise it is −26 dB
(§7.2.2). The ±1 dB tolerance is checked against whichever default applies.

### Implementation

`src/recording_signal_combiner/recording_signal_combiner.cpp`:
`AnalogueSubcarrierLevelDb`, `AnalogueSubcarrierAmplitude` and
`MaximumAnalogueSubcarrierLevelDb` (the level and its solve), the
video-only `PassThroughSignalCombiner`, and `AudioSignalCombiner`, which
pulls DA2 from A4 for each D3 block and forms s and s′ with the portable
sine and cosine. `src/pipeline/audio_chain.cpp` chooses between them: the
pass-through without `input.audio_pair`, so a video-only RF is
byte-identical to the RF before the audio stages existed (checked against
the previous build's disc and carrier-diagnostic RF). The EFM terms are
designed (plan Phase 4).

## Parameters

| Register row | Value |
|--------------|-------|
| `S6.slice_level` | s as above; 0 with neither input |
| `S6.analogue_level` | −26 dB, or −30 dB with EFM; ±1 dB |
| `S6.efm_level` | −27 dB ± 1 dB |
| `S6.a_A` | solved for the level: 0.099367 (−26 dB) or 0.063025 (−30 dB, without EFM's correction); at most 0.475 (−10.14 dB), derived |
| `S6.a_E` | 1.947 first-order |
| `S6.level_reference` | line ratio on D4, carrier in the same spectrum (declared, decision 5) |
| `S6.efm_detector` | 30 kHz Gaussian RBW, rms power, peak over 400–500 kHz (declared) |
| `S6.slice_limit` | \|s\| < 0.95 (declared) |

## Assumptions and approximations

| Assumption | Effect |
|------------|--------|
| The video carrier is a sinusoid before the limiter | The arcsin non-linearity and its intermodulation follow from it. A triangle carrier would give a linear baseband. No source states the modulator's waveform, and S5 already models cos φ |
| The subcarrier and EFM phases are independent of each other and of the carrier | Used only in the level expectations. Their frequencies are incommensurate, and the numerical check confirms the result to 10⁻⁴ dB |
| Levels are first-order in this note | Task 4.4 recomputes a_A and a_E on D4 with every signal present |

## Input/output contract

- **In:** D3 (φ, f) from S5; DA2 from A4 when audio is named; DE2 from E2
  when EFM is named.
- **Out:** D3 with s and s′ at Fm, and the EFM transition events from E2
  (time, s, and one-sided s′), which S7 needs to interpolate s across the
  kink in e′ (E2 note). With neither input, s ≡ 0 and s′ ≡ 0, and φ
  passes through unchanged.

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
  - s and s′ for given θ against the formulas (e: Task 4.4);
  - s ≡ 0 with neither input (identity on D3);
  - the |s| limit error;
  - the a_A solve against the table above (to 5 × 10⁻⁷), the level it
    gives back (to 10⁻⁹ dB), the first-order −25.923 dB, and the refusal
    above −10.14 dB.
- Functional (`tests/functional/test_audio_disc_output.cpp`): on a 1 kHz
  tone, the tap's |s| peaks between 0.19 and 2a_A; a disc run with audio
  differs from the same run without it, and is byte-identical across
  thread counts and from its resolved project.
- Independent check (plan Task 5.2 and 5.4): the line and band levels
  measured from the S7 edge tap, by the same method as the numerical
  check, against −26/−30 and −27 dB.

## Diagnostic tap

`recording_signal_combiner`: s at Fm (`float64`, unit `carrier amplitude =
1`), from the D3 stream after S6. It can be written without audio (s = 0),
and in a carrier-diagnostic run.

## Open items

- Panter p. 542 has not been read (loan-only copy). The derivation above
  makes it unnecessary for the spectrum, but it may say which carrier
  waveform the recorders used.
- The EFM-into-subcarrier intermodulation from the arcsin's cubic term:
  computed in Task 4.4, and measured in Phase 6 as analogue noise with EFM
  on.
- The analyser detector behind Figure 25 is not stated. rms power is
  declared, for the reason above.
