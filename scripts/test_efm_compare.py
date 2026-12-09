# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Self-tests of efm_compare.py on a synthetic EFM stream (plan Task 6.1).

The stream comes from a small encoder written here from IEC 60908 §14-17
and ECMA-130 Annex C: C1 codewords solved for their P parity, alternate
bytes delayed by one frame, parity inverted, a subcode section with S0, S1
and a CRC-checked Q block, EFM with merging bits that keep every run in
T3-T11.

    python3 -E -B -m unittest discover -s scripts -p 'test_*.py'
"""

import re
import unittest
from pathlib import Path

import numpy as np

import efm_compare as ec

SPEC = (Path(__file__).resolve().parents[1] / "docs-tech" / "analogue-video-specifications"
        / "docs" / "efm" / "IEC-60908-1999" / "IEC-60908-1999.md")


def gf_inv(a: int) -> int:
    return int(ec.GF_EXP[(255 - ec.GF_LOG[a]) % 255])


def h_p(i: int, j: int) -> int:
    return int(ec.GF_EXP[(i * (31 - j)) % 255])


def c1_parity(data28: np.ndarray) -> np.ndarray:
    """P bytes 28-31 that make H_P·V = 0, by Gaussian elimination over GF(2⁸)."""
    a = [[h_p(i, 28 + k) for k in range(4)] for i in range(4)]
    b = []
    for i in range(4):
        acc = 0
        for j in range(28):
            acc ^= int(ec.gf_mul(h_p(i, j), int(data28[j])))
        b.append(acc)
    for col in range(4):
        piv = next(r for r in range(col, 4) if a[r][col])
        a[col], a[piv] = a[piv], a[col]
        b[col], b[piv] = b[piv], b[col]
        inv = gf_inv(a[col][col])
        a[col] = [int(ec.gf_mul(x, inv)) for x in a[col]]
        b[col] = int(ec.gf_mul(b[col], inv))
        for r in range(4):
            if r != col and a[r][col]:
                f = a[r][col]
                a[r] = [x ^ int(ec.gf_mul(f, y)) for x, y in zip(a[r], a[col])]
                b[r] ^= int(ec.gf_mul(f, b[col]))
    return np.array(b, dtype=np.int64)


def q_block(absolute_frame: int) -> np.ndarray:
    """96 Q bits: mode 1 with a running absolute time, CRC inverted (§17.5)."""
    m, rest = divmod(absolute_frame, 75 * 60)
    s, f = divmod(rest, 75)
    def bcd(x):
        return (x // 10) << 4 | (x % 10)
    q = bytes([0x01, 0x01, 0x01, 0, 0, 0, 0, bcd(m), bcd(s), bcd(f)])
    bits = np.unpackbits(np.frombuffer(q, dtype=np.uint8))
    crc = ec.crc16(bits) ^ 0xFFFF
    return np.concatenate([bits, np.array([(crc >> (15 - k)) & 1 for k in range(16)],
                                          dtype=np.uint8)])


TWO_T11 = "1" + "0" * 10 + "1" + "0" * 10 + "1"


def legal(bits: str) -> bool:
    ones = [k for k, b in enumerate(bits) if b == "1"]
    return all(3 <= b - a <= 11 for a, b in zip(ones, ones[1:]))


def no_false_sync(frame: str, next_sync_at: int | None = None) -> bool:
    """Two T11 runs only where a sync starts (merging bits are chosen so, §13)."""
    k = frame.find(TWO_T11, 1)
    return k < 0 or k == next_sync_at


def encode(sections: int, seed: int = 908, first_section: int = 0) -> np.ndarray:
    """t-values of `sections` subcode sections of a synthetic EFM stream,
    whose Q absolute times start at section `first_section`."""
    rng = np.random.default_rng(seed)
    n = sections * ec.SECTION_FRAMES + 1
    words = np.zeros((n + 1, 32), dtype=np.int64)
    for c in range(n + 1):
        words[c, :28] = rng.integers(0, 256, 28)
        words[c, 28:] = c1_parity(words[c, :28])
    f2 = np.zeros((n, 32), dtype=np.int64)
    for k in range(n):
        f2[k, 1::2] = words[k + 1, 1::2]  # codeword k + 1's odd bytes
        f2[k, 0::2] = words[k, 0::2]  # codeword k's even bytes, a frame later
    f2[:, list(ec.PARITY_BYTES)] ^= 0xFF
    text = []
    for k in range(n):
        slot = k % ec.SECTION_FRAMES
        if slot == 0:
            sub = ec.SUBCODE_SYNC[0]
        elif slot == 1:
            sub = ec.SUBCODE_SYNC[1]
        else:
            q = q_block(first_section + k // ec.SECTION_FRAMES)[slot - 2]
            sub = ec.EFM_CODES[int(q) << 6]
        symbols = [sub] + [ec.EFM_CODES[int(b)] for b in f2[k]]
        frame = ec.SYNC_HEADER
        for code in symbols:
            for merge in ("000", "001", "010", "100"):
                trial = frame + merge + code
                if legal(trial[-40:]) and no_false_sync(trial):
                    frame = trial
                    break
            else:
                raise AssertionError("no merging bits fit")
        # §14: the 34th group of merging bits, before the next frame's sync.
        frame += next(m for m in ("000", "001", "010", "100")
                      if legal((frame + m + ec.SYNC_HEADER)[-60:])
                      and no_false_sync(frame + m + ec.SYNC_HEADER, len(frame) + 3))
        assert len(frame) == ec.FRAME_BITS
        text.append(frame)
    stream = "".join(text) + "1"
    ones = np.array([k for k, b in enumerate(stream) if b == "1"])
    return np.diff(ones).astype(np.uint8)


class TableTest(unittest.TestCase):
    def test_codes_are_unique_and_keep_the_run_lengths(self):
        self.assertEqual(len(set(ec.EFM_CODES)), 256)
        for code in ec.EFM_CODES:
            ones = [k for k, b in enumerate(code) if b == "1"]
            self.assertTrue(all(3 <= b - a <= 11 for a, b in zip(ones, ones[1:])), code)

    @unittest.skipUnless(SPEC.exists(), "the IEC 60908 transcription is not checked out")
    def test_table_equals_iec_60908_figure_7(self):
        text = SPEC.read_text()
        found = {int(m.group(1)): m.group(3) for m in
                 re.finditer(r"(\d+)\s*:\s*([01]{8})\s*\|\s*([01]{14})", text)}
        self.assertEqual([found[n] for n in range(256)], list(ec.EFM_CODES))


class BlerTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.t = encode(3)

    def test_synthetic_stream_has_no_block_errors(self):
        frames = ec.read_frames(self.t)
        self.assertEqual(frames.starts.size, 3 * ec.SECTION_FRAMES + 1)
        r = ec.bler([frames])
        self.assertEqual(r["erroneous"], 0)
        self.assertEqual(r["blocks"], 3 * ec.SECTION_FRAMES)
        self.assertEqual(r["verdict"], "confirmed")

    def test_wrong_byte_with_a_legal_code_fails_one_block(self):
        bits = ec.channel_bits(self.t)
        frames = ec.frame_slots(bits, ec.sync_positions(self.t))
        frames.symbols[40, 5] ^= 0x01  # still a byte: only C1 can see it
        self.assertEqual(int(ec.block_errors(frames).sum()), 1)

    def test_one_t_value_in_a_thousand_raises_bler(self):
        r = ec.bler([ec.read_frames(ec.perturbed(self.t))])
        self.assertGreater(r["bler"], 0.0)

    def test_subcode_q_decodes_and_matches(self):
        q = ec.q_blocks([ec.read_frames(self.t)])
        self.assertEqual(len(q), 3)
        self.assertTrue(all(x is not None for _, x in q))
        self.assertIn("absolute 00:00:02", ec.describe_q(q[2][1]))
        self.assertEqual(ec.compare_subcode(q, q)["verdict"], "confirmed")

    def test_subcode_crc_failure_is_counted(self):
        frames = ec.read_frames(self.t)
        frames.symbols[ec.SECTION_FRAMES + 10, 0] ^= 0x40  # one Q bit
        r = ec.compare_subcode(ec.q_blocks([ec.read_frames(self.t)]), ec.q_blocks([frames]))
        self.assertEqual(r["crc_failed"], 1)
        self.assertEqual(r["verdict"], "refuted")

    def test_long_error_run_is_a_gap_not_blocks(self):
        frames = ec.read_frames(np.concatenate([self.t, encode(3, seed=1)]))
        r = ec.bler([ec.read_frames(self.t), ec.read_frames(encode(3, seed=1))])
        self.assertEqual(r["erroneous"], 0)
        self.assertEqual(r["gaps"][0]["kind"], "stream restarts")
        self.assertGreater(frames.starts.size, 0)


class RestartRunInTest(unittest.TestCase):
    """The run-in after a restart (outliers plan Task 1.4): two stretches,
    the second restarting at section 3, which is longer than the run-in."""

    @classmethod
    def setUpClass(cls):
        cls.first = encode(3)
        cls.second = encode(5, seed=1, first_section=3)

    def frames(self):
        return [ec.read_frames(self.first), ec.read_frames(self.second)]

    def test_run_in_covers_the_sections_starting_in_its_frames(self):
        run_in = ec.run_in_q(self.frames())
        # Sections 3, 4 and 5 start at slots 0, 98 and 196 < 246.
        self.assertEqual(len(run_in), 3)

    def test_crc_failure_in_the_run_in_is_not_scored(self):
        truth = self.frames()
        decoded = self.frames()
        decoded[1].symbols[10, 0] ^= 0x40  # one Q bit of section 3
        run_in = ec.run_in_q(truth)
        r = ec.compare_subcode(ec.q_blocks(truth), ec.q_blocks(decoded), run_in)
        self.assertEqual((r["crc_failed"], r["run_in_crc_failed"], r["run_in_sections"]),
                         (0, 1, 3))
        self.assertEqual(r["verdict"], "confirmed")
        self.assertEqual(
            ec.compare_subcode(ec.q_blocks(truth), ec.q_blocks(decoded))["verdict"], "refuted")

    def test_crc_failure_after_the_run_in_is_scored(self):
        truth = self.frames()
        decoded = self.frames()
        decoded[1].symbols[3 * ec.SECTION_FRAMES + 10, 0] ^= 0x40  # section 6
        r = ec.compare_subcode(ec.q_blocks(truth), ec.q_blocks(decoded), ec.run_in_q(truth))
        self.assertEqual(r["crc_failed"], 1)
        self.assertEqual(r["verdict"], "refuted")

    def test_block_errors_in_the_run_in_are_counted_apart(self):
        frames = self.frames()
        frames[1].symbols[40, 5] ^= 0x01
        r = ec.bler(frames, run_in=True)
        self.assertEqual((r["erroneous"], r["run_in_erroneous"]), (0, 1))
        self.assertEqual(r["run_in_blocks"], ec.RESTART_RUN_IN_FRAMES)
        frames[1].symbols[300, 5] ^= 0x01
        self.assertEqual(ec.bler(frames, run_in=True)["erroneous"], 1)
        self.assertEqual(ec.bler(frames)["erroneous"], 2)

    def test_a_decoded_restart_after_lost_sync_starts_a_run_in(self):
        # As a decode shows a data gap: one stretch, its segment ending at
        # the gap.
        frames = ec.read_frames(self.first)
        mask = ec.run_in_slots(frames, after_restart=False)
        self.assertFalse(mask.any())
        frames.segment_end[100] = True
        mask = ec.run_in_slots(frames, after_restart=False)
        self.assertTrue(mask[101:101 + ec.RESTART_RUN_IN_FRAMES].all())
        self.assertFalse(mask[:101].any())

    def test_pal_run_in_is_one_pal_frame(self):
        # 172 872 channel bits per PAL frame, 588 per EFM frame: 294 frames.
        self.assertEqual(ec.run_in_frames("PAL"), 172_872 // 588)
        self.assertEqual(ec.run_in_frames("NTSC"), ec.RESTART_RUN_IN_FRAMES)
        frames = self.frames()
        frames[1].symbols[260, 5] ^= 0x01  # past NTSC's 246, inside PAL's 294
        ntsc = ec.bler(frames, run_in=True, run_in_frames=ec.run_in_frames("NTSC"))
        pal = ec.bler(frames, run_in=True, run_in_frames=ec.run_in_frames("PAL"))
        self.assertEqual((ntsc["erroneous"], ntsc["run_in_erroneous"]), (1, 0))
        self.assertEqual((pal["erroneous"], pal["run_in_erroneous"]), (0, 1))
        self.assertEqual(pal["run_in_blocks"], ec.RESTART_RUN_IN_FRAMES_PAL)


class StopRunOutTest(unittest.TestCase):
    """The run-out before a stop: a decode's slots past the stream's last
    frame, as a decode shows the start of a data gap."""

    @classmethod
    def setUpClass(cls):
        cls.t = encode(3)

    def test_errors_reaching_a_segment_end_are_counted_apart(self):
        frames = ec.read_frames(self.t)
        frames.segment_end[200] = True
        frames.starts[197:200] = -1  # the decode's slots run on as missing frames
        # Each block spans two slots: three missing slots spoil four blocks.
        self.assertEqual(ec.bler([frames])["erroneous"], 4)
        r = ec.bler([frames], run_in=True)
        self.assertEqual((r["erroneous"], r["run_out_erroneous"]), (0, 4))

    def test_an_error_before_a_good_block_is_scored(self):
        frames = ec.read_frames(self.t)
        frames.segment_end[200] = True
        frames.symbols[150, 5] ^= 0x01
        r = ec.bler([frames], run_in=True)
        self.assertEqual((r["erroneous"], r["run_out_erroneous"]), (1, 0))


class InterleaveRunOutTest(unittest.TestCase):
    """D7: the sectors a stop of the stream leaves short are listed."""

    def test_reach_is_ecma_130_annex_c_delays(self):
        self.assertEqual(ec.INTERLEAVE_REACH_FRAMES, 111)

    def test_sections_ending_within_the_reach_of_the_stop(self):
        # Four sections from address 300, and one frame after them: 303 ends
        # 1 frame before the stop, 302 99 frames, 301 197 frames.
        t = encode(4, first_section=300)
        efm = ec.EfmFile(t, np.zeros_like(t), [])
        self.assertEqual(ec.run_out_sectors(efm), {302, 303})

    def test_run_out_sectors_are_listed_not_scored(self):
        image = b"".join(bytes([k]) * ec.SECTOR_USER_BYTES for k in range(3))
        truth = {10: image[:2048], 11: image[2048:4096], 12: image[4096:]}
        decoded = {10: truth[10], 11: truth[11]}
        r = ec.compare_sectors(image, 10, truth, decoded, run_out={12})
        self.assertEqual((r["identical"], r["scored"], r["run_out"], r["verdict"]),
                         (2, 2, "12", "confirmed"))
        self.assertEqual(ec.compare_sectors(image, 10, truth, decoded)["verdict"], "refuted")


class AlignmentTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.t = encode(3)

    def test_truth_against_itself(self):
        r = ec.align_t_values(self.t, self.t)
        self.assertEqual(r["error_rate"], 0.0)
        self.assertEqual(r["scored_runs"], self.t.size)

    def test_slip_costs_one_edit_each(self):
        d = np.delete(self.t, 15_000)
        d = np.insert(d, 25_000, 5)
        d[30_000] = 3 if d[30_000] != 3 else 4
        r = ec.align_t_values(self.t, d)
        self.assertEqual((r["substitutions"], r["insertions"], r["deletions"]), (1, 1, 1))

    def test_settling_runs_are_not_scored(self):
        d = np.concatenate([np.full(5000, 7, dtype=np.uint8), self.t[2000:]])
        r = ec.align_t_values(self.t, d)
        self.assertEqual(r["first_truth_run"], 2000)
        self.assertGreaterEqual(r["settling_runs"], 5000)
        self.assertEqual(r["error_rate"], 0.0)


class DecodeOrcComparisonTest(unittest.TestCase):
    def test_sectors_by_address(self):
        image = b"".join(bytes([k]) * ec.SECTOR_USER_BYTES for k in range(4))
        truth = {10: image[:2048], 11: image[2048:4096], 13: image[6144:]}
        decoded = dict(truth)
        r = ec.compare_sectors(image, 10, truth, decoded)
        # 13 follows the gap at 12, so it is the run-in, not scored.
        self.assertEqual((r["identical"], r["truth_unrecovered"], r["run_in"], r["verdict"]),
                         (2, "12", "13", "confirmed"))
        del decoded[13]
        self.assertEqual(ec.compare_sectors(image, 10, truth, decoded)["verdict"], "confirmed")
        decoded[11] = bytes(2048)
        self.assertEqual(ec.compare_sectors(image, 10, truth, decoded)["verdict"], "refuted")

    def test_pcm_identical_and_different(self):
        a = np.arange(200, dtype=np.int16).reshape(-1, 2)
        self.assertEqual(ec.compare_pcm(a, a)["verdict"], "confirmed")
        b = a.copy()
        b[50, 1] += 1
        r = ec.compare_pcm(a, b)
        self.assertEqual((r["differing"], r["first_difference"]), (1, 50))

    def test_project_names_both_stages(self):
        text = ec.orc_project(Path("/x/disc.cvbs"), Path("/x/out.wav"), "audio")
        self.assertIn("stage: NTSC_CVBS_Source", text)
        self.assertIn("stage: EFMSink", text)
        self.assertIn("value: audio", text)

    def test_pal_project_names_the_pal_source(self):
        text = ec.orc_project(Path("/x/disc.cvbs"), Path("/x/out.wav"), "audio", "PAL")
        self.assertIn("video_format: PAL", text)
        self.assertIn("stage: PAL_CVBS_Source", text)
        self.assertNotIn("NTSC", text)


if __name__ == "__main__":
    unittest.main()
