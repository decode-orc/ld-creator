# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Self-tests of the reference IEC 60857 and IEC 60856 demodulator on synthetic FM.

    python3 -E -B -m unittest discover -s scripts -p 'test_*.py'
"""

import math
import unittest

import numpy as np

import fit_ddd_filter
import reference_demod as rd
import rf_analysis as ra

RATE = 40e6
N = 8000  # 200 µs: every tone and the carrier are periodic in the record
# 35 IRE moves the carrier 425 kHz: 85 more whole cycles in 200 µs.
PEDESTAL = 35.0
TONES = ((0.5e6, 20.0), (2.0e6, 15.0), (3.58e6, 20.0))


def video(t):
    return PEDESTAL + sum(a * np.cos(2 * np.pi * f * t) for f, a in TONES)


def modulate(v, equaliser=None, std=rd.NTSC):
    """IEC FM of video v: pre-emphasis, then the phase, in the frequency domain."""
    f = np.fft.fftfreq(N, 1 / RATE)
    spectrum = np.fft.fft(v) / rd.de_emphasis(f, std)
    if equaliser is not None:
        spectrum = spectrum / equaliser(f, std)
    frequency = std.blanking_hz + std.hz_per_unit * np.real(np.fft.ifft(spectrum))
    ac = np.fft.fft(frequency - frequency.mean())
    ac[1:] /= 2j * np.pi * f[1:]
    ac[0] = 0
    t = np.arange(N) / RATE
    phase = 2 * np.pi * frequency.mean() * t + 2 * np.pi * np.real(np.fft.ifft(ac))
    return np.cos(phase)


def tone(x, f):
    return 2 * abs(np.mean(x * np.exp(-2j * np.pi * f * np.arange(N) / RATE)))


class ReferenceDemodTest(unittest.TestCase):
    def recover(self, rf, equalise=False, std=rd.NTSC):
        f = np.fft.fftfreq(N, 1 / RATE)
        raw = rd.demodulate(rf, RATE, std=std)
        return np.real(np.fft.ifft(np.fft.fft(raw) * rd.video_filter(f, equalise, std)))

    def test_recovers_video_through_pre_emphasis_and_fm(self):
        t = np.arange(N) / RATE
        out = self.recover(modulate(video(t)))
        self.assertAlmostEqual(out.mean(), PEDESTAL, delta=1e-3)
        for f, a in TONES:
            self.assertAlmostEqual(tone(out, f) / a, 1.0, delta=1e-3)

    def test_playback_equaliser_undoes_the_predistortion_delay(self):
        t = np.arange(N) / RATE
        # Pre-distort with the inverse equaliser, as the disc does.
        out = self.recover(modulate(video(t), rd.playback_equaliser), equalise=True)
        np.testing.assert_allclose(out, video(t), atol=0.05)

    def test_equaliser_group_delay_matches_the_iec_table(self):
        df = 1e3
        for f_mhz, td_ns in rd.PREDISTORTION[2:]:
            f = np.array([f_mhz * 1e6 - df, f_mhz * 1e6 + df])
            phase = np.unwrap(np.angle(rd.playback_equaliser(f)))
            delay_ns = -(phase[1] - phase[0]) / (2 * np.pi * 2 * df) * 1e9
            self.assertAlmostEqual(delay_ns, -td_ns, delta=0.5)


    def test_recovers_pal_video_through_figure_12_and_fm(self):
        # IEC 60856: 7.1 MHz blanking, 800 kHz/700 mV, t₁ = 400 ns, t₂ = 100 ns.
        # A 245 mV pedestal moves the carrier 280 kHz, 56 whole cycles in
        # 200 µs, so the record stays periodic. One tone at a time: together,
        # their intermodulation products reach below the 1.5 MHz band edge.
        t = np.arange(N) / RATE
        for f, a in ((0.5e6, 140.0), (2.3e6, 105.0), (4.43e6, 105.0), (5.8e6, 35.0)):
            v = 245.0 + a * np.cos(2 * np.pi * f * t)
            out = self.recover(modulate(v, std=rd.PAL), std=rd.PAL)
            self.assertAlmostEqual(out.mean(), 245.0, delta=1e-3)
            self.assertAlmostEqual(tone(out, f) / a, 1.0, delta=1e-3, msg=f)

    def test_pal_equaliser_group_delay_matches_iec_60856_table(self):
        df = 1e3
        for f_mhz, td_ns in rd.PAL.predistortion[2:]:
            f = np.array([f_mhz * 1e6 - df, f_mhz * 1e6 + df])
            phase = np.unwrap(np.angle(rd.playback_equaliser(f, rd.PAL)))
            delay_ns = -(phase[1] - phase[0]) / (2 * np.pi * 2 * df) * 1e9
            self.assertAlmostEqual(delay_ns, -td_ns, delta=0.5)
        self.assertEqual([p[0] for p in rd.PAL.predistortion[2:]], [2.0, 3.0, 4.0, 4.43, 4.8])

    def test_pal_frame_lands_on_the_cvbs_lattice(self):
        # A blanking-to-white step at 0H of line 2 of frame 1 is decoded onto
        # stored samples at (n + ½)/4fsc after 0H of line 1 (CVBS spec, PAL
        # preset), so its half-amplitude point falls 64 µs·4fsc − ½ samples
        # into the stored frame.
        std = rd.PAL
        n = int(3 * 1.6e6)
        t = np.arange(n) / RATE
        f = np.fft.rfftfreq(n, 1 / RATE)
        first_high = math.ceil((std.frame_period_s + 64e-6) * RATE)
        # The sampled step's band-limited half-amplitude point is half an RF
        # sample before its first high sample; place that at the edge.
        level = np.where(np.arange(n) >= first_high, 700.0, 0.0)
        edge = (first_high - 0.5) / RATE - std.frame_period_s
        smooth = np.fft.irfft(np.fft.rfft(level) * np.exp(-(f / 2e6) ** 2), n)
        # Pre-emphasis, then the exact phase of the band-limited frequency.
        x = np.fft.irfft(np.fft.rfft(smooth) / rd.de_emphasis(f, std), n)
        frequency = std.blanking_hz + std.hz_per_unit * x
        ac = np.fft.rfft(frequency - frequency.mean())
        ac[1:] /= 2j * np.pi * f[1:]
        ac[0] = 0
        phase = 2 * np.pi * (frequency.mean() * t + np.fft.irfft(ac, n))
        frame = rd.decode_frame(np.cos(phase), 1, False, None, std)
        self.assertEqual(frame.size, 709_379)
        crossing = np.flatnonzero(frame > 350.0)[0]
        position = crossing - 1 + (350.0 - frame[crossing - 1]) / (
            frame[crossing] - frame[crossing - 1])
        self.assertAlmostEqual(position, edge * std.out_rate_hz - 0.5, delta=0.01)


def chroma_bar_phase(std, pedestal, amplitude, f_chroma, initial_phase):
    """θ(t) of IEC FM for a pedestal plus a chroma tone, in closed form.

    The pre-emphasis scales and shifts the tone, so θ = 2π·f_c·t +
    (Δf/f)·sin(2πft + ∠P) + φ₀, with Δf the tone's deviation after it.
    Returns θ and dθ/dt as functions of t.
    """
    emphasis = 1 / rd.de_emphasis(np.array([f_chroma]), std)[0]
    carrier = std.blanking_hz + std.hz_per_unit * pedestal
    deviation = std.hz_per_unit * amplitude * abs(emphasis)
    w = 2 * np.pi * f_chroma

    def theta(t):
        return (2 * np.pi * carrier * t + 2 * np.pi * deviation / w
                * np.sin(w * t + np.angle(emphasis)) + initial_phase)

    def rate(t):
        return 2 * np.pi * (carrier + deviation * np.cos(w * t + np.angle(emphasis)))
    return theta, rate


def pit_train(theta, rate, top_hz):
    """The DFT (length N) of sign(cos θ), exactly band-limited to top_hz.

    The edges are where θ = (k + ½)π (the S7 rule); each pit contributes
    its rectangle's transform, so nothing aliases.
    """
    duration = N / RATE
    first, last = theta(0.0), theta(duration)
    k = np.arange(math.ceil(first / np.pi - 0.5), math.floor(last / np.pi - 0.5) + 1)
    targets = (k + 0.5) * np.pi
    edges = (targets - first) / (last - first) * duration
    for _ in range(30):
        edges = edges - (theta(edges) - targets) / rate(edges)
    starts, ends = edges[k % 2 == 1], edges[k % 2 == 0]  # cos θ rises, falls
    if np.cos(first) > 0:
        starts = np.concatenate([[0.0], starts])
    if np.cos(last) > 0:
        ends = np.concatenate([ends, [duration]])
    m = np.fft.fftfreq(N, 1 / N)
    keep = np.abs(m / duration) <= top_hz
    w = 2 * np.pi * m[keep] / duration
    total = np.zeros(w.size, dtype=complex)
    nonzero = w != 0
    for a, b in zip(starts, ends):
        total[nonzero] += (np.exp(-1j * w[nonzero] * a) - np.exp(-1j * w[nonzero] * b)) / (
            1j * w[nonzero])
        total[~nonzero] += b - a
    total[~nonzero] = 2 * total[~nonzero] - duration
    total[nonzero] *= 2
    spectrum = np.zeros(N, dtype=complex)
    spectrum[keep] = total * N / duration
    return spectrum


class FmImageAndPitTrainTest(unittest.TestCase):
    """The reference's chroma gain does not depend on the FM carrier's phase.

    A chroma bar at 100 % (PAL G1 100 %, 350 mV on 350 mV; NTSC 80 IRE p-p
    on 35 IRE) keeps two terms in the real RF's analytic band: the FM
    image, and from a disc the pit train's harmonics. Over a 3.2 µs window
    (C4 G1 100 %) either moved the gain by up to ±1.3 % with the carrier's
    phase (HLD open-points plan, Task 5.7). The record is periodic: whole
    cycles of the carrier and of the tone.
    """

    PHASES = [k * np.pi / 8 for k in range(8)]
    WINDOWS_S = [(start, start + 3.2e-6) for start in (40e-6, 90e-6, 140e-6)]

    def gains(self, rf, std, amplitude, f_chroma, transfer_inverse=None):
        """`transfer_inverse`: the inverse readout as a function of f."""
        f = np.fft.fftfreq(N, 1 / RATE)
        raw = rd.demodulate(rf, RATE, transfer_inverse, std,
                            pit_train=transfer_inverse is not None)
        out = np.real(np.fft.ifft(np.fft.fft(raw) * rd.video_filter(f, False, std)))
        t = np.arange(N) / RATE
        whole = tone(out, f_chroma) / amplitude - 1
        windows = []
        for a, b in self.WINDOWS_S:
            sel = (t >= a) & (t < b)
            windows.append(ra.fit_sinusoid(t[sel], out[sel], f_chroma)[0] / amplitude - 1)
        return whole, windows

    def check(self, std, pedestal, amplitude, f_chroma, disc):
        f = np.fft.fftfreq(N, 1 / RATE)

        def readout_at(freq):
            # A known readout: falling linearly to zero at 22 MHz, as an
            # MTF does, through an anti-alias filter flat to 15 MHz.
            return (np.clip(1 - np.abs(freq) / 22e6, 0, None)
                    * rd.raised_cosine_lowpass(freq, 15e6, 20e6))

        def inverse(freq):
            h = readout_at(freq)
            g = np.zeros_like(h)
            g[h >= rd.MIN_TRANSFER] = 1 / h[h >= rd.MIN_TRANSFER]
            return g

        readout = readout_at(f)
        t = np.arange(N) / RATE
        for phase in self.PHASES:
            theta, rate = chroma_bar_phase(std, pedestal, amplitude, f_chroma, phase)
            if disc:
                rf = np.real(np.fft.ifft(pit_train(theta, rate, 20e6) * readout))
                whole, windows = self.gains(rf, std, amplitude, f_chroma, inverse)
            else:
                whole, windows = self.gains(np.cos(theta(t)), std, amplitude, f_chroma)
            self.assertAlmostEqual(whole, 0.0, delta=5e-4, msg=f"phase {phase:.3f}")
            for g in windows:
                self.assertAlmostEqual(g, whole, delta=5e-4, msg=f"phase {phase:.3f}")

    def test_pal_carrier_chroma_does_not_depend_on_the_carrier_phase(self):
        # 7.5 MHz carrier: 1500 cycles in 200 µs; 4.43 MHz: 886.
        self.check(rd.PAL, 350.0, 350.0, 4.43e6, disc=False)

    def test_pal_pit_train_chroma_does_not_depend_on_the_carrier_phase(self):
        self.check(rd.PAL, 350.0, 350.0, 4.43e6, disc=True)

    def test_ntsc_carrier_chroma_does_not_depend_on_the_carrier_phase(self):
        # 35 IRE: 8.525 MHz, 1705 cycles; 3.58 MHz: 716.
        self.check(rd.NTSC, PEDESTAL, 40.0, 3.58e6, disc=False)

    def test_ntsc_pit_train_chroma_does_not_depend_on_the_carrier_phase(self):
        self.check(rd.NTSC, PEDESTAL, 40.0, 3.58e6, disc=True)


class LevelFollowsFrequencyTest(unittest.TestCase):
    """The fit holds where the carrier's level follows its frequency.

    Behind an inverse readout (55 mm) the carrier's level changes with its
    frequency. A fade of the frequency that is below 1 at the carrier's
    level then removes a share of the deviation that does not average out,
    and θ drifts off the carrier until the fit diverges. Here the level is
    1 at 65 IRE and 0.3 at 5 IRE.
    """

    def test_video_is_recovered_when_the_level_follows_the_frequency(self):
        t = np.arange(N) / RATE
        square = np.clip(3 * np.cos(2 * np.pi * 5e3 * t), -1, 1)  # one cycle in the record
        v = PEDESTAL + 30 * square
        rf = (0.65 + 0.35 * square) * modulate(v)
        f = np.fft.fftfreq(N, 1 / RATE)
        raw = rd.demodulate(rf, RATE)
        out = np.real(np.fft.ifft(np.fft.fft(raw) * rd.video_filter(f, False)))
        expected = np.real(np.fft.ifft(np.fft.fft(v) * rd.video_lowpass(f)))
        self.assertLess(np.max(np.abs(out - expected)), 0.05)


class CaptureFilterInverseTest(unittest.TestCase):
    """The inverse readout undoes the Domesday Duplicator's filter.

    NTSC VIRS chroma (40 IRE p-p on 70 IRE) read as stripes at 55 mm CAV,
    then through the DdD's anti-alias filter and amplifier. Its upper
    sideband lies near the readout's cut-off, where the filter is 0.69
    against 0.87 at the carrier. The second pedestal moves the carrier
    50 kHz up, as the §9.2.2 blanking edge at 8.15 MHz does (P12).
    """

    PROJECT = """\
disc_cutter:
  format: cav
  start_radius_mm: 55
  track_pitch_um: 1.6667
optical_readout:
  numerical_aperture: 0.4
  rim_intensity: 0.23
player_front_end:
  profile: iec_reference
rf_capture:
  profile: {profile}
"""

    @classmethod
    def setUpClass(cls):
        cls.ddd = rd.ReadoutInverse(cls.PROJECT.format(profile="domesday_duplicator"))
        cls.plain = rd.ReadoutInverse(cls.PROJECT.format(profile="none"))

    def chroma_gain(self, readout, pedestal):
        f = np.fft.fftfreq(N, 1 / RATE)
        nu = np.abs(f) / self.ddd.speed(0.0) * ra.READOUT_WAVELENGTH_M / self.ddd.na
        disc = np.interp(nu, self.ddd.nu, self.ddd.h, right=0.0) * fit_ddd_filter.response(f)
        theta, rate = chroma_bar_phase(rd.NTSC, pedestal, 20.0, 3.58e6, 0.0)
        rf = np.real(np.fft.ifft(pit_train(theta, rate, 20e6) * disc))
        whole, _ = FmImageAndPitTrainTest().gains(rf, rd.NTSC, 20.0, 3.58e6,
                                                  lambda freq: readout.gain(freq, 0.0))
        return whole

    def test_the_project_names_the_capture(self):
        self.assertTrue(self.ddd.capture)
        self.assertFalse(self.plain.capture)

    def test_chroma_is_recovered_through_the_capture_filter(self):
        # 70 IRE: 8.95 MHz; 74.12 IRE: 9.00 MHz, both whole cycles in 200 µs.
        for pedestal in (70.0, 70.0 + 0.05e6 / rd.NTSC.hz_per_unit):
            self.assertAlmostEqual(self.chroma_gain(self.ddd, pedestal), 0.0, delta=5e-4,
                                   msg=f"pedestal {pedestal:.2f} IRE")

    def test_without_its_inverse_the_chroma_reads_low(self):
        self.assertLess(self.chroma_gain(self.plain, 70.0), -0.02)

    def test_the_stopband_above_the_fit_band_is_not_raised(self):
        # At 145 mm the readout passes the whole RF band; the filter's
        # stopband above 14 MHz is left at the gain the band's top has.
        outer = rd.ReadoutInverse(self.PROJECT.format(profile="domesday_duplicator")
                                  .replace("start_radius_mm: 55", "start_radius_mm: 145"))
        f = np.array([14.0e6, 16.0e6, 18.0e6, -18.0e6])
        h = np.interp(np.abs(f) / outer.speed(0.0) * ra.READOUT_WAVELENGTH_M / outer.na,
                      outer.nu, outer.h)
        expected = 1 / (h * fit_ddd_filter.response(np.sign(f) * 14.0e6))
        np.testing.assert_allclose(outer.gain(f, 0.0), expected, rtol=1e-12)
        self.assertLess(np.max(np.abs(outer.gain(f, 0.0))), 4.0)


class ReferenceAudioTest(unittest.TestCase):
    """The §8 audio demodulator on synthetic subcarriers (plan Task 5.3)."""

    def test_recovers_a_pre_emphasised_tone_on_channel_i(self):
        rate, duration, f, amplitude = 40e6, 0.04, 1000.0, 0.3
        t = np.arange(int(rate * duration)) / rate
        w = 2 * np.pi * f
        # A3/A4: θ = 2πf_c·t + 2π·k_d·(X + t₁·x), x = A·cos ωt.
        modulation = amplitude * (np.sin(w * t) / w + rd.AUDIO_T1_S * np.cos(w * t))
        n = np.arange(t.size, dtype=np.int64)
        rf = (np.cos(2 * np.pi * ((81 * n) % 1408) / 1408
                     + 2 * np.pi * rd.AUDIO_FULL_SCALE_HZ * modulation)
              + np.cos(2 * np.pi * ((9 * n) % 128) / 128))
        m0, _, audio = rd.demodulate_audio(rf, 0)
        tm = (m0 + np.arange(audio.shape[0]) + rd.AUDIO_RATE_HZ * rd.ORIGIN_S) / rd.AUDIO_RATE_HZ
        keep = slice(240, audio.shape[0] - 240)  # 5 ms clear of the record's ends
        np.testing.assert_allclose(audio[keep, 0], amplitude * np.cos(w * tm[keep]), atol=1e-4)
        self.assertLess(np.max(np.abs(audio[keep, 1])), 1e-4)

    def test_recovers_a_pre_emphasised_tone_on_pal_channel_ii(self):
        # IEC 60856 §8: 68.25 fH = 273/10 240 of 40 MHz; channel I silent.
        std = rd.PAL
        rate, duration, f, amplitude = 40e6, 0.04, 1000.0, 0.3
        t = np.arange(int(rate * duration)) / rate
        w = 2 * np.pi * f
        modulation = amplitude * (np.sin(w * t) / w + rd.AUDIO_T1_S * np.cos(w * t))
        n = np.arange(t.size, dtype=np.int64)
        rf = (np.cos(2 * np.pi * ((35 * n) % 2048) / 2048)
              + np.cos(2 * np.pi * ((273 * n) % 10_240) / 10_240
                       + 2 * np.pi * rd.AUDIO_FULL_SCALE_HZ * modulation))
        self.assertEqual(std.subcarriers, (("I", 35, 2048), ("II", 273, 10_240)))
        m0, _, audio = rd.demodulate_audio(rf, 2, std)
        # Frame 2's run starts at WAV sample 1920·2.
        self.assertEqual(m0, 3840)
        tm = (m0 - 3840 + np.arange(audio.shape[0]) + rd.AUDIO_RATE_HZ * std.origin_s) / (
            rd.AUDIO_RATE_HZ)
        keep = slice(240, audio.shape[0] - 240)
        np.testing.assert_allclose(audio[keep, 1], amplitude * np.cos(w * tm[keep]), atol=1e-4)
        self.assertLess(np.max(np.abs(audio[keep, 0])), 1e-4)


if __name__ == "__main__":
    unittest.main()
