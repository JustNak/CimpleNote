# CimpleNote perf output format

Each measured metric prints one stdout line:

```
PERF name=<n> metric=<m> value=<v> unit=<u> sha=<sha>
```

- `<n>` is the test name (`tst_perf_startup` or `tst_perf_editor`).
- `<m>` is the metric id.
- `<v>` is a finite decimal greater than 0 (`%.3f`).
- `<u>` is `ms` or `kb`.
- `<sha>` is the git commit SHA (runtime `git rev-parse HEAD`, then `CimpleNote --version`, then `GITHUB_SHA`). Empty or `unknown` fails the test.

A missing, non-finite, or non-positive value is a hard failure. Tests never skip a metric.

## Required metrics

| name | metric | unit | what it measures |
| --- | --- | --- | --- |
| tst_perf_startup | cold_startup | ms | process start of the real `CimpleNote` binary with `--smoke` until the window is exposed |
| tst_perf_startup | peak_rss | kb | peak RSS of that `CimpleNote` process (`/proc/<pid>/status` VmHWM, `getrusage`, or `GetProcessMemoryInfo`) |
| tst_perf_editor | keystroke_p99 | ms | p99 keystroke until paintEvent finishes on a generated 10000-line UTF-8 document (`QTest::keyClick` + post-paint timestamp) |
| tst_perf_editor | open_1mb | ms | open, read, and load a generated 1 MiB UTF-8 file into the editor until painted |
| tst_perf_editor | open_10mb | ms | open, read, and load a generated 10 MiB UTF-8 file into the editor until painted |
| tst_perf_editor | open_50mb | ms | open, read, and load a generated 50 MiB UTF-8 file into the editor until painted |
| tst_perf_editor | scroll_step | ms | median scrollbar step until paintEvent finishes on the 10000-line document |
| tst_perf_editor | peak_rss | kb | peak RSS of the test process after the 50 MiB document is loaded |

Protocol: median of 9 runs after 2 warmups, except 10 MiB / 50 MiB loads on Debug or sanitizer builds use 1 warmup + 3 measured runs so CI stays bounded. Inputs are generated at runtime; no fixture files are committed.

## Runner

```
cmake -D CIMPLENOTE_BINARY_DIR=<build> -P ci/perf/RunPerf.cmake
```

`RunPerf.cmake` runs both tests, requires every metric above, and fails closed if any line is missing. Linux Release (or `-D CIMPLENOTE_ENFORCE_PERF_GATES=ON`) also applies PLAN.md gates:

- `cold_startup` < 150 ms
- `keystroke_p99` < 8 ms
- `open_10mb` < 300 ms
- `open_50mb` < 2000 ms

Windows and macOS print the numbers and still fail on missing metrics, but they do not apply those timing gates.

`ci/perf/baseline-linux-release.json` stores one Linux Release run of those values.
