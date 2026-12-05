# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Self-tests of the reference IEC 60857 and IEC 60856 demodulator on synthetic FM.

    python3 -E -B -m unittest discover -s scripts -p 'test_*.py'
"""

import math
import unittest

import numpy as np

import reference_demod as rd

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
