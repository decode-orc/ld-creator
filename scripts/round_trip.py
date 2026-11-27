# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""NTSC round trip: videosynth → ld-creator → ld-decode → comparator.

Plan Tasks 7.2, 7.4, 8.5 and 9.4. Runs the committed projects in
tests/functional/projects/ into the build tree only, decodes each RF with
the pinned ld-decode, and compares the result with the videosynth truth by
docs-tech/user/ntsc-round-trip-metrics.md (scripts/cvbs_compare.py). Each
RF is also decoded by scripts/reference_demod.py, a demodulator written from
IEC 60857 alone, to show whether the RF itself carries the right signal.

    nix develop "git+file://$PWD" --command python3 -E scripts/round_trip.py

A/B runs (plan Phases 8 and 9): `--variants` runs the committed impairment
projects and `--sweep` the sweep points generated from SWEEPS into
<output>/sweep/ (each with its resolved project). Each is compared with
its baseline frame by frame: an A/B difference is confirmed when every
paired frame's change is within the metric's threshold. The baselines they
need are run too.

Exit status: 0 when every judged prediction is confirmed, 1 when one is
refuted, 2 when a tool fails or the comparator's own check fails.
"""

from __future__ import annotations

import argparse
import datetime
import json
import subprocess
import sys
import time
from dataclasses import dataclass
from pathlib import Path

import numpy as np

import cvbs_compare as cc
import reference_demod as rd

REPO = Path(__file__).resolve().parent.parent
PROJECTS = REPO / "tests" / "functional" / "projects"
VIDEOSYNTH_PROJECT = PROJECTS / "ntsc_round_trip_videosynth.yaml"
TRUTH = "round_trip.cvbs"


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


def _tag(value: float) -> str:
    """A sweep value in a file name, without '.' (which would read as a suffix)."""
    return f"{value:g}".replace(".", "p").replace("-", "m")


# Plan Task 8.5: each effect swept to its IEC limit. Points are generated
# as projects into <output>/sweep/.
SWEEPS = [
    *(Variant(f"sweep_eccentricity_{_tag(e)}", f"Eccentricity {e:g} µm, CAV 55 mm", "cav_inner",
              {"playback_mechanics": {"eccentricity_um": e}}) for e in (10, 25, 40)),
    Variant("sweep_eccentricity_145mm", "Eccentricity 54.6 µm, CAV 145 mm (§4.19.1 limit)",
            "cav_outer", {"playback_mechanics": {"eccentricity_um": 54.6}}),
    Variant("sweep_time_base_30hz", "Time-base error 9.9 µs p-p at 30 Hz, CAV 55 mm",
            "cav_inner", {"playback_mechanics": {"time_base_error_us_pp": 9.9}}),
    Variant("sweep_time_base_120hz", "Time-base error 0.62 µs p-p at 120 Hz, CAV 55 mm",
            "cav_inner", {"playback_mechanics": {"time_base_error_us_pp": 0.62,
                                                 "time_base_error_hz": 120}}),
    *(Variant(f"sweep_exposure_threshold_{_tag(t)}", f"Exposure threshold {t:g}, CAV 55 mm",
              "cav_inner", {"disc_cutter": {"exposure_model": "gaussian_spot",
                                            "exposure_threshold": t}})
      for t in (0.4, 0.45, 0.55, 0.6)),
    *(Variant(f"sweep_cutting_spot_{_tag(w)}", f"Cutting spot {w:g} µm FWHM, CAV 55 mm",
              "cav_inner", {"disc_cutter": {"exposure_model": "gaussian_spot",
                                            "cutting_spot_fwhm_um": w}})
      for w in (0.3, 0.8)),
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


def baseline_project(name: str) -> dict:
    """The committed baseline's blocks, as the variants extend them."""
    cutters = {
        "cav_inner": {"format": "cav", "start_radius_mm": 55.0, "track_pitch_um": 1.6667},
        "cav_outer": {"format": "cav", "start_radius_mm": 144.83, "track_pitch_um": 1.6667},
        "clv": {"format": "clv", "start_radius_mm": 55.0, "track_pitch_um": 1.6667,
                "linear_velocity_m_s": 10.1},
    }
    return {"input": {"video_path": "{output}/" + TRUTH}, "disc_cutter": dict(cutters[name])}


def variant_project(v: Variant, rf_path: str) -> dict:
    project = baseline_project(v.baseline)
    project["project"] = {"name": v.name, "description": v.title}
    for block, keys in v.blocks.items():
        project.setdefault(block, {}).update(keys)
    project["output"] = {"rf_path": rf_path}
    if v.allow:
        project["allow_out_of_tolerance"] = list(v.allow)
    return project


def ab_compare(base: dict, variant: dict) -> list:
    """Per metric, the variant's change from its baseline over paired frames.

    Confirmed when every paired frame changes by no more than the metric's
    threshold; reported metrics give the mean change only.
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
            if label in before:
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
    lock = json.loads((REPO / "flake.lock").read_text())["nodes"]
    dirty = capture(["git", "-C", REPO, "status", "--porcelain"])
    return {
        "ld-creator commit": capture(["git", "-C", REPO, "rev-parse", "--short", "HEAD"])
        + ("-dirty" if dirty else ""),
        "ld-creator build": capture([ld_creator, "--version"]),
        "videosynth": capture(["videosynth", "--version"]),
        "videosynth flake pin": lock["videosynth"]["locked"]["rev"],
        "ld-decode": capture(["ld-decode", "--version"]),
        "ld-decode flake pin": lock["ld-decode"]["locked"]["rev"],
    }


def self_check(truth: cc.CvbsFile) -> dict:
    """Plan Task 7.2: truth against itself passes; +2 IRE fails."""
    same = cc.compare(truth, truth)
    offset = cc.compare(truth, truth, offset_ire=2.0)
    return {"truth_vs_truth": same.verdict(), "plus_2_ire": offset.verdict(),
            "ok": same.verdict() == "confirmed" and offset.verdict() == "refuted",
            "plus_2_ire_refuted": [s["key"] for s in offset.summaries()
                                   if s["verdict"] == "refuted"]}


def report(versions, check, results, ab=None) -> str:
    out = ["# NTSC round trip results", "",
           f"Generated {datetime.datetime.now(datetime.timezone.utc):%Y-%m-%d %H:%M} UTC by "
           "`scripts/round_trip.py`.", "", "## Tools", "",
           "| Tool | Version |", "|------|---------|"]
    out += [f"| {k} | `{v}` |" for k, v in versions.items()]
    out += ["", "## Comparator check", "",
            f"- Truth against itself: **{check['truth_vs_truth']}**.",
            f"- Truth against truth + 2 IRE: **{check['plus_2_ire']}** "
            f"({', '.join(check['plus_2_ire_refuted'])}).", ""]
    for name, r in results.items():
        b = BASELINES[name]
        out += [f"## {b.title}", "",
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
            out += [f"### {b.title}: reference demodulator", "",
                    "`scripts/reference_demod.py` (IEC 60857 only) with "
                    f"`{ref['options'].replace(str(REPO) + '/', '')}`. Verdict: **{ref['verdict']}**.",
                    "", ref["table"], ""]
    for name, r in (ab or {}).items():
        out += [f"## A/B: {r['title']}", "",
                f"Against `{r['baseline']}`. Project `{r['project']}`; RF SHA-256 "
                f"`{r['rf_sha256']}`. Frames paired {r['pairs']}. A/B verdict: "
                f"**{r['verdict']}** (absolute verdict {r['absolute_verdict']}).", "",
                r["table"], ""]
    return "\n".join(out)


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--build-dir", default=REPO / "build", type=Path)
    parser.add_argument("--output-dir", type=Path,
                        help="where to write (default: <build-dir>/round_trip)")
    parser.add_argument("--baselines", nargs="*", default=list(DEFAULT_BASELINES),
                        choices=sorted(BASELINES))
    parser.add_argument("--no-reference", action="store_true",
                        help="skip the reference IEC demodulator")
    parser.add_argument("--variants", nargs="*", choices=sorted(VARIANTS),
                        help="committed A/B projects to run (none named: all)")
    parser.add_argument("--sweep", nargs="*", choices=[v.name for v in SWEEPS],
                        help="generated sweep points to run (plan Tasks 8.5 and 9.4; "
                             "none named: all)")
    parser.add_argument("--reuse", action="store_true",
                        help="keep an existing decode and its RF instead of rerunning "
                             "ld-creator and ld-decode (to rescore)")
    parser.add_argument("--threads", type=int, default=0,
                        help="ld-creator threads (0: its default); output does not depend on it")
    args = parser.parse_args(argv)

    variants = []
    if args.variants is not None:
        variants += [VARIANTS[n] for n in (args.variants or sorted(VARIANTS))]
    if args.sweep is not None:
        variants += [v for v in SWEEPS if not args.sweep or v.name in args.sweep]
    # A run judged against another runs after it; a reference that was not
    # asked for is added.
    ordered = []

    def place(v):
        if v in ordered:
            return
        if v.reference:
            place(VARIANTS.get(v.reference) or
                  next(x for x in SWEEPS if x.name == v.reference))
        ordered.append(v)

    for v in variants:
        place(v)
    variants = ordered
    baselines = list(args.baselines)
    for v in variants:
        if v.baseline not in baselines:
            baselines.append(v.baseline)

    build = args.build_dir.resolve()
    ld_creator = build / "ld-creator"
    out = (args.output_dir or build / "round_trip").resolve()
    out.mkdir(parents=True, exist_ok=True)
    log = Log(out / "runs.log")
    try:
        versions = tool_versions(ld_creator)
        log.file.write(json.dumps(versions, indent=1) + "\n")
        log.run(["videosynth", "--project", VIDEOSYNTH_PROJECT, "--output-root", out])
        truth = cc.read_cvbs(out / TRUTH)
        check = self_check(truth)
        print(f"Comparator check: truth {check['truth_vs_truth']}, "
              f"+2 IRE {check['plus_2_ire']}")
        if not check["ok"]:
            print("The comparator's own check failed", file=sys.stderr)
            return 2
        results = {}
        for name in baselines:
            b = BASELINES[name]
            command = [ld_creator, "--project", PROJECTS / f"ntsc_round_trip_{name}.yaml",
                       "--output-root", out]
            if args.threads:
                command += ["--threads", args.threads]
            decoded = out / f"{name}_decoded"
            ld_decode = ["ld-decode", "--NTSC", *b.ld_decode_args, f"{name}.s16", decoded.name]
            if not (args.reuse and decoded.with_suffix(".cvbs").exists()):
                log.run(command)
                log.run(ld_decode, cwd=out)
            comparison = cc.compare(truth, cc.read_cvbs(decoded.with_suffix(".cvbs")))
            results[name] = {**comparison.to_json(), "ld_decode": " ".join(ld_decode),
                             "table": cc.markdown_table(comparison)}
            print(f"{b.title}: {comparison.verdict()}")
            if not args.no_reference:
                reference = out / f"{name}_reference.cvbs"
                options = ["--playback-equaliser"]
                if b.has_mtf:
                    options += ["--mtf", str(out / f"{name}.resolved.yaml")]
                log.file.write(f"# reference_demod {name}.s16 {' '.join(options)}\n")
                rd.main([str(out / f"{name}.s16"), str(out / TRUTH), str(reference), *options])
                ref = cc.compare(truth, cc.read_cvbs(reference))
                results[name]["reference"] = {
                    "options": " ".join(options), "verdict": ref.verdict(),
                    "metrics": ref.summaries(), "table": cc.markdown_table(ref)}
                print(f"{b.title}, reference demodulator: {ref.verdict()}")
        ab = {}
        runs = {}
        sweep_dir = out / "sweep"
        sweep_dir.mkdir(exist_ok=True)
        for v in variants:
            committed = PROJECTS / f"ntsc_round_trip_{v.name}.yaml"
            if committed.exists():
                project = committed
                rf = out / f"{v.name}.s16"
            else:
                project = sweep_dir / f"{v.name}.yaml"
                rf = sweep_dir / f"{v.name}.s16"
                # JSON is a subset of YAML.
                project.write_text(json.dumps(variant_project(v, str(rf)), indent=2) + "\n")
            command = [ld_creator, "--project", project, "--output-root", out]
            if args.threads:
                command += ["--threads", args.threads]
            decoded = rf.parent / f"{v.name}_decoded"
            ld_decode = ["ld-decode", "--NTSC", *BASELINES[v.baseline].ld_decode_args,
                         rf.name, decoded.name]
            if not (args.reuse and decoded.with_suffix(".cvbs").exists()):
                log.run(command)
                log.run(ld_decode, cwd=rf.parent)
            comparison = cc.compare(truth, cc.read_cvbs(decoded.with_suffix(".cvbs")))
            data = comparison.to_json()
            judged_against = v.reference or v.baseline
            rows = ab_compare(results.get(judged_against) or runs[judged_against], data)
            runs[v.name] = data
            judged = [r["verdict"] for r in rows if r["threshold"] is not None]
            verdict = "refuted" if ("refuted" in judged or "no data" in judged) else "confirmed"
            resolved = rf.parent / (rf.stem + ".resolved.yaml")
            sha = next((line.split('"')[1] for line in resolved.read_text().splitlines()
                        if line.strip().startswith("rf_sha256")), "")
            ab[v.name] = {"title": v.title, "baseline": judged_against,
                          "project": str(project.relative_to(REPO) if project.is_relative_to(REPO)
                                         else project.relative_to(out)),
                          "rf_sha256": sha, "pairs": len(data["pairs"]),
                          "verdict": verdict, "absolute_verdict": data["verdict"],
                          "rows": rows, "table": ab_table(rows),
                          "absolute": data["metrics"]}
            print(f"A/B {v.title}: {verdict}")
    except (subprocess.CalledProcessError, OSError, ValueError) as error:
        print(f"Round trip failed: {error}", file=sys.stderr)
        return 2
    finally:
        log.file.close()

    (out / "results.json").write_text(json.dumps(
        {"versions": versions, "self_check": check,
         "baselines": {k: {x: (y if x != "reference" else
                               {p: q for p, q in y.items() if p != "table"})
                           for x, y in v.items() if x != "table"}
                       for k, v in results.items()},
         "ab": {k: {x: y for x, y in v.items() if x != "table"} for k, v in ab.items()}},
        indent=1))
    (out / "results.md").write_text(report(versions, check, results, ab))
    print(f"Results: {out / 'results.md'}")
    confirmed = all(r["verdict"] == "confirmed" for r in results.values())
    confirmed &= all(r["verdict"] == "confirmed" for r in ab.values())
    return 0 if confirmed else 1


if __name__ == "__main__":
    sys.exit(main())
