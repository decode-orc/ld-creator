# Round-trip Testing

Round-trip testing measures how accurately ld-decode recovers a LaserDisc signal by starting from a signal whose every sample is known:

```
videosynth ──CVBS──► ld-creator ──RF──► ld-decode ──CVBS──► compare
     │                                                         ▲
     └────────────────── original (truth) ─────────────────────┘
```

1. **videosynth** generates the original: NTSC composite video with LaserVision VITS and VBI codes.
2. **ld-creator** modulates it into the RF a player would read from a disc.
3. **ld-decode** decodes that RF.
4. A comparator measures the decoded video against the original: levels, chroma, frequency response, pulse response, timing and the VBI codes.

The same RF is also decoded by a reference demodulator written from the LaserVision standard alone. If it recovers the original, the RF itself is right by the standard.

The round trip covers NTSC video. A disc run can record analogue audio, but its round trip through ld-decode is planned, as are EFM and its round trip.

## Running it

The round trip runs in the development shell, which holds the pinned videosynth and ld-decode and the analysis Python. Build ld-creator first, then run the script from the repository root:

```bash
nix develop "git+file://$PWD" --command cmake --build build
nix develop "git+file://$PWD" --command python3 -E -B scripts/round_trip.py
```

It writes everything into `build/round_trip/`:

| File | Contents |
|------|----------|
| `results.md` | The tool versions and, for each baseline, a table for ld-decode and one for the reference demodulator: each measurement's minimum, mean and maximum, the frames outside its threshold, and the verdict |
| `results.json` | The same, with every individual value |
| `runs.log` | Every command run, its output and its run time |
| `round_trip.cvbs`, `<baseline>.s16`, `<baseline>_decoded.cvbs`, `<baseline>_reference.cvbs` | The truth, the RF, and the video decoded by ld-decode and by the reference demodulator |

The exit status is 0 when every measurement ld-decode is judged on is confirmed, 1 when one is refuted, and 2 when a tool fails.

## Baselines

The repository's `tests/functional/projects/` holds one videosynth project and one ld-creator project per baseline. The ld-creator projects differ only in their stage blocks:

| Baseline | ld-creator project | ld-decode options |
|----------|--------------------|-------------------|
| Carrier diagnostic (no disc) | `ntsc_round_trip_carrier.yaml` | `--NTSC -m 0` |
| Ideal disc, CAV, 55 mm | `ntsc_round_trip_cav_inner.yaml` | `--NTSC` |
| Ideal disc, CAV, ending at 145 mm | `ntsc_round_trip_cav_outer.yaml` | `--NTSC` |
| Ideal disc, CLV, 10.1 m/s | `ntsc_round_trip_clv.yaml` | `--NTSC` |

Run a subset with `--baselines`, for example `--baselines carrier cav_inner`.

## Disc impairments: A/B runs

An impaired disc is judged against the ideal disc it was made from, not against the truth alone. Its project differs from a baseline's only in the impairment's keys (see [Disc model](disc-model.md#disc-impairments)). Crosstalk and tracking offset need pit geometry, so those runs are judged against the same pits without them instead. The Phase 8 and 9 projects with pit geometry name `optical_readout.model: linear`, which their recorded results use; without it the pits are read as phase pits. The comparator measures both decodes against the truth and reports, for each measurement, how much every frame changed from the baseline's decode. The A/B verdict is **confirmed** when every paired frame changed by no more than the measurement's threshold. Differences the baseline already has (for example the chroma differences the ideal disc shows) cancel.

| Option | Runs |
|--------|------|
| `--variants` | The committed A/B projects `ntsc_round_trip_cav_inner_<effect>.yaml`: eccentricity, cutting exposure, pit geometry, focus, tilt, and all of them together, each at its IEC limit or sourced default; surface noise, detector noise, the `bbc_vlp830` player, crosstalk, and those together, at typical settings; and the [phase-pit readout](../mastering-process/optical-readout.md#phase-pits): 0.8 µm pits against the same pits read by the linear model, and 0.4 µm production pits with and without crosstalk |
| `--variants cav_inner_focus cav_inner_tilt` | The named ones only |
| `--sweep` | Each effect swept towards its IEC limit, at several radii: surface noise down to the IEC 60857 §12.2.2 minimum, crosstalk across the track-pitch range and with a tracking offset, phase pits across their widths, and every IEC-toleranced video parameter (§9.1.7 group delay, §9.2.2 blanking carrier, §9.2.3 deviation, §9.2.4 pre-emphasis) at both edges of its tolerance. Every sweep point is written as a project file into `build/round_trip/sweep/`, and is kept with its resolved project and RF |
| `--sweep sweep_surface_noise_54p8` | The named sweep points only |

The baselines an A/B run needs are run with it. For example:

```bash
nix develop "git+file://$PWD" --command python3 -E -B scripts/round_trip.py \
    --baselines cav_inner cav_outer clv --variants --sweep --no-reference
```

`results.md` then has an "A/B" section for every variant, with the change in each measurement and the verdict. Each run takes about two minutes, and those with surface noise or crosstalk two to three times as long, so the full sweep takes a few hours.

## Viewing a round trip

The round trip measures; to look at the pictures in decode-orc instead, run the end-to-end script:

```bash
nix develop "git+file://$PWD" --command python3 -E -B scripts/end_to_end.py
```

It makes a short programme of stills (SMPTE bars, two photographs, tartan, green-magenta edges, multiburst, the luma and chroma zone plates, and a grey step) and moving clips (scrolling colour bars, and film with 2:3 pulldown), and plays it from five discs, whose projects are in the repository's `scripts/projects/end_to_end/`:

| Disc | What it shows |
|------|---------------|
| `ideal_cav` | The ideal disc, CAV, at the inner radius |
| `ideal_clv` | The ideal disc, CLV, at the slowest IEC speed, where the pits are shortest |
| `outer_cav` | The ideal disc, CAV, at the outer radius, where the track is fastest |
| `domestic_player` | A typical pressed disc on a domestic player: 0.6 µm pits read as phase pits, surface noise at 60 dB, crosstalk from the neighbouring tracks, and the `bbc_vlp830` player with detector noise |
| `worst_case` | The same with eccentricity, focus error and tilt at their IEC limits, a tracking offset, and surface noise just inside the IEC 60857 §12.2.2 limit |

Everything goes into `build/end_to_end/`:

| File | Contents |
|------|----------|
| `programme.cvbs` | The original |
| `<disc>.s16`, `<disc>_decoded.cvbs` | Each disc's RF and the video ld-decode recovered from it |
| `results.md` | The comparator's measurements of each decode |

Open the CVBS files in decode-orc, for example `orc-gui build/end_to_end/programme.cvbs` and `orc-gui build/end_to_end/domestic_player_decoded.cvbs`; the script prints the command for each. `--discs domestic_player` runs one disc only, and `--reuse` rescores the decodes without running the tools again.

## Pinned tool versions

The ld-creator development shell contains the exact versions of videosynth and ld-decode that it is tested against. Using those versions means a result can be reproduced later from the same ld-creator commit. `results.md` records the versions used. See the repository's `BUILDING.md` for how the versions are pinned and updated.

## Interpreting differences

ld-creator follows the LaserVision standards rather than any particular decoder. When the decoded output differs from the original:

- If ld-creator's RF does not match the standard, ld-creator is fixed.
- If it does, the difference is not yet a finding about the decoder. ld-decode is calibrated on real discs, and a real disc can depart from the standard's nominal values. A difference is attributed to the decoder only when a real capture shows that ld-creator's RF resembles a real disc where the difference arises; until then it is recorded as unattributed.
- If the original itself departs from the standard, the difference belongs to the original, not to ld-creator or the decoder. An earlier videosynth's colour burst, for example, was about 7.3 cycles long where the standard calls for 9 ± 1; ld-decode read its burst low and so decoded all chroma about 10 % high. The difference was reported, videosynth was fixed, and the pinned version renders the standard burst.
- A real capture is compared without a truth file: `scripts/vits_measure.py` measures the test signals a disc carries against their nominal values, in a decode or in the RF itself (see the repository's `scripts/README.md`, "Real captures"). `scripts/capture_survey.py` measures the same excerpt of several captures side by side. A disc shows how ld-creator's RF compares with that disc. Mastering differed between discs, so no one disc defines real discs in general, and comparing several shows how far they spread.
- Where the standard allows a range (for example the ±50 kHz tolerance on the carrier frequency), ld-creator records the value it used so the choice can be reviewed.

The carrier diagnostic narrows a difference down: its RF holds no disc stages, so a measurement that fails there arises in the FM signal or the decoder's FM and video path, not in the disc model. A reference demodulator written from the standard (`scripts/reference_demod.py`) checks that the RF itself decodes to the original. The current results and their classification are recorded in the repository's technical documents (`docs-tech/user/ntsc-round-trip-metrics.md` and `docs-tech/user/ld-decode-findings.md`).
