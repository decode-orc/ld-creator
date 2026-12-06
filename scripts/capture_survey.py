# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Measure the same excerpt of several captures side by side, NTSC or PAL.

The multi-disc comparison of docs-tech/user/ld-decode-findings.md ("Other
discs"). For each source it cuts an excerpt (a DomesdayDuplicator `.ldf` or
`.raw.oga`), or takes an `.s16` RF as it is (ld-creator's RF, or an excerpt
already cut). It then:

1. decodes it with `ld-decode --NTSC`, and again with `--no_auto_chroma`;
2. measures both decodes with `vits_measure.py cvbs`;
3. measures the RF itself through the IEC chain with
   `vits_measure.py rf --playback-equaliser`;
4. reads ld-decode's calibration and subcarrier lock from its log.

It writes one table, a column per source, to `<output-dir>/survey.md`.

With `--standard pal` (PAL plan Task 9.2) it cuts with `ld-cut -p`,
decodes with `ld-decode --PAL` (and `--no_auto_chroma`), and its rows are
the PAL measurements of `vits_measure.py` on the IEC 60856 §9.1.3 test
lines: the decodes measured as decodes, the RF frame-locked through the
IEC 60856 chain.

    nix develop "git+file://$PWD" --command python3 -E -B scripts/capture_survey.py \\
        --output-dir build/captures --start 1000 --frames 40 \\
        "GGV1069 2020=<share>/GGV1069_...ldf" "ld-creator 55 mm=build/round_trip/cav_inner.s16"

Each source is `<label>=<path>`. Steps whose output already exists are
skipped, so an interrupted survey resumes; delete the output directory to
start again.
Excerpt mode (real-disc plan Task 1.2) cuts an excerpt by catalogue label,
records its hash and estimates its radius:

    nix develop "git+file://$PWD" --command python3 -E -B scripts/capture_survey.py excerpt \
        --label "GGV1069 side 1, LD-V4300D unit 1, 2019" --picture 12000 [--frames 40] \
        [--capture-frame N] [--output-dir build/captures/excerpts]

- CAV: radius = 55 mm + (picture − 1) × 1.6667 µm, the round-trip projects'
  start and pitch. Cross-checked by the carrier envelope ratio, blanking
  (8.1 MHz) over sync tip (7.6 MHz), against the model's at the same
  measure (`vits_measure.py rf`) over radius, if `--model-table` gives it
  (`--write-model-table R=FILE ...` measures model RF of known radius).
- CLV: from the programme time t (§10.1.6, §10.1.10) and the rotation rate
  f, the fundamental of the line-timing error (`line_lock.py`): the track
  from 55 mm holds r² = r₀² + v·p·t/π, and r = v/(2πf); the two give r and
  the linear velocity v. The envelope ratio does not depend on radius on
  CLV, so it cannot cross-check it.

The results go to `<output-dir>/excerpts.json`, keyed by excerpt file name,
with the catalogue label, never the capture's path.

A PAL capture (`--standard pal`) is cut with `ld-cut -p`, its VBI read by
the PAL comparator's IEC 60856 §10 decoder on the frame-locked video, and
its CAV radius found the same way at 25 frames a second; on CLV the speed
range is IEC 60856 §4.7's 8.4–9.5 m/s. `--model-table` then holds the PAL
envelope ratio, blanking (7.1 MHz) over sync tip (6.757 MHz).
"""

from __future__ import annotations

import argparse
import json
import math
import re
import subprocess
import sys
from pathlib import Path

import numpy as np

SCRIPTS = Path(__file__).resolve().parent

# (row label, measurement file, quantity in vits_measure's table, decimals)
ROWS = (
    ("RF: envelope, blanking / sync tip", "rf", "Envelope, blanking / sync tip", 2),
    ("RF: burst (IRE p-p)", "rf", "Burst (IRE p-p)", 1),
    ("RF: VIRS chroma (IRE p-p)", "rf", "VIRS chroma (IRE p-p)", 1),
    ("RF: multiburst 2 MHz re 1 MHz (dB)", "rf", "Multiburst 2 MHz re 1 MHz (dB)", 2),
    ("RF: multiburst 3.58 MHz re 1 MHz (dB)", "rf", "Multiburst 3.58 MHz re 1 MHz (dB)", 2),
    ("RF: multiburst 4.2 MHz re 1 MHz (dB)", "rf", "Multiburst 4.2 MHz re 1 MHz (dB)", 2),
    ("RF: 12.5T chroma / luma", "rf", "12.5T chroma / luma", 2),
    ("RF: 12.5T chroma − luma delay (ns)", "rf", "12.5T chroma − luma delay (ns)", 1),
    ("RF: DP, max − min (deg)", "rf", "DP, max − min (deg)", 1),
    ("No auto chroma: burst (IRE p-p)", "noac", "Burst (IRE p-p)", 1),
    ("No auto chroma: multiburst 3.58 MHz re 1 MHz (dB)", "noac",
     "Multiburst 3.58 MHz re 1 MHz (dB)", 2),
    ("Decode: burst 50 % duration (cycles)", "decoded", "Burst 50 % duration (cycles)", 2),
    ("Decode: VIRS black (IRE)", "decoded", "VIRS black (IRE)", 2),
    ("Decode: staircase chroma (IRE p-p)", "decoded", "Staircase chroma, mean (IRE p-p)", 1),
    ("Decode: VIRS chroma (IRE p-p)", "decoded", "VIRS chroma (IRE p-p)", 1),
    ("Decode: multiburst 2 MHz re 1 MHz (dB)", "decoded", "Multiburst 2 MHz re 1 MHz (dB)", 2),
    ("Decode: multiburst 3.58 MHz re 1 MHz (dB)", "decoded",
     "Multiburst 3.58 MHz re 1 MHz (dB)", 2),
    ("Decode: 12.5T chroma − luma delay (ns)", "decoded", "12.5T chroma − luma delay (ns)", 1),
    ("Decode: DP, max − min (deg)", "decoded", "DP, max − min (deg)", 1),
    ("Decode: DG, max − min (%)", "decoded", "DG, max − min (% of mean)", 1),
)

# PAL rows: (row label, measurement file, element of vits_measure's PAL table, decimals).
PAL_ROWS = (
    ("RF: envelope, blanking / sync tip", "rf", "Envelope, blanking / sync tip", 3),
    ("RF: envelope, white / blanking, line 19", "rf", "Envelope, white / blanking, line 19", 3),
    ("RF: burst (mV p-p)", "rf", "Burst (mV p-p)", 1),
    ("RF: D2 subcarrier, line 332 (mV p-p)", "rf", "D2 subcarrier, line 332", 1),
    ("RF: 20T chroma − luma delay, line 19 (ns)", "rf", "F 20T chroma-luma delay, line 19", 1),
    ("No auto chroma: D2 subcarrier, line 332 (mV p-p)", "noac", "D2 subcarrier, line 332", 1),
    ("Decode: white bar, line 19 (mV)", "decoded", "B2 white bar, line 19", 1),
    ("Decode: 2T half-amplitude duration, line 19 (ns)", "decoded",
     "B1 2T half-amplitude duration, line 19", 1),
    ("Decode: 20T peak, line 19 (mV)", "decoded", "F 20T peak, line 19", 1),
    ("Decode: 20T chroma − luma delay, line 19 (ns)", "decoded", "F 20T chroma-luma delay, line 19", 1),
    ("Decode: D2 subcarrier, line 332 (mV p-p)", "decoded", "D2 subcarrier, line 332", 1),
    ("Decode: D2 differential gain, line 332 (%)", "decoded", "D2 differential gain, line 332", 1),
    ("Decode: D2 differential phase, line 332 (deg)", "decoded", "D2 differential phase, line 332", 1),
)

CALIBRATION = re.compile(r"MTF level ([\d.]+), chroma strength ([\d.]+)")
LOCK = re.compile(r"CVBS: wrote \d+ frames \S+, (\S+),.*burst residual max [\d.]+ deg rms ([\d.]+) deg")


def slug(label: str) -> str:
    return re.sub(r"[^a-z0-9]+", "_", label.lower()).strip("_")


def run(command, log: Path) -> None:
    with log.open("w") as out:
        subprocess.run([str(c) for c in command], check=True, stdout=out,
                       stderr=subprocess.STDOUT)


def read_table(path: Path) -> dict:
    values = {}
    for line in path.read_text().splitlines():
        cells = [c.strip() for c in line.strip().strip("|").split("|")]
        if len(cells) == 4:
            try:
                values[cells[0]] = float(cells[1])
            except ValueError:
                pass
    return values


def read_pal_table(path: Path) -> dict:
    """{element: mean} from a PAL `vits_measure.py` table."""
    values = {}
    for line in path.read_text().splitlines():
        cells = [c.strip() for c in line.strip().strip("|").split("|")]
        if len(cells) == 8:
            try:
                values[cells[0]] = float(cells[1].split()[0])
            except (ValueError, IndexError):
                pass
    return values


def survey(label: str, source: Path, out: Path, start: int, frames: int,
           python: str, standard: str = "ntsc") -> dict:
    name = slug(label)
    pal = standard == "pal"
    reader = read_pal_table if pal else read_table
    if source.suffix == ".s16":
        rf = source
    else:
        rf = out / f"{name}.s16"
        if not rf.exists():
            run(["ld-cut", "-p" if pal else "-n", "-s", start, "-l", frames, source, rf],
                out / f"{name}.cut.out")
    result = {}
    for variant, extra in (("decoded", ()), ("noac", ("--no_auto_chroma",))):
        stem = out / f"{name}_{variant}"
        if not stem.with_suffix(".cvbs").exists():
            run(["ld-decode", "--PAL" if pal else "--NTSC", *extra, rf, stem],
                out / f"{name}_{variant}.out")
        table = out / f"{name}_{variant}.vits.md"
        if not table.exists():
            run([python, "-E", "-B", SCRIPTS / "vits_measure.py", "cvbs",
                 stem.with_suffix(".cvbs"), "--frames", "30"], table)
        result[variant] = reader(table)
    table = out / f"{name}.rf.vits.md"
    if not table.exists():
        run([python, "-E", "-B", SCRIPTS / "vits_measure.py", "rf", rf,
             "--frames", "10", "--playback-equaliser", "--standard", standard], table)
    result["rf"] = reader(table)

    log = (out / f"{name}_decoded.log").read_text()
    calibration = CALIBRATION.findall(log)
    lock = LOCK.findall(log)
    result["mtf"], result["strength"] = calibration[-1] if calibration else ("-", "-")
    result["lock"] = (f"{lock[-1][0].removeprefix('STANDARD_STABLE_').lower()}, "
                      f"{lock[-1][1]}°") if lock else "-"
    return result


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("sources", nargs="+", metavar="LABEL=PATH")
    parser.add_argument("--output-dir", type=Path, default=Path("build/captures"))
    parser.add_argument("--start", type=int, default=1000,
                        help="file frame the excerpt starts at (default 1000)")
    parser.add_argument("--frames", type=int, default=40,
                        help="excerpt length in frames (default 40)")
    parser.add_argument("--standard", choices=("ntsc", "pal"), default="ntsc")
    args = parser.parse_args(argv)

    args.output_dir.mkdir(parents=True, exist_ok=True)
    columns = []
    for item in args.sources:
        label, sep, path = item.partition("=")
        if not sep:
            parser.error(f"{item!r} is not LABEL=PATH")
        print(f"{label}: {path}", flush=True)
        try:
            columns.append((label, survey(label, Path(path), args.output_dir,
                                          args.start, args.frames, sys.executable,
                                          args.standard)))
        except (subprocess.CalledProcessError, OSError) as error:
            print(f"  failed: {error}", file=sys.stderr)
            return 2

    lines = ["| Quantity | " + " | ".join(label for label, _ in columns) + " |",
             "|---" * (len(columns) + 1) + "|",
             "| ld-decode: MTF level | " + " | ".join(c["mtf"] for _, c in columns) + " |",
             "| ld-decode: chroma strength | "
             + " | ".join(c["strength"] for _, c in columns) + " |",
             "| ld-decode: lock, burst residual rms | "
             + " | ".join(c["lock"] for _, c in columns) + " |"]
    for row, measured, quantity, decimals in (PAL_ROWS if args.standard == "pal" else ROWS):
        cells = []
        for _, column in columns:
            value = column[measured].get(quantity)
            cells.append("-" if value is None else f"{value:.{decimals}f}")
        lines.append(f"| {row} | " + " | ".join(cells) + " |")
    text = "\n".join(lines) + "\n"
    (args.output_dir / "survey.md").write_text(text)
    print(text)
    return 0




# ---------------------------------------------------------------------------
# Excerpt mode: cut by label, hash, radius (real-disc plan Task 1.2)
# ---------------------------------------------------------------------------

PROGRAMME_START_MM = 55.0       # the round-trip projects' start radius
PITCH_MM = 1.6667e-3            # their track pitch
NTSC_FRAME_S = 1001 / 30000
PAL_FRAME_S = 1 / 25
ENVELOPE_FRAMES = 10
CLV_SPEED_M_S = (10.1 * 0.97, 11.4 * 1.03)   # IEC 60857 §4.7.2, with 3 % margin
PAL_CLV_SPEED_M_S = (8.4 * 0.97, 9.5 * 1.03)  # IEC 60856 §4.7, with 3 % margin
ROTATION_SEARCH_HZ = (5.0, 35.0)   # CLV 145 mm at 11.4 m/s to CAV 30 Hz


def cav_radius_mm(picture: int) -> float:
    return PROGRAMME_START_MM + (picture - 1) * PITCH_MM


def clv_radius_mm(time_s: float, rotation_hz: float) -> tuple[float, float]:
    """(radius mm, linear velocity m/s) from r² = r₀² + v·p·t/π and
    r = v/(2πf), solved for v (the positive root)."""
    r0, p = PROGRAMME_START_MM * 1e-3, PITCH_MM * 1e-3
    a = 1 / (4 * math.pi ** 2 * rotation_hz ** 2)
    b = -p * time_s / math.pi
    v = (-b + math.sqrt(b * b + 4 * a * r0 * r0)) / (2 * a)
    return v / (2 * math.pi * rotation_hz) * 1e3, v


def rotation_hz(rf_path: Path, allowed=None, standard: str = "ntsc") -> float | None:
    """The fundamental of the line-timing error: the strongest line of its
    spectrum in 5–35 Hz (or where `allowed(f)` holds), refined by a
    least-squares sinusoid fit."""
    import line_lock as ll
    from scipy import optimize
    rf = np.memmap(rf_path, dtype="<i2", mode="r")
    std = ll.STANDARDS[standard]
    numbers, times = ll.line_timing(rf, std)
    e = times - numbers * std.line_s
    e = e - np.polyval(np.polyfit(times, e, 1), times)     # speed offset and drift
    if times[-1] - times[0] < 3 / ROTATION_SEARCH_HZ[0]:
        return None
    grid = np.arange(*ROTATION_SEARCH_HZ, 0.05)
    if allowed is not None:
        grid = grid[[allowed(f) for f in grid]]
    if grid.size == 0:
        return None
    power = [abs(np.sum(e * np.exp(-2j * math.pi * f * times))) for f in grid]
    guess = float(grid[int(np.argmax(power))])
    # Refine on the line times themselves (they have gaps at every vertical
    # interval, so no uniform-rate estimator applies).
    best = optimize.minimize_scalar(
        lambda f: -abs(np.sum(e * np.exp(-2j * math.pi * f * times))),
        bounds=(guess - 0.1, guess + 0.1), method="bounded", options={"xatol": 1e-5})
    return float(best.x)


def envelope_ratio(rf_path: Path, frames: int = ENVELOPE_FRAMES, standard: str = "ntsc") -> float:
    """Carrier envelope at blanking over sync tip, the mean over lines, by
    `vits_measure.py rf` (the findings' "Excerpts" measure), unrounded."""
    import vits_measure as vm
    if standard == "pal":
        table = vm.pal_rf_table(rf_path, frames, True)
        m = re.search(r"^\| Envelope, blanking / sync tip \| ([\d.]+)", table, re.M)
        return float(m.group(1))
    res = vm.Results()
    vm.rf_lines(rf_path, frames, vm.RF_BAND_HZ, True, res)
    return float(np.mean(res.values["Envelope, blanking / sync tip"]))


def radius_from_envelope(ratio_db: float, table: Path) -> float | None:
    """Invert the model's envelope ratio over radius (CAV), a JSON list of
    [radius mm, ratio], monotonic in radius."""
    pairs = sorted(json.loads(table.read_text()))
    r = np.array([p[0] for p in pairs])
    d = np.array([p[1] for p in pairs])
    if not d[0] <= ratio_db <= d[-1]:
        return None
    return float(np.interp(ratio_db, d, r))


def excerpt_main(argv) -> int:
    import capture_catalogue as cat
    parser = argparse.ArgumentParser(prog="capture_survey.py excerpt",
                                     description="Cut an excerpt by catalogue label")
    parser.add_argument("--manifest", type=Path, default=Path("build/captures/manifest.yaml"))
    parser.add_argument("--label", required=True)
    where = parser.add_mutually_exclusive_group(required=True)
    where.add_argument("--picture", type=int, help="CAV picture number to seek to (ld-cut -S)")
    where.add_argument("--capture-frame", type=int, help="capture frame to start at (ld-cut -s)")
    parser.add_argument("--frames", type=int, default=40)
    parser.add_argument("--output-dir", type=Path, default=Path("build/captures/excerpts"))
    parser.add_argument("--model-table", type=Path,
                        help="JSON [[radius mm, envelope blanking / sync tip], ...] of the model, CAV;"
                             " `--write-model-table` makes it from model RF")
    parser.add_argument("--write-model-table", nargs="+", metavar="RADIUS_MM=FILE.s16",
                        help="measure model RF at known radii into --model-table, then exit")
    parser.add_argument("--standard", choices=("ntsc", "pal"), default="ntsc")
    args = parser.parse_args(argv)
    pal = args.standard == "pal"
    frame_s = PAL_FRAME_S if pal else NTSC_FRAME_S

    if args.write_model_table:
        pairs = sorted([float(r), envelope_ratio(Path(f), standard=args.standard)]
                       for r, f in (item.split("=", 1) for item in args.write_model_table))
        args.model_table.write_text(json.dumps(pairs))
        print(json.dumps(pairs))
        return 0
    manifest = cat.read_manifest(args.manifest)
    matches = [k for k in manifest if k == args.label] or [k for k in manifest if args.label in k]
    if len(matches) != 1:
        parser.error(f"--label matches {len(matches)} catalogue entries")
    label = matches[0]
    where_name = f"p{args.picture}" if args.picture is not None else f"f{args.capture_frame}"
    out = args.output_dir / f"{slug(label)}_{where_name}.s16"
    frame_bytes = 2 * frame_s * cat.RATE_HZ
    if out.exists() and abs(out.stat().st_size / frame_bytes - args.frames) > 1.5:
        # An excerpt of another length is already there under this name.
        out = args.output_dir / f"{slug(label)}_{where_name}_n{args.frames}.s16"
    args.output_dir.mkdir(parents=True, exist_ok=True)
    if not out.exists():
        flag = ["-S", str(args.picture)] if args.picture is not None else ["-s", str(args.capture_frame)]
        subprocess.run(["ld-cut", "-p" if pal else "-n", *flag, "-l", str(args.frames),
                        manifest[label], str(out)],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False)
    if not out.exists() or out.stat().st_size == 0:
        out.unlink(missing_ok=True)
        print("ld-cut gave no samples (a picture seek near the start can fail: "
              "use --capture-frame)", file=sys.stderr)
        return 2

    rf = np.memmap(out, dtype="<i2", mode="r")
    vbi = cat.read_vbi(rf[:int(3 * frame_s * cat.RATE_HZ)], "PAL" if pal else "NTSC")
    record = {"label": label, "sha256": cat.sha256(out),
              "frames": round(out.stat().st_size / frame_bytes), **vbi}
    if "first_picture" in vbi:
        record["format"] = "CAV"
        record["radius_mm"] = cav_radius_mm(vbi["first_picture"])
        if args.model_table:
            ratio = envelope_ratio(out, standard=args.standard)
            record["envelope_blanking_re_sync_tip"] = ratio
            record["radius_envelope_mm"] = radius_from_envelope(ratio, args.model_table)
    elif "clv_time" in vbi:
        record["format"] = "CLV"
        h, m, *sec = (int(x) for x in vbi["clv_time"].split(":"))
        t = 3600 * h + 60 * m + (sec[0] if sec else 0)
        # §4.7.2: 10.1-11.4 m/s; a line implying another speed is not the rotation.
        speeds = PAL_CLV_SPEED_M_S if pal else CLV_SPEED_M_S
        f = rotation_hz(out, lambda f: speeds[0] <= clv_radius_mm(t, f)[1] <= speeds[1],
                        args.standard)
        record["rotation_hz"] = f
        if f:
            record["radius_mm"], record["linear_velocity_m_s"] = clv_radius_mm(t, f)
    index = args.output_dir / "excerpts.json"
    import fcntl
    with (args.output_dir / "excerpts.lock").open("w") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)   # several cuts may run at once
        data = json.loads(index.read_text()) if index.exists() else {}
        data[out.name] = record
        index.write_text(json.dumps(data, indent=1))
    print(json.dumps(record, indent=1))
    return 0


if __name__ == "__main__":
    if len(sys.argv) > 1 and sys.argv[1] == "excerpt":
        sys.exit(excerpt_main(sys.argv[2:]))
    sys.exit(main())
