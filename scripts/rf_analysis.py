# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Independent analysis tools for ld-creator's RF and diagnostic taps.

Everything here is written from the stage notes' equations and from first
principles. Nothing is imported from ld-creator, and nothing is taken from
ld-decode, so the checks built on it do not share the implementation's
errors (plan Task 6.1).

Run with the dev shell's analysis Python, isolated from the PYTHONPATH that
the pinned ld-decode package exports:

    nix develop "git+file://$PWD" --command python3 -E scripts/<script>.py
"""

from __future__ import annotations

import math
import re
import sqlite3
from dataclasses import dataclass, field
from fractions import Fraction
from pathlib import Path
from typing import NamedTuple

import numpy as np
from scipy import integrate, signal, special

# ---------------------------------------------------------------------------
# Video standards (IEC 60857 for NTSC, IEC 60856 for PAL)
# ---------------------------------------------------------------------------


@dataclass(frozen=True)
class VideoStandard:
    """The values of one LaserVision standard that the analysis tools need.

    Each value is written from the standard's own clause, not taken from
    ld-creator. Video levels are in the CVBS unit of the standard's D1 tap:
    IRE for NTSC, mV for PAL.
    """
    name: str  # the CVBS `.meta` preset
    frame_period_s: float  # one revolution per frame in CAV
    line_period_s: float
    lines_per_frame: int
    fsc_hz: float
    level_unit: str
    sync_level: float
    white_level: float
    blanking_hz: float
    hz_per_unit: float  # FM deviation per unit of the D1 level
    video_t1_s: float  # pre-emphasis (1 + jωt₁)/(1 + jωt₂)
    video_t2_s: float
    video_band_hz: float  # the unweighted video SNR band
    carrier_band_hz: tuple  # the carrier and its first sidebands
    audio_subcarriers_hz: tuple  # channels I and II
    audio_samples_per_frame: Fraction  # at 48 kHz
    efm_frames_per_frame: Fraction  # 588 channel bits each
    hfmi_reference_per_m: float  # HFMI pit frequency (Amendment 2 figure)

    @property
    def sync_tip_hz(self) -> float:
        return self.blanking_hz + self.hz_per_unit * self.sync_level

    @property
    def white_hz(self) -> float:
        return self.blanking_hz + self.hz_per_unit * self.white_level

    @property
    def video_snr_signal_hz(self) -> float:
        """The video SNR's signal: blanking to white, as a deviation."""
        return self.hz_per_unit * self.white_level

    @property
    def efm_bits_per_frame(self) -> Fraction:
        return self.efm_frames_per_frame * 588


_NTSC_FH_HZ = 4.5e6 / 286  # SMPTE 170M

NTSC = VideoStandard(
    name="NTSC",
    frame_period_s=1001 / 30000,  # IEC 60857-1986 4.7.1: one revolution per frame (CAV)
    line_period_s=286 / 4.5e6,  # SMPTE 170M: fH = 4.5 MHz / 286
    lines_per_frame=525,
    fsc_hz=315e6 / 88,  # SMPTE 170M
    level_unit="IRE",
    sync_level=-40.0,
    white_level=100.0,
    # IEC 60857 9.2.2–9.2.3: 8.1 MHz at blanking, 1.7 MHz from sync tip
    # to white (140 IRE).
    blanking_hz=8.1e6,
    hz_per_unit=1.7e6 / 140,
    video_t1_s=320e-9,  # IEC 60857 9.2.4 (S4 note)
    video_t2_s=120e-9,
    video_band_hz=4.2e6,  # NTSC luminance (SMPTE 170M), unweighted
    # The carrier and its first sidebands: sync tip 7.6 MHz to peak white
    # 9.3 MHz (IEC 60857-1986 9.2.4), down to 4.5 MHz to keep clear of the
    # 2.3/2.8 MHz audio subcarriers (IEC 60857-1986 8) and the EFM below
    # 1.75 MHz, and up to 11.5 MHz so that the raised-cosine edge (10 % of
    # the band) ends below 2·7.6 MHz − 2.8 MHz = 12.4 MHz, the nearest
    # intermodulation product of the carrier's second harmonic.
    carrier_band_hz=(4.5e6, 11.5e6),
    audio_subcarriers_hz=(2.3e6, 2.8e6),  # IEC 60857 8
    audio_samples_per_frame=Fraction(8008, 5),  # 48 kHz × 1001/30000 s
    efm_frames_per_frame=Fraction(7350 * 1001, 30000),  # 7350 Hz (IEC 60908)
    hfmi_reference_per_m=802e3,  # IEC 60857 Amendment 2, Figure 18: 802 ± 26 pits/mm
)

_PAL_FH_HZ = 15625.0  # IEC 60856 §8, CCIR Report 624

PAL = VideoStandard(
    name="PAL",
    frame_period_s=1 / 25,  # IEC 60856 §4.7: CAV at one revolution per frame
    line_period_s=1 / _PAL_FH_HZ,
    lines_per_frame=625,
    fsc_hz=(1135 / 4 + 1 / 625) * _PAL_FH_HZ,  # 4 433 618.75 Hz
    level_unit="mV",
    sync_level=-300.0,
    white_level=700.0,
    # IEC 60856 §9.2.2–§9.2.3: 7.1 MHz at blanking, 800 kHz from blanking
    # to white (700 mV).
    blanking_hz=7.1e6,
    hz_per_unit=800e3 / 700,
    video_t1_s=400e-9,  # IEC 60856 §9.2.4, Figure 12
    video_t2_s=100e-9,
    video_band_hz=5.5e6,  # System I (PAL plan Task 1.5, decision 3), unweighted
    # The carrier and its first sidebands: sync tip 6.757 MHz to white
    # 7.9 MHz (§9.2.2–§9.2.3), down to 3.5 MHz, so that the raised-cosine
    # edge (10 % of the band) starts at 2.8 MHz, clear of the 0.68/1.07 MHz
    # audio subcarriers (§8) and the EFM below 1.75 MHz; and up to 10.5 MHz,
    # so that the edge ends at 11.2 MHz, below 2·6.757 MHz − 1.75 MHz =
    # 11.76 MHz, the nearest product of the carrier's second harmonic with
    # the EFM.
    carrier_band_hz=(3.5e6, 10.5e6),
    audio_subcarriers_hz=(43.75 * _PAL_FH_HZ, 68.25 * _PAL_FH_HZ),  # IEC 60856 §8
    audio_samples_per_frame=Fraction(1920),  # 48 kHz × 1/25 s
    efm_frames_per_frame=Fraction(294),  # Amendment 2 §13.2: Fs = 1764/625 fH
    hfmi_reference_per_m=802e3,  # IEC 60856 Amendment 2, Figure 19: 802 ± 26 pits/mm
)

STANDARDS = {s.name: s for s in (NTSC, PAL)}


def standard_named(name: str) -> VideoStandard:
    """The standard of a CVBS preset or a command-line name (any case)."""
    try:
        return STANDARDS[name.upper()]
    except KeyError:
        raise ValueError(f"no LaserVision standard {name!r} (NTSC or PAL)") from None


def standard_of_cvbs(path) -> VideoStandard:
    """The standard of a `.cvbs`, from the preset in its `.meta`."""
    meta = Path(path).with_suffix(".meta")
    db = sqlite3.connect(f"file:{meta}?mode=ro", uri=True)
    try:
        (preset,) = db.execute("SELECT preset FROM cvbs_file").fetchone()
    finally:
        db.close()
    return standard_named(preset)


# ---------------------------------------------------------------------------
# Tap reader (docs/reference/diagnostic-taps.md)
# ---------------------------------------------------------------------------

TAP_FORMAT = "ld-creator-tap"
TAP_FORMAT_VERSION = 1

# Record layouts of the edge taps, by representation.
EDGE_DTYPES = {
    "D4": np.dtype([("time_s", "<f8"), ("polarity", "i1")]),
    "D5": np.dtype(
        [("arc_length_m", "<f8"), ("radius_m", "<f8"), ("polarity", "i1")]
    ),
    "D7": np.dtype(
        [("playback_time_s", "<f8"), ("arc_length_m", "<f8"), ("polarity", "i1")]
    ),
}

_SCALAR_LINE = re.compile(r"^([a-z_]+):(?: (.*))?$")


def _parse_scalar(text: str):
    text = text.strip()
    if text.startswith('"') and text.endswith('"'):
        return text[1:-1]
    if re.fullmatch(r"[+-]?\d+", text):
        return int(text)
    try:
        return float(text)
    except ValueError:
        return text


def parse_tap_descriptor(text: str) -> dict:
    """Parses a tap descriptor (`<path>.tap.yaml`).

    The descriptor is flat `key: value` YAML, except for the `fields` list of
    an edge tap, which is skipped because the record layout follows from the
    representation. Anything else is rejected rather than guessed at.
    """
    descriptor: dict = {}
    in_fields = False
    for line in text.splitlines():
        if not line.strip() or line.startswith("#"):
            continue
        if line.startswith("  - "):
            if not in_fields:
                raise ValueError(f"unexpected list item: {line!r}")
            continue
        match = _SCALAR_LINE.match(line)
        if not match:
            raise ValueError(f"unexpected descriptor line: {line!r}")
        key, value = match.groups(default="")
        in_fields = key == "fields"
        if not in_fields:
            descriptor[key] = _parse_scalar(value)
    if descriptor.get("format") != TAP_FORMAT:
        raise ValueError("not an ld-creator tap descriptor")
    if descriptor.get("format_version") != TAP_FORMAT_VERSION:
        raise ValueError(
            f"unsupported tap format version {descriptor.get('format_version')}"
        )
    return descriptor


@dataclass
class SampledTap:
    descriptor: dict
    samples: np.ndarray

    @property
    def rate_hz(self) -> float:
        return float(self.descriptor["rate_hz"])

    @property
    def t0(self) -> float:
        """Time of the first sample, in seconds from the D1 origin."""
        return float(self.descriptor["time_of_first_sample_s"])

    def times(self) -> np.ndarray:
        return self.t0 + np.arange(self.samples.shape[0]) / self.rate_hz

    def index_of(self, t: float) -> int:
        return int(round((t - self.t0) * self.rate_hz))

    def window(self, t_begin: float, t_end: float):
        """Samples and their times with t_begin <= t < t_end."""
        first = max(0, math.ceil((t_begin - self.t0) * self.rate_hz))
        last = min(self.samples.shape[0], math.ceil((t_end - self.t0) * self.rate_hz))
        n = np.arange(first, last)
        return self.t0 + n / self.rate_hz, self.samples[first:last]


@dataclass
class EdgeTap:
    descriptor: dict
    records: np.ndarray


def read_tap(base_path) -> SampledTap | EdgeTap:
    """Reads a tap from its base path (without `.tap.yaml`)."""
    base = Path(base_path)
    descriptor_path = base.parent / (base.name + ".tap.yaml")
    descriptor = parse_tap_descriptor(descriptor_path.read_text())
    data_path = descriptor_path.parent / descriptor["data_file"]
    if descriptor["kind"] == "sampled":
        if descriptor["sample_type"] != "float64_le":
            raise ValueError("unsupported sample type")
        samples = np.fromfile(data_path, dtype="<f8")
        channels = int(descriptor.get("channels", 1))
        if samples.size != descriptor["sample_count"] * channels:
            raise ValueError("sample count does not match the descriptor")
        if channels > 1:
            # Interleaved in the order of channel_names: one column each.
            samples = samples.reshape(-1, channels)
        return SampledTap(descriptor, samples)
    if descriptor["kind"] == "edges":
        dtype = EDGE_DTYPES[descriptor["representation"]]
        if dtype.itemsize != descriptor["record_bytes"]:
            raise ValueError("record size does not match the descriptor")
        records = np.fromfile(data_path, dtype=dtype)
        if records.size != descriptor["record_count"]:
            raise ValueError("record count does not match the descriptor")
        return EdgeTap(descriptor, records)
    raise ValueError(f"unknown tap kind {descriptor['kind']!r}")


# Domesday Duplicator word: (code − 512) × 64 (docs/reference/rf-output.md).
DDD_WORD_SCALE = 64
DDD_MID_CODE = 512


def read_rf_words(path, start: int = 0, count: int | None = None) -> np.ndarray:
    """Reads an RF file's signed 16-bit words, `count` of them from `start`
    (all to the end when None).

    `.flac` (ld-creator's `.ddd.flac`, or a DomesdayDuplicator capture) is
    decoded with libsndfile; anything else is headerless little-endian
    `.s16`, memory-mapped. Both formats hold the same words
    (docs/reference/rf-output.md)."""
    path = Path(path)
    if path.name.endswith(".flac"):
        import soundfile  # only the FLAC path needs libsndfile

        with soundfile.SoundFile(str(path)) as flac:
            if flac.channels != 1 or flac.subtype != "PCM_16":
                raise ValueError(f"{path}: not a mono 16-bit RF capture")
            flac.seek(start)
            return flac.read(frames=-1 if count is None else count, dtype="int16")
    words = np.memmap(path, dtype="<i2", mode="r")
    return words[start:None if count is None else start + count]


def rf_word_count(path) -> int:
    """The number of samples in an RF file, without reading them."""
    path = Path(path)
    if path.name.endswith(".flac"):
        import soundfile

        return soundfile.info(str(path)).frames
    return path.stat().st_size // 2


def read_rf(path, profile: str = "domesday_duplicator") -> np.ndarray:
    """Reads an RF file (`.ddd.flac` or `.s16`) as the converter input u
    (±1 = full range)."""
    words = read_rf_words(path).astype(np.float64)
    if profile == "domesday_duplicator":
        return (words / DDD_WORD_SCALE) / DDD_MID_CODE
    if profile == "ideal":
        return words / 32768.0
    raise ValueError(f"unknown profile {profile!r}")


# ---------------------------------------------------------------------------
# Instantaneous frequency
# ---------------------------------------------------------------------------


def analytic_signal(x: np.ndarray, rate_hz: float, band_hz=None) -> np.ndarray:
    """The analytic signal of x, optionally limited to a pass band.

    Built in the frequency domain: negative frequencies are removed and
    positive ones doubled. A band (lo, hi) is applied with raised-cosine
    edges 10 % of the band wide, so out-of-band content (harmonics, DC) does
    not bias the phase. The input is mean-removed first.
    """
    n = x.size
    spectrum = np.fft.fft(x - np.mean(x))
    freqs = np.fft.fftfreq(n, d=1.0 / rate_hz)
    gain = np.zeros(n)
    gain[freqs > 0] = 2.0
    if band_hz is not None:
        lo, hi = band_hz
        taper = 0.1 * (hi - lo)
        f = freqs
        g = np.ones(n)
        g[f < lo - taper] = 0.0
        g[f > hi + taper] = 0.0
        rising = (f >= lo - taper) & (f < lo)
        g[rising] = 0.5 * (1 - np.cos(np.pi * (f[rising] - (lo - taper)) / taper))
        falling = (f > hi) & (f <= hi + taper)
        g[falling] = 0.5 * (1 + np.cos(np.pi * (f[falling] - hi) / taper))
        gain *= g
    return np.fft.ifft(spectrum * gain)


def unwrapped_phase(z: np.ndarray) -> np.ndarray:
    return np.unwrap(np.angle(z))


def instantaneous_frequency(x: np.ndarray, rate_hz: float, band_hz=None):
    """Instantaneous frequency of a real signal, one value per sample interval.

    Returns (f, midpoint_offsets): f[n] is the phase advance from sample n to
    n + 1, divided by 2π/rate, which is the mean frequency over that
    interval; it belongs to time (n + ½)/rate.
    """
    z = analytic_signal(x, rate_hz, band_hz)
    step = np.angle(z[1:] * np.conj(z[:-1]))
    return step * rate_hz / (2 * np.pi)


def phase_slope_frequency(times: np.ndarray, phase: np.ndarray) -> float:
    """Mean frequency over a window: least-squares slope of phase / 2π."""
    tc = times - times.mean()
    slope = np.dot(tc, phase - phase.mean()) / np.dot(tc, tc)
    return slope / (2 * np.pi)


def window_frequency(x: np.ndarray, rate_hz: float, t0: float, t_begin, t_end,
                     band_hz) -> float:
    """Mean carrier frequency of a sampled real signal over [t_begin, t_end).

    The analytic signal is formed over the whole record (so the window has no
    edge effects of its own), then the phase is fitted inside the window.
    """
    z = analytic_signal(x, rate_hz, band_hz)
    phase = unwrapped_phase(z)
    first = math.ceil((t_begin - t0) * rate_hz)
    last = math.ceil((t_end - t0) * rate_hz)
    n = np.arange(first, last)
    return phase_slope_frequency(t0 + n / rate_hz, phase[first:last])


def fit_sinusoid(times: np.ndarray, x: np.ndarray, frequency_hz: float):
    """Least-squares fit of c + a·cos(ωt) + b·sin(ωt); returns (amplitude, phase, c)."""
    w = 2 * np.pi * frequency_hz * (times - times[0])
    design = np.column_stack([np.ones_like(w), np.cos(w), np.sin(w)])
    (c, a, b), *_ = np.linalg.lstsq(design, x, rcond=None)
    return math.hypot(a, b), math.atan2(-b, a), c


def fit_harmonics(times: np.ndarray, x: np.ndarray, frequency_hz: float,
                  harmonics=(1, 2, 3, 4, 5)):
    """Joint least-squares fit of a constant and the given harmonics.

    Returns ({harmonic: amplitude}, constant). Fitting the harmonics together
    keeps each one's leakage out of the others on a window that is not a
    whole number of cycles.
    """
    w = 2 * np.pi * frequency_hz * (times - times[0])
    columns = [np.ones_like(w)]
    for h in harmonics:
        columns += [np.cos(h * w), np.sin(h * w)]
    solution, *_ = np.linalg.lstsq(np.column_stack(columns), x, rcond=None)
    amplitudes = {h: math.hypot(solution[1 + 2 * i], solution[2 + 2 * i])
                  for i, h in enumerate(harmonics)}
    return amplitudes, solution[0]


def estimate_tone_frequency(times: np.ndarray, x: np.ndarray, guess_hz: float,
                            rate_hz: float) -> float:
    """Frequency of a single tone, refined from the analytic-signal phase."""
    z = analytic_signal(x, rate_hz, (0.5 * guess_hz, 1.5 * guess_hz))
    trim = max(1, x.size // 20)
    return phase_slope_frequency(times[trim:-trim], unwrapped_phase(z)[trim:-trim])


# ---------------------------------------------------------------------------
# Edge and phase crossings
# ---------------------------------------------------------------------------


def _polynomial_roots_near(segments: np.ndarray, nodes: np.ndarray,
                           start: np.ndarray) -> np.ndarray:
    """Roots of the interpolating polynomials through (nodes, segments[i]).

    Each row of `segments` is interpolated by the polynomial of degree
    len(nodes) − 1 through those nodes, and its root is found by Newton's
    method from `start`, all rows at once.
    """
    vandermonde = np.vander(nodes, increasing=True)
    coeffs = segments @ np.linalg.inv(vandermonde).T  # c0 + c1·u + …
    u = start.astype(np.float64).copy()
    degree = nodes.size - 1
    for _ in range(50):
        value = np.zeros_like(u)
        slope = np.zeros_like(u)
        for k in range(degree, -1, -1):  # Horner, with the derivative
            slope = slope * u + value
            value = value * u + coeffs[:, k]
        step = value / slope
        u -= step
        if np.max(np.abs(step), initial=0.0) < 1e-13:
            break
    return u


def level_crossings(x: np.ndarray, rate_hz: float, t0: float = 0.0,
                    level: float = 0.0, order: int = 8):
    """Times at which a band-limited sampled signal crosses `level`.

    Each sign change is bracketed between samples i and i + 1 and refined on
    the degree-(order − 1) Lagrange polynomial through the `order` samples
    centred on the bracket. Returns (times, directions), direction +1 for a
    rising crossing. Crossings too near either end of the record are
    dropped.
    """
    d = x - level
    idx = np.nonzero((d[:-1] < 0) != (d[1:] < 0))[0]
    half = order // 2
    idx = idx[(idx - half + 1 >= 0) & (idx + half < d.size)]
    offsets = np.arange(-half + 1, half + 1)
    segments = d[idx[:, None] + offsets[None, :]]
    start = d[idx] / (d[idx] - d[idx + 1])
    u = _polynomial_roots_near(segments, offsets.astype(np.float64), start)
    times = t0 + (idx + u) / rate_hz
    directions = np.where(d[idx + 1] > d[idx], 1, -1).astype(np.int8)
    return times, directions


def phase_crossings(phase: np.ndarray, rate_hz: float, t0: float,
                    targets: np.ndarray, order: int = 6) -> np.ndarray:
    """Times at which a monotonic sampled phase reaches each target value.

    The bracket is phase[i] < target <= phase[i + 1]; the root is refined as
    in `level_crossings`. Targets too near either end give NaN.
    """
    pos = np.searchsorted(phase, targets, side="left")
    idx = pos - 1
    half = order // 2
    ok = (idx - half + 1 >= 0) & (idx + half < phase.size)
    out = np.full(targets.size, np.nan)
    i = idx[ok]
    offsets = np.arange(-half + 1, half + 1)
    segments = phase[i[:, None] + offsets[None, :]] - targets[ok][:, None]
    start = -segments[:, half - 1] / (segments[:, half] - segments[:, half - 1])
    u = _polynomial_roots_near(segments, offsets.astype(np.float64), start)
    out[ok] = t0 + (i + u) / rate_hz
    return out


# ---------------------------------------------------------------------------
# Spectra
# ---------------------------------------------------------------------------


def power_spectrum(x: np.ndarray, rate_hz: float, segment: int = 1 << 15):
    """One-sided Welch power spectral density (Hann, 50 % overlap), mean removed."""
    return signal.welch(x, fs=rate_hz, window="hann", nperseg=segment,
                        detrend="constant", scaling="density")


def transfer_function(x: np.ndarray, y: np.ndarray, rate_hz: float,
                      segment: int = 1 << 15):
    """H = Pxy / Pxx between an input and output record at the same rate.

    Returns (f, H, Pxx). Exact for a linear time-invariant system whose
    impulse response is short against the segment.
    """
    f, pxx = signal.welch(x, fs=rate_hz, window="hann", nperseg=segment,
                          detrend=False)
    _, pxy = signal.csd(x, y, fs=rate_hz, window="hann", nperseg=segment,
                        detrend=False)
    return f, pxy / pxx, pxx


def band_average_response(f, h, pxx, centre_hz, half_width_hz):
    """Power-weighted mean of H over a band (dominated by where x has energy)."""
    sel = np.abs(f - centre_hz) <= half_width_hz
    return np.sum(h[sel] * pxx[sel]) / np.sum(pxx[sel])


def group_delay_at(f, h, pxx, centre_hz, half_width_hz) -> float:
    """−dφ/dω at a frequency, from a power-weighted line fit to the phase."""
    sel = np.abs(f - centre_hz) <= half_width_hz
    phase = np.unwrap(np.angle(h[sel]))
    w = pxx[sel]
    ff = f[sel]
    fm = np.average(ff, weights=w)
    pm = np.average(phase, weights=w)
    slope = np.sum(w * (ff - fm) * (phase - pm)) / np.sum(w * (ff - fm) ** 2)
    return -slope / (2 * np.pi)


def occupied_band(f, psd, fraction: float = 0.99):
    """The band holding `fraction` of the power, with equal tails cut each side."""
    cumulative = np.cumsum(psd)
    cumulative /= cumulative[-1]
    tail = (1 - fraction) / 2
    return (float(np.interp(tail, cumulative, f)),
            float(np.interp(1 - tail, cumulative, f)))


def power_fraction_above(f, psd, cutoff_hz: float) -> float:
    return float(np.sum(psd[f > cutoff_hz]) / np.sum(psd))


# ---------------------------------------------------------------------------
# Spectral estimates with confidence intervals (real-disc validation plan
# Task 1.4)
# ---------------------------------------------------------------------------
#
# All estimates share one segmentation: Welch (1967) averaging of windowed,
# mean-removed, overlapping segments, as scipy.signal.welch and csd compute
# them. The intervals follow from the equivalent degrees of freedom ν of
# that average (Welch 1967), and the cross-spectral ones from Bendat and
# Piersol's results for n_d independent averages (J. S. Bendat and
# A. G. Piersol, Random Data: Analysis and Measurement Procedures, 4th ed.,
# Wiley 2010, ch. 9), with n_d = ν/2: an overlapped average is treated as
# that many independent ones. The self-tests check the resulting coverage
# by Monte Carlo at 50 % overlap of a Hann window.

DEFAULT_CONFIDENCE = 0.95


class SpectrumEstimate(NamedTuple):
    """A one-sided PSD with a two-sided interval at `confidence`, per bin."""
    f: np.ndarray
    psd: np.ndarray
    lower: np.ndarray
    upper: np.ndarray
    dof: np.ndarray  # equivalent χ² degrees of freedom of each bin
    confidence: float


class CoherenceEstimate(NamedTuple):
    f: np.ndarray
    coherence: np.ndarray  # raw γ̂² = |Sxy|²/(Sxx·Syy)
    lower: np.ndarray  # interval on the true γ² at `confidence`
    upper: np.ndarray
    unbiased: np.ndarray  # γ̂² less its first-order bias (1 − γ̂²)²/n_d
    n_averages: np.ndarray
    confidence: float


class TransferEstimate(NamedTuple):
    f: np.ndarray
    h: np.ndarray  # H1 = Sxy/Sxx
    gain_lower: np.ndarray  # marginal interval on |H| at `confidence`
    gain_upper: np.ndarray
    phase_lower: np.ndarray  # marginal interval on arg H (rad), about arg H1
    phase_upper: np.ndarray
    radius: np.ndarray  # joint region: |H − H1| ≤ radius at `confidence`
    coherence: np.ndarray
    n_averages: np.ndarray
    confidence: float


@dataclass
class CrossSpectra:
    """Welch auto- and cross-spectra of an input x and output y on one grid.

    sxy is the one-sided cross-spectral density E[X*·Y] (scipy's csd(x, y)),
    so H1 = sxy / sxx. dof is Welch's equivalent degrees of freedom per bin;
    n_averages = dof/2 is the equivalent number of independent averages n_d.
    """
    f: np.ndarray
    sxx: np.ndarray
    syy: np.ndarray
    sxy: np.ndarray
    dof: np.ndarray

    @property
    def n_averages(self) -> np.ndarray:
        return self.dof / 2


def welch_degrees_of_freedom(window: np.ndarray, step: int, n_segments: int) -> float:
    """Equivalent χ² degrees of freedom of a Welch average (Welch 1967).

    For K segments of the window w, `step` samples apart, of a Gaussian
    process whose spectrum is smooth over the window's bandwidth,

        ν = 2K / (1 + 2 Σ_{j=1}^{K−1} (1 − j/K) ρ(j)),
        ρ(j) = [Σ_n w(n)·w(n + j·step)]² / [Σ_n w(n)²]²,

    (P. D. Welch, IEEE Trans. Audio Electroacoust. AU-15, 70–73, 1967,
    eq. for var P̂ with overlapping segments). This holds away from 0 and
    the Nyquist frequency; there a real signal's periodogram has half as
    many degrees of freedom, which `_welch_bin_dof` applies.
    """
    w = np.asarray(window, dtype=np.float64)
    energy = np.dot(w, w)
    total = 1.0
    for j in range(1, n_segments):
        shift = j * step
        if shift >= w.size:
            break
        rho = (np.dot(w[:w.size - shift], w[shift:]) / energy) ** 2
        total += 2 * (1 - j / n_segments) * rho
    return 2 * n_segments / total


def _welch_segmentation(n_samples: int, segment: int, overlap: float, window: str):
    if segment > n_samples:
        raise ValueError(f"segment {segment} longer than the record ({n_samples})")
    noverlap = int(round(overlap * segment))
    if not 0 <= noverlap < segment:
        raise ValueError(f"overlap {overlap} must be in [0, 1)")
    step = segment - noverlap
    n_segments = (n_samples - noverlap) // step
    w = signal.get_window(window, segment)
    return noverlap, welch_degrees_of_freedom(w, step, n_segments)


def _welch_bin_dof(f: np.ndarray, rate_hz: float, dof: float) -> np.ndarray:
    """ν per bin: halved at DC and at the Nyquist frequency, where bins are real."""
    per_bin = np.full(f.size, dof)
    per_bin[(f == 0) | np.isclose(f, rate_hz / 2)] /= 2
    return per_bin


def _chi2_interval(estimate, dof, confidence):
    """Interval on σ² from estimate ~ σ²·χ²_ν/ν (Bendat & Piersol §8.5)."""
    alpha = 1 - confidence
    upper_quantile = special.chdtri(dof, alpha / 2)  # P(χ² > q) = α/2
    lower_quantile = special.chdtri(dof, 1 - alpha / 2)
    return dof * estimate / upper_quantile, dof * estimate / lower_quantile


def welch_psd(x: np.ndarray, rate_hz: float, segment: int = 1 << 12,
              overlap: float = 0.5, window: str = "hann",
              confidence: float = DEFAULT_CONFIDENCE) -> SpectrumEstimate:
    """One-sided Welch PSD (mean removed per segment) with χ² intervals.

    Method: Welch (1967) averaging. Each bin's estimate is taken as
    S·χ²_ν/ν with ν from `welch_degrees_of_freedom`, giving the two-sided
    interval [ν·Ŝ/χ²_{ν,1−α/2}, ν·Ŝ/χ²_{ν,α/2}] on the true density at
    `confidence` = 1 − α (Bendat & Piersol, Random Data, §8.5.4). The
    interval covers the window-smoothed spectrum, so it is the true one
    where that is flat over a few bins; a line (sinusoid) is not a density
    and is measured by integrating the PSD over its bins.
    """
    noverlap, dof = _welch_segmentation(x.size, segment, overlap, window)
    f, psd = signal.welch(x, fs=rate_hz, window=window, nperseg=segment,
                          noverlap=noverlap, detrend="constant", scaling="density")
    per_bin = _welch_bin_dof(f, rate_hz, dof)
    lower, upper = _chi2_interval(psd, per_bin, confidence)
    return SpectrumEstimate(f, psd, lower, upper, per_bin, confidence)


def cross_spectra(x: np.ndarray, y: np.ndarray, rate_hz: float,
                  segment: int = 1 << 12, overlap: float = 0.5,
                  window: str = "hann") -> CrossSpectra:
    """Sxx, Syy and Sxy on one Welch segmentation (Welch 1967), mean removed.

    x and y must be the same length and sampled together; y's response to x
    must be short against the segment, or H1 and γ² are biased low by the
    part of y that falls in a different segment (Bendat & Piersol §9.1.4).
    """
    if x.shape != y.shape:
        raise ValueError("x and y must be the same length")
    noverlap, dof = _welch_segmentation(x.size, segment, overlap, window)
    kwargs = dict(fs=rate_hz, window=window, nperseg=segment, noverlap=noverlap,
                  detrend="constant", scaling="density")
    f, sxx = signal.welch(x, **kwargs)
    _, syy = signal.welch(y, **kwargs)
    _, sxy = signal.csd(x, y, **kwargs)
    return CrossSpectra(f, sxx, syy, sxy, _welch_bin_dof(f, rate_hz, dof))


def coherence_estimate(spectra: CrossSpectra,
                       confidence: float = DEFAULT_CONFIDENCE) -> CoherenceEstimate:
    """Magnitude-squared coherence γ̂² = |Sxy|²/(Sxx·Syy) with its interval.

    Bias: E[γ̂²] − γ² ≈ (1 − γ²)²/n_d (Bendat & Piersol, Random Data,
    §9.2.3); `unbiased` subtracts it, evaluated at γ̂². Interval: the Fisher
    z transform z = artanh|γ̂| is close to normal, with mean
    artanh|γ| + 1/(2(n_d − 1)) and variance 1/(2(n_d − 1)) (Bendat &
    Piersol §9.2.3; Enochson and Goodman 1965), so the interval on |γ| is
    tanh(z − 1/(2(n_d − 1)) ∓ z_{α/2}/√(2(n_d − 1))), squared and clipped
    to [0, 1]. The transform is poor where γ² is near 0 relative to 1/n_d.
    """
    nd = spectra.n_averages
    with np.errstate(divide="ignore", invalid="ignore"):
        gamma2 = np.abs(spectra.sxy) ** 2 / (spectra.sxx * spectra.syy)
    gamma2 = np.clip(np.nan_to_num(gamma2), 0.0, 1.0)
    unbiased = np.clip(gamma2 - (1 - gamma2) ** 2 / nd, 0.0, 1.0)
    dof_z = np.maximum(2 * (nd - 1), 1e-12)
    z = np.arctanh(np.sqrt(np.minimum(gamma2, 1 - 1e-15)))
    centre = z - 1 / dof_z
    half = special.ndtri(1 - (1 - confidence) / 2) / np.sqrt(dof_z)
    lower = np.tanh(np.maximum(centre - half, 0.0)) ** 2
    upper = np.tanh(np.maximum(centre + half, 0.0)) ** 2
    return CoherenceEstimate(spectra.f, gamma2, lower, upper, unbiased, nd, confidence)


def h1_transfer_function(spectra: CrossSpectra,
                         confidence: float = DEFAULT_CONFIDENCE) -> TransferEstimate:
    """The H1 estimate Ĥ = Sxy/Sxx with gain and phase intervals.

    H1 is unbiased for noise on the output only (Bendat & Piersol, Random
    Data, §9.1). Its normalized random error in gain, which is also the
    standard deviation of its phase in radians, is

        ε = √(1 − γ²) / (|γ|·√(2 n_d))      (Bendat & Piersol §9.2.4).

    The intervals use the exact small-error form behind it: the error of
    Ĥ along any direction, over √(Ŝres/(2(n_d − 1)Ŝxx)) with
    Ŝres = Ŝyy(1 − γ̂²), is Student-t with 2(n_d − 1) degrees of freedom
    (Goodman 1965; Bendat & Piersol §9.2.4). So, with
    ε̂ = √(1 − γ̂²)/(|γ̂|√(2(n_d − 1))) and t = t_{2(n_d−1), 1−α/2},
    |H| ∈ |Ĥ|(1 ± t·ε̂) and arg H ∈ arg Ĥ ± arctan(t·ε̂). The joint region
    |H − Ĥ|² ≤ F_{2, 2n_d−2; 1−α}·(1 − γ̂²)Ŝyy/((n_d − 1)Ŝxx) (Bendat and
    Piersol, Engineering Applications of Correlation and Spectral Analysis,
    2nd ed., §4.4) gives `radius`.
    """
    nd = spectra.n_averages
    alpha = 1 - confidence
    with np.errstate(divide="ignore", invalid="ignore"):
        h = spectra.sxy / spectra.sxx
        gamma2 = np.clip(np.abs(spectra.sxy) ** 2 / (spectra.sxx * spectra.syy), 0.0, 1.0)
        residual_dof = np.maximum(2 * (nd - 1), 1e-12)
        eps = np.sqrt((1 - gamma2) / (gamma2 * residual_dof))
        t = special.stdtrit(residual_dof, 1 - alpha / 2)
        gain = np.abs(h)
        gain_lower = np.maximum(gain * (1 - t * eps), 0.0)
        gain_upper = gain * (1 + t * eps)
        phase = np.angle(h)
        phase_half = np.arctan(t * eps)
        f_quantile = special.fdtri(2.0, residual_dof, confidence)
        radius = np.sqrt(f_quantile * (1 - gamma2) * spectra.syy /
                         ((nd - 1) * spectra.sxx))
    return TransferEstimate(spectra.f, h, gain_lower, gain_upper,
                            phase - phase_half, phase + phase_half, radius,
                            gamma2, nd, confidence)


def residual_spectrum(spectra: CrossSpectra,
                      confidence: float = DEFAULT_CONFIDENCE) -> SpectrumEstimate:
    """The part of y not coherent with x, Syy·(1 − γ²), with its interval.

    For y = h∗x + n, with n independent of x, this is the spectrum of n.
    Its raw estimate Ŝyy(1 − γ̂²) has 2(n_d − 1) degrees of freedom, one
    complex average being spent on fitting H, and mean (1 − 1/n_d)·Snn
    (Bendat & Piersol, Random Data, §9.2.2, conditioned spectra). The
    returned psd is corrected by n_d/(n_d − 1); the χ² interval uses
    ν = 2(n_d − 1).
    """
    nd = spectra.n_averages
    with np.errstate(divide="ignore", invalid="ignore"):
        raw = spectra.syy - np.abs(spectra.sxy) ** 2 / spectra.sxx
    raw = np.maximum(np.nan_to_num(raw), 0.0)
    dof = np.maximum(2 * (nd - 1), 1e-12)
    psd = raw * nd / (nd - 1)
    lower, upper = _chi2_interval(psd, dof, confidence)
    return SpectrumEstimate(spectra.f, psd, lower, upper, dof, confidence)


# ---------------------------------------------------------------------------
# Per-line carrier power and dropouts (real-disc validation plan Task 1.4)
# ---------------------------------------------------------------------------

# The default carrier band is NTSC's (VideoStandard.carrier_band_hz); pass
# the standard's band for PAL.
NTSC_CARRIER_BAND_HZ = NTSC.carrier_band_hz

# Dropout detector defaults: an envelope below 30 % of its local reference
# for 1 µs or more. Real dropouts lose most of the carrier for microseconds.
# The clean RF's envelope is not flat: the readout transfer attenuates the
# white carrier, so on ld-creator disc RF (CAV inner radius and CLV) the
# smoothed envelope falls to 0.55–0.6 of the reference over whole white
# lines and to 0.45 for under 0.25 µs at black-to-white steps (0.36 with
# 50 dB surface noise). 0.3 leaves margin below these.
DROPOUT_THRESHOLD = 0.3
DROPOUT_MIN_DURATION_S = 1e-6
DROPOUT_SMOOTHING_S = 0.5e-6  # moving average of the envelope
DROPOUT_REFERENCE_S = 128e-6  # block length of the median reference, ~2 lines


def _line_positions(line_starts, rate_hz: float, in_samples: bool) -> np.ndarray:
    starts = np.asarray(line_starts, dtype=np.float64)
    return starts if in_samples else starts * rate_hz


def _line_bounds(positions: np.ndarray, n_samples: int, rate_hz: float,
                 line_period_samples, standard: VideoStandard = NTSC):
    """[begin, end) sample indices of each line; the last spans one period.

    The period defaults to the median spacing, or one of the standard's
    lines for a single line.
    """
    if line_period_samples is None:
        line_period_samples = (np.median(np.diff(positions)) if positions.size > 1
                               else standard.line_period_s * rate_hz)
    ends = np.append(positions[1:], positions[-1] + line_period_samples)
    begin = np.clip(np.ceil(positions), 0, n_samples).astype(np.int64)
    end = np.clip(np.ceil(ends), 0, n_samples).astype(np.int64)
    return begin, end


def carrier_envelope(rf: np.ndarray, rate_hz: float,
                     band_hz=NTSC_CARRIER_BAND_HZ) -> np.ndarray:
    """|z| of the band-limited analytic signal: the carrier's amplitude."""
    return np.abs(analytic_signal(rf, rate_hz, band_hz))


def line_carrier_power(rf: np.ndarray, rate_hz: float, line_starts,
                       band_hz=NTSC_CARRIER_BAND_HZ, in_samples: bool = False,
                       line_period=None, standard: VideoStandard = NTSC) -> np.ndarray:
    """Mean power in a band over each line.

    The band-limited analytic signal z (`analytic_signal`) has
    |z|² = 2·x_band² on average, so each line's power is mean |z|²/2 over its
    samples: A²/2 for a carrier of amplitude A. Lines run from one start to
    the next (`line_starts` in seconds from sample 0, or in samples with
    `in_samples`); the last spans `line_period` (same units), by default the
    median spacing (one of `standard`'s lines for a single line). Lines
    outside the record give NaN.
    """
    power = np.abs(analytic_signal(rf, rate_hz, band_hz)) ** 2 / 2
    positions = _line_positions(line_starts, rate_hz, in_samples)
    period = None
    if line_period is not None:
        period = line_period if in_samples else line_period * rate_hz
    begin, end = _line_bounds(positions, rf.size, rate_hz, period, standard)
    cumulative = np.concatenate(([0.0], np.cumsum(power)))
    counts = end - begin
    out = np.full(positions.size, np.nan)
    ok = counts > 0
    out[ok] = (cumulative[end[ok]] - cumulative[begin[ok]]) / counts[ok]
    return out


@dataclass
class Dropouts:
    """Dropout intervals in samples, [start, end), with each one's depth.

    depth is the smallest envelope/reference ratio inside the interval.
    flagged_lines holds the indices of lines that overlap any interval when
    line starts were given, otherwise it is empty.
    """
    intervals: np.ndarray  # shape (n, 2), int64
    depth: np.ndarray
    rate_hz: float
    flagged_lines: np.ndarray = field(default_factory=lambda: np.zeros(0, np.int64))

    @property
    def times_s(self) -> np.ndarray:
        return self.intervals / self.rate_hz


def _median_reference(envelope: np.ndarray, block: int) -> np.ndarray:
    """Block medians of the envelope, interpolated between block centres."""
    n_blocks = max(1, envelope.size // block)
    usable = envelope[:n_blocks * block].reshape(n_blocks, block)
    medians = np.median(usable, axis=1)
    centres = (np.arange(n_blocks) + 0.5) * block
    return np.interp(np.arange(envelope.size), centres, medians)


def detect_dropouts(rf: np.ndarray, rate_hz: float,
                    threshold: float = DROPOUT_THRESHOLD,
                    min_duration_s: float = DROPOUT_MIN_DURATION_S,
                    band_hz=NTSC_CARRIER_BAND_HZ,
                    smoothing_s: float = DROPOUT_SMOOTHING_S,
                    reference_s: float = DROPOUT_REFERENCE_S,
                    line_starts=None, in_samples: bool = False,
                    line_period=None, standard: VideoStandard = NTSC) -> Dropouts:
    """Finds where the carrier envelope falls below a fraction of its norm.

    Method: the envelope is |z| of the carrier band's analytic signal,
    smoothed by a `smoothing_s` moving average. Its reference is the median
    over blocks of `reference_s`, interpolated between block centres, so it
    follows slow level changes (radius, MTF, player gain) and ignores
    dropouts shorter than half a block. A dropout is a run of at least
    `min_duration_s` where envelope < threshold·reference, widened by half
    the moving average on each side, since the average moves the threshold
    crossings that far into the dropout. With
    `line_starts` (as for `line_carrier_power`) the lines overlapping a
    dropout are returned too; `good_line_mask` and `good_sample_mask` turn
    the result into masks for other measurements. `standard` gives the line
    period of a single line start.
    """
    envelope = carrier_envelope(rf, rate_hz, band_hz)
    width = max(1, int(round(smoothing_s * rate_hz)))
    if width > 1:
        envelope = np.convolve(envelope, np.ones(width) / width, mode="same")
    reference = _median_reference(envelope, max(1, int(round(reference_s * rate_hz))))
    ratio = envelope / np.maximum(reference, np.finfo(float).tiny)
    low = np.concatenate(([False], ratio < threshold, [False]))
    edges = np.flatnonzero(np.diff(low.astype(np.int8)))
    starts, ends = edges[0::2], edges[1::2]
    keep = (ends - starts) >= min_duration_s * rate_hz
    starts, ends = starts[keep], ends[keep]
    depth = np.array([ratio[a:b].min() for a, b in zip(starts, ends)])
    # The moving average moves each threshold crossing up to half its length
    # into the dropout; widen by that so the interval covers the true edges.
    pad = width // 2
    intervals = np.column_stack([np.maximum(starts - pad, 0),
                                 np.minimum(ends + pad, rf.size)]).astype(np.int64)
    result = Dropouts(intervals.reshape(-1, 2), depth, rate_hz)
    if line_starts is not None:
        result.flagged_lines = lines_with_dropouts(result, line_starts, rf.size,
                                                   in_samples, line_period, standard)
    return result


def lines_with_dropouts(dropouts: Dropouts, line_starts, n_samples: int,
                        in_samples: bool = False, line_period=None,
                        standard: VideoStandard = NTSC) -> np.ndarray:
    """Indices of the lines that overlap any dropout interval."""
    positions = _line_positions(line_starts, dropouts.rate_hz, in_samples)
    period = None
    if line_period is not None:
        period = line_period if in_samples else line_period * dropouts.rate_hz
    begin, end = _line_bounds(positions, n_samples, dropouts.rate_hz, period, standard)
    flagged = np.zeros(positions.size, dtype=bool)
    for a, b in dropouts.intervals:
        flagged |= (begin < b) & (end > a)
    return np.flatnonzero(flagged)


def good_sample_mask(n_samples: int, dropouts: Dropouts,
                     margin_s: float = 0.0) -> np.ndarray:
    """True where a sample is outside every dropout widened by `margin_s`."""
    mask = np.ones(n_samples, dtype=bool)
    margin = int(math.ceil(margin_s * dropouts.rate_hz))
    for a, b in dropouts.intervals:
        mask[max(0, a - margin):min(n_samples, b + margin)] = False
    return mask


def good_line_mask(n_lines: int, flagged_lines) -> np.ndarray:
    """True for each line not flagged by the dropout detector."""
    mask = np.ones(n_lines, dtype=bool)
    mask[np.asarray(flagged_lines, dtype=np.int64)] = False
    return mask


# ---------------------------------------------------------------------------
# The recorded pulse train b(t), from D4 edges (S6 and S7 notes)
# ---------------------------------------------------------------------------
#
# b = +1 on a pit and −1 on land, between the edges of a D4 tap (polarity +1
# at a pit start). Everything below integrates b exactly from the edge times,
# so no sampling of the pulse train, and no aliasing of its carrier
# harmonics, enters a measurement.


def pulse_level_before(polarity: np.ndarray) -> int:
    """The level of b before the first edge: land (−1) if it starts a pit."""
    return -1 if polarity[0] > 0 else 1


def pulse_spectrum_line(times: np.ndarray, polarity: np.ndarray, frequency_hz,
                        t_begin: float, t_end: float, window: str = "hann"):
    """The complex amplitude of b at `frequency_hz` over [t_begin, t_end).

    A one-sided line A·cos(2πft + ψ) gives A·e^{jψ}. With `window="hann"`
    the record is Hann-weighted (coherent gain ½ divided out), so a line
    falling between the bins of the record still reads its amplitude to
    within the window's scalloping at the frequency's error, and lines
    hundreds of kHz away leak nothing measurable. With `"rect"` the record
    is unweighted, which is exact for lines periodic in the record.
    b is integrated in closed form between edges:
    ∫ b·e^{−jΩt} dt = [b·e^{−jΩt}/(−jΩ)] + (1/(jΩ))·Σ Δb_k·e^{−jΩt_k}.
    """
    sel = (times >= t_begin) & (times < t_end)
    t, p = times[sel], polarity[sel].astype(float)
    first = pulse_level_before(polarity[sel]) if t.size else 1
    last = -first if t.size % 2 else first
    span = t_end - t_begin

    def raw(omega):
        # ∫_{t_begin}^{t_end} b e^{−jΩt} dt, Ω ≠ 0.
        boundary = (last * np.exp(-1j * omega * t_end)
                    - first * np.exp(-1j * omega * t_begin)) / (-1j * omega)
        return boundary + np.sum(2.0 * p * np.exp(-1j * omega * t)) / (1j * omega)

    freqs = np.atleast_1d(np.asarray(frequency_hz, dtype=float))
    out = []
    for f in freqs:
        omega = 2.0 * np.pi * f
        if window == "rect":
            out.append(2.0 * raw(omega) / span)
            continue
        # w(t) = ½ − ½cos(2π(t − t_begin)/T): three shifted exponentials.
        omega0 = 2.0 * np.pi / span
        shift = np.exp(1j * omega0 * t_begin)
        x = (0.5 * raw(omega) - 0.25 * shift * raw(omega + omega0)
             - 0.25 * np.conj(shift) * raw(omega - omega0))
        out.append(2.0 * x / (0.5 * span))
    out = np.array(out)
    return out if np.ndim(frequency_hz) else out[0]


def pulse_cell_averages(times: np.ndarray, polarity: np.ndarray, t_begin: float,
                        rate_hz: float, count: int) -> np.ndarray:
    """The mean of b over each cell [t_begin + k/rate, t_begin + (k+1)/rate).

    Exact: the integral of b is piecewise linear between edges. As a filter
    the cell average is a box of one cell, |sinc(f/rate)|, which a caller
    divides out in its band.
    """
    grid = t_begin + np.arange(count + 1) / rate_hz
    lo = np.searchsorted(times, grid[0])
    hi = np.searchsorted(times, grid[-1])
    t, p = times[lo:hi], polarity[lo:hi]
    level0 = pulse_level_before(polarity[lo:]) if lo < times.size else -1
    # Pit time accumulated up to each edge, from grid[0].
    in_pit_after = p > 0
    seg = np.diff(np.concatenate([[grid[0]], t]))
    in_pit_before = np.concatenate([[level0 > 0], in_pit_after[:-1]]) if t.size else \
        np.array([level0 > 0])
    pit_before_edge = np.concatenate([[0.0], np.cumsum(seg * in_pit_before[:t.size])])
    k = np.searchsorted(t, grid, side="right")  # edges at or before each grid point
    last_edge = np.where(k > 0, t[np.maximum(k - 1, 0)], grid[0])
    state = np.where(k > 0, in_pit_after[np.maximum(k - 1, 0)], level0 > 0)
    pit = pit_before_edge[k] + np.where(state, grid - last_edge, 0.0)
    integral = 2.0 * pit - (grid - grid[0])  # ∫ b = pit − land
    return np.diff(integral) * rate_hz


# ---------------------------------------------------------------------------
# Readout optics (S11 note, from first principles)
# ---------------------------------------------------------------------------

READOUT_WAVELENGTH_M = 632.8e-9  # IEC 60857-1986 11.1.1


def readout_transfer(nu: float, rim_intensity: float = 0.23) -> float:
    """Linear readout transfer H(ν), ν in units of NA/λ (cut-off at ν = 2).

    H(ν) = ∫ a(η)·a(η − ν) d²η / ∫ a(η)² d²η over the unit pupil, with the
    amplitude a(ρ) = exp(−β·ρ²/2), β = −ln(rim_intensity) (S11 note,
    "Pupil"). The overlap of the two pupils is integrated across the
    shift direction analytically (a Gaussian chord, an erf) and along it with
    adaptive quadrature.
    """
    nu = abs(nu)
    if nu >= 2.0:
        return 0.0
    beta = -math.log(rim_intensity)

    def chord(x: float) -> float:
        half = min(math.sqrt(max(0.0, 1 - x * x)),
                   math.sqrt(max(0.0, 1 - (x - nu) ** 2)))
        along = math.exp(-0.5 * beta * (x * x + (x - nu) ** 2))
        if beta == 0.0:
            return along * 2 * half
        root = math.sqrt(beta)
        return along * math.sqrt(math.pi / beta) * special.erf(root * half)

    # The chord's half-width changes form at x = ν/2.
    left, _ = integrate.quad(chord, nu - 1, nu / 2, epsabs=1e-14, epsrel=1e-12,
                             limit=200)
    right, _ = integrate.quad(chord, nu / 2, 1, epsabs=1e-14, epsrel=1e-12,
                              limit=200)
    power = math.pi if beta == 0.0 else math.pi * (-math.expm1(-beta)) / beta
    return (left + right) / power


def readout_transfer_spatial(cycles_per_m: float, numerical_aperture: float = 0.40,
                             rim_intensity: float = 0.23) -> float:
    return readout_transfer(cycles_per_m * READOUT_WAVELENGTH_M / numerical_aperture,
                            rim_intensity)


# Nominal substrate, IEC 60857-1986 §5.1 Figure 1a (S9 note).
SUBSTRATE_INDEX = 1.525
SUBSTRATE_THICKNESS_M = 1.225e-3


def pupil_aberration(focus_m: float, radial_rad: float, tangential_rad: float,
                     numerical_aperture: float = 0.40):
    """W(x, y) in metres over the unit pupil (S11 note, "Aberrations").

    Defocus Δz in the substrate: Δz·(√(n² − NA²ρ²) − n). Tilt: the path
    through the nominal plate, d·(√(n² − 1 + c²) − c) with c the ray's
    direction cosine with the tilted normal, less its untilted value. The
    value and gradient at the centre are removed (spot shift).
    """
    n, d, na = SUBSTRATE_INDEX, SUBSTRATE_THICKNESS_M, numerical_aperture
    normal = np.array([math.tan(tangential_rad), math.tan(radial_rad), 1.0])
    normal /= np.linalg.norm(normal)

    def raw(x, y):
        s2 = na * na * (x * x + y * y)
        sz = np.sqrt(1 - s2)
        c = na * x * normal[0] + na * y * normal[1] + sz * normal[2]
        plate = d * (np.sqrt(n * n - 1 + c * c) - c) - d * (np.sqrt(n * n - 1 + sz * sz) - sz)
        return focus_m * (np.sqrt(n * n - s2) - n) + plate

    h = 1e-5
    w0 = raw(0.0, 0.0)
    gx = (raw(h, 0.0) - raw(-h, 0.0)) / (2 * h)
    gy = (raw(0.0, h) - raw(0.0, -h)) / (2 * h)
    return lambda x, y: raw(x, y) - w0 - gx * x - gy * y


def readout_transfer_aberrated(cycles_per_m: float, aberration, numerical_aperture: float = 0.40,
                               rim_intensity: float = 0.23, order: int = 160) -> complex:
    """H(ν) of the generalised pupil a·exp(i·2πW/λ) for a shift along the track.

    The overlap of the unit pupils at 0 and (ν, 0) is integrated with
    Gauss–Legendre: across the track outer, along it inner over the exact
    lens chord. Written independently of ld-creator's quadrature.
    """
    nu = abs(cycles_per_m) * READOUT_WAVELENGTH_M / numerical_aperture
    if nu >= 2.0:
        return 0j
    beta = -math.log(rim_intensity)
    k = 2 * math.pi / READOUT_WAVELENGTH_M
    nodes, weights = np.polynomial.legendre.leggauss(order)
    y_max = math.sqrt(1 - nu * nu / 4)
    y = y_max * nodes
    half = np.sqrt(1 - y * y)
    low, high = nu - half, half
    x = 0.5 * (low + high)[:, None] + 0.5 * (high - low)[:, None] * nodes[None, :]
    yy = y[:, None]
    amplitude = np.exp(-0.5 * beta * (x * x + yy * yy + (x - nu) ** 2 + yy * yy))
    phase = k * (aberration(x, yy) - aberration(x - nu, yy))
    w = (weights * y_max)[:, None] * weights[None, :] * 0.5 * (high - low)[:, None]
    total = np.sum(w * amplitude * np.exp(1j * phase))
    power = math.pi * (-math.expm1(-beta)) / beta
    if cycles_per_m < 0:
        total = np.conj(total)
    return complex(total / power)


def readout_transfer_pit(cycles_per_m: float, width_m: float, wall_run_m: float = 0.0,
                         floor_phase_rad: float = math.pi,
                         numerical_aperture: float = 0.40, offset_m: float = 0.0) -> float:
    """H_eff(ν) for a pit of half-depth width w (S9 note, "Pit geometry").

    S(ν)·∫ H(√(ν² + η²))·Q(η)·cos(2πη·y₀) dη in focus, with Q the cross-track
    spectrum of the contrast profile q (1 on the floor, (1 − cos φf)/(1 − cos φ)
    on the walls), S the along-track transfer of one wall's contrast rise and
    y₀ the pit track's centre across the track relative to the spot (S11
    note, "Adjacent tracks": a neighbour at one pitch, or a tracking offset).
    Each integral is a separate Gauss–Legendre sum (scipy quadrature across
    the track).
    """
    fc = 2 * numerical_aperture / READOUT_WAVELENGTH_M
    nu = abs(cycles_per_m)
    if nu >= fc:
        return 0.0
    a, s, phi = 0.5 * (width_m - wall_run_m), wall_run_m, floor_phase_rad
    wn, ww = np.polynomial.legendre.leggauss(24)
    f = 0.5 * (wn + 1)
    contrast = (1 - np.cos(phi * f)) / (1 - math.cos(phi))

    def q_spectrum(eta):
        floor = 2 * a if eta == 0 else math.sin(2 * math.pi * eta * a) / (math.pi * eta)
        if s == 0:
            return floor
        y = a + s * (1 - f)
        return floor + s * float(np.sum(ww * contrast * np.cos(2 * math.pi * eta * y)))

    reach = math.sqrt(fc * fc - nu * nu)
    across, _ = integrate.quad(
        lambda eta: readout_transfer_spatial(math.hypot(nu, eta), numerical_aperture) *
        q_spectrum(eta) * math.cos(2 * math.pi * eta * offset_m), 0, reach,
        epsabs=1e-13, limit=400)
    wall = 1.0
    if s > 0:
        u = s * (f - 0.5)
        slope = phi * np.sin(phi * f) / (s * (1 - math.cos(phi)))
        wall = 0.5 * s * float(np.sum(ww * slope * np.cos(2 * math.pi * nu * u)))
    return 2 * across * wall


def _phase_wall_contrast(f, phi):
    """(e^{iφf} − 1)/(e^{iφ} − 1): the wall's complex contrast at depth fraction f."""
    return np.expm1(1j * phi * np.asarray(f)) / np.expm1(1j * phi)


def phase_pit_train(cycles_per_m: float, width_m: float, wall_run_m: float = 0.0,
                    floor_phase_rad: float = math.pi, offsets_m=(0.0,),
                    numerical_aperture: float = 0.40, rim_intensity: float = 0.23):
    """Fourier coefficients I_n of the phase-pit photocurrent of a 50 % pit train.

    S11 note, "Phase-pit readout". The disc's reflectance is 1 + c·a(x)·q(y − y_k)
    on each track k, c = e^{iφ} − 1, with q the complex cross-track profile and
    the along-track walls' signed transfer S. The field in the pupil from the
    train's harmonic m (a_m) is c·a_m·S(mν)·Σ_k G_k(ξ, mν), with
    G_k(ξ, f) = ∫ P(ξ − (f, g))·Q(g)·e^{−2πi g y_k} dg, P the incident pupil
    exp(−β|η|²/2) on |η| ≤ 1; the detector integrates |P + Σ_m …|² over the
    pupil. Written independently of ld-creator: the pupil is cut at ±1 and at
    every m·ν ± 1 (where a chord vanishes), each panel integrated with 24
    points in θ (ξ = a + (b − a)(1 − cos θ)/2) and 96 across; the chord in g
    with 64 points; Q from the closed-form floor plus 32 points per wall.
    Returns (harmonics I_0 … I_2M, mean, minimum, maximum).
    """
    unit = numerical_aperture / READOUT_WAVELENGTH_M
    nu = cycles_per_m / unit
    beta = -math.log(rim_intensity)
    phi = floor_phase_rad
    c = np.expm1(1j * phi)
    a_floor = 0.5 * (width_m - wall_run_m)
    s = wall_run_m
    wn, ww = np.polynomial.legendre.leggauss(32)
    fw = 0.5 * (wn + 1)
    wall_contrast = _phase_wall_contrast(fw, phi)

    def q_spectrum(g):
        eta = np.asarray(g) * unit
        with np.errstate(invalid="ignore", divide="ignore"):
            floor = np.where(eta == 0, 2 * a_floor,
                             np.sin(2 * np.pi * eta * a_floor) / (np.pi * np.where(eta == 0, 1, eta)))
        if s == 0:
            return floor
        y = a_floor + s * (1 - fw)
        walls = s * np.sum(ww * wall_contrast * np.cos(2 * np.pi * eta[..., None] * y), axis=-1)
        return floor + walls

    def wall_transfer(f):
        if s == 0:
            return 1.0
        u = 0.25 * s * (wn + 1)
        rise = _phase_wall_contrast(u / s + 0.5, phi)
        fall = _phase_wall_contrast(0.5 - u / s, phi)
        odd = 0.5 * (rise - 1 - fall)
        eta = f * unit
        return 1 + 2 * np.pi * eta * 2 * 0.25 * s * np.sum(ww * odd * np.sin(2 * np.pi * eta * u))

    top = int(math.ceil(2 / nu)) - 1
    ms = np.arange(-top, top + 1)
    coefficient = np.array([0.5 if m == 0 else ((1 - np.exp(-1j * np.pi * m)) / (2j * np.pi * m))
                            for m in ms]) * c
    coefficient *= np.array([wall_transfer(m * nu) for m in ms])
    breaks = sorted({-1.0, 1.0} | {b for m in ms for b in (m * nu - 1, m * nu + 1)
                                   if -1 < b < 1})
    tn, tw = np.polynomial.legendre.leggauss(24)
    yn, yw = np.polynomial.legendre.leggauss(96)
    gn, gw = np.polynomial.legendre.leggauss(64)
    xs, xw = [], []
    for lo, hi in zip(breaks[:-1], breaks[1:]):
        theta = 0.5 * np.pi * (tn + 1)
        xs.append(lo + (hi - lo) * 0.5 * (1 - np.cos(theta)))
        xw.append(tw * 0.5 * np.pi * (hi - lo) * 0.5 * np.sin(theta))
    xs, xw = np.concatenate(xs), np.concatenate(xw)
    half = np.sqrt(np.clip(1 - xs * xs, 0, None))
    X = np.repeat(xs, len(yn))
    Y = (half[:, None] * yn[None, :]).ravel()
    W = (xw[:, None] * half[:, None] * yw[None, :]).ravel()
    amplitude = np.zeros((len(ms), len(X)), complex)
    for i, m in enumerate(ms):
        if coefficient[i] == 0:
            continue
        dx = X - m * nu
        inside = np.abs(dx) < 1
        h = np.sqrt(np.clip(1 - dx * dx, 0, None))
        g = Y[:, None] + h[:, None] * gn[None, :]
        pupil = np.exp(-0.5 * beta * (dx[:, None] ** 2 + (h[:, None] * gn[None, :]) ** 2))
        q = q_spectrum(g) * unit
        field = np.zeros(len(X), complex)
        for y0 in offsets_m:
            field += np.sum(gw * pupil * q * np.exp(-2j * np.pi * g * unit * y0), axis=1) * h
        amplitude[i] = np.where(inside, coefficient[i] * field, 0)
    amplitude[top] += np.exp(-0.5 * beta * (X * X + Y * Y))
    power = math.pi * (-math.expm1(-beta)) / beta
    harmonics = np.array([np.sum(W * np.sum(amplitude[n:] * np.conj(amplitude[:len(ms) - n]),
                                            axis=0)) for n in range(len(ms))]) / power
    t = np.arange(4096) / 4096
    level = harmonics[0].real + 2 * np.real(
        np.sum(harmonics[1:, None] * np.exp(2j * np.pi * np.arange(1, len(ms))[:, None] * t),
               axis=0))
    return harmonics, float(harmonics[0].real), float(level.min()), float(level.max())


def phase_pit_train_brute(cycles_per_m: float, width_m: float, wall_run_m: float = 0.0,
                          floor_phase_rad: float = math.pi, numerical_aperture: float = 0.40,
                          rim_intensity: float = 0.23, grid: int = 4096, positions: int = 16):
    """The same train's photocurrent by brute force, without the TCC.

    The focused field of the pupil exp(−β|η|²/2) (a 2D FFT) multiplies the
    disc's reflectance exp(iφ·D(x, y)/d) on a square grid about 60 µm wide,
    with D the pit's depth profile, walls included at the corners
    (D = d·min of the along- and across-track ramps), averaged over each
    grid cell; the reflected field is transformed back and its power inside
    the pupil integrated. One track; the grid repeats it every 60 µm across.
    Returns (mean, minimum, maximum) over `positions` spot positions.
    """
    lam, na = READOUT_WAVELENGTH_M, numerical_aperture
    beta = -math.log(rim_intensity)
    period = 1.0 / cycles_per_m
    reps = int(math.ceil(60e-6 / period))
    size = reps * period
    dx = size / grid
    x = (np.arange(grid) - grid // 2) * dx
    f = np.fft.fftfreq(grid, dx)
    rho = np.hypot(f[:, None], f[None, :]) / (na / lam)
    inside = rho <= 1
    focus = np.fft.fftshift(np.fft.ifft2(np.where(inside, np.exp(-0.5 * beta * rho ** 2), 0)))
    land = np.sum(np.abs(np.fft.fft2(focus)[inside]) ** 2)
    sub = 4
    offsets = (np.arange(sub) + 0.5) / sub - 0.5
    half_floor = 0.5 * (width_m - wall_run_m)

    def ramp(distance, half_flat):
        # 1 on the flat, falling linearly to 0 over the wall run.
        if wall_run_m == 0:
            return (distance <= half_flat + 0.5 * wall_run_m).astype(float)
        return np.clip((half_flat + wall_run_m - distance) / wall_run_m, 0, 1)

    out = []
    for shift in np.arange(positions) / positions * period:
        reflect = np.zeros((grid, grid), complex)
        for ox in offsets:
            xs = ((x + ox * dx - shift) % period)[:, None]
            # The pit covers [0, L/2) at half depth; distance from its centre.
            along = np.abs(xs - 0.25 * period)
            depth_x = ramp(along, 0.25 * period - 0.5 * wall_run_m)
            for oy in offsets:
                ys = np.abs(x + oy * dx)[None, :]
                depth = np.minimum(depth_x, ramp(ys, half_floor))
                reflect += np.exp(1j * floor_phase_rad * depth)
        reflect /= sub * sub
        field = np.fft.fft2(focus * reflect)
        out.append(np.sum(np.abs(field[inside]) ** 2) / land)
    out = np.array(out)
    return float(out.mean()), float(out.min()), float(out.max())


# ---------------------------------------------------------------------------
# Noise (S9 note, "Surface noise"; S11 note, "Disc noise"; S12 note,
# "Detector noise")
# ---------------------------------------------------------------------------

# The noise keys' reference: the ideal disc's carrier at 802 pits/mm read at
# 10.1 m/s (IEC 60857 §12.3.1, §4.7.2), noise in 30 kHz (Amendment 2 §13.1.5,
# Figure 25). The same reference serves PAL (S9 note, PAL section: one key is
# one disc surface on both standards), and its 802 pits/mm is both
# standards' HFMI frequency.
NOISE_REFERENCE_SPEED_M_S = 10.1
NOISE_BANDWIDTH_HZ = 30e3
HFMI_REFERENCE_PER_M = NTSC.hfmi_reference_per_m
assert PAL.hfmi_reference_per_m == HFMI_REFERENCE_PER_M
VIDEO_BAND_HZ = NTSC.video_band_hz  # the default; PAL's is PAL.video_band_hz


def roughness_spectrum(cycles_per_m: float, numerical_aperture: float = 0.40) -> float:
    """R(ν) = ∫ H(√(ν² + η²))² dη: 2-D white roughness seen through the spot.

    Adaptive quadrature across the track, of the in-focus H recomputed here.
    """
    fc = 2 * numerical_aperture / READOUT_WAVELENGTH_M
    nu = abs(cycles_per_m)
    if nu >= fc:
        return 0.0
    reach = math.sqrt(fc * fc - nu * nu)
    value, _ = integrate.quad(
        lambda eta: readout_transfer_spatial(math.hypot(nu, eta), numerical_aperture) ** 2,
        0, reach, epsabs=1e-3, epsrel=1e-10, limit=200)
    return 2 * value


class RoughnessTable:
    """R(ν) on a grid, read back by cubic interpolation (R is smooth below fc)."""

    def __init__(self, numerical_aperture: float = 0.40, points: int = 241):
        self.fc = 2 * numerical_aperture / READOUT_WAVELENGTH_M
        # ν = fc·(1 − t²) clusters points where R approaches zero.
        t = np.linspace(0.0, 1.0, points)
        nu = self.fc * (1 - t * t)
        self.nu = nu[::-1]
        self.values = np.array([roughness_spectrum(v, numerical_aperture) for v in self.nu])
        from scipy.interpolate import CubicSpline
        self.spline = CubicSpline(self.nu, self.values)

    def __call__(self, cycles_per_m):
        nu = np.abs(np.asarray(cycles_per_m, dtype=float))
        out = np.where(nu < self.fc, self.spline(np.minimum(nu, self.fc)), 0.0)
        return np.maximum(out, 0.0)


def reference_carrier_amplitude() -> float:
    """(2/π)·H(802 pits/mm) at the IEC reference optics, pit contrast 1."""
    return 2 / math.pi * readout_transfer_spatial(HFMI_REFERENCE_PER_M)


def roughness_density(cnr_db: float, roughness=roughness_spectrum) -> float:
    """ρ with P(ν) = ρ·R(ν) the two-sided spatial density, from the CNR.

    The one-sided temporal density at the reference is 2ρ·R(802/mm)/v_ref, and
    the CNR is (A²/2)/(density·30 kHz).
    """
    carrier = 0.5 * reference_carrier_amplitude() ** 2
    return carrier * NOISE_REFERENCE_SPEED_M_S / (
        2 * float(roughness(HFMI_REFERENCE_PER_M)) * NOISE_BANDWIDTH_HZ * 10 ** (cnr_db / 10))


def surface_noise_density(frequency_hz, speed_m_s: float, cnr_db: float, roughness):
    """One-sided temporal density of the surface noise, 2ρ·R(f/v)/v."""
    rho = roughness_density(cnr_db, roughness)
    return 2 * rho * roughness(np.asarray(frequency_hz) / speed_m_s) / speed_m_s


def detector_noise_density(cnr_db: float) -> float:
    """One-sided density of the white detector noise, (A²/2)/(30 kHz·CNR)."""
    return 0.5 * reference_carrier_amplitude() ** 2 / (NOISE_BANDWIDTH_HZ * 10 ** (cnr_db / 10))


def predicted_video_snr_db(carrier_hz: float, carrier_amplitude: float, noise_density,
                           t1_s: float = None, t2_s: float = None,
                           standard: VideoStandard = NTSC) -> float:
    """Unweighted video SNR of an FM carrier with additive noise (high CNR).

    The quadrature noise phase-modulates the carrier: frequency noise
    density f²·[S(fc + f) + S(fc − f)]/A² at video frequency f, de-emphasised
    by |(1 + jωt₂)/(1 + jωt₁)|² and integrated over the standard's video
    band; the signal is blanking to white as a deviation (NTSC 100 IRE,
    100/140 of 1.7 MHz; PAL 700 mV, 800 kHz). t₁ and t₂ default to the
    standard's pre-emphasis.
    """
    t1_s = standard.video_t1_s if t1_s is None else t1_s
    t2_s = standard.video_t2_s if t2_s is None else t2_s
    f = np.linspace(0.0, standard.video_band_hz, 4001)
    w1, w2 = 2 * np.pi * f * t1_s, 2 * np.pi * f * t2_s
    de_emphasis = (1 + w2 * w2) / (1 + w1 * w1)
    density = f * f * de_emphasis * (noise_density(carrier_hz + f) +
                                      noise_density(carrier_hz - f)) / carrier_amplitude ** 2
    variance = integrate.simpson(density, x=f)
    return 20 * math.log10(standard.video_snr_signal_hz / math.sqrt(variance))


AUDIO_BAND_HZ = (20.0, 20e3)  # the metrics document's AU4 band, unweighted
AUDIO_T1_S = 75e-6  # IEC 60857 and IEC 60856 §8.3 Figure 5 (A3 note)
AUDIO_FULL_SCALE_HZ = 100e3  # IEC 60857 and IEC 60856 §8.1: ±100 kHz at 100 % modulation


def predicted_audio_noise_db(subcarrier_hz: float, subcarrier_amplitude: float, noise_density,
                             t1_s: float = AUDIO_T1_S,
                             full_scale_hz: float = AUDIO_FULL_SCALE_HZ) -> float:
    """AU4 of an audio subcarrier with additive noise (high CNR): the noise's
    rms after de-emphasis, 20 Hz–20 kHz, relative to a 100 % sine's rms.

    As predicted_video_snr_db: frequency noise density
    f²·[S(fa + f) + S(fa − f)]/A² at audio frequency f, de-emphasised by
    1/|1 + jωt₁|², integrated over the band; the reference is a sine of
    full_scale_hz peak deviation, rms full_scale_hz/√2.
    """
    f = np.linspace(*AUDIO_BAND_HZ, 4001)
    w1 = 2 * np.pi * f * t1_s
    density = f * f * (noise_density(subcarrier_hz + f) + noise_density(subcarrier_hz - f)) / (
        subcarrier_amplitude ** 2 * (1 + w1 * w1))
    variance = integrate.simpson(density, x=f)
    return 20 * math.log10(math.sqrt(variance) / (full_scale_hz / math.sqrt(2)))


# BBC RD 1986/01 Fig. 8, fitted (S12 note, "Player profiles";
# scripts/fit_vlp830_response.py).
VLP830_REAL_POLE_HZ = 13.17e6
VLP830_PAIR_HZ = 16.63e6
VLP830_PAIR_Q = 1.139


def vlp830_response(frequency_hz):
    """1/((1 + jf/f_r)·(1 + jf/(f₀Q) − (f/f₀)²))."""
    f = np.asarray(frequency_hz, dtype=float)
    pair = f / VLP830_PAIR_HZ
    return 1 / ((1 + 1j * f / VLP830_REAL_POLE_HZ) * (1 - pair * pair + 1j * pair / VLP830_PAIR_Q))


# ---------------------------------------------------------------------------
# Disc geometry (S8 note)
# ---------------------------------------------------------------------------

NTSC_FRAME_PERIOD_S = NTSC.frame_period_s
NTSC_LINE_PERIOD_S = NTSC.line_period_s


@dataclass
class DiscGeometry:
    """The S8 spiral: CAV at one revolution per frame of `standard`, or CLV."""
    format: str
    start_radius_m: float
    track_pitch_m: float
    linear_velocity_m_s: float = 0.0
    standard: VideoStandard = NTSC

    @property
    def revolution_s(self) -> float:
        return self.standard.frame_period_s

    def radius(self, t):
        if self.format == "cav":
            return self.start_radius_m + self.track_pitch_m * np.asarray(t) / self.revolution_s
        return np.sqrt(self.start_radius_m ** 2 + self.track_pitch_m *
                       self.linear_velocity_m_s * np.asarray(t) / math.pi)

    def speed(self, t):
        if self.format == "cav":
            return 2 * math.pi * self.radius(t) / self.revolution_s
        return np.full_like(np.asarray(t, dtype=float), self.linear_velocity_m_s)

    def arc_length(self, t):
        t = np.asarray(t)
        if self.format == "cav":
            r0, p, T = self.start_radius_m, self.track_pitch_m, self.revolution_s
            return 2 * math.pi / T * (r0 * t + p * t * t / (2 * T))
        return self.linear_velocity_m_s * t


@dataclass
class RunPaths:
    """Where one ld-creator run and its taps live."""
    directory: Path
    taps: dict = field(default_factory=dict)

    def tap(self, stage: str):
        return read_tap(self.taps[stage])
