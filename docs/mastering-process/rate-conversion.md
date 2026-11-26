# Rate Conversion

Step 2 of 14 · Programme · previous: [Programme input](programme-input.md) · next: [Group-delay pre-distortion](group-delay-predistortion.md)

## In real mastering

Nothing: the mastering electronics are analogue and the signal is continuous. This step exists only inside the model.

## What ld-creator does

The video arrives at 4fsc, about 14.3 MHz. That is enough to describe the video itself, but not the steps that follow. Each pit edge must be placed to within a few picoseconds, and the frequency-modulated carrier swings as high as about 12 MHz. So the video is resampled to the **modelling rate**:

```
Fm = 24 fsc = 945/11 MHz ≈ 85.909 MHz
```

That is exactly 6 modelling-rate samples per input sample.

The resampler is a band-limited interpolator (a Kaiser-windowed sinc, 40 taps per output sample). It is designed to add no error of its own that matters: from 0 to 6 MHz its magnitude error is under 0.01 dB and its delay error under 0.1 ns. That is ten times inside the tolerances of the next two steps.

## Settings

None.

## Checking it

The `video_rate_converter` [diagnostic tap](../reference/diagnostic-taps.md) writes the video in IRE at the modelling rate.

## Technical detail

[S2 developer note](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/disc-model/s02-video-rate-converter.md){target="_blank"}: why 24 fsc, and the error budget it meets.
