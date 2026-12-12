# Testing vision and strategy

## Common

### Vision

Good software should have the following traits:
- It is easy to modify/maintain
- It is easy to test quickly and automatically
- It is easy to use

### Strategy to implement vision

#### Architecture

```
MONOLITH PATTERN                    DEPENDENCY INVERSION PATTERN
  ┌─────────────────────┐             ┌────────────────┐   ┌──────────────────────┐   ┌──────────────────────┐
  │                     │             │                │   │  «Interface»         │   │  «Interface»         │
  │  ┌───────────────┐  │             │                ├──►│  public method B()   │   │  public method C()   │
  │  │ public        │  │             │  Class         │   ├──────────────────────┤   ├──────────────────────┤
  │  │ method A()    │  │             │  public        │   │  Class               ├──►│  Class               │
  │  ├───────────────┤  │    ════►    │  method A()    │   │  public method B()   │   │  public method C()   │
  │  │ private       │  │             │                │   └──────────────────────┘   └──────────────────────┘
  │  │ method B()    │  │             │                │
  │  ├───────────────┤  │             └────────────────┘
  │  │ private       │  │
  │  │ method C()    │  │                  class 1          class 2 (with interface)    class 3 (with interface)
  │  └───────────────┘  │
  │                     │
  │  monolithic class 1 │
  └─────────────────────┘
  ```

Instead of writing monolithic classes (as in the above example), we architect classes that are smaller and depend upon abstractions (interfaces) rather than concrete objects.
In C++, an interface is a class composed entirely of pure virtual methods.

Depending upon abstractions instead of concrete objects is known as the Dependency Inversion design pattern.

##### How classes receive their dependencies
Instead of a class calling the constructor of one of its dependencies (and thus having a tightly coupled link),
we *inject* the abstract dependencies (interfaces) into the class constructor.
Formal dependency injection frameworks tend to work better when only interfaces are injected into a constructor,
therefore having a separate *init* method may be wise for non-interface dependencies.

**Important**: The init method should not appear in an interface, only the concrete class.  It's an implementation detail, so only code that handles instantiation (ie factories) should know about it.

**Caveat**: If using this 'init method' convention, you may have to use raw pointers instead of referencing objects (ie ISomeObject* instead of ISomeObject&) due to the compiler not allowing the object to temporarily be null before init is called.

##### std::shared_ptr<ISomeInterface> vs using ISomeInterface&
It's more convenient to just pass around references to interfaces (including for testing), so I prefer this by default.
But if there's a question of an interface going out of scope (and thus being de-allocated) prematurely, then I wrap the interface in std::shared_ptr to be safe.

##### What if the class needs to instantiate an object dynamically, such as opening a file?
In this case, follow the Abstract Factory design pattern: define an interface with methods that return more interfaces.
Any object created by such an interface should be wrapped in std::shared_ptr to ensure it doesn't get de-allocated prematurely.

#### Testing architecture

```
INTEGRATION TEST PATTERN                    UNIT TEST PATTERN
  ┌──────────────────────────┐               ┌─────────────────────┐   ┌─────────────────────┐   ┌─────────────────────┐
  │ Integration test for     │               │ Unit test for       │   │ Unit test for       │   │ Unit test for       │
  │ method C. Must also      │               │ method A            │   │ method B            │   │ method C            │
  │ test method A and B.     │               └──────────┬──────────┘   └──────────┬──────────┘   └──────────┬──────────┘
  └────────────┬─────────────┘                          │                         │                         │
               │                                        ▼                         ▼                         ▼
               ▼                              ┌─────────────────────┐   ┌─────────────────────┐   ┌─────────────────────┐
  ┌────────────────────────┐                  │  «Class»            │   │  «Class»            │   │  «Class»            │
  │  ┌──────────────────┐  │    ════►         │  public method A()  │   │  public method B()  │   │  public method C()  │
  │  │ public           │  │                  └──────────┬──────────┘   └──────────┬──────────┘   └─────────────────────┘
  │  │ method A()       │  │                             │                         │
  │  ├──────────────────┤  │                             ▼                         ▼
  │  │ private          │  │                  ┌─────────────────────┐   ┌─────────────────────┐
  │  │ method B()       │  │                  │ Mock of interface   │   │ Mock of interface   │
  │  ├──────────────────┤  │                  │ containing          │   │ containing method   │
  │  │ private          │  │                  │ method B()          │   │ C()                 │
  │  │ method C()       │  │                  └─────────────────────┘   └─────────────────────┘
  │  └──────────────────┘  │
  │                        │                   unit test for only        unit test for only       unit test for only
  │  complicated,          │                   method A                  method B                 method C
  │  hard-to-maintain test │
  └────────────────────────┘

```

##### Encapsulation

Get into the mindset of not trying to test your dependencies' internal implementations.  You give your dependencies inputs and expect certain outputs as a result.
It's not your job to test your dependencies' internal implementations or even know what those implementations are.  Trying to do so leads to tight coupling and bad architecture.

Staying intentionally ignorant of how dependencies are implemented internally is known as encapsulation.  Practicing this discipline makes your project easy to modify/maintain.  Any module is free to change its implementation without breaking the rest of the project.
Modules depend upon stable abstract interfaces rather than concrete classes.

##### Unit tests
Unit tests are small, lightweight tests that test only a small bit of code, usually a single method.

Benefits to having a large suite of unit tests:
- They execute extremely quickly (thousands of tests can be run in seconds)
- They are effective at digging into corner cases that would otherwise be difficult (or slow) to automatically test
- They encourage encapsulation in the project architecture, which tends to make the project easier to modify/maintain
- They are self-contained so don't require any 'tribal knowledge' to set up
- If they fail, it's really easy to pinpoint the source of the problem

Rules for unit tests:
- All dependencies are mocked out. They never touch the file system, the network, a database, or the system clock. This makes them deterministic which is very desirable.
- They usually only test a single method.  If a method calls a small private method, this forces your test to test two methods.  This is usually okay if the private method is very simple, but large private methods are an anti-pattern and should be moved to another class/interface.
- My rule of thumb is that unit tests should make up 80% of all tests for a well-designed project.

##### Integration tests
Integration tests test multiple methods, possibly even multiple classes together, to get an overall idea of whether a section of the project works.

They tend to execute slowly, are poor at digging into corner cases, and tend to be bigger (as in lines of code) and harder to maintain.

I tend to use them to test a few 'happy path' cases, just to ensure that everything is wired up correctly.
Unit tests aren't great at 'big picture' stuff, so having a few integration tests, possibly even end-to-end tests, is handy.

Integration tests may test the file system, network, database, clock, etc, so are harder to troubleshoot if anything goes wrong,
and may be harder for a newcomer to set up in their environment.

##### Mocks

Mocks are classes that implement interfaces, designed specifically for unit testing.

They return expected results from methods when expected arguments are passed into those methods.
They specifically do NOT try to implement any real functionality.
Methods should be designed to not care how their dependencies are implemented; this is crucial to maintain good encapsulation and keep your project easy to modify/maintain.

For example, a mock of a *multiply* method would return 12 when it receives 3 and 4 as inputs.  It would not actually multiply 3 and 4 and return the result.  Going down the road to implementing real multiplication in a test like this is going down the road to tight coupling.  Discipline yourself to not try to test your dependencies' implementations.

One can make ad-hoc mocks from scratch, but it's a lot more efficient to use a formal framework.

For C++, the one I recommend is Google Test (which includes a mocking framework).

###### Should I mock a class or an interface?

Technically, Google Test does support mocking a class instead of an interface.

However, I discourage this practice because when one mocks an interface, it's impossible for side effects to creep through in tests.
If one mocks a class, side effects are possible (ie if one forgets to override a virtual method in the base class).

## Determinism requirements

- Unit tests must remain deterministic and isolated from filesystem, network and clock side effects.
- Functional tests may use the filesystem and run executables, but must remain deterministic and self-contained, and write only beneath the build directory.
- RF output must be byte-identical for the same inputs and options, regardless of thread count: the same samples on any build, and the same `.ddd.flac` file from the same build (its bytes name the build and the FLAC encoder). A functional test that compares RF output against a recorded hash relies on this.
- Any pseudo-random process (e.g. dither, disc or detector noise) must take an explicit seed, and its values must be addressed by position (sample or grid index), not drawn in order, so that they do not depend on block size or thread count.
- A change that is not meant to move a standard's output must leave it byte-identical. `scripts/regression_hashes.py record` hashes the RF's samples (decoded from the `.ddd.flac`, as `.s16` bytes), every tap and the resolved project of every committed project of one standard on an unchanged tree, into `build/ntsc_hashes/` (the default, `--standard ntsc`) or `build/pal_hashes/` (`--standard pal`); `scripts/regression_hashes.py check` reruns them and reports any difference, line by line for the resolved projects. Projects outside the script's `FULL_LENGTH_PROJECTS` run their first 10 frames; with every project's two-frame tap run, the full-length ones reach every line and branch that full-length runs of all the projects do. It is a developer check, not a ctest target: it runs videosynth and takes about 6 minutes for NTSC and 2 for PAL on 32 cores. `scripts/test_regression_hashes.py` tests which projects each standard takes.

## Repository layout

`tests/` holds automated tests and nothing else. Generated media (CVBS, WAV,
EFM, RF, decoded output) never lands in the source tree.

```
tests/
├── CMakeLists.txt        Owns every test target
├── support/              Shared helpers (fixture_paths.h, …)
├── unit/                 → ld_creator_unit_tests,       ctest label "unit"
└── functional/           → ld_creator_functional_tests, ctest label "functional"
    └── projects/         Committed videosynth and ld-creator projects for
                          functional runs (YAML only; their media is
                          generated into the build tree at test time)
```

**Classification is the directory, not a list.** A source file under `unit/` is
built into the unit binary and every test it declares is labelled `unit`; the
same holds for `functional/`. Adding a test file is enough — there is no
pattern list to keep in step. A file whose tests split across both categories
must be split into two files, one per tree.

Run one lane with `ctest -L unit` or `ctest -L functional`. The `unit` lane is
the fast, mocked, hermetic one and is the only lane the packaged Nix build
(`nix build`) runs; keep it that way.

## Independent verification

Before ld-decode is involved, the RF and every diagnostic tap are checked
against the stage notes by analysis tools that share no code with
ld-creator or ld-decode (`scripts/`, see `scripts/README.md`):

- `scripts/test_rf_analysis.py` tests the tools themselves on synthetic
  signals, `scripts/test_cvbs_compare.py` the round-trip comparator and
  `scripts/test_cvbs_compare_pal.py` its PAL counterpart (on synthetic PAL
  frames: the 1136-sample lines, the subcarrier phase, the biphase codes and
  the PAL standard burst),
  `scripts/test_efm_measure.py` the EFM truth placement, and
  `scripts/test_audio_compare.py` and `scripts/test_efm_compare.py` the
  audio and EFM comparators (the latter on a stream from its own small EFM
  encoder), and `scripts/test_vits_measure.py`, `scripts/test_line_lock.py`,
  `scripts/test_readout_radius.py`, `scripts/test_timebase_spectrum.py`,
  `scripts/test_baseband_replica.py`, `scripts/test_crosstalk_noise.py`,
  `scripts/test_capture_catalogue.py` and `scripts/test_dropout_survey.py`
  the real-capture tools on synthetic lines, RF, carriers with known
  dropouts and timing series, NTSC and PAL (the PAL cases cover
  the PAL plan's Phase 9 measurements on GGV1011; `capture_survey.py`,
  which runs ld-decode and these tools, and `audio_efm_levels.py` have no
  self-tests), and
  `scripts/test_chroma_prediction.py` the prediction's aperture corrector,
  `scripts/test_defect_checks.py` the defect checks,
  `scripts/test_playback_compare.py` the playback comparator, and
  `scripts/test_round_trip.py` the round-trip runner's tables
  (`python3 -E -B -m unittest discover -s scripts -p 'test_*.py'`).
- `scripts/verify_stages.py` runs the pinned videosynth and the built
  ld-creator on `scripts/projects/` and, for audio and EFM, on the
  committed `tests/functional/projects/ntsc_*_round_trip_videosynth.yaml`
  projects (with seeded media from `scripts/audio_efm_test_media.py`), into
  `build/verification/`. It checks each stage's tap against its note, and
  the EFM recovered from the pit pattern against the `.efm` truth, and the
  disc defects' dropouts in the RF against the `.dropouts.meta` truth and
  the keys (`scripts/defect_checks.py`, both standards), and the RF across
  track jumps against the `.playback.json` truth and the S5 phase
  (`scripts/playback_checks.py`, both standards), and exits
  non-zero on a failure. Its results are recorded in the stage notes.
- `scripts/verify_stages.py --standard pal` does the same for PAL from
  IEC 60856, into `build/verification/pal/`:
  - its own PAL projects in `scripts/projects/` (`pal_*`), and the PAL
    EFM fixtures of `tests/functional/projects`;
  - the pilot-burst checks;
  - the reference demodulator's PAL decode scored against the truth;
  - the analogue audio and the EFM checked on separate discs, as a PAL
    disc carries one or the other.

  The tools take the standard from the CVBS `.meta`, or from a
  `--standard` option where the input is bare RF, and the self-tests
  cover both standards. `chroma_prediction.py`, `end_to_end.py`,
  `burst_noise_bias.py`, `level_decomposition.py` and
  `audio_efm_derivations.py audio-floor` are NTSC only
  (`scripts/README.md` gives each one's reason).

These are developer checks, run in the dev shell. They are not ctest
targets: the packaged build has no Python, and the stage checks take about
a quarter of an hour.

## Round-trip verification

ld-creator exists to make ld-decode measurable against a known truth:

```
videosynth ──CVBS/WAV/EFM──► ld-creator ──RF──► ld-decode ──CVBS/WAV/EFM──► compare with truth
```

- The sister tools are pinned in `flake.lock` and are on `PATH` in the dev
  shell (`videosynth`, `ld-decode`, and decode-orc's `orc-cli` for the EFM's
  PCM and sectors). Round-trip work always uses those pinned builds, so a
  result is reproducible from a commit of this repository.
- Round-trip tests are `functional`. They generate their videosynth inputs at
  test time into the build tree from committed project YAML and must skip
  (`GTEST_SKIP()`) — not fail — when a sister tool is absent from `PATH`.
- Bumping a sister-tool pin (`nix flake update videosynth` / `ld-decode` /
  `decode-orc`) is a
  deliberate change that can move every round-trip result; do it in its own
  commit.
- A round-trip discrepancy is first checked against the specification
  (`docs-tech/analogue-video-specifications/`). If ld-creator does not match
  the spec, fix ld-creator. If it does, the discrepancy is not yet an
  ld-decode finding: ld-decode is calibrated on real discs, and a real disc
  may depart from the standard's nominal values. It is an ld-decode finding
  only when real-disc evidence (a real capture) shows ld-creator's RF
  resembles a real disc where the failure arises; until then it is held as
  unattributed (`docs-tech/user/ntsc-round-trip-metrics.md`, "Triage
  classes").

`tests/functional/test_disc_output.cpp` runs the first half of the loop:
videosynth, then an ld-creator disc run, checking the RF's length, its
independence of thread count and its reproduction from the resolved project,
on NTSC and on PAL (`PalDiscOutputTest`).

The whole loop is `scripts/round_trip.py` (see `scripts/README.md`). It runs
the committed round-trip projects in `tests/functional/projects/`
(`ntsc_round_trip_*.yaml`), decodes with the pinned ld-decode, and scores the
result with `scripts/cvbs_compare.py` against
`docs-tech/user/ntsc-round-trip-metrics.md`. The recorded baselines and their
verdicts are in that document; the discrepancies, their evidence and their
classification are in `docs-tech/user/ld-decode-findings.md`.

With `--audio` it also runs the audio and EFM discs: the committed
`ntsc_audio_efm_round_trip_videosynth.yaml` and
`ntsc_efm_data_round_trip_videosynth.yaml` programmes on every baseline
geometry, with analogue audio, EFM audio or EFM data, and each programme's
video alone. ld-decode's WAV and `.efm` are scored by
`scripts/audio_compare.py` and `scripts/efm_compare.py` (with a C1 check
written from IEC 60908; the run-in after a data gap's restart and the
run-out before a stop are counted apart), the PCM and sectors by decode-orc against its
decode of the truth `.efm`, and the video by an A/B against the disc
without audio and EFM. A decode-orc failure is triaged apart from
ld-decode's. The CX runs (`cx_<g>`, `cx_off_<g>` on the carrier diagnostic
and the inner CAV disc) record `ntsc_cx_round_trip_videosynth.yaml` with
the CX compressor on and off. ld-decode does not expand CX, so their audio
is scored against the compressor's output, read from its `audio_compressor`
tap.

With `--audio-impairments` and `--audio-tolerance` it records the audio
programme with analogue audio and EFM on the video plan's impaired discs
and at each new toleranced audio and EFM key's edges. Each run is an A/B
against the same programme without the change: the audio's level and
response are judged by their change, BLER against Amendment 2 §13.1.6.
`scripts/audio_efm_levels.py` measures the subcarrier and EFM levels on
ld-creator's RF and on real captures the same way.

Disc impairments, noise and crosstalk, the phase-pit readout and the IEC
tolerance edges of the video parameters are tested by A/B round trips
(`--variants`, `--sweep`). An impaired project differs from its baseline
only in the impairment's keys (crosstalk and tracking offset from the same
pit geometry without them; the phase-pit readout of 0.8 µm pits from the
same pits read by the linear model).
The committed ones are `ntsc_round_trip_cav_inner_<effect>.yaml`; sweep
points are generated into the build tree. Each is judged by how much every
paired frame's measurement changed from the baseline's, against the
measurement's threshold, so the baseline's own unattributed differences
cancel. Unless `--no-reference` is given, each variant is also decoded by
the reference demodulator, and its change from that decoder's own decode
of the baseline is reported (not judged), except for eccentricity and
time-base error, which it cannot align. The functional test validates the committed A/B projects but does
not run them (about two minutes each).

`--standard pal` runs the PAL round trip into `build/round_trip_pal/`:
the committed `pal_round_trip_*.yaml` baselines (the carrier diagnostic,
CAV at 55 and 145 mm, and CLV at 8.4 m/s), each decoded by `ld-decode
--PAL` twice, with its defaults and with its VITS servos off. The decodes
are scored by `scripts/cvbs_compare_pal.py` against
`docs-tech/user/pal-round-trip-metrics.md`, which also records the results
and their classification. With `--audio` it runs the PAL analogue audio,
EFM audio and EFM data programmes
(`pal_*_round_trip_videosynth.yaml`), each on its own disc because a PAL
disc carries one or the other, and each against the same disc without
them. `--variants`, `--sweep`, `--audio-impairments` and
`--audio-tolerance` run the PAL A/B projects, sweep points, impairments
and tolerance edges at the IEC 60856 limits, each decode against the same
decode of its reference; the functional test validates the committed PAL
A/B projects but does not run them. The CX runs record
`pal_cx_round_trip_videosynth.yaml` with analogue audio alone, as on NTSC.

Disc defects are tested the same way, on both standards: the committed
`*_round_trip_cav_inner_dropouts.yaml` pairs and the `sweep_dropouts_*`
points add defects to the inner CAV disc, and `--audio-dropouts` records
the audio programme with them. ld-decode's dropout list is scored against
the truth ld-creator writes beside the RF by `scripts/dropout_compare.py`
(its self-tests are `scripts/test_dropout_compare.py`), and frames with no
defect must not change from the baseline. The metrics are the Dropouts
sections of the two metrics documents.

Playback events are tested by `--playback`, on both standards: the
player's modes of play on CAV (still, step, slow, fast and reverse play, a
picture stop), unintended jumps and sticking on CAV and CLV, a start at a
random angle, reads into the lead-in and lead-out, and the audio programme
with jumps. Each run's jump list comes from `round_trip.py`'s
`playback_block` (its self-tests check each mode's reads), and each decode
is scored by `scripts/playback_compare.py` against the playback truth
ld-creator writes beside the RF, and against the same programme's forward
read. The metrics (J1–J6) are the Playback events sections of the two
metrics documents.

Loss of tracking, laser rot and spurs are tested by `--signal-loss`, on
both standards: track crossings, an open tracking loop and a player's
start-up on a disc with pit geometry and recorded neighbours, each scored
by `playback_compare.py` against a forward read of the same disc (J1–J4,
with J7's recovery and J8's start, and `ld-find-start` on the start-up's
RF); laser rot as A/B runs, with `dropout_compare.py` scoring the decode's
dropouts against the rot's spans (R1) and the spots' detection with and
without rot (R2); and the measured spurs with and without ld-decode's
`--V4300D_coherent_subtract`, and `--rf_echo_cancel` on the ideal disc
(A1–A3). The runs' tables are self-tested in `scripts/test_round_trip.py`.
The metrics and results are the Signal loss and artefacts sections of the
two metrics documents.

Real players' time-base errors are tested by the `sweep_time_base_profile_*`
points: each player profile fitted on captures, on the baselines of both
standards, against the same disc without it. The run with defects and a
profile is judged against the same profile without defects.

`scripts/end_to_end.py` (NTSC only) runs the same loop for viewing rather than
measuring: a programme of stills and moving clips from `scripts/projects/end_to_end/` on five
discs, with the original and decoded CVBS side by side for decode-orc.

`tests/functional/test_round_trip.cpp` runs the loop on the carrier
diagnostic (about 35 s). It skips when videosynth, ld-decode or the analysis
Python (NumPy, SciPy) is missing. It asserts the comparator's own check,
that ld-decode recovers the levels and VBI codes, and that the reference
IEC 60857 demodulator (`tools/reference_demod`) decodes the carrier
diagnostic to the truth. It does not assert ld-decode's chroma
measurements, which are refuted by discrepancies still under triage. The
disc baselines take about eight minutes and are run with the script.
The PAL test does the same on the PAL carrier diagnostic, with both of
ld-decode's decodes. It checks every judged row of the reference
demodulator's decode except C3a and C3p, whose thresholds lie inside the
comparator's floor, and validates the four PAL baseline projects.
