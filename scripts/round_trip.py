# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Round trip: videosynth → ld-creator → ld-decode → comparator.

Plan Tasks 7.2, 7.4, 8.5 and 9.4. Runs the committed projects in
tests/functional/projects/ into the build tree only, decodes each RF with
the pinned ld-decode, and compares the result with the videosynth truth by
docs-tech/user/ntsc-round-trip-metrics.md (scripts/cvbs_compare.py). Each
RF is also decoded by the reference demodulator (tools/reference_demod), a
demodulator written from IEC 60857 alone, to show whether the RF itself carries the right signal.

    nix develop "git+file://$PWD" --command python3 -E scripts/round_trip.py

A/B runs (plan Phases 8 and 9): `--variants` runs the committed impairment
projects and `--sweep` the sweep points generated from SWEEPS into
<output>/sweep/ (each with its resolved project). Each is compared with
its baseline frame by frame: an A/B difference is confirmed when every
paired frame's change is within the metric's threshold. The baselines they
need are run too.

Audio and EFM runs (audio and EFM plan, Phases 6 and 7): `--audio` runs the
audio, EFM data and CX programmes on the carrier diagnostic and the ideal
discs, each against the same disc without audio and EFM (or, for CX, with
the compressor A2 off) as its video A/B. A CX run's audio truth is A2's
output, from its audio_compressor tap.

Audio and EFM impairments and tolerances (audio and EFM plan, Tasks 8.1 and
8.2): `--audio-impairments` runs the audio programme with analogue audio and
EFM on impaired discs, and `--audio-tolerance` each new toleranced key at
both edges. Each is judged against the same programme without the change:
AU1 and AU2 by their change, BLER against Amendment 2 §13.1.6.

PAL (PAL plan Task 7.3): `--standard pal` runs the pal_round_trip_<baseline>
projects into <build-dir>/round_trip_pal with `ld-decode --PAL`, decoding
each baseline twice, with ld-decode's defaults and with its VITS servos off
(docs-tech/user/pal-round-trip-metrics.md, "Servo-referenced
measurements"), and judges both by that document. `--audio` there runs the
PAL analogue audio, EFM audio and EFM data programmes, each on its own disc
(IEC 60856 Amendment 2 §13.4), against the same disc without them.
`--variants` and `--sweep` there run the PAL A/B projects
(pal_round_trip_<name>.yaml) and sweep points at the IEC 60856 limits and
tolerance edges, each decoded both ways and judged against the same decode
of its reference; `--audio-impairments` and `--audio-tolerance` run the
impairments and tolerance edges on the analogue disc and, separately, the
EFM audio disc (PAL plan Phase 8). The PAL CX programme runs as NTSC's, on
its own disc with analogue audio alone, A2 on against A2 off.

Exit status: 0 when every judged prediction is confirmed, 1 when one is
refuted, 2 when a tool fails or the comparator's own check fails.
"""

from __future__ import annotations

import argparse
import datetime
import json
import math
import re
import subprocess
import sys
import time
from dataclasses import dataclass, field, replace
from pathlib import Path

import numpy as np

import audio_compare as ac
import audio_efm_test_media as media
import cvbs_compare as cc
import dropout_compare as dropc
import efm_compare as ec
import laservision_standard as lv
import reference_decoder
import rf_analysis as ra

REPO = Path(__file__).resolve().parent.parent
PROJECTS = REPO / "tests" / "functional" / "projects"
VIDEOSYNTH_PROJECT = PROJECTS / "ntsc_round_trip_videosynth.yaml"
TRUTH = "round_trip.cvbs"
# ld-creator's default RF format (docs/reference/rf-output.md); ld-decode reads it
# by its .flac ending.
RF_SUFFIX = ".ddd.flac"


def rf_stem(rf: Path) -> Path:
    """The RF path without its format suffix: where ld-creator names the run's
    other outputs (<stem>.resolved.yaml)."""
    return rf.with_name(rf.name.removesuffix(RF_SUFFIX).removesuffix(".s16"))


def samples_sha256(rf: Path) -> str:
    """The run's rf_samples_sha256 from its resolved project: the hash of the RF's
    samples, which a different FLAC encoder would not change."""
    resolved = rf_stem(rf).with_name(rf_stem(rf).name + ".resolved.yaml")
    return next((line.split('"')[1] for line in resolved.read_text().splitlines()
                 if line.strip().startswith("rf_samples_sha256")), "")


@dataclass(frozen=True)
class Baseline:
    name: str
    title: str
    ld_decode_args: tuple
    # Whether the RF carries the S11 readout MTF, which the reference
    # demodulator then divides out.
    has_mtf: bool = True


# Metrics document, "ld-decode settings": disc RF with ld-decode's defaults;
# RF that carries no readout MTF with -m 0.
BASELINES = {
    b.name: b for b in (
        Baseline("carrier", "Carrier diagnostic", ("-m", "0"), has_mtf=False),
        Baseline("cav_inner", "Ideal disc, CAV, 55 mm", ()),
        Baseline("cav_outer", "Ideal disc, CAV, 144.83-145 mm", ()),
        Baseline("clv", "Ideal disc, CLV, 10.1 m/s from 55 mm", ()),
        Baseline("cav_inner_equalised",
                 "Ideal disc, CAV, 55 mm, S12 diagnostic equaliser (bisection run)",
                 ("-m", "0"), has_mtf=False),
    )
}
# The plan's Task 7.4 baselines. cav_inner_equalised is the metrics
# document's MTF bisection run, run by name when triage needs it.
DEFAULT_BASELINES = ("carrier", "cav_inner", "cav_outer", "clv")

# PAL plan Task 7.3: the same baselines for PAL (pal_round_trip_<name>.yaml).
# CLV at IEC 60856 §4.7.2's lowest speed, 8.4 m/s, the shortest pits, as the
# NTSC baseline takes IEC 60857's (pal-round-trip-metrics.md, open item 7).
PAL_BASELINES = {
    b.name: b for b in (
        Baseline("carrier", "Carrier diagnostic", ("-m", "0"), has_mtf=False),
        Baseline("cav_inner", "Ideal disc, CAV, 55 mm", ()),
        Baseline("cav_outer", "Ideal disc, CAV, 144.83-145 mm", ()),
        Baseline("clv", "Ideal disc, CLV, 8.4 m/s from 55 mm", ()),
        # PAL plan Task 8.1: NTSC's MTF bisection run, the readout's MTF
        # removed by the S12 diagnostic equaliser.
        Baseline("cav_inner_equalised",
                 "Ideal disc, CAV, 55 mm, S12 diagnostic equaliser (bisection run)",
                 ("-m", "0"), has_mtf=False),
    )
}
# pal-round-trip-metrics.md, "Servo-referenced measurements": each PAL
# baseline is decoded twice, with ld-decode's defaults and with these.
SERVOS_OFF = ("--no_mtf_servo", "--no_chroma_dg", "--no_auto_chroma")
PAL_DECODES = (("", (), "defaults"), ("_servos_off", SERVOS_OFF, "servos off"))


@dataclass(frozen=True)
class Variant:
    """An A/B run: `blocks` added to `baseline`'s project, nothing else."""
    name: str
    title: str
    baseline: str
    blocks: dict
    # Key paths the setting takes outside their IEC tolerance.
    allow: tuple = ()
    # Another run (a committed variant or an earlier sweep point) to judge
    # against instead of the baseline, when the effect needs a setting the
    # baseline lacks (crosstalk needs the pit geometry).
    reference: str = ""
    # Signal-loss plan, Phase 3: the run's decodes, in place of the
    # standard's ((suffix, extra ld-decode arguments, label), ...); another
    # run whose RF it decodes instead of running ld-creator; the run with
    # the same artefact decoded with the defaults, whose A/B its option
    # should bring back (A2).
    decodes: tuple = ()
    rf_from: str = ""
    option_of: str = ""


# The readout model of the plan Phase 8 and 9 runs with pit geometry: with
# pit geometry the default is the phase-pit model (S11 note), and these
# runs name the linear model, which their recorded results use.
LINEAR = {"model": "linear"}

# Plan Tasks 8.1–8.4: one committed project per effect, at its IEC limit
# (or at the sourced default where the standard sets no limit), and all of
# them together. ntsc_round_trip_<name>.yaml holds the same blocks.
VARIANTS = {
    v.name: v for v in (
        Variant("cav_inner_eccentric", "CAV 55 mm, eccentricity 51.7 µm (§4.19.1 limit)",
                "cav_inner", {"playback_mechanics": {"eccentricity_um": 51.7}}),
        Variant("cav_inner_exposure", "CAV 55 mm, Gaussian cutting spot 0.6 µm, threshold 0.5",
                "cav_inner", {"disc_cutter": {"exposure_model": "gaussian_spot"}}),
        Variant("cav_inner_corrector",
                "CAV 55 mm, Gaussian cutting spot 0.6 µm, threshold 0.5, aperture corrector",
                "cav_inner", {"disc_cutter": {"exposure_model": "gaussian_spot",
                                              "aperture_corrector": "cosine"}},
                reference="cav_inner_exposure"),
        Variant("cav_inner_pit_geometry", "CAV 55 mm, pit 0.8 µm wide, 45° walls",
                "cav_inner", {"disc_replicator": {"pit_width_um": 0.8,
                                                  "wall_angle_deg": 45},
                              "optical_readout": dict(LINEAR)}),
        Variant("cav_inner_focus", "CAV 55 mm, focus error 1.3 µm (§11.3.2 limit)",
                "cav_inner", {"playback_mechanics": {"focus_error_um": 1.3}}),
        Variant("cav_inner_tilt", "CAV 55 mm, tilt 7.07 + 7.07 mrad (§11.3.1 limit)",
                "cav_inner", {"playback_mechanics": {"radial_tilt_mrad": 7.07,
                                                     "tangential_tilt_mrad": 7.07}}),
        Variant("cav_inner_impaired", "CAV 55 mm, every effect above together",
                "cav_inner", {"disc_cutter": {"exposure_model": "gaussian_spot"},
                              "disc_replicator": {"pit_width_um": 0.8,
                                                  "wall_angle_deg": 45},
                              "optical_readout": dict(LINEAR),
                              "playback_mechanics": {"eccentricity_um": 51.7,
                                                     "focus_error_um": 1.3,
                                                     "radial_tilt_mrad": 7.07,
                                                     "tangential_tilt_mrad": 7.07}}),
    )
}

# Plan Phase 9 (Tasks 9.1–9.3): one committed project per effect, at a
# typical setting, and all of them together.
PITS = {"pit_width_um": 0.8, "wall_angle_deg": 45}
SURFACE_CNR_DB = 60  # Badger & Allen 1982: typical discs 58–63 dB
DETECTOR_CNR_DB = 70  # BBC RD 1986/01 §3.3: 10–20 dB below the disc's noise
VARIANTS.update({
    v.name: v for v in (
        Variant("cav_inner_noise", f"CAV 55 mm, surface noise {SURFACE_CNR_DB} dB CNR",
                "cav_inner", {"disc_replicator": {"noise_cnr_db": SURFACE_CNR_DB}}),
        Variant("cav_inner_detector_noise",
                f"CAV 55 mm, detector noise {DETECTOR_CNR_DB} dB CNR",
                "cav_inner", {"player_front_end": {"noise_cnr_db": DETECTOR_CNR_DB}}),
        Variant("cav_inner_player", "CAV 55 mm, player profile bbc_vlp830",
                "cav_inner", {"player_front_end": {"profile": "bbc_vlp830"}}),
        Variant("cav_inner_crosstalk", "CAV 55 mm, 0.8 µm pits, adjacent tracks recorded",
                "cav_inner", {"disc_replicator": dict(PITS),
                              "optical_readout": {**LINEAR, "adjacent_tracks": "recorded"}},
                reference="cav_inner_pit_geometry"),
        Variant("cav_inner_noisy", "CAV 55 mm, 0.8 µm pits, every Phase 9 effect together",
                "cav_inner", {"disc_replicator": {**PITS, "noise_cnr_db": SURFACE_CNR_DB},
                              "optical_readout": {**LINEAR, "adjacent_tracks": "recorded"},
                              "player_front_end": {"profile": "bbc_vlp830",
                                                   "noise_cnr_db": DETECTOR_CNR_DB}},
                reference="cav_inner_pit_geometry"),
    )
})


# Plan Task 10.1: the phase-pit readout, the default with pit geometry. The
# 0.8 µm pits against the same pits read by the linear model, and the
# production width (0.4 µm, PTR 40 and 42) against the ideal disc, with and
# without the neighbouring tracks.
PRODUCTION_PITS = {"pit_width_um": 0.4, "wall_angle_deg": 45}
VARIANTS.update({
    v.name: v for v in (
        Variant("cav_inner_phase_pit", "CAV 55 mm, 0.8 µm pits, 45° walls, phase-pit readout",
                "cav_inner", {"disc_replicator": dict(PITS)},
                reference="cav_inner_pit_geometry"),
        Variant("cav_inner_production_pits",
                "CAV 55 mm, 0.4 µm pits, 45° walls, phase-pit readout",
                "cav_inner", {"disc_replicator": dict(PRODUCTION_PITS)}),
        Variant("cav_inner_phase_pit_crosstalk",
                "CAV 55 mm, 0.4 µm pits, phase-pit readout, adjacent tracks recorded",
                "cav_inner", {"disc_replicator": dict(PRODUCTION_PITS),
                              "optical_readout": {"adjacent_tracks": "recorded"}},
                reference="cav_inner_production_pits"),
    )
})


# HLD open-points plan Task 3.2: the ideal disc with the defects of the
# median capture (the S9 defaults: spots at 10 per cm², a reflectivity loss).
VARIANTS["cav_inner_dropouts"] = Variant(
    "cav_inner_dropouts", "CAV 55 mm, dropouts: spots at 10 per cm² (the median capture)",
    "cav_inner", {"disc_replicator": {"defects": {"spots": {"density_per_cm2": 10}}}})


def _tag(value: float) -> str:
    """A sweep value in a file name, without '.' (which would read as a suffix)."""
    return f"{value:g}".replace(".", "p").replace("-", "m")


# HLD open-points plan Task 3.2: the dropout sweep. Spots at 100 per cm² give
# about one dropout a frame at 55 mm, enough to score; the size points take a
# density that keeps that rate. The §12.2.1 bound is 100 µs at the run's
# slowest speed: 1.036 mm at NTSC's 10.36 m/s, 0.864 mm at PAL's 8.64 m/s.
DROPOUT_DENSITY = 100
DROPOUT_SIZES_UM = {"NTSC": ((20, 50), (200, 5), (950, 1)),
                    "PAL": ((20, 50), (200, 5), (800, 1))}
# Task 1.1's cleanest capture with spots (1.3 per cm²), the 90th percentile
# (70) and the densities that give US 4,500,392's 15 and 50 dropouts a frame
# at 55 mm (about 0.011 per frame per spot per cm²).
DROPOUT_DENSITIES = (1.3, 70, 1400, 4600)
NO_SPOTS = {"spots": {"density_per_cm2": 0}}


def _defects(**classes) -> dict:
    return {"disc_replicator": {"defects": classes}}


def dropout_sweeps(standard: str) -> list:
    spots = lambda **k: {"density_per_cm2": DROPOUT_DENSITY, **k}  # noqa: E731
    out = [Variant(f"sweep_dropouts_depth_{_tag(d)}",
                   f"Dropouts: spots at {DROPOUT_DENSITY} per cm², depth {d:g}, CAV 55 mm",
                   "cav_inner", _defects(spots=spots(depth=[d, d])))
           for d in (0.5, 0.75, 0.9, 1.0)]
    out.append(Variant("sweep_dropouts_modulation",
                       f"Dropouts: spots at {DROPOUT_DENSITY} per cm², every one a modulation "
                       "loss, CAV 55 mm", "cav_inner",
                       _defects(spots=spots(modulation_share=1))))
    for size, density in DROPOUT_SIZES_UM[standard]:
        out.append(Variant(
            f"sweep_dropouts_size_{_tag(size)}",
            f"Dropouts: spots {size:g}-{size * 1.05:g} µm at {density:g} per cm², CAV 55 mm",
            "cav_inner", _defects(spots={"density_per_cm2": density, "size_min_um": size,
                                         "size_max_um": size * 1.05,
                                         "size_b_per_um": 0.001})))
    out.append(Variant(
        "sweep_dropouts_beyond_bound",
        "Dropouts: defocused defects 1.5-1.6 mm at 1 per cm², 0.2-0.3 mm from the layer, "
        "CAV 55 mm (beyond §12.2.1)", "cav_inner",
        _defects(**NO_SPOTS, defocused={"density_per_cm2": 1, "diameter_um": [1500, 1600],
                                        "distance_mm": [0.2, 0.3]}),
        allow=("disc_replicator.defects.defocused.diameter_um",)))
    out += [Variant(f"sweep_dropouts_density_{_tag(n)}",
                    f"Dropouts: spots at {n:g} per cm², CAV 55 mm", "cav_inner",
                    _defects(spots={"density_per_cm2": n}))
            for n in DROPOUT_DENSITIES]
    for tag, angle in (("across", [80, 90]), ("along", [5, 10])):
        out.append(Variant(
            f"sweep_dropouts_scratches_{tag}",
            f"Dropouts: 1 000 scratches 1-5 mm long at {angle[0]}-{angle[1]}° to the track, "
            "CAV 55 mm", "cav_inner",
            _defects(**NO_SPOTS, scratches={"count_per_side": 1000, "length_mm": [1, 5],
                                            "angle_deg": angle})))
    clv = PAL_BASELINES["clv"].title if standard == "PAL" else BASELINES["clv"].title
    out += [Variant("sweep_dropouts_145mm",
                    f"Dropouts: spots at {DROPOUT_DENSITY} per cm², CAV 145 mm", "cav_outer",
                    _defects(spots=spots())),
            Variant("sweep_dropouts_clv", f"Dropouts: spots at {DROPOUT_DENSITY} per cm², {clv}",
                    "clv", _defects(spots=spots()))]
    return out


# Plan Task 8.5: each effect swept to its IEC limit. Points are generated
# as projects into <output>/sweep/.
SWEEPS = [
    *(Variant(f"sweep_eccentricity_{_tag(e)}", f"Eccentricity {e:g} µm, CAV 55 mm", "cav_inner",
              {"playback_mechanics": {"eccentricity_um": e}}) for e in (10, 25, 40)),
    Variant("sweep_eccentricity_145mm", "Eccentricity 54.6 µm, CAV 145 mm (§4.19.1 limit)",
            "cav_outer", {"playback_mechanics": {"eccentricity_um": 54.6}}),
    # Beyond the limit: the largest eccentric part measured on real discs,
    # 88 µm (metrics, "Readout outliers on real discs", Task 4.4).
    Variant("sweep_eccentricity_90", "Eccentricity 90 µm, CAV 55 mm (beyond §4.19.1)",
            "cav_inner", {"playback_mechanics": {"eccentricity_um": 90}},
            allow=("playback_mechanics.eccentricity_um",)),
    Variant("sweep_eccentricity_90_145mm", "Eccentricity 90 µm, CAV 145 mm (beyond §4.19.1)",
            "cav_outer", {"playback_mechanics": {"eccentricity_um": 90}},
            allow=("playback_mechanics.eccentricity_um",)),
    Variant("sweep_time_base_30hz", "Time-base error 9.9 µs p-p at 30 Hz, CAV 55 mm",
            "cav_inner", {"playback_mechanics": {"time_base": {"sinusoid": {"us_pp": 9.9}}}}),
    Variant("sweep_time_base_120hz", "Time-base error 0.62 µs p-p at 120 Hz, CAV 55 mm",
            "cav_inner", {"playback_mechanics": {"time_base": {"sinusoid": {"us_pp": 0.62, "hz": 120}}}}),
    *(Variant(f"sweep_exposure_threshold_{_tag(t)}", f"Exposure threshold {t:g}, CAV 55 mm",
              "cav_inner", {"disc_cutter": {"exposure_model": "gaussian_spot",
                                            "exposure_threshold": t}})
      for t in (0.4, 0.45, 0.55, 0.6)),
    *(Variant(f"sweep_cutting_spot_{_tag(w)}", f"Cutting spot {w:g} µm FWHM, CAV 55 mm",
              "cav_inner", {"disc_cutter": {"exposure_model": "gaussian_spot",
                                            "cutting_spot_fwhm_um": w}})
      for w in (0.3, 0.8)),
    # Outliers plan Task 5.3: the aperture corrector (S8 note). θ 0.4 and 0.6
    # are outside its range at 55 mm (k = 0.44).
    *(Variant(f"sweep_corrector_threshold_{_tag(t)}",
              f"Aperture corrector, exposure threshold {t:g}, CAV 55 mm", "cav_inner",
              {"disc_cutter": {"exposure_model": "gaussian_spot", "exposure_threshold": t,
                               "aperture_corrector": "cosine"}})
      for t in (0.45, 0.55)),
    Variant("sweep_corrector_threshold_0p4_145mm",
            "Aperture corrector, exposure threshold 0.4, CAV 145 mm", "cav_outer",
            {"disc_cutter": {"exposure_model": "gaussian_spot", "exposure_threshold": 0.4,
                             "aperture_corrector": "cosine"}}),
    Variant("sweep_corrector_spot_0p3", "Aperture corrector, cutting spot 0.3 µm, CAV 55 mm",
            "cav_inner", {"disc_cutter": {"exposure_model": "gaussian_spot",
                                          "cutting_spot_fwhm_um": 0.3,
                                          "aperture_corrector": "cosine"}}),
    Variant("sweep_exposure_threshold_0p4_145mm", "Exposure threshold 0.4, CAV 145 mm",
            "cav_outer", {"disc_cutter": {"exposure_model": "gaussian_spot",
                                          "exposure_threshold": 0.4}}),
    *(Variant(f"sweep_pit_width_{_tag(w)}", f"Pit width {w:g} µm, vertical walls, CAV 55 mm",
              "cav_inner", {"disc_replicator": {"pit_width_um": w},
                            "optical_readout": dict(LINEAR)},
              allow=("disc_replicator.pit_width_um",) if w < 0.69 else ())
      for w in (0.6, 0.7, 1.0)),
    Variant("sweep_pit_depth_0p8", "Pit 0.8 µm, 80 % depth transfer, CAV 55 mm", "cav_inner",
            {"disc_replicator": {"pit_width_um": 0.8, "depth_transfer": 0.8},
             "optical_readout": dict(LINEAR)}),
    *(Variant(f"sweep_focus_{_tag(f)}", f"Focus error {f:g} µm, CAV 55 mm", "cav_inner",
              {"playback_mechanics": {"focus_error_um": f}}) for f in (-1.3, 0.65)),
    Variant("sweep_focus_145mm", "Focus error 2.49 µm, CAV 145 mm (§11.3.2 limit)",
            "cav_outer", {"playback_mechanics": {"focus_error_um": 2.49}}),
    Variant("sweep_focus_clv", "Focus error 1.3 µm, CLV 10.1 m/s", "clv",
            {"playback_mechanics": {"focus_error_um": 1.3}}),
    Variant("sweep_radial_tilt_10", "Radial tilt 10 mrad, CAV 55 mm", "cav_inner",
            {"playback_mechanics": {"radial_tilt_mrad": 10}}),
    Variant("sweep_tangential_tilt_10", "Tangential tilt 10 mrad, CAV 55 mm", "cav_inner",
            {"playback_mechanics": {"tangential_tilt_mrad": 10}}),
    # Plan Task 9.4: surface noise down to the §12.2.2 minimum (the predicted
    # video SNR at blanking reaches 30 dB at the run's slower end).
    *(Variant(f"sweep_surface_noise_{_tag(c)}", f"Surface noise {c:g} dB CNR, CAV 55 mm",
              "cav_inner", {"disc_replicator": {"noise_cnr_db": c}})
      for c in (70, 65, 57, 54.8)),
    Variant("sweep_surface_noise_145mm", "Surface noise 46 dB CNR, CAV 145 mm (§12.2.2 limit)",
            "cav_outer", {"disc_replicator": {"noise_cnr_db": 46}}),
    Variant("sweep_surface_noise_clv", "Surface noise 55.4 dB CNR, CLV 10.1 m/s (§12.2.2 limit)",
            "clv", {"disc_replicator": {"noise_cnr_db": 55.4}}),
    Variant("sweep_detector_noise_60", "Detector noise 60 dB CNR, CAV 55 mm", "cav_inner",
            {"player_front_end": {"noise_cnr_db": 60}}),
    # Crosstalk against the same pits without it, across the §4.15 pitch
    # range, at 145 mm and on CLV, and with a tracking offset.
    *(x for pitch in (1.4, 2.0) for x in (
        Variant(f"sweep_pits_pitch_{_tag(pitch)}", f"0.8 µm pits, pitch {pitch:g} µm, CAV 55 mm",
                "cav_inner", {"disc_cutter": {"track_pitch_um": pitch},
                              "disc_replicator": dict(PITS),
                              "optical_readout": dict(LINEAR)}),
        Variant(f"sweep_crosstalk_pitch_{_tag(pitch)}",
                f"Crosstalk, 0.8 µm pits, pitch {pitch:g} µm, CAV 55 mm", "cav_inner",
                {"disc_cutter": {"track_pitch_um": pitch}, "disc_replicator": dict(PITS),
                 "optical_readout": {**LINEAR, "adjacent_tracks": "recorded"}},
                reference=f"sweep_pits_pitch_{_tag(pitch)}"))),
    *(x for base, tag in (("cav_outer", "145mm"), ("clv", "clv")) for x in (
        Variant(f"sweep_pits_{tag}", f"0.8 µm pits, {BASELINES[base].title}", base,
                {"disc_replicator": dict(PITS), "optical_readout": dict(LINEAR)}),
        Variant(f"sweep_crosstalk_{tag}", f"Crosstalk, 0.8 µm pits, {BASELINES[base].title}",
                base, {"disc_replicator": dict(PITS),
                       "optical_readout": {**LINEAR, "adjacent_tracks": "recorded"}},
                reference=f"sweep_pits_{tag}"))),
    # Plan Task 10.1: the phase-pit readout across pit widths, and at the
    # production width at 145 mm and on CLV.
    *(Variant(f"sweep_phase_pit_width_{_tag(w)}",
              f"Phase-pit readout, {w:g} µm pits, 45° walls, CAV 55 mm", "cav_inner",
              {"disc_replicator": {"pit_width_um": w, "wall_angle_deg": 45}})
      for w in (0.5, 0.6, 1.0)),
    *(Variant(f"sweep_phase_pit_{tag}", f"Phase-pit readout, 0.4 µm pits, {BASELINES[base].title}",
              base, {"disc_replicator": dict(PRODUCTION_PITS)})
      for base, tag in (("cav_outer", "145mm"), ("clv", "clv"))),
    *(Variant(f"sweep_crosstalk_offset_{_tag(d)}",
              f"Crosstalk with tracking offset {d:g} µm, 0.8 µm pits, CAV 55 mm", "cav_inner",
              {"disc_replicator": dict(PITS),
               "optical_readout": {**LINEAR, "adjacent_tracks": "recorded"},
               "playback_mechanics": {"tracking_offset_um": d}},
              reference="cav_inner_pit_geometry") for d in (0.1, 0.2)),
]


# Plan Task 10.3: every IEC-toleranced video parameter at both edges of
# its tolerance (§9.1.7, §9.2.2–9.2.4), on the ideal disc at 55 mm.
DELAY_EARLY = [[0.5, 0], [2, 0], [3, -30], [3.58, -65], [4, -105], [4.2, -150]]
DELAY_LATE = [[0.5, 0], [2, -30], [3, -60], [3.58, -95], [4, -165], [4.2, -250]]
SWEEPS += [
    Variant("sweep_tolerance_delay_early", "§9.1.7 group delay at its early edge, CAV 55 mm",
            "cav_inner", {"group_delay_predistorter": {"delay_ns": DELAY_EARLY}}),
    Variant("sweep_tolerance_delay_late", "§9.1.7 group delay at its late edge, CAV 55 mm",
            "cav_inner", {"group_delay_predistorter": {"delay_ns": DELAY_LATE}}),
    *(Variant(f"sweep_tolerance_t1_{t:g}", f"§9.2.4 pre-emphasis t1 {t:g} ns, CAV 55 mm",
              "cav_inner", {"video_pre_emphasis": {"t1_ns": t}}) for t in (312, 328)),
    *(Variant(f"sweep_tolerance_t2_{t:g}", f"§9.2.4 pre-emphasis t2 {t:g} ns, CAV 55 mm",
              "cav_inner", {"video_pre_emphasis": {"t2_ns": t}}) for t in (118, 122)),
    *(Variant(f"sweep_tolerance_blanking_{_tag(f / 1e6)}",
              f"§9.2.2 blanking carrier {f / 1e6:g} MHz, CAV 55 mm", "cav_inner",
              {"fm_phase_modulator": {"blanking_hz": f}}) for f in (8.05e6, 8.15e6)),
    *(Variant(f"sweep_tolerance_deviation_{_tag(d / 1e6)}",
              f"§9.2.3 deviation {d / 1e6:g} MHz, CAV 55 mm", "cav_inner",
              {"fm_phase_modulator": {"deviation_hz": d}}) for d in (1.665e6, 1.735e6)),
]
SWEEPS += dropout_sweeps("NTSC")


# HLD open-points plan Task 4.4: the time-base profiles of real players
# (metrics, "Player profiles"). The speed error δ at the rotation rate,
# the 2nd harmonic (µs p-p at 55 mm, per mm, phase), orders 3 and up
# (µs p-p), the wander (ns rms, α) and the speed offset (ppm), and the
# eccentricity of the disc each was fitted on.
TIME_BASE_PROFILES = {
    "v4300d": {"title": "LD-V4300D unit 1", "delta": 3.60e-4, "phase_deg": 67,
               "h2": (0.273, 0.0092, -24), "higher": (0.084, 0.100, 0.186, 0.038, 0.029),
               "wander": (85, 1.95), "offset_ppm": -3.4, "eccentricity_um": 74.1},
    "v4400": {"title": "LD-V4400", "delta": 3.29e-4, "phase_deg": 29,
              "h2": (0.418, 0.0088, 225), "higher": (0.034, 0.125, 0.143, 0.0, 0.036, 0.022),
              "wander": (49, 2.13), "offset_ppm": 1.2, "eccentricity_um": 63.2},
    "v2800": {"title": "CLD-V2800", "delta": 2.27e-4, "phase_deg": -215,
              "h2": (0.617, -0.0021, -6), "higher": (0.456, 0.309, 0.096, 0.133, 0.104, 0.021),
              "wander": (28, 0.59), "offset_ppm": 3.3, "eccentricity_um": 69.6},
    "banana1": {"title": "LD-V4300D Banana1", "delta": 1.09e-4, "phase_deg": -62,
                "h2": (0.153, 0.0034, -13), "higher": (0.123, 0.031, 0.038, 0.0, 0.020),
                "wander": (452, 2.41), "offset_ppm": 6.0, "eccentricity_um": 53.0},
    "ggv1011": {"title": "GGV1011's player", "delta": 2.07e-4, "phase_deg": -75,
                "h2": (0.435, 0.0108, -83), "higher": (0.274, 0.084, 0.072, 0.020),
                "wander": (35, 1.25), "offset_ppm": -1.0, "eccentricity_um": 22.9},
}
TIME_BASE_ALLOW = ("playback_mechanics.time_base.rotation_harmonics",
                   "playback_mechanics.time_base.wander")
# The profile runs beyond §4.19.1: LD-V4300D unit 1 at 145 mm (4.36 µs
# weighted, the limit 4 µs) and any profile with its disc's eccentricity
# that passes the limit (the CLD-V2800's, 16.17 µs at 55 mm).
BEYOND_LIMIT = {("v4300d", "cav_outer"), ("v2800", "eccentric")}


def time_base_profile(name: str, cutter: dict, rotation_hz: float,
                      eccentric: bool = False) -> dict:
    """A profile's playback_mechanics block for a cutter.

    δ gives δ/(π·f_rot) p-p at the rotation rate: constant on CAV, and on
    CLV, where f_rot = v/(2πr), 2δr/v, linear in r through r = 0.
    """
    p = TIME_BASE_PROFILES[name]
    if cutter["format"] == "clv":
        v = cutter["linear_velocity_m_s"]
        first = {"us_pp": round(2 * p["delta"] * 55e-3 / v * 1e6, 4),
                 "us_pp_per_mm": round(2 * p["delta"] * 1e-3 / v * 1e6, 5)}
    else:
        first = {"us_pp": round(p["delta"] / (math.pi * rotation_hz) * 1e6, 4)}
    a, slope, phase = p["h2"]
    harmonics = [{"order": 1, **first, "phase_deg": p["phase_deg"]},
                 {"order": 2, "us_pp": a, "us_pp_per_mm": slope, "phase_deg": phase},
                 *({"order": k, "us_pp": u} for k, u in enumerate(p["higher"], start=3) if u)]
    ns, alpha = p["wander"]
    block = {"time_base": {"rotation_harmonics": harmonics,
                           "wander": {"ns_rms": ns, "slope": alpha, "seed": 1},
                           "speed_offset_ppm": p["offset_ppm"]}}
    if eccentric:
        block["eccentricity_um"] = p["eccentricity_um"]
    return {"playback_mechanics": block}


def profile_sweeps(names: tuple, cutters: dict, rotation_hz: float, clv_title: str,
                   worst: str) -> list:
    where = {"cav_inner": ("", "CAV 55 mm"), "cav_outer": ("_145mm", "CAV 145 mm"),
             "clv": ("_clv", clv_title)}
    out = []
    for name in names:
        for base, (tag, title) in where.items():
            if base != "cav_inner" and name not in (worst, "v4300d", "ggv1011"):
                continue
            out.append(Variant(
                f"sweep_time_base_profile_{name}{tag}",
                f"Time-base profile {TIME_BASE_PROFILES[name]['title']}, {title}", base,
                time_base_profile(name, cutters[base], rotation_hz),
                allow=TIME_BASE_ALLOW if (name, base) in BEYOND_LIMIT else ()))
    p = TIME_BASE_PROFILES[worst]
    beyond = (worst, "eccentric") in BEYOND_LIMIT
    out.append(Variant(
        f"sweep_time_base_profile_{worst}_eccentric",
        f"Time-base profile {p['title']} with its disc's {p['eccentricity_um']:g} µm "
        f"eccentricity, CAV 55 mm{' (beyond §4.19.1)' if beyond else ''}", "cav_inner",
        time_base_profile(worst, cutters["cav_inner"], rotation_hz, eccentric=True),
        allow=(*TIME_BASE_ALLOW, "playback_mechanics.eccentricity_um") if beyond else ()))
    return out




CUTTERS = {
    "cav_inner": {"format": "cav", "start_radius_mm": 55.0, "track_pitch_um": 1.6667},
    "cav_outer": {"format": "cav", "start_radius_mm": 144.83, "track_pitch_um": 1.6667},
    "clv": {"format": "clv", "start_radius_mm": 55.0, "track_pitch_um": 1.6667,
            "linear_velocity_m_s": 10.1},
}


# The outer CAV start as the committed baseline has it, so that a PAL sweep
# point at 145 mm differs from that baseline only in its effect. (NTSC's
# sweep points start at 144.83 mm, 3.3 µm inside the committed 144.8333 mm;
# their recorded results use that, so it is kept.)
PAL_CUTTERS = {**CUTTERS, "cav_outer": {**CUTTERS["cav_outer"], "start_radius_mm": 144.8333},
               "clv": {**CUTTERS["clv"], "linear_velocity_m_s": 8.4}}

SWEEPS += profile_sweeps(("v4300d", "v4400", "v2800", "banana1"), CUTTERS, 30000 / 1001,
                         BASELINES["clv"].title, "v2800")
# Phase 3's detection run (sweep_dropouts_density_70, the 90th percentile)
# with LD-V4300D unit 1's profile: the time-base error moves the dropouts in
# playback time. Its reference is the same profile without defects, so the
# A/B and DO4 measure the dropouts and not ld-decode's resampling of the
# time-base error (metrics, "Dropouts").
SWEEPS.append(Variant(
    "sweep_time_base_profile_dropouts", "Dropouts: spots at 70 per cm², time-base profile "
    "LD-V4300D unit 1, CAV 55 mm", "cav_inner",
    {**_defects(spots={"density_per_cm2": 70}),
     **time_base_profile("v4300d", CUTTERS["cav_inner"], 30000 / 1001)},
    reference="sweep_time_base_profile_v4300d"))


# --- PAL impairments, noise and tolerances (PAL plan Phase 8) --------------------------------

# The disc effects are properties of the disc in space and of the optics,
# the same on both standards (S8, S9, S11 and S12 notes, PAL), so their
# settings carry over. What changes is set by IEC 60856:
# - §4.19.1 (S10 PAL): the eccentricity at the time-base limit is 51.84 µm at
#   55 mm and 52.39 µm at 145 mm, and the limit's corner is 25 Hz.
# - §12.2.2 (S9 PAL): a predicted video SNR of 30 dB at the run's slower end
#   needs a noise key of 62.6 dB at CAV 55 mm, 50.3 dB at 145 mm and
#   63.5 dB on CLV at 8.4 m/s (ld-creator's validator, to 0.1 dB). NTSC's
#   typical 60 dB is outside §12.2.2 on PAL, so the noise run takes 63 dB,
#   the upper end of Badger & Allen's 58-63 dB. The 0.8 µm pits lower the
#   carrier, so with them §12.2.2 needs 65.9 dB: the run with every noise
#   effect takes 66 dB.
# - S8's aperture corrector at 55 mm: PAL's slower track (8.64 m/s) makes its
#   strength k = 0.482 (NTSC 0.44), so the threshold must lie in 0.482-0.518.
PAL_ECCENTRICITY_LIMIT_UM = {"cav_inner": 51.8, "cav_outer": 52.3}
PAL_NOISE_LIMIT_CNR_DB = {"cav_inner": 62.6, "cav_outer": 50.3, "clv": 63.5}
PAL_SURFACE_CNR_DB = 63
PAL_NOISY_CNR_DB = 66
PAL_VARIANTS = {**VARIANTS, **{
    v.name: v for v in (
        Variant("cav_inner_eccentric",
                f"CAV 55 mm, eccentricity {PAL_ECCENTRICITY_LIMIT_UM['cav_inner']:g} µm "
                "(§4.19.1 limit)", "cav_inner",
                {"playback_mechanics": {
                    "eccentricity_um": PAL_ECCENTRICITY_LIMIT_UM["cav_inner"]}}),
        Variant("cav_inner_noise", f"CAV 55 mm, surface noise {PAL_SURFACE_CNR_DB} dB CNR",
                "cav_inner", {"disc_replicator": {"noise_cnr_db": PAL_SURFACE_CNR_DB}}),
        Variant("cav_inner_noisy",
                "CAV 55 mm, 0.8 µm pits, surface and detector noise, crosstalk and the player "
                "together", "cav_inner",
                {"disc_replicator": {**PITS, "noise_cnr_db": PAL_NOISY_CNR_DB},
                 "optical_readout": {**LINEAR, "adjacent_tracks": "recorded"},
                 "player_front_end": {"profile": "bbc_vlp830",
                                      "noise_cnr_db": DETECTOR_CNR_DB}},
                reference="cav_inner_pit_geometry"),
    )
}}

# NTSC's sweep points that IEC 60857 sets: the eccentricity and time-base
# limits, the §12.2.2 noise limits and the tolerance edges. PAL has its own.
_NTSC_LIMIT_SWEEPS = ("sweep_eccentricity_", "sweep_time_base_", "sweep_surface_noise_",
                      "sweep_tolerance_", "sweep_corrector_threshold_0p45",
                      "sweep_corrector_threshold_0p55", "sweep_dropouts_")


def _pal_title(title: str) -> str:
    return title.replace(BASELINES["clv"].title, PAL_BASELINES["clv"].title).replace(
        "CLV 10.1 m/s", "CLV 8.4 m/s")


# IEC 60856 Figure 11 (S3 PAL): each point at the edge of its tolerance,
# early (+) or late (−).
PAL_DELAY_NS = ((2.0, -10, 15), (3.0, -35, 15), (4.0, -85, 20), (4.43, -135, 20),
                (4.8, -200, 50))
PAL_DELAY_EARLY = [[0.5, 0], *([f, d + t] for f, d, t in PAL_DELAY_NS)]
PAL_DELAY_LATE = [[0.5, 0], *([f, d - t] for f, d, t in PAL_DELAY_NS)]

PAL_SWEEPS = [
    *(Variant(f"sweep_eccentricity_{_tag(e)}", f"Eccentricity {e:g} µm, CAV 55 mm", "cav_inner",
              {"playback_mechanics": {"eccentricity_um": e}}) for e in (10, 25, 40)),
    Variant("sweep_eccentricity_145mm",
            f"Eccentricity {PAL_ECCENTRICITY_LIMIT_UM['cav_outer']:g} µm, CAV 145 mm "
            "(§4.19.1 limit)", "cav_outer",
            {"playback_mechanics": {"eccentricity_um": PAL_ECCENTRICITY_LIMIT_UM["cav_outer"]}}),
    # §4.18.1: 160 µm of radial deviation per revolution, 80 µm of
    # eccentricity, beyond §4.19.1's time-base limit at both radii (S10).
    *(Variant(f"sweep_eccentricity_80{tag}", f"Eccentricity 80 µm, CAV {r} mm "
              "(§4.18.1 limit, beyond §4.19.1)", base,
              {"playback_mechanics": {"eccentricity_um": 80}},
              allow=("playback_mechanics.eccentricity_um",))
      for base, r, tag in (("cav_inner", 55, ""), ("cav_outer", 145, "_145mm"))),
    # §4.19.1: 12 µs p-p at 25 Hz at 55 mm, 4.6 µs at 145 mm, falling
    # 12 dB/octave: 0.75 µs at 100 Hz, four times the corner (NTSC: 120 Hz).
    Variant("sweep_time_base_25hz", "Time-base error 11.9 µs p-p at 25 Hz, CAV 55 mm",
            "cav_inner", {"playback_mechanics": {"time_base": {"sinusoid": {"us_pp": 11.9, "hz": 25}}}}),
    Variant("sweep_time_base_100hz", "Time-base error 0.74 µs p-p at 100 Hz, CAV 55 mm",
            "cav_inner", {"playback_mechanics": {"time_base": {"sinusoid": {"us_pp": 0.74, "hz": 100}}}}),
    Variant("sweep_time_base_145mm", "Time-base error 4.5 µs p-p at 25 Hz, CAV 145 mm",
            "cav_outer", {"playback_mechanics": {"time_base": {"sinusoid": {"us_pp": 4.5, "hz": 25}}}}),
    *(replace(v, title=_pal_title(v.title)) for v in SWEEPS
      if not v.name.startswith(_NTSC_LIMIT_SWEEPS)),
    *(Variant(f"sweep_corrector_threshold_{_tag(t)}",
              f"Aperture corrector, exposure threshold {t:g}, CAV 55 mm", "cav_inner",
              {"disc_cutter": {"exposure_model": "gaussian_spot", "exposure_threshold": t,
                               "aperture_corrector": "cosine"}})
      for t in (0.49, 0.51)),
    # Surface noise down to the §12.2.2 limit at each baseline.
    *(Variant(f"sweep_surface_noise_{_tag(c)}", f"Surface noise {c:g} dB CNR, CAV 55 mm",
              "cav_inner", {"disc_replicator": {"noise_cnr_db": c}})
      for c in (70, 65, PAL_NOISE_LIMIT_CNR_DB["cav_inner"])),
    Variant("sweep_surface_noise_145mm",
            f"Surface noise {PAL_NOISE_LIMIT_CNR_DB['cav_outer']:g} dB CNR, CAV 145 mm "
            "(§12.2.2 limit)", "cav_outer",
            {"disc_replicator": {"noise_cnr_db": PAL_NOISE_LIMIT_CNR_DB["cav_outer"]}}),
    Variant("sweep_surface_noise_clv",
            f"Surface noise {PAL_NOISE_LIMIT_CNR_DB['clv']:g} dB CNR, CLV 8.4 m/s "
            "(§12.2.2 limit)", "clv",
            {"disc_replicator": {"noise_cnr_db": PAL_NOISE_LIMIT_CNR_DB["clv"]}}),
    # PAL plan Task 8.3: every IEC 60856 video tolerance at both edges.
    Variant("sweep_tolerance_delay_early", "Figure 11 group delay at its early edge, CAV 55 mm",
            "cav_inner", {"group_delay_predistorter": {"delay_ns": PAL_DELAY_EARLY}}),
    Variant("sweep_tolerance_delay_late", "Figure 11 group delay at its late edge, CAV 55 mm",
            "cav_inner", {"group_delay_predistorter": {"delay_ns": PAL_DELAY_LATE}}),
    *(Variant(f"sweep_tolerance_t1_{t:g}", f"Figure 12 pre-emphasis t1 {t:g} ns, CAV 55 mm",
              "cav_inner", {"video_pre_emphasis": {"t1_ns": t}}) for t in (392, 408)),
    *(Variant(f"sweep_tolerance_t2_{t:g}", f"Figure 12 pre-emphasis t2 {t:g} ns, CAV 55 mm",
              "cav_inner", {"video_pre_emphasis": {"t2_ns": t}}) for t in (98, 102)),
    *(Variant(f"sweep_tolerance_blanking_{_tag(f / 1e6)}",
              f"§9.2.2 blanking carrier {f / 1e6:g} MHz, CAV 55 mm", "cav_inner",
              {"fm_phase_modulator": {"blanking_hz": f}}) for f in (7.05e6, 7.15e6)),
    *(Variant(f"sweep_tolerance_deviation_{_tag(d / 1e6)}",
              f"§9.2.3 deviation {d / 1e3:g} kHz, CAV 55 mm", "cav_inner",
              {"fm_phase_modulator": {"deviation_hz": d}}) for d in (780e3, 820e3)),
    *dropout_sweeps("PAL"),
    *profile_sweeps(("ggv1011",), PAL_CUTTERS, 25.0, PAL_BASELINES["clv"].title, "ggv1011"),
    Variant("sweep_time_base_profile_dropouts", "Dropouts: spots at 70 per cm², time-base profile "
            "GGV1011's player, CAV 55 mm", "cav_inner",
            {**_defects(spots={"density_per_cm2": 70}),
             **time_base_profile("ggv1011", PAL_CUTTERS["cav_inner"], 25.0)},
            reference="sweep_time_base_profile_ggv1011"),
]


def baseline_project(name: str, cutters: dict = CUTTERS) -> dict:
    """The committed baseline's blocks, as the variants extend them."""
    return {"input": {"video_path": "{output}/" + TRUTH}, "disc_cutter": dict(cutters[name])}


# --- Audio and EFM (audio and EFM plan, Phase 6) ---------------------------------------------

AUDIO_VIDEOSYNTH = PROJECTS / "ntsc_audio_efm_round_trip_videosynth.yaml"
DATA_VIDEOSYNTH = PROJECTS / "ntsc_efm_data_round_trip_videosynth.yaml"
# Audio and EFM plan Task 7.2: the audio programme's sections with CX on in
# the programme status code.
CX_VIDEOSYNTH = PROJECTS / "ntsc_cx_round_trip_videosynth.yaml"
PROGRAMMES = {"audio": "audio_efm_round_trip", "data": "efm_data_round_trip",
              "cx": "cx_round_trip"}
VIDEOSYNTH_PROJECTS = {"audio": AUDIO_VIDEOSYNTH, "data": DATA_VIDEOSYNTH, "cx": CX_VIDEOSYNTH}
CX_GEOMETRIES = ("carrier", "cav_inner")
GEOMETRIES = ("carrier", "cav_inner", "cav_outer", "clv")


@dataclass(frozen=True)
class AudioRun:
    """One disc of the audio and EFM programmes (plan Tasks 6.3 and 6.4)."""
    name: str
    title: str
    geometry: str  # a baseline name: the disc, or the carrier diagnostic
    programme: str  # "audio", "data" or "cx"
    analogue: bool = False
    efm: bool = False
    compressor: bool = False  # A2, audio_compressor.enabled (Task 7.2)
    # The same disc without audio or EFM, for the AV1 A/B (Task 6.4); for a
    # Phase 8 run, the same programme without the impairment or setting.
    reference: str = ""
    # Audio and EFM plan Phase 8: blocks added to the project, the key paths
    # they take outside their IEC tolerance, and "impairment" (Task 8.1) or
    # "tolerance" (Task 8.2).
    blocks: dict = field(default_factory=dict)
    allow: tuple = ()
    group: str = ""


def _audio_runs() -> dict:
    runs = []
    for g in GEOMETRIES:
        def disc(programme):
            if g != "cav_outer":
                return BASELINES[g].title
            start = audio_cutter(g, programme)["start_radius_mm"]
            return f"Ideal disc, CAV, {start:g}-{OUTER_RADIUS_MM:g} mm"
        a, d = disc("audio"), disc("data")
        runs += [
            AudioRun(f"audio_video_{g}", f"{a}, audio programme, video only", g, "audio"),
            AudioRun(f"audio_{g}", f"{a}, analogue audio (−26 dB)", g, "audio",
                     analogue=True, reference=f"audio_video_{g}"),
            AudioRun(f"audio_efm_{g}", f"{a}, analogue audio (−30 dB) and EFM audio (−27 dB)",
                     g, "audio", analogue=True, efm=True, reference=f"audio_video_{g}"),
            AudioRun(f"data_video_{g}", f"{d}, data programme, video only", g, "data"),
            AudioRun(f"efm_data_{g}", f"{d}, EFM data (−27 dB)", g, "data", efm=True,
                     reference=f"data_video_{g}"),
        ]
    # Task 7.2: the CX programme with A2 on, against the same disc with A2
    # off as its A/B reference.
    for g in CX_GEOMETRIES:
        title = BASELINES[g].title
        runs += [
            AudioRun(f"cx_off_{g}", f"{title}, CX programme, A2 off (−26 dB)", g, "cx",
                     analogue=True),
            AudioRun(f"cx_{g}", f"{title}, CX programme, A2 on (−26 dB)", g, "cx",
                     analogue=True, compressor=True, reference=f"cx_off_{g}"),
        ]
    runs += phase8_runs()
    return {r.name: r for r in runs}


# Audio and EFM plan Task 8.1: the video plan's Phase 8–10 impairments on the
# audio programme with analogue audio and EFM, each against the same
# programme without it. The noise is at the §12.2.2 limit of the video SNR
# (the video plan's sweep points); the time-base errors are those of
# sweep_time_base_*; crosstalk and the phase-pit readout as their video runs.
NOISE_LIMIT_CNR_DB = {"cav_inner": 54.8, "clv": 55.4}
IMPAIRMENTS = (
    ("noise", "cav_inner", f"surface noise {NOISE_LIMIT_CNR_DB['cav_inner']:g} dB CNR "
     "(§12.2.2 limit)", {"disc_replicator": {"noise_cnr_db": NOISE_LIMIT_CNR_DB["cav_inner"]}},
     "audio_efm_cav_inner"),
    ("noise", "clv", f"surface noise {NOISE_LIMIT_CNR_DB['clv']:g} dB CNR (§12.2.2 limit)",
     {"disc_replicator": {"noise_cnr_db": NOISE_LIMIT_CNR_DB["clv"]}}, "audio_efm_clv"),
    ("time_base_30hz", "cav_inner", "time-base error 9.9 µs p-p at 30 Hz",
     {"playback_mechanics": {"time_base": {"sinusoid": {"us_pp": 9.9}}}}, "audio_efm_cav_inner"),
    ("time_base_120hz", "cav_inner", "time-base error 0.62 µs p-p at 120 Hz",
     {"playback_mechanics": {"time_base": {"sinusoid": {"us_pp": 0.62, "hz": 120}}}},
     "audio_efm_cav_inner"),
    ("pits", "cav_inner", "0.8 µm pits, 45° walls, linear readout",
     {"disc_replicator": dict(PITS), "optical_readout": dict(LINEAR)}, "audio_efm_cav_inner"),
    ("crosstalk", "cav_inner", "0.8 µm pits, linear readout, adjacent tracks recorded",
     {"disc_replicator": dict(PITS),
      "optical_readout": {**LINEAR, "adjacent_tracks": "recorded"}},
     "audio_efm_cav_inner_pits"),
    ("phase_pit_0p8", "cav_inner", "0.8 µm pits, 45° walls, phase-pit readout",
     {"disc_replicator": dict(PITS)}, "audio_efm_cav_inner_pits"),
    ("phase_pit_0p4", "cav_inner", "0.4 µm pits, 45° walls, phase-pit readout",
     {"disc_replicator": dict(PRODUCTION_PITS)}, "audio_efm_cav_inner"),
)

# Audio and EFM plan Task 8.2: each new toleranced key at both edges of its
# tolerance, on the ideal disc at 55 mm, against the same programme at the
# nominal settings. (block, key, edges, programme run it changes)
TOLERANCES = (
    ("recording_signal_combiner", "analogue_level_db", (-31, -29), "audio_efm"),
    ("recording_signal_combiner", "analogue_level_db", (-27, -25), "audio"),
    ("recording_signal_combiner", "efm_level_db", (-28, -26), "audio_efm"),
    ("audio_pre_emphasis", "t1_us", (73.5, 76.5), "audio_efm"),
    ("efm_signal_shaper", "high_pass_t1_us", (70, 80), "audio_efm"),
    ("efm_signal_shaper", "pre_emphasis_t2_us", (4.9, 5.1), "audio_efm"),
    ("efm_signal_shaper", "pre_emphasis_t3_ns", (312, 324), "audio_efm"),
    ("efm_signal_shaper", "low_pass_cutoff_mhz", (1.7497, 1.7578), "audio_efm"),
)


def phase8_runs() -> list:
    runs = []
    for tag, g, what, blocks, reference in IMPAIRMENTS:
        runs.append(AudioRun(f"audio_efm_{g}_{tag}", f"{BASELINES[g].title}, analogue audio "
                             f"and EFM, {what}", g, "audio", analogue=True, efm=True,
                             reference=reference, blocks=blocks, group="impairment"))
    for block, key, edges, base in TOLERANCES:
        for value in edges:
            efm = base == "audio_efm"
            runs.append(AudioRun(
                f"{base}_cav_inner_tolerance_{key}_{_tag(value)}",
                f"{BASELINES['cav_inner'].title}, analogue audio{' and EFM' if efm else ''}, "
                f"{block}.{key} = {value:g}", "cav_inner", "audio", analogue=True, efm=efm,
                reference=f"{base}_cav_inner", blocks={block: {key: value}},
                group="tolerance"))
    runs += dropout_audio_runs({"audio_efm": ("analogue audio and EFM", True, True)}, BASELINES)
    return runs


# HLD open-points plan Task 3.2: the audio and EFM disc at the dropout
# densities of Task 1.1's captures, each against the same disc without them,
# for register row P3 (BLER on real discs beyond the model's noise). The
# survey counts a defect once over the band of tracks it scanned (30
# revolutions, 50 µm), so for defects much wider than that band its density
# per cm² overstates the disc's: Bambi's defocused defects are set by its
# 0.92 dropouts a frame and their measured size (60 µm along the track,
# 0.1 mm from the layer, medians). (tag, geometry, what, defects, allowed keys)
DROPOUT_AUDIO = (
    ("dropouts", "cav_inner", "spots at 10 per cm² (the median capture)",
     {"spots": {"density_per_cm2": 10}}, ()),
    ("dropouts_dense", "cav_inner", "spots at 160 per cm² (Dragon's Lair 1983 disc A)",
     {"spots": {"density_per_cm2": 160}}, ()),
    ("dropouts_rot", "cav_inner", "spots at 3 800 per cm² (MACH3 disc E, rot)",
     {"spots": {"density_per_cm2": 3800}}, ()),
    ("dropouts_defocused", "clv", "spots at 7.4 per cm², defocused defects of 30-120 µm "
     "at 3.5 per cm² (Bambi side 1)",
     {"spots": {"density_per_cm2": 7.4},
      "defocused": {"density_per_cm2": 3.5, "diameter_um": [30, 120],
                    "distance_mm": [0.05, 0.15]}}, ()),
)


def dropout_audio_runs(discs: dict, baselines: dict) -> list:
    """`discs`: run-name prefix → (title signal, analogue, efm)."""
    runs = []
    for prefix, (signal, analogue, efm) in discs.items():
        for tag, g, what, defects, allow in DROPOUT_AUDIO:
            # The NTSC disc carries the audio programme; a PAL disc is named
            # by its programme.
            programme = "audio" if prefix == "audio_efm" else prefix
            runs.append(AudioRun(f"{prefix}_{g}_{tag}", f"{baselines[g].title}, {signal}, "
                                 f"dropouts: {what}", g, programme, analogue=analogue, efm=efm,
                                 reference=f"{prefix}_{g}",
                                 blocks={"disc_replicator": {"defects": defects}},
                                 allow=allow, group="dropouts"))
    return runs


# The committed ld-creator projects of plan Task 5.1 are these two runs.
COMMITTED_AUDIO_RUNS = {"audio_efm_cav_inner": "ntsc_audio_efm_round_trip.yaml",
                        "efm_data_cav_inner": "ntsc_efm_data_round_trip.yaml"}


# Frames in each programme. The outer CAV disc must end inside the IEC 60857
# §4.12 145 mm, so it starts that many tracks in from there (the video
# baseline's 144.83 mm holds its 100 frames).
PROGRAMME_FRAMES = {"audio": 330, "data": 235, "cx": 330}
OUTER_RADIUS_MM = 145.0


def audio_cutter(geometry: str, programme: str, setup=None) -> dict:
    cutters = setup.cutters if setup else CUTTERS
    frames = setup.programme_frames if setup else PROGRAMME_FRAMES
    cutter = dict(cutters["cav_inner" if geometry == "carrier" else geometry])
    if geometry == "cav_outer":
        span_mm = frames[programme] * cutter["track_pitch_um"] / 1000
        cutter["start_radius_mm"] = math.floor((OUTER_RADIUS_MM - span_mm) * 100) / 100
    return cutter


AUDIO_RUNS = _audio_runs()


# --- PAL audio and EFM (PAL plan Tasks 7.1 and 7.3) ------------------------------------------

# A PAL disc carries analogue audio or EFM, never both (IEC 60856 Amendment 2
# §13.4), so each programme is its own disc, with the NTSC programmes'
# sections frame for frame.
PAL_PROGRAMMES = {"analogue": "analogue_round_trip", "efm_audio": "efm_audio_round_trip",
                  "data": "efm_data_round_trip", "cx": "cx_round_trip"}
PAL_PROGRAMME_FRAMES = {"analogue": 330, "efm_audio": 330, "data": 235, "cx": 330}
PAL_VIDEOSYNTH_PROJECTS = {
    p: PROJECTS / f"pal_{name}_videosynth.yaml" for p, name in PAL_PROGRAMMES.items()}
PAL_COMMITTED_AUDIO_RUNS = {"analogue_cav_inner": "pal_analogue_round_trip.yaml",
                            "efm_audio_cav_inner": "pal_efm_audio_round_trip.yaml",
                            "efm_data_cav_inner": "pal_efm_data_round_trip.yaml"}


def _pal_audio_runs() -> dict:
    runs = []
    for g in GEOMETRIES:
        def disc(programme):
            if g != "cav_outer":
                return PAL_BASELINES[g].title
            start = audio_cutter(g, programme, PAL)["start_radius_mm"]
            return f"Ideal disc, CAV, {start:g}-{OUTER_RADIUS_MM:g} mm"
        runs += [
            AudioRun(f"analogue_video_{g}", f"{disc('analogue')}, analogue programme, video only",
                     g, "analogue"),
            AudioRun(f"analogue_{g}", f"{disc('analogue')}, analogue audio (−26 dB)", g,
                     "analogue", analogue=True, reference=f"analogue_video_{g}"),
            AudioRun(f"efm_audio_video_{g}", f"{disc('efm_audio')}, EFM audio programme, "
                     "video only", g, "efm_audio"),
            AudioRun(f"efm_audio_{g}", f"{disc('efm_audio')}, EFM audio (−27 dB)", g,
                     "efm_audio", efm=True, reference=f"efm_audio_video_{g}"),
            AudioRun(f"data_video_{g}", f"{disc('data')}, data programme, video only", g, "data"),
            AudioRun(f"efm_data_{g}", f"{disc('data')}, EFM data (−27 dB)", g, "data", efm=True,
                     reference=f"data_video_{g}"),
        ]
    # The CX programme with A2 on, against the same disc with A2 off, as on
    # NTSC (audio and EFM plan Task 7.2); analogue audio alone (§13.4).
    for g in CX_GEOMETRIES:
        title = PAL_BASELINES[g].title
        runs += [
            AudioRun(f"cx_off_{g}", f"{title}, CX programme, A2 off (−26 dB)", g, "cx",
                     analogue=True),
            AudioRun(f"cx_{g}", f"{title}, CX programme, A2 on (−26 dB)", g, "cx",
                     analogue=True, compressor=True, reference=f"cx_off_{g}"),
        ]
    runs += _pal_impairment_runs()
    return {r.name: r for r in runs}


# PAL plan Task 8.2: NTSC's impairments with audio and EFM, at the IEC 60856
# limits, each on the analogue disc and, separately, on the EFM audio disc
# (§13.4), against the same disc without it. (tag, geometry, what, blocks,
# the run it is judged against, less the disc's name)
PAL_IMPAIRMENTS = (
    ("noise", "cav_inner", f"surface noise {PAL_NOISE_LIMIT_CNR_DB['cav_inner']:g} dB CNR "
     "(§12.2.2 limit)", {"disc_replicator": {"noise_cnr_db": PAL_NOISE_LIMIT_CNR_DB["cav_inner"]}},
     "cav_inner"),
    ("noise", "clv", f"surface noise {PAL_NOISE_LIMIT_CNR_DB['clv']:g} dB CNR (§12.2.2 limit)",
     {"disc_replicator": {"noise_cnr_db": PAL_NOISE_LIMIT_CNR_DB["clv"]}}, "clv"),
    ("time_base_25hz", "cav_inner", "time-base error 11.9 µs p-p at 25 Hz",
     {"playback_mechanics": {"time_base": {"sinusoid": {"us_pp": 11.9, "hz": 25}}}},
     "cav_inner"),
    ("time_base_100hz", "cav_inner", "time-base error 0.74 µs p-p at 100 Hz",
     {"playback_mechanics": {"time_base": {"sinusoid": {"us_pp": 0.74, "hz": 100}}}},
     "cav_inner"),
    ("pits", "cav_inner", "0.8 µm pits, 45° walls, linear readout",
     {"disc_replicator": dict(PITS), "optical_readout": dict(LINEAR)}, "cav_inner"),
    ("crosstalk", "cav_inner", "0.8 µm pits, linear readout, adjacent tracks recorded",
     {"disc_replicator": dict(PITS),
      "optical_readout": {**LINEAR, "adjacent_tracks": "recorded"}}, "cav_inner_pits"),
    ("phase_pit_0p8", "cav_inner", "0.8 µm pits, 45° walls, phase-pit readout",
     {"disc_replicator": dict(PITS)}, "cav_inner_pits"),
    ("phase_pit_0p4", "cav_inner", "0.4 µm pits, 45° walls, phase-pit readout",
     {"disc_replicator": dict(PRODUCTION_PITS)}, "cav_inner"),
)

# PAL plan Task 8.3: each toleranced IEC 60856 audio and EFM key at the edges
# of its tolerance, on the disc that carries it, at CAV 55 mm. §8.1 bounds
# the deviation by the programme's peak, ±150 kHz: the round-trip programme
# reaches it at 119.5 kHz at full scale (ld-creator's validator; it peaks at
# ±125.42 kHz at the nominal 100 kHz), so that key has one edge.
# (block, key, edges, disc)
PAL_TOLERANCES = (
    ("recording_signal_combiner", "analogue_level_db", (-27, -25), "analogue"),
    ("audio_pre_emphasis", "t1_us", (73.5, 76.5), "analogue"),
    ("audio_subcarrier_modulator", "deviation_khz_at_full_scale", (119.5,), "analogue"),
    ("recording_signal_combiner", "efm_level_db", (-28, -26), "efm_audio"),
    ("efm_signal_shaper", "high_pass_t1_us", (70, 80), "efm_audio"),
    ("efm_signal_shaper", "pre_emphasis_t2_us", (4.9, 5.1), "efm_audio"),
    ("efm_signal_shaper", "pre_emphasis_t3_ns", (312, 324), "efm_audio"),
    ("efm_signal_shaper", "low_pass_cutoff_mhz", (1.7497, 1.7578), "efm_audio"),
)
PAL_DISC_SIGNALS = {"analogue": ("analogue audio (−26 dB)", True, False),
                    "efm_audio": ("EFM audio (−27 dB)", False, True)}


def _pal_impairment_runs() -> list:
    runs = []
    for disc, (signal, analogue, efm) in PAL_DISC_SIGNALS.items():
        for tag, g, what, blocks, reference in PAL_IMPAIRMENTS:
            runs.append(AudioRun(f"{disc}_{g}_{tag}", f"{PAL_BASELINES[g].title}, {signal}, {what}",
                                 g, disc, analogue=analogue, efm=efm,
                                 reference=f"{disc}_{reference}", blocks=blocks,
                                 group="impairment"))
    for block, key, edges, disc in PAL_TOLERANCES:
        signal, analogue, efm = PAL_DISC_SIGNALS[disc]
        for value in edges:
            runs.append(AudioRun(
                f"{disc}_cav_inner_tolerance_{key}_{_tag(value)}",
                f"{PAL_BASELINES['cav_inner'].title}, {signal}, {block}.{key} = {value:g}",
                "cav_inner", disc, analogue=analogue, efm=efm, reference=f"{disc}_cav_inner",
                blocks={block: {key: value}}, group="tolerance"))
    runs += dropout_audio_runs(PAL_DISC_SIGNALS, PAL_BASELINES)
    return runs


@dataclass(frozen=True)
class Setup:
    """What a round trip needs of its video standard."""
    name: str  # "NTSC" or "PAL", as the CVBS preset
    ld_decode_flag: str
    prefix: str  # of the committed projects
    videosynth: Path
    baselines: dict
    default_baselines: tuple
    # Each baseline's decodes: (output suffix, extra ld-decode arguments, label).
    decodes: tuple
    cutters: dict
    programmes: dict
    videosynth_projects: dict
    programme_frames: dict
    committed_audio: dict
    first_address: int
    media_arguments: tuple
    # The comparator's own check: the truth with this added must be refuted.
    check_offset: float
    check_label: str
    # The programmes whose truths the audio and EFM comparators check.
    check_wav: str
    check_efm: str
    # The A/B runs: committed variants by name, and the sweep points.
    variants: dict = field(default_factory=dict)
    sweeps: tuple = ()
    # The audio and EFM runs, by name.
    audio_runs: dict = field(default_factory=dict)


NTSC = Setup("NTSC", "--NTSC", "ntsc", VIDEOSYNTH_PROJECT, BASELINES, DEFAULT_BASELINES,
             (("", (), ""),), CUTTERS, PROGRAMMES, VIDEOSYNTH_PROJECTS, PROGRAMME_FRAMES,
             COMMITTED_AUDIO_RUNS, media.FIRST_ADDRESS, (), 2.0, "2 IRE", "audio", "audio",
             VARIANTS, tuple(SWEEPS), AUDIO_RUNS)
# PAL plan Task 7.2: the truth + 2 % (of blanking to white, 14 mV) is refuted.
PAL = Setup("PAL", "--PAL", "pal", PROJECTS / "pal_round_trip_videosynth.yaml", PAL_BASELINES,
            DEFAULT_BASELINES, PAL_DECODES, PAL_CUTTERS, PAL_PROGRAMMES,
            PAL_VIDEOSYNTH_PROJECTS, PAL_PROGRAMME_FRAMES, PAL_COMMITTED_AUDIO_RUNS,
            media.FIRST_ADDRESS_PAL, ("--standard", "pal"), 14.0, "2 % (14 mV)", "analogue",
            "efm_audio", PAL_VARIANTS, tuple(PAL_SWEEPS))
PAL_AUDIO_RUNS = _pal_audio_runs()
PAL = replace(PAL, audio_runs=PAL_AUDIO_RUNS)


def audio_run_project(run: AudioRun, rf_path: str, setup: Setup = NTSC) -> dict:
    truth = setup.programmes[run.programme]
    project = {"project": {"name": run.name, "description": run.title},
               "input": {"video_path": f"{{output}}/{truth}.cvbs"},
               "disc_cutter": audio_cutter(run.geometry, run.programme, setup),
               "output": {"rf_path": rf_path}}
    if run.analogue:
        project["input"]["audio_pair"] = 0
    if run.programme == "cx":
        # A2's output is the recorded programme, the truth of the audio
        # comparison; with A2 off the tap holds A1's samples unchanged.
        project["audio_compressor"] = {"enabled": run.compressor}
        project["diagnostics"] = {"taps": [{
            "stage": "audio_compressor", "path": cx_tap_path(rf_path),
            "frame_count": setup.programme_frames["cx"]}]}
    if run.efm:
        project["input"]["efm_path"] = f"{{output}}/{truth}.efm"
    if run.geometry == "carrier":
        project["output"]["mode"] = "carrier_diagnostic"
    for block, keys in run.blocks.items():
        project.setdefault(block, {}).update(keys)
    if run.allow:
        project["allow_out_of_tolerance"] = list(run.allow)
    return project


def cx_tap_path(rf_path: str) -> str:
    return rf_path.removesuffix(RF_SUFFIX) + "_audio_compressor"


# IEC 60857 and IEC 60856 Appendix C (Amendment 2 C.1): programme status
# code 8DC… with CX on, 8BA… with it off; written on line 16 of every CAV
# frame.
STATUS_LINE = 16
CX_ON_FIELD, CX_OFF_FIELD = 0xDC, 0xBA
STATUS_FRAME = 100  # in the programme area (Silence)


def programme_status_cx(truth) -> bool | None:
    """Whether the truth's programme status code says CX on, off, or neither."""
    code = cc.read_vbi(truth.frame(STATUS_FRAME)).biphase[STATUS_LINE]
    if code is None:
        return None
    field = (code >> 12) & 0xFF
    return True if field == CX_ON_FIELD else False if field == CX_OFF_FIELD else None


def compressed_truth(wav: np.ndarray, tap_base: str) -> np.ndarray:
    """The WAV with A2's output (the audio_compressor tap) in its place.

    The tap is in A1's units (2²³ codes = 1), the WAV reader's in 2²³ − 1.
    """
    tap = ra.read_tap(tap_base)
    first = int(tap.descriptor["first_sample"])
    truth = wav.copy()
    n = min(tap.samples.shape[0], truth.shape[0] - first)
    truth[first:first + n] = tap.samples[:n] * ((1 << 23) / ((1 << 23) - 1))
    return truth


def tone_levels_db(reference: np.ndarray, other: np.ndarray, standard: str = "NTSC") -> list:
    """Per channel, the 1 kHz tone of `other` against `reference` (ToneI/II)."""
    levels = []
    for section, c in (("ToneI", 0), ("ToneII", 1)):
        lo, hi = ac.section_window(section, standard=standard)
        t = np.arange(lo, hi) / ac.AUDIO_RATE_HZ
        ratio = ac.fit_tone(t, other[lo:hi, c], ac.TONE_HZ) / ac.fit_tone(
            t, reference[lo:hi, c], ac.TONE_HZ)
        levels.append(20 * math.log10(abs(ratio)))
    return levels


def thd_n_db(x: np.ndarray, standard: str = "NTSC") -> list:
    """AU3's THD+N of each channel's ToneI/II tone, as audio_compare measures it."""
    out = []
    for section, c in (("ToneI", 0), ("ToneII", 1)):
        lo, hi = ac.section_window(section, standard=standard)
        t = np.arange(lo, hi) / ac.AUDIO_RATE_HZ
        fit = ac.fit_tone(t, x[lo:hi, c], ac.TONE_HZ)
        w = 2 * np.pi * ac.TONE_HZ * t
        residual = x[lo:hi, c] - (fit.real * np.cos(w) - fit.imag * np.sin(w))
        residual = ac.band_limited(residual - residual.mean(), ac.AUDIO_RATE_HZ,
                                   ac.AUDIO_BAND_HZ)
        out.append(20 * math.log10(np.sqrt(np.mean(residual ** 2)) / (abs(fit) / math.sqrt(2))))
    return out


def cx_checks(run, truth_wav: np.ndarray, recorded: np.ndarray, audio: dict,
              decoded: np.ndarray, status: bool | None, standard: str = "NTSC") -> dict:
    """Task 7.2: the decode against the recorded and the uncompressed truth.

    CX1: ld-decode applies no CX expansion, so its output follows the
    recorded (A2-compressed) programme: AU1 against it holds, and its level
    against the uncompressed programme is A2's own gain (±AU1).
    """
    a2_gain = tone_levels_db(truth_wav, recorded, standard)
    plain = ac.compare(truth_wav, decoded, standard=standard)
    against_plain = [r["db"] for r in plain["level"]]
    # AU3 fits a tone of constant amplitude; a compressed tone still
    # settling on the 2 s integrator leaves its envelope in the residual.
    # The recorded programme's own AU3 shows how much of the decode's that is.
    result = {"status_cx": status, "a2_enabled": run.compressor,
              "status_agrees": status is run.compressor,
              "a2_gain_db": a2_gain, "level_vs_uncompressed_db": against_plain,
              "recorded_thd_n_db": thd_n_db(recorded, standard)}
    if run.compressor:
        follows = all(abs(x - g) <= ac.AU1_TOLERANCE_DB
                      for x, g in zip(against_plain, a2_gain))
        result["cx1"] = ("confirmed" if follows and audio["verdicts"]["AU1"] == "confirmed"
                         else "refuted")
    return result


def cx_markdown(r: dict) -> list:
    status = {True: "CX on", False: "CX off", None: "not decoded"}[r["status_cx"]]
    out = [f"Programme status code (truth, line {STATUS_LINE}): {status}; A2 "
           f"{'on' if r['a2_enabled'] else 'off'}"
           + ("" if r["status_agrees"] else
              " — they disagree" + ("" if r["a2_enabled"] else
                                     " (the A/B control: the same programme without A2)"))
           + ".", "",
           "| Channel | A2 gain (recorded/uncompressed) | Decode against uncompressed | "
           "Decode against recorded |", "|---|---|---|---|"]
    for c, name in enumerate(ac.CHANNELS):
        out.append(f"| {name} | {r['a2_gain_db'][c]:+.3f} dB | "
                   f"{r['level_vs_uncompressed_db'][c]:+.3f} dB | "
                   f"{r['level_vs_uncompressed_db'][c] - r['a2_gain_db'][c]:+.3f} dB |")
    out += ["", "AU3 of the recorded programme itself, for comparison with the decode's "
                "(with A2 on, a tone still settling on its 2 s integrator leaves its envelope "
                "in the constant-amplitude fit's residual): " + ", ".join(
                    f"{name} {db:.1f} dB" for name, db in zip(ac.CHANNELS,
                                                               r["recorded_thd_n_db"])) + "."]
    if "cx1" in r:
        out += ["", f"CX1 (ld-decode applies no CX expansion; its output follows the "
                    f"recorded programme): **{r['cx1']}**."]
    return out


def programme_frame_offset(pairs: list) -> int | None:
    """Truth frame of the decode's frame 0, from the video's picture pairing."""
    for t, d, label in pairs:
        if label.startswith("picture"):
            return t - d
    return None


def audio_self_checks(out: Path, setup: Setup = NTSC) -> dict:
    """Plan Task 6.1 acceptance, on the generated truths."""
    wav = ac.read_wav(out / f"{setup.programmes[setup.check_wav]}_audio_0.wav")
    efm = ec.read_efm(out / f"{setup.programmes[setup.check_efm]}.efm")
    return {"audio": ac.self_check(wav, setup.name), "efm": ec.self_check(efm.t_values)}


def run_audio(run: AudioRun, out: Path, ld_creator: Path, args, log, truths: dict,
              setup: Setup = NTSC) -> dict:
    """ld-creator, ld-decode and the three comparators on one audio or EFM disc."""
    committed = setup.committed_audio.get(run.name)
    if committed:
        project = PROJECTS / committed
        rf = out / f"{setup.programmes[run.programme]}{RF_SUFFIX}"
    else:
        audio_dir = out / "audio"
        audio_dir.mkdir(exist_ok=True)
        project = audio_dir / f"{run.name}.yaml"
        rf = audio_dir / f"{run.name}{RF_SUFFIX}"
        project.write_text(json.dumps(audio_run_project(run, str(rf), setup), indent=2) + "\n")
    decoded = rf.parent / f"{run.name}_decoded"
    ld_decode = ["ld-decode", setup.ld_decode_flag, *setup.baselines[run.geometry].ld_decode_args,
                 rf.name, decoded.name]
    if not (args.reuse and decoded.with_suffix(".cvbs").exists()):
        command = [ld_creator, "--project", project, "--output-root", out]
        if args.threads:
            command += ["--threads", args.threads]
        log.run(command)
        log.run(ld_decode, cwd=rf.parent)
    truth_name = setup.programmes[run.programme]
    if truth_name not in truths:
        truths[truth_name] = cc.read_cvbs(out / f"{truth_name}.cvbs")
    video = cc.compare(truths[truth_name], cc.read_cvbs(decoded.with_suffix(".cvbs")))
    result = {"title": run.title, "geometry": run.geometry, "programme": run.programme,
              "project": str(project.relative_to(REPO) if project.is_relative_to(REPO)
                             else project.relative_to(out)),
              "ld_decode": " ".join(ld_decode), "video": video.to_json(),
              "video_table": cc.markdown_table(video)}
    result["rf_samples_sha256"] = samples_sha256(rf)
    offset = programme_frame_offset(video.pairs)
    result["frame_offset"] = offset
    result["decoded_base"] = str(decoded)
    result["rf"] = str(rf)
    judged = []
    if run.analogue:
        truth_wav = ac.read_wav(out / f"{truth_name}_audio_0.wav")
        plain_wav = truth_wav
        if run.programme == "cx":
            # The recorded programme is A2's output (Task 7.2).
            truth_wav = compressed_truth(plain_wav, cx_tap_path(str(rf)))
        decoded_wav = ac.read_wav(Path(str(decoded) + "_audio_0.wav"))
        audio = ac.compare(truth_wav, decoded_wav, frame_offset=offset, standard=setup.name)
        result["audio"] = audio
        judged += [audio["verdicts"]["AU1"], audio["verdicts"]["AU2"]]
        if run.programme == "cx":
            result["cx"] = cx_checks(run, plain_wav, truth_wav, audio, decoded_wav,
                                     programme_status_cx(truths[truth_name]), setup.name)
            if "cx1" in result["cx"]:
                judged.append(result["cx"]["cx1"])
        if not args.no_reference:
            reference_wav = rf.parent / f"{run.name}_reference_audio.wav"
            log.file.write(f"# reference_demod audio {rf.name}\n")
            resolved = rf_stem(rf).with_name(rf_stem(rf).name + ".resolved.yaml")
            reference_decoder.decode_audio(rf, resolved, reference_wav)
            result["reference_audio"] = ac.compare(truth_wav, ac.read_wav(reference_wav),
                                                   gain_db=0.0, polarity="positive",
                                                   standard=setup.name)
    if run.efm:
        truth_efm = ec.read_efm(out / f"{truth_name}.efm")
        efm = ec.compare(truth_efm, ec.read_efm(Path(str(decoded) + ".efm")), setup.name)
        mode = "data" if run.programme == "data" else "audio"
        image = (out / "audio_efm_sectors.dat").read_bytes() if mode == "data" else None
        efm.update(ec.decode_orc_checks(out / f"{truth_name}.cvbs",
                                        decoded.with_suffix(".cvbs"), mode, rf.parent, image,
                                        setup.first_address, log, setup.name, truth_efm))
        result["efm"] = efm
        judged += [efm["ef2"]["verdict"], efm["ef5"]["verdict"]]
        orc = efm.get("ef3") or efm.get("ef4")
        if "verdict" in orc:
            judged.append(orc["verdict"])
    result["verdict"] = "refuted" if any(v != "confirmed" for v in judged) else "confirmed"
    return result


# IEC 60857 §8: the subcarriers at 146.25 fH and 178.75 fH.
SUBCARRIERS_HZ = (146.25 * 4.5e6 / 286, 178.75 * 4.5e6 / 286)
# IEC 60857 Amendment 2 §13.1.6: BLER recommended ≤ 3 × 10⁻², limit 8 × 10⁻².
BLER_LIMIT = 8e-2


def predicted_noise_db(run: AudioRun, setup: Setup = NTSC) -> list | None:
    """AU4 added by the surface noise of a noise run, per channel.

    rf_analysis.predicted_audio_noise_db with the subcarrier's amplitude in
    the read RF, (2/π)·10^(L/20)·H(fa/v) (the recorded level L read through
    the reference optics, as the video prediction reads the carrier), at the
    disc speed in the middle of the Silence section.
    """
    cnr = run.blocks.get("disc_replicator", {}).get("noise_cnr_db")
    if cnr is None or not run.analogue:
        return None
    standard = ra.standard_named(setup.name)
    cutter = audio_cutter(run.geometry, run.programme, setup)
    disc = ra.DiscGeometry(cutter["format"], cutter["start_radius_mm"] / 1000,
                           cutter["track_pitch_um"] / 1e6, cutter.get("linear_velocity_m_s", 0.0),
                           standard)
    lo, hi = ac.section_window("Silence", standard=setup.name)
    v = float(disc.speed(0.5 * (lo + hi) / ac.AUDIO_RATE_HZ))
    level = run.blocks.get("recording_signal_combiner", {}).get(
        "analogue_level_db", -30.0 if run.efm else -26.0)
    roughness = ra.RoughnessTable()
    out = []
    for fa in SUBCARRIERS_HZ if setup is NTSC else standard.audio_subcarriers_hz:
        amplitude = 2 / math.pi * 10 ** (level / 20) * ra.readout_transfer_spatial(fa / v)
        out.append(ra.predicted_audio_noise_db(
            fa, amplitude, lambda f: ra.surface_noise_density(f, v, cnr, roughness)))
    return out


def added_db(before: float, after: float) -> float | None:
    """The power added between two levels in dB, or None if none was."""
    extra = 10 ** (after / 10) - 10 ** (before / 10)
    return 10 * math.log10(extra) if extra > 0 else None


def _analogue_ab(run: AudioRun, r: dict, ref: dict, setup: Setup) -> dict:
    a, b = ref["audio"], r["audio"]
    level = [y["db"] - x["db"] for x, y in zip(a["level"], b["level"])]
    response = [{"channel": y["channel"], "hz": y["hz"], "db": y["db"] - x["db"],
                 "judged": y["judged"]} for x, y in zip(a["response"], b["response"])]
    out = {"au1_change_db": level,
           "au1": "confirmed" if all(abs(x) <= ac.AU1_TOLERANCE_DB for x in level)
           else "refuted",
           "au2_worst_change_db": {c: max((x["db"] for x in response
                                           if x["channel"] == c and x["judged"]), key=abs)
                                   for c in ac.CHANNELS},
           "au2_change_20k_db": {x["channel"]: x["db"] for x in response if x["hz"] == 20000},
           "au2": "confirmed" if all(abs(x["db"]) <= ac.AU2_TOLERANCE_DB
                                     for x in response if x["judged"]) else "refuted"}
    for key, name in (("thd_n", "au3"), ("noise", "au4"), ("crosstalk", "au5")):
        out[name] = [(x["db"], y["db"]) for x, y in zip(a[key], b[key])]
    out["au4_added_db"] = [added_db(x, y) for x, y in out["au4"]]
    if "reference_audio" in r and "reference_audio" in ref:
        pairs = [(x["db"], y["db"]) for x, y in zip(ref["reference_audio"]["noise"],
                                                    r["reference_audio"]["noise"])]
        out["reference_au4"] = pairs
        out["reference_au4_added_db"] = [added_db(x, y) for x, y in pairs]
    out["au4_predicted_db"] = predicted_noise_db(run, setup)
    return out


def audio_run_verdict(group: str, audio: str, video_ab: str) -> str:
    """A run's verdict from its audio and EFM verdict and its video A/B.

    The impairment and tolerance groups are judged on audio and EFM alone:
    the video plan judges their effect on the video, so their video A/B is
    reported. Every other run needs both.
    """
    if group in ("impairment", "tolerance"):
        return audio
    return "confirmed" if audio == video_ab == "confirmed" else "refuted"


def audio_ab(run: AudioRun, r: dict, ref: dict, setup: Setup = NTSC) -> dict:
    """Plan Tasks 8.1 and 8.2: the audio and EFM of a run against its reference.

    AU1 and AU2 are judged by their change (AU1's ±0.1 dB, AU2's ±0.5 dB to
    15 kHz), so ld-decode's own offsets (finding A1) cancel; AU3–AU5 are
    reported. EF2 is judged absolutely against Amendment 2 §13.1.6, with EF3
    and EF5 as on the baselines. A PAL disc carries one or the other
    (IEC 60856 Amendment 2 §13.4).
    """
    out = {"against": run.reference}
    judged = []
    if "audio" in r:
        out.update(_analogue_ab(run, r, ref, setup))
        judged += [out["au1"], out["au2"]]
    if "efm" in r:
        e, f = ref["efm"], r["efm"]
        worst = f["ef2"]["worst_10s"]
        out["ef2"] = {"before": e["ef2"]["bler"], "after": f["ef2"]["bler"],
                      "worst_10s": worst, "erroneous": f["ef2"]["erroneous"],
                      "blocks": f["ef2"]["blocks"], "verdict": f["ef2"]["verdict"],
                      "within_limit": worst <= BLER_LIMIT}
        out["ef3"] = (f.get("ef3") or {}).get("verdict", "skipped")
        out["ef5"] = f["ef5"]["verdict"]
        judged += [f["ef2"]["verdict"], f["ef5"]["verdict"]]
        if out["ef3"] != "skipped":
            judged.append(out["ef3"])
    out["verdict"] = "refuted" if any(v != "confirmed" for v in judged) else "confirmed"
    return out


def audio_dropouts(run: AudioRun, r: dict, ref: dict, out: Path, setup: Setup) -> dict:
    """DO1-DO6 of an audio and EFM disc with defects, against its reference."""
    rf = Path(r["rf"])
    truth_rows = dropc.read_runs(truth_dropouts_path(rf))
    cutter = audio_cutter(run.geometry, run.programme, setup)
    result = {"video": dropout_scores(rf, Path(r["decoded_base"]), r["video"],
                                      Path(ref["decoded_base"]).with_suffix(".cvbs"),
                                      ref["video"], run.blocks, cutter, setup)}
    if run.analogue:
        truth_wav = ac.read_wav(out / f"{setup.programmes[run.programme]}_audio_0.wav")
        for key, base in (("clicks", r), ("clicks_reference", ref)):
            decoded_wav = ac.read_wav(Path(base["decoded_base"] + "_audio_0.wav"))
            aligned, _ = ac.align(truth_wav, decoded_wav, setup.name)
            result[key] = dropc.clicks(truth_wav, aligned, truth_rows, setup.name,
                                       ac.AUDIO_RATE_HZ)
    if run.efm:
        bound = dropc.efm_bound(truth_rows, setup.name)
        added = r["efm"]["ef2"]["erroneous"] - ref["efm"]["ef2"]["erroneous"]
        result["efm"] = {**bound, "added_blocks": int(added),
                         "blocks": r["efm"]["ef2"]["blocks"],
                         "bler": r["efm"]["ef2"]["bler"],
                         "reference_bler": ref["efm"]["ef2"]["bler"]}
    return result


def audio_dropouts_markdown(x: dict) -> list:
    out = dropout_markdown(x["video"])
    for key, label in (("clicks", "this decode"), ("clicks_reference", "the reference's decode")):
        if key in x:
            c = x[key]
            def channel(name, ch):
                if ch["floor_dbfs"] is None:
                    head = (f"{name} no floor (no sample 5 ms from every defect), "
                            f"{ch['measured']} measured")
                    tail = "" if ch["worst_dbfs"] is None else f" {ch['worst_dbfs']:.1f} dBFS"
                    return head + ", worst peak" + (tail or " —")
                return (f"{name} {ch['clicks']} clicks of {ch['measured']} measured, residual "
                        f"floor {ch['floor_dbfs']:.1f} dBFS, worst peak "
                        + ("—" if ch["worst_dbfs"] is None else
                           f"{ch['worst_dbfs']:.1f} dBFS ({ch['worst_above_floor_db']:+.1f} dB)"))

            out.append(f"DO5, {label}: {c['defects']} defects; " + "; ".join(
                channel(name, ch) for name, ch in zip(ac.CHANNELS, c["channels"])) + ".")
    if "efm" in x:
        e = x["efm"]
        out.append(f"DO6: {e['added_blocks']} errored blocks added (BLER "
                   f"{e['reference_bler']:.2e} → {e['bler']:.2e} over {e['blocks']} blocks), "
                   f"against at most {e['bound_blocks']} from {e['defects']} defects "
                   f"({e['dropout_time_s'] * 1e3:.2f} ms in dropout).")
    return out + [""]


def audio_ab_markdown(x: dict) -> list:
    def pair(rows):
        return ", ".join(f"{c} {p:.1f} → {q:.1f} dB" for c, (p, q) in zip(ac.CHANNELS, rows))

    def added(rows):
        return ", ".join(f"{c} " + ("none" if v is None else f"{v:.1f} dB")
                         for c, v in zip(ac.CHANNELS, rows))

    out = [f"A/B verdict (audio and EFM): **{x['verdict']}**.", "",
           "| # | Against the reference | Result | Verdict |", "|---|---|---|---|"]
    if "au1" in x:
        out += ["| AU1 | Change in level | " + ", ".join(
                    f"{c} {v:+.3f} dB" for c, v in zip(ac.CHANNELS, x["au1_change_db"]))
                + f" | {x['au1']} |",
                "| AU2 | Change in response, worst to 15 kHz; at 20 kHz | " + ", ".join(
                    f"{c} {x['au2_worst_change_db'][c]:+.3f} dB" for c in ac.CHANNELS) + "; "
                + ", ".join(f"{c} {x['au2_change_20k_db'][c]:+.2f} dB" for c in ac.CHANNELS)
                + f" | {x['au2']} |",
                f"| AU3 | THD+N | {pair(x['au3'])} | reported |",
                f"| AU4 | Noise on silence (ld-decode) | {pair(x['au4'])}; added "
                f"{added(x['au4_added_db'])} | reported |"]
        if "reference_au4" in x:
            out.append(f"| AU4 | Noise on silence (reference demodulator) | "
                       f"{pair(x['reference_au4'])}; added "
                       f"{added(x['reference_au4_added_db'])} | reported |")
        if x["au4_predicted_db"]:
            out.append("| AU4 | Noise added, predicted from the noise model | " + ", ".join(
                f"{c} {v:.1f} dB" for c, v in zip(ac.CHANNELS, x["au4_predicted_db"]))
                       + " | reported |")
        out.append(f"| AU5 | Crosstalk | {pair(x['au5'])} | reported |")
    if "ef2" in x:
        e = x["ef2"]
        out += [f"| EF2 | BLER | {e['before']:.2e} → {e['after']:.2e} ({e['erroneous']} of "
                f"{e['blocks']}); worst 10 s {e['worst_10s']:.2e}, "
                + ("within" if e["within_limit"] else "beyond")
                + f" the §13.1.6 limit 8 × 10⁻² | {e['verdict']} |",
                f"| EF3 | Digital audio (decode-orc) | — | {x['ef3']} |",
                f"| EF5 | Subcode Q | — | {x['ef5']} |"]
    return out


def audio_report(name: str, r: dict) -> list:
    out = [f"## Audio and EFM: {r['title']}", "",
           f"Project `{r['project']}`; RF samples SHA-256 `{r['rf_samples_sha256']}`. ld-decode command: "
           f"`{r['ld_decode']}`. Frames: truth {r['video']['truth_frames']}, decoded "
           f"{r['video']['decoded_frames']}, paired {len(r['video']['pairs'])} (decoded frame 0 "
           f"is truth frame {r['frame_offset']}). Audio and EFM verdict: **{r['verdict']}**; "
           f"video verdict {r['video']['verdict']}.", ""]
    if "audio" in r:
        out += [f"### {r['title']}: analogue audio (ld-decode)", ""]
        out += ac.markdown(r["audio"]) + [""] + ac.response_table(r["audio"]) + [""]
    if "cx" in r:
        out += [f"### {r['title']}: CX", ""] + cx_markdown(r["cx"]) + [""]
    if "reference_audio" in r:
        out += [f"### {r['title']}: analogue audio (reference demodulator)", ""]
        out += ac.markdown(r["reference_audio"]) + [""]
    if "efm" in r:
        out += [f"### {r['title']}: EFM", ""] + ec.markdown(r["efm"]) + [""]
    if "audio_ab" in r:
        out += [f"### {r['title']}: audio and EFM against `{r['audio_ab']['against']}`", ""]
        out += audio_ab_markdown(r["audio_ab"]) + [""]
    if "dropouts" in r:
        out += [f"### {r['title']}: dropouts", ""] + audio_dropouts_markdown(r["dropouts"])
    if "ab" in r:
        label = "video" if "audio_ab" in r else "AV1"
        judged = "" if "audio_ab" not in r else " (reported; the run is judged on its audio and EFM)"
        if r["ab"].get("frames") == "untouched":
            judged = (" over the frames no dropout touches (with DO2 and DO4)"
                      if any(x["count"] for x in r["ab"]["rows"])
                      else " on DO2 and DO4 (a dropout touches every frame)")
        out += [f"### {r['title']}: video against `{r['ab']['against']}` ({label})", "",
                f"A/B verdict: **{r['ab']['verdict']}**{judged}.", "",
                ab_table(r["ab"]["rows"]), ""]
        if "ab_touched" in r:
            out += ["The frames a dropout touches (reported):", "",
                    ab_table(r["ab_touched"]), ""]
    out += [f"### {r['title']}: video", "", r["video_table"], ""]
    return out


def variant_project(v: Variant, rf_path: str, setup: Setup = NTSC) -> dict:
    project = baseline_project(v.baseline, setup.cutters)
    project["project"] = {"name": v.name, "description": v.title}
    for block, keys in v.blocks.items():
        project.setdefault(block, {}).update(keys)
    project["output"] = {"rf_path": rf_path}
    if v.allow:
        project["allow_out_of_tolerance"] = list(v.allow)
    return project


# The resolved project's playback_mechanics keys that set a timing error when
# non-zero: the eccentricity and every time-base component (S10 note).
TIME_BASE_KEYS = ("eccentricity_um", "us_pp", "us_pp_per_mm", "ns_rms", "speed_offset_ppm",
                  "speed_drift_ppm_per_s")


def has_time_base_error(resolved_text: str) -> bool:
    """Whether a resolved project sets eccentricity or a time-base error.

    The reference demodulator has no time-base correction, so it cannot
    align such a disc's frames; its A/B is not run for them.
    """
    inside = False
    for line in resolved_text.splitlines():
        if line and not line[0].isspace():
            inside = line.startswith("playback_mechanics:")
            continue
        key, _, value = line.strip().lstrip("- ").partition(":")
        if inside and key in TIME_BASE_KEYS and float(value) != 0.0:
            return True
    return False


# --- Dropouts (HLD open-points plan Phase 3) ---------------------------------------------------

# §11.1: the readout spot's first-zero diameter, 1.22·λ/NA (632.8 nm, NA
# 0.40), bounds the in-focus edge of a spot or scratch dropout. A defocused
# defect's edge is 1.374 footprint radii, the footprint 0.271812·z (S11
# note, "Disc defects").
SPOT_EDGE_M = 1.22 * 632.8e-9 / 0.40
DEFOCUSED_EDGE_PER_M = 1.374 * 0.271812
DEFOCUSED_DISTANCE_MM = (0.2, 1.2)  # the S9 default


def carrier_lost(blocks: dict) -> bool:
    """Whether every defect of a run removes the carrier whole: a modulation
    loss, or a reflectivity loss of depth 1 (DO2 is judged on such runs).
    The S9 defaults: spots at 10 per cm², no scratches or defocused defects,
    depth 0.75-1, modulation_share 0."""
    defects = blocks.get("disc_replicator", {}).get("defects", {})
    enabled = {"spots": defects.get("spots", {}).get("density_per_cm2", 10) > 0,
               "scratches": defects.get("scratches", {}).get("count_per_side", 0) > 0,
               "defocused": defects.get("defocused", {}).get("density_per_cm2", 0) > 0}
    for name, on in enabled.items():
        if not on:
            continue
        keys = defects.get(name, {})
        if not (keys.get("modulation_share", 0) == 1 or keys.get("depth") == [1, 1]
                or keys.get("depth") == [1.0, 1.0]):
            return False
    return any(enabled.values())


def truth_dropouts_path(rf: Path) -> Path:
    """The truth ld-creator writes beside the RF (S9 note, "The truth")."""
    return rf_stem(rf).with_name(rf_stem(rf).name + ".dropouts.meta")


def slowest_speed_m_s(cutter: dict, setup: Setup) -> float:
    if cutter["format"] == "clv":
        return cutter["linear_velocity_m_s"]
    rate = 25.0 if setup.name == "PAL" else 30000 / 1001
    return 2 * math.pi * cutter["start_radius_mm"] * 1e-3 * rate


def dropout_tolerance_s(blocks: dict, cutter: dict, setup: Setup, t1_ns: list) -> float:
    """Metrics, "Dropouts": the base tolerance, the defects' edge at the run's
    slowest speed, and the decode's worst 0H error (T1) against the truth,
    which is what the run's time-base error leaves after the decoder's
    line-locking."""
    defects = blocks.get("disc_replicator", {}).get("defects", {})
    v = slowest_speed_m_s(cutter, setup)
    edge = SPOT_EDGE_M / v
    defocused = defects.get("defocused", {})
    if defocused.get("density_per_cm2", 0) > 0:
        z = defocused.get("distance_mm", DEFOCUSED_DISTANCE_MM)[1] * 1e-3
        edge = max(edge, DEFOCUSED_EDGE_PER_M * z / v)
    t1 = max((abs(x) for x in t1_ns), default=0.0) * 1e-9
    return dropc.BASE_TOLERANCE_S + edge + t1


def dropout_scores(truth_rf: Path, decoded: Path, data: dict, reference_cvbs: Path | None,
                   reference_data: dict | None, blocks: dict, cutter: dict,
                   setup: Setup) -> dict:
    """DO1-DO4 for one decode of a run with defects."""
    truth_rows = dropc.read_runs(truth_dropouts_path(truth_rf))
    t1 = [x for _, x in data["values"].get("T1", [])]
    tolerance = dropout_tolerance_s(blocks, cutter, setup, t1)
    out = dropc.score_run(truth_rows, dropc.read_runs(Path(str(decoded) + ".dropouts.meta")),
                          data["pairs"], setup.name, tolerance, carrier_lost(blocks))
    if reference_cvbs is not None and reference_data is not None:
        reference_rows = dropc.read_runs(Path(str(reference_cvbs.with_suffix("")) +
                                              ".dropouts.meta"))
        out["reference_decoded_events"] = len(dropc.events(
            reference_rows, setup.name, dropc.frame_map_from_pairs(reference_data["pairs"]),
            gap=2))
        out["reference_per_frame"] = out["reference_decoded_events"] / max(
            len(reference_data["pairs"]), 1)
        out["control"] = dropc.line_control(
            cc.read_cvbs(reference_cvbs), cc.read_cvbs(decoded.with_suffix(".cvbs")),
            reference_data["pairs"], data["pairs"], truth_rows, setup.name)
    touched = dropc.touched_frames(truth_rows, setup.name)
    out["touched_labels"] = sorted({label for t, _, label, *_ in data["pairs"] if t in touched})
    return out


def rot_result(rf: Path, decoded: Path, data: dict, rot_rows: list, scores: dict,
               reference_cvbs: Path | None, reference_data: dict, reference_ab: dict | None,
               setup: Setup) -> dict:
    """R1 and R2 of a run with laser rot (metrics document, "Signal loss and
    artefacts"): the decode's dropouts away from the losses, inside and
    outside the rot spans, against the same disc without rot; and, when the
    reference has losses of its own, DO1-DO3 beside its."""
    tolerance = scores["tolerance_s"]
    truth_rows = dropc.read_runs(truth_dropouts_path(rf))
    decoded_rows = dropc.read_runs(Path(str(decoded) + ".dropouts.meta"))
    out = {"r1": dropc.rot_scores(truth_rows, rot_rows, decoded_rows, data["pairs"],
                                  setup.name, tolerance),
           "self_check": dropc.rot_self_check(rot_rows, setup.name), "without": None}
    if reference_cvbs is not None:
        reference_rows = dropc.read_runs(Path(str(reference_cvbs.with_suffix("")) +
                                              ".dropouts.meta"))
        reference_truth = (dropc.read_runs(truth_dropouts_path(rf_of_decode(reference_cvbs)))
                           if truth_dropouts_path(rf_of_decode(reference_cvbs)).exists()
                           else [])
        out["without"] = dropc.rot_scores(reference_truth, [], reference_rows,
                                          reference_data["pairs"], setup.name, tolerance)
    if reference_ab is not None and "dropouts" in reference_ab:
        keys = ("hits", "misses", "false_alarms", "false_alarms_per_frame")
        out["r2"] = {"with": {k: scores[k] for k in keys},
                     "without": {k: reference_ab["dropouts"][k] for k in keys}}
    return out


def rf_of_decode(decoded_cvbs: Path) -> Path:
    """The RF a `<run>[suffix]_decoded.cvbs` decodes, beside it."""
    name = decoded_cvbs.name.removesuffix(".cvbs").removesuffix("_decoded")
    for suffix, _, _ in PAL_DECODES:
        if suffix and name.endswith(suffix):
            name = name.removesuffix(suffix)
    return decoded_cvbs.with_name(name + RF_SUFFIX)


def option_rows(artefact_rows: list, option: list) -> list:
    """A2: for each measurement the artefact moves (A1), the change with the
    decoder's option, and whether it is smaller."""
    mine = {r["key"]: r for r in option}
    out = []
    for a in artefact_rows:
        if "worst" not in a or a["key"] not in mine or "worst" not in mine[a["key"]]:
            continue
        o = mine[a["key"]]
        out.append({"key": a["key"], "unit": a["unit"], "artefact_mean": a["mean"],
                    "artefact_worst": a["worst"], "option_mean": o["mean"],
                    "option_worst": o["worst"],
                    "smaller": abs(o["worst"]) <= abs(a["worst"])
                    and abs(o["mean"]) <= abs(a["mean"])})
    return out


def option_table(rows: list) -> str:
    out = ["| Metric | A1 mean / largest | With the option: mean / largest | Smaller |",
           "|---|---|---|---|"]
    out += [f"| {r['key']} | {r['artefact_mean']:+.3f} / {r['artefact_worst']:+.3f} | "
            f"{r['option_mean']:+.3f} / {r['option_worst']:+.3f} | "
            f"{'yes' if r['smaller'] else 'no'} |" for r in rows]
    return "\n".join(out)


def dropout_verdict(ab_rows: list, scores: dict) -> str:
    """A run with defects: the A/B over frames no dropout touches, DO2 and
    DO4 judged; the A/B over touched frames reported."""
    judged = [r["verdict"] for r in ab_rows if r["threshold"] is not None]
    parts = []
    if any(r["count"] for r in ab_rows):
        parts.append("refuted" if "refuted" in judged else "confirmed")
    if scores["do2"] in ("confirmed", "refuted"):
        parts.append(scores["do2"])
    if "control" in scores:
        parts.append(scores["control"]["verdict"])
    return ("refuted" if any(p != "confirmed" for p in parts) or not parts else "confirmed")


def dropout_markdown(scores: dict, ab_touched: list | None = None) -> list:
    out = dropc.markdown(scores)
    if "reference_per_frame" in scores:
        out += [f"The reference's decode marks {scores['reference_decoded_events']} dropouts "
                f"({scores['reference_per_frame']:.2f} per frame) on the same disc without "
                "defects.", ""]
    if "control" in scores:
        out += [dropc.control_markdown(scores["control"]), ""]
    if ab_touched:
        out += [f"Frames a dropout touches ({len(scores['touched_labels'])}), against the "
                "reference (reported):", "", ab_table(ab_touched), ""]
    return out


def ab_compare(base: dict, variant: dict, labels=None) -> list:
    """Per metric, the variant's change from its baseline over paired frames.

    Confirmed when every paired frame changes by no more than the metric's
    threshold; reported metrics give the mean change only. With `labels`,
    only the frames with those labels are compared.
    """
    rows = []
    thresholds = {m["key"]: m for m in base["metrics"]}

    def by_label(values):
        # A measurement can have several values per frame (one per line or
        # step), in the same order in every decode: pair them by occurrence.
        grouped = {}
        for label, x in values:
            grouped.setdefault(label, []).append(x)
        return grouped

    for key, values in variant["values"].items():
        before = by_label(base["values"].get(key, []))
        diffs = []
        for label, after in by_label(values).items():
            if label in before and (labels is None or label in labels):
                diffs += [a - b for a, b in zip(after, before[label])]
        info = thresholds[key]
        row = {"key": key, "unit": info["unit"], "threshold": info["threshold"],
               "count": len(diffs)}
        if diffs:
            arr = np.array(diffs)
            row.update(mean=float(arr.mean()), worst=float(arr[np.argmax(np.abs(arr))]))
            if info["threshold"] is not None:
                row["verdict"] = ("confirmed" if np.all(np.abs(arr) <= info["threshold"])
                                  else "refuted")
            else:
                row["verdict"] = "reported"
        else:
            row["verdict"] = "no data"
        rows.append(row)
    # A compared frame the comparator could not measure refutes the A/B.
    lost = [lab for lab, _ in variant.get("unmeasured", [])
            if labels is None or lab in labels]
    if lost:
        rows.append({"key": "unmeasured", "unit": "frames", "threshold": 0, "count": len(lost),
                     "mean": float(len(lost)), "worst": float(len(lost)), "verdict": "refuted"})
    return rows


def ab_table(rows: list) -> str:
    out = ["| Metric | Threshold | Mean change | Largest change | A/B verdict |",
           "|---|---|---|---|---|"]
    for r in rows:
        threshold = "reported" if r["threshold"] is None else f"±{r['threshold']:g} {r['unit']}"
        if "mean" in r:
            out.append(f"| {r['key']} | {threshold} | {r['mean']:+.3f} | {r['worst']:+.3f} "
                       f"| {r['verdict']} |")
        else:
            out.append(f"| {r['key']} | {threshold} | — | — | {r['verdict']} |")
    return "\n".join(out)


# --- Playback events (playback-events plan, Phase 2) -----------------------------------------

# Metrics document, "Playback events", "Test material". Every run plays this
# many fields forward from its start before its events, so that ld-decode
# has settled: it leaves out the first 2 frames of every NTSC baseline (4 on
# PAL), and its chroma DG servo makes its one change about 15 frames after
# its start (its log; the trial run of `still`).
LEAD_FIELDS = 40
# An unintended jump's place in its field (line 97 of NTSC field 1, 116 of PAL's).
SPLICE_AT_FIELDS = 0.37
# The random start's seed: the standard's number, so that it is not a tuned value.
PLAYBACK_SEEDS = {"NTSC": 60857, "PAL": 60856}
# The lead-in and lead-out programmes (playback-events plan Task 1.8): 10
# frames of lead-in, the programme (frames 10-69, a picture stop at 39 on
# CAV) and 10 frames of lead-out.
LEAD_IN_FRAMES, LAST_PROGRAMME_FRAME, PICTURE_STOP_FRAME = 10, 69, 39
PROGRAMME_START_MM = 55.0  # IEC 60857 and IEC 60856 §4.11
LEAD_PROGRAMMES = ("cav", "clv")

# Signal-loss plan, Phase 3 (metrics document, "Signal loss and
# artefacts", "Test material"). The disc of the loss-of-tracking runs: the
# readout sees the tracks the spot crosses (S10 note, "What the validator
# checks"), with playback_checks.py's pits.
TRACKING_BLOCKS = {"disc_replicator": {"pit_width_um": 0.8, "wall_angle_deg": 45},
                   "optical_readout": {"model": "linear", "adjacent_tracks": "recorded"}}
# A one-track crossing within the field blanking (S10 note: 20H + 1.5 µs =
# 1272.6 µs on NTSC, 25H + 12 µs = 1612 µs on PAL).
STILL_CROSSING_US = {"NTSC": 1200.0, "PAL": 1500.0}
# A scan's jump and its crossing by the captures' law, 1.278 ms + 59.5 µs
# per track (S10 note, "Crossing").
SCAN_TRACKS = 10
SCAN_CROSSING_US = 1278.0 + 59.5 * SCAN_TRACKS
OPEN_LOOP_MS = 45.0
# A player's start (S10 note, "Start-up"): the lowest speed the key allows,
# focus from beyond the 10 µm focus limit, the captures' fastest run-up
# (10th percentile, 1.8 s). The run starts at frame 3 of the lead-in, where
# the loop closes again (CAV: the spot holds its radius), and reads on to
# START_UP_END_FRAME, the frame after the programme's last.
START_UP = {"speed_fraction": 0.05, "focus_start_um": 30, "focus_rate_um_per_ms": 1,
            "run_up_ms": 1800}
START_UP_FRAME, START_UP_END_FRAME = 3, LAST_PROGRAMME_FRAME + 1


def field_period_s(setup: Setup) -> float:
    return 1001 / 60000 if setup.name == "NTSC" else 1 / 50


def frame_rate(setup: Setup) -> float:
    return 1 / (2 * field_period_s(setup))


def commanded(field_: int, tracks: int, repeat: int = 0, every: int = 2) -> dict:
    jump = {"kind": "commanded", "field": field_, "tracks": tracks}
    if repeat:
        jump.update(repeat=repeat, every_fields=every)
    return jump


def unintended(time_s: float, tracks: int, repeat: int = 0, every_s: float = 0.0) -> dict:
    jump = {"kind": "unintended", "time_s": time_s, "tracks": tracks}
    if repeat:
        jump.update(repeat=repeat, every_s=every_s)
    return jump


def revolution_s(cutter: dict, recording_s: float) -> float:
    """A revolution's period at a recording time: a frame on CAV; on CLV
    2πr/v, with r from the spiral's area, r² = r₀² + p·v·t/π."""
    if cutter["format"] == "cav":
        return math.nan  # the caller uses the frame period
    p, v = cutter["track_pitch_um"] * 1e-6, cutter["linear_velocity_m_s"]
    r = math.sqrt((cutter["start_radius_mm"] * 1e-3) ** 2 + p * v * recording_s / math.pi)
    return 2 * math.pi * r / v


def playback_block(mode: str, setup: Setup, cutter: dict | None = None) -> dict:
    """A mode of play as a D1 jump list (metrics document, "Playback events").

    Fields count from the playback's start; the events begin after
    LEAD_FIELDS of forward play, at frame 52 + 6 = 58 for most runs.
    """
    t_field = field_period_s(setup)
    splice_s = (LEAD_FIELDS + SPLICE_AT_FIELDS) * t_field
    first = LEAD_FIELDS + 2  # the first frame boundary after the lead
    lead_frames = LEAD_FIELDS // 2
    start = 58 - lead_frames  # the events begin on frame 58
    tail = 12  # fields of forward play after the events
    if mode == "still":
        return {"start_frame": start, "field_count": LEAD_FIELDS + 42 + tail,
                "jumps": [commanded(first, -1, 19)]}
    if mode == "step_forward":
        return {"start_frame": start, "field_count": LEAD_FIELDS + 40 + tail,
                "jumps": [commanded(first + 8 * k, -1, 2) for k in range(5)]}
    if mode == "step_back":
        return {"start_frame": start, "field_count": LEAD_FIELDS + 40 + tail,
                "jumps": [commanded(first + 8 * k, -1, 2) for k in range(5)]
                + [commanded(first + 6 + 8 * k, -2) for k in range(4)]}
    if mode == "slow_half":
        return {"start_frame": start, "field_count": LEAD_FIELDS + 40 + tail,
                "jumps": [commanded(first, -1, 9, 4)]}
    if mode == "fast_3":
        return {"start_frame": start, "field_count": LEAD_FIELDS + 20 + tail,
                "jumps": [commanded(LEAD_FIELDS, 2, 9)]}
    if mode == "reverse_1":
        return {"start_frame": 76 - lead_frames, "field_count": LEAD_FIELDS + 42 + tail,
                "jumps": [commanded(first, -2, 19)]}
    if mode == "picture_stop":
        # Forward to the picture stop frame, read from the end of the lead,
        # then still on it to the end.
        return {"start_frame": PICTURE_STOP_FRAME - lead_frames,
                "field_count": LEAD_FIELDS + 24, "jumps": [commanded(first, -1, 10)]}
    if mode in ("skip_forward", "skip_back"):
        return {"start_frame": start, "field_count": LEAD_FIELDS + 52,
                "jumps": [unintended(splice_s, 3 if mode == "skip_forward" else -3)]}
    if mode == "sticking":
        period = 2 * t_field
        if cutter is not None and cutter["format"] == "clv":
            period = revolution_s(cutter, start * 2 * t_field + splice_s)
        return {"start_frame": start, "field_count": LEAD_FIELDS + 52,
                "jumps": [unintended(splice_s, -1, 9, period)]}
    if mode == "random_start":
        rng = np.random.default_rng(PLAYBACK_SEEDS[setup.name])
        return {"start_frame": int(rng.integers(52, 61)), "start_field": int(rng.integers(1, 3)),
                "start_offset_us": round(float(rng.uniform(0, t_field * 1e6)), 3),
                "field_count": 64}
    if mode == "lead_in":
        return {"start_frame": 0, "field_count": 48}
    if mode == "lead_out":
        return {"start_frame": 56, "field_count": 48}
    if mode == "audio_skips":
        return {"start_frame": 128 - lead_frames, "field_count": LEAD_FIELDS + 60,
                "jumps": [unintended(splice_s, 3), commanded(LEAD_FIELDS + 20, -1, 2),
                          unintended((LEAD_FIELDS + 38 + SPLICE_AT_FIELDS) * t_field, -5)]}
    if mode == "audio_forward":
        return {"start_frame": 104, "field_count": 104}
    # Signal-loss plan, Phase 3.
    if mode == "crossing_still":
        jump = commanded(first, -1, 19)
        jump["crossing_us"] = STILL_CROSSING_US[setup.name]
        return {"start_frame": start, "field_count": LEAD_FIELDS + 42 + tail, "jumps": [jump]}
    if mode == "crossing_scan":
        jump = commanded(first, SCAN_TRACKS, 1, 8)
        jump["crossing_us"] = SCAN_CROSSING_US
        return {"start_frame": start, "field_count": LEAD_FIELDS + 16 + tail, "jumps": [jump]}
    if mode == "open_loop":
        return {"start_frame": start, "field_count": LEAD_FIELDS + 52,
                "open_loop": [{"time_s": splice_s, "duration_ms": OPEN_LOOP_MS}]}
    if mode == "start_up":
        settle_s = (abs(START_UP["focus_start_um"]) / START_UP["focus_rate_um_per_ms"]
                    + START_UP["run_up_ms"]) * 1e-3
        fields = math.ceil(settle_s / t_field - 1e-9) + 2 * (START_UP_END_FRAME - START_UP_FRAME)
        return {"start_frame": START_UP_FRAME, "field_count": fields,
                "start_up": dict(START_UP)}
    raise ValueError(f"no mode of play {mode}")


@dataclass(frozen=True)
class PlaybackRun:
    """One playback run: a mode of play on a disc and programme."""
    name: str
    title: str
    mode: str
    programme: str  # "round_trip", "lead_cav", "lead_clv", or an audio programme key
    disc: str  # "cav_inner" or "clv"
    reference: str  # the forward read whose decode J2 and J3 compare with
    analogue: bool = False
    efm: bool = False
    # Signal-loss plan, Phase 3: the disc carries TRACKING_BLOCKS.
    tracking: bool = False


def playback_runs(setup: Setup) -> dict:
    cav, clv = "CAV 55 mm", "CLV from 55 mm"
    runs = [PlaybackRun(m, f"{cav}, {title}", m, "round_trip", "cav_inner", "cav_inner")
            for m, title in (("still", "still frame"), ("step_forward", "step forward"),
                             ("step_back", "step back"), ("slow_half", "slow ×½"),
                             ("fast_3", "fast ×3"), ("reverse_1", "reverse ×1"),
                             ("random_start", "a start at a random angle"))]
    runs.append(PlaybackRun("picture_stop", f"{cav}, a picture stop", "picture_stop",
                            "lead_cav", "cav_inner", "lead_cav_forward"))
    for disc, prefix, where in (("cav_inner", "", cav), ("clv", "clv_", clv)):
        for m, title in (("skip_forward", "an unintended jump of 3 tracks"),
                         ("skip_back", "an unintended jump back 3 tracks"),
                         ("sticking", "sticking: back 1 track every revolution")):
            runs.append(PlaybackRun(prefix + m, f"{where}, {title}", m, "round_trip", disc,
                                    disc))
    for fmt, disc in (("cav", "cav_inner"), ("clv", "clv")):
        prefix = "" if fmt == "cav" else "clv_"
        where = cav if fmt == "cav" else clv
        runs += [PlaybackRun(f"lead_{fmt}_forward", f"{where}, lead-in, programme and lead-out "
                             "read forward (reference)", "", f"lead_{fmt}", disc, ""),
                 PlaybackRun(f"{prefix}lead_in", f"{where}, from the lead-in into the programme",
                             "lead_in", f"lead_{fmt}", disc, f"lead_{fmt}_forward"),
                 PlaybackRun(f"{prefix}lead_out", f"{where}, from the programme into the "
                             "lead-out", "lead_out", f"lead_{fmt}", disc, f"lead_{fmt}_forward")]
    # J5 and J6: the audio programme with jumps and a still frame. A PAL disc
    # carries analogue audio or EFM, never both (IEC 60856 Amendment 2 §13.4).
    audio = ((("audio", True, True),) if setup.name == "NTSC"
             else (("analogue", True, False), ("efm_audio", False, True)))
    for programme, analogue, efm in audio:
        runs += [PlaybackRun(f"{programme}_forward", f"{cav}, {programme} programme read "
                             "forward (reference)", "audio_forward", programme, "cav_inner", "",
                             analogue, efm),
                 PlaybackRun(f"{programme}_skips", f"{cav}, {programme} programme, jumps and "
                             "a still frame", "audio_skips", programme, "cav_inner",
                             f"{programme}_forward", analogue, efm)]
    return {r.name: r for r in runs}


def signal_loss_playback_runs(setup: Setup) -> dict:
    """The loss-of-tracking runs and their forward references (metrics
    document, "Signal loss and artefacts", "Test material")."""
    cav, clv = "CAV 55 mm, pits and neighbours", "CLV from 55 mm, pits and neighbours"
    still_us = STILL_CROSSING_US[setup.name]
    runs = [
        PlaybackRun("tracking_forward", f"{cav}, read forward (reference)", "", "round_trip",
                    "cav_inner", "", tracking=True),
        PlaybackRun("tracking_clv_forward", f"{clv}, read forward (reference)", "",
                    "round_trip", "clv", "", tracking=True),
        PlaybackRun("tracking_lead_forward", f"{cav}, lead-in, programme and lead-out read "
                    "forward (reference)", "", "lead_cav", "cav_inner", "", tracking=True),
        PlaybackRun("crossing_still", f"{cav}, still frame, each jump crossing one track in "
                    f"{still_us:g} µs", "crossing_still", "round_trip", "cav_inner",
                    "tracking_forward", tracking=True),
        PlaybackRun("crossing_scan", f"{cav}, two jumps of +{SCAN_TRACKS} tracks, each "
                    f"crossing in {SCAN_CROSSING_US:g} µs", "crossing_scan", "round_trip",
                    "cav_inner", "tracking_forward", tracking=True),
        PlaybackRun("open_loop", f"{cav}, the tracking loop open for {OPEN_LOOP_MS:g} ms",
                    "open_loop", "round_trip", "cav_inner", "tracking_forward", tracking=True),
        PlaybackRun("clv_open_loop", f"{clv}, the tracking loop open for {OPEN_LOOP_MS:g} ms",
                    "open_loop", "round_trip", "clv", "tracking_clv_forward", tracking=True),
        PlaybackRun("start_up", f"{cav}, a player's start into the lead-in: focus, a "
                    f"{START_UP['run_up_ms'] / 1000:g} s run-up from "
                    f"{START_UP['speed_fraction']:g} of speed", "start_up", "lead_cav",
                    "cav_inner", "tracking_lead_forward", tracking=True),
    ]
    return {r.name: r for r in runs}


# The measured spur sets, as keys (S12 note, "Spurs"; S13 note, "Spurs"):
# (frequency in Hz, level in dB).
SPURS_V4300D = ((8.4682e6, -36.5), (4.2341e6, -55.5), (4.9157e6, -61.5), (4.1459e6, -62.5),
                (4.0577e6, -63.0), (3.6166e6, -65.0), (3.8813e6, -66.0))
SPURS_V2600 = ((0.7000e6, -56.5), (0.8200e6, -59.5), (2.0454e6, -66.0))
CAPTURE_SPUR_HZ = 10.0e6
# The capture line's key: the most common set-up's, and CLD-V2600's.
CAPTURE_SPUR_DB = {"common": -55.5, "v2600": -69.5}
SIGNAL_LOSS_DEFAULT_DECODE = (("", (), ""),)


def spur_blocks(lines: tuple, capture_db: float) -> dict:
    return {"player_front_end": {"spurs": [{"frequency_hz": f, "level_db": db}
                                           for f, db in lines]},
            "rf_capture": {"spurs": [{"frequency_hz": CAPTURE_SPUR_HZ, "level_db": capture_db}]}}


def signal_loss_variants(setup: Setup) -> dict:
    """The rot and artefact A/B runs (metrics document, "Signal loss and
    artefacts", "Test material"), each decoded once (`decodes`)."""
    one = SIGNAL_LOSS_DEFAULT_DECODE
    subtract = (("", ("--V4300D_coherent_subtract",), ""),)
    echo = (("", ("--rf_echo_cancel",), ""),)

    def rot(**keys):
        return {"disc_replicator": {"defects": {**NO_SPOTS, "rot": dict(keys)}}}

    spots = next(v for v in setup.sweeps if v.name == "sweep_dropouts_145mm")
    with_spots = json.loads(json.dumps(spots.blocks))
    with_spots["disc_replicator"]["defects"]["rot"] = {}
    runs = [
        Variant("rot_55mm", "Laser rot (calibrated defaults), CAV 55 mm", "cav_inner", rot(),
                decodes=one),
        Variant("rot_145mm", "Laser rot (calibrated defaults), CAV 145 mm", "cav_outer", rot(),
                decodes=one),
        Variant("rot_145mm_patchy", "Laser rot at coverage 0.5, CAV 145 mm", "cav_outer",
                rot(coverage=0.5), decodes=one),
        Variant("rot_145mm_spots", f"Laser rot with spots at {DROPOUT_DENSITY} per cm², "
                "CAV 145 mm", "cav_outer", with_spots, reference="sweep_dropouts_145mm",
                decodes=one),
        Variant("spurs_v4300d", "LD-V4300D unit 1's spurs and the capture's 10 MHz line, "
                "CAV 55 mm", "cav_inner",
                spur_blocks(SPURS_V4300D, CAPTURE_SPUR_DB["common"]), decodes=one),
        Variant("spurs_v4300d_subtract", "LD-V4300D unit 1's spurs, ld-decode "
                "--V4300D_coherent_subtract", "cav_inner", {}, decodes=subtract,
                rf_from="spurs_v4300d", option_of="spurs_v4300d"),
        Variant("cav_inner_v4300d_subtract", "The ideal disc, ld-decode "
                "--V4300D_coherent_subtract", "cav_inner", {}, decodes=subtract,
                rf_from="cav_inner"),
        Variant("cav_inner_echo_cancel", "The ideal disc, ld-decode --rf_echo_cancel",
                "cav_inner", {}, decodes=echo, rf_from="cav_inner"),
    ]
    if setup.name == "NTSC":
        # The CLD-V2600 is an NTSC player (the captures').
        runs.insert(6, Variant("spurs_v2600", "CLD-V2600's spurs and the capture's 10 MHz "
                               "line, CAV 55 mm", "cav_inner",
                               spur_blocks(SPURS_V2600, CAPTURE_SPUR_DB["v2600"]),
                               decodes=one))
    return {v.name: v for v in runs}


def lead_programme(setup: Setup, fmt: str) -> str:
    return f"{setup.prefix}_{fmt}_lead_in_out"


def lead_cutter(setup: Setup, fmt: str) -> dict:
    """The disc of a lead-in and lead-out programme: its programme (frame
    LEAD_IN_FRAMES on) starts at 55 mm, so the run starts that far inside."""
    cutter = dict(setup.cutters["cav_inner" if fmt == "cav" else "clv"])
    p_mm = cutter["track_pitch_um"] / 1000
    lead_s = LEAD_IN_FRAMES / frame_rate(setup)
    if fmt == "cav":
        start = PROGRAMME_START_MM - LEAD_IN_FRAMES * p_mm
    else:
        v_mm = cutter["linear_velocity_m_s"] * 1000
        start = math.sqrt(PROGRAMME_START_MM ** 2 - p_mm * v_mm * lead_s / math.pi)
    # Rounded up, so that the programme starts at 55 mm or just outside.
    cutter["start_radius_mm"] = math.ceil(start * 1e5) / 1e5
    cutter.update(first_programme_frame=LEAD_IN_FRAMES,
                  last_programme_frame=LAST_PROGRAMME_FRAME)
    return cutter


def playback_truth_name(run: PlaybackRun, setup: Setup) -> str:
    if run.programme == "round_trip":
        return TRUTH.removesuffix(".cvbs")
    if run.programme.startswith("lead_"):
        return lead_programme(setup, run.programme.removeprefix("lead_"))
    return setup.programmes[run.programme]


def playback_project(run: PlaybackRun, rf_path: str, setup: Setup) -> dict:
    if run.programme == "round_trip":
        project = baseline_project(run.disc, setup.cutters)
    elif run.programme.startswith("lead_"):
        project = {"input": {"video_path": f"{{output}}/{playback_truth_name(run, setup)}.cvbs"},
                   "disc_cutter": lead_cutter(setup, run.programme.removeprefix("lead_")),
                   "allow_out_of_tolerance": ["disc_cutter.last_programme_frame"]}
    else:
        name = ("audio_efm" if setup.name == "NTSC" else run.programme) + f"_{run.disc}"
        project = audio_run_project(setup.audio_runs[name], rf_path, setup)
    project["project"] = {"name": run.name, "description": run.title}
    if run.tracking:
        for block, keys in TRACKING_BLOCKS.items():
            project.setdefault(block, {}).update(keys)
    if run.mode:
        cutter = project["disc_cutter"]
        project.setdefault("playback_mechanics", {})["playback"] = \
            playback_block(run.mode, setup, cutter)
    project["output"] = {"rf_path": rf_path}
    return project


def reference_demodulator_applies(project: dict) -> bool:
    """Whether every read starts on the RF's field periods from field 1: the
    reference demodulator decodes fixed periods of the RF."""
    playback = project.get("playback_mechanics", {}).get("playback", {})
    if playback.get("start_field", 1) != 1 or playback.get("start_offset_us", 0):
        return False
    if playback.get("start_up"):
        return False  # read at other speeds, so off the field periods
    return project["disc_cutter"]["format"] == "cav" or not (playback.get("jumps")
                                                             or playback.get("open_loop"))


def reference_scores(truth, playback: dict, reference_cvbs, setup: Setup) -> dict:
    """The reference demodulator's decode: RF frame k holds playback fields
    2k and 2k + 1; each whole read scored against the input truth on its own
    lines (reported)."""
    import playback_compare as pc
    lay = pc.layout_of(truth)
    measure = pc._measure(lay)
    table = pc._metric_tables(lay)
    field_samples = playback["field_period_s"] * playback["rf_sample_rate_hz"]
    for i, r in enumerate(playback["fields"]):
        if not r["whole"] or not r.get("on_track", True):
            continue
        period = int(math.floor(r["first_rf_sample"] / field_samples + 0.5))
        k, slot = divmod(period, 2)
        if k >= reference_cvbs.frame_count or slot + 1 != r["field"]:
            continue
        programme = pc.is_programme(lay, truth.frame(r["frame"]))
        one = pc.empty_like(table)
        try:
            measure(f"read {i}", truth.frame(r["frame"]), reference_cvbs.frame(k), one,
                    programme, lay.lines[r["field"] - 1])
        except (ArithmeticError, IndexError, ValueError):
            continue
        for key, m in one.items():
            table[key].values += m.values
    summaries = [m.summary() for m in table.values()]
    judged = [s["verdict"] for s in summaries if s["threshold"] is not None]
    verdict = ("no data" if not judged or "no data" in judged
               else "refuted" if "refuted" in judged else "confirmed")
    return {"metrics": summaries, "verdict": verdict}


def decode_start_s(result, playback: dict) -> float | None:
    """The playback time of the decode's first sample, from J1's first pair
    of a whole read: the decode's audio is synchronous to its frames."""
    t_field = playback["field_period_s"]
    rate = playback["rf_sample_rate_hz"]
    for r, f in result.alignment.get("pairs", []):
        read = playback["fields"][r]
        if read["whole"]:
            return read["first_rf_sample"] / rate - f * t_field
    return None


FIND_START_SAMPLE = re.compile(r"first decoded field sample (\d+)")
FIND_START_FRAME = re.compile(r"--start (\d+)")


def find_start(rf: Path, setup: Setup, log, reuse: bool) -> dict:
    """ld-find-start on a run's RF, with its defaults (J8). It exits 1 when it
    finds no start, which is a result, not a failure."""
    cache = rf_stem(rf).with_name(rf_stem(rf).name + ".find_start.txt")
    command = ["ld-find-start", setup.ld_decode_flag, rf.name]
    if not (reuse and cache.exists()):
        log.file.write(f"# {' '.join(command)}\n")
        done = subprocess.run(command, cwd=rf.parent, capture_output=True, text=True,
                              check=False)
        cache.write_text(done.stdout + done.stderr)
    text = cache.read_text()
    sample = FIND_START_SAMPLE.search(text)
    frame = FIND_START_FRAME.search(text)
    return {"command": " ".join(command), "output": text.strip(),
            "sample": int(sample.group(1)) if sample else None,
            "start": int(frame.group(1)) if frame else None}


def run_playback(run: PlaybackRun, out: Path, ld_creator: Path, args, log, setup: Setup,
                 decoded_of: dict) -> dict:
    """ld-creator, ld-decode and the playback comparator on one playback run."""
    import playback_compare as pc
    directory = out / "playback"
    directory.mkdir(exist_ok=True)
    rf = directory / f"{run.name}{RF_SUFFIX}"
    project_path = directory / f"{run.name}.yaml"
    project = playback_project(run, str(rf), setup)
    project_path.write_text(json.dumps(project, indent=2) + "\n")
    decoded = directory / f"{run.name}_decoded"
    ld_decode = ["ld-decode", setup.ld_decode_flag, *setup.baselines[run.disc].ld_decode_args,
                 rf.name, decoded.name]
    if run.programme.startswith("lead_"):
        # ld-decode stops at the first lead-out frame unless told otherwise
        # (its --help), and J4 judges the lead-out codes.
        ld_decode[1:1] = ["--ignoreleadout"]
    if not (args.reuse and decoded.with_suffix(".cvbs").exists()):
        command = [ld_creator, "--project", project_path, "--output-root", out]
        if args.threads:
            command += ["--threads", args.threads]
        log.run(command)
        log.run(ld_decode, cwd=directory)
    decoded_of[run.name] = decoded.with_suffix(".cvbs")
    result = {"title": run.title, "mode": run.mode, "disc": run.disc,
              "project": str(project_path.relative_to(out)), "ld_decode": " ".join(ld_decode),
              "rf_samples_sha256": samples_sha256(rf)}
    if not run.reference:
        result["verdict"] = "reference"
        return result
    stem = rf_stem(rf)
    playback = json.loads(stem.with_name(stem.name + ".playback.json").read_text())
    truth = cc.read_cvbs(out / f"{playback_truth_name(run, setup)}.cvbs")
    found = None
    if run.mode == "start_up":
        found = find_start(rf, setup, log, args.reuse)
        result["find_start"] = found
    comparison = pc.compare(truth, playback, cc.read_cvbs(decoded.with_suffix(".cvbs")),
                            cc.read_cvbs(decoded_of[run.reference]),
                            find_start_sample=found["sample"] if found else None)
    result.update(comparison.to_json())
    result["table"] = pc.markdown(comparison)
    result["reference_run"] = run.reference
    verdicts = [comparison.verdict()]
    if run.analogue:
        played = ac.read_wav(stem.with_name(stem.name + ".played.wav"))
        wav = ac.read_wav(Path(str(decoded) + "_audio_0.wav"))
        start = decode_start_s(comparison, playback)
        result["j5"] = (pc.audio_checks(played, wav, playback, start) if start is not None
                        else {"verdict": "no data"})
        verdicts.append(result["j5"]["verdict"])
    if run.efm:
        played_efm = stem.with_name(stem.name + ".played.efm")
        j6 = pc.efm_checks(ec.read_efm(played_efm), ec.read_efm(Path(str(decoded) + ".efm")),
                           playback, setup.name)
        j6["orc"] = pc.decode_orc_pcm(decoded.with_suffix(".cvbs"), played_efm, playback,
                                      directory, log, setup.name)
        result["j6"] = j6
        verdicts.append(j6["verdict"])
        if "verdict" in j6["orc"]:
            verdicts.append(j6["orc"]["verdict"])
    if not args.no_reference and reference_demodulator_applies(project):
        reference = directory / f"{run.name}_reference.cvbs"
        options = ["--playback-equaliser"]
        if setup.baselines[run.disc].has_mtf:
            options += ["--mtf", str(stem.with_name(stem.name + ".resolved.yaml"))]
        if not (args.reuse and reference.exists()):
            log.file.write(f"# reference_demod {rf.name} {' '.join(options)}\n")
            reference_decoder.decode_video(
                rf, out / f"{playback_truth_name(run, setup)}.cvbs", reference, options)
        result["reference"] = {"options": " ".join(options),
                               **reference_scores(truth, playback, cc.read_cvbs(reference),
                                                  setup)}
    result["verdict"] = ("refuted" if "refuted" in verdicts
                         else "no data" if "no data" in verdicts else "confirmed")
    return result


def playback_markdown(results: dict, check: dict | None) -> list:
    out = ["## Playback events", ""]
    if check is not None:
        out += [f"Comparator check (metrics document, \"Playback events\"; runs "
                f"{', '.join(check.get('runs', []))}): truth-built decode "
                f"{'exact' if check['built'] else 'NOT exact'}; a removed field "
                f"{'found' if check['removed'] else 'NOT found'}; a doubled field "
                f"{'found' if check['doubled'] else 'NOT found'}; swapped fields "
                f"{'found' if check['swapped'] else 'NOT found'}"
                + ("" if "doubled_in_disturbance" not in check else
                   "; a field doubled in a disturbance "
                   + ("in it, not invented" if check["doubled_in_disturbance"]
                      else "NOT placed in it"))
                + ".", ""]
    for name, r in results.items():
        out += [f"### {r['title']}", "",
                f"Run `{name}`, project `{r['project']}`; RF samples SHA-256 "
                f"`{r['rf_samples_sha256']}`. Verdict: **{r['verdict']}**.", ""]
        if "table" not in r:
            continue
        out += r["table"] + [""]
        if r["j1"]["missing"] or r["j1"]["invented"]:
            out += ["Missing: " + (", ".join(r["j1"]["missing"]) or "none") + ". Invented: "
                    + (", ".join(r["j1"]["invented"]) or "none") + ".", ""]
        bad = [s for part in ("j2", "j4") for s in r[part]["metrics"]
               if s["verdict"] == "refuted"]
        for s in bad:
            out.append(f"- {s['key']} ({s['description']}): {s['min']:+.3f} to {s['max']:+.3f} "
                       f"{s['unit']}, {s.get('frames_outside', '—')} fields outside "
                       f"±{s['threshold']:g}")
        if bad:
            out.append("")
        if "find_start" in r:
            out += [f"`{r['find_start']['command']}`: {r['find_start']['output']}", ""]
        j3 = [f"{x['kind']} {x['tracks']:+d} at sample {x['rf_sample']}: "
              + (f"{x['lines']} lines" if x["lines"] is not None else x["note"])
              + (f", placed {x['placement']}" if x.get("placement") else "")
              for x in r["j3"]]
        if j3:
            out += ["J3: " + "; ".join(j3) + ".", ""]
        if "j5" in r:
            rows = [c for s in r["j5"].get("segments", []) for c in s.get("channels", [])
                    if c.get("signal")]
            if rows:
                err = [c["error_db"] for c in rows]
                res = [c["residual_db"] for c in rows]
                out.append(f"J5: {len(rows)} segment channels, gain error {min(err):+.3f} to "
                           f"{max(err):+.3f} dB, residual {min(res):.1f} to {max(res):.1f} dB; "
                           f"verdict {r['j5']['verdict']}.")
            peaks = [p["peak_over_rms_db"] for s in r["j5"].get("splices", [])
                     for p in s["peaks"]]
            if peaks:
                out.append(f"At the splices, the residual's peak is {min(peaks):.1f} to "
                           f"{max(peaks):.1f} dB above the segment's residual rms.")
            out.append("")
        if "j6" in r:
            e = r["j6"]["ef2"]
            orc = r["j6"]["orc"]
            out += [f"J6: {sum(r['j6']['located'])} of {len(r['j6']['located'])} segments "
                    f"found in the decode; BLER {e['bler']:.2e} over {e['blocks']} blocks "
                    f"({e['erroneous']} erroneous; run-in {e['run_in_erroneous']} of "
                    f"{e['run_in_blocks']}, run-out {e['run_out_erroneous']}); EF1 "
                    f"{r['j6']['ef1'].get('error_rate')}; EF5 {r['j6']['ef5'].get('verdict')}; "
                    "decode-orc PCM "
                    + (orc.get("skipped") or f"{orc['differing']} of {orc['compared']} samples "
                       f"differ ({orc['left_out_sections']} sections left out): "
                       f"{orc['verdict']}") + ".", ""]
        if "reference" in r:
            ref = r["reference"]
            bad = [s["key"] for s in ref["metrics"]
                   if s["verdict"] in ("refuted", "no data") and s["threshold"] is not None]
            out += [f"Reference demodulator (`{ref['options'].replace(str(REPO) + '/', '')}`), "
                    f"every whole read against the truth: {ref['verdict']}"
                    + (f" ({', '.join(bad)})" if bad else "") + " (reported).", ""]
    return out


class Log:
    def __init__(self, path: Path):
        self.file = path.open("w")

    def run(self, command, cwd=None):
        command = [str(c) for c in command]
        self.file.write("$ " + " ".join(command) + "\n")
        self.file.flush()
        start = time.monotonic()
        subprocess.run(command, check=True, cwd=cwd, stdout=self.file,
                       stderr=subprocess.STDOUT)
        self.file.write(f"# {time.monotonic() - start:.1f} s\n")
        self.file.flush()


def capture(command) -> str:
    out = subprocess.run([str(c) for c in command], capture_output=True, text=True)
    text = (out.stdout or out.stderr).strip()
    return text.splitlines()[-1] if text else ""


def tool_versions(ld_creator: Path) -> dict:
    nodes = json.loads((REPO / "flake.lock").read_text())["nodes"]
    # Pins by this flake's own input names: node names are not input names
    # (decode-orc's own videosynth input holds the node "videosynth").
    lock = {name: nodes[node] for name, node in nodes["root"]["inputs"].items()}
    dirty = capture(["git", "-C", REPO, "status", "--porcelain"])
    return {
        "ld-creator commit": capture(["git", "-C", REPO, "rev-parse", "--short", "HEAD"])
        + ("-dirty" if dirty else ""),
        "ld-creator build": capture([ld_creator, "--version"]),
        "videosynth": capture(["videosynth", "--version"]),
        "videosynth flake pin": lock["videosynth"]["locked"]["rev"],
        "ld-decode": capture(["ld-decode", "--version"]),
        "ld-decode flake pin": lock["ld-decode"]["locked"]["rev"],
        # orc-cli has no --version; the pin names the build.
        "decode-orc flake pin": lock.get("decode-orc", {}).get("locked", {}).get("rev", "absent"),
        "orc-cli": "on PATH" if ec.orc_available() else "absent (EF3, EF4 skipped)",
    }


def self_check(truth: cc.CvbsFile, setup: Setup = NTSC) -> dict:
    """Plan Task 7.2: truth against itself passes; +2 IRE (PAL: +2 %) fails."""
    same = cc.compare(truth, truth)
    offset = cc.compare(truth, truth, offset_ire=setup.check_offset)
    out = {"truth_vs_truth": same.verdict(), "plus_2_ire": offset.verdict(),
           "ok": same.verdict() == "confirmed" and offset.verdict() == "refuted",
           "plus_2_ire_refuted": [s["key"] for s in offset.summaries()
                                  if s["verdict"] == "refuted"]}
    if setup is PAL:
        import cvbs_compare_pal
        # Four programme frames: one of each place in the 4-frame sequence.
        first = next(t for t, _, label in same.pairs if label.startswith("picture"))
        out["quantisation_floor"] = cvbs_compare_pal.quantisation_floor(
            truth, range(first, first + 4))
    return out


def report(versions, check, results, ab=None, audio=None, audio_check=None, setup: Setup = NTSC,
           titles=None, conformance=None) -> str:
    out = [f"# {setup.name} round trip results", "",
           f"Generated {datetime.datetime.now(datetime.timezone.utc):%Y-%m-%d %H:%M} UTC by "
           "`scripts/round_trip.py`.", "", "## Tools", "",
           "| Tool | Version |", "|------|---------|"]
    out += [f"| {k} | `{v}` |" for k, v in versions.items()]
    out += ["", "## Comparator check", "",
            f"- Truth against itself: **{check['truth_vs_truth']}**.",
            f"- Truth against truth + {setup.check_label}: **{check['plus_2_ire']}** "
            f"({', '.join(check['plus_2_ire_refuted'])}).", ""]
    if "quantisation_floor" in check:
        out += ["- The comparator's floor: the truth with a 0.1 % gain and a fraction of a code "
                "of offset, requantised to whole 10-bit codes as a decoder writes them, reads "
                + ", ".join(f"{k} {v:.3f}" for k, v in check["quantisation_floor"].items())
                + " (largest magnitude; units as in the tables). A result inside it is not "
                  "resolved.", ""]
    if conformance:
        import cvbs_compare_pal
        out += ["## Truth conformance", "",
                "The truth's IEC 60856 Figures 7-10 elements, on its first programme frame "
                "(pal-round-trip-metrics.md, \"Truth conformance\"): tolerances on the "
                "inserted signal, not decoder thresholds.", "",
                cvbs_compare_pal.conformance_markdown(conformance), ""]
    if audio_check:
        a, e = audio_check["audio"], audio_check["efm"]
        out += [f"- Audio: truth WAV against itself **{a['truth_vs_truth']}**; at +0.5 dB "
                f"**{a['plus_half_db']}**.",
                f"- EFM: truth BLER {e['truth_bler']:.0e} over {e['truth_blocks']} blocks; one "
                f"t-value in 10³ changed gives BLER {e['perturbed_bler']:.3f} and a t-value "
                f"error rate of {e['perturbed_error_rate']:.2e} (check "
                f"**{'passed' if e['ok'] else 'failed'}**).", ""]
    for name, r in results.items():
        title = (titles or {}).get(name) or setup.baselines[name].title
        out += [f"## {title}", "",
                f"ld-decode command: `{r['ld_decode']}`. Frames: truth {r['truth_frames']}, "
                f"decoded {r['decoded_frames']}, paired {len(r['pairs'])}. "
                f"Verdict: **{r['verdict']}**.", ""]
        out.append(r["table"])
        if r["discontinuities"]:
            out += ["", "Discontinuities:", ""]
            out += [f"- {n}" for n in r["discontinuities"]]
        out.append("")
        if "reference" in r:
            ref = r["reference"]
            standard = "IEC 60856" if setup.name == "PAL" else "IEC 60857"
            # The reference demodulator reads the baseline's RF, not ld-decode's options.
            base = setup.baselines[name].title if name in setup.baselines else title
            out += [f"### {base}: reference demodulator", "",
                    f"`reference-demod` ({standard} only) with "
                    f"`{ref['options'].replace(str(REPO) + '/', '')}`. Verdict: **{ref['verdict']}**.",
                    "", ref["table"], ""]
    for name, r in (ab or {}).items():
        out += [f"## A/B: {r['title']}", "",
                f"Against `{r['baseline']}`. Project `{r['project']}`; RF samples SHA-256 "
                f"`{r['rf_samples_sha256']}`. Frames paired {r['pairs']}. A/B verdict: "
                f"**{r['verdict']}** (absolute verdict {r['absolute_verdict']})"
                + ((", the A/B over the frames no dropout touches"
                    if any(x["count"] for x in r["rows"])
                    else "; a dropout touches every frame, so it is judged on DO2 and DO4")
                   if "dropouts" in r else "")
                + ".", "", r["table"], ""]
        if "ld_decode" in r and r.get("rot") is None and "dropouts" not in r:
            out += [f"ld-decode command: `{r['ld_decode']}`.", ""]
        if "dropouts" in r:
            out += [f"### A/B: {r['title']}: dropouts", ""]
            out += dropout_markdown(r["dropouts"], r["touched_rows"])
        if "rot" in r:
            rot = r["rot"]
            out += [f"### A/B: {r['title']}: laser rot", "",
                    "Judged by the A/B above; DO1-DO4, R1 and R2 reported (metrics, "
                    "\"Signal loss and artefacts\").", "",
                    dropc.rot_markdown(rot["r1"], rot["without"]), ""]
            if "r2" in rot:
                w, wo = rot["r2"]["with"], rot["r2"]["without"]
                out += [f"R2: with rot {w['hits']} hits, {w['misses']} misses, "
                        f"{w['false_alarms']} false alarms; without, {wo['hits']}, "
                        f"{wo['misses']} and {wo['false_alarms']} (reported).", ""]
        if "a2" in r:
            out += [f"### A/B: {r['title']}: A2", "",
                    f"Each measurement `{r['option_of']}` moves (A1), and its change with the "
                    "option (reported).", "", option_table(r["a2"]), ""]
        if "reference" in r:
            out += [f"### A/B: {r['title']}: reference demodulator", "",
                    "`reference-demod` with "
                    f"`{r['reference']['options'].replace(str(REPO) + '/', '')}`, against its "
                    f"own decode of `{r['baseline']}` (reported, not judged).", "",
                    r["reference"]["table"], ""]
    for name, r in (audio or {}).items():
        out += audio_report(name, r)
    return "\n".join(out)


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--standard", choices=("ntsc", "pal"), default="ntsc",
                        help="the video standard (PAL plan Phase 7; default ntsc)")
    parser.add_argument("--build-dir", default=REPO / "build", type=Path)
    parser.add_argument("--output-dir", type=Path,
                        help="where to write (default: <build-dir>/round_trip, PAL "
                             "<build-dir>/round_trip_pal)")
    parser.add_argument("--baselines", nargs="*", default=list(DEFAULT_BASELINES),
                        choices=sorted(BASELINES))
    parser.add_argument("--no-reference", action="store_true",
                        help="skip the reference IEC demodulator")
    parser.add_argument("--variants", nargs="*", choices=sorted({*VARIANTS, *PAL_VARIANTS}),
                        help="committed A/B projects to run (none named: all)")
    parser.add_argument("--sweep", nargs="*",
                        choices=sorted({v.name for v in (*SWEEPS, *PAL_SWEEPS)}),
                        help="generated sweep points to run (plan Tasks 8.5 and 9.4; PAL plan "
                             "Tasks 8.1 and 8.3 with --standard pal; none named: all)")
    parser.add_argument("--reuse", action="store_true",
                        help="keep an existing decode and its RF instead of rerunning "
                             "ld-creator and ld-decode (to rescore)")
    parser.add_argument("--threads", type=int, default=0,
                        help="ld-creator threads (0: its default); output does not depend on it")
    parser.add_argument("--audio", nargs="*", choices=sorted({*AUDIO_RUNS, *PAL_AUDIO_RUNS}),
                        help="audio and EFM discs to run (audio and EFM plan, Phases 6 and 7, "
                             "the cx_ runs being the CX round trip; PAL plan Task 7.3 with "
                             "--standard pal; none named: all of those); each one's A/B "
                             "reference is run too")

    def grouped(group):
        return sorted({n for runs in (AUDIO_RUNS, PAL_AUDIO_RUNS) for n, r in runs.items()
                       if r.group == group})

    parser.add_argument("--audio-impairments", nargs="*", choices=grouped("impairment"),
                        help="the disc impairments with audio and EFM (audio and EFM plan "
                             "Task 8.1; PAL plan Task 8.2; none named: all), each against the "
                             "same programme without it")
    parser.add_argument("--audio-tolerance", nargs="*", choices=grouped("tolerance"),
                        help="the audio and EFM tolerance sweep (audio and EFM plan "
                             "Task 8.2; PAL plan Task 8.3; none named: all), each edge "
                             "against the nominal settings")
    parser.add_argument("--audio-dropouts", nargs="*", choices=grouped("dropouts"),
                        help="the audio and EFM discs with dropouts at the captures' densities "
                             "(HLD open-points plan Task 3.2; none named: all), each against "
                             "the same disc without them")
    parser.add_argument("--playback", nargs="*",
                        choices=sorted({*playback_runs(NTSC), *playback_runs(PAL)}),
                        help="the playback-event runs (playback-events plan Task 2.2; none "
                             "named: all), each judged against its forward read by "
                             "J1-J6 (metrics document, \"Playback events\")")
    parser.add_argument("--signal-loss", nargs="*",
                        choices=sorted({n for st in (NTSC, PAL)
                                        for n in (*signal_loss_playback_runs(st),
                                                  *signal_loss_variants(st))}),
                        help="the signal-loss plan's Phase 3 runs (none named: all): loss of "
                             "tracking and a player's start (J1-J8), laser rot and spurs "
                             "(A/B, R1, R2, A1-A3; metrics document, \"Signal loss and "
                             "artefacts\")")
    args = parser.parse_args(argv)
    setup = PAL if args.standard == "pal" else NTSC
    runs_of_standard = setup.audio_runs
    sweeps = {v.name: v for v in setup.sweeps}
    unknown = [n for n in args.baselines if n not in setup.baselines]
    unknown += [n for names in (args.audio, args.audio_impairments, args.audio_tolerance,
                                args.audio_dropouts)
                for n in (names or []) if n not in runs_of_standard]
    unknown += [n for n in (args.variants or []) if n not in setup.variants]
    unknown += [n for n in (args.sweep or []) if n not in sweeps]
    loss_playback = signal_loss_playback_runs(setup)
    loss_variants = signal_loss_variants(setup)
    all_playback = {**playback_runs(setup), **loss_playback}
    unknown += [n for n in (args.playback or []) if n not in all_playback]
    unknown += [n for n in (args.signal_loss or [])
                if n not in loss_playback and n not in loss_variants]
    if unknown:
        parser.error(f"not a {setup.name} run: {', '.join(unknown)}")

    variants = []
    if args.variants is not None:
        variants += [setup.variants[n] for n in (args.variants or sorted(setup.variants))]
    if args.sweep is not None:
        variants += [v for v in setup.sweeps if not args.sweep or v.name in args.sweep]
    loss_names = (None if args.signal_loss is None
                  else args.signal_loss or [*loss_playback, *loss_variants])
    if loss_names is not None:
        variants += [loss_variants[n] for n in loss_names if n in loss_variants]
    # A run judged against another runs after it; a reference that was not
    # asked for is added.
    ordered = []

    def place(v):
        if v in ordered:
            return
        if v.reference:
            place(setup.variants.get(v.reference) or sweeps[v.reference])
        for before in (v.rf_from, v.option_of):
            if before in loss_variants:
                place(loss_variants[before])
        ordered.append(v)

    for v in variants:
        place(v)
    variants = ordered
    audio_runs = []

    def place_audio(run):
        if run in audio_runs:
            return
        if run.reference:
            place_audio(runs_of_standard[run.reference])
        audio_runs.append(run)

    for names, group in ((args.audio, ""), (args.audio_impairments, "impairment"),
                         (args.audio_tolerance, "tolerance"), (args.audio_dropouts, "dropouts")):
        if names is None:
            continue
        for name in names or [n for n, r in runs_of_standard.items() if r.group == group]:
            place_audio(runs_of_standard[name])
    baselines = list(args.baselines)
    for v in variants:
        if v.baseline not in baselines:
            baselines.append(v.baseline)
    # A playback run follows its reference, the forward read it is judged
    # against: a baseline, or a forward run of its programme.
    playback_list = []

    def place_playback(run):
        if run in playback_list:
            return
        if run.reference in all_playback:
            place_playback(all_playback[run.reference])
        elif run.reference and run.reference not in baselines:
            baselines.append(run.reference)
        playback_list.append(run)

    if args.playback is not None:
        for name in args.playback or list(playback_runs(setup)):
            place_playback(all_playback[name])
    for name in loss_names or []:
        if name in loss_playback:
            place_playback(loss_playback[name])

    build = args.build_dir.resolve()
    reference_decoder.set_build_dir(build)
    ld_creator = build / "ld-creator"
    out = (args.output_dir or build / ("round_trip_pal" if setup is PAL
                                       else "round_trip")).resolve()
    out.mkdir(parents=True, exist_ok=True)
    log = Log(out / "runs.log")
    try:
        versions = tool_versions(ld_creator)
        log.file.write(json.dumps(versions, indent=1) + "\n")
        log.run(["videosynth", "--project", setup.videosynth, "--output-root", out])
        truth = cc.read_cvbs(out / TRUTH)
        check = self_check(truth, setup)
        print(f"Comparator check: truth {check['truth_vs_truth']}, "
              f"+{setup.check_label} {check['plus_2_ire']}")
        if not check["ok"]:
            print("The comparator's own check failed", file=sys.stderr)
            return 2
        results, titles, conformance = {}, {}, None
        # Each run's RF and project, for a run that decodes another's RF.
        rf_of, project_of = {}, {}
        # Each run's decoded CVBS, for the dropout runs' line control.
        decoded_cvbs = {}
        # The reference demodulator's decode of each run, for its A/B.
        reference_data = {}
        for name in baselines:
            b = setup.baselines[name]
            command = [ld_creator, "--project", PROJECTS / f"{setup.prefix}_round_trip_{name}.yaml",
                       "--output-root", out]
            rf_of[name] = out / f"{name}{RF_SUFFIX}"
            project_of[name] = PROJECTS / f"{setup.prefix}_round_trip_{name}.yaml"
            if args.threads:
                command += ["--threads", args.threads]
            outputs = [out / f"{name}{suffix}_decoded.cvbs" for suffix, _, _ in setup.decodes]
            fresh = not (args.reuse and all(o.exists() for o in outputs))
            if fresh:
                log.run(command)
            for suffix, extra, label in setup.decodes:
                decoded = out / f"{name}{suffix}_decoded"
                ld_decode = ["ld-decode", setup.ld_decode_flag, *b.ld_decode_args, *extra,
                             f"{name}{RF_SUFFIX}", decoded.name]
                if fresh or not decoded.with_suffix(".cvbs").exists():
                    log.run(ld_decode, cwd=out)
                comparison = cc.compare(truth, cc.read_cvbs(decoded.with_suffix(".cvbs")))
                decoded_cvbs[name + suffix] = decoded.with_suffix(".cvbs")
                results[name + suffix] = {**comparison.to_json(),
                                          "ld_decode": " ".join(ld_decode),
                                          "table": cc.markdown_table(comparison)}
                titles[name + suffix] = b.title + (f", ld-decode {label}" if label else "")
                conformance = conformance or comparison.conformance
                print(f"{titles[name + suffix]}: {comparison.verdict()}")
            if not args.no_reference:
                reference = out / f"{name}_reference.cvbs"
                options = ["--playback-equaliser"]
                if b.has_mtf:
                    options += ["--mtf", str(out / f"{name}.resolved.yaml")]
                if not (args.reuse and reference.exists()):
                    log.file.write(f"# reference_demod {name}{RF_SUFFIX} {' '.join(options)}\n")
                    reference_decoder.decode_video(out / f"{name}{RF_SUFFIX}", out / TRUTH,
                                                   reference, options)
                ref = cc.compare(truth, cc.read_cvbs(reference))
                reference_data[name] = ref.to_json()
                results[name]["reference"] = {
                    "options": " ".join(options), "verdict": ref.verdict(),
                    "metrics": ref.summaries(), "table": cc.markdown_table(ref)}
                print(f"{b.title}, reference demodulator: {ref.verdict()}")
        ab = {}
        runs = {}
        sweep_dir = out / "sweep"
        sweep_dir.mkdir(exist_ok=True)
        for v in variants:
            committed = PROJECTS / f"{setup.prefix}_round_trip_{v.name}.yaml"
            if v.rf_from:
                # Signal-loss plan, Phase 3: another run's RF, decoded again.
                project, rf = project_of[v.rf_from], rf_of[v.rf_from]
            elif committed.exists():
                project = committed
                rf = out / f"{v.name}{RF_SUFFIX}"
            else:
                project = sweep_dir / f"{v.name}.yaml"
                rf = sweep_dir / f"{v.name}{RF_SUFFIX}"
                # JSON is a subset of YAML.
                project.write_text(json.dumps(variant_project(v, str(rf), setup), indent=2)
                                   + "\n")
            rf_of[v.name], project_of[v.name] = rf, project
            resolved = rf_stem(rf).with_name(rf_stem(rf).name + ".resolved.yaml")
            command = [ld_creator, "--project", project, "--output-root", out]
            if args.threads:
                command += ["--threads", args.threads]
            b = setup.baselines[v.baseline]
            decodes = v.decodes or setup.decodes
            # Each decode of the run is judged against the same decode of its
            # reference (PAL: ld-decode's defaults, and its servos off).
            fresh = not (args.reuse and all(
                (rf.parent / f"{v.name}{suffix}_decoded.cvbs").exists()
                for suffix, _, _ in decodes))
            if fresh and not v.rf_from:
                log.run(command)
            judged_against = v.reference or v.baseline
            sha = samples_sha256(rf)
            for suffix, extra, label in decodes:
                decoded = rf.parent / f"{v.name}{suffix}_decoded"
                ld_decode = ["ld-decode", setup.ld_decode_flag, *b.ld_decode_args, *extra,
                             rf.name, decoded.name]
                if fresh or not decoded.with_suffix(".cvbs").exists():
                    log.run(ld_decode, cwd=rf.parent)
                comparison = cc.compare(truth, cc.read_cvbs(decoded.with_suffix(".cvbs")))
                data = comparison.to_json()
                against = judged_against + suffix
                base_data = results.get(against) or runs[against]
                rows = ab_compare(base_data, data)
                runs[v.name + suffix] = data
                decoded_cvbs[v.name + suffix] = decoded.with_suffix(".cvbs")
                judged = [r["verdict"] for r in rows if r["threshold"] is not None]
                verdict = ("refuted" if ("refuted" in judged or "no data" in judged)
                           else "confirmed")
                extra_fields = {}
                if truth_dropouts_path(rf).exists():
                    # HLD open-points plan Task 3.2: the A/B is judged on the
                    # frames no dropout touches; DO1-DO4 (metrics, "Dropouts").
                    scores = dropout_scores(rf, decoded, data, decoded_cvbs.get(against),
                                            base_data, v.blocks, setup.cutters[v.baseline],
                                            setup)
                    touched = set(scores["touched_labels"])
                    untouched = {x[2] for x in data["pairs"]} - touched
                    rows = ab_compare(base_data, data, untouched)
                    touched_rows = ab_compare(base_data, data, touched)
                    verdict = dropout_verdict(rows, scores)
                    extra_fields = {"dropouts": scores, "touched_rows": touched_rows}
                    print(f"  dropouts: {scores['hits']} hits, {scores['misses']} misses, "
                          f"{scores['false_alarms']} false alarms; DO2 {scores['do2']}"
                          + (f"; DO4 {scores['control']['verdict']}" if "control" in scores
                             else ""))
                    rot_rows = dropc.read_spans(truth_dropouts_path(rf))
                    if rot_rows:
                        extra_fields["rot"] = rot_result(rf, decoded, data, rot_rows, scores,
                                                         decoded_cvbs.get(against), base_data,
                                                         ab.get(against), setup)
                        check_rot = extra_fields["rot"]["self_check"]
                        if not check_rot["ok"]:
                            print(f"The rot comparator's own check failed: {check_rot}",
                                  file=sys.stderr)
                            return 2
                        # Metrics, "Signal loss and artefacts": rot is judged
                        # by its A/B; DO1-DO4, R1 and R2 are reported.
                        judged = [r["verdict"] for r in rows if r["threshold"] is not None]
                        verdict = ("refuted" if ("refuted" in judged or "no data" in judged)
                                   else "confirmed")
                        print("  " + dropc.rot_markdown(extra_fields["rot"]["r1"],
                                                        extra_fields["rot"]["without"]))
                if v.option_of and (v.option_of + suffix) in ab:
                    extra_fields["a2"] = option_rows(ab[v.option_of + suffix]["rows"], rows)
                    extra_fields["option_of"] = v.option_of + suffix
                title = v.title + (f", ld-decode {label}" if label else "")
                ab[v.name + suffix] = {**extra_fields,
                    "title": title, "baseline": against,
                    "ld_decode": " ".join(str(x) for x in ld_decode),
                    "project": str(project.relative_to(REPO) if project.is_relative_to(REPO)
                                   else project.relative_to(out)),
                    "rf_samples_sha256": sha, "pairs": len(data["pairs"]),
                    "verdict": verdict, "absolute_verdict": data["verdict"],
                    "rows": rows, "table": ab_table(rows),
                    "absolute": data["metrics"]}
                print(f"A/B {title}: {verdict}")
            if (not args.no_reference and judged_against in reference_data and not v.rf_from
                    and not has_time_base_error(resolved.read_text())):
                # Reported, not judged: whether the RF itself carries the
                # change, read by a decoder from the standard alone with the
                # same options as its baseline.
                reference = rf.parent / f"{v.name}_reference.cvbs"
                options = ["--playback-equaliser"]
                if b.has_mtf:
                    options += ["--mtf", str(resolved)]
                if not (args.reuse and reference.exists()):
                    log.file.write(f"# reference_demod {rf.name} {' '.join(options)}\n")
                    reference_decoder.decode_video(rf, out / TRUTH, reference, options)
                ref = cc.compare(truth, cc.read_cvbs(reference)).to_json()
                reference_data[v.name] = ref
                ref_rows = ab_compare(reference_data[judged_against], ref)
                ab[v.name]["reference"] = {"options": " ".join(options), "rows": ref_rows,
                                           "table": ab_table(ref_rows)}
        audio, audio_check = {}, None
        if audio_runs:
            # Plan Task 5.1: the seeded media first, then both programmes.
            log.file.write(f"# audio_efm_test_media.py {out} {' '.join(setup.media_arguments)}\n")
            media.main(["audio_efm_test_media.py", str(out), *setup.media_arguments])
            programmes = {r.programme for r in audio_runs}
            for programme in sorted(programmes):
                log.run(["videosynth", "--project", setup.videosynth_projects[programme],
                         "--output-root", out])
            if {setup.check_wav, setup.check_efm} <= programmes:
                audio_check = audio_self_checks(out, setup)
                print(f"Audio and EFM comparator check: audio {audio_check['audio']['ok']}, "
                      f"EFM {audio_check['efm']['ok']}")
                if not (audio_check["audio"]["ok"] and audio_check["efm"]["ok"]):
                    print("The audio or EFM comparator's own check failed", file=sys.stderr)
                    return 2
            truths = {}
            for run in audio_runs:
                r = run_audio(run, out, ld_creator, args, log, truths, setup)
                if run.reference:
                    rows = ab_compare(audio[run.reference]["video"], r["video"])
                    judged = [x["verdict"] for x in rows if x["threshold"] is not None]
                    r["ab"] = {"against": run.reference, "rows": rows,
                               "verdict": "refuted" if ("refuted" in judged or "no data" in judged)
                               else "confirmed"}
                    if run.group:
                        # Plan Phase 8: judged on the audio and EFM A/B; the
                        # video A/B is reported (the video plan judges the
                        # impairments' effect on the video).
                        r["audio_ab"] = audio_ab(run, r, audio[run.reference], setup)
                        r["verdict"] = r["audio_ab"]["verdict"]
                    if run.group == "dropouts":
                        # HLD open-points plan Task 3.2: DO1-DO6, with DO2
                        # and DO4 judged as on the video runs.
                        r["dropouts"] = audio_dropouts(run, r, audio[run.reference], out,
                                                       setup)
                        d = r["dropouts"]["video"]
                        # The video A/B as on the video runs: judged on the
                        # frames no dropout touches, the rest reported.
                        touched = set(d["touched_labels"])
                        untouched = {x[2] for x in r["video"]["pairs"]} - touched
                        rows = ab_compare(audio[run.reference]["video"], r["video"], untouched)
                        r["ab_touched"] = ab_compare(audio[run.reference]["video"], r["video"],
                                                     touched)
                        video = dropout_verdict(rows, d)
                        r["ab"] = {"against": run.reference, "rows": rows,
                                   "frames": "untouched", "verdict": video}
                    r["verdict"] = audio_run_verdict(run.group, r["verdict"],
                                                     r["ab"]["verdict"])
                audio[run.name] = r
                print(f"{run.title}: {r['verdict']} (video {r['video']['verdict']}"
                      + (f", A/B {r['ab']['verdict']}" if "ab" in r else "") + ")")
        playback, playback_check = {}, None
        if playback_list:
            programmes = {r.programme for r in playback_list}
            for fmt in LEAD_PROGRAMMES:
                if f"lead_{fmt}" in programmes:
                    log.run(["videosynth", "--project",
                             REPO / "scripts" / "projects"
                             / f"{lead_programme(setup, fmt)}_videosynth.yaml",
                             "--output-root", out])
            audio_programmes = sorted(programmes - {"round_trip", "lead_cav", "lead_clv"})
            if audio_programmes:
                log.file.write(f"# audio_efm_test_media.py {out} "
                               f"{' '.join(setup.media_arguments)}\n")
                media.main(["audio_efm_test_media.py", str(out), *setup.media_arguments])
                for programme in audio_programmes:
                    log.run(["videosynth", "--project", setup.videosynth_projects[programme],
                             "--output-root", out])
            decoded_of = {n: p for n, p in decoded_cvbs.items() if n in setup.baselines}
            for run in playback_list:
                r = run_playback(run, out, ld_creator, args, log, setup, decoded_of)
                stem = rf_stem(out / "playback" / f"{run.name}{RF_SUFFIX}")
                truth_json = (json.loads(stem.with_name(stem.name + ".playback.json")
                                         .read_text()) if "pairs" in r else None)
                # The comparator's own check, on the first run judged and on
                # the first with disturbances (signal-loss plan, Phase 3).
                if truth_json is not None and (
                        playback_check is None or (truth_json.get("disturbances")
                                                   and "doubled_in_disturbance"
                                                   not in playback_check)):
                    import playback_compare as pc
                    check_now = pc.self_check(
                        cc.read_cvbs(out / f"{playback_truth_name(run, setup)}.cvbs"),
                        truth_json)
                    print(f"Playback comparator check ({run.name}): {check_now}")
                    if not check_now["ok"]:
                        print("The playback comparator's own check failed", file=sys.stderr)
                        return 2
                    playback_check = {**(playback_check or {}), **check_now,
                                      "runs": (playback_check or {}).get("runs", [])
                                      + [run.name]}
                playback[run.name] = r
                print(f"{run.title}: {r['verdict']}")
    except (subprocess.CalledProcessError, OSError, ValueError) as error:
        print(f"Round trip failed: {error}", file=sys.stderr)
        return 2
    finally:
        log.file.close()

    text = report(versions, check, results, ab, audio, audio_check, setup, titles, conformance)
    if playback:
        text += "\n" + "\n".join(playback_markdown(playback, playback_check))
    (out / "results.md").write_text(text)
    (out / "results.json").write_text(json.dumps(
        {"versions": versions, "self_check": check,
         "baselines": {k: {x: (y if x != "reference" else
                               {p: q for p, q in y.items() if p != "table"})
                           for x, y in v.items() if x != "table"}
                       for k, v in results.items()},
         "ab": {k: {x: y for x, y in v.items() if x != "table"} for k, v in ab.items()},
         "audio_self_check": audio_check,
         "audio": {k: {x: y for x, y in v.items() if x != "video_table"}
                   for k, v in audio.items()},
         "playback_check": playback_check,
         "playback": {k: {x: y for x, y in v.items() if x != "table"}
                      for k, v in playback.items()}},
        indent=1, default=float))
    print(f"Results: {out / 'results.md'}")
    confirmed = all(r["verdict"] == "confirmed" for r in results.values())
    confirmed &= all(r["verdict"] == "confirmed" for r in ab.values())
    # An audio or EFM run is judged on its audio, EFM and AV1 verdicts; the
    # video-only references are judged through the A/B alone.
    confirmed &= all(r["verdict"] == "confirmed" for r in audio.values())
    confirmed &= all(r["verdict"] in ("confirmed", "reference") for r in playback.values())
    return 0 if confirmed else 1


if __name__ == "__main__":
    sys.exit(main())
