# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Stage-by-stage checks and RF occupancy survey, without ld-decode.

Plan Tasks 6.2 and 6.3, and the disc impairments of plan Phase 8. Runs the pinned videosynth and ld-creator on the
projects in scripts/projects/, with diagnostic taps, into
<build>/verification/, then checks each tap against its stage note using
rf_analysis.py. Writes results.md and results.json there, and exits with
status 1 if any check fails.

    nix develop "git+file://$PWD" --command python3 -E scripts/verify_stages.py

Options: --build-dir (default build), --skip-patterns (no Task 6.3 survey),
--skip-impairments (no Phase 8 checks), --skip-noise (no Phase 9 checks),
--skip-audio (no audio and EFM checks), --only-audio (only those),
--skip-defects (no disc defect checks, defect_checks.py).
"""

from __future__ import annotations

import argparse
import json
import math
import re
import subprocess
import sys
from dataclasses import dataclass
from pathlib import Path

import numpy as np

import audio_efm_checks
import defect_checks
import rf_analysis as ra
from scipy import special

REPO = Path(__file__).resolve().parents[1]
PROJECTS = REPO / "scripts" / "projects"

# --- Nominal model values, from the stage notes ---------------------------


@dataclass(frozen=True)
class Profile:
    """The checks' settings for one standard, each from its stage note.

    Levels are in the standard's D1 unit (IRE for NTSC, mV for PAL). Times
    of the windows and packets are from 0H of the line.
    """
    std: ra.VideoStandard
    vits_project: str  # in scripts/projects/
    patterns_project: str
    vits_cvbs: str  # what the projects write
    patterns_cvbs: str
    patterns: tuple  # the patterns project's frames, in order
    # S3 note: (MHz, nominal ns, tolerance ns), relative to 0.5 MHz, and the
    # realised delays the note records.
    s3_table: tuple
    s3_realised_ns: dict
    s3_band_hz: float  # magnitude checked to here
    s4_points_hz: tuple
    s7_budget_s: float  # S7 note: edge-time budget for S2 + S5 + S7
    overshoot_limits_hz: tuple  # S4 note: instantaneous carrier for an ideal step
    multiburst: tuple  # (MHz, start µs, end µs) of each packet
    multiburst_line: int
    clv_speeds: tuple
    eccentricity_um: float  # S10 note: just inside §4.19.1 at 55 mm
    surface_cnr_db: float  # puts the predicted video SNR at 55 mm near §12.2.2's 30 dB
    crosstalk_mhz: tuple  # inside the readout cut-off at 55 mm
    vlp830_mhz: tuple  # where the read RF has energy at 55 mm
    sync_half_lines: tuple  # (line, half) of the broad pulses
    sync_window_us: tuple  # inside each broad half-line
    blank_lines: tuple
    white_line: int
    white_window_us: tuple
    pilot_window_us: tuple = ()  # inside each blank line's pilot burst (PAL)


NTSC = Profile(
    std=ra.NTSC,
    vits_project="vits_videosynth.yaml",
    patterns_project="patterns_videosynth.yaml",
    vits_cvbs="vits.cvbs",
    patterns_cvbs="patterns.cvbs",
    patterns=("BLACK", "75_BARS", "SMPTE_BARS_001", "PLUGE", "GREY_5H_STEP",
              "LUMA_RAMP", "LEGAL_RAMP", "MULTIBURST", "LUMA_ZONE_PLATE",
              "CHROMA_ZONE_PLATE", "GREEN_MAGENTA_EDGES", "TARTAN", "PHOTO_BUTTERFLY"),
    # IEC 60857 §9.1.7.
    s3_table=((2.0, -15, 15), (3.0, -45, 15), (3.58, -80, 15), (4.0, -135, 30),
              (4.2, -200, 50)),
    s3_realised_ns={2.0: -15.6, 3.0: -46.3, 3.58: -81.7, 4.0: -141.1, 4.2: -193.2},
    s3_band_hz=4.2e6,  # plan Task 3.2
    s4_points_hz=(0.1e6, 0.5e6, 1e6, 2e6, 3e6, ra.NTSC.fsc_hz, 4.2e6, 5e6, 6e6),
    s7_budget_s=4e-12,
    overshoot_limits_hz=(4.78e6, 12.15e6),
    # fcc-multiburst on line 18 (videosynth's VITS definition).
    multiburst=((0.5, 18.2, 26.7), (1.25, 28.2, 34.2), (2.0, 35.2, 40.2),
                (3.0, 41.2, 46.2), (ra.NTSC.fsc_hz / 1e6, 47.2, 52.2), (4.1, 53.2, 58.2)),
    multiburst_line=18,
    clv_speeds=(10.1, 11.4),
    eccentricity_um=51.7,  # IEC 60857 §4.19.1 binds first at 55 mm
    surface_cnr_db=55.0,
    crosstalk_mhz=(6.0, 7.0, 8.0, 9.0, 10.0, 11.0),
    vlp830_mhz=(6.0, 8.0, 9.0, 10.0, 11.0),
    # Broad pulses of field 1 lines 4–6 and field 2 lines 267–268.
    sync_half_lines=tuple((n, h) for n in (4, 5, 6, 267, 268) for h in (0, 1)),
    sync_window_us=(3.0, 24.0),
    blank_lines=tuple(range(10, 17)) + tuple(range(273, 280)),
    white_line=17,  # NTC-7 white bar, 12–30 µs
    white_window_us=(15.0, 27.0),
)

PAL = Profile(
    std=ra.PAL,
    vits_project="pal_vits_videosynth.yaml",
    patterns_project="pal_patterns_videosynth.yaml",
    vits_cvbs="pal_vits.cvbs",
    patterns_cvbs="pal_patterns.cvbs",
    patterns=("BLACK", "75_BARS", "SMPTE_BARS", "PLUGE", "GREY_5H_STEP",
              "LUMA_RAMP", "LEGAL_RAMP", "MULTIBURST", "LUMA_ZONE_PLATE",
              "CHROMA_ZONE_PLATE", "GREEN_MAGENTA_EDGES", "TARTAN", "PHOTO_BUTTERFLY"),
    # IEC 60856 §9.1.6 and Figure 11.
    s3_table=((2.0, -10, 15), (3.0, -35, 15), (4.0, -85, 20), (4.43, -135, 20),
              (4.8, -200, 50)),
    s3_realised_ns={2.0: -9.4, 3.0: -34.7, 4.0: -86.1, 4.43: -136.4, 4.8: -198.4},
    s3_band_hz=5.5e6,  # PAL plan Task 1.5, decision 3
    s4_points_hz=(0.1e6, 0.5e6, 1e6, 2e6, 3e6, 3.75e6, ra.PAL.fsc_hz, 5e6, 5.5e6, 6e6),
    s7_budget_s=2.6e-12,  # S7 note, PAL section (±7 mV)
    # S4 note, PAL section: pilot trough to white and back.
    overshoot_limits_hz=(1.957e6, 12.357e6),
    # laserdisc-multiburst on line 20: IEC 60856 Figure 8's packets, at the
    # times measured on videosynth's output.
    multiburst=((0.5, 24.0, 28.0), (1.3, 30.0, 35.0), (2.3, 36.0, 41.0),
                (4.2, 42.0, 47.0), (4.8, 48.0, 53.0), (5.8, 54.0, 60.0)),
    multiburst_line=20,
    clv_speeds=(8.4, 9.5),  # IEC 60856 §4.7
    eccentricity_um=51.8,  # IEC 60856 §4.19.1 at 55 mm: 51.84 µm (S10 note)
    surface_cnr_db=63.0,  # S9 note, PAL section: 62.6 dB for 30 dB at 55 mm
    # The readout cut-off at 55 mm is 10.92 MHz (S11 note, PAL section).
    crosstalk_mhz=(5.0, 6.0, 7.0, 8.0, 9.0),
    vlp830_mhz=(5.0, 6.0, 7.0, 8.0, 9.0),
    # Broad pulses: lines 1–2 and the first half of 3, the second half of
    # 313 and lines 314–315; each half-line's pilot burst ends 4.1 µs after
    # the edge (§9.1.2, Figure 6), and the pulse at 27.3 µs.
    sync_half_lines=((1, 0), (1, 1), (2, 0), (2, 1), (3, 0), (313, 1), (314, 0),
                     (314, 1), (315, 0), (315, 1)),
    sync_window_us=(6.5, 24.5),
    # §9.1.4: lines 6–18 and 319–331 are reserved for codes, at blanking
    # when unused; 16–18 and 329–331 are left out, and 6 and 319, which
    # follow the field-sync lines.
    blank_lines=tuple(range(7, 16)) + tuple(range(320, 329)),
    white_line=19,  # §9.1.3 line 19 (Figure 7): the white bar, 12–22 µs
    white_window_us=(15.0, 19.0),
    # §9.1.2, Figure 6a: the line-sync pilot burst ends 4.1 µs after the
    # edge, at least 12 periods; its middle, after S4's settling.
    pilot_window_us=(1.6, 3.6),
)

PROFILES = {"ntsc": NTSC, "pal": PAL}
P = NTSC  # the standard being checked; set by main()

# The reference crossings (Lagrange on φ alone) lose accuracy across the
# step to 0 IRE at the run's ends; S7 is checked away from them.
RUN_END_MARGIN_S = 1e-6

S3_MAGNITUDE_DB = 0.1  # plan Task 3.2, over the video band
# S4 note: (1 + s·t1)/(1 + s·t2), within 0.05 dB from 0.1 to 6 MHz (plan Task 3.3).
S4_MAGNITUDE_DB = 0.05
S5_TOLERANCE_HZ = 5e3  # plan Task 6.2

# S11 note: kernel transfer within 1.1e-4 of H from 110 cycles/mm.
S11_TRANSFER_BOUND = 1.1e-4

# S13 note: stop-band attenuation from 20 MHz.
CAPTURE_NYQUIST_HZ = 20e6
STOPBAND_DB = {"domesday_duplicator": 47.3, "ideal": 98.0}

PACKET_MARGIN_US = 1.0

TRACK_PITCH_UM = 1.6667
INNER_MM = 55.0
OUTER_MM = 144.99  # one frame must end at or inside 145 mm (§4.12 of both standards)


def line_start(n):
    return (n - 1) * P.std.line_period_s


def level_windows():
    """Constant-level windows of one frame: (name, level, [(t0, t1)...]).

    Times are from 0H of frame line 1. Sync tip: inside the broad pulses.
    Blanking: the blank VBI lines, 12–60 µs. White: the VITS white bar. The
    margins let S3's FIR (NTSC ±1.7 µs, PAL ±1.6 µs) and S4's relaxation
    (t₂) settle.
    """
    half = P.std.line_period_s / 2
    s0, s1 = (x * 1e-6 for x in P.sync_window_us)
    sync = [(line_start(n) + h * half + s0, line_start(n) + h * half + s1)
            for n, h in P.sync_half_lines]
    blank = [(line_start(n) + 12e-6, line_start(n) + 60e-6) for n in P.blank_lines]
    w0, w1 = (x * 1e-6 for x in P.white_window_us)
    white = [(line_start(P.white_line) + w0, line_start(P.white_line) + w1)]
    return [("sync tip", P.std.sync_level, sync), ("blanking", 0.0, blank),
            ("white", P.std.white_level, white)]


# --- Running the tools ---------------------------------------------------------


def run(command, log):
    log.write("$ " + " ".join(str(c) for c in command) + "\n")
    log.flush()
    subprocess.run([str(c) for c in command], check=True, stdout=log,
                   stderr=subprocess.STDOUT)


def tool_version(command) -> str:
    out = subprocess.run([str(c) for c in command] + ["--version"],
                         capture_output=True, text=True)
    return (out.stdout or out.stderr).strip().splitlines()[-1]


@dataclass
class Run:
    name: str
    directory: Path
    geometry: ra.DiscGeometry
    profile: str
    taps: dict

    def tap(self, stage):
        return ra.read_tap(self.taps[stage])

    @property
    def rf_path(self):
        return self.directory / "rf.s16"

    def hfmi(self) -> float:
        text = (self.directory / "rf.resolved.yaml").read_text()
        return float(re.search(r"^\s+hfmi: (\S+)$", text, re.M).group(1))


class Runner:
    def __init__(self, build_dir: Path, subdirectory: str = ""):
        self.out = build_dir / "verification" / subdirectory
        self.out.mkdir(parents=True, exist_ok=True)
        self.ld_creator = build_dir / "ld-creator"
        self.log = open(self.out / "runs.log", "w")

    def videosynth(self, project: Path) -> None:
        run(["videosynth", "--project", project, "--output-root", self.out],
            self.log)

    def disc(self, name, cvbs, frame, geometry, profile, stages, blocks=None,
             cutter_keys=None, frames=1, inputs=None) -> Run:
        directory = self.out / name
        (directory / "taps").mkdir(parents=True, exist_ok=True)
        taps = {s: directory / "taps" / s for s in stages}
        cutter = {"format": geometry.format,
                  "start_radius_mm": geometry.start_radius_m * 1e3,
                  "track_pitch_um": geometry.track_pitch_m * 1e6,
                  **(cutter_keys or {})}
        if geometry.format == "clv":
            cutter["linear_velocity_m_s"] = geometry.linear_velocity_m_s
        project = {
            "project": {"name": name, "description": "plan Task 6 verification run"},
            "input": {"video_path": str(cvbs), "first_frame": frame,
                      "frame_count": frames, **(inputs or {})},
            "disc_cutter": cutter,
            "rf_capture": {"profile": profile},
            "output": {"rf_path": str(directory / "rf.s16")},
            **({"diagnostics": {"taps": [{"stage": s, "path": str(p), "frame_count": frames}
                                         for s, p in taps.items()]}} if taps else {}),
            **(blocks or {}),
        }
        # JSON is a subset of YAML, so the project is written as JSON.
        path = directory / "project.yaml"
        path.write_text(json.dumps(project, indent=2) + "\n")
        run([self.ld_creator, "--project", path], self.log)
        return Run(name, directory, geometry, profile, taps)


def cav(radius_mm):
    return ra.DiscGeometry("cav", radius_mm * 1e-3, TRACK_PITCH_UM * 1e-6, standard=P.std)


def clv(velocity):
    return ra.DiscGeometry("clv", INNER_MM * 1e-3, TRACK_PITCH_UM * 1e-6, velocity, P.std)


# --- Checks (plan Task 6.2) --------------------------------------------------------


@dataclass
class Check:
    name: str
    passed: bool


def check_s5(d1, rf_run):
    """Carrier at sync tip, blanking and white, from φ, the photocurrent and the RF."""
    d3 = rf_run.tap("fm_phase_modulator")
    d8 = rf_run.tap("optical_readout")
    rf = ra.read_rf_s16(rf_run.rf_path, rf_run.profile)
    band = (2.5e6, 17e6)
    z8 = ra.unwrapped_phase(ra.analytic_signal(d8.samples, d8.rate_hz, band))
    zrf = ra.unwrapped_phase(ra.analytic_signal(rf, 40e6, band))
    rows, ok = [], True
    for name, ire, windows in level_windows():
        nominal = P.std.blanking_hz + P.std.hz_per_unit * ire
        worst = {"d1": 0.0, "d3": 0.0, "d8": 0.0, "rf": 0.0}
        for t0, t1 in windows:
            _, v = d1.window(t0, t1)
            worst["d1"] = max(worst["d1"], abs(v.mean() - ire), key=abs)
            t, phi = d3.window(t0, t1)
            dev = ra.phase_slope_frequency(t, phi) - nominal
            worst["d3"] = max(worst["d3"], dev, key=abs)
            t, _ = d8.window(t0, t1)
            n = np.arange(d8.index_of(t[0]), d8.index_of(t[0]) + t.size)
            dev = ra.phase_slope_frequency(t, z8[n]) - nominal
            worst["d8"] = max(worst["d8"], dev, key=abs)
            n = np.arange(math.ceil(t0 * 40e6), math.ceil(t1 * 40e6))
            dev = ra.phase_slope_frequency(n / 40e6, zrf[n]) - nominal
            worst["rf"] = max(worst["rf"], dev, key=abs)
        passed = all(abs(worst[k]) <= S5_TOLERANCE_HZ for k in ("d3", "d8", "rf"))
        ok &= passed
        rows.append({"level": name, "ire": ire, "windows": len(windows),
                     "nominal_hz": nominal, "d1_level_error_ire": worst["d1"],
                     "phase_error_hz": worst["d3"],
                     "photocurrent_error_hz": worst["d8"],
                     "rf_error_hz": worst["rf"], "pass": passed})
    return rows, ok


PILOT_HZ = 3.75e6  # IEC 60856 §9.1.2: 240 fH


def pilot_frequencies(d1_rate_hz):
    """240 fH and the 4fsc aliases of the pilot's odd harmonics.

    videosynth draws the pilot as a triangle (PAL plan Task 1.6), whose odd
    harmonics alias at 4fsc (to 6.48, 1.02 and 8.52 MHz, …). They are fitted
    jointly with the fundamental, so that they do not bias it.
    """
    out = []
    for h in range(1, 12, 2):
        f = (h * PILOT_HZ) % d1_rate_hz
        out.append(min(f, d1_rate_hz - f))
    return np.array(out)


def fit_components(t, v, frequencies, t_ref):
    """Least-squares mean and complex amplitudes c_i of Σ Re(c_i·e^{jω_i(t − t_ref)})."""
    w = 2 * np.pi * (t - t_ref)
    columns = [np.ones_like(t)]
    for f in frequencies:
        columns += [np.cos(w * f), np.sin(w * f)]
    s, *_ = np.linalg.lstsq(np.column_stack(columns), v, rcond=None)
    return s[0], s[1::2] - 1j * s[2::2]


def components_minimum(level, c, frequencies, t0, t1, t_ref):
    """Lowest value of the fitted waveform on a 0.1 ns grid over [t0, t1)."""
    t = np.arange(t0, t1, 0.1e-9)
    w = 2 * np.pi * (t - t_ref)
    x = level + np.real(np.exp(1j * np.outer(w, frequencies)) @ c)
    return float(x.min())


def check_pilot_burst(d1, d2b, d2c, d3):
    """PAL pilot burst (IEC 60856 §9.1.2) through S4 and S5.

    In the middle of each blank line's line-sync burst, the burst's
    components (pilot_frequencies) are fitted jointly. S4: the 240 fH
    amplitude on the video_pre_emphasis tap over its D1 amplitude, against
    |H(3.75 MHz)| of the analytic Figure 12 response. S5: the lowest
    instantaneous carrier, the minimum of the components fitted to φ's
    phase steps, against f_b + k times the minimum of the
    group_delay_predistorter tap's components each through the analytic H.
    Both minima are of continuous waveforms, so they do not depend on where
    the samples fall on the burst.
    """
    frequencies = pilot_frequencies(d1.rate_hz)
    gain = abs(s4_response(PILOT_HZ))
    rows, ok = [], True
    for n in P.blank_lines:
        t0 = line_start(n) + P.pilot_window_us[0] * 1e-6
        t1 = line_start(n) + P.pilot_window_us[1] * 1e-6
        level, c1 = fit_components(*d1.window(t0, t1), frequencies, t0)
        _, c2 = fit_components(*d2c.window(t0, t1), frequencies, t0)
        level_b, cb = fit_components(*d2b.window(t0, t1), frequencies, t0)
        through_s4 = cb * s4_response(frequencies)
        predicted = P.std.blanking_hz + P.std.hz_per_unit * components_minimum(
            level_b, through_s4, frequencies, t0, t1, t0)
        t, phi = d3.window(t0, t1)
        f = np.diff(phi) * d3.rate_hz / (2 * np.pi)
        level_f, cf = fit_components(t[:-1] + 0.5 / d3.rate_hz, f, frequencies, t0)
        lowest = components_minimum(level_f, cf, frequencies, t0, t1, t0)
        gain_error_db = 20 * math.log10(abs(c2[0]) / abs(c1[0]) / gain)
        passed = (abs(gain_error_db) <= S4_MAGNITUDE_DB
                  and abs(lowest - predicted) <= S5_TOLERANCE_HZ)
        ok &= passed
        rows.append({"line": n, "d1_amplitude": abs(c1[0]), "d1_level": level,
                     "gain_error_db": gain_error_db, "lowest_hz": lowest,
                     "predicted_lowest_hz": predicted, "pass": passed})
    return {"analytic_gain": gain, "rows": rows}, ok


def check_filter(x_tap, y_tap, magnitude_target, f_points):
    f, h, pxx = ra.transfer_function(x_tap.samples, y_tap.samples, x_tap.rate_hz)
    out = []
    for fp in f_points:
        avg = ra.band_average_response(f, h, pxx, fp, 20e3)
        out.append((fp, 20 * math.log10(abs(avg)) - magnitude_target(fp),
                    math.degrees(math.atan2(avg.imag, avg.real))))
    return f, h, pxx, out


def check_s3(d2a, d2b):
    f, h, pxx, mags = check_filter(
        d2a, d2b, lambda _: 0.0, np.arange(0.1e6, P.s3_band_hz + 1, 0.1e6))
    worst_mag = max((m for _, m, _ in mags), key=abs)
    ref = ra.group_delay_at(f, h, pxx, 0.5e6, 50e3)
    rows, ok = [], abs(worst_mag) <= S3_MAGNITUDE_DB
    for mhz, nominal, tol in P.s3_table:
        rel = (ra.group_delay_at(f, h, pxx, mhz * 1e6, 50e3) - ref) * 1e9
        passed = abs(rel - nominal) <= tol / 3
        ok &= passed
        rows.append({"mhz": mhz, "nominal_ns": nominal, "measured_ns": rel,
                     "note_realised_ns": P.s3_realised_ns[mhz],
                     "middle_third_ns": tol / 3, "pass": passed})
    return {"delay": rows, "worst_magnitude_db": worst_mag,
            "magnitude_pass": abs(worst_mag) <= S3_MAGNITUDE_DB}, ok


def s4_response(f):
    s = 2j * np.pi * f
    return (1 + s * P.std.video_t1_s) / (1 + s * P.std.video_t2_s)


def check_s4(d2b, d2c):
    points = list(P.s4_points_hz)
    t1, t2 = P.std.video_t1_s, P.std.video_t2_s
    f, h, pxx, mags = check_filter(
        d2b, d2c, lambda fp: 20 * math.log10(abs(s4_response(fp))), points)
    ok = True
    rows = []
    for (fp, mag_err, phase_deg) in mags:
        analytic = s4_response(fp)
        tau = ra.group_delay_at(f, h, pxx, fp, 50e3) * 1e9
        w = 2 * np.pi * fp
        # τ = −d(arg H)/dω for arg H = atan(ωt1) − atan(ωt2).
        tau_analytic = -(t1 / (1 + (w * t1) ** 2) - t2 / (1 + (w * t2) ** 2)) * 1e9
        passed = abs(mag_err) <= S4_MAGNITUDE_DB
        ok &= passed
        rows.append({"mhz": fp / 1e6,
                     "analytic_db": 20 * math.log10(abs(analytic)),
                     "magnitude_error_db": mag_err,
                     "phase_error_deg": phase_deg - math.degrees(np.angle(analytic)),
                     "group_delay_ns": tau, "analytic_group_delay_ns": tau_analytic,
                     "pass": passed})
    # Input content at 6 MHz, relative to the spectrum's peak.
    content_db = 10 * math.log10(
        ra.band_average_response(f, pxx, pxx, 6e6, 20e3).real / pxx.max())
    return {"points": rows, "input_level_6mhz_db": content_db}, ok


def check_s7(r: Run):
    d3 = r.tap("fm_phase_modulator")
    d4 = r.tap("recording_limiter").records
    phi = d3.samples
    # S7 note, bracketing: crossing k lies in the interval with
    # φ_m < (k + ½)π ≤ φ_m+1, so the run holds k with φ_0 < (k + ½)π ≤ φ_end.
    first_k = math.floor(phi[0] / math.pi - 0.5) + 1
    last_k = math.floor(phi[-1] / math.pi - 0.5)
    expected_count = last_k - first_k + 1
    targets = (np.arange(d4.size) + first_k + 0.5) * np.pi
    reference = ra.phase_crossings(phi, d3.rate_hz, d3.t0, targets)
    t = d4["time_s"]
    end = d3.t0 + (phi.size - 1) / d3.rate_hz
    interior = (t > d3.t0 + RUN_END_MARGIN_S) & (t < end - RUN_END_MARGIN_S)
    error = np.abs(t - reference)[interior]
    k = np.arange(d4.size) + first_k
    # Pit where cos φ > 0: entered at φ = (2n + 1.5)π, left at (2n + 0.5)π.
    expected_polarity = np.where(k % 2 == 0, -1, 1)
    polarity_ok = bool(np.all(d4["polarity"] == expected_polarity))
    # The tap ends at the frame's last whole Fm sample, so edges after it
    # cannot be checked from φ; the count covers t ≤ the last sample.
    checked = int(np.count_nonzero(t <= end))
    passed = (checked == expected_count and polarity_ok
              and float(error.max()) <= P.s7_budget_s)
    return {"edges": checked, "expected_edges": expected_count,
            "edges_after_last_sample": int(d4.size) - checked,
            "polarity_ok": polarity_ok,
            "max_error_ps": float(error.max()) * 1e12,
            "rms_error_ps": float(np.sqrt(np.mean(error ** 2))) * 1e12,
            "pass": passed}, passed


def check_s8(r: Run):
    d4 = r.tap("recording_limiter").records
    d5 = r.tap("disc_cutter").records
    t = d4["time_s"]
    ds = d5["arc_length_m"] - r.geometry.arc_length(t)
    dr = d5["radius_m"] - r.geometry.radius(t)
    dt = np.abs(ds) / r.geometry.speed(t)
    passed = (bool(np.all(d5["polarity"] == d4["polarity"]))
              and float(dt.max()) <= P.s7_budget_s)
    return {"max_arc_error_nm": float(np.abs(ds).max()) * 1e9,
            "max_radius_error_nm": float(np.abs(dr).max()) * 1e9,
            "max_time_equivalent_ps": float(dt.max()) * 1e12, "pass": passed}, passed


def check_s11_depth(r: Run, transfer=None, contrast=None, dc_gain=1.0):
    """Harmonics of D8 against (2/π)·m·|H(V)|; `transfer` replaces H.

    With pit geometry, `contrast` is m and the mean is 1 − m·G₀/2.
    """
    transfer = transfer or ra.readout_transfer_spatial
    d3 = r.tap("fm_phase_modulator")
    d8 = r.tap("optical_readout")
    h802 = ra.readout_transfer_spatial(P.std.hfmi_reference_per_m)
    m = contrast if contrast is not None else r.hfmi() / (4 / math.pi * h802)
    tolerance = 2 / math.pi * m * S11_TRANSFER_BOUND
    rows, ok = [], True
    for name, _, windows in level_windows():
        worst = {"h1": 0.0, "h3": 0.0, "mean": 0.0}
        sample = None
        for t0, t1 in windows:
            t, phi = d3.window(t0, t1)
            f = ra.phase_slope_frequency(t, phi)
            tm = 0.5 * (t0 + t1)
            v = float(r.geometry.speed(tm))
            spatial = f / v
            predicted1 = 2 / math.pi * m * transfer(spatial)
            predicted3 = 2 / (3 * math.pi) * m * transfer(3 * spatial)
            ts, x = d8.window(t0, t1)
            amps, mean = ra.fit_harmonics(ts, x, f)
            worst["h1"] = max(worst["h1"], amps[1] - predicted1, key=abs)
            worst["h3"] = max(worst["h3"], amps[3] - predicted3, key=abs)
            worst["mean"] = max(worst["mean"], mean - (1 - m * dc_gain / 2), key=abs)
            if sample is None:
                sample = (float(r.geometry.radius(tm)) * 1e3, v, f, spatial,
                          predicted1, amps[1], predicted3, amps[3])
        passed = all(abs(worst[k]) <= tolerance for k in worst)
        ok &= passed
        rows.append({"run": r.name, "level": name,
                     "radius_mm": sample[0], "speed_m_s": sample[1],
                     "carrier_mhz": sample[2] / 1e6,
                     "cycles_per_mm": sample[3] / 1e3,
                     "nu_over_fc": sample[3] * ra.READOUT_WAVELENGTH_M / (2 * 0.40),
                     "predicted_fundamental": sample[4], "measured_fundamental": sample[5],
                     "predicted_third": sample[6], "measured_third": sample[7],
                     "worst_fundamental_error": worst["h1"],
                     "worst_third_error": worst["h3"],
                     "worst_mean_error": worst["mean"],
                     "tolerance": tolerance, "pass": passed})
    return rows, ok


# --- Phase-pit readout (plan Task 10.1) ---------------------------------------

# The phase-pit renderer's accuracy (S11 note, "Phase-pit readout"): the
# harmonics within 1e-4 of land, the slowly varying level within 2e-4.
PHASE_PIT_HARMONIC_BOUND = 1e-4
PHASE_PIT_MEAN_BOUND = 2e-4
PRODUCTION_PIT_UM = 0.4  # PTR 40 and 42


def check_s11_phase_pit(r: Run, width_m: float, wall_run_m: float):
    """Mean and harmonics 1–3 of D8 against rf_analysis.phase_pit_train."""
    d3 = r.tap("fm_phase_modulator")
    d8 = r.tap("optical_readout")
    rows, ok = [], True
    for name, _, windows in level_windows():
        t0, t1 = windows[0]
        t, phi = d3.window(t0, t1)
        f = ra.phase_slope_frequency(t, phi)
        v = float(r.geometry.speed(0.5 * (t0 + t1)))
        harmonics, mean, _, _ = ra.phase_pit_train(f / v, width_m, wall_run_m)
        predicted = [2 * abs(harmonics[n]) if n < len(harmonics) else 0.0 for n in (1, 2, 3)]
        worst = {"h": 0.0, "mean": 0.0}
        measured = None
        for w0, w1 in windows:
            ts, x = d8.window(w0, w1)
            amps, level = ra.fit_harmonics(ts, x, f)
            for n in (1, 2, 3):
                worst["h"] = max(worst["h"], amps[n] - predicted[n - 1], key=abs)
            worst["mean"] = max(worst["mean"], level - mean, key=abs)
            if measured is None:
                measured = (amps[1], amps[2], amps[3], level)
        passed = (abs(worst["h"]) <= PHASE_PIT_HARMONIC_BOUND and
                  abs(worst["mean"]) <= PHASE_PIT_MEAN_BOUND)
        ok &= passed
        rows.append({"run": r.name, "level": name, "cycles_per_mm": f / v / 1e3,
                     "predicted": predicted + [mean], "measured": list(measured),
                     "worst_harmonic_error": worst["h"], "worst_mean_error": worst["mean"],
                     "pass": passed})
    return rows, ok


# --- Disc impairments (plan Phase 8) -----------------------------------------

# Phase 8 verification settings: each at (or just inside) its IEC limit.
CUTTING_SPOT_UM = 0.6  # BBC RD 1986/01 §3.6, as FWHM
EXPOSURE_THRESHOLD = 0.4  # off the US 4,456,914 half-peak rule, so edges move
FOCUS_UM = 1.3  # IEC 60857 and IEC 60856 §11.3.2 at 110 mm diameter
TANGENTIAL_TILT_MRAD = 10.0  # IEC 60857 and IEC 60856 §11.3.1
PIT_WIDTH_UM = 0.8  # PTR 33
WALL_ANGLE_DEG = 45.0  # US 4,230,915
# The Phase 8 and 9 pit-geometry checks are of the linear model; with pit
# geometry the default is the phase-pit model (plan Task 10.1).
LINEAR = {"model": "linear"}


def check_s10_eccentricity(r: Run, eccentricity_m: float):
    """Playback timing of D7 against D4 (S10 note, plan Task 8.1).

    The carrier is read at f·(dt/dτ); for successive pit starts the ratio
    Δt/Δτ − 1 is fitted with a sinusoid at the rotation rate, whose
    amplitude the note derives as e/r. The playback time error τ − t swings
    by 2r·asin(e/r)/v peak to peak.
    """
    d4 = r.tap("recording_limiter").records
    d7 = r.tap("playback_mechanics").records
    same = d4.size == d7.size and bool(np.all(d4["polarity"] == d7["polarity"]))
    t = d4["time_s"]
    tau = d7["playback_time_s"]
    starts = d4["polarity"] == 1
    ts, taus = t[starts], tau[starts]
    ratio = np.diff(ts) / np.diff(taus) - 1
    mid = 0.5 * (taus[1:] + taus[:-1])
    w = 2 * math.pi / r.geometry.revolution_s
    design = np.column_stack([np.ones_like(mid), np.cos(w * mid), np.sin(w * mid)])
    coefficients, *_ = np.linalg.lstsq(design, ratio, rcond=None)
    amplitude = float(math.hypot(coefficients[1], coefficients[2]))
    radius = float(r.geometry.radius(0.0))
    predicted = eccentricity_m / radius
    error = tau - t
    swing = float(error.max() - error.min())
    predicted_swing = 2 * radius * math.asin(eccentricity_m / radius) / float(r.geometry.speed(0.0))
    passed = (same and abs(amplitude / predicted - 1) <= 0.01
              and abs(swing / predicted_swing - 1) <= 0.01)
    return {"edges": int(d7.size), "same_edges": same,
            "modulation": amplitude, "predicted_modulation": predicted,
            "carrier_shift_hz": amplitude * P.std.blanking_hz,
            "level_shift": amplitude * P.std.blanking_hz / P.std.hz_per_unit,
            "swing_us": swing * 1e6, "predicted_swing_us": predicted_swing * 1e6,
            "pass": passed}, passed


# The time-base spectrum's check run (S10 note, "Time-base spectrum"): three
# rotation harmonics, a 2nd linear in radius, the wander and a speed offset
# and drift, at magnitudes of the captures (metrics, Task 4.1).
SPECTRUM = {"time_base": {
    "rotation_harmonics": [{"order": 1, "us_pp": 3.8, "phase_deg": 60.0},
                           {"order": 2, "us_pp": 0.25, "us_pp_per_mm": 0.009,
                            "phase_deg": -40.0},
                           {"order": 3, "us_pp": 0.4, "phase_deg": 10.0}],
    "wander": {"ns_rms": 200.0, "low_hz": 0.5, "high_hz": 30.0, "slope": 2.0, "seed": 3},
    "speed_offset_ppm": 5.0, "speed_drift_ppm_per_s": 0.5}}
WANDER_LINES = 64
MASK64 = (1 << 64) - 1
SPLITMIX_GAMMA = 0x9E3779B97F4A7C15


def splitmix64_mix(z: int) -> int:
    """SplitMix64's output function (Steele, Lea & Flood 2014)."""
    z = ((z ^ (z >> 30)) * 0xBF58476D1CE4E5B9) & MASK64
    z = ((z ^ (z >> 27)) * 0x94D049BB133111EB) & MASK64
    return z ^ (z >> 31)


def wander_lines(w: dict) -> list:
    """(f_i, a_i, θ_i) of the wander as the S10 note states it: one line per
    bin equal in log f, its frequency and phase uniform draws of the
    SplitMix64 stream keyed by the seed, a_i² ∝ f_i^−α·Δf_i, Σ a_i²/2 = σ²."""
    key = splitmix64_mix(w["seed"] & MASK64)

    def uniform(index):
        return (splitmix64_mix((key + (index + 1) * SPLITMIX_GAMMA) & MASK64) >> 11) * 2.0 ** -53

    edges = [w["low_hz"] * (w["high_hz"] / w["low_hz"]) ** (i / WANDER_LINES)
             for i in range(WANDER_LINES + 1)]
    lines = []
    for i in range(WANDER_LINES):
        f = edges[i] + uniform(2 * i) * (edges[i + 1] - edges[i])
        lines.append([f, f ** -w["slope"] * (edges[i + 1] - edges[i]), uniform(2 * i + 1)])
    scale = w["ns_rms"] * 1e-9 / math.sqrt(sum(0.5 * a for _, a, _ in lines))
    return [(f, math.sqrt(a) * scale, phase) for f, a, phase in lines]


def spectrum_offset(tau, geometry, time_base) -> np.ndarray:
    """t′(τ) − τ of the S10 note, independently of the implementation."""
    tau = np.asarray(tau, dtype=float)
    radius = geometry.radius(tau)
    turns = (radius - geometry.start_radius_m) / geometry.track_pitch_m
    offset = np.zeros_like(tau)
    for h in time_base["rotation_harmonics"]:
        a = (h["us_pp"] + h.get("us_pp_per_mm", 0.0) * (radius * 1e3 - 55.0)) * 1e-6
        offset += 0.5 * a * np.sin(2 * math.pi * (h["order"] * turns + h["phase_deg"] / 360))
    for f, a, phase in wander_lines(time_base["wander"]):
        offset += a * np.sin(2 * math.pi * (f * tau + phase))
    eps = time_base["speed_offset_ppm"] * 1e-6
    drift = time_base["speed_drift_ppm_per_s"] * 1e-6
    return offset + tau * (eps + 0.5 * drift * tau)


def check_s10_spectrum(r: Run, time_base: dict):
    """Playback timing of D7 against D4 with the time-base spectrum.

    With no eccentricity the spot reads the edge cut at t when t′(τ) = t,
    so t − τ is the note's offset at τ, edge by edge. Then the RF: the line
    timing of `line_lock.py`, fitted at the rotation rate's harmonics from
    frame line 1 by `timebase_spectrum.py`, must give each harmonic's
    amplitude and the note's phase φ_m = φ_k + 90°.
    """
    import line_lock as ll
    import timebase_spectrum as ts
    d4 = r.tap("recording_limiter").records
    d5 = r.tap("disc_cutter").records
    d7 = r.tap("playback_mechanics").records
    # D7 is selected by playback time, so with a speed offset it starts and
    # ends at other edges than D4: each D7 edge is found by its arc length,
    # which without eccentricity is the cut edge's own (D5, in D4's order).
    arc = d5["arc_length_m"]
    d7 = d7[(d7["arc_length_m"] >= arc[0]) & (d7["arc_length_m"] <= arc[-1])]
    index = np.searchsorted(arc, d7["arc_length_m"])
    same = (d4.size == d5.size
            and bool(np.all(d5["arc_length_m"][index] == d7["arc_length_m"]))
            and bool(np.all(d4["polarity"][index] == d7["polarity"])))
    tau = d7["playback_time_s"]
    measured = d4["time_s"][index] - tau
    predicted = spectrum_offset(tau, r.geometry, time_base)
    worst = float(np.max(np.abs(measured - predicted)))

    rf = np.memmap(r.rf_path, dtype="<i2", mode="r")
    numbers, times = ll.line_timing(rf, ll.STANDARDS["pal" if P is PAL else "ntsc"])
    # One frame is one revolution: too short to tell the wander from the
    # harmonics, so its predicted part (and the speed's) is taken out. A line
    # cut at t is read at τ = t − (t′(τ) − τ), so they are added back.
    rest = dict(time_base, rotation_harmonics=[])
    times = times + spectrum_offset(times, r.geometry, rest)
    # The RF's sample 0 is τ = 0, frame line 1 of the run: the disc angle's
    # origin.
    s = ts.analyse(numbers, times, rotation_hz=1.0 / r.geometry.revolution_s, harmonics=3,
                   line_s=P.std.line_period_s, origin_s=0.0)
    rows = []
    passed = same and worst < 1e-12
    for k, h in enumerate(time_base["rotation_harmonics"]):
        radius_mm = r.geometry.start_radius_m * 1e3
        a = h["us_pp"] + h.get("us_pp_per_mm", 0.0) * (radius_mm - 55.0)
        phase_error = (s.harmonics_frame_phase_deg[k] - (h["phase_deg"] + 90.0) + 180) % 360 - 180
        ok = abs(s.harmonics_us_pp[k] - a) <= 0.02 + 0.02 * a and abs(phase_error) <= 5.0
        passed &= ok
        rows.append({"order": h["order"], "us_pp": a, "measured_us_pp": s.harmonics_us_pp[k],
                     "phase_deg": h["phase_deg"], "measured_phase_deg": s.harmonics_frame_phase_deg[k],
                     "phase_error_deg": phase_error, "pass": ok})
    return {"edges": int(d7.size), "same_edges": same, "worst_s": worst,
            "harmonics": rows, "pass": passed}, passed


def exposure_crossings(x, sign, base, sigma, threshold, reach=10):
    """Pit edges of the Gaussian exposure model (S8 note), in numpy.

    For laser edge k, E(u) = p(u) + Σ_j σ_j·(Φ((u − x_j)/s) − H(u − x_j))
    over the `reach` neighbours on each side, where p is the laser pattern;
    the crossing of E with the threshold between the midpoints to the
    neighbours is found by bisection. Returns the crossing (NaN if none).
    """
    n = x.size
    state_after = base + np.cumsum(sign)
    state_before = state_after - sign
    index = np.arange(n)[:, None] + np.arange(-reach, reach + 1)[None, :]
    valid = (index >= 0) & (index < n)
    index = np.clip(index, 0, n - 1)
    xj, sj = x[index], np.where(valid, sign[index], 0.0)
    low = np.concatenate([[x[0] - 8 * sigma], 0.5 * (x[1:] + x[:-1])])
    high = np.concatenate([0.5 * (x[1:] + x[:-1]), [x[-1] + 8 * sigma]])

    def exposure(u):
        z = (u[:, None] - xj) / sigma
        blur = 0.5 * (1 + special.erf(z / math.sqrt(2))) - (z >= 0)
        pattern = np.where(u < x, state_before, state_after)
        return pattern + np.sum(sj * blur, axis=1)

    rising = sign > 0
    g_low = np.where(rising, 1, -1) * (exposure(low) - threshold)
    g_high = np.where(rising, 1, -1) * (exposure(high) - threshold)
    crosses = (g_low < 0) & (g_high >= 0)
    lo, hi = low.copy(), high.copy()
    for _ in range(64):
        mid = 0.5 * (lo + hi)
        g = np.where(rising, 1, -1) * (exposure(mid) - threshold)
        lo = np.where(g < 0, mid, lo)
        hi = np.where(g < 0, hi, mid)
    return np.where(crosses, 0.5 * (lo + hi), np.nan)


def check_s8_exposure(r: Run, fwhm_m: float, threshold: float):
    """D5 against the exposure model recomputed from D4 (plan Task 8.2)."""
    d4 = r.tap("recording_limiter").records
    d5 = r.tap("disc_cutter").records
    x = r.geometry.arc_length(d4["time_s"])
    sign = d4["polarity"].astype(float)
    base = 1.0 if sign[0] < 0 else 0.0
    sigma = fwhm_m / (2 * math.sqrt(2 * math.log(2)))
    predicted = exposure_crossings(x, sign, base, sigma, threshold)
    kept = ~np.isnan(predicted)
    count_ok = int(kept.sum()) == d5.size
    if count_ok:
        error = d5["arc_length_m"] - predicted[kept]
        polarity_ok = bool(np.all(d5["polarity"] == d4["polarity"][kept]))
    else:
        error = np.array([np.inf])
        polarity_ok = False
    shift = predicted[kept] - x[kept]
    # Interior edges only (the record's first and last have one neighbour).
    worst = float(np.abs(error[10:-10]).max())
    passed = count_ok and polarity_ok and worst <= 1e-12
    pits = d5["polarity"] == 1
    lengths = np.diff(d5["arc_length_m"])
    return {"edges": int(d5.size), "dropped": int((~kept).sum()),
            "max_error_m": worst,
            "mean_pit_shift_nm": float(np.mean(np.where(sign[kept] > 0, -shift, shift))) * 1e9,
            "mean_pit_minus_land_nm": float(np.mean(lengths[pits[:-1]]) -
                                            np.mean(lengths[~pits[:-1]])) * 1e9,
            "pass": passed}, passed


def narrowband_gain_db(carrier_hz, video_hz, speed):
    """S11 note: demodulated gain (a + b)/2 of a small video component."""
    h = lambda f: ra.readout_transfer_spatial(f / speed)
    centre = h(carrier_hz)
    return 20 * math.log10(0.5 * (h(carrier_hz - video_hz) + h(carrier_hz + video_hz)) / centre)


def check_s11_video_gain(r: Run):
    """Demodulated multiburst gain through the readout, against the S11 note."""
    d2c = r.tap("video_pre_emphasis")
    d3 = r.tap("fm_phase_modulator")
    d8 = r.tap("optical_readout")
    f_inst = ra.instantaneous_frequency(d8.samples, d8.rate_hz, (1e6, 18e6))
    t_inst = d8.t0 + (np.arange(f_inst.size) + 0.5) / d8.rate_hz
    line0 = line_start(P.multiburst_line)
    rows = []
    for mhz, b0, b1 in P.multiburst:
        t0 = line0 + (b0 + PACKET_MARGIN_US) * 1e-6
        t1 = line0 + (b1 - PACKET_MARGIN_US) * 1e-6
        fv = mhz * 1e6
        tv, v = d2c.window(t0, t1)
        video_amp, _, _ = ra.fit_sinusoid(tv, v, fv)
        sel = (t_inst >= t0) & (t_inst < t1)
        demod_amp, _, _ = ra.fit_sinusoid(t_inst[sel], f_inst[sel], fv)
        t, phi = d3.window(t0, t1)
        carrier = ra.phase_slope_frequency(t, phi)
        speed = float(r.geometry.speed(0.5 * (t0 + t1)))
        measured = 20 * math.log10(demod_amp / (P.std.hz_per_unit * video_amp))
        rows.append({"run": r.name, "mhz": mhz, "carrier_mhz": carrier / 1e6,
                     "modulation_index": P.std.hz_per_unit * video_amp / fv,
                     "measured_db": measured,
                     "narrowband_db": narrowband_gain_db(carrier, fv, speed)})
    return rows


# --- Survey (plan Task 6.3) ------------------------------------------------------


def survey_pattern(index, inner: Run, outer: Run, outer_ideal: Run):
    d3 = inner.tap("fm_phase_modulator")
    f = np.diff(d3.samples) * d3.rate_hz / (2 * np.pi)
    row = {"pattern": P.patterns[index], "f_min_mhz": f.min() / 1e6,
           "f_max_mhz": f.max() / 1e6}
    row["within_s4_limits"] = bool(P.overshoot_limits_hz[0] <= f.min()
                                   and f.max() <= P.overshoot_limits_hz[1])
    # S11 note prediction: the overshoots are strongly attenuated by the
    # readout at the inner radius. H at the peak carrier, re H at blanking.
    v = float(inner.geometry.speed(0.0))
    row["readout_at_f_max_inner_db"] = 20 * math.log10(
        ra.readout_transfer_spatial(f.max() / v)
        / ra.readout_transfer_spatial(P.std.blanking_hz / v))
    for label, r in (("inner", inner), ("outer", outer)):
        d9 = r.tap("player_front_end")
        fr, p = ra.power_spectrum(d9.samples, d9.rate_hz, 1 << 14)
        lo, hi = ra.occupied_band(fr, p, 0.99)
        row[f"occupied_{label}_mhz"] = (lo / 1e6, hi / 1e6)
        row[f"player_above_nyquist_{label}_db"] = 10 * math.log10(
            ra.power_fraction_above(fr, p, CAPTURE_NYQUIST_HZ))
    for label, r in (("ddd_inner", inner), ("ddd_outer", outer),
                     ("ideal_outer", outer_ideal)):
        u = r.tap("rf_capture")
        fr, p = ra.power_spectrum(u.samples, u.rate_hz, 1 << 14)
        row[f"residual_{label}_db"] = 10 * math.log10(
            ra.power_fraction_above(fr, p, CAPTURE_NYQUIST_HZ))
    row["ddd_rejection_outer_db"] = (row["player_above_nyquist_outer_db"]
                                     - row["residual_ddd_outer_db"])
    row["ideal_rejection_outer_db"] = (row["player_above_nyquist_outer_db"]
                                       - row["residual_ideal_outer_db"])
    return row


# --- Reference demodulator (PAL plan Task 6.3) -------------------------------------

# A subset of pal-round-trip-metrics.md's measurements, from its window rules
# (each window 0.4 µs plus the transition clear of a transition) and with its
# thresholds: (name, 1-based line, start µs, end µs, truth level mV).
PAL_LEVEL_WINDOWS = (
    [("L3 white bar B2", 19, 12.5, 21.5), ("L3 white bar B2", 332, 12.5, 21.5)]
    + [(f"L4 staircase {level} mV", 19, a, b) for level, a, b in
       ((0, 34.65, 39.35), (140, 40.65, 43.35), (280, 44.65, 47.35), (420, 48.65, 51.35),
        (560, 52.65, 55.35), (700, 56.65, 61.35))]
    + [("L5 bar C1", 20, 12.6, 15.4), ("L5 bar C2", 20, 16.6, 19.4),
       ("L6 grey", 333, 29.4, 32.6)])
PAL_LEVEL_MV = 7.0  # the level threshold, 1 % of 700 mV
# L1: the back porch of the normal-sync lines, after the burst (5.6 + 2.25 µs)
# and before the active line (10.5 µs).
PAL_BACK_PORCH_US = (8.6, 10.1)
PAL_NORMAL_SYNC_LINES = tuple(range(6, 311)) + tuple(range(319, 623))
# F1 (±0.14 dB, Figure 8c) to 4.8 MHz; 5.8 MHz is reported (F1h).
F1_DB = 0.14
# C1 and C4: line 333's chrominance at fsc, ratio thresholds (Figure 10).
PAL_CHROMA_WINDOWS = (("C1 reference E", 35.4, 58.6, 0.0167), ("C4 G1 20 %", 15.4, 16.6, 0.05),
                      ("C4 G1 60 %", 19.4, 20.6, 0.0167), ("C4 G1 100 %", 23.4, 26.6, 0.01))


def read_pal_frame(path) -> np.ndarray:
    """Frame 0 of a PAL CVBS_S16_4FSC file in mV: (int16/32)·700/588."""
    words = np.fromfile(path, dtype="<i2", count=709_379).astype(np.float64)
    return words / 32 * 700 / 588


def pal_window(frame, line, t0_us, t1_us):
    """Samples of `line` (1-based) at [t0, t1] µs after its 0H, and their times.

    0H of line L is at stored sample (L − 1)·709 379/625 − ½ (CVBS spec, PAL
    preset).
    """
    fs = P.std.fsc_hz * 4
    x = (line - 1) * 709_379 / 625 - 0.5
    n = np.arange(math.ceil(x + t0_us * 1e-6 * fs), math.floor(x + t1_us * 1e-6 * fs) + 1)
    return (n - x) / fs, frame[n]


def score_pal_decode(truth, decoded):
    """Decoded against truth on the PAL metrics subset; (rows, passed)."""
    rows, ok = [], True

    def add(name, value, limit, unit):
        nonlocal ok
        passed = limit is None or abs(value) <= limit
        ok &= passed
        rows.append({"measurement": name, "value": value, "limit": limit, "unit": unit,
                     "pass": passed})

    porch = [pal_window(decoded, n, *PAL_BACK_PORCH_US)[1].mean()
             - pal_window(truth, n, *PAL_BACK_PORCH_US)[1].mean() for n in PAL_NORMAL_SYNC_LINES]
    add("L1 blanking, worst line", max(porch, key=abs), PAL_LEVEL_MV, "mV")
    for name, line, a, b in PAL_LEVEL_WINDOWS:
        add(f"{name} (line {line})",
            pal_window(decoded, line, a, b)[1].mean() - pal_window(truth, line, a, b)[1].mean(),
            PAL_LEVEL_MV, "mV")
    line0 = P.multiburst_line
    for mhz, b0, b1 in P.multiburst:
        window = (b0 + PACKET_MARGIN_US, b1 - PACKET_MARGIN_US)
        amp = [ra.fit_sinusoid(*pal_window(frame, line0, *window), mhz * 1e6)[0]
               for frame in (decoded, truth)]
        add(f"F1 multiburst {mhz:g} MHz", 20 * math.log10(amp[0] / amp[1]),
            F1_DB if mhz <= 4.8 else None, "dB")
    for name, a, b, limit in PAL_CHROMA_WINDOWS:
        amp = [ra.fit_sinusoid(*pal_window(frame, 333, a, b), P.std.fsc_hz)[0]
               for frame in (decoded, truth)]
        add(name, amp[0] / amp[1] - 1, limit, "ratio")
    return rows, ok


def check_reference_demod(runner, vits, outer: Run):
    """PAL plan Task 6.3: the reference demodulator decodes the ideal PAL
    disc to the truth, with the playback equaliser.

    Judged: the carrier diagnostic, and the disc at 144.99 mm captured with
    the `ideal` profile (the readout transfer divided out). The reference is
    written from IEC 60856 alone, and the Domesday Duplicator's anti-alias
    filter (S13) is not an IEC element, so it is not undone: the same disc
    with the DdD capture is reported, as the NTSC reference's −15 % C1 at
    145 mm is (ntsc-round-trip-metrics.md). So is 55 mm, where the readout
    cuts the chroma's upper sideband (S11 note, PAL section).

    The reference's chroma depends on the FM carrier's phase, with period π
    (G1 100 % from −0.6 % to −1.2 % on the carrier diagnostic; HLD open-points
    plan, Phase 4 results). So each judged run is cut at REFERENCE_PHASES_RAD
    and judged on each row's mean over them; the chroma rows keep the range.
    """
    import reference_demod as rd

    def decode(r, mtf):
        out = r.directory / "reference.cvbs"
        options = ["--mtf", str(r.directory / "rf.resolved.yaml")] if mtf else []
        rd.main([str(r.rf_path), str(vits), str(out), "--playback-equaliser", *options])
        return score_pal_decode(truth, read_pal_frame(out))[0]

    def judged_rows(name, geometry, profile, mtf, output=None):
        per_phase = []
        for k, phase in enumerate(REFERENCE_PHASES_RAD):
            run_name = name if k == 0 else f"{name}_phase_{k}"
            blocks = {"fm_phase_modulator": {"initial_phase_rad": phase}}
            if output:
                blocks["output"] = {"rf_path": str(runner.out / run_name / "rf.s16"), **output}
            r = runner.disc(run_name, vits, 0, geometry, profile, [], blocks=blocks)
            per_phase.append(decode(r, mtf))
        return mean_rows(per_phase)

    truth = read_pal_frame(vits)
    results = {
        "carrier diagnostic": judged_rows("carrier_diagnostic", cav(INNER_MM),
                                          "domesday_duplicator", False,
                                          {"mode": "carrier_diagnostic"}),
        "CAV 144.99 mm, ideal capture": judged_rows("cav_145_ideal_capture", cav(OUTER_MM),
                                                    "ideal", True),
    }
    ok = all(row["pass"] for rows in results.values() for row in rows)
    inner_ideal = runner.disc("cav_055_ideal_capture", vits, 0, cav(INNER_MM), "ideal", [])
    for name, r in (("CAV 144.99 mm, DdD capture", outer),
                    ("CAV 55 mm, ideal capture", inner_ideal)):
        rows = decode(r, True)
        for row in rows:
            row["pass"] = True
        results[name + " (reported)"] = rows
    return results, ok


# The FM carrier's initial phase for the reference demodulator's judged runs:
# half a turn in four steps, as the chroma error repeats every π.
REFERENCE_PHASES_RAD = tuple(k * math.pi / 4 for k in range(4))


def mean_rows(per_phase):
    """Each row's mean over the phases, judged on its limit; ratio rows keep
    their range."""
    rows = []
    for same in zip(*per_phase):
        values = [r["value"] for r in same]
        row = dict(same[0], value=sum(values) / len(values))
        row["pass"] = row["limit"] is None or abs(row["value"]) <= row["limit"]
        if row["unit"] == "ratio":
            row["range"] = (min(values), max(values))
        rows.append(row)
    return rows


# --- Report -----------------------------------------------------------------------


def fmt(x, digits=3):
    return f"{x:.{digits}f}"


# --- Noise, crosstalk and the player front end (plan Phase 9) ----------------

DETECTOR_CNR_DB = 60.0
TRACKING_OFFSET_UM = 0.1
NOISE_BAND_TOLERANCE_DB = 0.3  # about four standard errors of a 1 MHz band average
VIDEO_SNR_TOLERANCE_DB = 0.3
CROSSTALK_TOLERANCE = 0.03  # relative, on the neighbour-to-track transfer ratio
VLP830_TOLERANCE_DB = 0.01


def check_surface_noise(clean: Run, noisy: Run, roughness, cnr_db):
    """The noise in D8 (noisy − clean) against 2ρ·R(f/v)/v, in 1 MHz bands."""
    d = noisy.tap("optical_readout").samples - clean.tap("optical_readout").samples
    f, psd = ra.power_spectrum(d, 80e6, segment=1 << 14)
    v = float(clean.geometry.speed(0.5 * clean.geometry.revolution_s))
    predicted = ra.surface_noise_density(f, v, cnr_db, roughness)
    rows, ok = [], True
    for low in np.arange(1e6, 13e6, 1e6):
        sel = (f >= low) & (f < low + 1e6) & (predicted > 0)
        if not sel.any():
            continue  # beyond the readout cut-off (PAL at 55 mm: 10.92 MHz)
        error = 10 * math.log10(psd[sel].mean() / predicted[sel].mean())
        passed = abs(error) <= NOISE_BAND_TOLERANCE_DB
        ok &= passed
        rows.append({"run": noisy.name, "band_mhz": low / 1e6, "speed_m_s": v,
                     "predicted_db": 10 * math.log10(predicted[sel].mean()),
                     "error_db": error, "pass": passed})
    return rows, ok


def blanking_samples(rate_hz):
    """Sample indices of the blanking windows of level_windows() at `rate_hz`."""
    windows = [w for name, _, ws in level_windows() if name == "blanking" for w in ws]
    return np.concatenate([np.arange(math.ceil(t0 * rate_hz), math.floor(t1 * rate_hz))
                           for t0, t1 in windows])


def check_video_snr(clean: Run, noisy: Run, roughness, cnr_db):
    """§12.2.2 (both standards): the demodulated noise at blanking against the prediction.

    Both photocurrents are demodulated (analytic signal, 1–18 MHz); the
    difference of their instantaneous frequencies is the frequency noise. It is
    de-emphasised by (1 + jωt₂)/(1 + jωt₁) and band-limited to the video band
    (NTSC 4.2 MHz, PAL 5.5 MHz), and its rms over the blank VBI lines is
    compared with blanking to white (NTSC 100 IRE, PAL 700 mV).
    """
    rate = 80e6
    clean_f = ra.instantaneous_frequency(clean.tap("optical_readout").samples, rate,
                                         (1e6, 18e6))
    noisy_f = ra.instantaneous_frequency(noisy.tap("optical_readout").samples, rate,
                                         (1e6, 18e6))
    noise = noisy_f - clean_f
    spectrum = np.fft.rfft(noise)
    f = np.fft.rfftfreq(noise.size, 1 / rate)
    spectrum *= ((1 + 2j * np.pi * f * P.std.video_t2_s) /
                 (1 + 2j * np.pi * f * P.std.video_t1_s))
    spectrum[f > P.std.video_band_hz] = 0
    video = np.fft.irfft(spectrum, noise.size)
    n = blanking_samples(rate)
    n = n[n < video.size]
    sigma = float(np.sqrt(np.mean(video[n] ** 2)))
    measured = 20 * math.log10(P.std.video_snr_signal_hz / sigma)
    carrier = float(np.mean(clean_f[n]))
    v = float(clean.geometry.speed(0.5 * clean.geometry.revolution_s))
    amplitude = 2 / math.pi * ra.readout_transfer_spatial(carrier / v)
    predicted = ra.predicted_video_snr_db(
        carrier, amplitude, lambda x: ra.surface_noise_density(x, v, cnr_db, roughness),
        standard=P.std)
    passed = abs(measured - predicted) <= VIDEO_SNR_TOLERANCE_DB
    return {"run": noisy.name, "cnr_db": cnr_db, "carrier_mhz": carrier / 1e6,
            "speed_m_s": v, "measured_db": measured, "predicted_db": predicted,
            "pass": passed}, passed


def fractional_shift(x, shift_samples):
    """x delayed by a (fractional) number of samples, by FFT phase rotation."""
    spectrum = np.fft.rfft(x)
    k = np.fft.rfftfreq(x.size)
    return np.fft.irfft(spectrum * np.exp(-2j * np.pi * k * shift_samples), x.size)


def check_crosstalk(blank: Run, recorded: Run, width_m, wall_run_m):
    """Plan Task 9.2: the crosstalk of the middle frame against its neighbours.

    In CAV the neighbour at the same disc angle is the track read one frame
    earlier (inner) or later (outer). In the linear readout its crosstalk is
    that frame's pattern through H(ν; ±p), so against the followed track's
    own photocurrent one frame either side it has the transfer
    C = H(ν; ±p)/H(ν; 0) (equal for both neighbours without radial tilt).
    """
    rate = 80e6
    a = blank.tap("optical_readout").samples
    b = recorded.tap("optical_readout").samples
    per_frame = rate * blank.geometry.revolution_s  # NTSC 8008000/3, PAL 3200000
    first = math.ceil(per_frame)
    last = math.floor(2 * per_frame)
    shifted = (fractional_shift(a - a.mean(), per_frame) +
               fractional_shift(a - a.mean(), -per_frame))
    x = shifted[first:last]
    y = (b - a)[first:last]
    mean = float(y.mean())
    f, h, pxx = ra.transfer_function(x, y - mean, rate, segment=1 << 14)
    v = float(blank.geometry.speed(1.5 * blank.geometry.revolution_s))
    pitch = blank.geometry.track_pitch_m
    rows, ok = [], True
    # C changes fast near its zeros, so the prediction is weighted over the
    # same bins as the measurement.
    half_width = 50e3
    for mhz in P.crosstalk_mhz:
        nu = mhz * 1e6 / v
        sel = np.abs(f - mhz * 1e6) <= half_width
        ratio = np.zeros_like(f)
        for k in np.nonzero(sel)[0]:
            on = ra.readout_transfer_pit(f[k] / v, width_m, wall_run_m)
            ratio[k] = ra.readout_transfer_pit(f[k] / v, width_m, wall_run_m,
                                               offset_m=pitch) / on
        predicted = float(np.real(ra.band_average_response(f, ratio, pxx, mhz * 1e6,
                                                           half_width)))
        measured = ra.band_average_response(f, h, pxx, mhz * 1e6, half_width)
        error = abs(measured - predicted) / abs(predicted)
        passed = error <= CROSSTALK_TOLERANCE
        ok &= passed
        rows.append({"mhz": mhz, "cycles_per_mm": nu / 1e3,
                     "predicted_db": 20 * math.log10(abs(predicted)),
                     "measured_db": 20 * math.log10(abs(measured)),
                     "predicted": predicted, "measured_re": float(np.real(measured)),
                     "relative_error": error, "pass": passed})
    g = ra.readout_transfer_pit(0.0, width_m, wall_run_m, offset_m=pitch)
    mean_predicted = -0.5 * 1.0 * 2 * g
    mean_ok = abs(mean - mean_predicted) <= 1e-5
    return {"rows": rows, "mean": mean, "mean_predicted": mean_predicted,
            "pass": ok and mean_ok}, ok and mean_ok


def check_detector_noise(clean: Run, noisy: Run, cnr_db):
    """White detector noise in D9 at (A²/2)/(30 kHz·CNR), flat to 35 MHz."""
    d = noisy.tap("player_front_end").samples - clean.tap("player_front_end").samples
    f, psd = ra.power_spectrum(d, 80e6, segment=1 << 12)
    expected = ra.detector_noise_density(cnr_db)
    sel = (f > 1e6) & (f < 35e6)
    worst = float(np.max(np.abs(10 * np.log10(
        [psd[sel & (f >= lo) & (f < lo + 2e6)].mean() / expected
         for lo in np.arange(1e6, 35e6, 2e6)]))))
    level = 10 * math.log10(psd[sel].mean() / expected)
    passed = abs(level) <= 0.05 and worst <= NOISE_BAND_TOLERANCE_DB
    return {"level_error_db": level, "worst_band_error_db": worst, "pass": passed}, passed


def check_vlp830(r: Run):
    """S12 bbc_vlp830: D8 → D9 transfer against the fitted Fig. 8 response."""
    x = r.tap("optical_readout").samples
    y = r.tap("player_front_end").samples
    f, h, pxx = ra.transfer_function(x, y, 80e6, segment=1 << 15)
    rows, ok = [], True
    for mhz in P.vlp830_mhz:
        measured = ra.band_average_response(f, h, pxx, mhz * 1e6, 0.25e6)
        expected = complex(ra.vlp830_response(mhz * 1e6))
        error_db = 20 * math.log10(abs(measured) / abs(expected))
        delay = ra.group_delay_at(f, h, pxx, mhz * 1e6, 0.5e6)
        passed = abs(error_db) <= VLP830_TOLERANCE_DB
        ok &= passed
        rows.append({"mhz": mhz, "expected_db": 20 * math.log10(abs(expected)),
                     "error_db": error_db, "group_delay_ns": delay * 1e9, "pass": passed})
    return rows, ok


def report(results) -> str:
    unit = P.std.level_unit
    lines = [f"# Stage checks and RF occupancy, {P.std.name} (plan Tasks 6.2, 6.3)", "",
             f"ld-creator `{results['versions']['ld-creator']}`, "
             f"videosynth `{results['versions']['videosynth']}`.", ""]
    if "s5" in results:
        lines += ["## S5 carrier frequency", "",
                  "| Level | Nominal | Windows | φ (D3) | Photocurrent (D8) | RF (.s16) | D1 level | Pass |",
                  "|---|---|---|---|---|---|---|---|"]
        for r in results["s5"]:
            lines.append(f"| {r['level']} ({r['ire']:g} {unit}) | {r['nominal_hz'] / 1e6:.6f} MHz "
                         f"| {r['windows']} | {r['phase_error_hz']:+.3f} Hz "
                         f"| {r['photocurrent_error_hz']:+.1f} Hz | {r['rf_error_hz']:+.1f} Hz "
                         f"| {r['d1_level_error_ire']:+.4f} {unit} | {'yes' if r['pass'] else 'NO'} |")
        s3 = results["s3"]
        lines += ["", "## S3 group delay relative to 0.5 MHz", "",
                  "| f (MHz) | Nominal (ns) | Measured (ns) | Note's realised (ns) | Middle third | Pass |",
                  "|---|---|---|---|---|---|"]
        for r in s3["delay"]:
            lines.append(f"| {r['mhz']} | {r['nominal_ns']} | {r['measured_ns']:.1f} "
                         f"| {r['note_realised_ns']} | ±{r['middle_third_ns']:.1f} "
                         f"| {'yes' if r['pass'] else 'NO'} |")
        lines += ["", f"Largest magnitude error 0.1–{P.s3_band_hz / 1e6:g} MHz: {s3['worst_magnitude_db']:+.4f} dB "
                  f"(limit ±{S3_MAGNITUDE_DB} dB)."]
        s4 = results["s4"]
        lines += ["", "## S4 pre-emphasis against (1 + s·t₁)/(1 + s·t₂)", "",
                  "| f (MHz) | Analytic | Magnitude error | Phase error | Group delay | Analytic delay | Pass |",
                  "|---|---|---|---|---|---|---|"]
        for r in s4["points"]:
            lines.append(f"| {r['mhz']:.4g} | {r['analytic_db']:+.3f} dB | {r['magnitude_error_db']:+.4f} dB "
                         f"| {r['phase_error_deg']:+.3f}° | {r['group_delay_ns']:+.2f} ns "
                         f"| {r['analytic_group_delay_ns']:+.2f} ns | {'yes' if r['pass'] else 'NO'} |")
        lines += ["", f"Input level at 6 MHz: {s4['input_level_6mhz_db']:.1f} dB re the spectrum's peak."]
        pilot = results.get("pilot")
        if pilot:
            rows = pilot["rows"]
            worst_gain = max((r["gain_error_db"] for r in rows), key=abs)
            worst_f = max((r["lowest_hz"] - r["predicted_lowest_hz"] for r in rows), key=abs)
            lines += ["", "## Pilot burst (IEC 60856 §9.1.2) through S4 and S5", "",
                      f"{len(rows)} blank lines, {P.pilot_window_us[0]}–{P.pilot_window_us[1]} µs "
                      f"after 0H. D1 240 fH amplitude {np.mean([r['d1_amplitude'] for r in rows]):.2f} mV "
                      f"about {np.mean([r['d1_level'] for r in rows]):.2f} mV. S4 gain against "
                      f"|H(3.75 MHz)| = {pilot['analytic_gain']:.4f}: worst {worst_gain:+.4f} dB. "
                      f"Lowest carrier {np.mean([r['lowest_hz'] for r in rows]) / 1e6:.4f} MHz, "
                      f"worst against the prediction {worst_f:+.1f} Hz. Pass: "
                      f"{'yes' if all(r['pass'] for r in rows) else 'NO'}."]
        lines += ["", "## S7 edge timing and S8 track position", "",
                  "| Run | Edges | Count | Polarity | S7 max | S7 rms | S8 arc error | S8 radius error | S8 time equiv. | Pass |",
                  "|---|---|---|---|---|---|---|---|---|---|"]
        for name, s7, s8 in results["s7_s8"]:
            lines.append(f"| {name} | {s7['edges']} | {'ok' if s7['edges'] == s7['expected_edges'] else 'NO'} "
                         f"| {'ok' if s7['polarity_ok'] else 'NO'} | {s7['max_error_ps']:.3f} ps "
                         f"| {s7['rms_error_ps']:.3f} ps | {s8['max_arc_error_nm']:.3g} nm "
                         f"| {s8['max_radius_error_nm']:.3g} nm | {s8['max_time_equivalent_ps']:.3g} ps "
                         f"| {'yes' if s7['pass'] and s8['pass'] else 'NO'} |")
        lines += ["", "## S11 modulation depth against radius", "",
                  "| Run | Level | r (mm) | v (m/s) | Carrier (MHz) | cycles/mm | ν/fc | Fundamental: predicted | measured | worst error | 3rd: predicted | measured | Mean error | Pass |",
                  "|---|---|---|---|---|---|---|---|---|---|---|---|---|---|"]
        for r in results["s11_depth"]:
            lines.append(f"| {r['run']} | {r['level']} | {r['radius_mm']:.3f} | {r['speed_m_s']:.3f} "
                         f"| {r['carrier_mhz']:.4f} | {r['cycles_per_mm']:.1f} | {r['nu_over_fc']:.3f} "
                         f"| {r['predicted_fundamental']:.5f} | {r['measured_fundamental']:.5f} "
                         f"| {r['worst_fundamental_error']:+.1e} | {r['predicted_third']:.5f} "
                         f"| {r['measured_third']:.5f} | {r['worst_mean_error']:+.1e} "
                         f"| {'yes' if r['pass'] else 'NO'} |")
        lines += ["", f"Tolerance: (2/π)·m·{S11_TRANSFER_BOUND:g} = {results['s11_depth'][0]['tolerance']:.1e}.",
                  "", f"## S11 demodulated video gain (multiburst, line {P.multiburst_line})", "",
                  "| Run | f (MHz) | Carrier (MHz) | Index | Measured | Narrow-band estimate |",
                  "|---|---|---|---|---|---|"]
        for r in results["s11_gain"]:
            lines.append(f"| {r['run']} | {r['mhz']:.3f} | {r['carrier_mhz']:.3f} | {r['modulation_index']:.2f} "
                         f"| {r['measured_db']:+.2f} dB | {r['narrowband_db']:+.2f} dB |")
        reference = results.get("reference_demod")
        if reference:
            lines += ["", "## Reference demodulator against the truth (PAL plan Task 6.3)", "",
                      "`reference_demod.py --playback-equaliser` (and `--mtf` on the disc), "
                      "scored on a subset of pal-round-trip-metrics.md's measurements: "
                      "decoded minus truth (levels, F1) or decoded/truth − 1 (chroma). "
                      "The judged runs give each row's mean over the FM carrier's initial "
                      "phase at 0, π/4, π/2 and 3π/4, with the chroma rows' range in brackets; "
                      "the reported runs are at "
                      "phase 0.", "",
                      "| Measurement | " + " | ".join(reference) + " | Threshold |",
                      "|---|" + "---|" * len(reference) + "---|"]
            names = [r["measurement"] for r in next(iter(reference.values()))]
            for i, name in enumerate(names):
                cells = []
                for rows in reference.values():
                    r = rows[i]
                    value = (f"{r['value'] * 100:+.2f} %" if r["unit"] == "ratio"
                             else f"{r['value']:+.3f} {r['unit']}")
                    if "range" in r:
                        value += f" ({r['range'][0] * 100:+.2f} to {r['range'][1] * 100:+.2f})"
                    cells.append(value + ("" if r["pass"] else " (NO)"))
                r = next(iter(reference.values()))[i]
                limit = ("reported" if r["limit"] is None else
                         f"±{r['limit'] * 100:.2f} %" if r["unit"] == "ratio" else
                         f"±{r['limit']:g} {r['unit']}")
                lines.append(f"| {name} | " + " | ".join(cells) + f" | {limit} |")
        if results.get("patterns"):
            lines += ["", "## RF occupancy by test pattern (Task 6.3)", "",
                      f"Inner radius {INNER_MM} mm, outer {OUTER_MM} mm (CAV). Occupied band: 99 % of the "
                      "player RF's AC power. Residual: capture-filter output power above 20 MHz, re its total.", "",
                      "| Pattern | f min (MHz) | f max (MHz) | In S4 limits | H(f max) re blanking, inner | Occupied, inner (MHz) | Occupied, outer (MHz) "
                      "| Player RF > 20 MHz, outer | Residual DdD inner | Residual DdD outer | Residual ideal outer "
                      "| DdD rejection | Ideal rejection |",
                      "|---|---|---|---|---|---|---|---|---|---|---|---|---|"]
            for r in results["patterns"]:
                lines.append(
                    f"| {r['pattern']} | {r['f_min_mhz']:.3f} | {r['f_max_mhz']:.3f} "
                    f"| {'yes' if r['within_s4_limits'] else 'NO'} "
                    f"| {r['readout_at_f_max_inner_db']:.1f} dB "
                    f"| {r['occupied_inner_mhz'][0]:.2f}–{r['occupied_inner_mhz'][1]:.2f} "
                    f"| {r['occupied_outer_mhz'][0]:.2f}–{r['occupied_outer_mhz'][1]:.2f} "
                    f"| {r['player_above_nyquist_outer_db']:.1f} dB | {r['residual_ddd_inner_db']:.1f} dB "
                    f"| {r['residual_ddd_outer_db']:.1f} dB | {r['residual_ideal_outer_db']:.1f} dB "
                    f"| {r['ddd_rejection_outer_db']:.1f} dB | {r['ideal_rejection_outer_db']:.1f} dB |")
        imp = results.get("impairments")
        if imp:
            s10, s8 = imp["s10"], imp["s8"]
            spec = imp["s10_spectrum"]
            lines += ["", "## Time-base spectrum (HLD open-points plan Task 4.3)", "",
                      f"CAV {INNER_MM} mm, one frame: {spec['edges']} edges; t − τ against the "
                      f"S10 note's t′(τ) − τ, worst {spec['worst_s']:.2e} s.", "",
                      "| Order | Set (µs p-p) | From the RF (µs p-p) | Phase set | From the RF − 90° | Pass |",
                      "|---|---|---|---|---|---|"]
            lines += [f"| {h['order']} | {h['us_pp']:.3f} | {h['measured_us_pp']:.3f} | "
                      f"{h['phase_deg']:.1f}° | {h['phase_deg'] + h['phase_error_deg']:.1f}° | "
                      f"{'yes' if h['pass'] else 'NO'} |" for h in spec["harmonics"]]
            lines += ["", "## Disc impairments (plan Phase 8)", "",
                      f"S10, eccentricity {P.eccentricity_um} µm at {INNER_MM} mm (CAV): carrier modulation "
                      f"at the rotation rate {s10['modulation']:.4e} (derived e/r "
                      f"{s10['predicted_modulation']:.4e}), {s10['carrier_shift_hz'] / 1e3:.2f} kHz at "
                      f"blanking ({s10['level_shift']:.2f} {unit}); timing swing "
                      f"{s10['swing_us']:.3f} µs p-p (derived {s10['predicted_swing_us']:.3f}). "
                      f"Pass: {'yes' if s10['pass'] else 'NO'}.", "",
                      f"S8, Gaussian spot {CUTTING_SPOT_UM} µm FWHM, threshold {EXPOSURE_THRESHOLD}: "
                      f"{s8['edges']} edges, {s8['dropped']} dropped; largest difference from the "
                      f"independent exposure crossings {s8['max_error_m']:.2e} m; each pit end moved "
                      f"out by {s8['mean_pit_shift_nm']:.1f} nm on average, mean pit − land "
                      f"{s8['mean_pit_minus_land_nm']:.1f} nm. Pass: {'yes' if s8['pass'] else 'NO'}.", "",
                      "S11 with focus error, tilt and pit geometry, against the transfer recomputed in "
                      "`rf_analysis.readout_transfer_aberrated` and `readout_transfer_pit`:", "",
                      "| Run | Level | Fundamental: predicted | measured | worst error | Pass |",
                      "|---|---|---|---|---|---|"]
            for r in imp["s11"]:
                lines.append(f"| {r['run']} | {r['level']} | {r['predicted_fundamental']:.5f} "
                             f"| {r['measured_fundamental']:.5f} | {r['worst_fundamental_error']:+.1e} "
                             f"| {'yes' if r['pass'] else 'NO'} |")
        phase = results.get("phase_pit")
        if phase:
            lines += ["", "## Phase-pit readout (plan Task 10.1)", "",
                      "D8 in constant-level windows against `rf_analysis.phase_pit_train`, an "
                      "independent pupil integration of the S11 note's phase-pit model (45° walls, "
                      f"optimum depth). Bounds: harmonics {PHASE_PIT_HARMONIC_BOUND:g}, mean "
                      f"{PHASE_PIT_MEAN_BOUND:g}.", "",
                      "| Run | Level | cycles/mm | Mean | Fundamental | 2nd | 3rd "
                      "| Worst harmonic error | Worst mean error | Pass |",
                      "|---|---|---|---|---|---|---|---|---|---|"]
            for r in phase:
                p_, m_ = r["predicted"], r["measured"]
                lines.append(f"| {r['run']} | {r['level']} | {r['cycles_per_mm']:.1f} "
                             f"| {m_[3]:.5f} / {p_[3]:.5f} | {m_[0]:.5f} / {p_[0]:.5f} "
                             f"| {m_[1]:.5f} / {p_[1]:.5f} | {m_[2]:.5f} / {p_[2]:.5f} "
                             f"| {r['worst_harmonic_error']:+.1e} | {r['worst_mean_error']:+.1e} "
                             f"| {'yes' if r['pass'] else 'NO'} |")
        noise = results.get("noise")
        if noise:
            lines += ["", "## Noise, crosstalk and the player front end (plan Phase 9)", "",
                      f"S11 surface noise at CNR {P.surface_cnr_db:g} dB: the A/B difference of the "
                      "photocurrent against 2ρ·R(f/v)/v (`rf_analysis.surface_noise_density`), "
                      "1 MHz bands:", "",
                      "| Run | v (m/s) | Band (MHz) | Predicted density | Error | Pass |",
                      "|---|---|---|---|---|---|"]
            for r in noise["surface"]:
                lines.append(f"| {r['run']} | {r['speed_m_s']:.3f} | {r['band_mhz']:g}–"
                             f"{r['band_mhz'] + 1:g} | {r['predicted_db']:.1f} dB/Hz "
                             f"| {r['error_db']:+.2f} dB | {'yes' if r['pass'] else 'NO'} |")
            v = noise["video_snr"]
            lines += ["", f"Video SNR at blanking (§12.2.2), {v['run']}, carrier "
                      f"{v['carrier_mhz']:.4f} MHz at {v['speed_m_s']:.3f} m/s: measured "
                      f"{v['measured_db']:.2f} dB, predicted {v['predicted_db']:.2f} dB. "
                      f"Pass: {'yes' if v['pass'] else 'NO'}."]
            x = noise["crosstalk"]
            lines += ["", "S11 crosstalk, middle of three CAV frames at 55 mm, 0.8 µm pits: the "
                      "A/B difference against the followed track one frame either side:", "",
                      "| f (MHz) | cycles/mm | C predicted | C measured | Relative error | Pass |",
                      "|---|---|---|---|---|---|"]
            for r in x["rows"]:
                lines.append(f"| {r['mhz']:g} | {r['cycles_per_mm']:.1f} | {r['predicted_db']:.1f} dB "
                             f"| {r['measured_db']:.1f} dB | {r['relative_error']:.3f} "
                             f"| {'yes' if r['pass'] else 'NO'} |")
            lines += ["", f"Mean change {x['mean']:.3e} (predicted {x['mean_predicted']:.3e})."]
            worst = max((r["worst_fundamental_error"] for r in noise["tracking_offset"]), key=abs)
            lines += ["", f"S11 tracking offset {TRACKING_OFFSET_UM} µm, 0.8 µm pits: worst fundamental "
                      f"error {worst:+.1e} against `readout_transfer_pit` with the offset (blanking "
                      f"fundamental {noise['tracking_offset'][1]['measured_fundamental']:.5f}). Pass: "
                      f"{'yes' if all(r['pass'] for r in noise['tracking_offset']) else 'NO'}."]
            d = noise["detector"]
            lines += ["", f"S12 detector noise at CNR {DETECTOR_CNR_DB:g} dB: level "
                      f"{d['level_error_db']:+.3f} dB from the calibration, worst 2 MHz band "
                      f"{d['worst_band_error_db']:.2f} dB. Pass: {'yes' if d['pass'] else 'NO'}.",
                      "", "S12 `bbc_vlp830`: D8 → D9 against the fitted Fig. 8 response:", "",
                      "| f (MHz) | Fit | Error | Group delay | Pass |", "|---|---|---|---|---|"]
            for r in noise["vlp830"]:
                lines.append(f"| {r['mhz']:g} | {r['expected_db']:+.3f} dB | {r['error_db']:+.4f} dB "
                             f"| {r['group_delay_ns']:.1f} ns | {'yes' if r['pass'] else 'NO'} |")
    if "defects" in results:
        lines += defect_checks.report(results["defects"])
    if "audio_efm" in results:
        lines += (audio_efm_checks.report_pal if P is PAL
                  else audio_efm_checks.report)(results["audio_efm"])
    lines += ["", "## Summary", ""]
    for name, passed in results["checks"]:
        lines.append(f"- {name}: {'pass' if passed else 'FAIL'}")
    return "\n".join(lines) + "\n"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--build-dir", type=Path, default=REPO / "build")
    parser.add_argument("--skip-patterns", action="store_true")
    parser.add_argument("--skip-impairments", action="store_true")
    parser.add_argument("--skip-noise", action="store_true")
    parser.add_argument("--skip-audio", action="store_true")
    parser.add_argument("--skip-defects", action="store_true")
    parser.add_argument("--only-audio", action="store_true",
                        help="run only the audio and EFM checks (audio and EFM plan, Phase 5)")
    parser.add_argument("--standard", choices=sorted(PROFILES), default="ntsc",
                        help="the standard to check (default ntsc); PAL writes to "
                             "<build>/verification/pal/")
    args = parser.parse_args()

    global P
    P = PROFILES[args.standard]
    runner = Runner(args.build_dir.resolve(), "pal" if P is PAL else "")
    results = {"versions": {"ld-creator": tool_version([runner.ld_creator]),
                            "videosynth": tool_version(["videosynth"])},
               "checks": []}
    if not args.only_audio:
        print("videosynth: stage-check frame", flush=True)
        runner.videosynth(PROJECTS / P.vits_project)
        vits = runner.out / P.vits_cvbs

        all_taps = ["cvbs_input", "video_rate_converter", "group_delay_predistorter",
                    "video_pre_emphasis", "fm_phase_modulator", "recording_limiter",
                    "disc_cutter", "optical_readout", "rf_capture"]
        sweep_taps = ["video_pre_emphasis", "fm_phase_modulator", "recording_limiter",
                      "disc_cutter", "optical_readout"]
        print("ld-creator: radius sweep", flush=True)
        base = runner.disc("cav_055", vits, 0, cav(INNER_MM), "domesday_duplicator", all_taps)
        sweep = [base] + [runner.disc(name, vits, 0, g, "domesday_duplicator", sweep_taps)
                          for name, g in (("cav_080", cav(80.0)), ("cav_110", cav(110.0)),
                                          ("cav_145", cav(OUTER_MM)),
                                          *((f"clv_{v:g}", clv(v)) for v in P.clv_speeds))]

        print("checking S5, S3, S4", flush=True)
        results["s5"], ok = check_s5(base.tap("cvbs_input"), base)
        results["checks"].append(("S5 carrier at sync tip, blanking and white within ±5 kHz", ok))
        results["s3"], ok = check_s3(base.tap("video_rate_converter"),
                                     base.tap("group_delay_predistorter"))
        results["checks"].append(("S3 group delay in the middle third; magnitude ±0.1 dB", ok))
        results["s4"], ok = check_s4(base.tap("group_delay_predistorter"),
                                     base.tap("video_pre_emphasis"))
        results["checks"].append(("S4 magnitude within 0.05 dB of the analytic shelf", ok))
        if P.pilot_window_us:
            results["pilot"], ok = check_pilot_burst(base.tap("cvbs_input"),
                                                     base.tap("group_delay_predistorter"),
                                                     base.tap("video_pre_emphasis"),
                                                     base.tap("fm_phase_modulator"))
            results["checks"].append(("Pilot burst: S4 gain within 0.05 dB, S5 lowest carrier "
                                      "within ±5 kHz", ok))

        print("checking S7, S8, S11", flush=True)
        results["s7_s8"], all_ok = [], True
        results["s11_depth"], depth_ok = [], True
        results["s11_gain"] = []
        for r in sweep:
            s7, ok7 = check_s7(r)
            s8, ok8 = check_s8(r)
            results["s7_s8"].append((r.name, s7, s8))
            all_ok &= ok7 and ok8
            rows, ok = check_s11_depth(r)
            results["s11_depth"] += rows
            depth_ok &= ok
            if r.name in ("cav_055", "cav_145"):
                results["s11_gain"] += check_s11_video_gain(r)
        results["checks"].append((f"S7 edges within {P.s7_budget_s * 1e12:g} ps of φ = (k + ½)π; "
                                  "S8 track position", all_ok))
        results["checks"].append(("S11 modulation depth against radius", depth_ok))
        if P is PAL:
            print("reference demodulator (PAL plan Task 6.3)", flush=True)
            outer = next(r for r in sweep if r.name == "cav_145")
            results["reference_demod"], ok = check_reference_demod(runner, vits, outer)
            results["checks"].append(("Reference demodulator: the ideal disc decodes to the "
                                      "truth within the metrics' thresholds", ok))

        if not args.skip_impairments:
            print("ld-creator: disc impairments (plan Phase 8)", flush=True)
            results["impairments"] = {}
            ecc = runner.disc("cav_055_eccentric", vits, 0, cav(INNER_MM), "domesday_duplicator",
                              ["recording_limiter", "playback_mechanics"],
                              blocks={"playback_mechanics": {"eccentricity_um": P.eccentricity_um}})
            results["impairments"]["s10"], ok = check_s10_eccentricity(ecc, P.eccentricity_um * 1e-6)
            results["checks"].append(("S10 eccentricity: carrier modulation e/r and timing swing", ok))
            spec = runner.disc("cav_055_time_base_spectrum", vits, 0, cav(INNER_MM),
                               "domesday_duplicator",
                               ["recording_limiter", "disc_cutter", "playback_mechanics"],
                               blocks={"playback_mechanics": SPECTRUM})
            results["impairments"]["s10_spectrum"], ok = check_s10_spectrum(
                spec, SPECTRUM["time_base"])
            results["checks"].append(("S10 time-base spectrum: timing against the note's "
                                      "t′(τ), harmonics and phases from the RF", ok))
            expo = runner.disc("cav_055_exposure", vits, 0, cav(INNER_MM), "domesday_duplicator",
                               ["recording_limiter", "disc_cutter"],
                               cutter_keys={"exposure_model": "gaussian_spot",
                                            "cutting_spot_fwhm_um": CUTTING_SPOT_UM,
                                            "exposure_threshold": EXPOSURE_THRESHOLD})
            results["impairments"]["s8"], ok = check_s8_exposure(
                expo, CUTTING_SPOT_UM * 1e-6, EXPOSURE_THRESHOLD)
            results["checks"].append(("S8 cutting exposure: edges against the model", ok))
            results["impairments"]["s11"] = []
            focus_ok = True
            for name, mechanics in (("focus", {"focus_error_um": FOCUS_UM}),
                                    ("tangential_tilt",
                                     {"tangential_tilt_mrad": TANGENTIAL_TILT_MRAD})):
                run_ = runner.disc(f"cav_055_{name}", vits, 0, cav(INNER_MM), "domesday_duplicator",
                                   ["fm_phase_modulator", "optical_readout"],
                                   blocks={"playback_mechanics": mechanics})
                aberration = ra.pupil_aberration(mechanics.get("focus_error_um", 0.0) * 1e-6, 0.0,
                                                 mechanics.get("tangential_tilt_mrad", 0.0) * 1e-3)
                rows, ok = check_s11_depth(
                    run_, lambda v, a=aberration: abs(ra.readout_transfer_aberrated(v, a)))
                results["impairments"]["s11"] += rows
                focus_ok &= ok
            results["checks"].append(("S11 focus and tilt: modulation depth against the aberrated MTF",
                                      focus_ok))
            geometry = runner.disc("cav_055_pit_geometry", vits, 0, cav(INNER_MM), "domesday_duplicator",
                                   ["fm_phase_modulator", "optical_readout"],
                                   blocks={"disc_replicator": {"pit_width_um": PIT_WIDTH_UM,
                                                               "wall_angle_deg": WALL_ANGLE_DEG},
                                           "optical_readout": dict(LINEAR)})
            depth = ra.READOUT_WAVELENGTH_M / (4 * ra.SUBSTRATE_INDEX)
            run_m = depth * math.tan(math.radians(WALL_ANGLE_DEG))
            pit_h = lambda v: abs(ra.readout_transfer_pit(v, PIT_WIDTH_UM * 1e-6, run_m))
            rows, ok = check_s11_depth(geometry, pit_h, contrast=1.0,
                                       dc_gain=ra.readout_transfer_pit(0.0, PIT_WIDTH_UM * 1e-6, run_m))
            results["impairments"]["s11"] += rows
            results["checks"].append(("S11 pit geometry: modulation depth against the pit transfer",
                                      ok))

        if not args.skip_impairments:
            print("ld-creator: phase-pit readout (plan Task 10.1)", flush=True)
            depth = ra.READOUT_WAVELENGTH_M / (4 * ra.SUBSTRATE_INDEX)
            run_m = depth * math.tan(math.radians(WALL_ANGLE_DEG))
            results["phase_pit"], phase_ok = [], True
            for name, radius, width in (("055", INNER_MM, PRODUCTION_PIT_UM),
                                        ("055_wide", INNER_MM, PIT_WIDTH_UM),
                                        ("145", OUTER_MM, PRODUCTION_PIT_UM)):
                run_ = runner.disc(f"cav_{name}_phase_pit", vits, 0, cav(radius),
                                   "domesday_duplicator", ["fm_phase_modulator", "optical_readout"],
                                   blocks={"disc_replicator": {"pit_width_um": width,
                                                               "wall_angle_deg": WALL_ANGLE_DEG}})
                rows, ok = check_s11_phase_pit(run_, width * 1e-6, run_m)
                results["phase_pit"] += rows
                phase_ok &= ok
            results["checks"].append(("S11 phase-pit readout: mean and harmonics 1–3 against an "
                                      "independent pupil integration", phase_ok))

        if not args.skip_noise:
            print("ld-creator: noise, crosstalk and player front end (plan Phase 9)", flush=True)
            noise = results["noise"] = {"surface": []}
            print("rf_analysis: roughness spectrum table", flush=True)
            roughness = ra.RoughnessTable()
            surface_ok = True
            for name, radius in (("055", INNER_MM), ("145", OUTER_MM)):
                clean = runner.disc(f"cav_{name}_clean", vits, 0, cav(radius), "domesday_duplicator",
                                    ["optical_readout"])
                noisy = runner.disc(f"cav_{name}_surface_noise", vits, 0, cav(radius),
                                    "domesday_duplicator", ["optical_readout"],
                                    blocks={"disc_replicator": {"noise_cnr_db": P.surface_cnr_db}})
                rows, ok = check_surface_noise(clean, noisy, roughness, P.surface_cnr_db)
                noise["surface"] += rows
                surface_ok &= ok
                if name == "055":
                    noise["video_snr"], ok = check_video_snr(clean, noisy, roughness,
                                                             P.surface_cnr_db)
                    results["checks"].append(("S11 surface noise: video SNR at blanking against the "
                                              "prediction (§12.2.2)", ok))
            results["checks"].append(("S11 surface noise: density against 2ρ·R(f/v)/v at 55 and "
                                      "145 mm", surface_ok))

            print("videosynth: test patterns (crosstalk frames)", flush=True)
            runner.videosynth(PROJECTS / P.patterns_project)
            patterns = runner.out / P.patterns_cvbs
            depth = ra.READOUT_WAVELENGTH_M / (4 * ra.SUBSTRATE_INDEX)
            wall_run = depth * math.tan(math.radians(WALL_ANGLE_DEG))
            pits = {"pit_width_um": PIT_WIDTH_UM, "wall_angle_deg": WALL_ANGLE_DEG}
            blank = runner.disc("cav_055_pits_3frames", patterns, 0, cav(INNER_MM),
                                "domesday_duplicator", ["optical_readout"],
                                blocks={"disc_replicator": pits,
                                        "optical_readout": dict(LINEAR)}, frames=3)
            recorded = runner.disc("cav_055_crosstalk_3frames", patterns, 0, cav(INNER_MM),
                                   "domesday_duplicator", ["optical_readout"],
                                   blocks={"disc_replicator": pits,
                                           "optical_readout": {**LINEAR,
                                                               "adjacent_tracks": "recorded"}},
                                   frames=3)
            noise["crosstalk"], ok = check_crosstalk(blank, recorded, PIT_WIDTH_UM * 1e-6, wall_run)
            results["checks"].append(("S11 crosstalk: neighbour transfer H(ν; p)/H(ν; 0) and mean",
                                      ok))

            offset = runner.disc("cav_055_tracking_offset", vits, 0, cav(INNER_MM),
                                 "domesday_duplicator", ["fm_phase_modulator", "optical_readout"],
                                 blocks={"disc_replicator": pits,
                                         "optical_readout": dict(LINEAR),
                                         "playback_mechanics": {"tracking_offset_um":
                                                                TRACKING_OFFSET_UM}})
            offset_m = TRACKING_OFFSET_UM * 1e-6
            rows, ok = check_s11_depth(
                offset, lambda v: abs(ra.readout_transfer_pit(v, PIT_WIDTH_UM * 1e-6, wall_run,
                                                              offset_m=offset_m)),
                contrast=1.0,
                dc_gain=ra.readout_transfer_pit(0.0, PIT_WIDTH_UM * 1e-6, wall_run,
                                                offset_m=offset_m))
            noise["tracking_offset"] = rows
            results["checks"].append(("S11 tracking offset: modulation depth against the offset "
                                      "transfer", ok))

            clean = runner.disc("cav_055_front_end_clean", vits, 0, cav(INNER_MM),
                                "domesday_duplicator", ["optical_readout", "player_front_end"])
            noisy = runner.disc("cav_055_detector_noise", vits, 0, cav(INNER_MM),
                                "domesday_duplicator", ["optical_readout", "player_front_end"],
                                blocks={"player_front_end": {"noise_cnr_db": DETECTOR_CNR_DB}})
            noise["detector"], ok = check_detector_noise(clean, noisy, DETECTOR_CNR_DB)
            results["checks"].append(("S12 detector noise: white at the calibrated level", ok))
            vlp = runner.disc("cav_055_vlp830", vits, 0, cav(INNER_MM), "domesday_duplicator",
                              ["optical_readout", "player_front_end"],
                              blocks={"player_front_end": {"profile": "bbc_vlp830"}})
            noise["vlp830"], ok = check_vlp830(vlp)
            results["checks"].append(("S12 bbc_vlp830: D8 → D9 against the fitted response", ok))

        if not args.skip_defects:
            patterns = runner.out / P.patterns_cvbs
            if not patterns.exists():
                print("videosynth: test patterns (defect frames)", flush=True)
                runner.videosynth(PROJECTS / P.patterns_project)
            results["defects"], defect_results = defect_checks.run_checks(
                runner, P, cav(defect_checks.RADIUS_MM), patterns)
            results["checks"] += defect_results

        if not args.skip_patterns:
            print("videosynth: test patterns", flush=True)
            runner.videosynth(PROJECTS / P.patterns_project)
            patterns = runner.out / P.patterns_cvbs
            results["patterns"] = []
            for i, name in enumerate(P.patterns):
                print(f"pattern {name}", flush=True)
                inner = runner.disc(f"pattern_{i:02d}_inner", patterns, i, cav(INNER_MM),
                                    "domesday_duplicator",
                                    ["fm_phase_modulator", "player_front_end", "rf_capture"])
                outer = runner.disc(f"pattern_{i:02d}_outer", patterns, i, cav(OUTER_MM),
                                    "domesday_duplicator", ["player_front_end", "rf_capture"])
                ideal = runner.disc(f"pattern_{i:02d}_outer_ideal", patterns, i, cav(OUTER_MM),
                                    "ideal", ["rf_capture"])
                results["patterns"].append(survey_pattern(i, inner, outer, ideal))

    if not args.skip_audio:
        audio_run = audio_efm_checks.run_pal_checks if P is PAL else audio_efm_checks.run_checks
        audio_results, audio_checks = audio_run(runner, cav(INNER_MM))
        results["audio_efm"] = audio_results
        results["checks"] += audio_checks

    text = report(results)
    (runner.out / "results.md").write_text(text)
    (runner.out / "results.json").write_text(json.dumps(results, indent=2, default=str))
    print(text)
    return 0 if all(passed for _, passed in results["checks"]) else 1


if __name__ == "__main__":
    sys.exit(main())
