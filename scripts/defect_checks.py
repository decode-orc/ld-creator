# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""The disc defect checks of `verify_stages.py` (S9 and S11 notes, "Disc defects").

Written from the S9, S10 and S11 notes, the CVBS dropout extension and the
defect keys alone; imports nothing from ld-creator. `verify_stages.py`
calls `run_checks` with its runner and profile and adds the results to its
report.

Two runs of the same two CAV frames at 80 mm, with eccentricity and a
sinusoidal time-base error, one with a `disc_replicator.defects` block and
one without. The RF of each is reduced to its carrier envelope (the analytic
signal in the standard's carrier band); their ratio is the signal the
defects leave, 1 − δ·w for a reflectivity loss and 0 for a modulation loss.

- Truth: the `.dropouts.meta` file holds the extension's schema
  (`dropout_run`, user_version 5), and its rows are those rebuilt here from
  the tap's crossing times: the input's 4fsc samples whose time lies in a
  dropout, overlaps merged with the larger severity, split at frames.
- Position: each isolated dropout's start and end, from the truth rows,
  are carried to playback time by the S10 model (the eccentric offset
  r·asin((e/r)·sin 2π(n + φ)) along the track, then the time-base error)
  and compared with the 50 % points of the measured dip. One offset, the
  capture chain's delay, is common to every dropout; it is the median.
  A spot or scratch edge, and a defocused one, is symmetric about the
  chord's end, so the 50 % point is the end itself.
- Length and depth: the 50 % duration against the crossing's chord over
  the speed, and the plateau against 1 − δ (0 for a modulation loss), each
  within the keys and the longest chord D4 allows.
- Defocused edge: 10–90 % of the drop against 2·u₉₀·ρ_f/v, where the
  projected disc's cumulative profile ½ + (ũ√(1 − ũ²) + asin ũ)/π reaches
  0.9 at ũ = u₉₀, and ρ_f = z·tan(asin(NA/n)); from it z, within the keys.
- Nothing else: outside every crossing's reach the ratio stays at 1.
- Map: the crossings in the `disc_replicator` tap against the law. Spots:
  their number against ρ·E[w]·L and their chords against the law's
  length-biased chord distribution (two-sample Kolmogorov–Smirnov), the
  modulation share per defect; scratches against (N/A)·E[l]·E[|sin α|]·L;
  defocused defects against ρ·E[D]·L.
"""

from __future__ import annotations

import csv
import math
import sqlite3

import numpy as np
from scipy import stats

import rf_analysis as ra

RF_RATE_HZ = 40e6  # the domesday_duplicator profile
FRAMES = 2
# The capture level of both runs. It is measured without the defects (S13
# note, "Level"), and this block's dense, deep defects step the mean level
# far past the default 75 %'s headroom; a quarter of the range leaves room
# for them, so that no sample clips and the envelope ratio is the model's.
CHECK_LEVEL_FRACTION = 0.25
# The converter's end codes: 10 bits in s16 (S13, S14).
END_CODES = (-32768, 511 * 64)
# Scratch cells start at 55 mm (the programme area), so at 80 mm a track
# meets scratches from both sides.
RADIUS_MM = 80.0
NUMERICAL_APERTURE = 0.40  # S11 default
TIME_BASE_ERROR = {"time_base": {"sinusoid": {"us_pp": 1.0, "hz": 7.0}}}

SPOTS = {"density_per_cm2": 10000.0, "size_law": "exponential", "size_b_per_um": 0.05,
         "size_min_um": 1.0, "size_max_um": 50.0, "aspect_ratio": [0.3, 1.0],
         "depth": [0.75, 1.0], "modulation_share": 0.2}
SCRATCHES = {"count_per_side": 3000.0, "length_mm": [0.5, 5.0], "width_um": [2.0, 20.0],
             "angle_deg": [10.0, 60.0], "depth": [0.75, 1.0], "modulation_share": 0.0}
DEFOCUSED = {"density_per_cm2": 10.0, "diameter_um": [300.0, 600.0],
             "distance_mm": [0.2, 0.4], "depth": [0.75, 1.0]}
DEFECTS = {"seed": 11, "spots": SPOTS, "scratches": SCRATCHES, "defocused": DEFOCUSED}
PROGRAMME_AREA_M2 = math.pi * (0.145 ** 2 - 0.055 ** 2)  # 55–145 mm (§4.12)

# The D1 clock (CVBS format specification): 4fsc, samples per frame and the
# stored origin in samples.
D1_CLOCK = {"NTSC": (4 * ra.NTSC.fsc_hz, 477750, 57 / 90),
            "PAL": (4 * ra.PAL.fsc_hz, 709379, 0.5)}

POSITION_TOLERANCE_S = 0.15e-6  # one 4fsc sample of the truth plus the measurement
DEPTH_TOLERANCE = 0.03
DEFOCUSED_EDGE_TOLERANCE = 0.05  # relative
SPURIOUS_TOLERANCE = 0.02
EDGE_GUARD_S = 0.4e-6  # the capture chain's and the envelope's blur of an edge
DEPTH_GUARD_S = 1.0e-6
DEPTH_MIN_DURATION_S = 2.5e-6
ISOLATION_S = 3e-6
SIGMA_LIMIT = 3.0
KS_P_LIMIT = 1e-3


# --- The model's closed forms -------------------------------------------------


def footprint_radius(distance_m: float) -> float:
    """ρ_f = z·tan(asin(NA/n)): the defocused footprint (S9 note)."""
    return distance_m * math.tan(math.asin(NUMERICAL_APERTURE / ra.SUBSTRATE_INDEX))


def projected_disc_cdf(u: np.ndarray) -> np.ndarray:
    u = np.clip(u, -1.0, 1.0)
    return 0.5 + (u * np.sqrt(1 - u * u) + np.arcsin(u)) / math.pi


def u90() -> float:
    """ũ at which the projected disc's cumulative profile reaches 0.9."""
    lo, hi = 0.0, 1.0
    for _ in range(60):
        mid = 0.5 * (lo + hi)
        lo, hi = (mid, hi) if projected_disc_cdf(np.array(mid)) < 0.9 else (lo, mid)
    return 0.5 * (lo + hi)


def size_law_sampler(spots: dict):
    """Inverse CDF of the spot size law truncated to [min, max], by quadrature."""
    x = np.linspace(spots["size_min_um"], spots["size_max_um"], 400001)
    b = spots["size_b_per_um"]
    pdf = {"exponential": np.exp(-b * x), "inverse_square": x ** -2.0,
           "exp_sqrt": np.exp(-b * np.sqrt(x))}[spots["size_law"]]
    cdf = np.concatenate([[0.0], np.cumsum(0.5 * (pdf[1:] + pdf[:-1]) * np.diff(x))])
    cdf /= cdf[-1]
    return lambda u: np.interp(u, cdf, x) * 1e-6


def playback_time(t, geometry, mechanics) -> np.ndarray:
    """The playback time at which the spot reads the point cut at time t (S10 note).

    The spot reads arc X(d) + r·asin((e/r)·sin 2π(d/T + φ)) at disc time
    d = τ + h·sin 2π(fτ + ψ), h half the peak-to-peak time-base error;
    both are solved by fixed point (the offset's rate is under 10⁻³ of v).
    """
    t = np.asarray(t, dtype=float)
    e = mechanics.get("eccentricity_um", 0.0) * 1e-6
    phase = mechanics.get("eccentricity_phase_deg", 0.0) / 360.0
    sinusoid = mechanics.get("time_base", {}).get("sinusoid", {})
    h = 0.5 * sinusoid.get("us_pp", 0.0) * 1e-6
    f = sinusoid.get("hz", 0.0)
    psi = sinusoid.get("phase_deg", 0.0) / 360.0
    period = geometry.revolution_s
    d = t.copy()
    for _ in range(4):
        r = geometry.radius(d)
        offset = r * np.arcsin(e / r * np.sin(2 * math.pi * (d / period + phase)))
        d = t - offset / geometry.speed(d)
    tau = d.copy()
    for _ in range(4):
        tau = d - h * np.sin(2 * math.pi * (f * tau + psi))
    return tau


# --- Reading the outputs ------------------------------------------------------------


def read_crossings(path):
    with open(path, newline="") as handle:
        rows = list(csv.DictReader(handle))
    for row in rows:
        for key, value in row.items():
            if key not in ("defect", "kind", "loss"):
                row[key] = float(value)
    return rows


def read_truth(path):
    database = sqlite3.connect(f"file:{path}?mode=ro", uri=True)
    try:
        version = database.execute("PRAGMA user_version").fetchone()[0]
        columns = [c[1] for c in database.execute("PRAGMA table_info(dropout_run)")]
        rows = database.execute("SELECT cvbs_file_id, frame_id, sample_start, sample_count, "
                                "severity FROM dropout_run ORDER BY frame_id, "
                                "sample_start").fetchall()
    finally:
        database.close()
    return version, columns, rows


def expected_truth(crossings, standard, first_frame, cvbs_file_id=1):
    """The rows the extension should hold, rebuilt from the crossing times."""
    rate, per_frame, origin = D1_CLOCK[standard]
    runs = []
    for c in crossings:
        start = math.ceil(c["start_time_s"] * rate - origin)
        last = math.floor(c["end_time_s"] * rate - origin)
        if last < start:
            start = last = round(0.5 * (c["start_time_s"] + c["end_time_s"]) * rate - origin)
        start = max(start, 0)
        if last < start:
            continue
        depth = 1.0 if c["loss"] == "modulation" else c["depth"]
        runs.append([start, last + 1, min(100, max(0, round(100 * depth)))])
    runs.sort()
    merged = []
    for run in runs:
        if merged and run[0] < merged[-1][1]:
            merged[-1][1] = max(merged[-1][1], run[1])
            merged[-1][2] = max(merged[-1][2], run[2])
        else:
            merged.append(run)
    rows = []
    for start, end, severity in merged:
        sample = start
        while sample < end:
            frame = sample // per_frame
            stop = min(end, (frame + 1) * per_frame)
            rows.append((cvbs_file_id, first_frame + frame, sample - frame * per_frame,
                         stop - sample, severity))
            sample = stop
    return rows


def envelope_ratio(defect_run, clean_run, band) -> np.ndarray:
    a = ra.carrier_envelope(ra.read_rf_s16(defect_run.rf_path), RF_RATE_HZ, band)
    b = ra.carrier_envelope(ra.read_rf_s16(clean_run.rf_path), RF_RATE_HZ, band)
    ratio = a / np.maximum(b, 1e-9)
    # The capture's level is measured without the defects (S13 note,
    # "Level"), so the ratio away from every defect is 1; it is taken
    # relative to its median all the same, the level away from them.
    return ratio / np.median(ratio)


# --- Measurement ------------------------------------------------------------------


def crossing(ratio, centre, level, step):
    """The fractional index where `ratio` first rises through `level`, walking
    from `centre` by `step` (±1); None if it leaves the array."""
    i = centre
    while 0 <= i + step < ratio.size:
        j = i + step
        if ratio[j] >= level > ratio[i]:
            return i + step * (level - ratio[i]) / (ratio[j] - ratio[i])
        i = j
    return None


def common_offset(ratio, spans) -> float:
    """The capture chain's delay, in samples: the lag that best aligns the
    predicted dropouts with 1 − ratio (searched over ±2 µs)."""
    indicator = np.zeros(ratio.size)
    for s, e, depth in spans:
        a, b = max(0, int(math.ceil(s))), min(ratio.size, int(math.floor(e)) + 1)
        indicator[a:b] = np.maximum(indicator[a:b], depth)
    drop = 1.0 - ratio
    reach = int(2e-6 * RF_RATE_HZ)
    lags = range(-reach, reach + 1)
    scores = [float(np.dot(indicator[reach:-reach], drop[reach + k:drop.size - reach + k]))
              for k in lags]
    return float(lags[int(np.argmax(scores))])


def measure_events(ratio, crossings, starts, ends, reach_s, speeds, offset):
    """The isolated crossings' 50 % points, depth and (defocused) edge widths."""
    lows = starts - reach_s - ISOLATION_S
    highs = ends + reach_s + ISOLATION_S
    events = []
    for i in np.argsort(starts):
        c = crossings[i]
        if np.count_nonzero((lows < highs[i]) & (highs > lows[i])) > 1:
            continue
        s = starts[i] * RF_RATE_HZ + offset
        e = ends[i] * RF_RATE_HZ + offset
        inner = (reach_s[i] + EDGE_GUARD_S) * RF_RATE_HZ
        if e - s < 2 * inner + 0.2e-6 * RF_RATE_HZ or s - 20 < inner or e + inner + 20 > ratio.size:
            continue
        plateau = ratio[int(math.ceil(s + inner)):int(math.floor(e - inner)) + 1]
        depth = 1.0 - float(np.median(plateau))
        # The depth proper needs a plateau clear of the band filter's
        # response to the edges (the steps of the mean level ring into the
        # carrier band for about a microsecond).
        guard = (reach_s[i] + DEPTH_GUARD_S) * RF_RATE_HZ
        if e - s >= DEPTH_MIN_DURATION_S * RF_RATE_HZ + 2 * reach_s[i] * RF_RATE_HZ:
            core = ratio[int(math.ceil(s + guard)):int(math.floor(e - guard)) + 1]
            plateau_depth = 1.0 - float(np.median(core))
        else:
            plateau_depth = None
        centre = int(round(0.5 * (s + e)))
        half = 1.0 - 0.5 * depth
        left, right = crossing(ratio, centre, half, -1), crossing(ratio, centre, half, +1)
        if left is None or right is None:
            continue
        event = {"index": int(i), "kind": c["kind"], "loss": c["loss"],
                 "start_s": starts[i], "end_s": ends[i],
                 "start_residual_s": (left - s) / RF_RATE_HZ,
                 "end_residual_s": (right - e) / RF_RATE_HZ,
                 "length_m": (right - left) / RF_RATE_HZ * speeds[i],
                 "chord_m": c["end_arc_m"] - c["start_arc_m"],
                 "depth": plateau_depth,
                 "expected_depth": 1.0 if c["loss"] == "modulation" else c["depth"]}
        if c["kind"] == "defocused":
            widths = []
            for step in (-1, +1):
                x90 = crossing(ratio, centre, 1.0 - 0.9 * depth, step)
                x10 = crossing(ratio, centre, 1.0 - 0.1 * depth, step)
                widths.append(abs(x10 - x90) / RF_RATE_HZ if None not in (x10, x90) else math.nan)
            event["edge_s"] = widths
            event["expected_edge_s"] = 2 * u90() * c["footprint_radius_m"] / speeds[i]
            event["distance_m"] = (np.mean(widths) * speeds[i] / (2 * u90())
                                   / footprint_radius(1.0))
            event["key_distance_m"] = c["distance_m"]
        events.append(event)
    return events


def spurious(ratio, starts, ends, reach_s, offset) -> float:
    """The largest |ratio − 1| outside every crossing's reach (and 10 µs from the ends)."""
    mask = np.ones(ratio.size, dtype=bool)
    guard = int(10e-6 * RF_RATE_HZ)
    mask[:guard] = mask[-guard:] = False
    for s, e, r in zip(starts, ends, reach_s):
        a = int(math.floor((s - r - ISOLATION_S) * RF_RATE_HZ + offset))
        b = int(math.ceil((e + r + ISOLATION_S) * RF_RATE_HZ + offset))
        mask[max(a, 0):max(min(b, ratio.size), 0)] = False
    return float(np.max(np.abs(ratio[mask] - 1.0))) if mask.any() else 0.0


# --- The map against the law ---------------------------------------------------------


def poisson_row(name, observed, expected):
    # Each defect can be crossed on both turns of the run: variance ≤ 2μ.
    z = (observed - expected) / math.sqrt(2 * expected)
    return {"class": name, "observed": observed, "expected": expected, "z": z,
            "pass": abs(z) <= SIGMA_LIMIT}


def check_map(crossings, track_length_m, rng):
    rows = []
    spots = [c for c in crossings if c["kind"] == "spot"]
    sample = size_law_sampler(SPOTS)
    n = 400000
    size = sample(rng.random(n))
    aspect = rng.uniform(*SPOTS["aspect_ratio"], n)
    width = aspect * size
    mean_width = float(np.mean(width))
    rows.append(poisson_row("spots", len(spots),
                            SPOTS["density_per_cm2"] * 1e4 * mean_width * track_length_m))
    # A crossing picks a spot with probability ∝ its width, and a track
    # uniform across it: chord = l·√(1 − v²), v uniform in [−1, 1].
    picked = rng.choice(n, size=n, p=width / width.sum())
    model = size[picked] * np.sqrt(1 - rng.uniform(-1, 1, n) ** 2)
    chords = np.array([c["end_arc_m"] - c["start_arc_m"] for c in spots])
    ks = stats.ks_2samp(chords, model)
    defects = {c["defect"]: c["loss"] for c in spots}
    k = sum(loss == "modulation" for loss in defects.values())
    share = SPOTS["modulation_share"]
    z_share = (k - len(defects) * share) / math.sqrt(len(defects) * share * (1 - share))
    a0, a1 = (math.radians(a) for a in SCRATCHES["angle_deg"])
    mean_sin = (math.cos(a0) - math.cos(a1)) / (a1 - a0)
    rows.append(poisson_row("scratches",
                            sum(c["kind"] == "scratch" for c in crossings),
                            SCRATCHES["count_per_side"] / PROGRAMME_AREA_M2
                            * np.mean(SCRATCHES["length_mm"]) * 1e-3 * mean_sin
                            * track_length_m))
    rows.append(poisson_row("defocused",
                            sum(c["kind"] == "defocused" for c in crossings),
                            DEFOCUSED["density_per_cm2"] * 1e4
                            * np.mean(DEFOCUSED["diameter_um"]) * 1e-6 * track_length_m))
    keys_ok = keys_hold(crossings)
    passed = (all(r["pass"] for r in rows) and ks.pvalue >= KS_P_LIMIT
              and abs(z_share) <= SIGMA_LIMIT and keys_ok)
    return {"counts": rows, "ks_statistic": float(ks.statistic), "ks_p": float(ks.pvalue),
            "spot_defects": len(defects), "modulation_defects": k,
            "modulation_share_z": z_share, "keys_hold": keys_ok, "pass": passed}


def within(value, low, high, slack=1e-9):
    return low * (1 - slack) <= value <= high * (1 + slack)


def keys_hold(crossings) -> bool:
    """Every crossed defect's sizes, angles, depths and footprint within the keys."""
    ok = True
    for c in crossings:
        if c["kind"] == "spot":
            ok &= within(c["length_m"] * 1e6, SPOTS["size_min_um"], SPOTS["size_max_um"])
            ok &= within(c["width_m"] / c["length_m"], *SPOTS["aspect_ratio"])
            ok &= within(c["depth"], *SPOTS["depth"])
        elif c["kind"] == "scratch":
            ok &= within(c["length_m"] * 1e3, *SCRATCHES["length_mm"])
            ok &= within(c["width_m"] * 1e6, *SCRATCHES["width_um"])
            ok &= within(abs(c["angle_deg"]), *SCRATCHES["angle_deg"])
            ok &= within(c["depth"], *SCRATCHES["depth"])
        else:
            ok &= within(c["length_m"] * 1e6, *DEFOCUSED["diameter_um"])
            ok &= within(c["distance_m"] * 1e3, *DEFOCUSED["distance_mm"])
            ok &= within(c["depth"], *DEFOCUSED["depth"])
            ok &= abs(c["footprint_radius_m"] / footprint_radius(c["distance_m"]) - 1) < 1e-9
    return bool(ok)


def longest_chords():
    """D4: the longest chord along the track of each class."""
    return {"spot": SPOTS["size_max_um"] * 1e-6,
            "scratch": SCRATCHES["width_um"][1] * 1e-6
            / math.sin(math.radians(SCRATCHES["angle_deg"][0])),
            "defocused": DEFOCUSED["diameter_um"][1] * 1e-6
            + 2 * footprint_radius(DEFOCUSED["distance_mm"][1] * 1e-3)}


# --- The check -----------------------------------------------------------------------


def run_checks(runner, profile, geometry, cvbs) -> tuple[dict, list]:
    """Runs the defect checks and returns (results, [(check name, passed)])."""
    std = profile.std
    mechanics = {"eccentricity_um": profile.eccentricity_um, **TIME_BASE_ERROR}
    print("ld-creator: disc defects", flush=True)
    capture = {"profile": "domesday_duplicator", "level_fraction": CHECK_LEVEL_FRACTION}
    clean = runner.disc("cav_080_defects_clean", cvbs, 0, geometry, "domesday_duplicator", [],
                        blocks={"playback_mechanics": mechanics, "rf_capture": capture},
                        frames=FRAMES)
    defect = runner.disc("cav_080_defects", cvbs, 0, geometry, "domesday_duplicator",
                         ["disc_replicator"],
                         blocks={"playback_mechanics": mechanics, "rf_capture": capture,
                                 "disc_replicator": {"defects": DEFECTS}},
                         frames=FRAMES)
    checks, results = [], {}
    crossings = read_crossings(str(defect.taps["disc_replicator"]) + ".defects.csv")
    duration = FRAMES * geometry.revolution_s

    # The truth file.
    version, columns, rows = read_truth(defect.directory / "rf.dropouts.meta")
    expected = expected_truth(crossings, std.name, 0)
    truth_ok = (version == 5 and columns == ["cvbs_file_id", "frame_id", "sample_start",
                                             "sample_count", "severity"]
                and rows == expected)
    results["truth"] = {"user_version": version, "rows": len(rows),
                        "expected_rows": len(expected), "same": rows == expected,
                        "pass": truth_ok}
    checks.append(("Disc defects: the dropout truth in the extension's schema, its rows those "
                   "of the crossings", truth_ok))

    # Playback times of the crossings, and of the truth rows.
    rate, per_frame, origin = D1_CLOCK[std.name]
    truth_spans = []
    for _, frame, start, count, _ in rows:
        n = frame * per_frame + start
        truth_spans.append(((n - 0.5 + origin) / rate, (n + count - 0.5 + origin) / rate))
    truth_spans = sorted(truth_spans)
    # Merge the rows split at a frame boundary.
    merged = []
    for s, e in truth_spans:
        if merged and s <= merged[-1][1] + 1e-12:
            merged[-1][1] = max(merged[-1][1], e)
        else:
            merged.append([s, e])
    starts = playback_time([c["start_time_s"] for c in crossings], geometry, mechanics)
    ends = playback_time([c["end_time_s"] for c in crossings], geometry, mechanics)
    speeds = np.array([float(geometry.speed(c["start_time_s"])) for c in crossings])
    reach_s = np.array([c["footprint_radius_m"] / v if c["kind"] == "defocused" else 0.0
                        for c, v in zip(crossings, speeds)])

    ratio = envelope_ratio(defect, clean, std.carrier_band_hz)
    offset = common_offset(ratio, [(s * RF_RATE_HZ, e * RF_RATE_HZ,
                                    1.0 if c["loss"] == "modulation" else c["depth"])
                                   for s, e, c in zip(starts, ends, crossings)])
    events = measure_events(ratio, crossings, starts, ends, reach_s, speeds, offset)
    # The truth row of each event, at playback time; the delay the median.
    for ev in events:
        c = crossings[ev["index"]]
        mid = 0.5 * (c["start_time_s"] + c["end_time_s"])
        row = min(merged, key=lambda span: abs(0.5 * (span[0] + span[1]) - mid))
        ev["truth_start_s"], ev["truth_end_s"] = (float(x) for x in
                                                  playback_time(row, geometry, mechanics))
        s_meas = ev["start_s"] + ev["start_residual_s"]
        e_meas = ev["end_s"] + ev["end_residual_s"]
        ev["truth_start_residual_s"] = s_meas - ev["truth_start_s"]
        ev["truth_end_residual_s"] = e_meas - ev["truth_end_s"]
    delay = float(np.median([ev[k] for ev in events
                             for k in ("truth_start_residual_s", "truth_end_residual_s")]))
    for ev in events:
        for k in ("start_residual_s", "end_residual_s", "truth_start_residual_s",
                  "truth_end_residual_s"):
            ev[k] -= delay
        # Without the time-base model, the same edge would be off by:
        ev["unmodelled_s"] = (crossings[ev["index"]]["start_time_s"] - ev["start_s"])

    worst_truth = max(abs(ev[k]) for ev in events
                      for k in ("truth_start_residual_s", "truth_end_residual_s"))
    worst_exact = max(abs(ev[k]) for ev in events for k in ("start_residual_s", "end_residual_s"))
    worst_unmodelled = max(abs(ev["unmodelled_s"]) for ev in events)
    by_kind = {k: sum(ev["kind"] == k for ev in events) for k in ("spot", "scratch", "defocused")}
    position_ok = worst_truth <= POSITION_TOLERANCE_S and all(by_kind.values())
    results["position"] = {"events": len(events), "by_kind": by_kind,
                           "offset_us": (offset / RF_RATE_HZ + delay) * 1e6,
                           "worst_truth_us": worst_truth * 1e6,
                           "worst_exact_us": worst_exact * 1e6,
                           "worst_unmodelled_us": worst_unmodelled * 1e6,
                           "pass": position_ok}
    checks.append(("Disc defects: each isolated dropout's ends at the truth's, carried through "
                   f"eccentricity and time-base error, within ±{POSITION_TOLERANCE_S * 1e6:g} µs",
                   position_ok))

    chords = longest_chords()
    length_errors = [abs(ev["length_m"] - ev["chord_m"]) / speeds[ev["index"]] for ev in events]
    deep = [ev for ev in events if ev["depth"] is not None]
    depth_errors = [abs(ev["depth"] - ev["expected_depth"]) for ev in deep]
    keys = {"spot": SPOTS, "scratch": SCRATCHES, "defocused": DEFOCUSED}
    in_keys = all(ev["chord_m"] <= chords[ev["kind"]] * (1 + 1e-9) for ev in events) and all(
        (ev["loss"] == "modulation" and ev["depth"] >= 1 - DEPTH_TOLERANCE)
        or within(ev["depth"], keys[ev["kind"]]["depth"][0] - DEPTH_TOLERANCE,
                  keys[ev["kind"]]["depth"][1] + DEPTH_TOLERANCE)
        for ev in deep)
    length_ok = (max(length_errors) <= 2 * POSITION_TOLERANCE_S and bool(deep)
                 and max(depth_errors) <= DEPTH_TOLERANCE and in_keys)
    results["length_depth"] = {"worst_length_us": max(length_errors) * 1e6,
                               "worst_depth": max(depth_errors),
                               "depth_events": len(deep),
                               "modulation_events": sum(ev["loss"] == "modulation"
                                                        for ev in deep),
                               "longest_chord_um": max(ev["chord_m"] for ev in events) * 1e6,
                               "d4_chords_um": {k: v * 1e6 for k, v in chords.items()},
                               "within_keys": in_keys, "pass": length_ok}
    checks.append(("Disc defects: lengths against the chords, depths against 1 − δ (0 for a "
                   f"modulation loss) within {DEPTH_TOLERANCE}, both within the keys", length_ok))

    defocused = [ev for ev in events if ev["kind"] == "defocused"
                 and all(math.isfinite(w) for w in ev["edge_s"])]
    edge_errors = [abs(w / ev["expected_edge_s"] - 1) for ev in defocused for w in ev["edge_s"]]
    distances_ok = all(within(ev["distance_m"] * 1e3, DEFOCUSED["distance_mm"][0] * 0.95,
                              DEFOCUSED["distance_mm"][1] * 1.05) for ev in defocused)
    edge_ok = bool(defocused) and max(edge_errors) <= DEFOCUSED_EDGE_TOLERANCE and distances_ok
    results["defocused_edge"] = {"events": len(defocused), "u90": u90(),
                                 "worst_relative": max(edge_errors) if edge_errors else math.nan,
                                 "distances_mm": [ev["distance_m"] * 1e3 for ev in defocused],
                                 "key_distances_mm": [ev["key_distance_m"] * 1e3
                                                      for ev in defocused],
                                 "pass": edge_ok}
    checks.append(("Disc defects: defocused edge 10–90 % against 2·u₉₀·ρ_f/v; z from it within "
                   "the keys", edge_ok))

    worst = spurious(ratio, starts, ends, reach_s, offset + delay * RF_RATE_HZ)
    rf = np.fromfile(defect.rf_path, dtype="<i2")
    clipped = int(np.count_nonzero((rf == END_CODES[0]) | (rf == END_CODES[1])))
    results["spurious"] = {"worst": worst, "clipped": clipped,
                           "pass": worst <= SPURIOUS_TOLERANCE and clipped == 0}
    checks.append(("Disc defects: no loss outside the crossings' reach, and no sample clipped",
                   results["spurious"]["pass"]))

    track_length = float(geometry.arc_length(duration))
    results["map"] = check_map(crossings, track_length, np.random.default_rng(1))
    results["map"]["track_length_m"] = track_length
    checks.append(("Disc defects: the map's crossings against the density, size and share laws",
                   results["map"]["pass"]))
    results["events"] = events
    return results, checks


def report(results) -> list:
    t, p, ld = results["truth"], results["position"], results["length_depth"]
    d, m = results["defocused_edge"], results["map"]
    yes = lambda ok: "yes" if ok else "NO"
    lines = ["", "## Disc defects (S9, S11)", "",
             f"Two CAV frames at {RADIUS_MM:g} mm with eccentricity and "
             f"{TIME_BASE_ERROR['time_base']['sinusoid']['us_pp']:g} µs p-p time-base error at "
             f"{TIME_BASE_ERROR['time_base']['sinusoid']['hz']:g} Hz; the carrier envelope with "
             "defects over that without.", "",
             f"- Truth: user_version {t['user_version']}, {t['rows']} rows "
             f"(rebuilt from the crossings: {t['expected_rows']}). Pass: {yes(t['pass'])}.",
             f"- Position: {p['events']} isolated dropouts ({p['by_kind']['spot']} spots, "
             f"{p['by_kind']['scratch']} scratches, {p['by_kind']['defocused']} defocused); "
             f"capture delay {p['offset_us']:.3f} µs; worst end against the truth "
             f"{p['worst_truth_us']:.3f} µs, against the exact crossing "
             f"{p['worst_exact_us']:.3f} µs; without the time-base model up to "
             f"{p['worst_unmodelled_us']:.2f} µs. Pass: {yes(p['pass'])}.",
             f"- Length and depth: worst length {ld['worst_length_us']:.3f} µs, worst depth "
             f"{ld['worst_depth']:.4f} over the {ld['depth_events']} of {DEPTH_MIN_DURATION_S * 1e6:g} µs "
             f"or more ({ld['modulation_events']} modulation losses); longest "
             f"chord {ld['longest_chord_um']:.1f} µm. Pass: {yes(ld['pass'])}.",
             f"- Defocused edge: {d['events']} dropouts, u₉₀ = {d['u90']:.4f}, worst "
             f"{d['worst_relative'] * 100:.2f} %. Pass: {yes(d['pass'])}.",
             f"- Outside every reach: worst |ratio − 1| {results['spurious']['worst']:.4f}; "
             f"{results['spurious']['clipped']} samples at the converter's end codes. "
             f"Pass: {yes(results['spurious']['pass'])}.", "",
             f"The map over {m['track_length_m']:.3f} m of track:", "",
             "| Class | Crossings | Expected | z | Pass |", "|---|---|---|---|---|"]
    for r in m["counts"]:
        lines.append(f"| {r['class']} | {r['observed']} | {r['expected']:.1f} | {r['z']:+.2f} "
                     f"| {yes(r['pass'])} |")
    lines += ["", f"Spot chords against the law: KS {m['ks_statistic']:.4f}, p = {m['ks_p']:.3f}. "
              f"Modulation share: {m['modulation_defects']} of {m['spot_defects']} spots, "
              f"z = {m['modulation_share_z']:+.2f}. Keys hold: {yes(m['keys_hold'])}."]
    return lines
