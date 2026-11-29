# A4 — Audio subcarrier modulator (`audio_subcarrier_modulator`)

## Physical process

Two FM oscillators, one per sound channel, are locked to the line frequency
and frequency-modulated by the pre-emphasised audio. Their outputs are added
to the video carrier before the limiter (Amendment 2 Figure 22).

## Sources

- IEC 60857-1986 §8: channel I f = 146.25 fH ("2 301 136 Hz nominal"),
  channel II f = 178.75 fH ("2 812 499 Hz nominal").
- §8.1: "a maximum deviation of ±100 kHz for 100 % modulation. The
  instantaneous peak deviation at all times shall be less than ±150 kHz".
- §8.2: both subcarriers have the same polarity, "which may be positive or
  negative".
- Amendment 2 §13.5: with EFM, "MSB = 0 of encoded data words in the EFM
  signal corresponds with a positive instantaneous frequency deviation".
- Amendment 2 Figure 22: separate pre-emphasis and FM blocks for audio I
  and II, summed with the video FM before the limiter.
- SMPTE 170M-2004: fH = 4.5 MHz/286. S2: Fm = 24 fsc = 5460 fH.

## Model and equations

**Phase.** For channel c ∈ {I, II}, with σ = +1 for positive polarity and
−1 for negative:

```
θ_c(t) = 2π·f_c·t + σ·2π·k_d·(X_c(t) + t₁·x_c(t))
θ′_c(t) = 2π·(f_c + σ·k_d·y_c(t))
```

- X_c + t₁·x_c and y_c come from A3.
- k_d = `deviation_khz_at_full_scale` × 1000 Hz.
- θ_c(0) = 0 for both channels (declared). Their relative phase does not
  change the decoded audio.

**Exact carrier term.** On the Fm grid t_n = n/Fm, f_c·t_n is a rational
number of cycles:

```
channel I:  f_I /Fm = 146.25/5460 = 3/112      → f_I·t_n  = 3n/112  cycles
channel II: f_II/Fm = 178.75/5460 = 11/336     → f_II·t_n = 11n/336 cycles
```

So the carrier term is taken as (3n mod 112)/112 and (11n mod 336)/336 in
integer arithmetic, with no accumulated rounding over any run length. This
gives f_II = 178.75 · 4.5 MHz/286 = 2 812 500 Hz exactly. The standard's
"2 812 499 Hz" is a rounding (HLD §3.3). The modulation term is added in
`double` and reduced modulo one cycle.

**Reference level (decision 1).** A low-frequency full-scale signal
(x = ±1.0, where Figure 5 has unity gain) is 100 % modulation, ±100 kHz
(§8.1). The deviation is k_d·y(t), so for a full-scale sine at f:

- 1 kHz: ±110.5 kHz;
- 2.37 kHz: ±150 kHz, the §8.1 limit (A3);
- above 2.37 kHz: beyond the limit.

**Over-deviation (decision 2).** A peak |k_d·y(t)| ≥ 150 kHz is a
validation error unless `audio_subcarrier_modulator.deviation_khz_at_full_scale`
is listed in `allow_out_of_tolerance`. In that case the audio is recorded
as given. Nothing is clipped, ever.

- `--validate` (and every run, which applies the same checks) scans the
  WAV pair, after A2 when CX is enabled (the compressed programme is what
  is recorded): y on a grid at 16 × 48 kHz over the run's times 0 ≤ t < T_run,
  reporting the peak and the first offending frame. On that grid, a single
  tone's peak can fall at most 1 − cos(π·24/768) = 0.48 % between grid
  points. The grid point g/16 is in file frame
  ⌊(590 625·g + 16·22·57)/(16·8008·118 125)⌋, from A3's exact position.
- A4 also checks |k_d·y| < 150 kHz at every Fm sample during the run, so a
  marginal case the validator's grid misses still stops the run with the
  same error. Between Fm samples the bound is 1 − cos(π·24 kHz/Fm) =
  3.9 × 10⁻⁷.

**Polarity (decision 3).** `polarity: positive` (default) means a higher
sample value gives a higher frequency. `negative` is allowed by §8.2. On a
run with EFM it is outside Amendment 2 §13.5, which ties a positive PCM
value (MSB = 0) to a positive deviation, so it is a validation error
unless allowed.

**Error budget.** The model must add far less noise and distortion than
any audio measurement can resolve. Isailović gives the system's audio S/N
as 60 dB, so the budget is ≤ −100 dB relative to 100 % modulation:

| Source | Bound |
|--------|-------|
| A3 kernel ripple and images | ≤ −100 dB (A3) |
| Phase rounding: θ in `double`, \|θ\| ≤ 2π·k_d·3600 s for a DC input over a full side, so ½ ulp ≤ 2.5 × 10⁻⁷ rad. As white phase noise at Fm, that is ≤ 6 × 10⁻⁵ Hz rms of deviation in 20 kHz | −184 dB |
| Carrier term | exact |
| S7 edge-time error δt. An edge error is a slice-level error δs = 2πf·√(1 − s²)·δt, and so a subcarrier phase error δs/a_A. At the measured rms of 0.006 ps (S7), this is 4.8 × 10⁻⁶ rad per edge, white at 2f ≈ 16 MHz: 2.8 × 10⁻³ Hz rms in 20 kHz | −151 dB |

**Implementation.** `src/audio_subcarrier_modulator/audio_subcarrier_modulator.cpp`:
`SubcarrierCyclesPerModellingSample` (f_c/Fm in lowest terms from the
quarter-line multiples 585 and 715), `AudioSubcarrierModulator`, which S6
pulls for each D3 block's samples, and `ScanAudioDeviation`, the
validator's scan (run from `run_setup.cpp`; the result is reported by
`ValidateAudioDeviation` in the project validator). θ is returned in turns,
reduced to [0, 1); θ′/2π in Hz.

## Parameters

| Register row | Value |
|--------------|-------|
| `A4.f1` | 146.25 fH = 2 301 136.36… Hz (fixed) |
| `A4.f2` | 178.75 fH = 2 812 500 Hz (fixed) |
| `A4.deviation` | 100 kHz at full scale |
| `A4.peak_limit` | ±150 kHz (§8.1) |
| `A4.polarity` | positive |
| `A4.initial_phase` | 0 (declared) |

## Assumptions and approximations

- Ideal oscillators: exactly line-locked, with no residual FM, phase noise
  or harmonic content. The subcarrier is cos θ. Its shape matters to S6,
  which sums it with the carrier before the limiter. No source gives a
  non-sinusoidal subcarrier.

## Input/output contract

- **In:** DA1′ from A3, per channel.
- **Out:** **DA2**: θ_I, θ′_I, θ_II and θ′_II as `double` at Fm, with
  t_n = n/Fm, the D3 grid. The phases are carried modulo 2π (cycles as
  integers plus a fraction, as S5 does).

## Project YAML block

`audio_subcarrier_modulator`:

| Key | Type | Default | Range | IEC tolerance |
|-----|------|---------|-------|---------------|
| `deviation_khz_at_full_scale` | float | 100 | 1–150 | — (the §8.1 peak limit is checked on the programme) |
| `polarity` | string | `positive` | `positive`, `negative` | `negative` is out of tolerance with EFM (Amd 2 §13.5) |

The block is valid only with `input.audio_pair`.

## Ideal setting

±100 kHz at full scale, positive polarity.

## Verification

- Unit tests (`tests/unit/test_audio_subcarrier_modulator.cpp`):
  - f_I/Fm = 3/112, f_II/Fm = 11/336, f_II = 2 812 500 Hz exactly;
  - with silence, the carrier term at n = 0 … 1000 equals 3n/112 and
    11n/336 exactly, and the frequencies are f_c to < 0.01 Hz;
  - the deviation of a constant input, for both polarities;
  - the deviation measured from θ′ by a sinusoid fit follows
    |1 + jωt₁| and its phase to 0.01 dB and 0.1° at 20 Hz, 100 Hz, 1, 2.122,
    5, 10, 15 and 20 kHz (plan Task 3.1);
  - a full-scale 1 kHz tone peaks at 100 kHz·|1 + jωt₁| = 110.5 kHz to
    2 × 10⁻⁵;
  - the over-deviation error, at a full-scale 2.0 kHz tone (accepted) and
    a 2.6 kHz tone (rejected, and accepted when allowed);
  - identical output for blocks of 1, 7, 4096 and the whole run;
  - the scan's peak, channel and first frame, and that it covers only the
    run's times.
- `tests/unit/test_run_setup.cpp`: a full-scale 4 kHz tone is refused with
  its first frame, and accepted when allowed.
- Functional (`tests/functional/test_audio_disc_output.cpp`): on the
  pinned videosynth's 0.5 full-scale 1 kHz tone, `--validate` reports a
  peak of 55.27 kHz (50 kHz·|1 + jωt₁|), and the tap's peak deviation
  matches it.
- Independent check (plan Task 5.2; `scripts/verify_stages.py`, see
  `scripts/audio_efm_checks.py`), on
  `tests/functional/projects/ntsc_audio_efm_round_trip_videosynth.yaml` at
  CAV 55 mm:
  - **Frequency, from the S7 edges.** On 10 frames of silent audio, with
    the video blanked so that the carrier is a line, each subcarrier's
    line phase is integrated exactly from the D4 edges over the two
    halves of the record. Both are on frequency to < 0.001 mHz:
    2 301 136.3636 Hz and 2 812 500.0000 Hz (tolerance 0.01 Hz).
  - **Deviation, from the tap.** 1 kHz at −10 dBFS (ToneI, frames
    130–131): the tap's fitted peak is 34.9582 kHz, against
    100 kHz·A·|1 + jωt₁| = 34.9581 kHz from a fit to the WAV:
    +0.00002 dB and +0.0000° (tolerance 0.01 dB and 0.1°). Channel II,
    silent, is exactly 0 Hz.
  - **Deviation, from the RF**: the A3 note's sweep and multitone table.
- Independent demodulation (plan Task 5.3): `reference_demod.py audio`
  recovers channels I and II from the captured DdD RF of the same disc by
  §8 alone, and the result is set against the WAV (the round-trip
  metrics' AU measurements, on the reference decoder):

  | Measurement | Channel I | Channel II | Prediction |
  |---|---|---|---|
  | Level, 1 kHz at −10 dBFS (AU1) | +0.0000 dB, −0.02° | +0.0000 dB, −0.02° | 0 dB ± 0.1 dB |
  | Response re 1 kHz, sweep, 20 Hz–15 kHz (AU2) | within 0.0005 dB | within 0.0011 dB | 0 dB ± 0.5 dB |
  | Response at 20 kHz | +0.0009 dB | +0.0003 dB | reported |
  | Multitone, each tone's gain | 0.000 dB worst | 0.000 dB worst | 0 dB |
  | THD+N, 1 kHz at −10 dBFS, 20 Hz–20 kHz (AU3) | −60.9 dB | −63.7 dB | reported; flagged above −60 dB |
  | Noise on silence, re 100 % (AU4) | −71.6 dB | −71.1 dB | reported; flagged above −60 dB |
  | Crosstalk, 1 kHz into the other channel (AU5) | −122.1 dB | −130.0 dB | reported; flagged above −60 dB |
  | Multitone leak into the other channel's tones | −91.3 dB | −87.8 dB | reported |
  | Polarity (AU6) | positive | positive | positive |
  | Delay, multitone phase slope (AU7) | 0.05 µs | 0.05 µs | reported |

  The THD+N is the noise floor, not distortion: the 1 kHz tone sits 10 dB
  below full scale, and its residual of −70.9 dB re full scale equals the
  silent channels' −71 dB. That floor comes from the RF the disc model
  gives a decoder, namely the DdD's 10-bit converter and the video
  carrier's sidebands. It is not the model's own ≤ −100 dB budget above,
  which only a noiseless decode would show. The level and response show
  that the RF carries the WAV through §8 alone, independently of ld-decode.

## Diagnostic tap

`audio_subcarrier_modulator`: per Fm sample, the deviation σ·k_d·y in Hz
for each channel, as a two-channel sampled tap (`float64` I and II
interleaved, representation DA2). The phases follow from it and are not
written.

## Open items

None.
