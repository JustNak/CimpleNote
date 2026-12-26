# Theme

CimpleNote uses Fusion and a locked `QPalette` from `Theme::apply`. Light and Dark match the UI spec table by hex. Live switch keeps the typed document, cursor, and undo stack.

## Sub-features

- `theme-palette` installs every locked role for Light, Dark, and Unknown-as-Light.
- `theme-switch` reapplies the stylesheet so `palette(<role>)` in `app.qss` resolves again.
- `theme-grab` writes `tst_theme_light.png` and `tst_theme_dark.png` of the live window.

## How to get to it (user POV)

- Launch CimpleNote. The window follows the OS color scheme.
- Switch the OS scheme. The editor text, cursor, and undo stay; chrome and editor colors update.

## Driving it with QTest

Preconditions:

- Doctor has passed for this build.
- `QT_QPA_PLATFORM=offscreen`.
- `CIMPLENOTE_ARTIFACT_DIR` is `verify-out/<sha>/` and the directory exists.
- No other CimpleNote process started by this run is still alive.

- **Open the window.** Run `QT_QPA_PLATFORM=offscreen ctest --preset linux-debug -R tst_theme --output-on-failure --verbose` with `CIMPLENOTE_ARTIFACT_DIR` set.
- **Drive the switch.** The test types `theme switch`, applies Dark, then Light. It does not call `setFont`.
- **Read the palette back.** Each role in the locked table equals `QColor::name()` of the spec hex. Cursor position stays 5. Undo still works.
- **Proof.** The test writes `tst_theme_light.png` and `tst_theme_dark.png`. On Linux each `Theme::apply` call stays under 16 ms.

## Gotchas

- Hex colors belong only in `src/app/Theme.cpp`. `resources/style/app.qss` may use `palette(<role>)` only.
- Unknown scheme is Light.
- The 16 ms Linux budget times `Theme::apply` itself, not a later icon rebuild.
