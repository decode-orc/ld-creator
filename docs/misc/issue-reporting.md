# Issue Reporting

Please report problems and suggestions on the [ld-creator issue tracker](https://github.com/decode-orc/ld-creator/issues){target="_blank"}.

A helpful report includes:

- The output of `ld-creator --version`.
- The exact command line you ran, and the project file.
- For a run that completed, the resolved project written beside the RF: it records the build and the input files' hashes, and reproduces the RF.
- A log captured with `--log-level debug --log-file ld-creator.log`.
- Your operating system and how you built ld-creator.

If the problem shows up in a round trip, also give the videosynth project file you used and the tool versions, which `results.md` records (videosynth, ld-decode and decode-orc).

!!! note
    If ld-decode decodes ld-creator's RF incorrectly, first check whether ld-creator's output matches the LaserVision standard. If it does, the problem may belong on the [ld-decode issue tracker](https://github.com/happycube/ld-decode/issues){target="_blank"} instead.
