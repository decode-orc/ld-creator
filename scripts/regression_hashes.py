# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Regression hashes: SHA-256 of every committed project's output, per standard.

A change that is meant to leave a standard's output alone must leave it
byte-identical: the same RF, taps and resolved project for every committed
project of that standard. This script records those hashes once, on the
unchanged tree, and checks them after each change:

    nix develop "git+file://$PWD" --command python3 -E -B scripts/regression_hashes.py record
    nix develop "git+file://$PWD" --command python3 -E -B scripts/regression_hashes.py check
    nix develop "git+file://$PWD" --command python3 -E -B scripts/regression_hashes.py --standard pal record
    nix develop "git+file://$PWD" --command python3 -E -B scripts/regression_hashes.py --standard pal check

`--standard` is `ntsc` (the default) or `pal`; each standard has its own
work root and record, <build>/ntsc_hashes/ and <build>/pal_hashes/.

Projects: every ld-creator project of the standard in
tests/functional/projects/, scripts/projects/ (and its subdirectories) and
docs-tech/user/disc-model/examples/. Each one's input is made by the
committed videosynth project of the same standard whose output.video_path
has the same file name, run once into <root>/inputs/<input>/. An input
is kept for later runs until `videosynth --version` changes, when it is
made again.

Two inputs are written by no videosynth project, and a programme stands in
for each, linked under the input's name:

- the NTSC example projects read {output}/ntsc_cav.cvbs: the audio and EFM
  round-trip programme (ntsc_audio_efm_round_trip_videosynth), so
  all-keys.yaml has its audio pair and EFM;
- ideal-pal-cav.yaml reads {output}/pal_cav.cvbs: the three frames of PAL
  bars (pal_bars_videosynth), as it is video only.

A videosynth project's standard is its `video_standard_preset`. An
ld-creator project is PAL if it is named pal_*, reads an input named pal_*,
or reads a file that only a PAL programme writes; otherwise it is NTSC. The
PAL round-trip programmes write the same file names as NTSC's
(round_trip.cvbs, efm_data_round_trip.cvbs, cx_round_trip.cvbs); a project
reading one of those is NTSC unless it is named pal_*.

Each project is run twice:

- as committed if it is one of FULL_LENGTH_PROJECTS, and otherwise limited
  to its first SHORT_RUN_FRAMES frames, hashing its RF and its resolved
  project;
- as a tap run: the same project limited to two frames, with a tap on every
  stage the run has (as ld-creator's validator lists them) for its second
  frame, hashing the RF, the resolved project and every tap file.

An RF (`.ddd.flac` or `.s16`) is hashed on its decoded samples, as the
bytes of the same samples written as `.s16`: a `.ddd.flac`'s bytes depend
on the FLAC encoder and on the build named in its ENCODER comment, its
samples do not. The resolved project's `ld_creator_version` line is the
build's version string, which changes with every commit, and its
`rf_sha256` line is the hash of the `.ddd.flac`'s bytes, so both are
removed before hashing; its `rf_samples_sha256` line stays.
The record also keeps each resolved project's text. `check` compares
resolved projects as text, with the work root of their absolute paths
normalised, and shows any difference line by line.
`check --ignore-video-standard` drops the resolved project's
`video_standard` line before comparing, for a record made before that line
existed.

`check` exits 0 when every hash matches, 1 when one differs, 2 when a tool
fails or no record exists. `--only` limits either mode to projects whose
name contains a given string; `check --only` compares just those.

An ld-creator run shares S8's crossings and S11–S13's sums over its
threads, but its single-threaded stages keep it to about six busy cores
(HLD §3.6), so `--jobs N` runs N projects at once (default: the cores / 6). The inputs
are made first, one at a time; each project then logs to <root>/logs/<project>.log. No two projects write
the same file: each has its own RF name and tap directory within its
input's directory. Cap the memory of a parallel run (AGENTS.md §5), for
example with `systemd-run --user --scope -p MemoryMax=16G`.
"""

from __future__ import annotations

import argparse
import concurrent.futures
import difflib
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

import numpy as np

import rf_analysis as ra

REPO = Path(__file__).resolve().parent.parent
PROJECT_DIRS = [
    REPO / "tests" / "functional" / "projects",
    REPO / "scripts" / "projects",
    REPO / "docs-tech" / "user" / "disc-model" / "examples",
]
STANDARDS = ("ntsc", "pal")
# Inputs that no videosynth project writes, and the programme of the same
# standard that stands in for each (see the module docstring).
INPUT_ALIASES = {
    "ntsc": {"ntsc_cav": "audio_efm_round_trip"},
    "pal": {"pal_cav": "pal_bars"},
}
# The tap run: frames read, and the frame tapped within them.
TAP_RUN_FRAMES = 2
TAP_FRAME = 1
# The projects run at their committed length. With every project's tap run
# they reach every line and branch of src/ and include/ that running all
# projects at full length does (gcov, both standards): the end of each kind
# of input (the *_disc, *_inputs and carrier projects, which are short), the
# dropouts, which fall after the tapped frame, and the branches only these
# runs' data takes (a peak on audio channel 2 in ntsc_audio_efm_round_trip,
# an edge the cutter's threshold does not cross in the corrector run, a tap
# range test in all-keys). Every other project runs SHORT_RUN_FRAMES frames,
# enough to carry state from frame to frame.
FULL_LENGTH_PROJECTS = {
    "ntsc": {"ntsc_audio_disc", "ntsc_efm_disc", "ntsc_bars_disc", "ntsc_audio_efm_inputs",
             "ntsc_efm_data_gap_inputs", "ntsc_round_trip_carrier",
             "ntsc_round_trip_cav_inner_dropouts", "ntsc_round_trip_cav_inner_exposure",
             "ntsc_round_trip_cav_inner_corrector", "ntsc_audio_efm_round_trip", "all-keys"},
    "pal": {"pal_audio_disc", "pal_efm_disc", "pal_bars_disc", "pal_bars_carrier",
            "pal_efm_inputs", "pal_efm_data_gap_inputs", "pal_round_trip_carrier",
            "ideal-pal-cav", "pal_round_trip_cav_inner_dropouts"},
}
SHORT_RUN_FRAMES = 10
# Tap stages, in the order of TapStageNames() in src/project/project_parser.cpp.
TAP_STAGES = [
    "cvbs_input", "video_rate_converter", "group_delay_predistorter",
    "video_pre_emphasis", "fm_phase_modulator", "audio_input",
    "audio_compressor", "audio_subcarrier_modulator", "efm_input",
    "efm_signal_shaper", "recording_signal_combiner", "recording_limiter",
    "disc_cutter", "playback_mechanics", "optical_readout", "player_front_end",
    "rf_capture",
]
VERSION_LINE = re.compile(r"^\s*ld_creator_version:.*\n", re.MULTILINE)
RF_FILE_HASH_LINE = re.compile(r"^\s*rf_sha256:.*\n", re.MULTILINE)
RF_SUFFIXES = (".ddd.flac", ".s16")
# Samples hashed per read of an RF.
HASH_CHUNK_SAMPLES = 1 << 22
STANDARD_LINE = re.compile(r"^\s*video_standard:.*\n", re.MULTILINE)
# The work root inside an absolute path, wherever the build tree is.
WORK_ROOT = re.compile(r'"[^"\n]*/(?:ntsc|pal)_hashes/')


class ToolError(Exception):
    pass


def sha256(path: Path) -> str:
    """A file's hash; an RF's is its samples' (rf_samples_sha256)."""
    digest = hashlib.sha256()
    if path.name.endswith(RF_SUFFIXES):
        total = ra.rf_word_count(path)
        for start in range(0, total, HASH_CHUNK_SAMPLES):
            words = ra.read_rf_words(path, start, min(HASH_CHUNK_SAMPLES, total - start))
            digest.update(np.asarray(words, dtype="<i2").tobytes())
        return digest.hexdigest()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 22), b""):
            digest.update(chunk)
    return digest.hexdigest()


def block(text: str, name: str) -> str:
    """The body of a top-level YAML block, as text (empty if absent)."""
    match = re.search(rf"^{name}:[^\n]*\n((?:[ \t]+[^\n]*\n|[ \t]*\n)*)", text, re.MULTILINE)
    return match.group(1) if match else ""


def output_file(body: str, key: str) -> str | None:
    match = re.search(rf"^\s+{key}:\s*\"?\{{output\}}/([^\"\n]+)\"?", body, re.MULTILINE)
    return match.group(1) if match else None


def is_videosynth(text: str) -> bool:
    return "cvbs_presets:" in text


def is_pal_videosynth(text: str) -> bool:
    return re.search(r"^\s+video_standard_preset:\s*\"?PAL\"?\s*$",
                     block(text, "cvbs_presets"), re.MULTILINE) is not None


def input_stem(text: str) -> str | None:
    video = output_file(block(text, "input"), "video_path")
    return None if video is None else Path(video).stem


def find_projects(standard: str, project_dirs=PROJECT_DIRS):
    """The videosynth programmes of `standard`, by the stem of the file each
    writes, and the ld-creator projects of `standard` (module docstring)."""
    programmes = {"ntsc": {}, "pal": {}}
    creator = []
    for directory in project_dirs:
        for path in sorted(directory.rglob("*.yaml")):
            text = path.read_text()
            if is_videosynth(text):
                video = output_file(block(text, "output"), "video_path")
                if video is None:
                    raise ToolError(f"{path}: no output.video_path")
                kind = "pal" if is_pal_videosynth(text) else "ntsc"
                programmes[kind][Path(video).stem] = path
            else:
                creator.append(path)

    # A name an NTSC programme writes is NTSC unless the ld-creator project
    # is itself named pal_*: PAL and NTSC programmes share some file names.
    def reads_pal(path: Path) -> bool:
        if path.name.startswith("pal_"):
            return True
        stem = input_stem(path.read_text())
        if stem is None:
            return False
        return stem.startswith("pal_") or (stem in programmes["pal"]
                                           and stem not in programmes["ntsc"])

    creator = [path for path in creator if reads_pal(path) == (standard == "pal")]
    return programmes[standard], creator


def project_name(path: Path) -> str:
    return str(path.relative_to(REPO).with_suffix(""))


def run(command, log):
    log.write("$ " + " ".join(str(c) for c in command) + "\n")
    log.flush()
    result = subprocess.run([str(c) for c in command], stdout=log, stderr=subprocess.STDOUT)
    if result.returncode != 0:
        raise ToolError(f"exit {result.returncode}: {' '.join(str(c) for c in command)}")


def videosynth_version() -> str:
    """The revision `videosynth --version` prints, which keys the inputs."""
    result = subprocess.run(["videosynth", "--version"], capture_output=True, text=True)
    if result.returncode != 0:
        raise ToolError(f"videosynth --version: exit {result.returncode}")
    return result.stdout.strip()


def prepare_input(stem: str, videosynth, aliases, root: Path, log, version: str) -> Path:
    """Runs the videosynth project that writes <stem>.cvbs and returns the
    directory that holds it. The input is kept for later runs while the
    videosynth that made it, recorded in .done, is `version`; another
    version makes it again in an emptied directory."""
    source = aliases.get(stem, stem)
    if source not in videosynth:
        raise ToolError(f"no videosynth project writes {stem}.cvbs")
    out = root / "inputs" / source
    done = out / ".done"
    if not done.exists() or done.read_text() != version:
        if out.exists():
            shutil.rmtree(out)
        out.mkdir(parents=True)
        text = videosynth[source].read_text()
        if "audio_efm_test_media.py" in text:
            run([sys.executable, "-E", "-B", REPO / "scripts" / "audio_efm_test_media.py", out], log)
        run(["videosynth", "--project", videosynth[source], "--output-root", out], log)
        done.write_text(version)
    if source != stem:
        for path in list(out.iterdir()):
            if path.name.startswith(source + ".") or path.name.startswith(source + "_"):
                alias = out / (stem + path.name[len(source):])
                if not alias.exists():
                    alias.symlink_to(path.name)
    return out


def set_input_frame_count(text: str, frames: int) -> str:
    match = re.search(r"^input:[^\n]*\n", text, re.MULTILINE)
    body = block(text, "input")
    if re.search(r"^\s+frame_count:", body, re.MULTILINE):
        new_body = re.sub(r"^(\s+frame_count:).*$", rf"\g<1> {frames}", body, count=1,
                          flags=re.MULTILINE)
    else:
        new_body = body + f"  frame_count: {frames}\n"
    start = match.end()
    return text[:start] + new_body + text[start + len(body):]


def remove_block(text: str, name: str) -> str:
    return re.sub(rf"^{name}:[^\n]*\n(?:[ \t]+[^\n]*\n|[ \t]*\n)*", "", text, flags=re.MULTILINE)


def tap_project(text: str, name: str, stages) -> str:
    """The tap run of a project: two frames, each of `stages` tapped."""
    text = set_input_frame_count(text, TAP_RUN_FRAMES)
    text = remove_block(text, "diagnostics")
    text = re.sub(r"^(\s+rf_path:).*$", rf'\g<1> "{{output}}/taps/{name}/rf.ddd.flac"', text,
                  count=1, flags=re.MULTILINE)
    text += "\ndiagnostics:\n  taps:\n"
    for stage in stages:
        text += (f"    - stage: {stage}\n"
                 f"      path: \"{{output}}/taps/{name}/{stage}\"\n"
                 f"      first_frame: {TAP_FRAME}\n"
                 f"      frame_count: 1\n")
    return text


def tappable_stages(text: str, name: str, path: Path, out: Path, ld_creator: Path):
    """The stages this run can tap, as ld-creator's validator decides: each
    tap it rejects (a stage the run lacks, or one needing audio or EFM the
    run has not) is dropped, until it accepts the rest."""
    stages = list(TAP_STAGES)
    for _ in range(len(TAP_STAGES)):
        path.write_text(tap_project(text, name, stages))
        result = subprocess.run([str(ld_creator), "--project", str(path), "--output-root",
                                 str(out), "--validate"], capture_output=True, text=True)
        if result.returncode == 0:
            return stages
        rejected = set(re.findall(r"diagnostics\.taps\[\d+\]\.stage = '([a-z_]+)'",
                                  result.stdout + result.stderr))
        if not rejected:
            raise ToolError(f"{path}: --validate failed:\n{result.stdout}{result.stderr}")
        stages = [s for s in stages if s not in rejected]
    raise ToolError(f"{path}: no tap set validates")


def resolved_path(rf: Path) -> Path:
    stem = next((rf.name.removesuffix(s) for s in RF_SUFFIXES if rf.name.endswith(s)), rf.name)
    return rf.with_name(stem + ".resolved.yaml")


def normalised(text: str) -> str:
    """A resolved project without its build version, with the work root of
    its absolute paths replaced by {work}."""
    return WORK_ROOT.sub('"{work}/', RF_FILE_HASH_LINE.sub("", VERSION_LINE.sub("", text)))


def normalised_resolved(path: Path) -> str:
    return normalised(path.read_text())


def short_project(text: str) -> str | None:
    """The project limited to SHORT_RUN_FRAMES frames, or None when its
    committed frame_count is already no longer."""
    count = re.search(r"^\s+frame_count:\s*(\d+)", block(text, "input"), re.MULTILINE)
    if count and int(count.group(1)) <= SHORT_RUN_FRAMES:
        return None
    return set_input_frame_count(text, SHORT_RUN_FRAMES)


def run_project(project: Path, out: Path, ld_creator: Path, threads: str, log,
                full_length: bool):
    """Runs one project; returns {file: hash} and {file: resolved text}."""
    text = project.read_text()
    rf_name = output_file(block(text, "output"), "rf_path")
    if rf_name is None:
        raise ToolError(f"{project}: no output.rf_path under {{output}}")
    rf = out / rf_name
    short = None if full_length else short_project(text)
    if short is None:
        run([ld_creator, "--project", project, "--output-root", out, "--threads", threads], log)
    else:
        short_yaml = out / "short" / f"{project.stem}.yaml"
        short_yaml.parent.mkdir(exist_ok=True)
        short_yaml.write_text(short)
        run([ld_creator, "--project", short_yaml, "--output-root", out, "--threads", threads],
            log)
        short_yaml.unlink()
    resolved = resolved_path(rf)
    hashes = {"rf": sha256(rf), "resolved": hashlib.sha256(
        normalised_resolved(resolved).encode()).hexdigest()}
    texts = {"resolved": normalised_resolved(resolved)}
    rf.unlink()

    name = project.stem
    tap_dir = out / "taps" / name
    if tap_dir.exists():
        shutil.rmtree(tap_dir)
    tap_dir.mkdir(parents=True)
    tap_yaml = tap_dir.parent / f"{name}.yaml"
    stages = tappable_stages(text, name, tap_yaml, out, ld_creator)
    tap_yaml.write_text(tap_project(text, name, stages))
    run([ld_creator, "--project", tap_yaml, "--output-root", out, "--threads", threads], log)
    for path in sorted(tap_dir.iterdir()):
        key = f"taps/{path.name}"
        if path.name.endswith(".resolved.yaml"):
            texts[key] = normalised_resolved(path)
            hashes[key] = hashlib.sha256(texts[key].encode()).hexdigest()
        else:
            hashes[key] = sha256(path)
    shutil.rmtree(tap_dir)
    return hashes, texts


def compute(args, log):
    videosynth, creator = find_projects(args.standard)
    root = work_root(args)
    # The inputs first, one at a time: projects that share one wait for it.
    version = videosynth_version()
    work = []
    for project in creator:
        name = project_name(project)
        if args.only and not any(o in name for o in args.only):
            continue
        video = output_file(block(project.read_text(), "input"), "video_path")
        if video is None:
            raise ToolError(f"{project}: no input.video_path under {{output}}")
        work.append((name, project, prepare_input(Path(video).stem, videosynth,
                                                      INPUT_ALIASES[args.standard], root, log,
                                                      version)))

    logs = root / "logs"
    logs.mkdir(parents=True, exist_ok=True)

    def one(item):
        name, project, out = item
        print(f"{name} ...", flush=True)
        with (logs / (name.replace("/", "__") + ".log")).open("w") as project_log:
            return run_project(project, out, args.ld_creator, args.threads, project_log,
                               project.stem in FULL_LENGTH_PROJECTS[args.standard])

    with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as pool:
        # The full-length projects, the longest, start first.
        full = FULL_LENGTH_PROJECTS[args.standard]
        order = sorted(range(len(work)), key=lambda i: work[i][1].stem not in full)
        submitted = {i: pool.submit(one, work[i]) for i in order}
        futures = [submitted[i] for i in range(len(work))]
        # In the projects' order, whatever order they finish in. On the first
        # failure the projects not yet started are cancelled, and the error
        # is raised once the running ones have stopped.
        try:
            outcomes = [future.result() for future in futures]
        except BaseException:
            pool.shutdown(wait=True, cancel_futures=True)
            raise
    return {name: {"hashes": hashes, "resolved_text": texts}
            for (name, _, _), (hashes, texts) in zip(work, outcomes)}


def work_root(args) -> Path:
    return args.build_dir / f"{args.standard}_hashes"


def tree_state() -> str:
    commit = subprocess.run(["git", "-C", REPO, "rev-parse", "--short", "HEAD"],
                            capture_output=True, text=True).stdout.strip()
    dirty = subprocess.run(["git", "-C", REPO, "status", "--porcelain", "--", "src", "include"],
                           capture_output=True, text=True).stdout.strip()
    return commit + ("-dirty" if dirty else "")


def check(record, results, ignore_video_standard) -> int:
    failures = 0
    for name, current in results.items():
        if name not in record["projects"]:
            print(f"NEW   {name}: not in the record")
            failures += 1
            continue
        expected = record["projects"][name]
        keys = sorted(set(expected["hashes"]) | set(current["hashes"]))

        def same(key):
            # Resolved projects are compared as normalised text, so the
            # record holds wherever its build tree was.
            if key in expected["resolved_text"] and key in current["resolved_text"]:
                old = normalised(expected["resolved_text"][key])
                new = normalised(current["resolved_text"][key])
                if ignore_video_standard:
                    new = STANDARD_LINE.sub("", new)
                return old == new
            return expected["hashes"].get(key) == current["hashes"].get(key)

        bad = [k for k in keys if not same(k)]
        if not bad:
            print(f"OK    {name} ({len(keys)} files)")
            continue
        failures += 1
        print(f"DIFF  {name}: {', '.join(bad)}")
        for key in bad:
            if key in expected["resolved_text"] and key in current["resolved_text"]:
                diff = difflib.unified_diff(
                    normalised(expected["resolved_text"][key]).splitlines(),
                    normalised(current["resolved_text"][key]).splitlines(),
                    "recorded/" + key, "current/" + key, lineterm="", n=0)
                for line in diff:
                    print("      " + line)
    missing = [n for n in record["projects"] if n not in results]
    print(f"{len(results) - failures} of {len(results)} projects match"
          + (f"; {len(missing)} recorded projects not run" if missing else ""))
    return 1 if failures else 0


def main(argv) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("mode", choices=("record", "check"))
    parser.add_argument("--standard", choices=STANDARDS, default="ntsc",
                        help="the projects to hash (default ntsc)")
    parser.add_argument("--build-dir", type=Path, default=REPO / "build")
    parser.add_argument("--only", action="append", default=[],
                        help="run only projects whose name contains this (repeatable)")
    parser.add_argument("--threads", default="auto")
    parser.add_argument("--jobs", type=int, default=max(1, (os.cpu_count() or 1) // 6),
                        help="projects run at once (default: the cores / 6)")
    parser.add_argument("--ignore-video-standard", action="store_true",
                        help="check: drop the resolved project's video_standard line "
                        "before comparing, for a record made before it existed")
    parser.add_argument("--ld-creator", type=Path,
                        help="the binary to run (default: <build>/ld-creator)")
    args = parser.parse_args(argv[1:])
    args.build_dir = args.build_dir.resolve()
    args.ld_creator = (args.ld_creator or args.build_dir / "ld-creator").resolve()
    if not args.ld_creator.exists():
        print(f"{args.ld_creator} not found; build first", file=sys.stderr)
        return 2
    if shutil.which("videosynth") is None:
        print("videosynth is not on PATH (use the dev shell)", file=sys.stderr)
        return 2
    root = work_root(args)
    root.mkdir(parents=True, exist_ok=True)
    record_path = root / "hashes.json"
    if args.mode == "check" and not record_path.exists():
        print(f"no record at {record_path}; run `record` on the unchanged tree first",
              file=sys.stderr)
        return 2
    with (root / f"{args.mode}.log").open("w") as log:
        try:
            results = compute(args, log)
        except ToolError as error:
            print(f"error: {error} (log: {root / (args.mode + '.log')})", file=sys.stderr)
            return 2
    if args.mode == "record":
        record = {"tree": tree_state(), "projects": {}}
        if args.only and record_path.exists():
            record = json.loads(record_path.read_text())
        record["projects"].update(results)
        record_path.write_text(json.dumps(record, indent=1, sort_keys=True) + "\n")
        print(f"recorded {len(results)} {args.standard.upper()} projects at {record['tree']} → {record_path}")
        return 0
    record = json.loads(record_path.read_text())
    print(f"checking against the record of {record['tree']}")
    return check(record, results, args.ignore_video_standard)


if __name__ == "__main__":
    os.environ.setdefault("PYTHONDONTWRITEBYTECODE", "1")
    sys.exit(main(sys.argv))
