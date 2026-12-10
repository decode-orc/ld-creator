# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Self-tests of the round-trip runner's A/B, sweep and audio run tables.

    python3 -E -B -m unittest discover -s scripts -p 'test_*.py'
"""

import math
import unittest

import round_trip as rt


def _scalar(text: str):
    text = text.strip()
    if text.startswith("[") and text.endswith("]"):
        return [_scalar(x) for x in text[1:-1].split(",")]
    if text.startswith('"') and text.endswith('"'):
        return text[1:-1]
    for kind in (int, float):
        try:
            return kind(text)
        except ValueError:
            pass
    return text


def read_blocks(path) -> dict:
    """The stage blocks of a committed round-trip project.

    Enough YAML for these projects: nested blocks of scalar keys, in block
    style, with comments. The project and output blocks are left out.
    """
    root = {}
    stack = [(-1, root)]  # (indent, mapping)
    for line in path.read_text().splitlines():
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        indent = len(line) - len(line.lstrip())
        key, _, value = line.strip().partition(":")
        while stack[-1][0] >= indent:
            stack.pop()
        parent = stack[-1][1]
        if value.strip():
            parent[key] = _scalar(value)
        else:
            parent[key] = {}
            stack.append((indent, parent[key]))
    root.pop("project", None)
    root.pop("output", None)
    return root


def expected_blocks(v: rt.Variant, setup: rt.Setup) -> dict:
    project = rt.variant_project(v, "unused.ddd.flac", setup)
    project.pop("project")
    project.pop("output")
    return project


class CommittedVariants(unittest.TestCase):
    def check(self, setup):
        for name, v in setup.variants.items():
            path = rt.PROJECTS / f"{setup.prefix}_round_trip_{name}.yaml"
            with self.subTest(setup=setup.name, variant=name):
                self.assertTrue(path.exists())
                # Each project is its baseline plus the effect's keys alone.
                self.assertEqual(read_blocks(path), expected_blocks(v, setup))

    def test_ntsc(self):
        self.check(rt.NTSC)

    def test_pal(self):
        self.check(rt.PAL)

    def test_baselines(self):
        for setup in (rt.NTSC, rt.PAL):
            for name in rt.CUTTERS:
                if setup is rt.NTSC and name == "cav_outer":
                    # NTSC's sweep points start at 144.83 mm, 3.3 µm inside
                    # the committed baseline; their recorded results use it.
                    continue
                with self.subTest(setup=setup.name, baseline=name):
                    path = rt.PROJECTS / f"{setup.prefix}_round_trip_{name}.yaml"
                    self.assertEqual(read_blocks(path), rt.baseline_project(name, setup.cutters))

    def test_pal_references_resolve(self):
        sweeps = {v.name for v in rt.PAL.sweeps}
        for v in (*rt.PAL.variants.values(), *rt.PAL.sweeps):
            with self.subTest(run=v.name):
                self.assertIn(v.baseline, rt.PAL.baselines)
                if v.reference:
                    self.assertIn(v.reference, {*rt.PAL.variants, *sweeps})


class TimeBaseDetection(unittest.TestCase):
    RESOLVED = ("disc_replicator:\n  seed: 0\n"
                "playback_mechanics:\n  eccentricity_um: 0\n  time_base:\n    sinusoid:\n"
                "      us_pp: 0\n      hz: 30\n      phase_deg: 0\n    wander:\n"
                "      ns_rms: 0\n      low_hz: 0.5\n      high_hz: 30\n      slope: 2\n"
                "      seed: 0\n    speed_offset_ppm: 0\n    speed_drift_ppm_per_s: 0\n"
                "optical_readout:\n  numerical_aperture: 0.4\n")

    def test_the_ideal_player_has_none(self):
        self.assertFalse(rt.has_time_base_error(self.RESOLVED))

    def test_each_component_counts(self):
        for old, new in (("eccentricity_um: 0", "eccentricity_um: 40"),
                         ("      us_pp: 0", "      us_pp: 9.9"),
                         ("ns_rms: 0", "ns_rms: 85"),
                         ("speed_offset_ppm: 0", "speed_offset_ppm: -3.8")):
            self.assertTrue(rt.has_time_base_error(self.RESOLVED.replace(old, new)), new)
        harmonic = self.RESOLVED.replace(
            "    wander:", "    rotation_harmonics:\n      - order: 2\n        us_pp: 0.25\n"
            "        us_pp_per_mm: 0\n        phase_deg: 0\n    wander:")
        self.assertTrue(rt.has_time_base_error(harmonic))

    def test_other_blocks_do_not_count(self):
        self.assertFalse(rt.has_time_base_error(self.RESOLVED + "other:\n  us_pp: 3\n"))


class TimeBaseProfiles(unittest.TestCase):
    def test_cav_order_one_is_the_speed_error(self):
        # δ at the rotation rate gives δ/(π·f_rot) p-p (S10 note).
        block = rt.time_base_profile("v4300d", rt.CUTTERS["cav_inner"], 30000 / 1001)
        first = block["playback_mechanics"]["time_base"]["rotation_harmonics"][0]
        self.assertEqual(first["order"], 1)
        self.assertAlmostEqual(first["us_pp"], 3.60e-4 / (math.pi * 30000 / 1001) * 1e6, 3)
        self.assertNotIn("us_pp_per_mm", first)
        self.assertNotIn("eccentricity_um", block["playback_mechanics"])

    def test_clv_order_one_is_linear_through_the_centre(self):
        cutter = rt.CUTTERS["clv"]
        first = rt.time_base_profile("v4300d", cutter, 30000 / 1001)[
            "playback_mechanics"]["time_base"]["rotation_harmonics"][0]
        # 2δr/v at r = 55 mm, and its slope 2δ/v per mm: zero at r = 0.
        self.assertAlmostEqual(first["us_pp"], first["us_pp_per_mm"] * 55, 3)
        self.assertAlmostEqual(first["us_pp"], 2 * 3.60e-4 * 55e-3 / 10.1 * 1e6, 3)

    def test_points(self):
        for setup, count in ((rt.NTSC, 10), (rt.PAL, 5)):
            points = [v for v in setup.sweeps if v.name.startswith("sweep_time_base_profile_")]
            with self.subTest(setup=setup.name):
                self.assertEqual(len(points), count)
                for v in points:
                    self.assertIn("time_base", v.blocks["playback_mechanics"])
                    if v.name != "sweep_time_base_profile_dropouts":
                        self.assertFalse(v.reference)

    def test_dropout_run_is_judged_against_its_profile_alone(self):
        # The A/B and DO4 measure the dropouts, not the time-base error.
        for setup in (rt.NTSC, rt.PAL):
            sweeps = {v.name: v for v in setup.sweeps}
            run = sweeps["sweep_time_base_profile_dropouts"]
            with self.subTest(setup=setup.name):
                reference = sweeps[run.reference]
                self.assertEqual(reference.baseline, run.baseline)
                without_defects = {k: v for k, v in run.blocks.items() if k != "disc_replicator"}
                self.assertEqual(reference.blocks, without_defects)


class PalSweeps(unittest.TestCase):
    def test_names_unique(self):
        names = [v.name for v in rt.PAL.sweeps]
        self.assertEqual(len(names), len(set(names)))

    def test_no_ntsc_title(self):
        for v in (*rt.PAL.variants.values(), *rt.PAL.sweeps):
            with self.subTest(run=v.name):
                self.assertNotIn("10.1 m/s", v.title)
                self.assertNotIn("§9.1.7", v.title)

    def test_delay_edges(self):
        # IEC 60856 §9.1.6, Figure 11: +5/−25 ns at 2 MHz to −150/−250 ns
        # at 4.8 MHz (S3 note, PAL).
        self.assertEqual(rt.PAL_DELAY_EARLY[1], [2.0, 5])
        self.assertEqual(rt.PAL_DELAY_LATE[1], [2.0, -25])
        self.assertEqual(rt.PAL_DELAY_EARLY[-1], [4.8, -150])
        self.assertEqual(rt.PAL_DELAY_LATE[-1], [4.8, -250])

    def test_ntsc_sweeps_unchanged_by_pal(self):
        # The PAL tables are built beside NTSC's, never from a changed copy.
        self.assertTrue(any(v.name == "sweep_time_base_30hz" for v in rt.NTSC.sweeps))
        self.assertFalse(any(v.name == "sweep_time_base_30hz" for v in rt.PAL.sweeps))
        self.assertEqual(rt.NTSC.variants["cav_inner_eccentric"].blocks,
                         {"playback_mechanics": {"eccentricity_um": 51.7}})


class PalAudioRuns(unittest.TestCase):
    def test_analogue_or_efm(self):
        # IEC 60856 Amendment 2 §13.4: never both on one PAL disc.
        for run in rt.PAL_AUDIO_RUNS.values():
            with self.subTest(run=run.name):
                self.assertFalse(run.analogue and run.efm)

    def test_references(self):
        for run in rt.PAL_AUDIO_RUNS.values():
            if not run.group:
                continue
            with self.subTest(run=run.name):
                ref = rt.PAL_AUDIO_RUNS[run.reference]
                self.assertEqual((ref.programme, ref.analogue, ref.efm),
                                 (run.programme, run.analogue, run.efm))

    def test_groups(self):
        groups = {}
        for run in rt.PAL_AUDIO_RUNS.values():
            groups.setdefault(run.group, []).append(run)
        self.assertEqual(len(groups["impairment"]), 2 * len(rt.PAL_IMPAIRMENTS))
        self.assertEqual(len(groups["tolerance"]),
                         sum(len(edges) for _, _, edges, _ in rt.PAL_TOLERANCES))

    def test_cx_pairs(self):
        # The CX programme as NTSC's: A2 on against A2 off on the same disc,
        # analogue audio alone, the same geometries and the same project.
        cx = {n: r for n, r in rt.PAL_AUDIO_RUNS.items() if r.programme == "cx"}
        self.assertEqual(sorted(cx), sorted(n for n, r in rt.AUDIO_RUNS.items()
                                            if r.programme == "cx"))
        for name, run in cx.items():
            with self.subTest(run=name):
                self.assertTrue(run.analogue)
                self.assertFalse(run.efm)
                if run.compressor:
                    off = cx[run.reference]
                    self.assertFalse(off.compressor)
                    self.assertEqual(off.geometry, run.geometry)
                project = rt.audio_run_project(run, "x.ddd.flac", rt.PAL)
                self.assertEqual(project["audio_compressor"], {"enabled": run.compressor})
                self.assertEqual(project["input"]["video_path"], "{output}/cx_round_trip.cvbs")
                self.assertEqual(project["diagnostics"]["taps"][0]["frame_count"],
                                 rt.PAL_PROGRAMME_FRAMES["cx"])

    def test_cx_programme_is_the_analogue_programme(self):
        # Same sections and frames as the analogue disc; only the status code
        # and the audio levels differ.
        def sections(name):
            text = rt.PAL_VIDEOSYNTH_PROJECTS[name].read_text()
            return [(line.strip()) for line in text.splitlines()
                    if line.strip().startswith(("- name:", "duration_frames:"))]
        self.assertEqual(sections("cx"), sections("analogue"))
        cx = rt.PAL_VIDEOSYNTH_PROJECTS["cx"].read_text()
        self.assertIn('programme_status: "0x8DC000"', cx)
        self.assertNotIn('programme_status: "0x8BA000"', cx)


if __name__ == "__main__":
    unittest.main()


class Dropouts(unittest.TestCase):
    """HLD open-points plan Task 3.2."""

    def test_committed_pairs_differ_only_in_the_defects(self):
        for setup in (rt.NTSC, rt.PAL):
            with self.subTest(setup=setup.name):
                path = rt.PROJECTS / f"{setup.prefix}_round_trip_cav_inner_dropouts.yaml"
                blocks = read_blocks(path)
                baseline = read_blocks(rt.PROJECTS / f"{setup.prefix}_round_trip_cav_inner.yaml")
                self.assertEqual(set(blocks) - set(baseline), {"disc_replicator"})
                self.assertEqual(list(blocks["disc_replicator"]), ["defects"])
                blocks.pop("disc_replicator")
                self.assertEqual(blocks, baseline)

    def test_sweeps_carry_only_defects(self):
        for setup in (rt.NTSC, rt.PAL):
            points = [v for v in setup.sweeps if v.name.startswith("sweep_dropouts_")]
            self.assertEqual(len(points), 17)
            for v in points:
                with self.subTest(setup=setup.name, point=v.name):
                    self.assertEqual(list(v.blocks), ["disc_replicator"])
                    self.assertEqual(list(v.blocks["disc_replicator"]), ["defects"])
                    self.assertFalse(v.reference)
                    for key in v.allow:
                        self.assertTrue(key.startswith("disc_replicator.defects."))

    def test_size_points_within_the_bound(self):
        # §12.2.1: 100 µs at the run's slowest speed, without the allowance.
        for setup in (rt.NTSC, rt.PAL):
            v_min = rt.slowest_speed_m_s(setup.cutters["cav_inner"], setup)
            for size, _ in rt.DROPOUT_SIZES_UM[setup.name]:
                with self.subTest(setup=setup.name, size=size):
                    self.assertLess(size * 1.05e-6 / v_min, 100e-6)
            # The largest point is near the bound.
            self.assertGreater(size * 1.05e-6 / v_min, 90e-6)

    def test_ntsc_dropout_sweeps_not_copied_to_pal(self):
        titles = {v.name: v.title for v in rt.PAL.sweeps}
        self.assertIn("8.4 m/s", titles["sweep_dropouts_clv"])
        self.assertIn("sweep_dropouts_size_800", titles)
        self.assertNotIn("sweep_dropouts_size_950", titles)

    def test_audio_runs(self):
        for setup, discs in ((rt.NTSC, ("audio_efm",)), (rt.PAL, ("analogue", "efm_audio"))):
            runs = {n: r for n, r in setup.audio_runs.items() if r.group == "dropouts"}
            self.assertEqual(len(runs), 4 * len(discs))
            for name, run in runs.items():
                with self.subTest(setup=setup.name, run=name):
                    reference = setup.audio_runs[run.reference]
                    self.assertEqual((reference.geometry, reference.programme, reference.analogue,
                                      reference.efm, reference.blocks),
                                     (run.geometry, run.programme, run.analogue, run.efm, {}))
                    self.assertEqual(list(run.blocks), ["disc_replicator"])

    def test_tolerance(self):
        cutter = rt.CUTTERS["cav_inner"]
        v = rt.slowest_speed_m_s(cutter, rt.NTSC)
        self.assertAlmostEqual(v, 2 * 3.141592653589793 * 0.055 * 30000 / 1001)
        spots = rt.dropout_tolerance_s({}, cutter, rt.NTSC, [-20.0, 5.0])
        self.assertAlmostEqual(spots, 0.5e-6 + rt.SPOT_EDGE_M / v + 20e-9)
        defocused = rt.dropout_tolerance_s(
            {"disc_replicator": {"defects": {"defocused": {"density_per_cm2": 1,
                                                           "distance_mm": [0.2, 0.3]}}}},
            cutter, rt.NTSC, [])
        self.assertAlmostEqual(defocused, 0.5e-6 + 1.374 * 0.271812 * 0.3e-3 / v)

    def test_carrier_lost(self):
        def blocks(**classes):
            return {"disc_replicator": {"defects": classes}}
        self.assertFalse(rt.carrier_lost(blocks(spots={"density_per_cm2": 10})))
        self.assertTrue(rt.carrier_lost(blocks(spots={"density_per_cm2": 100,
                                                      "modulation_share": 1})))
        self.assertTrue(rt.carrier_lost(blocks(spots={"depth": [1.0, 1.0]})))
        # Scratches at their default depth leave part of the carrier.
        self.assertFalse(rt.carrier_lost(blocks(spots={"modulation_share": 1},
                                                scratches={"count_per_side": 5})))
        self.assertFalse(rt.carrier_lost(blocks(spots={"density_per_cm2": 0})))
        names = {v.name for v in rt.NTSC.sweeps if rt.carrier_lost(v.blocks)}
        self.assertEqual(names, {"sweep_dropouts_modulation", "sweep_dropouts_depth_1"})


class AbCompare(unittest.TestCase):
    BASE = {"metrics": [{"key": "L1", "unit": "IRE", "threshold": 1.0}],
            "values": {"L1": [("a", 0.0), ("b", 0.0)]}}

    def test_an_unmeasured_compared_frame_refutes(self):
        variant = {"values": {"L1": [("a", 0.5)]}, "unmeasured": [("b", "IndexError: flat")]}
        rows = rt.ab_compare(self.BASE, variant)
        self.assertEqual({r["key"]: r["verdict"] for r in rows},
                         {"L1": "confirmed", "unmeasured": "refuted"})
        # Outside the compared frames, it is not judged.
        rows = rt.ab_compare(self.BASE, variant, {"a"})
        self.assertEqual([r["key"] for r in rows], ["L1"])

    def test_with_every_frame_touched_the_verdict_is_do2_and_do4(self):
        variant = {"values": {"L1": [("a", 5.0), ("b", 5.0)]}}
        rows = rt.ab_compare(self.BASE, variant, set())
        self.assertFalse(any(r["count"] for r in rows))
        scores = {"do2": "reported", "control": {"verdict": "confirmed"}}
        self.assertEqual(rt.dropout_verdict(rows, scores), "confirmed")
        scores["control"]["verdict"] = "refuted"
        self.assertEqual(rt.dropout_verdict(rows, scores), "refuted")
