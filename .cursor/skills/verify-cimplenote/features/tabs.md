# Tabs

The window keeps an integrated title-bar row with a far-left Menu button, a multi-tab bar, and a New note control. Each tab is a plain-text editor. Closing the last tab leaves one empty Untitled note.

## Sub-features

- `tabs-row` shows `titleRow` above `editorStack` with `menuButton` as the first child, then `tabBar` and `newTabButton`.
- `tabs-menu` opens the hamburger menu with New tab, Open…, Save, Save As…, Close tab, and Quit.
- `tabs-close` prompts Save | Discard | Cancel on a modified tab and never leaves the window without a tab.

## How to get to it (user POV)

- Launch CimpleNote. One Untitled tab is already open.
- Click Menu or press Ctrl+N to add a tab. Type to name it from the first non-empty line.
- Click a tab close marker or press Ctrl+W to close the current tab.

## Driving it with QTest

Preconditions:

- Doctor has passed for this build.
- `QT_QPA_PLATFORM=offscreen`.
- `CIMPLENOTE_ARTIFACT_DIR` is `verify-out/<sha>/` and the directory exists.
- No other CimpleNote process started by this run is still alive.

- **Open the shell.** Run `QT_QPA_PLATFORM=offscreen ctest --preset linux-debug -R tst_shell --output-on-failure --verbose` with `CIMPLENOTE_ARTIFACT_DIR` set. The test finds `objectName` values `shell`, `titleRow`, `menuButton`, `tabBar`, `newTabButton`, and `editor`.
- **Drive tabs.** The same test clicks `newTabButton`, types into `editor`, and uses `QKeySequence::NextChild` / `PreviousChild`. It does not call setters for marker state.
- **Read the chrome back.** Menu action texts are `New tab`, `Open…`, `Save`, `Save As…`, `Close tab`, and `Quit`. Window title is `<note title> - CimpleNote`.
- **Proof.** The test writes `tst_shell_light.png` and `tst_shell_dark.png` next to the theme grabs. Both show the hamburger, plus control, an active tab with text, and an inactive modified tab.

## Gotchas

- There is no `noteTitle` widget and no Open or Save tool button in `titleRow`. File actions live only in the Menu.
- `findChild("editor")` can return a hidden stacked editor. Drive the current tab through `editorStack`.
- Close prompts are `QMessageBox::question`. Answer them with real button clicks, not `setModified`.
