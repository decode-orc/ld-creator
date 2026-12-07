# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Survey the dropouts of real disc captures, NTSC and PAL.

For every catalogued capture (`capture_catalogue.py`), this script cuts a
longer excerpt at each of the catalogue's three positions (start, middle,
end). In each excerpt it then:

1. **Finds the dropouts** on the carrier envelope r(t): the envelope of the
   standard's carrier band (`rf_analysis.analytic_signal`), over its
   median in `REFERENCE_S` blocks. An event has three parts:
   - a core where r < `CORE_LEVEL`, with gaps shorter than `MERGE_GAP_S`
     merged;
   - a minimum below `DEPTH_LEVEL`;
   - a fill: at least `FILL_MIN` of the core is below the level. This
     rejects the chroma-rate ripple of saturated colour, whose dips are as
     short as a real dropout but come in trains at the subcarrier's period
     and rarely reach `DEPTH_LEVEL`.

   The event's extent runs out to where r recovers to `RECOVERY_LEVEL`. It
   counts only if r stays above `QUIET_LEVEL` for `GUARD_S` on each side,
   so it sits on a quiet part of the track. The density is then taken over
   the quiet part alone (`quiet_fraction`).
2. **Measures each event:**
   - its loss area ∫(1 − r)dt and its dip, 1 − min r;
   - its length L and depth δ, found by inverting the envelope's own
     response to a rectangular loss of length L and depth δ: the area is
     δ·A(L) and the dip δ·g(L), calibrated on a synthetic carrier
     (`EnvelopeResponse`);
   - its half-depth duration;
   - its fall and rise times (10–90 % of the dip);
   - for events no longer than `SPLIT_MAX_S`, the step of the baseband
     (the RF below the carrier band, below EFM and the audio carriers). It
     is given as k, the baseband loss area over the carrier loss area, in
     units of the carrier amplitude (D2's split, below).
3. **Places each event on the disc** from the line timing (`line_lock.py`):
   - its position in lines;
   - on CAV, its angle (one frame is one revolution) and its revolution;
   - its length along the track, from the radius and the rotation rate:
     CAV radius from the picture number, CLV radius and speed from the time
     code and the rotation rate (`capture_survey.py`);
   - its depth as V₃/V₁ in the terms of IEC 60857 §12.2.1 (Figure 17;
     IEC 60856 Figure 18), under the reading that the loss is a
     reflectivity loss.
4. **On CAV, links events on consecutive revolutions** at the same angle,
   within `link_tolerance`, into one defect. Each defect is classified:
   - *defocused*: soft-edged, with edges longer than `SOFT_EDGE_S`. A
     defect away from the information layer is out of focus, so its edge
     is the beam's footprint at its depth, not the focused spot. With the
     §11 optics (NA 0.40 in a substrate of index 1.525) the footprint's
     radius is z·tan(asin(NA/n)) at a distance z from the layer, and a
     straight edge crosses a uniform footprint from 10 % to 90 % in 1.37
     radii; so the edge time gives z (`defocus_distance_m`). Dirt on the
     surface, 1.225 mm from the layer, would give edges of about 0.46 mm;
   - *scratch*: three or more revolutions whose crossing moves along the
     track, or whose extent across the track is at least
     `SCRATCH_ASPECT` times its length along it;
   - *spot*: otherwise.

   A spot's size across the track is the number of revolutions it spans
   times the pitch. A scratch's angle to the track comes from its drift per
   revolution, and its width and length from that angle.

**The split (D2).** The mean photocurrent of the model is 1 − m/2 = 0.5 of
land (S11), and its carrier amplitude is HFMI/2 = 0.136. So a reflectivity
loss moves the baseband by −3.7 carrier amplitudes per unit of carrier loss,
and a modulation loss (the spot reads land) by +3.7. The player's RF
polarity and its gain below the carrier band are not known, so k gives the
split only up to that gain and sign. Its spread on one capture still shows
whether the events share one split.

The results:
- per capture and position, to `<output-dir>/survey.json`;
- the events of each excerpt, to `<output-dir>/events/<excerpt>.npz`;
- the tables, to `<output-dir>/survey.md`: a row per capture, the density
  per cm² by class, the size distributions along and across the track,
  depth and edge time, the split, §12.2.1's 100 µs bound, and the fit of
  Isailović's three size laws (`a·e^(−bx)`, `a/x²`, `a·e^(−b√x)`) to the
  spots' lengths along the track.

Excerpts and measurements already made are reused, so an interrupted run
resumes.

    nix develop "git+file://$PWD" --command python3 -E -B scripts/dropout_survey.py \\
        [--manifest build/captures/manifest.yaml] \\
        [--catalogue build/captures/catalogue/catalogue.json ...] \\
        [--output-dir build/captures/dropouts] [--frames 30] [--only <label substring> ...] \\
        [--jobs N] [--report-only]

Each capture takes about 40 s and 1.5 GB; cap a parallel run's memory
(`systemd-run --user --scope -p MemoryMax=12G -p MemorySwapMax=0`).

Imports nothing from ld-creator. Paths stay in the untracked outputs; the
tables name captures by catalogue label only.
"""

from __future__ import annotations

import argparse
import json
import math
import re
import sys
from concurrent.futures import ProcessPoolExecutor
from dataclasses import dataclass, field
from pathlib import Path

import numpy as np
from scipy import ndimage, optimize

import capture_catalogue as cat
import capture_survey as cs
import line_lock as ll
import reference_demod as rd
import rf_analysis as ra

RATE_HZ = rd.RF_RATE_HZ                  # the DomesdayDuplicator's 40 MSPS
SURVEY_FRAMES = 30                       # one second of NTSC, 1.2 s of PAL
PITCH_M = cs.PITCH_MM * 1e-3             # the CAV radius convention of capture_survey
EDGE_SKIP_S = 300e-6                     # events this close to an excerpt's ends are not measured

# Detection (see the module docstring).
REFERENCE_S = 256e-6                     # median blocks: four NTSC lines, over twice §12.2.1's bound
CORE_LEVEL = 0.5
DEPTH_LEVEL = 0.2                        # −14 dB
RECOVERY_LEVEL = 0.8
QUIET_LEVEL = 0.6
MERGE_GAP_S = 1e-6
FILL_MIN = 0.5
GUARD_S = 2e-6
MAX_EXTENSION_S = 100e-6                 # the extent's growth beyond the core, each side
AREA_MARGIN_S = 0.5e-6                   # the loss area's margin beyond the extent
SMOOTH_S = 0.1e-6                        # moving average for minima and levels
SOFT_EDGE_S = 1e-6                       # the focused spot crosses an edge in ~0.1 µs
SPLIT_MAX_S = 2e-6                       # events short against the baseband's coupling
SPLIT_WINDOW_S = 4e-6
SPLIT_CONTEXT_S = 50e-6
BLOCK = 1 << 22
BLOCK_PAD = 1 << 13

# The defocused footprint (§11 reference optics, S11 and S9 register rows).
NUMERICAL_APERTURE = 0.40                # S11.numerical_aperture, §11.1.2
SUBSTRATE_INDEX = 1.525                  # S9.substrate_index, Figure 1a
SUBSTRATE_THICKNESS_M = 1.225e-3         # S9.substrate_thickness, Figure 1a
FOOTPRINT_EDGE_RADII = 1.374             # 10–90 % of a straight edge across a uniform disc

# Linking and classification on CAV.
LINK_SLACK_S = 0.5e-6
SCRATCH_MIN_REVOLUTIONS = 3
SCRATCH_ASPECT = 5.0
SCRATCH_DRIFT_FRACTION = 0.5             # drift per revolution over the median length

# §12.2.1 and Figure 17 against the S11 model: land reads V₁ = 1, the mean
# photocurrent is 1 − m/2 with m = 1, and the carrier's peak-to-peak is the
# HFMI (register S11.hfmi). So the trough is V₃/V₁ = 1 − m/2 − HFMI/2.
MODEL_HFMI = 0.27142
NORMAL_V3_OVER_V1 = 1.0 - 0.5 - MODEL_HFMI / 2
IEC_DROPOUT_V3_OVER_V1 = 0.1             # IEC 60857 §12.2.1; IEC 60856 the same
IEC_DROPOUT_LENGTH_S = 100e-6            # §12.2.1, at playback speed
SPLIT_REFERENCE = (1.0 - 0.5) / (MODEL_HFMI / 2)   # 3.7 carrier amplitudes

LAW_MIN_SPOTS = 30


@dataclass(frozen=True)
class SurveyStandard:
    name: str                            # "NTSC" or "PAL"
    video: ra.VideoStandard
    lock: ll.LockStandard
    frame_rate_hz: float
    # The baseband's upper edge: below the analogue audio carriers (NTSC
    # 2.3 MHz; PAL 0.68 MHz, IEC 60856 §8). None where EFM fills it.
    baseband_hz: float


STANDARDS = {
    "NTSC": SurveyStandard("NTSC", ra.NTSC, ll.NTSC, 30000 / 1001, 1.5e6),
    "PAL": SurveyStandard("PAL", ra.PAL, ll.PAL, 25.0, 0.5e6),
}


# ---------------------------------------------------------------------------
# The envelope's response to a rectangular loss
# ---------------------------------------------------------------------------


class EnvelopeResponse:
    """The carrier envelope's area A(L, δ) and dip g(L, δ) for a loss of
    length L and depth δ, from a synthetic carrier at the blanking
    frequency, and their inversion: the (L, δ) whose area and dip match an
    event's.

    The envelope rings at a loss's edges. Below a full loss |z| folds the
    ringing back, below a partial one it does not, so the dip is not δ
    times a full loss's. Hence the grid in δ as well as L. A loss of a few
    carrier cycles also removes more or less energy as its edges fall on
    the carrier's peaks or zeros, so A and g are means over `PHASES`
    carrier phases. One event's L then scatters by about ±20 % and its δ by
    about ±0.1 below 0.5 µs; above 2 µs both are within a few per cent.
    """

    LENGTHS_SAMPLES = np.unique(np.round(np.geomspace(1, 8000, 120)).astype(int))
    DEPTHS = np.linspace(0.6, 1.0, 9)
    PHASES = 4
    RECORD = 1 << 14

    def __init__(self, standard: SurveyStandard, rate_hz: float = RATE_HZ):
        self.rate_hz = rate_hz
        self.LENGTHS_S = self.LENGTHS_SAMPLES / rate_hz
        n = self.RECORD
        t = np.arange(n) / rate_hz
        centre = n // 2
        # The envelope's minimum lies within the band's response of the gate.
        spread = int(round(0.2e-6 * rate_hz))
        shape = (self.LENGTHS_SAMPLES.size, self.DEPTHS.size)
        areas, dips, edges = np.zeros(shape), np.zeros(shape), np.zeros(shape)
        for phase in np.arange(self.PHASES) * 2 * np.pi / self.PHASES:
            carrier = np.cos(2 * np.pi * standard.video.blanking_hz * t + phase)
            for i, k in enumerate(self.LENGTHS_SAMPLES):
                inside = np.zeros(n)
                inside[centre - k // 2:centre - k // 2 + k] = 1.0
                for j, depth in enumerate(self.DEPTHS):
                    r = ra.carrier_envelope(carrier * (1 - depth * inside), rate_hz,
                                            standard.video.carrier_band_hz)
                    r = r / np.median(r)
                    m = measure_core(r, smooth(r, rate_hz), centre - k // 2 - spread,
                                     centre - k // 2 + k + spread, rate_hz)
                    areas[i, j] += m.area_s / self.PHASES
                    dips[i, j] += (1 - m.minimum) / self.PHASES
                    edges[i, j] += m.edge_s / self.PHASES
        # Area rises with L at each depth; kept strictly increasing for the
        # inversion.
        self.areas = np.maximum.accumulate(areas, axis=0)
        self.dips = np.clip(dips, 1e-9, 1.0)
        self.edge_floor_s = float(np.nanmedian(edges[self.LENGTHS_S > 2e-6, -1]))
        # The shortest full loss whose dip reaches DEPTH_LEVEL.
        reach = np.flatnonzero(self.dips[:, -1] >= 1 - DEPTH_LEVEL)
        self.shortest_detected_s = float(self.LENGTHS_S[reach[0]]) if reach.size else math.inf

    def invert(self, area_s: float, dip: float) -> tuple[float, float]:
        """(L in seconds, δ) of an event: at each depth of the grid, the L
        whose area is the event's; then the depth whose dip at that L is
        the event's, and L at that depth."""
        if area_s <= 0 or dip <= 0:
            # Noise outweighs a dip too short to resolve.
            return math.nan, math.nan
        log_l = np.log(self.LENGTHS_S)
        lengths = np.array([np.interp(area_s, self.areas[:, j], log_l)
                            for j in range(self.DEPTHS.size)])
        predicted = np.array([np.interp(lengths[j], log_l, self.dips[:, j])
                              for j in range(self.DEPTHS.size)])
        order = np.argsort(predicted)
        depth = float(np.interp(dip, predicted[order], self.DEPTHS[order]))
        length = float(np.exp(np.interp(depth, self.DEPTHS, lengths)))
        return length, depth


def smooth(r: np.ndarray, rate_hz: float) -> np.ndarray:
    width = max(1, int(round(SMOOTH_S * rate_hz)))
    return ndimage.uniform_filter1d(r, width, mode="nearest") if width > 1 else r


def edge_times(rs: np.ndarray, i_min: int, rate_hz: float) -> tuple[float, tuple[float, float]]:
    """(mean edge, (fall, rise)) of the dip whose minimum is at `i_min` in a
    smoothed ratio: each edge from 90 % to 10 % of the dip, found by
    searching outward from the minimum. NaN where an edge is not crossed
    inside the record."""
    dip = 1 - rs[i_min]
    hi, lo = 1 - 0.1 * dip, 1 - 0.9 * dip
    left = rs[:i_min + 1]
    above = np.flatnonzero(left > hi)
    fall = math.nan
    if above.size:
        below = np.flatnonzero(left[above[-1]:] < lo)
        if below.size:
            fall = below[0] / rate_hz
    right = rs[i_min:]
    above = np.flatnonzero(right > hi)
    rise = math.nan
    if above.size:
        below = np.flatnonzero(right[:above[0]] < lo)
        if below.size:
            rise = (above[0] - below[-1]) / rate_hz
    vals = [v for v in (fall, rise) if not math.isnan(v)]
    return (float(np.mean(vals)) if vals else math.nan), (fall, rise)


@dataclass
class CoreMeasures:
    start: int                           # extent, samples [start, end)
    end: int
    minimum: float
    area_s: float
    half_depth_s: float
    edge_s: float
    fall_s: float
    rise_s: float


def measure_core(r: np.ndarray, rs: np.ndarray, a: int, b: int,
                 rate_hz: float = RATE_HZ) -> CoreMeasures:
    """The measures of the dip whose core is [a, b): its extent (out to
    RECOVERY_LEVEL, at most MAX_EXTENSION_S beyond the core), minimum,
    loss area over the extent ± AREA_MARGIN_S, half-depth duration and
    edges. Detection and the calibration share it."""
    reach = int(round(MAX_EXTENSION_S * rate_hz))
    margin = int(round(AREA_MARGIN_S * rate_hz))
    ea, eb = a, b
    while ea > a - reach and ea > 0 and rs[ea - 1] < RECOVERY_LEVEL:
        ea -= 1
    while eb < b + reach and eb < rs.size and rs[eb] < RECOVERY_LEVEL:
        eb += 1
    i_min = a + int(np.argmin(rs[a:b]))
    minimum = float(rs[i_min])
    dip = 1 - minimum
    w0, w1 = max(0, i_min - reach), min(rs.size, i_min + reach)
    edge, (fall, rise) = edge_times(rs[w0:w1], i_min - w0, rate_hz)
    return CoreMeasures(
        start=ea, end=eb, minimum=minimum,
        area_s=float(np.sum(1 - r[max(0, ea - margin):eb + margin], dtype=np.float64)) / rate_hz,
        half_depth_s=float(np.sum(rs[ea:eb] < 1 - dip / 2)) / rate_hz,
        edge_s=edge, fall_s=fall, rise_s=rise)


# ---------------------------------------------------------------------------
# Events
# ---------------------------------------------------------------------------


def median_reference(envelope: np.ndarray, block: int) -> np.ndarray:
    """Block medians of the envelope, interpolated between block centres."""
    n_blocks = max(1, envelope.size // block)
    medians = np.median(envelope[:n_blocks * block].reshape(n_blocks, block), axis=1)
    centres = (np.arange(n_blocks) + 0.5) * block
    return np.interp(np.arange(envelope.size), centres, medians).astype(np.float32)


def envelope_ratio(rf: np.ndarray, standard: SurveyStandard,
                   rate_hz: float = RATE_HZ) -> tuple[np.ndarray, np.ndarray]:
    """(r, reference): the carrier envelope over its block median, computed
    in overlapping blocks so a long excerpt needs little memory."""
    env = np.empty(rf.size, dtype=np.float32)
    start = 0
    while start < rf.size:
        a = max(0, start - BLOCK_PAD)
        b = min(rf.size, start + BLOCK + BLOCK_PAD)
        z = ra.carrier_envelope(np.asarray(rf[a:b], dtype=np.float64), rate_hz,
                                standard.video.carrier_band_hz)
        stop = min(rf.size, start + BLOCK)
        env[start:stop] = z[start - a:stop - a]
        start = stop
    reference = median_reference(env, max(1, int(round(REFERENCE_S * rate_hz))))
    ratio = env / np.maximum(reference, np.finfo(np.float32).tiny)
    return ratio, reference


@dataclass
class Event:
    start: int                           # extent, samples [start, end)
    end: int
    core_start: int
    core_end: int
    minimum: float
    area_s: float
    half_depth_s: float
    edge_s: float
    fall_s: float
    rise_s: float
    length_s: float = 0.0                # inverted (EnvelopeResponse)
    depth: float = 0.0
    split_k: float = math.nan
    position_lines: float = math.nan


@dataclass
class Detection:
    events: list
    quiet_fraction: float
    rejected_fill: int
    rejected_guard: int


def find_events(r: np.ndarray, rate_hz: float = RATE_HZ) -> Detection:
    """The events of a ratio r (module docstring, step 1), and the share of
    the record quiet enough to find one."""
    rs = smooth(r, rate_hz)
    merge = max(1, int(round(MERGE_GAP_S * rate_hz)))
    guard = max(1, int(round(GUARD_S * rate_hz)))
    skip = int(round(EDGE_SKIP_S * rate_hz))
    core = ndimage.binary_closing(rs < CORE_LEVEL, structure=np.ones(merge, dtype=bool))
    labels, _ = ndimage.label(core)
    quiet = ndimage.minimum_filter1d(rs, 2 * guard + 1) > QUIET_LEVEL
    events, rejected_fill, rejected_guard = [], 0, 0
    for sl in ndimage.find_objects(labels):
        a, b = sl[0].start, sl[0].stop
        if a < skip or b > rs.size - skip:
            continue
        seg = rs[a:b]
        if seg.min() >= DEPTH_LEVEL:
            continue
        if np.mean(seg < CORE_LEVEL) < FILL_MIN:
            rejected_fill += 1
            continue
        m = measure_core(r, rs, a, b, rate_hz)
        left, right = rs[max(0, m.start - guard):m.start], rs[m.end:m.end + guard]
        if (left.size and left.min() <= QUIET_LEVEL) or (right.size and right.min() <= QUIET_LEVEL):
            rejected_guard += 1
            continue
        quiet[max(0, m.start - guard):m.end + guard] = True
        events.append(Event(start=m.start, end=m.end, core_start=a, core_end=b, minimum=m.minimum,
                            area_s=m.area_s, half_depth_s=m.half_depth_s, edge_s=m.edge_s,
                            fall_s=m.fall_s, rise_s=m.rise_s))
    return Detection(events, float(quiet[skip:rs.size - skip].mean()) if rs.size > 2 * skip else 0.0,
                     rejected_fill, rejected_guard)


def baseband_split(rf: np.ndarray, event: Event, carrier_amplitude: float, carrier_loss_s: float,
                   standard: SurveyStandard, rate_hz: float = RATE_HZ) -> float:
    """k: the baseband's loss area over the carrier's, in carrier
    amplitudes (the module docstring's split). The carrier's loss area is
    δ·L in capture seconds, from the inversion: the envelope's own area is
    shrunk by its band, the baseband's is not."""
    context = int(round(SPLIT_CONTEXT_S * rate_hz))
    window = int(round(SPLIT_WINDOW_S * rate_hz))
    a, b = event.start - context, event.end + context
    if a < 0 or b > rf.size:
        return math.nan
    x = np.asarray(rf[a:b], dtype=np.float64)
    x = x - x.mean()
    f = np.fft.rfftfreq(x.size, 1 / rate_hz)
    edge = 0.2 * standard.baseband_hz
    base = np.fft.irfft(np.fft.rfft(x) * rd.raised_cosine_band(f, -1.0, standard.baseband_hz, edge),
                        x.size)
    ea, eb = event.start - a, event.end - a
    lo, hi = ea - window // 2, eb + window // 2
    around = np.concatenate((base[lo - 2 * window:lo - window // 2], base[hi + window // 2:hi + 2 * window]))
    baseline = float(np.median(around))
    baseband_area = float(np.sum(base[lo:hi] - baseline))
    if carrier_loss_s <= 0 or carrier_amplitude <= 0:
        return math.nan
    return baseband_area / (carrier_loss_s * rate_hz * carrier_amplitude)


# ---------------------------------------------------------------------------
# Defects: linking on consecutive CAV revolutions, and their classes
# ---------------------------------------------------------------------------


@dataclass
class Defect:
    members: list                        # indices into the excerpt's events
    revolutions: int
    open: bool                           # touches the excerpt's first or last revolution
    drift_s: float                       # crossing's move per revolution, playback seconds
    kind: str = "spot"


def link_revolutions(positions: np.ndarray, lengths: np.ndarray, period: float,
                     slack: float, first: float, last: float) -> list:
    """Chains of events on consecutive revolutions at the same angle.

    `positions` and `lengths` (event centres and extents) and `period` (one
    revolution) share a unit; `slack` is added to half the two lengths to
    make the tolerance. Each event joins at most one chain; a successor is
    the nearest event one period on within tolerance. `first` and `last`
    bound the record, to mark chains that may run past it.
    """
    order = np.argsort(positions)
    pos, lens = positions[order], lengths[order]
    successor = -np.ones(pos.size, dtype=np.int64)
    taken = np.zeros(pos.size, dtype=bool)
    for i in range(pos.size):
        target = pos[i] + period
        lo = np.searchsorted(pos, target - period / 4)
        hi = np.searchsorted(pos, target + period / 4)
        best, best_d = -1, math.inf
        for j in range(lo, hi):
            if taken[j]:
                continue
            d = abs(pos[j] - target)
            if d <= 0.5 * (lens[i] + lens[j]) + slack and d < best_d:
                best, best_d = j, d
        if best >= 0:
            successor[i] = best
            taken[best] = True
    chains = []
    for i in range(pos.size):
        if taken[i]:
            continue
        chain = [i]
        while successor[chain[-1]] >= 0:
            chain.append(int(successor[chain[-1]]))
        chains.append(chain)
    out = []
    for chain in chains:
        p = pos[chain]
        drift = float(np.polyfit(np.arange(len(chain)), p, 1)[0] - period) if len(chain) >= 2 else 0.0
        is_open = bool(p[0] - period < first or p[-1] + period > last)
        out.append(Defect(members=[int(order[k]) for k in chain], revolutions=len(chain),
                          open=is_open, drift_s=drift))
    return out


def classify(defect: Defect, lengths_m: np.ndarray, edges_s: np.ndarray, pitch_m: float,
             speed_m_s: float) -> str:
    """"defocused", "scratch" or "spot" (module docstring, step 4)."""
    edges = edges_s[defect.members]
    edges = edges[~np.isnan(edges)]
    if edges.size and np.median(edges) > SOFT_EDGE_S:
        return "defocused"
    if defect.revolutions >= SCRATCH_MIN_REVOLUTIONS:
        along = float(np.median(lengths_m[defect.members]))
        across = defect.revolutions * pitch_m
        drift_m = abs(defect.drift_s) * speed_m_s
        if drift_m > SCRATCH_DRIFT_FRACTION * along or across >= SCRATCH_ASPECT * along:
            return "scratch"
    return "spot"


def defocus_distance_m(edge_s: float, speed_m_s: float) -> float:
    """Distance from the information layer of a defect whose edge takes
    `edge_s` (10–90 %) at `speed_m_s`: the edge is 1.37 footprint radii,
    and the radius is z·tan(asin(NA/n))."""
    tan_half_angle = math.tan(math.asin(NUMERICAL_APERTURE / SUBSTRATE_INDEX))
    return edge_s * speed_m_s / (FOOTPRINT_EDGE_RADII * tan_half_angle)


def scratch_geometry(defect: Defect, lengths_m: np.ndarray, pitch_m: float,
                     speed_m_s: float) -> dict:
    """Angle to the track (degrees), width and length (µm) of a scratch:
    its crossing moves `drift` along the track per pitch across it."""
    drift_m = abs(defect.drift_s) * speed_m_s
    angle = math.atan2(pitch_m, drift_m)
    along = float(np.median(lengths_m[defect.members]))
    return {"angle_deg": math.degrees(angle), "width_um": along * math.sin(angle) * 1e6,
            "length_um": defect.revolutions * pitch_m / math.sin(angle) * 1e6,
            "open": defect.open}


def density_per_cm2(count: int, quiet_fraction: float, track_length_m: float,
                    pitch_m: float) -> float:
    """Defects per cm² of the quiet track scanned: track length × pitch."""
    area_cm2 = quiet_fraction * track_length_m * pitch_m * 1e4
    return count / area_cm2 if area_cm2 > 0 else math.nan


# ---------------------------------------------------------------------------
# Isailović's size laws (§6.6), fitted by maximum likelihood above x_min
# ---------------------------------------------------------------------------


def _exp_sqrt_log_tail(b, x):
    """log ∫_x^∞ e^(−b√u) du = log(2·e^(−b√x)·(√x/b + 1/b²))."""
    s = np.sqrt(x)
    return np.log(2.0) - b * s + np.log(s / b + 1 / b ** 2)


def fit_size_laws(x: np.ndarray, x_min) -> dict:
    """Each law as a density truncated below each sample's own detection
    limit x_min (a scalar or one per sample): its parameter, log-likelihood,
    AIC and the Kolmogorov–Smirnov distance of the samples' probability
    integral transform from uniform; and the law with the lowest AIC."""
    x = np.asarray(x, dtype=float)
    x_min = np.broadcast_to(np.asarray(x_min, dtype=float), x.shape)
    keep = x >= x_min
    x, x_min = x[keep], x_min[keep]
    n = x.size
    out: dict = {"n": int(n), "x_min_um": (float(x_min.min()), float(x_min.max())) if n else None}
    if n < 2:
        return out

    def ks(survival_ratio):
        # u = 1 − S(x)/S(x_min) is uniform on [0, 1] under the law.
        u = np.sort(1 - survival_ratio)
        return float(max(np.max(np.arange(1, n + 1) / n - u), np.max(u - np.arange(n) / n)))

    # a·e^(−bx): memoryless, so b = n/Σ(x − x_min).
    excess = float(np.sum(x - x_min))
    b_exp = n / max(excess, 1e-12)
    ll_exp = n * math.log(b_exp) - b_exp * excess
    out["exponential"] = {"b": b_exp, "loglik": ll_exp, "aic": 2 - 2 * ll_exp,
                          "ks": ks(np.exp(-b_exp * (x - x_min)))}
    # a/x²: no free parameter.
    ll_pow = float(np.sum(np.log(x_min)) - 2 * np.sum(np.log(x)))
    out["inverse_square"] = {"loglik": ll_pow, "aic": -2 * ll_pow, "ks": ks(x_min / x)}
    # a·e^(−b√x).
    sq = float(np.sum(np.sqrt(x)))

    def nll(b):
        return b * sq + float(np.sum(_exp_sqrt_log_tail(b, x_min)))

    res = optimize.minimize_scalar(nll, bounds=(1e-6, 1e3), method="bounded",
                                   options={"xatol": 1e-9})
    b_sq = float(res.x)
    out["exp_sqrt"] = {"b": b_sq, "loglik": -float(res.fun), "aic": 2 + 2 * float(res.fun),
                       "ks": ks(np.exp(_exp_sqrt_log_tail(b_sq, x) - _exp_sqrt_log_tail(b_sq, x_min)))}
    out["best"] = min(("exponential", "inverse_square", "exp_sqrt"), key=lambda k: out[k]["aic"])
    return out


# ---------------------------------------------------------------------------
# One excerpt
# ---------------------------------------------------------------------------


def clv_seconds(code) -> float | None:
    if not isinstance(code, str):
        return None
    m = re.match(r"^(\d+):(\d\d):(\d\d)$", code)
    if not m:
        return None
    h, mi, s = map(int, m.groups())
    return 3600 * h + 60 * mi + s


def measure_excerpt(path: Path, standard: SurveyStandard, fmt: str, catalogue_excerpt: dict,
                    frames: int, response: EnvelopeResponse, efm: bool) -> tuple[dict, dict]:
    """(summary, event arrays) of one excerpt."""
    rf = np.memmap(path, dtype="<i2", mode="r")
    numbers, times = ll.line_timing(rf, standard.lock, sync_only=True)
    if numbers.size < 2 * standard.lock.lines_per_frame:
        return {"error": "no line timing"}, {}
    spacing = np.diff(times) / np.diff(numbers)
    line_capture_s = float(np.median(spacing))
    # Capture seconds to playback seconds.
    playback = standard.lock.line_s / line_capture_s
    duration_s = (times[-1] - times[0]) * playback
    summary: dict = {"samples": int(rf.size), "playback_scale": playback}
    if fmt == "CAV":
        picture = catalogue_excerpt.get("first_picture")
        if picture is None:
            return {"error": "no picture number"}, {}
        radius_m = cs.cav_radius_mm(picture + frames / 2) * 1e-3
        rotation_hz = standard.frame_rate_hz
    else:
        code = clv_seconds(catalogue_excerpt.get("clv_time"))
        f_capture = cs.rotation_hz(path, standard=standard.name.lower())
        if code is None or f_capture is None:
            return {"error": "no CLV time code or rotation rate"}, {}
        rotation_hz = f_capture / playback
        radius_mm, _ = cs.clv_radius_mm(code + duration_s / 2, rotation_hz)
        radius_m = radius_mm * 1e-3
    speed = 2 * math.pi * radius_m * rotation_hz
    summary.update({"radius_mm": radius_m * 1e3, "speed_m_s": speed, "rotation_hz": rotation_hz,
                    "duration_s": duration_s, "revolutions": duration_s * rotation_hz,
                    "track_length_m": duration_s * speed})

    r, reference = envelope_ratio(rf, standard)
    detection = find_events(r)
    events = detection.events
    to_s = playback / RATE_HZ                     # samples to playback seconds
    for e in events:
        length, depth = response.invert(e.area_s, 1 - e.minimum)
        e.length_s, e.depth = length * playback, depth
        centre = 0.5 * (e.start + e.end) / RATE_HZ
        e.position_lines = float(np.interp(centre, times, numbers.astype(float)))
        if not efm and (e.end - e.start) / RATE_HZ <= SPLIT_MAX_S:
            e.split_k = baseband_split(rf, e, float(reference[e.start]), length * depth, standard)
    summary.update({"quiet_fraction": detection.quiet_fraction, "events": len(events),
                    "rejected_fill": detection.rejected_fill,
                    "rejected_guard": detection.rejected_guard})

    n = len(events)
    arrays = {
        "start": np.array([e.start for e in events], dtype=np.int64),
        "end": np.array([e.end for e in events], dtype=np.int64),
        "minimum": np.array([e.minimum for e in events]),
        "area_s": np.array([e.area_s * playback for e in events]),
        "length_s": np.array([e.length_s for e in events]),
        "depth": np.array([e.depth for e in events]),
        "core_s": np.array([(e.core_end - e.core_start) * to_s for e in events]),
        "extent_s": np.array([(e.end - e.start) * to_s for e in events]),
        "half_depth_s": np.array([e.half_depth_s * playback for e in events]),
        "edge_s": np.array([e.edge_s * playback for e in events]),
        "fall_s": np.array([e.fall_s * playback for e in events]),
        "rise_s": np.array([e.rise_s * playback for e in events]),
        "split_k": np.array([e.split_k for e in events]),
        "position_lines": np.array([e.position_lines for e in events]),
    }
    arrays["length_um"] = arrays["length_s"] * speed * 1e6
    arrays["v3_over_v1"] = (1 - arrays["depth"]) * NORMAL_V3_OVER_V1
    lpf = standard.lock.lines_per_frame
    arrays["angle_deg"] = (arrays["position_lines"] - numbers[0]) % lpf / lpf * 360 if fmt == "CAV" \
        else np.full(n, np.nan)

    kinds = np.array(["spot"] * n, dtype=object)
    defects = []
    if fmt == "CAV" and n:
        line_s = standard.lock.line_s
        defects = link_revolutions(arrays["position_lines"], arrays["extent_s"] / line_s, lpf,
                                   LINK_SLACK_S / line_s, float(numbers[0]), float(numbers[-1]))
        for d in defects:
            d.drift_s *= line_s
            d.kind = classify(d, arrays["length_um"] * 1e-6, arrays["edge_s"], PITCH_M, speed)
    else:
        # CLV (and anything unlinked): one defect per event.
        for i in range(n):
            d = Defect(members=[i], revolutions=1, open=False, drift_s=0.0)
            d.kind = "defocused" if arrays["edge_s"][i] > SOFT_EDGE_S else "spot"
            defects.append(d)
    for d in defects:
        kinds[d.members] = d.kind
    arrays["kind"] = kinds.astype(str)

    summary["defects"] = {k: sum(1 for d in defects if d.kind == k) for k in ("spot", "scratch", "defocused")}
    summary["density_per_cm2"] = {k: density_per_cm2(v, detection.quiet_fraction,
                                                     summary["track_length_m"], PITCH_M)
                                  for k, v in summary["defects"].items()}
    summary["events_per_frame"] = n / max(duration_s * standard.frame_rate_hz, 1e-9)
    spots = [d for d in defects if d.kind == "spot"]
    summary["spot_along_um"] = [float(np.max(arrays["length_um"][d.members])) for d in spots]
    summary["spot_across_um"] = [d.revolutions * PITCH_M * 1e6 for d in spots] if fmt == "CAV" else []
    summary["spot_open"] = [d.open for d in spots]
    summary["scratches"] = [scratch_geometry(d, arrays["length_um"] * 1e-6, PITCH_M, speed)
                            for d in defects if d.kind == "scratch"]
    defocused = [d for d in defects if d.kind == "defocused"]
    summary["defocused_along_um"] = [float(np.max(arrays["length_um"][d.members])) for d in defocused]
    summary["defocused_distance_mm"] = [
        defocus_distance_m(float(np.nanmedian(arrays["edge_s"][d.members])), speed) * 1e3
        for d in defocused]
    summary["detection_limit_um"] = response.shortest_detected_s * speed * 1e6
    summary["longest_extent_us"] = float(arrays["core_s"].max() * 1e6) if n else 0.0
    return summary, arrays


# ---------------------------------------------------------------------------
# Captures and the report
# ---------------------------------------------------------------------------


def load_catalogues(paths) -> dict:
    out = {}
    for p in paths:
        if Path(p).exists():
            for label, entry in json.loads(Path(p).read_text()).items():
                out.setdefault(label, entry)
    return out


def survey_capture(label: str, source: str, entry: dict, out_dir: Path, cache: dict,
                   frames: int, responses: dict, log) -> dict:
    s = cat.summarise(entry)
    result = cache.get(label, {})
    if not s.get("usable") or s.get("standard") not in STANDARDS or s.get("format") not in ("CAV", "CLV"):
        result["skipped"] = f"standard {s.get('standard')}, format {s.get('format')}"
        cache[label] = result
        return result
    result.pop("skipped", None)
    standard = STANDARDS[s["standard"]]
    result.update({"standard": s["standard"], "format": s["format"], "efm": bool(s.get("efm"))})
    result.setdefault("excerpts", {})
    for name, ex in entry.get("excerpts", {}).items():
        if name in result["excerpts"] or "error" in ex:
            continue
        if not ex.get("standard"):
            result["excerpts"][name] = {"error": "not locked in the catalogue"}
            continue
        path = out_dir / "excerpts" / f"{cat.slug(label)}_{name}.s16"
        log(f"  {name}: cut {frames} frames at {ex['capture_frame']}")
        if not cat.cut(source, ex["capture_frame"], frames, path, s["standard"]):
            result["excerpts"][name] = {"error": "ld-cut gave no samples"}
            continue
        summary, arrays = measure_excerpt(path, standard, s["format"], ex, frames,
                                          responses[s["standard"]], result["efm"])
        if arrays:
            events_dir = out_dir / "events"
            events_dir.mkdir(parents=True, exist_ok=True)
            np.savez_compressed(events_dir / f"{cat.slug(label)}_{name}.npz", **arrays)
        result["excerpts"][name] = summary
        log(f"  {name}: {summary.get('events', summary.get('error'))} events")
    cache[label] = result
    return result


def _pct(values, q):
    v = np.asarray([x for x in values if x is not None and not math.isnan(x)], dtype=float)
    return float(np.percentile(v, q)) if v.size else math.nan


def capture_totals(result: dict, out_dir: Path, label: str) -> dict | None:
    """One capture's excerpts pooled."""
    ex = {k: v for k, v in result.get("excerpts", {}).items() if "error" not in v}
    if not ex:
        return None
    t: dict = {"radii_mm": [ex[k]["radius_mm"] for k in ("start", "middle", "end") if k in ex]}
    t["revolutions"] = sum(e["revolutions"] for e in ex.values())
    t["quiet"] = float(np.average([e["quiet_fraction"] for e in ex.values()],
                                  weights=[e["track_length_m"] for e in ex.values()]))
    t["events"] = sum(e["events"] for e in ex.values())
    t["events_per_frame"] = t["events"] / sum(e["duration_s"] * STANDARDS[result["standard"]].frame_rate_hz
                                              for e in ex.values())
    for k in ("spot", "scratch", "defocused"):
        count = sum(e["defects"][k] for e in ex.values())
        area = sum(e["quiet_fraction"] * e["track_length_m"] * PITCH_M * 1e4 for e in ex.values())
        t[f"{k}_count"] = count
        t[f"{k}_per_cm2"] = count / area if area > 0 else math.nan
    along = sum((e["spot_along_um"] for e in ex.values()), [])
    limits = sum(([e["detection_limit_um"]] * len(e["spot_along_um"]) for e in ex.values()), [])
    across = sum((e["spot_across_um"] for e in ex.values()), [])
    t["along_um"] = (_pct(along, 50), _pct(along, 90), max(along) if along else math.nan)
    t["across_um"] = (_pct(across, 50), max(across) if across else math.nan)
    t["scratches"] = sum((e["scratches"] for e in ex.values()), [])
    t["defocused_along_um"] = sum((e["defocused_along_um"] for e in ex.values()), [])
    t["defocused_distance_mm"] = sum((e["defocused_distance_mm"] for e in ex.values()), [])
    t["detection_limit_um"] = max(e["detection_limit_um"] for e in ex.values())
    t["longest_us"] = max(e["longest_extent_us"] for e in ex.values())
    depth, edge, k, v31 = [], [], [], []
    for name in ex:
        f = out_dir / "events" / f"{cat.slug(label)}_{name}.npz"
        if f.exists():
            a = np.load(f, allow_pickle=False)
            depth += list(a["depth"])
            edge += list(a["edge_s"][a["kind"] != "defocused"] * 1e6)
            k += list(a["split_k"])
            v31 += list(a["v3_over_v1"])
    t["depth"] = (_pct(depth, 10), _pct(depth, 50))
    t["edge_us"] = (_pct(edge, 50), _pct(edge, 90))
    kk = [x for x in k if not math.isnan(x)]
    t["split_k"] = (_pct(kk, 25), _pct(kk, 50), _pct(kk, 75), len(kk))
    t["laws"] = fit_size_laws(np.asarray(along), np.asarray(limits)) if len(along) >= LAW_MIN_SPOTS else None
    return t


def fmt(x, spec="{:.2g}"):
    if x is None or (isinstance(x, float) and math.isnan(x)):
        return "—"
    return spec.format(x)


def write_report(path: Path, cache: dict, labels, out_dir: Path) -> None:
    lines = []
    for std in ("NTSC", "PAL"):
        rows = [(lb, capture_totals(cache[lb], out_dir, lb)) for lb in labels
                if lb in cache and cache[lb].get("standard") == std]
        rows = [(lb, t) for lb, t in rows if t]
        if not rows:
            continue
        lines += [f"## {std}", "",
                  "| Capture | Format | Radii (mm) | Revolutions | Quiet | Events per frame | Spots per cm² | Scratches | Defocused per cm² | Longest (µs) | §12.2.1 100 µs |",
                  "|---|---|---|---|---|---|---|---|---|---|---|"]
        for lb, t in rows:
            lines.append(
                f"| {lb} | {cache[lb]['format']} | {' / '.join(f'{r:.0f}' for r in t['radii_mm'])} | "
                f"{t['revolutions']:.0f} | {t['quiet']:.0%} | {fmt(t['events_per_frame'])} | "
                f"{fmt(t['spot_per_cm2'])} | {t['scratch_count']} | {fmt(t['defocused_per_cm2'])} | "
                f"{t['longest_us']:.1f} | {'met' if t['longest_us'] <= IEC_DROPOUT_LENGTH_S * 1e6 else 'exceeded'} |")
        lines += ["",
                  "| Capture | Spot along (µm) median / p90 / max | Spot across (µm) median / max | Depth δ p10 / median | Edge (µs) median / p90 | Defocused along (µm) / from layer (mm), medians | Split k p25 / median / p75 (n) | Best law (n) |",
                  "|---|---|---|---|---|---|---|---|"]
        for lb, t in rows:
            law = t["laws"]
            best = f"{law['best'].replace('_', ' ')} ({law['n']})" if law and "best" in law else "too few spots"
            a, c = t["along_um"], t["across_um"]
            k = t["split_k"]
            lines.append(
                f"| {lb} | {fmt(a[0])} / {fmt(a[1])} / {fmt(a[2])} | {fmt(c[0])} / {fmt(c[1])} | "
                f"{fmt(t['depth'][0])} / {fmt(t['depth'][1])} | {fmt(t['edge_us'][0])} / {fmt(t['edge_us'][1])} | "
                f"{fmt(_pct(t['defocused_along_um'], 50))} / {fmt(_pct(t['defocused_distance_mm'], 50))} | "
                f"{fmt(k[0])} / {fmt(k[1])} / {fmt(k[2])} ({k[3]}) | {best} |")
        scratches = [(lb, sc) for lb, t in rows for sc in t["scratches"]]
        if scratches:
            lines += ["", "| Capture | Scratch angle to the track (°) | Width (µm) | Length (µm) | Runs past the excerpt |",
                      "|---|---|---|---|---|"]
            for lb, sc in scratches:
                lines.append(f"| {lb} | {sc['angle_deg']:.1f} | {sc['width_um']:.2g} | {sc['length_um']:.3g} | "
                             f"{'yes' if sc['open'] else 'no'} |")
        fits = [(lb, t["laws"]) for lb, t in rows if t["laws"] and "best" in t["laws"]]
        if fits:
            lines += ["", "| Capture | n | x_min (µm), per excerpt | a·e^(−bx): b, ΔAIC, KS | a/x²: ΔAIC, KS | a·e^(−b√x): b, ΔAIC, KS |",
                      "|---|---|---|---|---|---|"]
            for lb, law in fits:
                best = law[law["best"]]["aic"]
                e, p, q = law["exponential"], law["inverse_square"], law["exp_sqrt"]
                lines.append(f"| {lb} | {law['n']} | {law['x_min_um'][0]:.2f}–{law['x_min_um'][1]:.2f} | {e['b']:.3g}, {e['aic'] - best:.1f}, {e['ks']:.3f} | "
                             f"{p['aic'] - best:.1f}, {p['ks']:.3f} | {q['b']:.3g}, {q['aic'] - best:.1f}, {q['ks']:.3f} |")
        skipped = [lb for lb in labels if lb in cache and cache[lb].get("standard") == std
                   and not capture_totals(cache[lb], out_dir, lb)]
        if skipped:
            lines += ["", "Not measured: " + "; ".join(skipped) + "."]
        lines.append("")
    skipped = [f"{lb} ({cache[lb]['skipped']})" for lb in labels if lb in cache and "skipped" in cache[lb]]
    if skipped:
        lines += ["Skipped: " + "; ".join(skipped) + ".", ""]
    path.write_text("\n".join(lines))


_WORKER_RESPONSES: dict = {}


def _survey_worker(job: tuple) -> tuple[str, dict, list]:
    """One capture in a worker process: (label, result, log lines). The
    calibration is built once per process."""
    label, source, entry, out_dir, previous, frames = job
    if not _WORKER_RESPONSES:
        _WORKER_RESPONSES.update({k: EnvelopeResponse(v) for k, v in STANDARDS.items()})
    lines = [label]
    cache = {label: previous} if previous else {}
    result = survey_capture(label, source, entry, out_dir, cache, frames, _WORKER_RESPONSES,
                            lines.append)
    return label, result, lines


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--manifest", type=Path, default=Path("build/captures/manifest.yaml"))
    ap.add_argument("--catalogue", type=Path, nargs="+",
                    default=[Path("build/captures/catalogue/catalogue.json"),
                             Path("build/captures/catalogue_pal/catalogue.json")])
    ap.add_argument("--output-dir", type=Path, default=Path("build/captures/dropouts"))
    ap.add_argument("--frames", type=int, default=SURVEY_FRAMES)
    ap.add_argument("--only", nargs="+", default=None, help="label substrings; any may match")
    ap.add_argument("--jobs", type=int, default=1,
                    help="captures surveyed at once (about 1.5 GB each)")
    ap.add_argument("--report-only", action="store_true")
    args = ap.parse_args(argv)

    manifest = cat.read_manifest(args.manifest)
    catalogue = load_catalogues(args.catalogue)
    args.output_dir.mkdir(parents=True, exist_ok=True)
    cache_path = args.output_dir / "survey.json"
    cache = json.loads(cache_path.read_text()) if cache_path.exists() else {}
    labels = [lb for lb in manifest if args.only is None or any(o in lb for o in args.only)]

    if not args.report_only:
        for label in labels:
            if label not in catalogue:
                print(f"{label}: not in the catalogue", flush=True)
        jobs = [(lb, manifest[lb], catalogue[lb], args.output_dir, cache.get(lb), args.frames)
                for lb in labels if lb in catalogue]
        with ProcessPoolExecutor(max_workers=max(1, args.jobs)) as pool:
            for label, result, lines in pool.map(_survey_worker, jobs):
                print("\n".join(lines), flush=True)
                cache[label] = result
                cache_path.write_text(json.dumps(cache, indent=1, default=float))
    write_report(args.output_dir / "survey.md", cache, [lb for lb in manifest if lb in cache],
                 args.output_dir)
    return 0


if __name__ == "__main__":
    sys.exit(main())
