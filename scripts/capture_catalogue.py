# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Confirm what each catalogued capture is, from its RF alone.

Reads the untracked manifest (`build/captures/manifest.yaml`: one line per
capture, `<catalogue label>: "<path>"`) and, for each capture:

1. finds its standard from a probe excerpt: the IEC 60857 chain finds
   no sync in PAL RF (its 7.1 MHz blanking reads −82 IRE, under the sync
   slice) and the IEC 60856 chain none in NTSC RF, so the chain that finds
   lines names it, and ld-cut is then told the standard (`-n` or `-p`);
2. finds its length in frames (ld-cut returns nothing past the end, so a
   binary search on the start frame);
3. cuts three frames at the start, the middle and the end into
   `<output-dir>/excerpts/`;
4. from each excerpt's demodulated sync (the IEC chain of
   `reference_demod.py`): the line period in samples and the lines per
   frame, which give the line standard and the sample rate, not the file
   name;
5. reads the VBI (IEC 60857 §10.1; PAL IEC 60856 §10, from the
   frame-locked video of `line_lock.py` read by the PAL comparator's
   decoder): CAV picture numbers, or the CLV programme time code and CLV
   picture number, lead-in and lead-out;
6. from the RF spectrum: whether EFM (0.1–1.75 MHz) and the analogue audio
   carriers (NTSC 2.3 and 2.8 MHz; PAL 0.68 and 1.07 MHz, §8) are present.
   A PAL capture with both is a finding against IEC 60856 Amendment 2
   §13.4;
7. on PAL, which of the §9.1.3 test lines 19, 20, 332 and 333 carry a
   signal (more than 100 mV from blanking or of subcarrier), on every whole
   frame of the excerpt.

It writes one row per capture to `<output-dir>/catalogue.md`, and its
measurements to `<output-dir>/catalogue.json`. Excerpts and measurements
already made are reused, so an interrupted run resumes.

    nix develop "git+file://$PWD" --command python3 -E -B scripts/capture_catalogue.py \\
        [--manifest build/captures/manifest.yaml] [--output-dir build/captures/catalogue] \\
        [--only <label substring>] [--rf <label>=<file.s16> ...]

`--rf` adds an `.s16` RF (ld-creator's) under a label, measured as an
excerpt of its own, with no cut.

Imports nothing from ld-creator. Paths stay in the untracked outputs; the
committed catalogue names captures by label only.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import re
import subprocess
import sys
from pathlib import Path

import numpy as np
from scipy import interpolate

import cvbs_compare as cc
import line_lock as ll
import reference_demod as rd
import rf_analysis as ra
import vits_measure as vm

RATE_HZ = rd.RF_RATE_HZ                 # the DomesdayDuplicator's 40 MSPS
FH_NTSC = 4.5e6 / 286
FH_PAL = 15625.0
PROBE_FRAME = 300                       # the probe excerpt that names the standard
EXCERPT_FRAMES = 3
EDGE_MARGIN_FRAMES = 300                # the start and end excerpts' distance from the ends
FIRST_PROBE_FRAMES = 1000

EFM_BAND_HZ = (0.3e6, 1.5e6)            # inside the EFM's 0.1-1.75 MHz, clear of its edges
EFM_REFERENCE_HZ = (1.9e6, 2.15e6)      # between the EFM's top and the audio carrier I's sidebands
AUDIO_HZ = {"I": 146.25 * FH_NTSC, "II": 178.75 * FH_NTSC}   # §8
AUDIO_LINE_HALF_HZ = 30e3               # the carrier's line, ±50 kHz deviation peaks aside
AUDIO_FLOOR_HZ = (0.20e6, 0.35e6)       # offsets of the local floor either side
PSD_SEGMENT = 1 << 14                   # 2.4 kHz bins

# PAL (IEC 60856): the analogue subcarriers at 43.75 fH and 68.25 fH sit
# inside the EFM's band, so the EFM is read below them, where its density
# is highest (0.1-0.45 MHz: EFM 16-20 dB, ld-creator's PAL discs and
# GGV1011 without it −11 to −16 dB), over 1.85-2.15 MHz above its top. The
# carriers' floors are taken 0.15-0.25 MHz either side, clear of the
# other carrier (0.38 MHz away) and of ±100 kHz deviation.
PAL_EFM_BAND_HZ = (0.1e6, 0.45e6)
PAL_EFM_REFERENCE_HZ = (1.85e6, 2.15e6)
PAL_AUDIO_HZ = {"I": 43.75 * FH_PAL, "II": 68.25 * FH_PAL}
PAL_AUDIO_FLOOR_HZ = (0.15e6, 0.25e6)
PAL_TEST_LINES = (19, 20, 332, 333)     # §9.1.3
TEST_LINE_PRESENT_MV = 100.0            # a test signal's excursion from blanking

CLV_CODE = 0x87FFFF                     # §10.1.7
LEAD_IN = 0x88FFFF                      # §10.1.1
LEAD_OUT = 0x80EEEE                     # §10.1.2


# ---------------------------------------------------------------------------
# Manifest and excerpts
# ---------------------------------------------------------------------------


def read_manifest(path: Path) -> dict:
    """{label: path} from lines `<label>: "<path>"`."""
    out = {}
    for line in path.read_text().splitlines():
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        m = re.match(r'^(.*?): "(.*)"\s*$', line)
        if not m:
            raise ValueError(f"unexpected manifest line: {line!r}")
        out[m.group(1)] = m.group(2)
    return out


def slug(label: str) -> str:
    return re.sub(r"[^a-z0-9]+", "_", label.lower()).strip("_")


def cut(source: str, start: int, frames: int, out: Path, standard: str = "NTSC") -> bool:
    """ld-cut `frames` frames from capture frame `start` (frames of the
    standard: `-n` NTSC, `-p` PAL); False if empty."""
    if out.exists() and out.stat().st_size:
        return True
    out.parent.mkdir(parents=True, exist_ok=True)
    flag = "-p" if standard == "PAL" else "-n"
    subprocess.run(["ld-cut", flag, "-s", str(start), "-l", str(frames), source, str(out)],
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False)
    if out.exists() and out.stat().st_size:
        return True
    out.unlink(missing_ok=True)
    return False


def capture_length(source: str, scratch: Path, standard: str = "NTSC") -> int:
    """Frames in the capture, to within one frame: the last start ld-cut
    can still cut from."""
    probe = scratch / "probe.s16"
    def present(n):
        probe.unlink(missing_ok=True)
        ok = cut(source, n, 1, probe, standard)
        probe.unlink(missing_ok=True)
        return ok
    if not present(0):
        return 0
    lo, hi = 0, FIRST_PROBE_FRAMES
    while present(hi):
        lo, hi = hi, hi * 2
    while hi - lo > 1:
        mid = (lo + hi) // 2
        lo, hi = (mid, hi) if present(mid) else (lo, mid)
    return lo + 1


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for block in iter(lambda: f.read(1 << 22), b""):
            h.update(block)
    return h.hexdigest()


# ---------------------------------------------------------------------------
# Line standard, VBI and spectrum of one excerpt
# ---------------------------------------------------------------------------


def detect_standard(rf: np.ndarray) -> str | None:
    """"NTSC" or "PAL": the IEC chain whose sync finds lines in the RF (each
    finds none in the other's RF), or None."""
    found = {}
    for name, std in (("NTSC", ll.NTSC), ("PAL", ll.PAL)):
        times, _, _ = ll.sync_times(rf, std=std)
        found[name] = line_standard(times).get("standard") == name
    hits = [k for k, v in found.items() if v]
    return hits[0] if len(hits) == 1 else None


def capture_standard(source: str, scratch: Path) -> str | None:
    """The standard of a capture, from a probe excerpt cut as NTSC (ld-cut's
    frame size only sets where and how much it cuts)."""
    probe = scratch / "standard_probe.s16"
    probe.unlink(missing_ok=True)
    if not cut(source, PROBE_FRAME, EXCERPT_FRAMES, probe) and not cut(source, 0, EXCERPT_FRAMES, probe):
        return None
    try:
        return detect_standard(np.fromfile(probe, dtype="<i2"))
    finally:
        probe.unlink(missing_ok=True)


def line_standard(times_s: np.ndarray) -> dict:
    """Line period (samples at 40 MSPS), lines per frame, the standard and
    the sample rate they imply.

    The line period is the median spacing of consecutive normal syncs. The
    frame is the spacing of every second vertical-interval gap (no normal
    sync for several lines), over the line period.
    """
    if times_s.size < 50:
        return {}
    d = np.diff(times_s) * RATE_HZ
    period = float(np.median(d[(d > 0.5 * np.median(d)) & (d < 1.5 * np.median(d))]))
    gaps = times_s[1:][d > 4.5 * period]
    out = {"line_period_samples": period}
    if gaps.size >= 3:
        # Fields alternate 263 and 262 lines from gap to gap; two make a frame.
        lines = float(np.median(gaps[2:] - gaps[:-2])) * RATE_HZ / period
        out["lines_per_frame"] = lines
        standard = "NTSC" if abs(lines - 525) < 3 else "PAL" if abs(lines - 625) < 3 else None
        out["standard"] = standard
        if standard:
            fh = FH_NTSC if standard == "NTSC" else FH_PAL
            out["sample_rate_mhz"] = period * fh / 1e6
    return out


def vbi_lines(rf: np.ndarray):
    """Each normal-sync line of the RF, sampled at 4 fsc from its 0H
    (cvbs_compare's stored-line layout), as `vits_measure.py rf` does."""
    n_out = np.arange(cc.LINE_SAMPLES) + cc.ORIGIN_SAMPLES
    start = 0
    while start + 2 * vm.PAD < rf.size:
        stop = min(start + vm.BLOCK, rf.size)
        video, _ = vm.demodulate_block(np.asarray(rf[start:stop], dtype=np.float64),
                                       vm.RF_BAND_HZ, False)
        spline = interpolate.CubicSpline(np.arange(video.size), video)
        edges = vm.sync_edges(video)
        lo, hi = (vm.PAD if start else 0), video.size - vm.PAD
        for i, h in enumerate(edges):
            if not lo <= h < hi or h + vm.LINE_RF + 50 > video.size:
                continue
            timebase = vm.local_timebase(edges, i)
            if timebase is None:
                continue
            h0, period = timebase
            yield spline(h0 + n_out * vm.RF_PER_OUT * period / vm.LINE_RF)
        if stop == rf.size:
            break
        start = stop - 2 * vm.PAD


def bcd(value: int, digits: int) -> int | None:
    out = 0
    for i in reversed(range(digits)):
        d = (value >> (4 * i)) & 0xF
        if d > 9:
            return None
        out = out * 10 + d
    return out


def classify_code(code: int) -> tuple | None:
    """(kind, value) of a 24-bit biphase code (IEC 60857 §10.1)."""
    if code == LEAD_IN:
        return ("lead_in", None)
    if code == LEAD_OUT:
        return ("lead_out", None)
    if code == CLV_CODE:
        return ("clv_code", None)
    if code >> 20 == 0xF and (code >> 8) & 0xFF == 0xDD:            # FX1DDX2X3
        hours, minutes = (code >> 16) & 0xF, bcd(code & 0xFF, 2)
        if hours <= 9 and minutes is not None and minutes < 60:
            return ("clv_time", (hours, minutes))
        return None
    if code >> 20 == 0x8 and (code >> 12) & 0xF == 0xE:             # 8X1EX3X4X5
        tens, units, picture = (code >> 16) & 0xF, (code >> 8) & 0xF, bcd(code & 0xFF, 2)
        if 0xA <= tens <= 0xF and units <= 9 and picture is not None and picture < 30:
            return ("clv_picture", ((tens - 0xA) * 10 + units, picture))
        return None
    picture = cc.bcd_picture_number(code)
    if picture is not None:
        return ("cav_picture", picture)
    return None


def pal_frames(rf: np.ndarray):
    """A PAL excerpt's whole frames of video (mV) on the CVBS lattice."""
    numbers, times = ll.line_timing(rf, ll.PAL)
    starts = ll.whole_frame_starts(numbers, ll.PAL, rf=rf, times=times)
    if starts.size == 0:
        return np.zeros((0, ll.PAL_FRAME_4FSC))
    video, _ = ll.frame_locked_video(rf, numbers, times, starts)
    return video


def pal_codes(frames):
    """Every §10 biphase code of the frames (IEC 60856: lines 16-18 and
    329-331, the PAL comparator's decoder)."""
    import cvbs_compare_pal as cp
    for frame in frames:
        for ln in cp.BIPHASE_LINES:
            code = cp.decode_biphase(frame, ln)
            if code is not None:
                yield code


def test_lines_present(frames) -> dict:
    """For each §9.1.3 test line, the fraction of frames on which it carries
    a signal: its active part more than 100 mV from blanking, or a
    subcarrier of more than 100 mV p-p."""
    import cvbs_compare_pal as cp
    out = {}
    for ln in PAL_TEST_LINES:
        hits = []
        for frame in frames:
            n = cp.window(ln, 11.0, 62.0, False)
            blank = cp.level(frame, ln, *cp.BACK_PORCH)
            excursion = float(np.max(np.abs(frame[n] - blank)))
            chroma = max(2 * abs(cp.fsc_phasor(frame, ln, a, a + 4.0)) for a in range(12, 58, 4))
            hits.append(excursion > TEST_LINE_PRESENT_MV or chroma > TEST_LINE_PRESENT_MV)
        out[str(ln)] = float(np.mean(hits)) if hits else 0.0
    return out


def read_vbi(rf: np.ndarray, standard: str = "NTSC", frames=None) -> dict:
    codes: dict = {}
    if standard == "PAL":
        source = pal_codes(pal_frames(rf) if frames is None else frames)
    else:
        source = (cc.decode_biphase(line) for line in vbi_lines(rf))
    for code in source:
        if code is None:
            continue
        kind = classify_code(code)
        if kind is not None:
            codes.setdefault(kind[0], []).append(kind[1])
    out: dict = {k: len(v) for k, v in codes.items()}
    if "cav_picture" in codes:
        out["first_picture"], out["last_picture"] = min(codes["cav_picture"]), max(codes["cav_picture"])
    if "clv_time" in codes:
        h, m = codes["clv_time"][0]
        s = [p[0] for p in codes.get("clv_picture", [])]
        out["clv_time"] = f"{h}:{m:02d}" + (f":{min(s):02d}" if s else "")
    return out


def band_mean_db(f, psd, band) -> float:
    sel = (f >= band[0]) & (f <= band[1])
    return float(10 * np.log10(np.mean(psd[sel])))


def spectrum(rf: np.ndarray, standard: str = "NTSC") -> dict:
    """EFM and audio-carrier indicators (dB) from the excerpt's PSD.

    EFM: the mean density in 0.3-1.5 MHz over that in 1.9-2.15 MHz (PAL:
    0.1-0.45 MHz over 1.85-2.15 MHz). Audio: the peak density within
    ±30 kHz of each carrier over the mean of the local floor 0.20-0.35 MHz
    either side (PAL: 0.15-0.25 MHz).
    """
    pal = standard == "PAL"
    efm_band, efm_ref = (PAL_EFM_BAND_HZ, PAL_EFM_REFERENCE_HZ) if pal else (EFM_BAND_HZ, EFM_REFERENCE_HZ)
    carriers, floor_hz = (PAL_AUDIO_HZ, PAL_AUDIO_FLOOR_HZ) if pal else (AUDIO_HZ, AUDIO_FLOOR_HZ)
    est = ra.welch_psd(np.asarray(rf, dtype=np.float64), RATE_HZ, segment=PSD_SEGMENT)
    f, psd = est.f, est.psd
    out = {"efm_excess_db": band_mean_db(f, psd, efm_band) - band_mean_db(f, psd, efm_ref)}
    for name, fa in carriers.items():
        line = (np.abs(f - fa) <= AUDIO_LINE_HALF_HZ)
        floor = (np.abs(f - fa) >= floor_hz[0]) & (np.abs(f - fa) <= floor_hz[1])
        out[f"audio_{name}_db"] = float(10 * np.log10(np.max(psd[line]) / np.mean(psd[floor])))
    return out


# Decision thresholds, set from the catalogue's own distribution (the
# catalogue document records it): EFM discs read 20-35 dB, discs and RF
# without EFM under 8 dB; a carrier line stands 25-50 dB over its floor.
EFM_PRESENT_DB = 14.0
AUDIO_PRESENT_DB = 15.0


def measure_excerpt(path: Path, standard: str = "NTSC") -> dict:
    rf = np.memmap(path, dtype="<i2", mode="r")
    times, _, _ = ll.sync_times(rf, std=ll.PAL if standard == "PAL" else ll.NTSC)
    out = {"samples": int(rf.size), "sha256": sha256(path)}
    out.update(line_standard(times))
    if standard == "PAL":
        frames = pal_frames(rf)
        out.update(read_vbi(rf, standard, frames))
        out["test_lines"] = test_lines_present(frames)
    else:
        out.update(read_vbi(rf))
    out.update(spectrum(rf, standard))
    return out


# ---------------------------------------------------------------------------
# Catalogue
# ---------------------------------------------------------------------------


def catalogue_capture(label: str, source: str, out_dir: Path, cache: dict) -> dict:
    entry = cache.get(label, {})
    excerpts = out_dir / "excerpts"
    if "capture_standard" not in entry:
        # Entries catalogued before PAL were cut, and confirmed, as NTSC.
        entry["capture_standard"] = ("NTSC" if "frames" in entry
                                     else capture_standard(source, out_dir) or "NTSC")
    standard = entry["capture_standard"]
    if "frames" not in entry:
        entry["frames"] = capture_length(source, out_dir, standard)
    frames = entry["frames"]
    entry.setdefault("excerpts", {})
    if frames:
        positions = {"start": min(EDGE_MARGIN_FRAMES, max(frames // 10, 0)),
                     "middle": frames // 2,
                     "end": max(frames - EDGE_MARGIN_FRAMES, 0)}
        for name, start in positions.items():
            if name in entry["excerpts"]:
                continue
            path = excerpts / f"{slug(label)}_{name}.s16"
            if cut(source, start, EXCERPT_FRAMES, path, standard):
                m = measure_excerpt(path, standard)
                m["capture_frame"] = start
                entry["excerpts"][name] = m
            else:
                entry["excerpts"][name] = {"error": "ld-cut gave no samples"}
    cache[label] = entry
    return entry


def summarise(entry: dict) -> dict:
    ex = [e for e in entry.get("excerpts", {}).values() if "error" not in e]
    s: dict = {"frames": entry.get("frames", 0)}
    if not ex:
        s["usable"] = False
        return s
    s["usable"] = True
    # An excerpt without a 525- or 625-line frame (no sync before the picture
    # starts, a player still spinning up or seeking, a field-repeat still)
    # says nothing about the disc's format.
    video = [e for e in ex if e.get("standard")]
    std = {e["standard"] for e in video}
    s["standard"] = (std.pop() if len(std) == 1 else "mixed") if std else "not locked"
    video = video or ex
    rates = [e["sample_rate_mhz"] for e in ex if "sample_rate_mhz" in e]
    s["sample_rate_mhz"] = float(np.median(rates)) if rates else None
    cav = sum(e.get("cav_picture", 0) for e in ex)
    clv = sum(e.get("clv_time", 0) and 1 or 0 for e in ex) + sum(e.get("clv_code", 0) for e in ex)
    s["format"] = "CAV" if cav and not clv else "CLV" if clv and not cav else ("mixed" if cav else "unknown")
    if s["format"] == "unknown" and any(e.get("lead_in") for e in ex):
        s["format"] = "lead-in only"
    s["range"] = " / ".join(
        (f"{e['first_picture']}" if "first_picture" in e else e.get("clv_time")
         or ("lead-in" if e.get("lead_in") else "lead-out" if e.get("lead_out")
             else "not locked" if e and "error" not in e and not e.get("standard") else "—"))
        for e in (entry["excerpts"].get(k, {}) for k in ("start", "middle", "end")))
    s["efm_excess_db"] = float(np.median([e["efm_excess_db"] for e in video]))
    s["efm"] = s["efm_excess_db"] >= EFM_PRESENT_DB
    for name in AUDIO_HZ:
        v = float(np.median([e[f"audio_{name}_db"] for e in video]))
        s[f"audio_{name}_db"] = v
        s[f"audio_{name}"] = v >= AUDIO_PRESENT_DB
    if s["standard"] == "PAL":
        lines = [e["test_lines"] for e in video if "test_lines" in e]
        s["test_lines"] = [ln for ln in map(str, PAL_TEST_LINES)
                           if lines and min(t[ln] for t in lines) > 0.5]
        # IEC 60856 Amendment 2 §13.4: no analogue subcarriers with EFM.
        s["amendment_2_13_4"] = s["efm"] and (s["audio_I"] or s["audio_II"])
    return s


def write_markdown(path: Path, cache: dict, labels) -> None:
    rows = ["| Capture | Frames | Standard | Sample rate (MHz) | Format | Start / middle / end | EFM (dB) | Audio I / II (dB) | Test lines (PAL) |",
            "|---|---|---|---|---|---|---|---|---|"]
    for label in labels:
        s = summarise(cache[label])
        if not s["usable"]:
            rows.append(f"| {label} | {s['frames']} | unusable: no RF cut | | | | | | |")
            continue
        rate = f"{s['sample_rate_mhz']:.3f}" if s["sample_rate_mhz"] else "—"
        lines = "—"
        if s.get("standard") == "PAL":
            lines = ", ".join(s["test_lines"]) or "none"
            if s["amendment_2_13_4"]:
                lines += "; **EFM with analogue subcarriers (Amendment 2 §13.4)**"
        rows.append(
            f"| {label} | {s['frames']} | {s['standard']} | {rate} | {s['format']} | {s['range']} | "
            f"{'yes' if s['efm'] else 'no'} ({s['efm_excess_db']:+.1f}) | "
            f"{'yes' if s['audio_I'] else 'no'} / {'yes' if s['audio_II'] else 'no'} "
            f"({s['audio_I_db']:.0f} / {s['audio_II_db']:.0f}) | {lines} |")
    path.write_text("\n".join(rows) + "\n")


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--manifest", type=Path, default=Path("build/captures/manifest.yaml"))
    parser.add_argument("--output-dir", type=Path, default=Path("build/captures/catalogue"))
    parser.add_argument("--only", help="catalogue only labels containing this text")
    parser.add_argument("--rf", action="append", default=[], metavar="LABEL=FILE.s16")
    args = parser.parse_args(argv)

    args.output_dir.mkdir(parents=True, exist_ok=True)
    cache_path = args.output_dir / "catalogue.json"
    cache = json.loads(cache_path.read_text()) if cache_path.exists() else {}
    manifest = read_manifest(args.manifest)
    labels = [k for k in manifest if not args.only or args.only in k]
    for label in labels:
        print(f"{label} ...", flush=True)
        catalogue_capture(label, manifest[label], args.output_dir, cache)
        cache_path.write_text(json.dumps(cache, indent=1))
    for item in args.rf:
        label, path = item.split("=", 1)
        if label not in cache:
            standard = detect_standard(np.fromfile(path, dtype="<i2")) or "NTSC"
            m = measure_excerpt(Path(path), standard)
            frame_s = ll.STANDARDS[standard.lower()].frame_s
            cache[label] = {"capture_standard": standard,
                            "frames": round(m["samples"] / (frame_s * RATE_HZ)),
                            "excerpts": {"start": m}}
        labels.append(label)
        cache_path.write_text(json.dumps(cache, indent=1))
    write_markdown(args.output_dir / "catalogue.md", cache, labels)
    return 0


if __name__ == "__main__":
    sys.exit(main())
