---
name: verify-cimplenote
description: Drive the CimpleNote Qt Widgets window offscreen, check that --version prints Qt 6.12.x and the configure-time git SHA, and prove the editor with QTest object names. Use when verifying CimpleNote or the window feature.
---

# Verify CimpleNote

CimpleNote is a desktop Qt Widgets editor. Verification builds the Linux debug preset, runs the binary offscreen, and drives the window with QTest. There is no shared server: each drive is its own process. Do not start a second long-lived `CimpleNote` against the same evidence directory.

The helper runs this sequence and writes the transcript:

```sh
.cursor/skills/verify-cimplenote/scripts/verify-cimplenote.sh
```

Set `CMAKE_PREFIX_PATH` to the Qt 6.12.1 `gcc_64` prefix before invoking it when the prefix is not `$HOME/Qt/6.12.1/gcc_64`. The script exports `LD_LIBRARY_PATH` from that prefix.

## Launch

From the repository root, with `CMAKE_PREFIX_PATH` pointing at the directory that contains `lib/cmake/Qt6`:

```sh
cmake --workflow --preset linux-debug
```

The binary is `build/linux-debug/src/app/CimpleNote`. Ready means an offscreen `--smoke` run exits 0 and prints exactly `CimpleNote smoke: shown title=Untitled - CimpleNote`. That path shows the window and waits until it is exposed. There is no database and no seed data.

```sh
export LD_LIBRARY_PATH="${CMAKE_PREFIX_PATH}/lib${LD_LIBRARY_PATH:+:${LD_LIBRARY_PATH}}"
QT_QPA_PLATFORM=offscreen timeout 30s ./build/linux-debug/src/app/CimpleNote --smoke
```

Teardown for this short process is the process exiting. If a run is still alive, kill only a PID this script backgrounded and appended to its PID list. Do not read a pid file, and do not kill every process named CimpleNote. Smoke and ctest are waited on, so the list is empty unless a step records a background PID.

## Doctor

Run doctor before the first drive and again after a drive that fails.

1. The work tree is clean. `git status --porcelain=v1 -z --ignored --ignore-submodules=none` and `git ls-files -v -z` must show no dirty path. The commands also pass `-c status.showUntrackedFiles=all`, `-c submodule.recurse=false`, and `-c submodule.<name>.ignore=none` for every `submodule.*.ignore` setting, so a dirty submodule counts. `-z` is required because a path with a space is quoted without it, and the quotes make a `verify-out/` path look dirty. An ignored file is dirty. A skip-worktree (`S`) or assume-unchanged (lowercase tag) file is dirty, including under an exempt prefix. `verify-out/`, `build/`, `artifacts/`, `.qt/`, and `aqtinstall.log` are exempt only for untracked (`??`) and ignored (`!!`) records. A tracked change or rename under those prefixes is dirty. Ignored editor files (`.vscode/`, `.idea/`, `*.user`) are not exempt and stay dirty. If `git` writes anything to stderr, or exits non-zero, doctor prints `FAIL doctor: git status failed`, treats the tree as dirty, and does not create `verify-out/<HEAD>/`. If the tree is dirty, doctor fails with `FAIL doctor: working tree is dirty` and does not create `verify-out/<HEAD>/`.
2. `build/linux-debug/src/app/CimpleNote` exists and is executable. A workflow failure exits immediately with `FAIL doctor: cmake --workflow exited <status>` and does not reach this check. A missing binary fails with `FAIL doctor: binary does not exist: <path>` when the workflow succeeds without producing the binary.
3. `./build/linux-debug/src/app/CimpleNote --version` exits 0 without a display, inside a 30 second deadline. It is implemented with `QCoreApplication` before `QApplication`, and it still exits 0 when `QT_QPA_PLATFORM=not-a-platform`. A hang fails with `FAIL --version needs a display (platform not-a-platform timed out)`. The line is `CimpleNote <qt> git <sha>`.
4. `<qt>` matches `6.12.` followed by a number.
5. `<sha>` equals `git rev-parse HEAD` and is 40 hex digits. `unknown` fails with `FAIL doctor: --version git SHA is unknown`. A `-dirty` suffix fails with `FAIL doctor: --version git SHA carries a dirty marker`. The SHA is captured at configure time, so reconfigure after a new commit before trusting doctor. A failed `git status` or `git ls-files` at configure time bakes `unknown`, not `<sha>-dirty`.

## Drive

Drives use QTest. The window's `objectName` is `mainWindow`. The editor is the child `QPlainTextEdit` named `editor`. The recipe for the window feature is `tests/tst_smoke`, registered as the `tst_smoke` CTest test. The test does not call `setFont`. Glyph checks use `editor->font()` as `MainWindow` left it.

Linux and Windows offscreen load fonts through FreeType. Set `QT_QPA_FONTDIR` to a directory that contains one Latin `.ttf` so that face is the default. On Linux also set `FONTCONFIG_FILE` to a config that lists only that directory, because fontconfig otherwise keeps the system default. macOS offscreen uses Core Text and the runner's fonts. The grab stays on offscreen because cocoa `QScreen::grabWindow` on the GitHub runner captured a caret and no glyphs (run 47474489811). On offscreen, `QScreen::grabWindow` is the same backing store as `QWidget::grab()`, not a separate monitor capture, and a single-colour image fails. A native macOS step runs `--smoke` with `QT_QPA_PLATFORM` unset and requires the stderr line `platformName=cocoa`.

```sh
export QT_QPA_PLATFORM=offscreen
export CIMPLENOTE_ARTIFACT_DIR="$PWD/verify-out/$(git rev-parse HEAD)"
ctest --preset linux-debug --output-on-failure --verbose
```

`tst_smoke` checks that the window `objectName` is `mainWindow`, finds `QPlainTextEdit` named `editor`, types `CimpleNote grab`, and requires `toPlainText()` to equal that string. Glyph proof uses `editor->font()` as the app set it: `QFontMetrics::inFontUcs4` plus a binarized 16x16 raster of `QRawFont` glyph index 0 (the `.notdef` glyph) compared with that character's glyph and with `QPainter::drawText` of the same character. Fewer than 12 differing pixels is the `.notdef` box. When glyph 0 has no ink, a filled or outlined rectangle also fails. A pixel-count check is only a secondary guard.

Read `features/window.md` before driving. One feature is enough for a generation proof. Later runs cover whatever the map lists.

## Evidence

Write proof under `verify-out/<sha>/` where `<sha>` is `git rev-parse HEAD`:

- `transcript.txt` — the helper's full log, including the cleanup listing
- `version.txt` — `--version` stdout, stderr, and exit status
- `smoke.txt` — `--smoke` stdout, stderr, and exit status
- `tst_smoke.png` — `QWidget::grab()` after typing
- `tst_smoke_screen.png` — `QScreen::grabWindow` of the same window
- `ctest.txt` — ctest stdout and stderr

The proof has to show the action and the result: the typed string, the editor text, and the grab. Do not treat a passing exit code alone as the proof.

## Cleanup

The helper kills only PIDs it backgrounded and stored in its PID list, and only if they are still running. Cleanup does not delete `verify-out/` or the build tree it just produced. The script does delete `build/linux-debug` before configure, so each run starts without a `CMakeCache`. After cleanup, `verify-out/<sha>/` must still contain the transcript and the PNGs. A cleanup that removes them is a failure. A dirty tree never gets a `verify-out/<HEAD>/` directory.

## Helpers

`.cursor/skills/verify-cimplenote/scripts/verify-cimplenote.sh` is the launch, doctor, drive, evidence, and cleanup sequence. Invoke it from the repository root. It reads `CMAKE_PREFIX_PATH` or defaults to `$HOME/Qt/6.12.1/gcc_64`. After the dirty-tree check it logs `code head <sha>`, deletes `build/linux-debug` so the preset starts from an empty directory, then configures and builds. `--smoke` is bounded by `run_bounded`, which signals the process group.

Keep this map honest with `/maintain-verification-skill` when the window behavior changes.
