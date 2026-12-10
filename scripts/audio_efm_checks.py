# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""The audio and EFM checks of `verify_stages.py` (audio and EFM plan, Phase 5).

Written from the A3, A4, S6, E1 and E2 notes and IEC 60857 alone; imports
nothing from ld-creator. `verify_stages.py` calls `run_checks` with its
runner and adds the results to its report:

- Task 5.1: both committed videosynth projects and their ld-creator
  projects pass `--validate`, on media made by `audio_efm_test_media.py`.
- Task 5.2: the subcarrier frequencies and the S6 lines from the D4 edges
  (closed form against an exact edge transform); the A4 deviation of a
  1 kHz tone from its tap against the WAV; the pre-emphasis response of
  the sweep, demodulated from the RF, against 100 kHz·|1 + jωt₁|; the EFM
  in the subcarrier band.
- Task 5.3: the reference demodulator's audio (`reference_demod.py audio`)
  against the WAV: level, response, THD+N, noise, crosstalk, polarity,
  delay.
- Task 5.4: `efm_measure.py` on the pit pattern: t-values with an ideal
  clock, the Figure 25 level and the spectrum's shape.
- Task 5.5: the spectrum of the RF below 3.5 MHz, the residual above
  Nyquist with and without audio and EFM, the DdD capture chain's transfer
  over the EFM band, and the EFM recovered from the captured RF.

`verify_stages.py --standard pal` calls `run_pal_checks` instead (PAL plan
Task 6.4), from the IEC 60856 values alone. A PAL disc carries analogue
audio or EFM, never both (Amendment 2 §13.4), so the analogue checks run on
`scripts/projects/pal_audio_round_trip_videosynth.yaml` and the EFM checks
on the PAL digital silence and data gap of `tests/functional/projects`: the
S6 lines at −26 dB with the subcarriers at 43.75 and 68.25 fH and their
frequencies; the A4 deviation of 1 kHz; the A3 pre-emphasis of the sweep
and the multitone from the RF; the reference demodulator's deviation and
audio (1920 samples per frame: level, response, crosstalk, noise); the EFM t-values from D4 and
from the DdD RF, placed by the PAL E1 contract (294 EFM frames per frame);
and the Figure 26 level, −27 dB.
"""

from __future__ import annotations

import json
import math
import shutil
import subprocess
import sys
from dataclasses import dataclass
from pathlib import Path

import numpy as np

import audio_compare
from audio_compare import (MULTITONE_SETTLE_SAMPLES, RESPONSE_POINTS_HZ, band_response, fit_tone,
                           read_wav, section_window, wav_index_of_frame)
import audio_efm_test_media as media
import efm_measure as em
import playback_checks
import reference_demod as rd
import rf_analysis as ra

REPO = Path(__file__).resolve().parents[1]
PROJECTS = REPO / "tests" / "functional" / "projects"
AUDIO_VIDEOSYNTH = PROJECTS / "ntsc_audio_efm_round_trip_videosynth.yaml"
DATA_VIDEOSYNTH = PROJECTS / "ntsc_efm_data_round_trip_videosynth.yaml"
AUDIO_DISC = PROJECTS / "ntsc_audio_efm_round_trip.yaml"
DATA_DISC = PROJECTS / "ntsc_efm_data_round_trip.yaml"

# --- The audio project's sections (ntsc_audio_efm_round_trip_videosynth.yaml) -
SECTIONS = audio_compare.SECTIONS
DATA_SECTIONS = {"DataA": (70, 130), "DataGap": (130, 145), "DataB": (145, 205)}
TONE_HZ = audio_compare.TONE_HZ
TONE_AMPLITUDE = 10 ** (-10 / 20)  # -10 dBFS
SWEEP_HZ = (20.0, 20_000.0)

# --- Clocks and model values (A4, S6 notes) ------------------------------------
FH_HZ = 4.5e6 / 286
F_I_HZ, F_II_HZ = 146.25 * FH_HZ, 178.75 * FH_HZ  # IEC 60857 §8
CARRIER_HZ = 514.8 * FH_HZ  # 8.1 MHz, the S5 blanking carrier
T1_S = 75e-6  # A3
DEVIATION_HZ = 100e3  # A4: full scale
AUDIO_RATE_HZ = 48_000
FSC_HZ = 315e6 / 88
DATUM_S = (57 / 90) / (4 * FSC_HZ)
FRAME_S = 1001 / 30000
ANALOGUE_DB, ANALOGUE_WITH_EFM_DB, EFM_DB = -26.0, -30.0, -27.0  # §7.2.2, §13.4, §13.1.5

# --- Tolerances ----------------------------------------------------------------
LEVEL_TOLERANCE_DB = 0.05  # plan Task 4.4 allows ±0.1 dB; half of it here
EFM_LEVEL_TOLERANCE_DB = 0.1  # plan Task 5.4
LINE_TOLERANCE_DB = 0.05  # S6 lines against the closed form, without EFM
FREQUENCY_TOLERANCE_HZ = 0.01  # line-locked subcarriers (A4)
A4_TOLERANCE_DB, A4_TOLERANCE_DEG = 0.01, 0.1  # plan Task 3.1, as the A4 unit test
PRE_EMPHASIS_TOLERANCE_DB = 0.05  # the sweep from the RF, 20 Hz-20 kHz
SUBCARRIER_EFM_TOLERANCE_DB = 1.5  # against the S6 note's time-domain estimate

# --- Settings --------------------------------------------------------------------
LEVEL_FRAMES = (62, 10)  # Silence, after the section's first frames
A4_FRAMES = (130, 2)  # ToneI
EFM_PROGRAMME_FRAMES = (135, 4)  # ToneI with 75 % bars
DATA_FRAMES = (125, 25)  # DataA into the gap and out of it into DataB
PROGRAMME_FRAMES = (60, 250)  # Silence to 10 frames into the lead-out
OCCUPANCY_FRAME = 135
RF_BANDS_MHZ = ((0.0, 0.02), (0.02, 0.5), (0.5, 1.0), (1.0, 1.75), (1.75, 2.15),
                (2.15, 2.45), (2.45, 2.66), (2.66, 2.96), (2.96, 3.5))
TRANSFER_POINTS_HZ = (2e3, 5e3, 10e3, 20e3, 50e3, 100e3, 300e3, 1e6, 1.5e6, 1.75e6)
AC_COUPLING_HZ = 1 / (2 * math.pi * 500 * 100e-9)  # S13: C401 into 500 ohm
SHELF_ZERO_HZ, SHELF_POLE_HZ = 936.0, 7960.0  # S13: the OPA690 stage at switch "1000"

# S6 note, "EFM in the subcarrier band": 30 kHz, re each subcarrier line,
# 100 kHz from it (the note's estimate, either side). 200 kHz below is
# reported; above, subcarrier II's neighbourhood holds the f_c − f_I − f_II
# line.
SUBCARRIER_EFM_NOTE_DB = {(c, o): -44.0 for c in ("I", "II") for o in (-100e3, 100e3)}

# Lines of b(t) = Σ c_n(s)·cos nφ at n·f_c + p·f_I + q·f_II (S6 note).
LINES = [("subcarrier I", 0, 1, 0), ("subcarrier II", 0, 0, 1),
         ("2f_I − f_II", 0, 2, -1), ("2f_II − f_I", 0, -1, 2),
         ("f_c − 2f_I", 1, -2, 0), ("f_c + 2f_I", 1, 2, 0),
         ("f_c − 2f_II", 1, 0, -2), ("f_c + 2f_II", 1, 0, 2),
         ("f_c − f_I − f_II", 1, -1, -1), ("f_c + f_I + f_II", 1, 1, 1),
         ("f_c − f_II + f_I", 1, 1, -1), ("f_c + f_II − f_I", 1, -1, 1),
         ("2f_c − f_I", 2, -1, 0), ("2f_c + f_I", 2, 1, 0)]


# --- PAL (IEC 60856; PAL plan Task 6.4) --------------------------------------------


@dataclass(frozen=True)
class AudioStandard:
    name: str
    subcarriers_hz: tuple  # channels I and II
    carrier_hz: float  # the blanking carrier, unmodulated on a blanked copy
    datum_s: float  # WAV sample 0 after 0H of frame 0 (A1)
    audio_per_frame: int  # 48 kHz samples per frame
    frame_samples: int  # 4fsc samples per CVBS frame
    blank_span: tuple  # stored samples of a blank VBI line, for blank_copy


PAL_FH_HZ = 15_625.0
# IEC 60856 §8: 43.75 fH and 68.25 fH; §9.1: blanking at 7.1 MHz = 454.4 fH.
# Line 12 of frame 2 (blank, lines 7–15 of the pinned videosynth): its 0H
# falls 11·709 379/625 − ½ = 12 484.6 stored samples into the frame, and
# samples 200–800 after it are 11.3–45.1 µs.
PAL = AudioStandard("PAL", (43.75 * PAL_FH_HZ, 68.25 * PAL_FH_HZ), 454.4 * PAL_FH_HZ,
                    em.PAL.datum_s, 1920, 709_379,
                    (2 * 709_379 + 12_485 + 200, 2 * 709_379 + 12_485 + 800))
PROJECT_SCRIPTS = REPO / "scripts" / "projects"
PAL_AUDIO_VIDEOSYNTH = PROJECT_SCRIPTS / "pal_audio_round_trip_videosynth.yaml"
PAL_SILENCE_VIDEOSYNTH = PROJECTS / "pal_efm_digital_silence_videosynth.yaml"
PAL_DATA_VIDEOSYNTH = PROJECTS / "pal_efm_data_gap_videosynth.yaml"
PAL_LEVEL_FRAMES = (2, 8)  # Silence, frames 0–11
PAL_TONE_FRAMES = (13, 4)  # ToneI, frames 12–17, after its first frame
PAL_SILENCE_FRAMES = (2, 10)  # Silence, for the audio noise
PAL_EFM_FRAMES = (5, 10)  # of the 60-frame digital silence
PAL_DATA_FRAMES = (3, 9)  # DataA into the gap (frames 6–8) and out of it into DataB
PAL_SWEEP_FRAMES = (18, 93)  # 20 Hz–20 kHz at −20 dBFS, 3 s
PAL_MULTITONE_FRAME = 93  # audio_efm_multitone.wav, frames 93–122
PAL_PROGRAMME_FRAMES = (0, 123)
REFERENCE_LEVEL_DB, REFERENCE_PHASE_DEG = 0.1, 5.0  # AU1, as the NTSC check
REFERENCE_RESPONSE_DB, REFERENCE_RESPONSE_LIMIT_HZ = 0.5, 15e3  # AU2


# --- Closed forms (S6 note, "The recorded waveform, exactly") ------------------------


def line_predictions(a, lines=LINES, m=256):
    """Each line's amplitude re the carrier line, for silent subcarriers at a.

    b = Σ_n c_n(s)·cos nφ with c_0 = −(2/π)·arcsin s and
    c_n = (4/(nπ))·sin(n·arccos s), s = −a·(cos θ_I + cos θ_II). A line at
    n·f_c + p·f_I + q·f_II has amplitude |E[c_n·e^{−j(pθ_I + qθ_II)}]|, twice
    that for n = 0; the expectation is over two uniform phases, exact to
    rounding on an m × m periodic grid.
    """
    theta = 2 * np.pi * np.arange(m) / m
    t1, t2 = np.meshgrid(theta, theta, indexing="ij")
    s = -a * (np.cos(t1) + np.cos(t2))

    def coefficient(n):
        return -(2 / np.pi) * np.arcsin(s) if n == 0 else 4 / (n * np.pi) * np.sin(n * np.arccos(s))

    def amplitude(n, p, q):
        value = abs(np.mean(coefficient(n) * np.exp(-1j * (p * t1 + q * t2))))
        return 2 * value if n == 0 else value

    carrier = amplitude(1, 0, 0)
    return {name: 20 * math.log10(amplitude(n, p, q) / carrier) for name, n, p, q in lines}


def solve_subcarrier_amplitude(level_db, m=256):
    """a for a subcarrier line `level_db` re the carrier, no EFM (S6, closed form)."""
    lo, hi = 0.01, 0.4
    for _ in range(60):
        mid = 0.5 * (lo + hi)
        level = line_predictions(mid, LINES[:1], m)["subcarrier I"]
        lo, hi = (mid, hi) if level < level_db else (lo, mid)
    return 0.5 * (lo + hi)


def line_frequency(n, p, q, carrier_hz, subcarriers_hz=None):
    f_i, f_ii = subcarriers_hz or (F_I_HZ, F_II_HZ)
    return n * carrier_hz + p * f_i + q * f_ii


# --- Inputs ------------------------------------------------------------------------------


def wav_time(m, first_frame, std=None):
    """Time of WAV sample m from the run's 0H (docs/reference/diagnostic-taps.md)."""
    if std is not None:
        return (np.asarray(m, float) - std.audio_per_frame * first_frame) / AUDIO_RATE_HZ + std.datum_s
    return (np.asarray(m, float) - 8008 * first_frame / 5) / AUDIO_RATE_HZ + DATUM_S


def blank_copy(out: Path, base: str, name: str, wavs, std=None) -> Path:
    """A copy of a project's video with every sample at blanking.

    The carrier is then unmodulated at 8.1 MHz, so its line stands alone in
    the pit pattern's spectrum, as S6 measures a level (decision 5), and no
    video sideband reaches the EFM band. The WAV pairs are linked beside it
    under the copy's name.
    """
    source = out / f"{base}.cvbs"
    samples = np.memmap(source, dtype="<i2", mode="r")
    if std is None:
        frame = 910 * 525
        line12 = samples[60 * frame + 11 * 910:60 * frame + 12 * 910]  # a blank VBI line
        flat = line12[200:800]
    else:
        frame, (first, last) = std.frame_samples, std.blank_span
        flat = samples[first:last]
    code = int(np.median(flat))
    if not np.all(flat == code):
        raise RuntimeError(f"the blank line of {base} is not flat blanking")
    target = out / f"{name}.cvbs"
    with target.open("wb") as handle:
        block = np.full(frame, code, dtype="<i2").tobytes()
        for _ in range(samples.size // frame):
            handle.write(block)
    shutil.copyfile(out / f"{base}.meta", out / f"{name}.meta")
    for pair in wavs:
        link = out / f"{name}_audio_{pair}.wav"
        if link.exists() or link.is_symlink():
            link.unlink()
        link.symlink_to(out / f"{base}_audio_{pair}.wav")
    return target


# --- Task 5.1 --------------------------------------------------------------------------------


def validate_projects(runner) -> list:
    rows = []
    for name, command in (
            ("videosynth --validate, audio and EFM",
             ["videosynth", "--project", AUDIO_VIDEOSYNTH, "--output-root", runner.out, "--validate"]),
            ("videosynth --validate, EFM data",
             ["videosynth", "--project", DATA_VIDEOSYNTH, "--output-root", runner.out, "--validate"])):
        rows.append((name, run_ok(command, runner.log)))
    runner.videosynth(AUDIO_VIDEOSYNTH)
    runner.videosynth(DATA_VIDEOSYNTH)
    for name, project in (("ld-creator --validate, audio and EFM", AUDIO_DISC),
                          ("ld-creator --validate, EFM data", DATA_DISC)):
        rows.append((name, run_ok([runner.ld_creator, "--project", project, "--output-root",
                                   runner.out, "--validate"], runner.log)))
    return rows


def run_ok(command, log) -> bool:
    log.write("$ " + " ".join(str(c) for c in command) + "\n")
    log.flush()
    return subprocess.run([str(c) for c in command], stdout=log,
                          stderr=subprocess.STDOUT).returncode == 0


# --- Task 5.2 --------------------------------------------------------------------------------


def edges_of(run):
    tap = run.tap("recording_limiter")
    return (tap.records["time_s"], tap.records["polarity"],
            float(tap.descriptor["range_begin"]) + 1e-3, float(tap.descriptor["range_end"]) - 1e-3)


def check_lines(run, level_db, with_efm: bool, std=None):
    """The S6 lines of the pit pattern, from the edges, against the closed form."""
    subcarriers = (F_I_HZ, F_II_HZ) if std is None else std.subcarriers_hz
    times, polarity, t0, t1 = edges_of(run)
    carrier_hz, carrier = em.carrier_line(times, polarity, t0, t1,
                                          CARRIER_HZ if std is None else std.carrier_hz)
    a = solve_subcarrier_amplitude(level_db)
    predicted = line_predictions(a)
    rows, ok = [], True
    names = [line for line in LINES if not with_efm or line[1:] in ((0, 1, 0), (0, 0, 1))]
    for name, n, p, q in names:
        frequency = line_frequency(n, p, q, carrier_hz, subcarriers)
        amplitude = abs(ra.pulse_spectrum_line(times, polarity, frequency, t0, t1))
        measured = 20 * math.log10(amplitude / carrier)
        if name.startswith("subcarrier"):
            expected, tolerance = level_db, LEVEL_TOLERANCE_DB
        else:
            expected, tolerance = predicted[name], LINE_TOLERANCE_DB
        good = abs(measured - expected) <= tolerance
        ok &= good
        rows.append({"line": name, "mhz": frequency / 1e6,
                     "measured_db": measured, "predicted_db": expected,
                     "closed_form_db": predicted[name], "pass": good})
    frequencies = []
    if not with_efm:  # the subcarriers' frequencies, from the phase over two halves
        for name, f in zip(("I", "II"), subcarriers):
            mid = 0.5 * (t0 + t1)
            z0 = ra.pulse_spectrum_line(times, polarity, f, t0, mid)
            z1 = ra.pulse_spectrum_line(times, polarity, f, mid, t1)
            # A line at f + δ advances its phase by 2πδ·(mid − t0) between halves
            # that start (mid − t0) apart, beyond the 2πf·(mid − t0) the
            # reference e^{−j2πft} already removes.
            error = np.angle(z1 / z0) / (2 * np.pi * (mid - t0))
            good = abs(error) <= FREQUENCY_TOLERANCE_HZ
            ok &= good
            frequencies.append({"channel": name, "nominal_hz": f, "error_hz": float(error),
                                "pass": good})
    return {"run": run.name, "a": a, "carrier_hz": carrier_hz, "carrier_amplitude": carrier,
            "lines": rows, "frequencies": frequencies}, ok


def check_subcarrier_efm(run, lines):
    """The EFM in each subcarrier's neighbourhood, in 30 kHz, re its line."""
    times, polarity, t0, t1 = edges_of(run)
    f, psd = em.pulse_spectrum(times, polarity, t0, t1)
    rows, ok = [], True
    for row in lines["lines"]:
        channel = row["line"].split()[-1]
        line_power = (10 ** (row["measured_db"] / 20) * lines["carrier_amplitude"]) ** 2 / 2
        centre = row["mhz"] * 1e6
        for offset in (-100e3, 100e3, -200e3):
            db = 10 * math.log10(em.rbw_power(f, psd, centre + offset) / line_power)
            note = SUBCARRIER_EFM_NOTE_DB.get((channel, offset))
            judged = note is not None
            good = not judged or abs(db - note) <= SUBCARRIER_EFM_TOLERANCE_DB
            ok &= good
            rows.append({"channel": channel, "offset_khz": offset / 1e3, "measured_db": db,
                         "note_db": note, "judged": judged, "pass": good})
    return rows, ok


def check_a4(run, wav, frames=A4_FRAMES, std=None):
    """The A4 deviation of the 1 kHz tone against 100 kHz·A·(1 + jωt₁) from the WAV."""
    tap = run.tap("audio_subcarrier_modulator")
    t = tap.times()
    first_frame = frames[0]
    index = wav_index_of_frame if std is None else (lambda k: std.audio_per_frame * k)
    m = np.arange(math.ceil(index(first_frame) + 0.01 * AUDIO_RATE_HZ),
                  index(first_frame + frames[1]))
    truth = fit_tone(wav_time(m, first_frame, std), wav[m, 0], TONE_HZ)
    measured = fit_tone(t, tap.samples[:, 0], TONE_HZ)
    expected = DEVIATION_HZ * truth * (1 + 2j * np.pi * TONE_HZ * T1_S)
    error_db = 20 * math.log10(abs(measured) / abs(expected))
    error_deg = math.degrees(np.angle(measured / expected))
    other = float(np.max(np.abs(tap.samples[:, 1])))
    ok = abs(error_db) <= A4_TOLERANCE_DB and abs(error_deg) <= A4_TOLERANCE_DEG and other == 0.0
    return {"peak_khz": abs(measured) / 1e3, "expected_peak_khz": abs(expected) / 1e3,
            "error_db": error_db, "error_deg": error_deg, "channel_ii_max_hz": other}, ok


def check_pre_emphasis(m0, deviation, wav, window=None):
    """The sweep's deviation, demodulated from the RF, against 100 kHz·|1 + jωt₁|."""
    lo, hi = window or section_window("Sweep", 0.0)
    rows, ok = [], True
    for c, channel in enumerate(("I", "II")):
        x = wav[lo:hi, c]
        y = deviation[lo - m0:hi - m0, c] / DEVIATION_HZ
        for f in RESPONSE_POINTS_HZ:
            h = band_response(x, y, AUDIO_RATE_HZ, f)
            expected = abs(band_response(x, None, AUDIO_RATE_HZ, f,
                                         model=lambda ff: 1 + 2j * np.pi * ff * T1_S))
            error = 20 * math.log10(abs(h) / expected)
            good = abs(error) <= PRE_EMPHASIS_TOLERANCE_DB
            ok &= good
            rows.append({"channel": channel, "hz": f, "expected_db": 20 * math.log10(expected),
                         "error_db": error, "pass": good})
    return rows, ok


def check_pre_emphasis_multitone(m0, deviation, wav, first=None):
    """Each multitone tone's deviation against 100 kHz·(1 + jωt₁)·X, exactly on its bin.

    `first` is the WAV index of the section's first sample (default: NTSC's).
    """
    if first is None:
        first = wav_index_of_frame(SECTIONS["Multitone"][0])
    lo = first + MULTITONE_SETTLE_SAMPLES
    hi = lo + AUDIO_RATE_HZ
    tones = media.multitone_frequencies()
    rows, ok = [], True
    for c, channel in enumerate(("I", "II")):
        own = tones[c::2].astype(int)
        X = np.fft.rfft(wav[lo:hi, c])[own]
        Y = np.fft.rfft(deviation[lo - m0:hi - m0, c])[own] / DEVIATION_HZ
        h = Y / (X * (1 + 2j * np.pi * own * T1_S))
        error_db = 20 * np.log10(np.abs(h))
        error_deg = np.degrees(np.angle(h))
        good = bool(np.all(np.abs(error_db) <= PRE_EMPHASIS_TOLERANCE_DB))
        ok &= good
        rows.append({"channel": channel, "tones": own.tolist(),
                     "worst_db": float(np.max(np.abs(error_db))),
                     "worst_deg": float(np.max(np.abs(error_deg))), "pass": good})
    return rows, ok


# --- Task 5.3 -----------------------------------------------------------------------------------


def check_reference_audio(m0, audio, wav):
    """The reference demodulator's audio against the WAV (metrics AU1-AU7).

    The measurements are audio_compare.py's, which the round trip uses on
    ld-decode's audio; here the decode's sample k is the WAV's m0 + k, its
    full scale is the WAV's, and its polarity must be positive (§8.2).
    """
    aligned = np.zeros_like(wav)
    n = min(audio.shape[0], wav.shape[0] - m0)
    aligned[m0:m0 + n] = audio[:n]
    results, ok = audio_compare.measure(wav, aligned, gain_db=0.0, polarity="positive")
    ok &= results["polarity"] == "positive"
    return results, ok


# --- Task 5.5 -----------------------------------------------------------------------------------


def rf_spectrum_bands(rf, rate_hz=40e6):
    f, psd = ra.power_spectrum(rf, rate_hz, segment=1 << 20)
    df = f[1] - f[0]
    carrier = np.sum(psd[np.abs(f - CARRIER_HZ) < 1.5e6]) * df  # the FM carrier's main lobe
    total = np.sum(psd) * df
    rows = []
    for lo, hi in RF_BANDS_MHZ:
        sel = (f >= lo * 1e6) & (f < hi * 1e6)
        rows.append({"band_mhz": (lo, hi), "db_re_total": 10 * math.log10(np.sum(psd[sel]) * df / total),
                     "db_re_carrier": 10 * math.log10(np.sum(psd[sel]) * df / carrier)})
    return rows


def capture_transfer(run):
    """D9 → D9 filtered over the EFM band, against the S13 coupling and shelf."""
    x = run.tap("player_front_end").samples
    y = run.tap("rf_capture").samples
    rate = run.tap("rf_capture").rate_hz
    f, h, pxx = ra.transfer_function(x, y, rate, segment=1 << 22)
    norm = ra.band_average_response(f, h, pxx, 1.0e6, 0.2e6)
    rows = []
    for point in TRANSFER_POINTS_HZ:
        measured = ra.band_average_response(f, h, pxx, point, point * 0.1) / norm
        jf = 1j * point
        model = jf / (jf + AC_COUPLING_HZ) * (jf + SHELF_ZERO_HZ) / (jf + SHELF_POLE_HZ)
        rows.append({"hz": point, "measured_db": 20 * math.log10(abs(measured)),
                     "model_db": 20 * math.log10(abs(model))})
    return rows


# --- Everything -------------------------------------------------------------------------------


def run_checks(runner, cav_geometry) -> tuple[dict, list]:
    """Runs Phase 5 and returns (results, [(check name, passed)])."""
    out = runner.out
    checks, results = [], {}
    print("audio and EFM: test media and projects (Task 5.1)", flush=True)
    log = runner.log
    log.write("$ audio_efm_test_media.py " + str(out) + "\n")
    stdout = sys.stdout
    try:
        sys.stdout = log
        media.main(["audio_efm_test_media.py", str(out)])
    finally:
        sys.stdout = stdout
    results["projects"] = validate_projects(runner)
    checks.append(("Task 5.1: both audio and EFM projects pass videosynth and ld-creator "
                   "--validate", all(ok for _, ok in results["projects"])))

    cvbs = out / "audio_efm_round_trip.cvbs"
    efm = {"efm_path": str(out / "audio_efm_round_trip.efm")}
    audio = {"audio_pair": 0}
    wav = read_wav(out / "audio_efm_round_trip_audio_0.wav")
    blank = blank_copy(out, "audio_efm_round_trip", "audio_efm_blank", (0, 1))

    print("ld-creator: S6 lines (Task 5.2)", flush=True)
    first, count = LEVEL_FRAMES
    analogue = runner.disc("audio_lines", blank, first, cav_geometry, "domesday_duplicator",
                           ["recording_limiter"], frames=count, inputs=audio)
    results["lines"], ok = check_lines(analogue, ANALOGUE_DB, with_efm=False)
    checks.append(("S6 lines without EFM: subcarriers at −26 dB, products against the closed "
                   "form; subcarrier frequencies", ok))
    with_efm = runner.disc("audio_efm_lines", blank, first, cav_geometry, "domesday_duplicator",
                           ["recording_limiter"], frames=count, inputs={**audio, **efm})
    results["lines_efm"], ok = check_lines(with_efm, ANALOGUE_WITH_EFM_DB, with_efm=True)
    checks.append(("S6 lines with EFM: subcarriers at −30 dB", ok))
    results["subcarrier_efm"], ok = check_subcarrier_efm(with_efm, results["lines_efm"])
    checks.append(("S6 EFM in the subcarrier band against the note", ok))

    print("ld-creator: A4 tap (Task 5.2)", flush=True)
    a4 = runner.disc("audio_a4", cvbs, A4_FRAMES[0], cav_geometry, "domesday_duplicator",
                     ["audio_subcarrier_modulator"], frames=A4_FRAMES[1], inputs={**audio, **efm})
    results["a4"], ok = check_a4(a4, wav)
    checks.append(("A4 deviation of 1 kHz against 100 kHz·A·(1 + jωt₁) from the WAV", ok))

    print("ld-creator: EFM (Task 5.4)", flush=True)
    stretches = em.read_truth(out / "audio_efm_round_trip.efm")
    times, polarity, t0, t1 = edges_of(with_efm)
    results["efm_silence"] = em.recover(em.edge_source(times, polarity), em.CELLS_PER_BIT * em.F_BIT_HZ,
                                        stretches, first, t0, t1)
    level = em.efm_level(times, polarity, t0, t1)
    shape = em.spectrum_shape(level, stretches, first, t0, t1)
    level.pop("spectrum")
    results["efm_level"], results["efm_shape"] = level, shape
    ok = abs(level["level_db"] - EFM_DB) <= EFM_LEVEL_TOLERANCE_DB
    checks.append(("Figure 25 EFM level on digital silence: −27 ± 0.1 dB", ok))
    data_efm = {"efm_path": str(out / "efm_data_round_trip.efm")}
    data_stretches = em.read_truth(out / "efm_data_round_trip.efm")
    data_blank = blank_copy(out, "efm_data_round_trip", "efm_data_blank", ())
    rate = em.CELLS_PER_BIT * em.F_BIT_HZ
    # Judged: blanked video, so the pit pattern's baseband holds only the
    # audio and EFM. Reported: the programme's video, whose carrier sidebands
    # reach the EFM band.
    runs = (("efm_programme_blank", blank, EFM_PROGRAMME_FRAMES, stretches, {**audio, **efm}),
            ("efm_data_blank", data_blank, DATA_FRAMES, data_stretches, data_efm),
            ("efm_programme", cvbs, EFM_PROGRAMME_FRAMES, stretches, {**audio, **efm}),
            ("efm_data", out / "efm_data_round_trip.cvbs", DATA_FRAMES, data_stretches, data_efm))
    for key, video, (frame, count), truth, inputs in runs:
        r = runner.disc(key, video, frame, cav_geometry, "domesday_duplicator",
                        ["recording_limiter"], frames=count, inputs=inputs)
        times, polarity, t0, t1 = edges_of(r)
        results[key] = em.recover(em.edge_source(times, polarity), rate, truth, frame, t0, t1)
        rf = ra.read_rf(r.rf_path, "domesday_duplicator")
        results[key + "_rf"] = em.recover(em.rf_source(rf), 40e6, truth, frame, t0, t1,
                                          invert_arcsin=False)
    results["efm_group_delay_ns"] = em.netlist_group_delay_ns()

    def exact(r):
        return r["t_value_errors"] == 0 and r["bit_errors"] == 0 and r["t_values"] > 0

    for key, name in (("efm_silence", "digital silence"),
                      ("efm_programme_blank", "programme audio"),
                      ("efm_data_blank", "data across the gap")):
        checks.append((f"EFM t-values from D4 with an ideal clock, {name}, blanked video: all "
                       "equal the truth", exact(results[key])))
    checks.append(("EFM t-values from the captured DdD RF, blanked video: all equal the truth",
                   exact(results["efm_programme_blank_rf"]) and exact(results["efm_data_blank_rf"])))
    # A still frame in DataA, then a jump into the gap that reads out into
    # DataB (frames 131–144 of the input carry no EFM).
    results["efm_playback"], check = playback_checks.run_efm_check(
        runner, "efm_data_playback", data_blank, out / "efm_data_round_trip.efm", DATA_FRAMES,
        cav_geometry, em.NTSC, 14)
    checks.append(check)

    print("ld-creator: the programme for the audio checks (Tasks 5.2, 5.3)", flush=True)
    whole = runner.disc("audio_programme", cvbs, PROGRAMME_FRAMES[0], cav_geometry,
                        "domesday_duplicator", [], frames=PROGRAMME_FRAMES[1],
                        inputs={**audio, **efm})
    print("reference_demod.py audio", flush=True)
    rf = ra.read_rf(whole.rf_path, "domesday_duplicator")
    m0, deviation, decoded = rd.demodulate_audio(rf, PROGRAMME_FRAMES[0])
    rd.write_wav_float(whole.directory / "reference_audio.wav",
                       np.concatenate([np.zeros((m0, 2)), decoded]))
    results["pre_emphasis"], ok = check_pre_emphasis(m0, deviation, wav)
    checks.append(("A3 pre-emphasis of the sweep, from the RF, against 100 kHz·|1 + jωt₁|", ok))
    results["pre_emphasis_multitone"], ok = check_pre_emphasis_multitone(m0, deviation, wav)
    checks.append(("A3 pre-emphasis at each multitone tone, from the RF, against "
                   "100 kHz·(1 + jωt₁)", ok))
    results["reference_audio"], ok = check_reference_audio(m0, decoded, wav)
    checks.append(("Reference demodulator: level ±0.1 dB, response ±0.5 dB to 15 kHz, "
                   "polarity (AU1, AU2, AU6)", ok))

    print("ld-creator: occupancy with audio and EFM (Task 5.5)", flush=True)
    results["rf_bands"] = rf_spectrum_bands(rf)
    occupancy = {}
    for name, inputs in (("with", {**audio, **efm}), ("without", {})):
        r = runner.disc(f"occupancy_{name}_audio_efm", cvbs, OCCUPANCY_FRAME, cav_geometry,
                        "domesday_duplicator", ["player_front_end", "rf_capture"], inputs=inputs)
        x = r.tap("rf_capture")
        f, psd = ra.power_spectrum(x.samples, x.rate_hz, segment=1 << 14)
        occupancy[name] = {"residual_db": 10 * math.log10(ra.power_fraction_above(f, psd, 20e6)),
                           "run": r}
    results["residual"] = {k: v["residual_db"] for k, v in occupancy.items()}
    results["capture_transfer"] = capture_transfer(occupancy["with"]["run"])
    return results, checks


def report(r) -> list:
    lines = ["", "## Audio and EFM (audio and EFM plan, Phase 5)", ""]
    lines += ["Task 5.1:", ""] + [f"- {name}: {'pass' if ok else 'FAIL'}"
                                  for name, ok in r["projects"]]
    for key, title in (("lines", "without EFM"), ("lines_efm", "with EFM")):
        x = r[key]
        lines += ["", f"S6 lines of the pit pattern {title} ({x['run']}; carrier "
                  f"{x['carrier_hz']:.3f} Hz, closed-form a_A {x['a']:.6f} for the level):", "",
                  "| Line | f (MHz) | Measured | Predicted | Pass |", "|---|---|---|---|---|"]
        for row in x["lines"]:
            lines.append(f"| {row['line']} | {row['mhz']:.6f} | {row['measured_db']:.4f} dB "
                         f"| {row['predicted_db']:.4f} dB | {'yes' if row['pass'] else 'NO'} |")
        for row in x["frequencies"]:
            lines.append(f"\nSubcarrier {row['channel']}: {row['nominal_hz']:.4f} Hz, measured "
                         f"error {row['error_hz'] * 1e3:+.3f} mHz.")
    lines += ["", "EFM in the subcarrier band (30 kHz, re the line):", "",
              "| Channel | Offset | Measured | S6 note | Pass |", "|---|---|---|---|---|"]
    for row in r["subcarrier_efm"]:
        note = f"{row['note_db']:.0f} dB" if row["judged"] else "reported"
        lines.append(f"| {row['channel']} | {row['offset_khz']:+.0f} kHz | {row['measured_db']:.1f} dB "
                     f"| {note} | {'yes' if row['pass'] else 'NO'} |")
    a4 = r["a4"]
    lines += ["", f"A4, 1 kHz at −10 dBFS: peak {a4['peak_khz']:.4f} kHz (from the WAV "
              f"{a4['expected_peak_khz']:.4f} kHz), {a4['error_db']:+.5f} dB, "
              f"{a4['error_deg']:+.4f}°; channel II {a4['channel_ii_max_hz']:g} Hz.", "",
              "A3 pre-emphasis of the sweep from the RF (deviation / WAV re 100 kHz):", "",
              "| f (Hz) | \\|1 + jωt₁\\| | Error I | Error II | Pass |", "|---|---|---|---|---|"]
    pe = r["pre_emphasis"]
    for i, f in enumerate(RESPONSE_POINTS_HZ):
        a, b = pe[i], pe[i + len(RESPONSE_POINTS_HZ)]
        lines.append(f"| {f} | {a['expected_db']:+.3f} dB | {a['error_db']:+.4f} dB "
                     f"| {b['error_db']:+.4f} dB | {'yes' if a['pass'] and b['pass'] else 'NO'} |")
    for x in r["pre_emphasis_multitone"]:
        lines.append(f"\nMultitone, channel {x['channel']} ({x['tones'][0]}–{x['tones'][-1]} Hz, "
                     f"{len(x['tones'])} tones): worst {x['worst_db']:.4f} dB, {x['worst_deg']:.3f}°.")
    ref = r["reference_audio"]
    lines += ["", "Reference demodulator (Task 5.3), against the WAV:", ""]
    lines += [f"- Level (AU1): " + ", ".join(f"{x['channel']} {x['db']:+.4f} dB ({x['phase_deg']:+.2f}°)"
                                           for x in ref["level"])]
    lines += [f"- THD+N (AU3): " + ", ".join(f"{x['channel']} {x['db']:.1f} dB" for x in ref["thd_n"])]
    lines += [f"- Noise on silence (AU4): " + ", ".join(f"{x['channel']} {x['db']:.1f} dB" for x in ref["noise"])]
    lines += [f"- Crosstalk (AU5): " + ", ".join(f"from {x['from']} {x['db']:.1f} dB" for x in ref["crosstalk"])]
    lines += [f"- Polarity (AU6): {ref['polarity']}"]
    lines += [f"- Multitone: " + "; ".join(
        f"{x['channel']}: worst gain {x['worst_gain_to_15k_db']:.3f} dB to 15 kHz "
        f"({x['worst_gain_db']:.3f} dB to 19 kHz), worst leak {x['worst_leak_db']:.1f} dB, "
        f"delay {x['delay_us']:.2f} µs" for x in ref["multitone"])]
    lines += ["", "| f (Hz) | Response I | Response II |", "|---|---|---|"]
    resp = ref["response"]
    for i, f in enumerate(RESPONSE_POINTS_HZ):
        lines.append(f"| {f} | {resp[i]['db']:+.3f} dB | {resp[i + len(RESPONSE_POINTS_HZ)]['db']:+.3f} dB |")
    if ref["flagged"]:
        lines += ["", "Flagged above −60 dB: " + ", ".join(ref["flagged"])]
    lv, sh = r["efm_level"], r["efm_shape"]
    lines += ["", f"EFM level (Figure 25, Task 5.4): {lv['level_db']:.3f} dB at "
              f"{lv['peak_hz'] / 1e3:.0f} kHz; spectrum against |H_E|²·G_NRZ over 50 kHz–1.5 MHz: "
              f"worst {sh['worst_db']:.3f} dB, rms {sh['rms_db']:.3f} dB.", "",
              f"EFM recovered with an ideal clock (netlist group delay at 0.72 MHz "
              f"{r['efm_group_delay_ns']:.1f} ns):", "",
              "| Run | Source | t-values | Wrong | Bits | Wrong | Eye | Delay |",
              "|---|---|---|---|---|---|---|---|"]
    rows = [("efm_silence", "digital silence, blanked video", "D4")]
    for key, run in (("efm_programme_blank", "programme audio, blanked video"),
                     ("efm_data_blank", "data across the gap, blanked video"),
                     ("efm_programme", "programme audio, programme video (reported)"),
                     ("efm_data", "data across the gap, programme video (reported)")):
        rows += [(key, run, "D4"), (key + "_rf", run, "RF (DdD)")]
    for key, run, source in rows:
        x = r[key]
        lines.append(f"| {run} | {source} | {x['t_values']} | {x['t_value_errors']} | {x['bits']} "
                     f"| {x['bit_errors']} | {x['eye']:.3f} | {x['delay_ns']:.1f} ns |")
    lines += ["", "RF spectrum below 3.5 MHz, the audio and EFM programme (Task 5.5):", "",
              "| Band (MHz) | re total | re carrier lobe |", "|---|---|---|"]
    for row in r["rf_bands"]:
        lo, hi = row["band_mhz"]
        lines.append(f"| {lo:g}–{hi:g} | {row['db_re_total']:.1f} dB | {row['db_re_carrier']:.1f} dB |")
    lines += ["", f"Residual above 20 MHz (frame {OCCUPANCY_FRAME}): with audio and EFM "
              f"{r['residual']['with']:.1f} dB, without {r['residual']['without']:.1f} dB.", "",
              "DdD capture chain, D9 → D9 filtered, re 1 MHz:", "",
              "| f | Measured | S13 coupling and shelf |", "|---|---|---|"]
    for row in r["capture_transfer"]:
        lines.append(f"| {row['hz'] / 1e3:g} kHz | {row['measured_db']:+.3f} dB | {row['model_db']:+.3f} dB |")
    lines += playback_checks.efm_report(r["efm_playback"])
    return lines


def run_pal_checks(runner, cav_geometry) -> tuple[dict, list]:
    """The PAL audio and EFM checks (PAL plan Task 6.4).

    A PAL disc carries analogue audio or EFM, never both (IEC 60856
    Amendment 2 §13.4), so the analogue and the EFM checks run on separate
    programmes: the analogue on scripts/projects/pal_audio_round_trip_videosynth.yaml,
    the EFM on the PAL digital silence and the PAL data gap of
    tests/functional/projects.
    """
    out = runner.out
    std = PAL
    checks, results = [], {}
    print("audio and EFM (PAL): test media", flush=True)
    log = runner.log
    log.write("$ audio_efm_test_media.py " + str(out) + "\n")
    stdout = sys.stdout
    try:
        sys.stdout = log
        media.main(["audio_efm_test_media.py", str(out)])
    finally:
        sys.stdout = stdout
    for project in (PAL_AUDIO_VIDEOSYNTH, PAL_SILENCE_VIDEOSYNTH, PAL_DATA_VIDEOSYNTH):
        runner.videosynth(project)
    cvbs = out / "pal_audio_round_trip.cvbs"
    wav = read_wav(out / "pal_audio_round_trip_audio_0.wav")
    audio = {"audio_pair": 0}
    blank = blank_copy(out, "pal_audio_round_trip", "pal_audio_blank", (0,), std)

    print("ld-creator: S6 lines (PAL)", flush=True)
    first, count = PAL_LEVEL_FRAMES
    analogue = runner.disc("audio_lines", blank, first, cav_geometry, "domesday_duplicator",
                           ["recording_limiter"], frames=count, inputs=audio)
    results["lines"], ok = check_lines(analogue, ANALOGUE_DB, with_efm=False, std=std)
    checks.append(("S6 lines (PAL): subcarriers at −26 dB from the pit pattern, products against "
                   "the closed form; subcarrier frequencies", ok))

    print("ld-creator: A4 tap (PAL)", flush=True)
    a4 = runner.disc("audio_a4", cvbs, PAL_TONE_FRAMES[0], cav_geometry, "domesday_duplicator",
                     ["audio_subcarrier_modulator"], frames=PAL_TONE_FRAMES[1], inputs=audio)
    results["a4"], ok = check_a4(a4, wav, PAL_TONE_FRAMES, std)
    checks.append(("A4 (PAL) deviation of 1 kHz against 100 kHz·A·(1 + jωt₁) from the WAV", ok))

    print("ld-creator: the programme, and reference_demod.py audio (PAL)", flush=True)
    whole = runner.disc("audio_programme", cvbs, PAL_PROGRAMME_FRAMES[0], cav_geometry,
                        "domesday_duplicator", [], frames=PAL_PROGRAMME_FRAMES[1], inputs=audio)
    rf = ra.read_rf(whole.rf_path, "domesday_duplicator")
    m0, deviation, decoded = rd.demodulate_audio(rf, PAL_PROGRAMME_FRAMES[0], rd.PAL)
    rd.write_wav_float(whole.directory / "reference_audio.wav",
                       np.concatenate([np.zeros((m0, 2)), decoded]))
    sweep = tuple(std.audio_per_frame * k for k in PAL_SWEEP_FRAMES)
    results["pre_emphasis"], ok = check_pre_emphasis(m0, deviation, wav, sweep)
    checks.append(("A3 pre-emphasis (PAL) of the sweep, from the RF, against "
                   "100 kHz·|1 + jωt₁|", ok))
    results["pre_emphasis_multitone"], ok = check_pre_emphasis_multitone(
        m0, deviation, wav, std.audio_per_frame * PAL_MULTITONE_FRAME)
    checks.append(("A3 pre-emphasis (PAL) at each multitone tone, from the RF, against "
                   "100 kHz·(1 + jωt₁)", ok))
    results["reference_audio"], ok = check_pal_reference_audio(m0, deviation, decoded, wav)
    checks.append(("Reference demodulator (PAL): the 1 kHz deviation from the RF against "
                   "100 kHz·A·(1 + jωt₁); the decoded level ±0.1 dB with positive polarity "
                   "(AU1, AU6); the response ±0.5 dB to 15 kHz on the sweep (AU2)", ok))

    print("ld-creator: EFM (PAL)", flush=True)
    rate = em.CELLS_PER_BIT * em.F_BIT_HZ
    silence_blank = blank_copy(out, "pal_efm_digital_silence", "pal_efm_silence_blank", (), std)
    data_blank = blank_copy(out, "pal_efm_data_gap", "pal_efm_data_blank", (), std)
    runs = (("efm_silence", silence_blank, PAL_EFM_FRAMES, out / "pal_efm_digital_silence.efm"),
            ("efm_data_blank", data_blank, PAL_DATA_FRAMES, out / "pal_efm_data_gap.efm"))
    for key, video, (frame, frames), efm_path in runs:
        truth = em.read_truth(efm_path, em.PAL)
        r = runner.disc(key, video, frame, cav_geometry, "domesday_duplicator",
                        ["recording_limiter"], frames=frames, inputs={"efm_path": str(efm_path)})
        times, polarity, t0, t1 = edges_of(r)
        results[key] = em.recover(em.edge_source(times, polarity), rate, truth, frame, t0, t1,
                                  clock=em.PAL)
        rf = ra.read_rf(r.rf_path, "domesday_duplicator")
        results[key + "_rf"] = em.recover(em.rf_source(rf), 40e6, truth, frame, t0, t1,
                                          invert_arcsin=False, clock=em.PAL)
        if key == "efm_silence":
            level = em.efm_level(times, polarity, t0, t1, em.PAL)
            results["efm_shape"] = em.spectrum_shape(level, truth, frame, t0, t1, em.PAL)
            level.pop("spectrum")
            results["efm_level"] = level
    results["efm_group_delay_ns"] = em.netlist_group_delay_ns()
    ok = abs(results["efm_level"]["level_db"] - EFM_DB) <= EFM_LEVEL_TOLERANCE_DB
    checks.append(("Figure 26 EFM level (PAL) on digital silence: −27 ± 0.1 dB", ok))

    def exact(r):
        return r["t_value_errors"] == 0 and r["bit_errors"] == 0 and r["t_values"] > 0

    for key, name in (("efm_silence", "digital silence"), ("efm_data_blank", "data across the gap")):
        checks.append((f"EFM t-values (PAL) from D4 with an ideal clock, {name}: all equal the "
                       "truth", exact(results[key])))
        checks.append((f"EFM t-values (PAL) from the captured DdD RF, {name}: all equal the truth",
                       exact(results[key + "_rf"])))
    # A still frame in DataA, a step into the gap (input frames 7–8 carry no
    # EFM), and a jump within it that reads out into DataB.
    results["efm_playback"], check = playback_checks.run_efm_check(
        runner, "efm_data_playback", data_blank, out / "pal_efm_data_gap.efm", PAL_DATA_FRAMES,
        cav_geometry, em.PAL, 1)
    checks.append(check)
    return results, checks


def check_pal_reference_audio(m0, deviation, decoded, wav):
    """The reference demodulator's deviation and audio against the WAV (PAL).

    Over ToneI: the deviation of channel I against 100 kHz·A·(1 + jωt₁),
    the decoded level and phase (AU1, AU6), and the 1 kHz on channel II
    (AU5). Over Silence: each channel's noise in 20 Hz–20 kHz re a
    full-scale sine (AU4, reported).
    """
    std = PAL
    margin = int(0.01 * AUDIO_RATE_HZ)
    lo = std.audio_per_frame * PAL_TONE_FRAMES[0] + margin
    hi = min(std.audio_per_frame * sum(PAL_TONE_FRAMES) - margin, m0 + decoded.shape[0])
    m = np.arange(lo, hi)
    t = m / AUDIO_RATE_HZ
    truth = fit_tone(t, wav[m, 0], TONE_HZ)
    expected = DEVIATION_HZ * truth * (1 + 2j * np.pi * TONE_HZ * T1_S)
    measured = fit_tone(t, deviation[m - m0, 0], TONE_HZ)
    level = fit_tone(t, decoded[m - m0, 0], TONE_HZ) / truth
    leak = fit_tone(t, decoded[m - m0, 1], TONE_HZ)
    out = {"deviation_db": 20 * math.log10(abs(measured) / abs(expected)),
           "deviation_deg": math.degrees(np.angle(measured / expected)),
           "level_db": 20 * math.log10(abs(level)),
           "phase_deg": math.degrees(np.angle(level)),
           "crosstalk_db": 20 * math.log10(abs(leak) / abs(truth))}
    s0 = std.audio_per_frame * PAL_SILENCE_FRAMES[0]
    s1 = std.audio_per_frame * sum(PAL_SILENCE_FRAMES)
    noise = []
    for c in (0, 1):
        x = audio_compare.band_limited(decoded[s0 - m0:s1 - m0, c], AUDIO_RATE_HZ, (20.0, 20e3))
        noise.append(20 * math.log10(float(np.sqrt(np.mean(x ** 2))) * math.sqrt(2)))
    out["noise_db"] = noise
    lo, hi = (std.audio_per_frame * k for k in PAL_SWEEP_FRAMES)
    response, good = [], True
    for c, channel in enumerate(("I", "II")):
        for f in RESPONSE_POINTS_HZ:
            h = band_response(wav[lo:hi, c], decoded[lo - m0:hi - m0, c], AUDIO_RATE_HZ, f)
            db = 20 * math.log10(abs(h))
            judged = f <= REFERENCE_RESPONSE_LIMIT_HZ
            good &= not judged or abs(db) <= REFERENCE_RESPONSE_DB
            response.append({"channel": channel, "hz": f, "db": db, "judged": judged})
    out["response"] = response
    ok = (good and abs(out["deviation_db"]) <= PRE_EMPHASIS_TOLERANCE_DB
          and abs(out["level_db"]) <= REFERENCE_LEVEL_DB
          and abs(out["phase_deg"]) <= REFERENCE_PHASE_DEG)
    return out, ok


def report_pal(r) -> list:
    lines = ["", "## Audio and EFM (PAL, IEC 60856; PAL plan Task 6.4)", ""]
    x = r["lines"]
    lines += [f"S6 lines of the pit pattern, analogue audio silent ({x['run']}; carrier "
              f"{x['carrier_hz']:.3f} Hz, closed-form a_A {x['a']:.6f} for the level):", "",
              "| Line | f (MHz) | Measured | Predicted | Pass |", "|---|---|---|---|---|"]
    for row in x["lines"]:
        lines.append(f"| {row['line']} | {row['mhz']:.6f} | {row['measured_db']:.4f} dB "
                     f"| {row['predicted_db']:.4f} dB | {'yes' if row['pass'] else 'NO'} |")
    for row in x["frequencies"]:
        lines.append(f"\nSubcarrier {row['channel']}: {row['nominal_hz']:.4f} Hz, measured "
                     f"error {row['error_hz'] * 1e3:+.3f} mHz.")
    a4 = r["a4"]
    ref = r["reference_audio"]
    lines += ["", f"A4, 1 kHz at −10 dBFS: peak {a4['peak_khz']:.4f} kHz (from the WAV "
              f"{a4['expected_peak_khz']:.4f} kHz), {a4['error_db']:+.5f} dB, "
              f"{a4['error_deg']:+.4f}°; channel II {a4['channel_ii_max_hz']:g} Hz.", "",
              "Reference demodulator, against the WAV:", "",
              f"- Deviation of 1 kHz from the RF re 100 kHz·A·(1 + jωt₁): "
              f"{ref['deviation_db']:+.4f} dB, {ref['deviation_deg']:+.3f}°",
              f"- Level (AU1): {ref['level_db']:+.4f} dB, {ref['phase_deg']:+.3f}°",
              f"- Crosstalk into channel II (AU5): {ref['crosstalk_db']:.1f} dB",
              f"- Noise on silence (AU4): I {ref['noise_db'][0]:.1f} dB, "
              f"II {ref['noise_db'][1]:.1f} dB", "",
              "| f (Hz) | Response I (AU2) | Response II | A3 pre-emphasis error I | Error II |",
              "|---|---|---|---|---|"]
    resp, pe = ref["response"], r["pre_emphasis"]
    n = len(RESPONSE_POINTS_HZ)
    for i, f in enumerate(RESPONSE_POINTS_HZ):
        lines.append(f"| {f} | {resp[i]['db']:+.3f} dB | {resp[i + n]['db']:+.3f} dB "
                     f"| {pe[i]['error_db']:+.4f} dB | {pe[i + n]['error_db']:+.4f} dB |")
    for x in r["pre_emphasis_multitone"]:
        lines.append(f"\nMultitone, channel {x['channel']} ({x['tones'][0]}–{x['tones'][-1]} Hz, "
                     f"{len(x['tones'])} tones): worst {x['worst_db']:.4f} dB, "
                     f"{x['worst_deg']:.3f}°.")
    lv, sh = r["efm_level"], r["efm_shape"]
    lines += ["", f"EFM level (Figure 26): {lv['level_db']:.3f} dB at {lv['peak_hz'] / 1e3:.0f} kHz "
              f"(carrier {lv['carrier_hz']:.3f} Hz); spectrum against |H_E|²·G_NRZ over "
              f"50 kHz–1.5 MHz: worst {sh['worst_db']:.3f} dB, rms {sh['rms_db']:.3f} dB.", "",
              f"EFM recovered with an ideal clock (netlist group delay at 0.72 MHz "
              f"{r['efm_group_delay_ns']:.1f} ns):", "",
              "| Run | Source | t-values | Wrong | Bits | Wrong | Eye | Delay |",
              "|---|---|---|---|---|---|---|---|"]
    for key, run in (("efm_silence", "digital silence, blanked video"),
                     ("efm_data_blank", "data across the gap, blanked video")):
        for k, source in ((key, "D4"), (key + "_rf", "RF (DdD)")):
            y = r[k]
            lines.append(f"| {run} | {source} | {y['t_values']} | {y['t_value_errors']} "
                         f"| {y['bits']} | {y['bit_errors']} | {y['eye']:.3f} "
                         f"| {y['delay_ns']:.1f} ns |")
    lines += playback_checks.efm_report(r["efm_playback"])
    return lines


def summary(results) -> str:
    return json.dumps(results, indent=2, default=str)
