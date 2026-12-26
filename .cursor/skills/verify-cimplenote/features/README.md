# CimpleNote verification map

This directory is the maintained source for verifying CimpleNote. Read the index before driving the app, then use the matching feature file as the recipe.

## Baseline preconditions

- Build with `cmake --workflow --preset linux-debug`.
- `CMAKE_PREFIX_PATH` points at Qt 6.12.1 `gcc_64`, and `LD_LIBRARY_PATH` includes that prefix's `lib` directory.
- Run with `QT_QPA_PLATFORM=offscreen`.
- Doctor must show a Qt version matching `6.12.x` and a git SHA equal to `git rev-parse HEAD`.
- Set `CIMPLENOTE_ARTIFACT_DIR` to `verify-out/<sha>/` for the drive.
- Never drive a binary this run did not build.

## Driving conventions

- Start every recipe from the baseline state unless its preconditions say otherwise.
- Drive widgets by `objectName`, not by screen coordinates.
- The harness is QTest. The window recipe is the `tst_smoke` test.
- Treat every command as literal. Keep quoted strings and flags unchanged.
- Do not remove proof artifacts during cleanup.

## Proof and skip reporting

- Capture the user action and the resulting state, not only the final screen.
- UI proof is the grab PNG plus the editor text `CimpleNote grab`.
- CLI proof for `--version` and `--smoke` includes stdout, stderr, and the exit code.
- Record the feature ID `window` with every artifact.
- Report an unreachable path with the attempted command and the unmet precondition.
- Do not report a skipped entry point as verified through a different path.

## Feature entry contract

Each feature file starts with an H1 title and one paragraph describing the user-visible behavior. It then uses exactly four H2 sections in this order.

1. `Sub-features` lists short IDs with one line for each behavior.
2. `How to get to it (user POV)` lists every user entry point.
3. `Driving it with QTest` starts with `Preconditions:` and uses labeled bullets that pair each user action with an exact command and observable result.
4. `Gotchas` lists traps that can waste or invalidate a verification run.

## Features

- [Window](./window.md) covers opening the editor and typing into it.
- [Tabs](./tabs.md) covers the integrated title-bar row, hamburger menu, and multi-tab editor.
- [Theme](./theme.md) covers Fusion palette install, live Light/Dark switch, and theme grabs.
