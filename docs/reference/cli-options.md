# Command-line Options

```bash
ld-creator --project <path> [options]
```

| Option | Value | Default | Description |
|--------|-------|---------|-------------|
| `--project` | path | — | The [project file](project-file.md). Required unless `--help` or `--version` is given |
| `--validate` | — | — | Check the project and its input, then exit. Nothing is written |
| `--output-root` | directory | the project file's directory | The directory that `{output}` stands for in project paths. A relative directory is relative to the project file's directory |
| `--threads` | `auto` or 1–4096 | `auto` | Worker threads; `auto` uses one per hardware thread, as the system reports it. The output is identical for every value |
| `--log-level` | `info`, `debug` or `trace` | `info` | Logging verbosity. `debug` adds configuration and resolved paths; `trace` adds per-field and per-line detail |
| `--log-file` | path | none | Also write log output to this file. The file is overwritten |
| `-h`, `--help` | — | — | Print usage and exit with status 0 |
| `--version` | — | — | Print the build version and exit with status 0. The version is the short git commit hash, with `-dirty` when the source tree had uncommitted changes, or the version a packaged build sets |

Every default and limit here is a **Model choice** of ld-creator's (see [Where the numbers come from](../mastering-process/mastering-flow.md#where-the-numbers-come-from)): no standard governs a command line. The 4096-thread cap is a sanity bound on the value, not a performance limit.

No option changes the RF: everything that does is in the project file. There is no option for the video standard either: NTSC (IEC 60857) or PAL (IEC 60856) is read from the input's `.meta`, and the run logs it on its `Input:` line (see [Video standard](project-file.md#video-standard)). Every option works the same on both standards.

Logging goes to standard error. A missing `--project`, an unrecognised option, a missing option value, an unknown log level or an invalid thread count is an error: ld-creator prints the problem and the usage text and exits with a non-zero status.

Without `--validate`, ld-creator checks the project and its input and then runs it: a [disc run](../user-manual/disc-model.md) by default, or a [carrier diagnostic](../user-manual/carrier-diagnostic.md).
