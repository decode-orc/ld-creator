# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""NTSC end to end: videosynth → ld-creator → ld-decode, for viewing.

Runs the projects in scripts/projects/end_to_end/ into the build tree:
videosynth makes a programme of stills and moving clips
(ntsc_programme_videosynth.yaml), ld-creator turns it into one disc RF per
disc project, and ld-decode decodes each RF with its defaults. The original CVBS and every decoded CVBS are left
side by side for viewing in decode-orc (`orc-gui <file>.cvbs`), and the
round-trip comparator's measurements of each decode go to results.md.

    nix develop "git+file://$PWD" --command python3 -E -B scripts/end_to_end.py

Exit status: 0 when every run completes, 2 when a tool fails.
"""

from __future__ import annotations

import argparse
import subprocess
import sys
from pathlib import Path

import cvbs_compare as cc

REPO = Path(__file__).resolve().parent.parent
PROJECTS = REPO / "scripts" / "projects" / "end_to_end"
VIDEOSYNTH_PROJECT = PROJECTS / "ntsc_programme_videosynth.yaml"
TRUTH = "programme.cvbs"

# The disc projects, in the order they run.
DISCS = {
    "ideal_cav": "Ideal disc, CAV, 55 mm",
    "ideal_clv": "Ideal disc, CLV, 10.1 m/s from 55 mm",
    "outer_cav": "Ideal disc, CAV, ending at 145 mm",
    "domestic_player": "Typical disc on a domestic player (pits, noise, crosstalk, VLP830)",
    "worst_case": "Every impairment near its IEC 60857 limit",
}

# Frames in ntsc_programme_videosynth.yaml: a 30-frame lead-in, 44 frames
# of stills and 40 of moving clips.
PROGRAMME_FRAMES = 114


def run(command, log, cwd=None):
    text = " ".join(str(c) for c in command)
    print(f"$ {text}", flush=True)
    log.write(f"$ {text}\n")
    log.flush()
    subprocess.run([str(c) for c in command], cwd=cwd, check=True,
                   stdout=log, stderr=subprocess.STDOUT)


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--build-dir", default=REPO / "build", type=Path)
    parser.add_argument("--output-dir", type=Path,
                        help="where to write (default: <build-dir>/end_to_end)")
    parser.add_argument("--discs", nargs="*", choices=list(DISCS), default=list(DISCS),
                        help="disc projects to run (default: all)")
    parser.add_argument("--reuse", action="store_true",
                        help="keep existing RF and decodes; only rescore them")
    parser.add_argument("--threads", type=int, default=0,
                        help="ld-creator threads (0: its default); output does not depend on it")
    args = parser.parse_args(argv)

    build = args.build_dir.resolve()
    ld_creator = build / "ld-creator"
    out = (args.output_dir or build / "end_to_end").resolve()
    out.mkdir(parents=True, exist_ok=True)
    report = ["# NTSC end to end", "", f"Original: `{out / TRUTH}`", ""]
    with open(out / "runs.log", "a", encoding="utf-8") as log:
        try:
            if not (args.reuse and (out / TRUTH).exists()):
                run(["videosynth", "--project", VIDEOSYNTH_PROJECT, "--output-root", out], log)
            truth = cc.read_cvbs(out / TRUTH)
            if truth.frame_count != PROGRAMME_FRAMES:
                raise ValueError(f"{TRUTH} has {truth.frame_count} frames; "
                                 f"expected {PROGRAMME_FRAMES}")
            for name in args.discs:
                decoded = out / f"{name}_decoded.cvbs"
                if not (args.reuse and decoded.exists()):
                    command = [ld_creator, "--project", PROJECTS / f"{name}.yaml",
                               "--output-root", out]
                    if args.threads:
                        command += ["--threads", args.threads]
                    run(command, log)
                    run(["ld-decode", "--NTSC", f"{name}.ddd.flac", decoded.stem], log, cwd=out)
                comparison = cc.compare(truth, cc.read_cvbs(decoded))
                report += [f"## {DISCS[name]}", "",
                           f"Project `scripts/projects/end_to_end/{name}.yaml`; "
                           f"decoded `{decoded}`", "", cc.markdown_table(comparison), ""]
                report += [f"- {note}" for note in comparison.discontinuities] + [""]
                print(f"{DISCS[name]}: comparator {comparison.verdict()}")
        except (subprocess.CalledProcessError, OSError, ValueError) as error:
            print(f"End to end failed: {error} (log: {out / 'runs.log'})", file=sys.stderr)
            return 2
    (out / "results.md").write_text("\n".join(report), encoding="utf-8")
    print(f"Results: {out / 'results.md'}")
    print("View in decode-orc:")
    print(f"  orc-gui {out / TRUTH}")
    for name in args.discs:
        print(f"  orc-gui {out / (name + '_decoded.cvbs')}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
