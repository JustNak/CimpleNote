# Window

The window is the whole application. It opens titled Untitled - CimpleNote on an empty editor, and text typed into the editor stays in the editor.

## Sub-features

- `window-open` shows a window titled Untitled - CimpleNote whose editor is empty.
- `window-type` puts the characters the user types into the editor.

## How to get to it (user POV)

- Launch CimpleNote. The editor is the only surface. There is no menu and no second window.

## Driving it with QTest

Preconditions:

- Doctor has passed for this build.
- `QT_QPA_PLATFORM=offscreen`.
- `CIMPLENOTE_ARTIFACT_DIR` is `verify-out/<sha>/` and the directory exists.
- No other CimpleNote process started by this run is still alive.

- **Open the window.** Launch the offscreen smoke path. Run `QT_QPA_PLATFORM=offscreen timeout 30s ./build/linux-debug/src/app/CimpleNote --smoke`. Exit code `0` and stdout is `CimpleNote smoke: shown title=Untitled - CimpleNote`.
- **Drive the editor.** Run `QT_QPA_PLATFORM=offscreen ctest --preset linux-debug --output-on-failure --verbose` with `CIMPLENOTE_ARTIFACT_DIR` set. The test checks the window `objectName` is `mainWindow`, finds the child named `editor`, and types `CimpleNote grab`. It does not change the editor font.
- **Read the text back.** The same test requires the editor text to be `CimpleNote grab`.
- **Proof.** The test writes `verify-out/<sha>/tst_smoke.png` and `verify-out/<sha>/tst_smoke_screen.png`. Both show the typed string as glyphs of the app's default font. On offscreen, the screen PNG is the same backing store as the widget grab, not a second capture of a monitor. The ctest log contains `plainText=CimpleNote grab`.

## Gotchas

- Offscreen mode has no desktop window. A click on the screen does not reach the editor. Drive `editor` by its object name.
- `CimpleNote --version` does not open the window. It cannot prove `window-open`.
- Typing `CimpleNote grab` is the proof string. A different string does not satisfy this recipe.
- Cleanup must leave `verify-out/<sha>/` in place, including the PNGs and the transcript.
