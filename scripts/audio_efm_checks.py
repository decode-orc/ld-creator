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
"""

from __future__ import annotations

import json
import math
import shutil
import subprocess
import sys
from pathlib import Path

import numpy as np

import audio_efm_test_media as media
import efm_measure as em
import reference_demod as rd
import rf_analysis as ra

REPO = Path(__file__).resolve().parents[1]
PROJECTS = REPO / "tests" / "functional" / "projects"
AUDIO_VIDEOSYNTH = PROJECTS / "ntsc_audio_efm_round_trip_videosynth.yaml"
DATA_VIDEOSYNTH = PROJECTS / "ntsc_efm_data_round_trip_videosynth.yaml"
AUDIO_DISC = PROJECTS / "ntsc_audio_efm_round_trip.yaml"
DATA_DISC = PROJECTS / "ntsc_efm_data_round_trip.yaml"

# --- The audio project's sections (ntsc_audio_efm_round_trip_videosynth.yaml) -
SECTIONS = {"Silence": (60, 120), "ToneI": (120, 150), "ToneII": (150, 180),
            "Sweep": (180, 270), "Multitone": (270, 300)}
DATA_SECTIONS = {"DataA": (70, 130), "DataGap": (130, 145), "DataB": (145, 205)}
TONE_HZ = 1000.0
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
AU1_TOLERANCE_DB = 0.1  # metrics AU1
AU2_TOLERANCE_DB, AU2_LIMIT_HZ = 0.5, 15e3  # metrics AU2
AUDIO_FLAG_DB = -60.0  # metrics AU3-AU5: flagged above -60 dB

# --- Settings --------------------------------------------------------------------
LEVEL_FRAMES = (62, 10)  # Silence, after the section's first frames
A4_FRAMES = (130, 2)  # ToneI
EFM_PROGRAMME_FRAMES = (135, 4)  # ToneI with 75 % bars
DATA_FRAMES = (125, 25)  # DataA into the gap and out of it into DataB
PROGRAMME_FRAMES = (60, 250)  # Silence to 10 frames into the lead-out
OCCUPANCY_FRAME = 135
AUDIO_BAND_HZ = (20.0, 20_000.0)
MEASURE_MARGIN_S = 0.1  # kept clear of each section's ends
MULTITONE_SETTLE_SAMPLES = 24  # 0.5 ms: the demodulator's filters settle in 0.2 ms
RESPONSE_POINTS_HZ = (20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 15000, 20000)
RESPONSE_BAND_OCTAVES = 1 / 6
SWEEP_END_TAPER_S = 0.01  # the sweep's last 67 Hz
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


def line_frequency(n, p, q, carrier_hz):
    return n * carrier_hz + p * F_I_HZ + q * F_II_HZ


# --- Inputs ------------------------------------------------------------------------------


def read_wav(path: Path) -> np.ndarray:
    """A PCM WAV as (samples, channels) fractions of full scale."""
    data = path.read_bytes()
    pos, fmt, payload = 12, None, None
    while pos + 8 <= len(data):
        tag, size = data[pos:pos + 4], int.from_bytes(data[pos + 4:pos + 8], "little")
        body = data[pos + 8:pos + 8 + size]
        if tag == b"fmt ":
            fmt = (int.from_bytes(body[2:4], "little"), int.from_bytes(body[14:16], "little"))
        elif tag == b"data":
            payload = body
        pos += 8 + size + (size & 1)
    channels, bits = fmt
    raw = np.frombuffer(payload, dtype=np.uint8).reshape(-1, bits // 8)
    if bits == 24:
        words = (raw[:, 0].astype(np.int32) | (raw[:, 1].astype(np.int32) << 8)
                 | (raw[:, 2].astype(np.int32) << 16))
        words = np.where(words >= 1 << 23, words - (1 << 24), words)
        return (words / float((1 << 23) - 1)).reshape(-1, channels)
    if bits == 16:
        return (raw.view("<i2")[:, 0] / 32767.0).reshape(-1, channels)
    raise ValueError(f"unsupported WAV sample size {bits}")


def wav_index_of_frame(frame: int) -> int:
    """WAV samples before video frame `frame`: 8008 per 5 frames (CVBS spec)."""
    full, rest = divmod(frame, 5)
    return 8008 * full + sum((1602, 1601, 1602, 1601, 1602)[:rest])


def wav_time(m, first_frame):
    """Time of WAV sample m from the run's 0H (docs/reference/diagnostic-taps.md)."""
    return (np.asarray(m, float) - 8008 * first_frame / 5) / AUDIO_RATE_HZ + DATUM_S


def section_window(name, margin_s=MEASURE_MARGIN_S):
    first, last = SECTIONS[name]
    margin = int(margin_s * AUDIO_RATE_HZ)
    return wav_index_of_frame(first) + margin, wav_index_of_frame(last) - margin


def fit_tone(t, x, frequency_hz, t_ref=0.0):
    """Complex amplitude A·e^{jψ} of A·cos(ω(t − t_ref) + ψ), with a constant."""
    w = 2 * np.pi * frequency_hz * (t - t_ref)
    design = np.column_stack([np.ones_like(w), np.cos(w), np.sin(w)])
    (_, a, b), *_ = np.linalg.lstsq(design, x, rcond=None)
    return complex(a, -b)


def band_limited(x, rate_hz, band):
    f = np.fft.rfftfreq(x.size, 1 / rate_hz)
    spectrum = np.fft.rfft(x) * ((f >= band[0]) & (f <= band[1]))
    return np.fft.irfft(spectrum, x.size)


def blank_copy(out: Path, base: str, name: str, wavs) -> Path:
    """A copy of a project's video with every sample at blanking.

    The carrier is then unmodulated at 8.1 MHz, so its line stands alone in
    the pit pattern's spectrum, as S6 measures a level (decision 5), and no
    video sideband reaches the EFM band. The WAV pairs are linked beside it
    under the copy's name.
    """
    source = out / f"{base}.cvbs"
    samples = np.memmap(source, dtype="<i2", mode="r")
    frame = 910 * 525
    line12 = samples[60 * frame + 11 * 910:60 * frame + 12 * 910]  # a blank VBI line
    code = int(np.median(line12[200:800]))
    if not np.all(line12[200:800] == code):
        raise RuntimeError(f"line 12 of {base} is not flat blanking")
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


def check_lines(run, level_db, with_efm: bool):
    """The S6 lines of the pit pattern, from the edges, against the closed form."""
    times, polarity, t0, t1 = edges_of(run)
    carrier_hz, carrier = em.carrier_line(times, polarity, t0, t1, CARRIER_HZ)
    a = solve_subcarrier_amplitude(level_db)
    predicted = line_predictions(a)
    rows, ok = [], True
    names = [line for line in LINES if not with_efm or line[1:] in ((0, 1, 0), (0, 0, 1))]
    for name, n, p, q in names:
        amplitude = abs(ra.pulse_spectrum_line(times, polarity, line_frequency(n, p, q, carrier_hz),
                                               t0, t1))
        measured = 20 * math.log10(amplitude / carrier)
        if name.startswith("subcarrier"):
            expected, tolerance = level_db, LEVEL_TOLERANCE_DB
        else:
            expected, tolerance = predicted[name], LINE_TOLERANCE_DB
        good = abs(measured - expected) <= tolerance
        ok &= good
        rows.append({"line": name, "mhz": line_frequency(n, p, q, carrier_hz) / 1e6,
                     "measured_db": measured, "predicted_db": expected,
                     "closed_form_db": predicted[name], "pass": good})
    frequencies = []
    if not with_efm:  # the subcarriers' frequencies, from the phase over two halves
        for name, f in (("I", F_I_HZ), ("II", F_II_HZ)):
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


def check_a4(run, wav):
    """The A4 deviation of the 1 kHz tone against 100 kHz·A·(1 + jωt₁) from the WAV."""
    tap = run.tap("audio_subcarrier_modulator")
    t = tap.times()
    first_frame = A4_FRAMES[0]
    m = np.arange(math.ceil(wav_index_of_frame(first_frame) + 0.01 * AUDIO_RATE_HZ),
                  wav_index_of_frame(first_frame + A4_FRAMES[1]))
    truth = fit_tone(wav_time(m, first_frame), wav[m, 0], TONE_HZ)
    measured = fit_tone(t, tap.samples[:, 0], TONE_HZ)
    expected = DEVIATION_HZ * truth * (1 + 2j * np.pi * TONE_HZ * T1_S)
    error_db = 20 * math.log10(abs(measured) / abs(expected))
    error_deg = math.degrees(np.angle(measured / expected))
    other = float(np.max(np.abs(tap.samples[:, 1])))
    ok = abs(error_db) <= A4_TOLERANCE_DB and abs(error_deg) <= A4_TOLERANCE_DEG and other == 0.0
    return {"peak_khz": abs(measured) / 1e3, "expected_peak_khz": abs(expected) / 1e3,
            "error_db": error_db, "error_deg": error_deg, "channel_ii_max_hz": other}, ok


def band_response(x, y, rate_hz, centre_hz, octaves=RESPONSE_BAND_OCTAVES, model=None):
    """Σ Y·X* / Σ |X|² over a fractional-octave band: the transfer function.

    Both records are tapered over their last SWEEP_END_TAPER_S by a half
    cosine, so that the end does not leak into the band: the pre-emphasised
    sweep steps by up to 0.94 of full scale where the section ends at
    20 kHz. The start is left square: the sweep starts from 0 at 20 Hz,
    and a taper there would remove the lowest frequencies, which a linear
    sweep plays only at its start. With `model(f)`, returns the same average
    of the model instead, Σ H·|X|² / Σ |X|², which is what the measurement
    estimates where H varies across the band.
    """
    w = np.ones(x.size)
    n = int(SWEEP_END_TAPER_S * rate_hz)
    w[-n:] = 0.5 * (1 + np.cos(np.pi * np.arange(n) / n))
    f = np.fft.rfftfreq(x.size, 1 / rate_hz)
    sel = (f >= centre_hz * 2 ** (-octaves / 2)) & (f <= centre_hz * 2 ** (octaves / 2))
    xs = np.fft.rfft(x * w)[sel]
    if model is not None:
        return np.sum(model(f[sel]) * np.abs(xs) ** 2) / np.sum(np.abs(xs) ** 2)
    ys = np.fft.rfft(y * w)[sel]
    return np.sum(ys * np.conj(xs)) / np.sum(np.abs(xs) ** 2)


def check_pre_emphasis(m0, deviation, wav):
    """The sweep's deviation, demodulated from the RF, against 100 kHz·|1 + jωt₁|."""
    lo, hi = section_window("Sweep", 0.0)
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


def check_pre_emphasis_multitone(m0, deviation, wav):
    """Each multitone tone's deviation against 100 kHz·(1 + jωt₁)·X, exactly on its bin."""
    lo = wav_index_of_frame(SECTIONS["Multitone"][0]) + MULTITONE_SETTLE_SAMPLES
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
    """The reference demodulator's audio against the WAV (metrics AU1-AU7)."""
    def decoded(lo, hi, c):
        return audio[lo - m0:hi - m0, c]

    results, ok = {}, True
    level, thd, crosstalk = [], [], []
    for section, c in (("ToneI", 0), ("ToneII", 1)):
        lo, hi = section_window(section)
        t = np.arange(lo, hi) / AUDIO_RATE_HZ
        truth = fit_tone(t, wav[lo:hi, c], TONE_HZ)
        got = fit_tone(t, decoded(lo, hi, c), TONE_HZ)
        ratio = got / truth
        level.append({"channel": ("I", "II")[c], "db": 20 * math.log10(abs(ratio)),
                      "phase_deg": math.degrees(np.angle(ratio))})
        y = decoded(lo, hi, c)
        w = 2 * np.pi * TONE_HZ * t
        residual = y - (got.real * np.cos(w) - got.imag * np.sin(w))
        residual = band_limited(residual - residual.mean(), AUDIO_RATE_HZ, AUDIO_BAND_HZ)
        thd.append({"channel": ("I", "II")[c],
                    "db": 20 * math.log10(np.sqrt(np.mean(residual ** 2)) / (abs(got) / math.sqrt(2)))})
        leak = fit_tone(t, decoded(lo, hi, 1 - c), TONE_HZ)
        crosstalk.append({"from": ("I", "II")[c], "db": 20 * math.log10(abs(leak) / abs(got))})
    results["level"] = level
    ok &= all(abs(r["db"]) <= AU1_TOLERANCE_DB for r in level)
    results["thd_n"] = thd
    results["crosstalk"] = crosstalk
    results["polarity"] = "positive" if all(abs(r["phase_deg"]) < 90 for r in level) else "negative"
    ok &= results["polarity"] == "positive"

    lo, hi = section_window("Silence")
    noise = []
    for c in (0, 1):
        x = band_limited(decoded(lo, hi, c) - decoded(lo, hi, c).mean(), AUDIO_RATE_HZ,
                         AUDIO_BAND_HZ)
        noise.append({"channel": ("I", "II")[c],
                      "db": 20 * math.log10(np.sqrt(np.mean(x ** 2)) / (1 / math.sqrt(2)))})
    results["noise"] = noise

    lo, hi = section_window("Sweep", 0.0)
    response = []
    for c in (0, 1):
        x, y = wav[lo:hi, c], decoded(lo, hi, c)
        ref = band_response(x, y, AUDIO_RATE_HZ, TONE_HZ)
        for f in RESPONSE_POINTS_HZ:
            db = 20 * math.log10(abs(band_response(x, y, AUDIO_RATE_HZ, f) / ref))
            judged = f <= AU2_LIMIT_HZ
            good = not judged or abs(db) <= AU2_TOLERANCE_DB
            ok &= good
            response.append({"channel": ("I", "II")[c], "hz": f, "db": db, "judged": judged,
                             "pass": good})
    results["response"] = response

    # Multitone: each tone's gain, the other channel's leak, and the delay.
    # One second, the file's own period (its tones are whole hertz), from
    # just after the joint with the sweep: the section is 1.001 s long.
    lo = wav_index_of_frame(SECTIONS["Multitone"][0]) + MULTITONE_SETTLE_SAMPLES
    hi = lo + AUDIO_RATE_HZ
    tones = media.multitone_frequencies()
    multitone = []
    for c in (0, 1):
        x, y = wav[lo:hi, c], decoded(lo, hi, c)
        X, Y = np.fft.rfft(x), np.fft.rfft(y)
        own = tones[c::2].astype(int)
        gains = Y[own] / X[own]
        slope = np.polyfit(2 * np.pi * own[own <= 15000], np.unwrap(np.angle(gains[own <= 15000])), 1)[0]
        other = tones[1 - c::2].astype(int)
        leak = np.abs(Y[other]) / np.abs(np.fft.rfft(wav[lo:hi, 1 - c])[other])
        multitone.append({"channel": ("I", "II")[c],
                          "worst_gain_db": float(np.max(np.abs(20 * np.log10(np.abs(gains))))),
                          "worst_gain_to_15k_db": float(np.max(np.abs(20 * np.log10(np.abs(
                              gains[own <= 15000]))))),
                          "worst_leak_db": float(20 * np.log10(leak.max())),
                          "delay_us": float(-slope * 1e6)})
    results["multitone"] = multitone
    results["flagged"] = [name for name, rows in (("THD+N", thd), ("noise", noise),
                                                  ("crosstalk", crosstalk))
                          if any(r["db"] > AUDIO_FLAG_DB for r in rows)]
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
        rf = ra.read_rf_s16(r.rf_path, "domesday_duplicator")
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

    print("ld-creator: the programme for the audio checks (Tasks 5.2, 5.3)", flush=True)
    whole = runner.disc("audio_programme", cvbs, PROGRAMME_FRAMES[0], cav_geometry,
                        "domesday_duplicator", [], frames=PROGRAMME_FRAMES[1],
                        inputs={**audio, **efm})
    print("reference_demod.py audio", flush=True)
    rf = ra.read_rf_s16(whole.rf_path, "domesday_duplicator")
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
    return lines


def summary(results) -> str:
    return json.dumps(results, indent=2, default=str)
