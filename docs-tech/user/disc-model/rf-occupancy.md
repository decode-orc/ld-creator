# RF occupancy by test pattern

Results of plan Task 6.3: for each test pattern, the instantaneous-frequency
range, the RF's occupied bandwidth and the residual above the capture
Nyquist frequency. Measured on the ideal disc by
[`scripts/verify_stages.py`](../../../scripts/README.md), without ld-decode.

## Method

- **Input:** one frame of each bundled legal-range videosynth pattern
  ([`scripts/projects/patterns_videosynth.yaml`](../../../scripts/projects/patterns_videosynth.yaml)),
  with no test lines and no impairments. 100 % bars and the full-range ramp
  are left out: their levels are outside the legal range, so no programme
  would carry them. Each pattern is run as a one-frame
  project at CAV 55 mm and 144.99 mm with the `domesday_duplicator` capture
  profile, and at 144.99 mm with `ideal`. The pitch is 1.6667 µm, and every
  other key is at its ideal default.
- **Instantaneous frequency:** from the `fm_phase_modulator` tap, the phase
  advance over each Fm interval (11.6 ns) divided by 2π·(1/Fm). This is the
  mean over the interval, so a peak narrower than 11.6 ns would read low.
  The column "H(f max)" is the readout transfer at the pattern's peak
  carrier, relative to its value at the 8.1 MHz blanking carrier, at
  55 mm (S11 note prediction).
- **Occupied band:** the band holding 99 % of the AC power of the player
  RF (`player_front_end` tap, 80 MHz), with 0.5 % cut from each side (Welch,
  2¹⁴-sample Hann segments).
- **Residual above Nyquist:** the power of the capture filter's output
  (`rf_capture` tap, 80 MHz, before the converter takes every second
  sample) above 20 MHz, relative to its total. This is the power that the
  decimation aliases. "Rejection" is the player RF's fraction above 20 MHz
  divided by the residual: the filter's effective stop-band attenuation
  on that spectrum.

## Results

Frequencies are in MHz. The instantaneous-frequency columns do not depend on
the radius.

| Pattern | f min | f max | H(f max), 55 mm | Occupied, 55 mm | Occupied, 144.99 mm | Player RF > 20 MHz, 144.99 mm | DdD residual, 144.99 mm | DdD rejection | Ideal residual, 144.99 mm | Ideal rejection |
|---------|-------|-------|-----------------|-----------------|---------------------|-------------------------------|-------------------------|---------------|---------------------------|-----------------|
| BLACK | 7.210 | 8.728 | −2.2 dB | 7.35–8.23 | 7.49–8.39 | −24.2 dB | −86.7 dB | 62.5 dB | −137.6 dB | 113.4 dB |
| 75_BARS | 7.079 | 10.275 | −9.3 dB | 4.61–9.38 | 4.87–12.39 | −24.8 dB | −80.9 dB | 56.1 dB | −134.6 dB | 109.8 dB |
| SMPTE_BARS_001 | 7.075 | 10.214 | −9.0 dB | 4.58–9.32 | 4.88–12.38 | −24.8 dB | −80.8 dB | 56.0 dB | −134.6 dB | 109.8 dB |
| PLUGE | 7.210 | 9.918 | −7.4 dB | 7.32–9.32 | 7.49–9.42 | −24.4 dB | −86.7 dB | 62.3 dB | −137.1 dB | 112.7 dB |
| GREY_5H_STEP | 7.210 | 10.275 | −9.3 dB | 7.20–9.37 | 7.49–9.60 | −25.6 dB | −86.6 dB | 61.0 dB | −137.0 dB | 111.4 dB |
| LUMA_RAMP | 7.210 | 9.936 | −7.5 dB | 6.99–9.29 | 7.47–9.42 | −25.6 dB | −86.4 dB | 60.8 dB | −136.3 dB | 110.6 dB |
| LEGAL_RAMP | 6.126 | 11.548 | −18.6 dB | 3.51–9.29 | 4.70–12.81 | −24.9 dB | −77.7 dB | 52.8 dB | −133.8 dB | 108.9 dB |
| MULTIBURST | 7.132 | 10.431 | −10.2 dB | 4.05–9.32 | 5.18–12.33 | −25.3 dB | −82.4 dB | 57.1 dB | −135.1 dB | 109.8 dB |
| LUMA_ZONE_PLATE | 7.119 | 10.386 | −10.0 dB | 3.83–9.39 | 5.30–12.14 | −25.3 dB | −82.4 dB | 57.0 dB | −135.0 dB | 109.7 dB |
| CHROMA_ZONE_PLATE | 7.210 | 9.470 | −5.3 dB | 6.07–8.83 | 7.48–8.99 | −25.8 dB | −86.5 dB | 60.7 dB | −136.2 dB | 110.4 dB |
| GREEN_MAGENTA_EDGES | 6.709 | 11.034 | −14.2 dB | 3.92–9.01 | 4.97–12.45 | −25.0 dB | −82.0 dB | 57.0 dB | −134.2 dB | 109.2 dB |
| TARTAN | 6.915 | 10.311 | −9.5 dB | 4.61–9.37 | 4.86–12.39 | −24.8 dB | −80.9 dB | 56.1 dB | −134.5 dB | 109.7 dB |
| PHOTO_BUTTERFLY | 7.210 | 9.930 | −7.5 dB | 5.16–9.16 | 7.46–9.40 | −25.5 dB | −86.2 dB | 60.7 dB | −136.1 dB | 110.6 dB |

At 55 mm the readout cuts off at 13.09 MHz, so the player RF has no power
above 20 MHz. The DdD filter's output there is −189 to −192 dB of its total:
rounding error.

## Against the stage notes

- **S4 overshoot limits.** Every pattern stays inside the 4.78–12.15 MHz
  that [S4](s04-video-pre-emphasis.md) derives for an instantaneous
  sync-to-white step. The widest swing is LEGAL_RAMP's, 6.13–11.55 MHz. A
  4fsc input is band-limited, so its overshoot is smaller than an ideal
  step's, as the note expects.
- **S11 attenuation of overshoots.** [S11](s11-optical-readout.md)
  predicted that excursions towards 12 MHz are strongly attenuated by the
  readout at the inner radius. Measured: patterns peak at 8.7–11.5 MHz,
  where H at 55 mm is 2–19 dB below its value at the blanking carrier.
- **S13 stop band.** [S13](s13-rf-capture.md) gives the DdD chain, with
  its filter fitted to the measured board, at least 41.1 dB down above
  20 MHz, and the `ideal` profile at least 98 dB. On these spectra the
  effective rejection is 52.8–62.5 dB and 108.9–113.4 dB. The highest DdD
  residual, −77.7 dB of the RF power, is at 144.99 mm on the legal ramp.
- **Occupied band.** At 144.99 mm the RF reaches 12.8 MHz (LEGAL_RAMP)
  before the 0.5 % tail. At 55 mm the readout attenuates the upper
  sidebands, so the occupied band shifts down, to as low as 3.5 MHz on
  the legal ramp.

Nothing here contradicts a stage note, so Task 6.3 raises no open item.

## With audio and EFM

Results of the audio and EFM plan's Task 5.5, from the same script
(`scripts/audio_efm_checks.py`). The disc is the ideal disc at CAV 55 mm
with the DdD capture, recording
`tests/functional/projects/ntsc_audio_efm_round_trip_videosynth.yaml`:
analogue audio at −30 dB and EFM digital audio at −27 dB.

**Spectrum below 3.5 MHz.** The captured RF of frames 60–309 (the Silence,
tone, sweep and multitone sections; Welch, 2²⁰-sample Hann segments),
as each band's share of the RF's total power:

| Band (MHz) | Holds | Power re total |
|------------|-------|----------------|
| 0–0.02 | EFM below 20 kHz, after Figure 24's 75 µs high-pass and the DdD's coupling | −18.4 dB |
| 0.02–0.5 | EFM, the bulk of its power (Figure 24's shelf boosts below 32 kHz) | −4.4 dB |
| 0.5–1.0 | EFM | −12.9 dB |
| 1.0–1.75 | EFM to the Figure 23 corner | −22.8 dB |
| 1.75–2.15 | Figure 23 stop band, and 2f_I − f_II | −38.6 dB |
| 2.15–2.45 | Subcarrier I, ±150 kHz | −20.4 dB |
| 2.45–2.66 | Between the subcarriers (f_c − 2f_II, EFM intermodulation) | −48.3 dB |
| 2.66–2.96 | Subcarrier II | −21.2 dB |
| 2.96–3.5 | f_c − f_I − f_II and the carrier's lower sidebands | −37.5 dB |

The EFM holds a large share because the readout passes low spatial
frequencies almost fully, while it attenuates the 8 MHz carrier at 55 mm
(S11). Nothing above it is unexpected: the subcarrier bands and the gaps
around them stand where S6 puts their lines.

**Residual above Nyquist.** For one frame of 75 % bars (frame 135), the
capture filter's output above 20 MHz is −193.6 dB of its total with audio
and EFM, against −191.4 dB without. That is rounding, as at 55 mm in the
table above: the readout leaves nothing above 13 MHz. Audio and EFM add
power at low frequencies only, so they cannot raise the residual.

**The DdD capture chain over the EFM band.** The `player_front_end` →
`rf_capture` transfer on the same frame, re 1 MHz, against the S13
note's AC coupling (3.18 kHz) and amplifier shelf (zero 936 Hz, pole
7.96 kHz) alone:

| f | Measured | Coupling and shelf |
|---|---|---|
| 2 kHz | −16.35 dB | −16.89 dB |
| 5 kHz | −6.57 dB | −6.81 dB |
| 10 kHz | −2.29 dB | −2.51 dB |
| 20 kHz | −0.55 dB | −0.74 dB |
| 50 kHz | +0.07 dB | −0.13 dB |
| 100 kHz | +0.16 dB | −0.03 dB |
| 300 kHz | +0.17 dB | −0.00 dB |
| 1.5 MHz | −0.24 dB | −0.00 dB |
| 1.75 MHz | −0.33 dB | −0.00 dB |

The coupling and shelf account for the low end. The rest, +0.17 dB at
100–300 kHz and −0.33 dB at 1.75 MHz, is the rest of the fitted S13 chain,
whose measured board response the model follows. Below 10 kHz the DdD
removes part of the EFM's lowest frequencies, which Figure 24's 75 µs
high-pass has already reduced. Whether the band is still intact is shown
by decoding it. From the captured RF, with only Figure 24 undone and the
coupling left in, every t-value of the programme EFM (117 784) and of the
data run across its gap (300 871) equals the truth with an ideal clock,
with eyes of 0.216 and 0.180, against 0.342 and 0.372 from the pit
pattern (E2 note, "Verification"). The S13 coupling therefore leaves the
EFM band intact.

Nothing here contradicts a stage note. One effect is raised as an open item
in the E2 note: on 75 % bars the video carrier's sidebands reach the EFM
band, enough to cost an ideal slicer one bit in 568 076.

## PAL (IEC 60856)

Results of the [PAL plan](../pal-parity-plan.md)'s Task 6.5, from
`scripts/verify_stages.py --standard pal`, which takes every value below
from IEC 60856 and the stage notes' PAL sections.

### Method

As NTSC, with these differences:

- **Input:**
  [`scripts/projects/pal_patterns_videosynth.yaml`](../../../scripts/projects/pal_patterns_videosynth.yaml),
  the same thirteen patterns at 720×576 (SMPTE_BARS, the 625-line
  version, in place of SMPTE_BARS_001), with the §9.1.2 pilot burst on,
  as every PAL LaserVision disc carries it.
- **Radii and speed:** CAV at 55 mm and 144.99 mm, at 25 rev/s.
- **H(f max)** is relative to the 7.1 MHz blanking carrier.
- **Limits:** [S4](s04-video-pre-emphasis.md#pal-iec-60856) derives
  1.96–12.36 MHz for an instantaneous step from the pilot's trough to
  white. The readout cuts off at 10.92 MHz at 55 mm
  ([S11](s11-optical-readout.md#pal-iec-60856)).

### Results

Frequencies are in MHz; "inner" is 55 mm and "outer" 144.99 mm.

| Pattern | f min | f max | H(f max), inner | Occupied, inner | Occupied, outer | Player RF > 20 MHz, outer | DdD residual, outer | DdD rejection | Ideal residual, outer | Ideal rejection |
|---------|-------|-------|-----------------|-----------------|-----------------|---------------------------|---------------------|---------------|-----------------------|-----------------|
| BLACK | 5.464 | 7.983 | −4.3 dB | 2.92–7.14 | 6.62–7.31 | −26.0 dB | −72.2 dB | 46.2 dB | −131.7 dB | 105.7 dB |
| 75_BARS | 5.464 | 9.025 | −11.3 dB | 2.57–7.96 | 2.86–11.90 | −27.9 dB | −74.6 dB | 46.6 dB | −133.8 dB | 105.9 dB |
| SMPTE_BARS | 5.464 | 9.162 | −12.4 dB | 2.60–7.91 | 2.87–11.87 | −27.8 dB | −74.4 dB | 46.6 dB | −133.8 dB | 106.0 dB |
| PLUGE | 5.464 | 8.529 | −7.6 dB | 2.91–7.91 | 6.61–7.96 | −26.2 dB | −72.5 dB | 46.3 dB | −132.0 dB | 105.7 dB |
| GREY_5H_STEP | 5.464 | 8.962 | −10.8 dB | 2.86–7.96 | 6.60–8.16 | −27.5 dB | −74.5 dB | 47.0 dB | −134.3 dB | 106.8 dB |
| LUMA_RAMP | 5.464 | 8.759 | −9.2 dB | 2.87–7.90 | 6.52–8.01 | −27.6 dB | −74.8 dB | 47.2 dB | −133.9 dB | 106.3 dB |
| LEGAL_RAMP | 4.765 | 10.303 | −27.8 dB | 2.44–7.89 | 2.75–12.22 | −28.5 dB | −75.2 dB | 46.7 dB | −135.0 dB | 106.5 dB |
| MULTIBURST | 5.464 | 9.185 | −12.6 dB | 1.78–8.01 | 3.03–10.90 | −28.1 dB | −74.2 dB | 46.1 dB | −134.5 dB | 106.4 dB |
| LUMA_ZONE_PLATE | 5.464 | 9.296 | −13.7 dB | 1.02–7.94 | 3.07–10.68 | −28.0 dB | −73.9 dB | 45.9 dB | −134.7 dB | 106.7 dB |
| CHROMA_ZONE_PLATE | 5.464 | 8.165 | −5.3 dB | 2.75–7.58 | 6.50–7.68 | −27.8 dB | −75.4 dB | 47.6 dB | −136.7 dB | 108.9 dB |
| GREEN_MAGENTA_EDGES | 5.181 | 10.410 | −30.4 dB | 2.15–7.81 | 2.91–12.00 | −28.6 dB | −75.3 dB | 46.7 dB | −135.1 dB | 106.5 dB |
| TARTAN | 5.464 | 9.419 | −14.9 dB | 2.56–7.96 | 2.86–11.88 | −27.9 dB | −74.5 dB | 46.5 dB | −133.9 dB | 106.0 dB |
| PHOTO_BUTTERFLY | 5.464 | 8.653 | −8.5 dB | 2.84–7.80 | 6.46–8.01 | −27.5 dB | −74.8 dB | 47.3 dB | −133.8 dB | 106.3 dB |

At 55 mm the player RF has no power above 20 MHz. The DdD filter's output
there is −190 to −194 dB of its total: rounding, as on NTSC.

### Against the stage notes

- **The pilot burst sets the floor.** Eleven patterns share f min,
  5.464 MHz. Their own levels reach no lower than the sync tip,
  6.757 MHz. The floor is the pilot burst on the syncs, after
  pre-emphasis:
  - BLACK's lowest carrier is on the pilot of an equalising pulse, at its
    onset (line 311, 33.9 µs).
  - Its highest, 7.983 MHz, is near the end of a line-sync pilot (3.9 µs
    after 0H).
  - [S4](s04-video-pre-emphasis.md#pal-iec-60856) predicts 5.488–8.027 MHz
    for a settled burst of 600 mV peak to peak. For an onset at the worst
    phase, band-limited to 2fsc, it predicts 5.427 MHz.
  - Mid-burst, the pilot check of `verify_stages.py` finds the lowest
    carrier at 5.63 MHz, within 2 kHz of the S4 and S5 prediction for the
    pinned videosynth's waveform. That waveform is a triangle, not the
    §9.1.2 sine (a known departure, plan Task 1.6).
  - LEGAL_RAMP and GREEN_MAGENTA_EDGES undershoot lower, to 4.77 and
    5.18 MHz, at their own edges.
- **S4 overshoot limits.** Every pattern stays inside 1.96–12.36 MHz. The
  widest swing is LEGAL_RAMP's, 4.77–10.30 MHz.
- **S11 attenuation of overshoots.** At 55 mm the patterns peak at
  7.98–10.41 MHz, where the readout is 4–30 dB below its value at
  blanking. GREEN_MAGENTA_EDGES' peak, 10.41 MHz, lies just inside the
  10.92 MHz cut-off.
- **S13 stop band.** The effective rejection is 45.9–47.6 dB for the DdD
  chain and 105.7–108.9 dB for `ideal`. S13 gives at least 41.1 dB and
  98 dB. The highest DdD residual is −72.2 dB, on BLACK at 144.99 mm.
  The DdD rejection is 5–17 dB below NTSC's: the carrier's third
  harmonic, 3 × 6.76–7.9 = 20.3–23.7 MHz, lies just above 20 MHz, where
  the filter attenuates least. NTSC's lies at 22.8–27.9 MHz.
- **Occupied band.** At 144.99 mm the RF reaches 12.2 MHz (LEGAL_RAMP).
  At 55 mm the occupied band ends by 8.0 MHz. It starts as low as
  1.0 MHz (LUMA_ZONE_PLATE), on the lower sidebands. The
  pilot's 3.75 MHz and its sidebands add to every pattern's band: BLACK
  occupies 2.92–7.14 MHz at 55 mm, against NTSC's 7.35–8.23 MHz.

Nothing here contradicts a stage note.

### With audio and EFM

On PAL a disc carries analogue audio or EFM, never both (IEC 60856
Amendment 2 §13.4). Both lie below 1.75 MHz. The PAL checks of
`scripts/audio_efm_checks.py` (Task 6.4) decode both from the captured
DdD RF of the CAV 55 mm disc:
- the analogue audio at −26 dB, its decoded 1 kHz level within 0.0001 dB
  of the WAV;
- every EFM t-value of the digital silence (338 723) and of the data run
  across its gap (216 606), with an ideal clock.
