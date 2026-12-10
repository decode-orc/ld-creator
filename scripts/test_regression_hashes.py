# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Simon Inns
"""Unit tests for regression_hashes.py: which projects belong to each
standard, the input each reads, and the tap run's project text. Nothing is
run; the projects are small YAML files in a temporary directory, and the
committed projects are only classified."""

from __future__ import annotations

import tempfile
import unittest
from pathlib import Path

import regression_hashes as rh


def videosynth(standard: str, video: str) -> str:
    return (f"cvbs_presets:\n  video_standard_preset: {standard}\n"
            f"output:\n  video_path: \"{{output}}/{video}.cvbs\"\n")


def creator(video: str, rf: str) -> str:
    return (f"input:\n  video_path: \"{{output}}/{video}.cvbs\"\n"
            f"output:\n  rf_path: \"{{output}}/{rf}.s16\"\n")


class Classification(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        root = Path(self.tmp.name)
        files = {
            "ntsc_bars_videosynth.yaml": videosynth("NTSC", "ntsc_bars"),
            "ntsc_round_trip_videosynth.yaml": videosynth("NTSC", "round_trip"),
            "pal_round_trip_videosynth.yaml": videosynth("PAL", "round_trip"),
            "pal_bars_videosynth.yaml": videosynth("PAL", "pal_bars"),
            "pal_only_videosynth.yaml": videosynth("PAL", "shared_name_pal_only"),
            "ntsc_disc.yaml": creator("ntsc_bars", "ntsc_disc"),
            "ntsc_round_trip.yaml": creator("round_trip", "ntsc_rt"),
            "pal_round_trip.yaml": creator("round_trip", "pal_rt"),
            "pal_bars_disc.yaml": creator("pal_bars", "pal_bars_disc"),
            "only_pal_input.yaml": creator("shared_name_pal_only", "x"),
            "ideal-pal-cav.yaml": creator("pal_cav", "ideal_pal_cav"),
        }
        for name, text in files.items():
            (root / name).write_text(text)
        self.dirs = [root]

    def tearDown(self):
        self.tmp.cleanup()

    def names(self, standard):
        programmes, projects = rh.find_projects(standard, self.dirs)
        return set(programmes), {p.name for p in projects}

    def test_ntsc(self):
        programmes, projects = self.names("ntsc")
        self.assertEqual(programmes, {"ntsc_bars", "round_trip"})
        self.assertEqual(projects, {"ntsc_disc.yaml", "ntsc_round_trip.yaml"})

    def test_pal(self):
        programmes, projects = self.names("pal")
        self.assertEqual(programmes, {"round_trip", "pal_bars", "shared_name_pal_only"})
        self.assertEqual(projects, {"pal_round_trip.yaml", "pal_bars_disc.yaml",
                                    "only_pal_input.yaml", "ideal-pal-cav.yaml"})

    def test_aliases_name_a_programme_of_their_standard(self):
        for standard in rh.STANDARDS:
            programmes, _ = rh.find_projects(standard)
            for stem, source in rh.INPUT_ALIASES[standard].items():
                self.assertIn(source, programmes, f"{standard}: {stem} -> {source}")


class CommittedProjects(unittest.TestCase):
    def test_every_project_has_one_standard_and_an_input(self):
        seen = {}
        for standard in rh.STANDARDS:
            programmes, projects = rh.find_projects(standard)
            self.assertTrue(projects, standard)
            for path in projects:
                self.assertNotIn(path, seen, f"{path} is {seen.get(path)} and {standard}")
                seen[path] = standard
                stem = rh.input_stem(path.read_text())
                self.assertIsNotNone(stem, path)
                source = rh.INPUT_ALIASES[standard].get(stem, stem)
                self.assertIn(source, programmes, f"{path}: no {standard} programme writes {stem}")

    def test_pal_projects_are_named_for_pal(self):
        _, projects = rh.find_projects("pal")
        for path in projects:
            self.assertTrue(path.name.startswith("pal_") or "pal" in path.stem, path)
        _, projects = rh.find_projects("ntsc")
        for path in projects:
            self.assertFalse(path.name.startswith("pal_"), path)


class TapProject(unittest.TestCase):
    def test_two_frames_and_one_tap_per_stage(self):
        text = creator("round_trip", "pal_rt") + "diagnostics:\n  taps: []\n"
        tapped = rh.tap_project(text, "pal_rt", ["disc_cutter", "rf_capture"])
        self.assertIn(f"frame_count: {rh.TAP_RUN_FRAMES}", tapped)
        self.assertIn('rf_path: "{output}/taps/pal_rt/rf.ddd.flac"', tapped)
        self.assertEqual(tapped.count("diagnostics:"), 1)
        self.assertEqual(tapped.count(f"first_frame: {rh.TAP_FRAME}"), 2)

    def test_resolved_project_named_beside_either_rf_format(self):
        for rf in ("a/disc.ddd.flac", "a/disc.s16"):
            self.assertEqual(rh.resolved_path(Path(rf)), Path("a/disc.resolved.yaml"))

    def test_rf_file_hash_dropped_and_samples_hash_kept(self):
        text = ('  ld_creator_version: "abc"\n  rf_sha256: "11"\n'
                '  rf_samples_sha256: "22"\n')
        self.assertEqual(rh.normalised(text), '  rf_samples_sha256: "22"\n')

    def test_work_root_normalised_for_both_standards(self):
        for standard in rh.STANDARDS:
            text = f'path: "/x/build/{standard}_hashes/inputs/a.cvbs"\n'
            self.assertEqual(rh.normalised(text), 'path: "{work}/inputs/a.cvbs"\n')


class ShortRun(unittest.TestCase):
    def test_limited_to_the_short_run(self):
        short = rh.short_project(creator("round_trip", "rt"))
        self.assertIn(f"  frame_count: {rh.SHORT_RUN_FRAMES}\n", short)
        self.assertEqual(short.count("frame_count"), 1)

    def test_an_already_short_project_runs_as_committed(self):
        text = creator("round_trip", "rt").replace(
            "input:\n", "input:\n  frame_count: 3\n", 1)
        self.assertIsNone(rh.short_project(text))

    def test_full_length_projects_are_committed_projects_of_their_standard(self):
        for standard in rh.STANDARDS:
            _, projects = rh.find_projects(standard)
            stems = {p.stem for p in projects}
            self.assertLessEqual(rh.FULL_LENGTH_PROJECTS[standard], stems, standard)


class InputReuse(unittest.TestCase):
    """An input is made once per videosynth version; `run` is replaced, so
    nothing is run and the stand-in writes the input itself."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        project = self.root / "pal_bars_videosynth.yaml"
        project.write_text(videosynth("PAL", "pal_bars"))
        self.projects = {"pal_bars": project}
        self.runs = []
        self.saved_run = rh.run

        def fake_run(command, log):
            self.runs.append(command)
            out = Path(command[command.index("--output-root") + 1])
            (out / "pal_bars.cvbs").write_text(f"made {len(self.runs)}")

        rh.run = fake_run

    def tearDown(self):
        rh.run = self.saved_run
        self.tmp.cleanup()

    def prepare(self, version):
        return rh.prepare_input("pal_bars", self.projects, {}, self.root, None, version)

    def test_kept_while_the_version_is_the_same(self):
        self.prepare("a7c0467")
        out = self.prepare("a7c0467")
        self.assertEqual(len(self.runs), 1)
        self.assertEqual((out / "pal_bars.cvbs").read_text(), "made 1")

    def test_made_again_in_an_emptied_directory_when_it_changes(self):
        out = self.prepare("a7c0467")
        (out / "stale.cvbs").write_text("")
        self.prepare("5d5e5a6")
        self.assertEqual(len(self.runs), 2)
        self.assertEqual((out / "pal_bars.cvbs").read_text(), "made 2")
        self.assertFalse((out / "stale.cvbs").exists())
        self.assertEqual((out / ".done").read_text(), "5d5e5a6")

    def test_a_marker_without_a_version_is_made_again(self):
        out = self.root / "inputs" / "pal_bars"
        out.mkdir(parents=True)
        (out / ".done").write_text("")
        self.prepare("5d5e5a6")
        self.assertEqual(len(self.runs), 1)


if __name__ == "__main__":
    unittest.main()
