# Round-trip Testing

Round-trip testing measures how accurately ld-decode recovers a LaserDisc signal by starting from a signal whose every sample is known:

```
videosynth ──CVBS──► ld-creator ──RF──► ld-decode ──CVBS──► compare
     │                                                         ▲
     └────────────────── original (truth) ─────────────────────┘
```

1. **videosynth** generates the original: NTSC or PAL composite video with LaserVision VITS and VBI codes.
2. **ld-creator** modulates it into the RF a player would read from a disc.
3. **ld-decode** decodes that RF.
4. A comparator measures the decoded video against the original: levels, chroma, frequency response, pulse response, timing and the VBI codes.

The same RF is also decoded by a reference demodulator written from the LaserVision standard alone (IEC 60857 for NTSC, IEC 60856 for PAL). If it recovers the original, the RF itself is right by the standard.

The round trip covers NTSC by default: the video and, with `--audio`, the two analogue audio channels and the EFM channel, carrying digital audio or data (see [Audio and EFM](#audio-and-efm)). `--standard pal` runs the PAL round trip: the video and, with `--audio`, the analogue audio or the EFM, each on its own disc, and the impairment, sweep and tolerance runs (see [PAL](#pal)). The CX round trip runs on both standards (see [CX](#cx)).

## Running it

The round trip runs in the development shell, which holds the pinned videosynth and ld-decode and the analysis Python. Build ld-creator first, then run the script from the repository root:

```bash
nix develop "git+file://$PWD" --command cmake --build build
nix develop "git+file://$PWD" --command python3 -E -B scripts/round_trip.py
```

It writes everything into `build/round_trip/` (with `--standard pal`, `build/round_trip_pal/`):

| File | Contents |
|------|----------|
| `results.md` | The tool versions and, for each baseline, a table for ld-decode (on PAL, one per decode: defaults and servos off) and one for the reference demodulator: each measurement's minimum, mean and maximum, the frames outside its threshold, and the verdict |
| `results.json` | The same, with every individual value |
| `runs.log` | Every command run, its output and its run time |
| `round_trip.cvbs`, `<baseline>.ddd.flac`, `<baseline>_decoded.cvbs`, `<baseline>_reference.cvbs` | The truth, the RF, and the video decoded by ld-decode and by the reference demodulator; on PAL also `<baseline>_servos_off_decoded.cvbs`, ld-decode's decode with its VITS servos off |

The exit status is 0 when every measurement ld-decode is judged on is confirmed, 1 when one is refuted, and 2 when a tool fails or the comparator's own check fails (before any disc, the truth is compared with itself, which must be confirmed, and with itself plus 2 IRE on NTSC or 14 mV on PAL, which must be refuted). The verdicts follow ld-decode's measurements only; the reference demodulator's are reported.

## What is measured

This section and the next describe the NTSC round trip; PAL's comparator and baselines are under [PAL](#pal).

The comparator aligns the decode with the truth by picture number and measures the test signals every frame carries (VIRS, the NTC-7 composite and combination signals) and the VBI codes. Its method, every window and every threshold are defined in the repository's [round-trip metrics](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/ntsc-round-trip-metrics.md){target="_blank"}. The judged thresholds, and where they come from:

| Measurement | Threshold | Source |
|-------------|-----------|--------|
| L1–L5: blanking, sync tip, VIRS and NTC-7 levels | ±1 IRE | Model choice: ten times the 0.1 IRE error the model allows itself |
| C1, C3: chroma amplitude (VIRS; staircase, differential gain) | ±2 % | Model choice |
| C2, C3: chroma phase (VIRS; staircase, differential phase) | ±1° | Model choice |
| F1: multiburst, 0.5–3.58 MHz | ±0.5 dB (reported at 4.2 MHz) | Model choice |
| F2: 2T pulse amplitude | ±2 % | As C1 |
| F3: 12.5T pulse, chroma-to-luma gain and delay | ±2 %; ±15 ns | Gain: as C1. Delay: the IEC 60857 §9.1.7 group-delay tolerance at 3.58 MHz |
| V1–V3: FM picture number, white flag, 24-bit biphase codes | 100 % correct | Digital codes (IEC 60857 §10): any error is a failure |

The burst amplitude (B1), the chroma relative to the burst (C1b), the 2T pulse's duration (F2d), the timing of 0H and the burst (T1, T2) and the picture difference (P1) are reported, not judged: no threshold for them follows from a source.


## Baselines

The repository's `tests/functional/projects/` holds one videosynth project and one ld-creator project per baseline. The ld-creator projects differ only in their stage blocks:

| Baseline | ld-creator project | ld-decode options |
|----------|--------------------|-------------------|
| Carrier diagnostic (no disc) | `ntsc_round_trip_carrier.yaml` | `--NTSC -m 0` |
| Ideal disc, CAV, 55 mm | `ntsc_round_trip_cav_inner.yaml` | `--NTSC` |
| Ideal disc, CAV, 144.83 mm to 145 mm | `ntsc_round_trip_cav_outer.yaml` | `--NTSC` |
| Ideal disc, CLV, 10.1 m/s | `ntsc_round_trip_clv.yaml` | `--NTSC` |

Run a subset with `--baselines`, for example `--baselines carrier cav_inner`. A fifth baseline, `cav_inner_equalised` (`ntsc_round_trip_cav_inner_equalised.yaml`, decoded with `-m 0`), runs only when named: it removes the readout loss with the diagnostic `inverse` equaliser, to tell a fault in the readout model from one in ld-decode's compensation of it (see [Disc model](disc-model.md#decoding)).

The radii and speed are the IEC 60857 limits: the programme area runs from 55 mm to 145 mm (§4.10–4.12), and 10.1 m/s is the slowest CLV speed (§4.7.2). Every project uses a track pitch of 1.6667 µm, the 90 mm programme band divided by the 54 000 frames of a one-sided NTSC CAV disc (Derived), inside §4.15's 1.4–2.0 µm.

## Disc impairments: A/B runs

An impaired disc is judged against the ideal disc it was made from, not against the truth alone. Its project differs from a baseline's only in the impairment's keys (see [Disc model](disc-model.md#disc-impairments)). Crosstalk and tracking offset need pit geometry, and the aperture corrector needs the cutting exposure, so those runs are judged against the same disc without them instead. The pit-geometry and crosstalk projects that use the linear readout, alone and in the combined runs, name `optical_readout.model: linear`, which their recorded results use; without it the pits are read as phase pits. The comparator measures both decodes against the truth and reports, for each measurement, how much every frame changed from the baseline's decode. The A/B verdict is **confirmed** when every paired frame changed by no more than the measurement's threshold. Differences the baseline already has (for example the chroma differences the ideal disc shows) cancel.

| Option | Runs |
|--------|------|
| `--variants` | The committed A/B projects `ntsc_round_trip_cav_inner_<effect>.yaml`: eccentricity (51.7 µm, just inside §4.19.1), cutting exposure (the 0.6 µm spot and 0.5 threshold defaults), the aperture corrector, pit geometry (0.8 µm, 45° walls), focus (1.3 µm, §11.3.2), tilt (7.07 mrad radial and tangential, 10 mrad together, §11.3.1), and all of them together; surface noise (60 dB, within the 58–63 dB of typical discs, Badger & Allen 1982), detector noise (70 dB, 10 dB below the disc's, BBC Research Report RD 1986/01 §3.3), the `bbc_vlp830` player, crosstalk, and those together; and the [phase-pit readout](../mastering-process/optical-readout.md#phase-pits): 0.8 µm pits against the same pits read by the linear model, and 0.4 µm production pits with and without crosstalk |
| `--variants cav_inner_focus cav_inner_tilt` | The named ones only |
| `--sweep` | Each effect swept towards its IEC limit, at several radii: eccentricity, a time-base error at the §4.19.1 limit (9.9 µs p-p at 30 Hz, and 0.62 µs at 120 Hz, where the limit's 12 dB/octave roll-off gives 10 µs × (30/120)² = 0.625 µs), the cutting exposure's threshold and spot, the aperture corrector, pit width and depth, focus error, radial and tangential tilt, surface noise down to the IEC 60857 §12.2.2 minimum, detector noise, crosstalk across the §4.15 track-pitch range and with a tracking offset, phase pits across their widths, and every IEC-toleranced video parameter (§9.1.7 group delay, §9.2.2 blanking carrier, §9.2.3 deviation, §9.2.4 pre-emphasis) at both edges of its tolerance. Eccentricity goes past its §4.19.1 limit, to 90 µm at 55 and 145 mm, just above the largest eccentric part measured on real disc captures (88 µm, Measured on a GGV1069 capture from a CLD-V2800 player; round-trip metrics, "Readout outliers on real discs"). Every sweep point is written as a project file into `build/round_trip/sweep/`, and is kept with its resolved project and RF |
| `--sweep sweep_surface_noise_54p8` | The named sweep points only |

The baselines an A/B run needs are run with it. For example:

```bash
nix develop "git+file://$PWD" --command python3 -E -B scripts/round_trip.py \
    --baselines cav_inner cav_outer clv --variants --sweep --no-reference
```

`results.md` then has an "A/B" section for every variant, with the change in each measurement and the verdict. Unless `--no-reference` is given, each variant is also decoded by the reference demodulator and its change from the reference demodulator's decode of the baseline is reported beside it (not judged): it shows whether the RF itself carries the change. Variants with eccentricity or a time-base error are left out, because the reference demodulator has no time-base correction. `--reuse` keeps the RF and decodes already in the output directory and only rescores them. Besides C1, the tables report B1, the burst amplitude on the VIRS lines, and C1b, the VIRS chroma relative to that burst: ld-decode scales its chroma by the burst, so its C1 compares with the reference demodulator's C1b. Each run takes about two minutes, and those with surface noise or crosstalk two to three times as long, so the full sweep takes a few hours.

## Audio and EFM

`--audio` runs the audio and EFM discs. Their truth comes from two more videosynth projects in `tests/functional/projects/`, generated into the output directory together with the seeded media they read (`scripts/audio_efm_test_media.py`):

- `ntsc_audio_efm_round_trip_videosynth.yaml`: 330 frames with test audio on channel pair 0 (silence, a 1 kHz tone on each channel in turn, a 20 Hz–20 kHz sweep and a multitone) and EFM digital audio on pair 1.
- `ntsc_efm_data_round_trip_videosynth.yaml`: 235 frames of EFM data, 338 sectors that each hold their own address, with a gap where the stream stops and restarts.

For each of the four baselines (the carrier diagnostic and the three ideal discs) it records five discs:

| Run | Disc |
|-----|------|
| `audio_video_<baseline>` | The audio programme's video only: the reference for the next two |
| `audio_<baseline>` | With the analogue audio, at the IEC 60857 §7.2.2 −26 dB |
| `audio_efm_<baseline>` | With the analogue audio at the Amendment 2 §13.4 −30 dB and the EFM digital audio at −27 dB |
| `data_video_<baseline>` | The data programme's video only |
| `efm_data_<baseline>` | With the EFM data at −27 dB |

`--audio audio_efm_cav_inner` runs the named ones only, with their video-only reference. `--baselines --audio` runs the audio and EFM discs without the video baselines. The projects are written into `build/round_trip/audio/`, except `audio_efm_cav_inner` and `efm_data_cav_inner`, which are the committed `ntsc_audio_efm_round_trip.yaml` and `ntsc_efm_data_round_trip.yaml`.

ld-decode decodes each RF with the same options as its baseline and writes the analogue audio as a 48 kHz WAV and the EFM as a `.efm` beside its CVBS. Three comparisons follow:

- **Analogue audio** (`scripts/audio_compare.py`): the decoded WAV against the original's channel pair 0: level, frequency response, distortion and noise, noise on silence, crosstalk between the channels, polarity and delay. ld-decode writes 371 081 Hz of deviation as full scale (its `lddecode/dsp.py`), against 100 kHz for the original (IEC 60857 §8.1: ±100 kHz for 100 % modulation, which ld-creator places at digital full scale, a Model choice), so its level is expected \(20\log_{10}(371\,081/100\,000) = 11.39\) dB lower. The reference demodulator's audio is measured the same way.
- **EFM** (`scripts/efm_compare.py`): the decoded t-values against the original's; the block error rate, with an error check written from IEC 60908, judged against IEC 60857 Amendment 2 §13.1.6 (at most 8 × 10⁻² over any 10 s, 3 × 10⁻² recommended); and the subcode's track and time codes.
- **decode-orc**: decode-orc's EFM decoder, in the development shell as `orc-cli`, decodes the original `.efm` and ld-decode's into PCM audio or data sectors, which must be identical. Without `orc-cli` this comparison is skipped.

The analogue audio's level must match within ±0.1 dB, three times the 0.03 dB that the §8.3 pre-emphasis tolerance moves it at 1 kHz, and its response within ±0.5 dB to 15 kHz (Model choice, above the ±0.17 dB that tolerance allows there). Distortion, noise and crosstalk are reported and flagged above −60 dB, the system's audio signal-to-noise ratio (Isailović, *Videodisc and Optical Memory Systems*, §1.9.1). Decoded PCM, data sectors and subcode must be identical.

The video of every audio and EFM disc is also compared with its video-only disc as an A/B run: audio and EFM must not change any video measurement beyond its threshold.

`results.md` has an "Audio and EFM" section for each disc. The programmes are longer than the video baseline's, so the outer CAV discs start further in (144.44 mm and 144.60 mm) to end inside the IEC 60857 145 mm. A disc takes about five to eight minutes and a carrier-diagnostic run about two, so all twenty take about two hours.

### CX

Four more runs record a CX programme, `ntsc_cx_round_trip_videosynth.yaml`. It has the audio programme's sections, 10–30 dB quieter so that it stays inside ±150 kHz once compressed, with no EFM, and its programme status code says CX on. Each run is on the carrier diagnostic and on the inner CAV disc:

| Run | Disc |
|-----|------|
| `cx_off_<baseline>` | The CX programme with [CX compression](../mastering-process/cx-compression.md) off: the reference for the next |
| `cx_<baseline>` | With `audio_compressor.enabled: true` |

ld-decode does not expand CX, so its audio is compared with what was recorded: the compressor's output, which each run writes as an `audio_compressor` [tap](../reference/diagnostic-taps.md). The CX section of each disc also checks that the decode's level against the uncompressed programme equals the compressor's own gain, so no expansion has been applied. It reports the programme status code and whether it agrees with the run. On the A2-off runs it disagrees by design. `--audio cx_carrier cx_cav_inner` runs the four.

### Audio and EFM on impaired discs, and at their tolerances

Two more options record the audio programme, with analogue audio at −30 dB and EFM audio at −27 dB, on discs that differ from an ideal one in a single way:

```bash
nix develop "git+file://$PWD" --command python3 -E -B scripts/round_trip.py --baselines \
    --audio-impairments --audio-tolerance
```

| Option | Runs |
|--------|------|
| `--audio-impairments` | The inner CAV disc with [surface noise](../mastering-process/replication.md#surface-noise) at the IEC 60857 §12.2.2 limit (and the CLV disc with its own limit), a [time-base error](../mastering-process/playback-mechanics.md#eccentricity-and-time-base-error) of 9.9 µs at 30 Hz and of 0.62 µs at 120 Hz, 0.8 µm pits with and without [crosstalk](../mastering-process/optical-readout.md#crosstalk), and 0.4 and 0.8 µm [phase pits](../mastering-process/optical-readout.md#phase-pits) |
| `--audio-tolerance` | The inner CAV disc with each audio and EFM setting at each edge of its IEC tolerance: the subcarrier and EFM levels (±1 dB, §7.2.2, Amendment 2 §13.1.5 and §13.4), the audio pre-emphasis t₁ (±1.5 µs: the NTSC figure gives none, so IEC 60856 Figure 5's is used, a Model choice), the three EFM time constants (Amendment 2 Figure 24) and the EFM low-pass cutoff (1.7497–1.7578 MHz, Derived from the Amendment 2 §13.1.2 table) |

Each run is compared with the same programme on the disc without that one change, so ld-decode's own departures cancel. The audio's level and frequency response must not change beyond the thresholds above, 0.1 dB and 0.5 dB; the distortion, the noise on silence and the crosstalk are reported before and after, and for a noise run against the noise the disc model predicts. The EFM's block error rate must stay within IEC 60857 Amendment 2 §13.1.6's recommended 3 × 10⁻², and it is reported against the 8 × 10⁻² limit; decode-orc's PCM and the subcode must be intact. The video is compared too, but reported rather than judged, since the video round trip judges the impairments' effect on the video. Name runs after either option to run only those; each run's reference runs first. All of them take several hours.

### Disc defects

A disc with [defects](../mastering-process/replication.md#disc-defects) is judged in three ways: ld-decode's list of dropouts against the list ld-creator writes beside the RF (`<rf name>.dropouts.meta`), its picture away from the defects against the same disc without them, and its audio and EFM.

```bash
nix develop "git+file://$PWD" --command python3 -E -B scripts/round_trip.py --no-reference \
    --baselines cav_inner --variants cav_inner_dropouts --sweep <sweep_dropouts_ points> --audio-dropouts
```

| Option | Runs |
|--------|------|
| `--variants cav_inner_dropouts` | The committed `ntsc_round_trip_cav_inner_dropouts.yaml`: the inner CAV disc with spots at 10 per cm², the density of the median real capture |
| `--sweep sweep_dropouts_…` | Spots at about one a frame, with every one of depth 0.5, 0.75, 0.9 or 1, or every one a modulation loss; spots of 20, 200 and 950 µm (up to IEC 60857 §12.2.1's 100 µs at 55 mm) and defocused defects beyond it; densities from the cleanest real capture to 50 dropouts a frame; scratches across and along the track; and spots at 145 mm and on CLV |
| `--audio-dropouts` | The audio programme with analogue audio and EFM, with the defects of real captures: the median (10 per cm²), a dense disc (160 per cm²), a rotted one (3 800 per cm²) and a CLV disc with defocused defects |

`scripts/dropout_compare.py` matches ld-decode's dropouts to the truth, within a tolerance that allows for the spot's edge and the decode's time-base error, and counts hits, misses and false alarms by depth and length. A run is confirmed when every carrier lost whole for 0.5 µs or more is detected, when lines no defect touches (with one line either side) are within 1 IRE of the disc without defects, and when the frames no defect touches pass the A/B. Audio clicks, level and the EFM block errors are reported against what the defects could cause.

What the runs show (results and triage in the round-trip metrics, "Dropouts", in the repository's `docs-tech/user/`):

- **Away from its defects, a disc decodes as the ideal disc does.** ld-creator measures the capture's level on the disc without its defects, so the RF differs only at them, and a deep defect may clip a few samples.
- **ld-decode detects every full loss,** and every spot of depth 0.75 or more at 55 mm. It marks a long loss for its first 12 µs only, and misses short shallow ones at 145 mm, where the picture still moves.
- **Lines two or three away from a defect can change.** A defect on a sync pulse or burst re-times the lines either side in ld-decode, so at 15 dropouts a frame and more a few untouched lines change by 1–1.5 IRE.
- **The EFM.** Each dropout adds about one errored block. decode-orc's PCM stays exact at the median density but not at 160 per cm², where ld-decode's EFM clock slips at the defects. The subcode has no error correction, so any errored block in a section fails it.
- **PAL** (`--standard pal`, with `pal_round_trip_cav_inner_dropouts.yaml` and 800 µm spots for the size near the bound) runs the analogue audio and EFM discs separately. It differs from NTSC in a few ways: ld-decode detects most spots of depth 0.5, misses defocused defects of depth 0.80–0.89, does not re-time the lines next to a defect, and gives audio clicks at 160 per cm². The EFM's PCM stays exact at 160 per cm², but a few subcode sections fail from the median density up.

### Player time-base profiles

A real player's [time-base error](../mastering-process/playback-mechanics.md#eccentricity-and-time-base-error) is its rotation harmonics, servo wander and speed offset, measured on captures. The `sweep_time_base_profile_*` points put each measured player's profile on a baseline disc, with no eccentricity, and judge it against the same disc without it:

```bash
nix develop "git+file://$PWD" --command python3 -E -B scripts/round_trip.py \
    --output-dir build/round_trip_profiles --baselines cav_inner cav_outer clv \
    --sweep sweep_time_base_profile_v4300d sweep_time_base_profile_v4300d_145mm \
    sweep_time_base_profile_v4300d_clv sweep_time_base_profile_v2800 \
    sweep_time_base_profile_v2800_145mm sweep_time_base_profile_v2800_clv \
    sweep_time_base_profile_v4400 sweep_time_base_profile_banana1 \
    sweep_time_base_profile_v2800_eccentric sweep_time_base_profile_dropouts
```

| Point | Runs |
|-------|------|
| `sweep_time_base_profile_<player>` | The player's profile at 55 mm: two LD-V4300D units, the LD-V4400 and the CLD-V2800 |
| `…_145mm`, `…_clv` | The LD-V4300D's and the CLD-V2800's at 145 mm and on CLV, where the speed error at the rotation rate grows with radius |
| `sweep_time_base_profile_v2800_eccentric` | The CLD-V2800's profile with its disc's 69.6 µm eccentricity, beyond IEC 60857 §4.19.1 (with `allow_out_of_tolerance`) |
| `sweep_time_base_profile_dropouts` | Spots at 70 per cm² with a profile, judged against the same profile without defects, so that the run measures the dropouts and not the time-base error |

On PAL, `--standard pal --output-dir build/round_trip_pal_profiles` runs `sweep_time_base_profile_ggv1011`, `…_ggv1011_145mm`, `…_ggv1011_clv`, `…_ggv1011_eccentric` and `sweep_time_base_profile_dropouts` with the profile measured on GGV1011, each decoded twice as the other PAL runs are.

What the runs show (results in the round-trip metrics, "Round trip with player profiles", in the repository's `docs-tech/user/`): ld-decode follows every profile. No mean measurement moves beyond its prediction, on either standard, except the eccentric run's chroma-to-luma gain, which its eccentricity alone gives; only single frames of chroma phase and level change, within the decoder's own frame-to-frame scatter. Dropout detection is the same as without the profile.

### Playback events

A player does not always read the disc forward from start to end. It holds a still frame, steps, plays slow, fast or in reverse, jumps tracks when it is knocked, sticks on a scratch, and starts at any angle. ld-creator renders each of these as a [playback schedule](../mastering-process/playback-mechanics.md#playback-events) and writes the truth beside the RF: `<stem>.playback.json` lists every field the spot reads and every jump. `--playback` renders each mode of play, decodes it, and judges the decode against that truth:

```bash
nix develop "git+file://$PWD" --command python3 -E -B scripts/round_trip.py \
    --baselines cav_inner clv --output-dir build/round_trip_playback --playback
```

Name runs after `--playback` to run only those; with none named, all of them run. `--standard pal` runs PAL's, into the directory given.

| Run | What the player does |
|-----|----------------------|
| `still`, `step_forward`, `step_back`, `slow_half`, `fast_3`, `reverse_1` | CAV at 55 mm: the commanded modes of play, each a jump in the field blanking |
| `picture_stop` | CAV: the programme's picture stop code halts the player on its frame |
| `skip_forward`, `skip_back`, `sticking`, and `clv_…` | CAV and CLV: an unintended jump of 3 tracks forward or back, part way through a field, and a jump back 1 track every revolution |
| `random_start` | A read that starts at a random disc angle |
| `lead_in`, `lead_out`, `clv_lead_in`, `clv_lead_out` | A read from the lead-in into the programme, and from the programme into the lead-out, judged against `lead_cav_forward` or `lead_clv_forward` |
| `audio_skips` (PAL: `analogue_skips`, `efm_audio_skips`) | The audio programme with jumps and a still frame, judged against `audio_forward` |

Each run is judged by six measurements (J1–J6, defined under "Playback events" in the round-trip metrics, in the repository's `docs-tech/user/`):

- **J1, the field sequence.** The decoded fields are aligned with the fields the spot read, by their VBI codes and field parity. Every whole field read must be decoded once, in order, and no field may be invented.
- **J2, the picture.** Each field read whole is compared with the same field of the forward read's decode, by the usual video measurements on the field's own lines.
- **J3, recovery.** The lines after a jump until the decode is back within 1 IRE (PAL 7 mV) of the forward read's decode.
- **J4, the VBI.** The decoded picture numbers, chapter and status codes against the truth.
- **J5, analogue audio.** The decoded audio against `<stem>.played.wav`, segment by segment, with its gain and residual; the click at each jump is reported.
- **J6, EFM.** The decoded EFM against `<stem>.played.efm`: the block error rate between jumps, and the PCM after decode-orc, leaving out the sections that span a jump.

`results.md` gives each run's measurements and verdict, and the comparator checks itself on the first run by judging a decode built from the truth, with fields removed, doubled and swapped. The reference demodulator also decodes the runs its time base allows (CAV, or a read with no jumps), as a check on the judge.

**What the runs show.** On both standards ld-decode decodes every field the player read, in order, inventing none, and reads every code, including the lead-in, lead-out and picture stop codes. Between jumps, its audio level, EFM errors and decode-orc's PCM match a forward read. A whole run takes about 40 minutes on NTSC and 80 on PAL; `--reuse` re-judges existing decodes in a few minutes. The refutations are:

- **J2, chroma.** Single fields with chroma differential gain or phase a little beyond the thresholds: the decoder's noise at a new sampling phase, which a run with no jump at all shows as well.
- **J3 after a jump on CLV.** The field holding the jump is shorter or longer than a field. ld-decode either places the lines at their own numbers or carries them on in sequence; on PAL the lines carried on have their subcarrier rotated on the output's sampling grid, so J3's sample-by-sample comparison never recovers within that field.
- **ld-decode's chroma servo.** It can change its correction at a different moment in two decodes of the same fields, and J2 then sees the change rather than the jump.

The findings are recorded, with their evidence, in `ld-decode-findings.md` ("Playback events"), in the repository's `docs-tech/user/`.

### Signal loss, laser rot and spurs

`--signal-loss` judges a decode where the player loses the track, of a disc with laser rot, and of a player's and a capture's spurs. It needs the inner and outer CAV discs:

```bash
nix develop "git+file://$PWD" --command python3 -E -B scripts/round_trip.py \
    --baselines cav_inner cav_outer --signal-loss --output-dir build/round_trip_signal_loss
```

Name runs after `--signal-loss` to run only those, with the runs they are judged against. `--standard pal` runs PAL's, into the directory given; PAL has no CLD-V2600 run, as that is an NTSC player.

| Run | What it records |
|-----|-----------------|
| `crossing_still`, `crossing_scan` | A still frame whose one-track jumps [cross the tracks](../mastering-process/playback-mechanics.md#loss-of-tracking-and-start-up) within the field blanking, and two jumps of 10 tracks whose crossings run into the next field |
| `open_loop`, `clv_open_loop` | The tracking loop open for 45 ms on CAV and CLV |
| `start_up` | A player's start into the lead-in: focus, the spindle's run-up from part of its speed, then the programme |
| `rot_55mm`, `rot_145mm`, `rot_145mm_patchy`, `rot_145mm_spots` | [Laser rot](../mastering-process/replication.md#disc-defects) with its calibrated defaults at 55 and 145 mm, on half the disc's cells, and with the dropout sweep's spots |
| `spurs_v4300d`, `spurs_v2600` | A measured player's [spurs](../mastering-process/player-front-end.md#spurs) with the capture's 10 MHz line |
| `spurs_v4300d_subtract`, `cav_inner_v4300d_subtract`, `cav_inner_echo_cancel` | ld-decode's `--V4300D_coherent_subtract` on the disc with and without the spurs, and `--rf_echo_cancel` on the ideal disc |

The loss-of-tracking runs are on a disc with pit geometry and the recorded neighbouring tracks, so that the spot reads the tracks it crosses, and each is judged against a forward read of the same disc by J1–J4 of the playback events, and by two more measurements:

- **J7, recovery.** The fields from the end of each span off the track to the first field decoded right.
- **J8, the start.** Where ld-decode's first field, and `ld-find-start`'s start, lie against the first programme field the player read.

A field read off the track pairs with a decoded field as a partial read does, and a decoded field beside one is counted in the disturbance, not as invented. The rot and spur runs are A/B runs against the same disc without them. For rot, the decode's dropout list is also scored against the rot's spans in the dropout truth, and with the spots, its detection of the spots is compared with that on the disc without rot. For the spurs, the run with ld-decode's option is compared with the run without it, and the option's run on the clean disc with the clean disc's own decode.

**What the runs show.** On both standards ld-decode invents no field through a crossing, an open loop or a start, and decodes every field read whole. A CAV field after a crossing matches the forward read at once, except at one PAL crossing, which takes 48 lines. ld-decode outputs nothing from a start-up's focus and run-up: it starts at the first programme field, leaving out the lead-in fields read once the player has settled, while `ld-find-start` places its start in the lead-in, a field or so before the programme. ld-decode marks none of the laser rot as dropout. `--V4300D_coherent_subtract` removes most of the LD-V4300D's spurs from a PAL picture, does nothing on NTSC, and changes nothing on a clean disc. `--rf_echo_cancel` finds an echo in the noiseless ideal disc's RF that is not there, so its correction changes the decode. Most chroma failures in these runs are ld-decode's chroma servo changing its correction at a different moment from the forward read's decode, as in the playback events runs.

The results and their triage are under "Signal loss and artefacts" in the round-trip metrics and in `ld-decode-findings.md`, in the repository's `docs-tech/user/`.

## PAL

`--standard pal` runs the same round trip on PAL discs (IEC 60856), into `build/round_trip_pal/`:

```bash
nix develop "git+file://$PWD" --command python3 -E -B scripts/round_trip.py --standard pal
```

The truth is `pal_round_trip_videosynth.yaml`: 100 PAL CAV frames, a 50-frame lead-in and then 50 numbered frames of 75 % bars, a luminance ramp, multiburst and a flat field. It carries the IEC 60856 §9.1.2 pilot burst, the §9.1.3 test signals on lines 19, 20, 332 and 333, the picture numbers, and the programme status code on lines 16 and 329 (§10). The pilot dips below the 10-bit range, so the file is stored as 16-bit samples.

| Baseline | ld-creator project | ld-decode options |
|----------|--------------------|-------------------|
| Carrier diagnostic (no disc) | `pal_round_trip_carrier.yaml` | `--PAL -m 0` |
| Ideal disc, CAV, 55 mm | `pal_round_trip_cav_inner.yaml` | `--PAL` |
| Ideal disc, CAV, 144.83 mm to 145 mm | `pal_round_trip_cav_outer.yaml` | `--PAL` |
| Ideal disc, CLV, 8.4 m/s from 55 mm | `pal_round_trip_clv.yaml` | `--PAL` |

8.4 m/s is the slowest IEC 60856 CLV speed (§4.7.2). Each RF is decoded twice:

- with ld-decode's defaults;
- with its servos off (`--no_mtf_servo --no_chroma_dg --no_auto_chroma`).

By default, ld-decode's PAL decoder adjusts its MTF compensation, chroma gain and differential gain from the test signals on the disc. A difference that remains with the servos off comes from the signal path itself. A difference that is removed only with the servos on has been corrected from the test signals. `results.md` has a table for each decode and one for the reference demodulator, which is written from IEC 60856 alone.

The comparator, `scripts/cvbs_compare_pal.py`, measures the IEC 60856 test signals:

- the white bar, staircases, chrominance bars, grey level and chrominance reference;
- the multiburst, the 2T and 20T pulses and the burst;
- the 0H and SC/H timing, the biphase codes and the noise.

It works on PAL's exact sample lattice, where four lines in each frame hold 1136 samples instead of 1135. Every measurement and threshold is defined in the repository's [PAL round-trip metrics](https://github.com/decode-orc/ld-creator/blob/main/docs-tech/user/pal-round-trip-metrics.md){target="_blank"}. Most thresholds are the tolerances that IEC 60856 Figures 7–10 give the test signals. The levels are judged at ±7 mV, which is 1 % of 700 mV and so NTSC's ±1 IRE in PAL units. The comparator first checks itself:

- the truth against itself must be confirmed;
- the truth against the truth plus 2 % (14 mV) must be refuted.

`results.md` also has two PAL-only sections:

- **Truth conformance:** each test signal of the truth, measured against its IEC 60856 tolerance. Where the truth departs from the standard, the difference belongs to the truth (see [Interpreting differences](#interpreting-differences)).
- **The comparator's floor:** how far quantising the truth to 10 bits, at 0.1 % more and less gain, moves each chroma measurement. A difference below that floor cannot be told from rounding.

`--audio` runs the PAL audio and EFM programmes. A PAL disc carries analogue audio or EFM, never both (IEC 60856 Amendment 2 §13.4), so each programme is its own disc, with the NTSC programme's sections frame for frame:

| Programme | videosynth project | Contents |
|-----------|--------------------|----------|
| `analogue` | `pal_analogue_round_trip_videosynth.yaml` | 330 frames of test audio (silence, a 1 kHz tone on each channel in turn, a sweep and a multitone) |
| `efm_audio` | `pal_efm_audio_round_trip_videosynth.yaml` | The same 330 frames, with the test audio as EFM digital audio |
| `data` | `pal_efm_data_round_trip_videosynth.yaml` | 235 frames of EFM data: 405 sectors that each hold their own address, with a gap where the stream stops and restarts |

On each of the four geometries (the carrier diagnostic and the three ideal discs), each programme is recorded twice:

- without its audio or EFM (`analogue_video_<geometry>`, `efm_audio_video_<geometry>`, `data_video_<geometry>`);
- with it (`analogue_<geometry>` at −26 dB, `efm_audio_<geometry>` and `efm_data_<geometry>` at −27 dB).

That makes 24 discs, and the CX programme adds four more. The projects are written into `build/round_trip_pal/audio/`, except the inner CAV disc's three, which are the committed `pal_analogue_round_trip.yaml`, `pal_efm_audio_round_trip.yaml` and `pal_efm_data_round_trip.yaml`. The audio, EFM, decode-orc and video A/B comparisons are those of [Audio and EFM](#audio-and-efm), at 1920 audio samples per PAL frame, with the block error rate judged against IEC 60856 Amendment 2 §13.1.6 (the same 8 × 10⁻² limit and 3 × 10⁻² recommendation) and the audio's expected level, −11.39 dB, from the same ±100 kHz at full scale (IEC 60856 §8.1). Decode-orc reads the EFM through its PAL source. For example, `--standard pal --baselines --audio efm_audio_cav_inner` runs one disc and its video-only reference. Expect the video A/B with EFM to change on every PAL disc, the carrier diagnostic included: PAL's EFM band meets the video carrier's lower sideband, so the EFM's products with the carrier fall inside the 5.5 MHz video band, and any FM decoder sees them (ld-decode's video SNR on the carrier diagnostic falls from about 64 dB to 40 dB). The [CX](#cx) runs work on PAL too: `pal_cx_round_trip_videosynth.yaml` is the analogue programme, quieter, with its programme status code saying CX on (IEC 60856 Amendment 2 C.1), recorded with analogue audio alone, and `--standard pal --baselines --audio cx_carrier cx_cav_inner` runs its four discs.

### PAL impairments and tolerances

`--variants`, `--sweep`, `--audio-impairments` and `--audio-tolerance` work with `--standard pal` as they do on NTSC (see [Disc impairments: A/B runs](#disc-impairments-ab-runs) and [Audio and EFM on impaired discs](#audio-and-efm-on-impaired-discs-and-at-their-tolerances)), with the PAL projects and the IEC 60856 limits:

```bash
nix develop "git+file://$PWD" --command python3 -E -B scripts/round_trip.py --standard pal \
    --baselines carrier cav_inner cav_outer clv cav_inner_equalised --variants --sweep --no-reference
nix develop "git+file://$PWD" --command python3 -E -B scripts/round_trip.py --standard pal \
    --baselines --audio-impairments --audio-tolerance
```

What differs from NTSC:

- **The projects.** The committed A/B projects are `pal_round_trip_cav_inner_<effect>.yaml`, the same effects as NTSC's. The baseline `cav_inner_equalised` (`pal_round_trip_cav_inner_equalised.yaml`) removes the readout's MTF with the diagnostic equaliser and is decoded with `-m 0`.
- **Two decodes.** Each run is decoded with ld-decode's defaults and with its servos off, like the PAL baselines, and each decode is compared with the same decode of its reference.
- **The limits.** The settings that IEC 60856 fixes are PAL's:
    - eccentricity 51.8 µm at 55 mm and 52.3 µm at 145 mm (§4.19.1), and 80 µm, the §4.18.1 limit, beyond §4.19.1;
    - time-base errors of 11.9 µs at 25 Hz, 0.74 µs at 100 Hz and 4.5 µs at 145 mm (§4.19.1, 25 Hz corner);
    - surface noise down to the §12.2.2 limit: 62.6 dB at 55 mm, 50.3 dB at 145 mm and 63.5 dB on CLV at 8.4 m/s;
    - the video tolerance edges of §9.2.2 (7.05 and 7.15 MHz), §9.2.3 (780 and 820 kHz), Figure 11's group delay and Figure 12's pre-emphasis (t₁ 392 and 408 ns, t₂ 98 and 102 ns).
- **Noise.** The surface-noise variant uses 63 dB, not NTSC's 60 dB. On PAL the same key gives about 8 dB less video SNR at 55 mm, so 60 dB is outside §12.2.2 there (see [Replication](../mastering-process/replication.md#surface-noise)). The run with every noise effect uses 66 dB, because its 0.8 µm pits lower the carrier.
- **The aperture corrector.** The sweep's thresholds are 0.49 and 0.51: on PAL's slower track the corrector is stronger, and only thresholds from 0.482 to 0.518 are valid at 55 mm.
- **Audio and EFM separately.** Each audio impairment runs twice, once on the analogue disc (−26 dB) and once on the EFM audio disc (−27 dB), because no PAL disc carries both (Amendment 2 §13.4); each tolerance edge runs on the disc that carries its key. The tolerance edges are the analogue level (§7.2.2), the audio pre-emphasis (§8.3), the EFM level (Amendment 2 §13.1.5) and the EFM filters. §8.1 has one edge: the deviation at which the test programme peaks at ±150 kHz, 119.5 kHz at full scale. ld-decode reads full scale at a fixed deviation, so that edge is expected to raise the decoded level by 1.55 dB.

The sweep points are written into `build/round_trip_pal/sweep/` (or the `--output-dir` given), and the audio runs into its `audio/` directory.

What the PAL runs show (results and triage in the PAL round-trip metrics, "Disc impairments and tolerances", in the repository's `docs-tech/user/`):

- **Expect most PAL A/B runs to be refuted.** PAL's differential gain and phase thresholds (0.5 %, 0.2°) lie inside the comparator's own floor, so single frames refute them in almost every run. Judge a run by its other rows.
- **Time base.** ld-decode removes eccentricity and time-base error up to IEC 60856's limits, and beyond them to 80 µm, as on NTSC.
- **Chroma.** With ld-decode's servos off, the chroma change from each disc effect (pit geometry, phase pits, focus, tilt, the player) follows its prediction. With the defaults, ld-decode's auto chroma leaves small changes alone but reverses rises of 9 % or more at 55 mm.
- **Tolerances.** ld-decode reads the edges of Figure 11, Figure 12, §9.2.3 and the upper §9.2.2 edge as their transfer functions predict. At the lower §9.2.2 edge, a 7.05 MHz blanking carrier, ld-decode finds no sync and writes no frames; it locks from about 7.06 MHz up.
- **Noise.** ld-decode's video SNR matches the prediction for detector noise and at 145 mm. For surface noise at 55 mm and on CLV it reads 6–7 dB better, as the reference demodulator does: the prediction is a two-sideband receiver's, and both decoders read one sideband of the high video frequencies.
- **Audio and EFM.** The analogue audio's level and response hold under every impairment, and the noise it adds matches the prediction within 1 dB. ld-decode follows the time-base error, and the EFM stays within IEC 60856 Amendment 2 §13.1.6, with decode-orc's PCM identical, at every impairment and tolerance edge but one. On the 0.8 µm phase-pit disc the replica of the video below the carrier ruins the EFM (block error rate 0.57), as on NTSC; production-width 0.4 µm phase pits are fine. At §8.1's ±150 kHz, ld-decode's channel II departs by up to 0.9 dB below 200 Hz.
- **Expect every PAL EFM run to be refuted on the subcode.** The EFM disc itself loses one subcode section, and the subcode is judged absolutely.

## Viewing a round trip

The round trip measures; to look at the pictures in decode-orc instead, run the end-to-end script:

```bash
nix develop "git+file://$PWD" --command python3 -E -B scripts/end_to_end.py
```

It is NTSC only. It makes a short programme of stills (SMPTE bars, two photographs, tartan, green-magenta edges, multiburst, the luma and chroma zone plates, and a grey step) and moving clips (scrolling colour bars, and film with 2:3 pulldown), and plays it from five discs, whose projects are in the repository's `scripts/projects/end_to_end/`:

| Disc | What it shows |
|------|---------------|
| `ideal_cav` | The ideal disc, CAV, at the inner radius |
| `ideal_clv` | The ideal disc, CLV, at the slowest IEC speed, where the pits are shortest |
| `outer_cav` | The ideal disc, CAV, at the outer radius, where the track is fastest |
| `domestic_player` | A typical pressed disc on a domestic player: a Gaussian cutting spot, 0.6 µm pits with 45° walls read as phase pits, surface noise at 60 dB, crosstalk from the neighbouring tracks, and the `bbc_vlp830` player with detector noise at 75 dB |
| `worst_case` | The same with eccentricity, focus error and tilt at their IEC limits, a 0.1 µm tracking offset, surface noise near the IEC 60857 §12.2.2 limit, and detector noise at 70 dB |

Everything goes into `build/end_to_end/`:

| File | Contents |
|------|----------|
| `programme.cvbs` | The original |
| `<disc>.ddd.flac`, `<disc>_decoded.cvbs` | Each disc's RF and the video ld-decode recovered from it |
| `results.md` | The comparator's measurements of each decode |

Open the CVBS files in decode-orc, for example `orc-gui build/end_to_end/programme.cvbs` and `orc-gui build/end_to_end/domestic_player_decoded.cvbs`; the script prints the command for each. `--discs domestic_player` runs one disc only, and `--reuse` rescores the decodes without running the tools again.

## Pinned tool versions

The ld-creator development shell contains the exact versions of videosynth, ld-decode and decode-orc that it is tested against. Using those versions means a result can be reproduced later from the same ld-creator commit. `results.md` records the versions used. See the repository's `BUILDING.md` for how the versions are pinned and updated.

## Interpreting differences

ld-creator follows the LaserVision standards rather than any particular decoder. When the decoded output differs from the original:

- If ld-creator's RF does not match the standard, ld-creator is fixed.
- If it does, the difference is not yet a finding about the decoder. ld-decode is calibrated on real discs, and a real disc can depart from the standard's nominal values. A difference is attributed to the decoder only when a real capture shows that ld-creator's RF resembles a real disc where the difference arises; until then it is recorded as unattributed.
- If the original itself departs from the standard, the difference belongs to the original, not to ld-creator or the decoder. An earlier videosynth's colour burst, for example, was about 7.3 cycles long where the standard calls for 9 ± 1 (IEC 60857 §9.1.2, which cites the EIA burst; ITU-R BT.470-6 Table 2); ld-decode read its burst low and so decoded all chroma about 10 % high. The difference was reported, videosynth was fixed, and the pinned version renders the standard burst.
- A real capture is compared without a truth file: `scripts/vits_measure.py` measures the test signals a disc carries against their nominal values, in a decode or in the RF itself (see the repository's `scripts/README.md`, "Real captures"). `scripts/capture_survey.py` measures the same excerpt of several captures side by side. A disc shows how ld-creator's RF compares with that disc. Mastering differed between discs, so no one disc defines real discs in general, and comparing several shows how far they spread.
- Where the standard allows a range (for example the ±50 kHz tolerance on the blanking carrier frequency, IEC 60857 §9.2.2 and IEC 60856 §9.2.2), ld-creator records the value it used so the choice can be reviewed.

The carrier diagnostic narrows a difference down: its RF holds no disc stages, so a measurement that fails there arises in the FM signal or the decoder's FM and video path, not in the disc model. A reference demodulator written from the standard (`tools/reference_demod`, built as `reference-demod`) checks that the RF itself decodes to the original. The current results and their classification are recorded in the repository's technical documents (`docs-tech/user/ntsc-round-trip-metrics.md`, `docs-tech/user/pal-round-trip-metrics.md` and `docs-tech/user/ld-decode-findings.md`).
