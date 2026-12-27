# Tabs

The window keeps an integrated title-bar row with a far-left sidebar toggle, floating pill tabs, and a New note control. Collapsed chrome shows `sidebarOpenButton`. Expanded chrome shows `menuButton` and `sidebarCloseButton` over the 220px sidebar. Each tab is a plain-text editor. Closing the last tab leaves one empty Untitled note.

## Sub-features

- `tabs-row` shows `titleRow` above `contentRow` (`sidebar` + `editorSurface`). Collapsed: `sidebarOpenButton`, then `tabBar` and `newTabButton`. Expanded: `menuButton` and `sidebarCloseButton`, tab strip at x = 236.
- `tabs-sidebar` keeps `sidebar` hidden at startup. Clicking `sidebarOpenButton` expands it and hides that button. `sidebar` holds Open Notes and `sidebarTabList`. File actions live on `MainWindow` and the InstantPopup `QMenu` on `menuButton`. `toggleSidebarAction` (`Ctrl+\` / `⌘\`) toggles the sidebar without moving focus or inserting text.
- `tabs-menu` keeps those same actions on `MainWindow` and on the InstantPopup `QMenu`: New tab, Open…, Save, Save As…, Close tab, and Quit.
- `tabs-close` prompts Save | Discard | Cancel on a modified tab and never leaves the window without a tab.
- `tabs-preview` splits `editorSurface` with `editorSplitter` (`handleWidth() == 1`) and `markdownPreview` (`QTextBrowser`, `openLinks() == false`). Shortcut `Ctrl+Shift+M`.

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

- **Open the shell.** Run `QT_QPA_PLATFORM=offscreen ctest --preset linux-debug -R tst_shell --output-on-failure --verbose` with `CIMPLENOTE_ARTIFACT_DIR` set. The test finds `objectName` values `shell`, `titleRow`, `sidebarOpenButton`, `menuButton`, `sidebarCloseButton`, `tabBar`, `newTabButton`, `sidebar`, `sidebarTabList`, `toggleSidebarAction`, `editorSplitter`, `markdownPreview`, and `editor`.
- **Drive tabs.** The same test clicks `newTabButton`, types into `editor`, clicks `sidebar` rows, and uses `QKeySequence::NextChild` / `PreviousChild`. It does not call setters for marker state.
- **Read the chrome back.** Action texts are `New tab`, `Open…`, `Save`, `Save As…`, `Close tab`, and `Quit`. Window title is `<note title> - CimpleNote`. `sidebar` is hidden until `sidebarOpenButton` is clicked. `sidebarOpenButton` tooltip is `Expand Sidebar ` plus the native `Ctrl+\` / `⌘\` text; `sidebarCloseButton` is `Collapse Sidebar ` plus the same. There is no `sidebarPreviewRow`.
- **Proof.** The test writes `tst_shell_light.png` and `tst_shell_dark.png` with the sidebar collapsed, `tst_shell_sidebar_light.png` and `tst_shell_sidebar_dark.png` with it open, plus `tst_shell_preview_light.png` and `tst_shell_preview_dark.png` with the split preview open.

## Gotchas

- There is no `noteTitle` widget and no Open or Save tool button in `titleRow`. File actions live on `QAction`s and the InstantPopup on `menuButton`.
- `findChild("editor")` can return a hidden stacked editor. Drive the current tab through `editorStack`.
- Close prompts are `QMessageBox::question`. Answer them with real button clicks, not `setModified`. On macOS `windowTitle()` of that box is empty; dismiss the box before asserting so a failed check cannot hang `exec()`.
