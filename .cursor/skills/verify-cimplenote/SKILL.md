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
cmake --preset linux-debug
cmake --build --preset linux-debug
```

The binary is `build/linux-debug/src/app/CimpleNote`. Ready means an offscreen `--smoke` run exits 0 and prints exactly `CimpleNote smoke: shown title=CimpleNote`. That path shows the window and waits until it is exposed. There is no database and no seed data.

```sh
export LD_LIBRARY_PATH="${CMAKE_PREFIX_PATH}/lib${LD_LIBRARY_PATH:+:${LD_LIBRARY_PATH}}"
QT_QPA_PLATFORM=offscreen timeout 30s ./build/linux-debug/src/app/CimpleNote --smoke
```

Teardown for this short process is the process exiting. If a run is still alive, kill the PID the helper recorded, not every process named CimpleNote.

## Doctor

Run doctor before the first drive and again after a drive that fails.

1. `build/linux-debug/src/app/CimpleNote` exists and is executable.
2. `QT_QPA_PLATFORM=offscreen ./build/linux-debug/src/app/CimpleNote --version` exits 0 and prints one line `CimpleNote <qt> git <sha>`.
3. `<qt>` matches `6.12.` followed by a number.
4. `<sha>` equals `git rev-parse HEAD` in the repository. The SHA is captured at configure time, so reconfigure after a new commit before trusting doctor.

## Drive

Drives use QTest and the object names `mainWindow` and `editor`. The recipe for the window feature is `tests/tst_smoke`, registered as the `tst_smoke` CTest test.

```sh
export QT_QPA_PLATFORM=offscreen
export CIMPLENOTE_ARTIFACT_DIR="$PWD/verify-out/$(git rev-parse HEAD)"
ctest --preset linux-debug --output-on-failure --verbose
```

`tst_smoke` finds `QPlainTextEdit` named `editor`, types `CimpleNote grab`, and requires `toPlainText()` to equal that string. Glyph proof is `QFontMetrics::inFontUcs4` plus a binarized 16x16 raster of `QRawFont` glyph index 0 (the `.notdef` glyph) compared with that character's glyph and with `QPainter::drawText` of the same character. Fewer than 12 differing pixels is the `.notdef` box. `QFont::NoFontMerging` is set when `CIMPLENOTE_FONT_FILE` is set. A pixel-count check is only a secondary guard.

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

The helper kills only a PID it started and that is still running. It does not delete `verify-out/` or the build tree. After cleanup, `verify-out/<sha>/` must still contain the transcript and the PNGs. A cleanup that removes them is a failure.

## Helpers

`.cursor/skills/verify-cimplenote/scripts/verify-cimplenote.sh` is the launch, doctor, drive, evidence, and cleanup sequence. Invoke it from the repository root. It reads `CMAKE_PREFIX_PATH` or defaults to `$HOME/Qt/6.12.1/gcc_64`.

Keep this map honest with `/maintain-verification-skill` when the window behavior changes.
