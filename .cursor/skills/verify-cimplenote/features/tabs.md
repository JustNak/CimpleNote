# Tabs

The window keeps an integrated title-bar row with a far-left Menu button, floating pill tabs, and a New note control. Menu toggles a collapsible sidebar of open notes and file actions. Each tab is a plain-text editor. Closing the last tab leaves one empty Untitled note.

## Sub-features

- `tabs-row` shows `titleRow` above `contentRow` (`sidebar` + `editorStack`) with `menuButton` as the first child, then `tabBar` and `newTabButton`.
- `tabs-sidebar` keeps `sidebar` hidden at startup. Clicking `menuButton` toggles it. File rows trigger `newTabAction`, `openAction`, `saveAction`, `saveAsAction`, `closeTabAction`, and `quitAction`.
- `tabs-menu` keeps those same actions on `MainWindow` and on the DelayedPopup `QMenu` fallback: New tab, Open…, Save, Save As…, Close tab, and Quit.
- `tabs-close` prompts Save | Discard | Cancel on a modified tab and never leaves the window without a tab.

## How to get to it (user POV)

- Launch CimpleNote. One Untitled tab is already open. The sidebar is closed.
- Click Menu to open the sidebar, or press Ctrl+N to add a tab. Type to name it from the first non-empty line.
- Click a tab close marker or press Ctrl+W to close the current tab.

## Driving it with QTest

Preconditions:

- Doctor has passed for this build.
- `QT_QPA_PLATFORM=offscreen`.
- `CIMPLENOTE_ARTIFACT_DIR` is `verify-out/<sha>/` and the directory exists.
- No other CimpleNote process started by this run is still alive.

- **Open the shell.** Run `QT_QPA_PLATFORM=offscreen ctest --preset linux-debug -R tst_shell --output-on-failure --verbose` with `CIMPLENOTE_ARTIFACT_DIR` set. The test finds `objectName` values `shell`, `titleRow`, `menuButton`, `tabBar`, `newTabButton`, `sidebar`, `sidebarTabList`, and `editor`.
- **Drive tabs.** The same test clicks `newTabButton`, types into `editor`, clicks `sidebar` rows, and uses `QKeySequence::NextChild` / `PreviousChild`. It does not call setters for marker state.
- **Read the chrome back.** Action texts are `New tab`, `Open…`, `Save`, `Save As…`, `Close tab`, and `Quit`. Window title is `<note title> - CimpleNote`. `sidebar` is hidden until `menuButton` is clicked.
- **Proof.** The test writes `tst_shell_light.png` and `tst_shell_dark.png` with the sidebar collapsed, plus `tst_shell_sidebar_light.png` and `tst_shell_sidebar_dark.png` with it open.

## Gotchas

- There is no `noteTitle` widget and no Open or Save tool button in `titleRow`. File actions live on `QAction`s, the sidebar, and the fallback menu.
- `findChild("editor")` can return a hidden stacked editor. Drive the current tab through `editorStack`.
- Close prompts are `QMessageBox::question`. Answer them with real button clicks, not `setModified`. On macOS `windowTitle()` of that box is empty; dismiss the box before asserting so a failed check cannot hang `exec()`.
