# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Self-tests of audio_compare.py on synthetic WAV content (plan Task 6.1).

    python3 -E -B -m unittest discover -s scripts -p 'test_*.py'
"""

import math
import unittest

import numpy as np

import audio_compare as ac
import audio_efm_test_media as media

RATE = ac.AUDIO_RATE_HZ


def synthetic_truth(standard: str = "NTSC") -> np.ndarray:
    """The project's sections: tones, a linear sweep and the multitone."""
    x = np.zeros((ac.wav_index_of_frame(330, standard), 2))

    def span(name):
        a, b = ac.SECTIONS[name]
        return ac.wav_index_of_frame(a, standard), ac.wav_index_of_frame(b, standard)

    tone = 10 ** (-10 / 20)
    for name, c in (("ToneI", 0), ("ToneII", 1)):
        a, b = span(name)
        x[a:b, c] = tone * np.sin(2 * np.pi * ac.TONE_HZ * np.arange(b - a) / RATE)
    a, b = span("Sweep")
    t = np.arange(b - a) / RATE
    duration = (b - a) / RATE
    sweep = np.sin(2 * np.pi * (20 * t + (20_000 - 20) * t ** 2 / (2 * duration)))
    x[a:b] = 0.1 * sweep[:, None]
    a, b = span("Multitone")
    channels = media.multitone_channels()
    for c in (0, 1):
        x[a:b, c] = np.resize(channels[c][0], b - a)
    return x


def low_pass(x: np.ndarray, corner_hz: float) -> np.ndarray:
    f = np.fft.rfftfreq(x.shape[0], 1 / RATE)
    return np.fft.irfft(np.fft.rfft(x, axis=0) / (1 + 1j * f / corner_hz)[:, None],
                        x.shape[0], axis=0)


class AudioCompareTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.truth = synthetic_truth()

    def test_truth_against_itself_and_at_plus_half_db(self):
        check = ac.self_check(self.truth)
        self.assertEqual(check["truth_vs_truth"], "confirmed")
        self.assertEqual(check["plus_half_db"], "refuted")

    def test_ld_decode_scale_sign_and_delay_are_recovered(self):
        offset = ac.wav_index_of_frame(2)
        decoded = -ac.fft_shift(self.truth, 0.37)[offset:] * 10 ** (ac.LD_DECODE_GAIN_DB / 20)
        r = ac.compare(self.truth, decoded, frame_offset=2)
        self.assertEqual(r["verdict"], "confirmed")
        self.assertTrue(all(abs(x["db"]) < 1e-3 for x in r["level"]))
        self.assertEqual(r["polarity"], "negative")
        self.assertAlmostEqual(r["delay"]["delay_beyond_frame_us"], 0.37 / RATE * 1e6, places=2)

    def test_lost_treble_refutes_the_response(self):
        decoded = low_pass(self.truth, 8000.0)  # -1.9 dB at 10 kHz, -3.6 at 15 kHz
        r = ac.compare(self.truth, decoded, gain_db=0.0, polarity="positive")
        self.assertEqual(r["verdicts"]["AU2"], "refuted")
        at_15k = next(x["db"] for x in r["response"] if x["hz"] == 15000 and x["channel"] == "I")
        self.assertAlmostEqual(at_15k, -10 * math.log10(1 + (15 / 8) ** 2), delta=0.1)

    def test_crosstalk_is_measured(self):
        decoded = self.truth.copy()
        decoded[:, 1] += 1e-3 * self.truth[:, 0]
        r = ac.compare(self.truth, decoded, gain_db=0.0, polarity="positive")
        from_i = next(x["db"] for x in r["crosstalk"] if x["from"] == "I")
        self.assertAlmostEqual(from_i, -60.0, delta=0.1)


class PalAudioCompareTest(unittest.TestCase):
    """The PAL programme: 1920 samples a frame (CVBS spec, audio data)."""

    @classmethod
    def setUpClass(cls):
        cls.truth = synthetic_truth("PAL")

    def test_pal_frames_are_1920_samples(self):
        self.assertEqual(ac.wav_index_of_frame(25, "PAL"), RATE)
        self.assertEqual(ac.wav_index_of_frame(30, "NTSC"), 48_048)

    def test_pal_truth_against_itself_and_at_plus_half_db(self):
        check = ac.self_check(self.truth, standard="PAL")
        self.assertEqual(check["truth_vs_truth"], "confirmed")
        self.assertEqual(check["plus_half_db"], "refuted")

    def test_pal_frame_offset_and_delay_are_recovered(self):
        offset = ac.wav_index_of_frame(2, "PAL")
        decoded = ac.fft_shift(self.truth, 0.37)[offset:] * 10 ** (ac.LD_DECODE_GAIN_DB / 20)
        r = ac.compare(self.truth, decoded, frame_offset=2, standard="PAL")
        self.assertEqual(r["verdict"], "confirmed")
        self.assertTrue(all(abs(x["db"]) < 1e-3 for x in r["level"]))
        self.assertAlmostEqual(r["delay"]["delay_beyond_frame_us"], 0.37 / RATE * 1e6, places=2)


if __name__ == "__main__":
    unittest.main()
