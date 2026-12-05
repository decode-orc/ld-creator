# S3 — Group-delay pre-distortion (`group_delay_predistorter`)

## Physical process

Before cutting, the mastering chain pre-distorts the group delay of the video
signal. The purpose, in the standard's words, is "to equalize the group delay
distortion of the playback low-pass filter": a player's video low-pass filter
delays high frequencies more than low ones, and the disc carries the opposite
distortion so that the player's output is flat.

## Sources

- IEC 60857-1986 §9.1.7, the table and Figure 8.
- IEC 60857-1986 Amendment 2 replaces Figure 8. The new figure has the same
  curve and tolerance band; its axis label reads 3.58 MHz where the original
  reads 3.6.

## Model and equations

The §9.1.7 specification, with delay relative to 0.5 MHz:

| f (MHz) | t_d (ns) | Tolerance (ns) |
|---------|----------|----------------|
| 0.5 | 0 (reference) | — |
| 2 | −15 | ±15 |
| 3 | −45 | ±15 |
| 3.58 | −80 | ±15 |
| 4 | −135 | ±30 |
| 4.2 | −200 | ±50 |

Figure 8 also shows a ±15 ns band from 0 to 0.5 MHz, and draws the nominal
curve and the band edges as straight lines between the table frequencies.

The stage is a filter with:

- **flat magnitude** — §9.1.7 specifies delay only;
- **group delay** `τ(f) = τ_b + t_d(f)`, where `τ_b` is a constant bulk
  delay. A causal filter cannot have negative delay, so a constant is
  needed to make the response realisable.

The stage then advances its output by `τ_b` (an exact shift of the time
origin, possible because the model is not real time). So a 0.5 MHz component
leaves with no delay to within 0.3 ns (the fit's residual), which is what "0.5 MHz reference" means. Signals are
never delayed by S3 as a whole.

### Design (plan Task 3.2)

**Target curve.** t_d(f) is the shape-preserving cubic of Fritsch and Butland
(SIAM J. Sci. Stat. Comput. 5, 1984) through (0, 0) and the table points,
with zero slope at both ends, held constant below 0 and above the last
point. It passes through every table point, has a continuous slope, and
between two points stays within their values. Below 0.5 MHz it is 0, the
middle of the ±15 ns band. Above 4.2 MHz it holds −200 ns.

**Filter.** An FIR filter of 48 taps spaced one 4fsc period (69.8 ns) apart,
applied at Fm as y[m] = Σₖ cₖ·x[m + D − 6k]. Its response repeats every 4fsc.
That is exact for D2, whose content S2 confines below 2fsc (images ≥ 91.5 dB
down), and it costs 48 multiply-adds per sample instead of the 288 of the
same span at full rate.

**Fit.** The taps minimise the weighted squared error between the filter's
complex response and the target e^{−j2π(f·τ_b + ∫₀ᶠ t_d)}. The grid runs from
0 to 6.8 MHz in 10 kHz steps. The weight is 1 up to the last table
frequency and 0.1 above it, which keeps the magnitude flat. The normal
equations are solved by Cholesky factorisation, with a ridge of 10⁻⁶ of the
diagonal, because the band left free near 2fsc makes them nearly singular.
The taps are then scaled to sum to 1, so the DC gain is 1 and constant
video levels (sync tip, blanking, white) pass unchanged. The design runs
when the stage is built, because `delay_ns` is a project key; its sines and
cosines come from basic arithmetic only (`src/dsp/`), so the taps are the
same on every host.

**Bulk delay.** τ_b puts the spread of target delays in the middle of the
filter's span, (47/2)·T − min(t_d)/2. It is rounded to whole Fm periods, D,
so that removing it is an exact shift. For the §9.1.7 table, D = 150
(1 746.03 ns).

**Realised response** at the §9.1.7 table, relative to 0.5 MHz:

| f (MHz) | Nominal (ns) | Realised (ns) | Middle third of tolerance |
|---------|--------------|---------------|---------------------------|
| 2 | −15 | −15.6 | ±5 |
| 3 | −45 | −46.3 | ±5 |
| 3.58 | −80 | −81.7 | ±5 |
| 4 | −135 | −141.1 | ±10 |
| 4.2 | −200 | −193.2 | ±16.7 |

The magnitude is within 0.0064 dB from 0 to 4.2 MHz and within 0.054 dB to
6.5 MHz (the largest deviation, between 6.4 and 6.5 MHz). Above 6.8 MHz, outside the fit, it falls (−4.4 dB at 7 MHz,
−16 dB at 2fsc), where D2 has no content. The 4 MHz point is the furthest
from nominal because the target's slope goes to zero at 4.2 MHz.

**Interaction with pre-emphasis.** S4's transfer function has a large group
delay of its own: −200 ns at DC, −54 ns at 0.5 MHz and +8.4 ns at fsc (see
[S4](s04-video-pre-emphasis.md)).
The player's de-emphasis is the exact inverse of §9.2.4, so that delay
cancels between disc and player. §9.1.7 is therefore applied to the video
signal on its own, and S4's delay is not counted against it. The two stages
are linear and time-invariant, so their order does not change the result.
The order S3 → S4 follows the standard's structure: §9.1 is the video signal
and §9.2.4 is applied "prior to modulation".

**Above 4.2 MHz.** §9.1.7 is silent. The target holds the last delay, and
the filter keeps a flat magnitude to 6.5 MHz. This is recorded as a
modelling decision: NTSC video is band-limited to 4.2 MHz (SMPTE 170M), and
the player low-pass filter that §9.1.7 equalises removes content above it.

## Parameters

| Register row | Value |
|--------------|-------|
| `S3.enabled` | `true` |
| `S3.delay_points` | The §9.1.7 table |
| `S3.target_curve` | Monotone cubic through the table |
| `S3.filter_taps` | 48 at 4fsc spacing |
| `S3.design_band` | Weighted least squares, 0–6.8 MHz |
| `S3.bulk_delay` | Span centre, whole Fm periods |

## Assumptions and approximations

- The realised delay between table frequencies follows the filter's smooth
  curve, not Figure 8's straight lines. The requirement is that it stays
  inside the Figure 8 band, whose edges are straight lines between the
  tolerance points.
- The magnitude error of the realised filter is ≤ 0.1 dB to 4.2 MHz (plan
  Task 3.2); realised: 0.0064 dB.
- Outside the run the input is 0 IRE, as in S2.

## Input/output contract

- **In/out:** D2. The time origin is unchanged; the bulk delay is removed.

## Project YAML block

`group_delay_predistorter`:

| Key | Type | Default | Range | IEC tolerance |
|-----|------|---------|-------|---------------|
| `enabled` | bool | `true` | — | `false` is out of tolerance (§9.1.7 "shall") |
| `delay_ns` | list of `[f_mhz, ns]` | the §9.1.7 table | f in 0.5–4.2 MHz, ascending; the first point must be `[0.5, 0]` | each point within its §9.1.7 tolerance |

## Ideal setting

On, with the nominal §9.1.7 curve. "Ideal" means a disc nominal in every IEC
parameter, and §9.1.7 is mandatory. `enabled: false` exists only for A/B
comparisons and must be listed in `allow_out_of_tolerance`.

## Verification

`tests/unit/test_group_delay_predistorter.cpp`:

- group delay at the six table frequencies within the middle third of each
  tolerance (plan Task 3.2);
- group delay inside the Figure 8 band every 10 kHz from 0 to 4.2 MHz;
- magnitude within ±0.1 dB to 4.2 MHz, taps summing to 1;
- a streamed 3.58 MHz sinusoid has the designed filter's gain and phase,
  which checks the advance;
- `enabled: false` passes D2 unchanged; output identical for any block size.

**Independent check.** `scripts/verify_stages.py` (plan Task 6.2) checks the taps of real runs with tools written independently of the implementation ([scripts/README.md](../../../scripts/README.md)). The response is measured, not designed: H =
P_xy/P_xx (Welch, 2¹⁵-sample Hann segments) between the `video_rate_converter`
and `group_delay_predistorter` taps of one frame of a photograph with NTC-7
and FCC test lines (2T, multiburst, bars). Group delay is the slope of a
power-weighted line fit to arg H over ±50 kHz:

| f (MHz) | Nominal (ns) | Measured (ns) | Realised, above (ns) | Middle third |
|---------|--------------|---------------|----------------------|--------------|
| 2 | −15 | −15.5 | −15.6 | ±5 |
| 3 | −45 | −46.4 | −46.3 | ±5 |
| 3.58 | −80 | −81.0 | −81.7 | ±5 |
| 4 | −135 | −140.5 | −141.1 | ±10 |
| 4.2 | −200 | −192.2 | −193.2 | ±16.7 |

Largest magnitude error, every 100 kHz from 0.1 to 4.2 MHz: +0.0063 dB
(limit ±0.1 dB). The measured delays are within 0.7 ns of the designed
filter's, which is the resolution of the ±50 kHz fit.

## Diagnostic tap

`group_delay_predistorter`: D2 after the stage.

## Open items

- None for the specification. Whether a given decoder applies the matching
  playback equalisation is a measurement, made through the 12.5T pulse in the
  round trip ([metrics](../ntsc-round-trip-metrics.md)).

## PAL (IEC 60856)

Implemented ([PAL plan](../pal-parity-plan.md) Task 3.2). The method is
NTSC's; the table, the tap spacing, the tap count and the fit band change,
and the taps are re-fitted: 58 taps (NTSC 48), an advance of 182 samples
(NTSC 150), weight 1 across the 5.5 MHz video band. The realised delays
are the ones predicted below, each within 0.15 ns in the unit tests
(−9.4, −34.7, −86.1, −136.4 and −198.4 ns at the table's points, −67.3 ns
at the 3.75 MHz pilot), inside Figure 11's band, with the magnitude flat
within 0.006 dB to 5.5 MHz.

### Physical process

As NTSC. IEC 60856 §9.1.6 gives the same purpose, in the same words.

### Sources

- IEC 60856 §9.1.6, the table and Figure 11. Amendments 1 and 2 do not
  change §9.1.6 or Figure 11.
- Plan Task 1.5, decision 3: the PAL video band is 5.5 MHz.

### Model and equations

The §9.1.6 specification, with delay relative to 0.5 MHz:

| f (MHz) | t_d (ns) | Tolerance (ns) | Middle third (ns) |
|---------|----------|----------------|-------------------|
| 0.5 | 0 (reference) | — | — |
| 2.0 | −10 | ±15 | ±5 |
| 3.0 | −35 | ±15 | ±5 |
| 4.0 | −85 | ±20 | ±6.7 |
| 4.43 | −135 | ±20 | ±6.7 |
| 4.8 | −200 | ±50 | ±16.7 |

Figure 11 draws a ±15 ns band below 0.5 MHz, narrowing to the reference
at 0.5 MHz, and above it straight lines between the tolerance points
(+5/−25 ns at 2 MHz to −150/−250 ns at 4.8 MHz).

**Carried over from NTSC unchanged:** flat magnitude, group delay
`τ_b + t_d(f)` with the bulk delay removed by an exact shift; the
Fritsch–Butland target through (0, 0) and the table, zero slope at both
ends, held at −200 ns above 4.8 MHz; taps one 4fsc period apart applied at
Fm with stride 6 (y[m] = Σₖ cₖ·x[m + D − 6k]); the weighted least-squares
fit on a 10 kHz grid by Cholesky with a 10⁻⁶ ridge; taps scaled to sum to
1; bulk delay at the span centre, (N − 1)/2·T − min(t_d)/2, rounded to
whole Fm periods; the design run when the stage is built.

**Re-fitted for PAL:**

| Item | NTSC | PAL | Why |
|------|------|-----|-----|
| Tap spacing T | 1/4fsc = 69.84 ns | 1/4fsc = 56.39 ns | 4fsc |
| Taps N | 48 | 58 | The same span: 3.21 µs against 3.28 µs |
| Fit band | 0–6.8 MHz | 0–8.4 MHz | 0.95 × 2fsc in both (2fsc = 7.16, 8.87 MHz) |
| Weight 1 up to | 4.2 MHz (last table point, video band) | 5.5 MHz (video band) | Flat magnitude across the video band, which on PAL extends past the last table point |
| Weight above | 0.1 | 0.1 | As NTSC |
| Bulk delay D | 150 Fm periods (1 746.03 ns) | 182 Fm periods (1 710.42 ns) | Span centre: 28.5·T + 100 ns = 1 707.0 ns |

**Predicted realised response,** computed in double precision from the
design above (a Python model of the NTSC design that reproduces the NTSC
note's realised values to 0.1 ns and 0.0001 dB), relative to 0.5 MHz:

| f (MHz) | Nominal (ns) | Realised (ns) | Middle third |
|---------|--------------|---------------|--------------|
| 2.0 | −10 | −9.4 | ±5 |
| 3.0 | −35 | −34.7 | ±5 |
| 3.75 (pilot burst) | −68.4 (target curve) | −67.3 | — |
| 4.0 | −85 | −86.1 | ±6.7 |
| 4.43 | −135 | −136.4 | ±6.7 |
| 4.8 | −200 | −198.4 | ±16.7 |

- Every 10 kHz from 0.6 to 4.8 MHz the realised delay is at least
  11.5 ns inside Figure 11's straight-line band (closest at 2.52 MHz);
  below 0.5 MHz it is within ±0.35 ns of 0.
- Magnitude within 0.0050 dB from 0 to 5.5 MHz, 0.0066 dB to 6 MHz,
  0.078 dB to 8.4 MHz; −7.5 dB at 2fsc, where D2 has no content.
- 48 taps (NTSC's count, a 2.65 µs span) would also meet the middle
  thirds, but with 4.43 MHz at −138.9 ns (3.9 of the 6.7 ns allowed) and
  0.0099 dB to 5.5 MHz.

Cost: 58 multiply-adds per Fm sample against 48.

**The pilot burst** (S1) passes the stage as video: it leaves 67 ns earlier
than 0.5 MHz content. The player's low-pass that §9.1.6 equalises restores
it, as for any 3.75 MHz video component.

**Interaction with pre-emphasis.** As NTSC. The PAL Figure 12 network has
−300 ns of group delay at DC, −64.1 ns at 0.5 MHz and +8.2 ns at fsc
([S4](s04-video-pre-emphasis.md#pal-iec-60856)); the de-emphasis cancels it.

**Above 4.8 MHz.** §9.1.6 is silent. The target holds −200 ns and the
magnitude is flat through the 5.5 MHz video band, as NTSC holds −200 ns
above 4.2 MHz.

### Parameters

| Register row | NTSC | PAL |
|--------------|------|-----|
| `S3.enabled` | `true` | `true` (§9.1.6 "shall") |
| `S3.delay_points` | §9.1.7 table | §9.1.6 table |
| `S3.target_curve` | Monotone cubic through the table | same |
| `S3.filter_taps` | 48 at 4fsc spacing | 58 at 4fsc spacing |
| `S3.design_band` | 0–6.8 MHz, weight 1 to 4.2 MHz | 0–8.4 MHz, weight 1 to 5.5 MHz |
| `S3.bulk_delay` | Span centre, whole Fm periods | same |

### Assumptions and approximations

As NTSC, with Figure 11 for Figure 8. The magnitude requirement (≤ 0.1 dB)
applies to 5.5 MHz.

### Input/output contract

As NTSC, in mV.

### Project YAML block

`group_delay_predistorter`, PAL defaults and ranges:

| Key | Default | Range | IEC tolerance |
|-----|---------|-------|---------------|
| `enabled` | `true` | — | `false` is out of tolerance (§9.1.6 "shall") |
| `delay_ns` | the §9.1.6 table | f in 0.5–4.8 MHz, ascending; first point `[0.5, 0]` | each point within its §9.1.6 tolerance |

### Ideal setting

As NTSC: on, with the nominal §9.1.6 curve.

### Verification

As NTSC, with the PAL values: the six table frequencies within the middle
third; inside the Figure 11 band every 10 kHz from 0 to 4.8 MHz;
magnitude within ±0.1 dB to 5.5 MHz, taps summing to 1; streamed 4.43 MHz
and 3.75 MHz sinusoids with the designed gain and phase.

Independent check (plan Task 6.2): H = P_xy/P_xx between the
`video_rate_converter` and `group_delay_predistorter` taps of a PAL frame
with the §9.1.3 VITS (line 20's 0.5–5.8 MHz bursts), group delay at the
table frequencies against Figure 11.
Result (`verify_stages.py --standard pal`, 2026-12-05): −9.4, −34.6, −85.8, −135.8 and −198.1 ns at 2,
3, 4, 4.43 and 4.8 MHz, each within 0.6 ns of the realised values above
and inside the middle third; magnitude within 0.0056 dB to 5.5 MHz.

### Diagnostic tap

As NTSC.

### Open items

1. Closed (plan Task 3.2): the C++ design (its own sines and cosines,
   `src/dsp/`) reproduces the Python model's realised values; the unit
   tests hold each within 0.15 ns of the table above, which gives them to
   0.1 ns.
2. Where real mastering inserted the pilot burst relative to the
   pre-distortion is unsourced. The model applies §9.1.6 to the whole
   video signal, pilot included, since §9.1.1 makes the pilot part of it.
