# CimpleNote UI spec (U4, option A) — LOCKED 2026-12-05 13:12 ICT (owner)

Locked by Keel from Rotanak's yes at 13:12 ICT: "Yes, lock the a3 header and tab design."
Source: `mockups/SPEC-DRAFT-a3.md` (sha256 `2eb8947b`) and `mockups/option-a3-compare.png` (sha256 `e0cc0ad1`), plus the `mockups/option-a3-*.png` set those were built from. If this file and the PNGs disagree, this file wins. The coder makes no design decisions. Anything not covered here: stop and ask Keel via Atlas.
U4 copies this file verbatim to `src/app/UI-SPEC.md` and the a3 reference PNGs to `.cursor/skills/verify-cimplenote/reference/`.
Title-bar behaviour that CI cannot prove (drag, snap, DPI, traffic-light overlap) is the manual checklist in `RISK-titlebar.md` (sha256 `d651848b`). U4 is not done for an OS until Rotanak ticks that OS.

## 1. Per-OS window
- Style: `QApplication::setStyle("Fusion")` on Windows, Linux and macOS. The look is the same everywhere. Rejected: native styles (`windows11`, `macos`), because they ignore most of `QPalette` and the locked look would not hold.
- Fonts: system fonts only, nothing vendored. Chrome = `QApplication::font()`. Editor = `QFontDatabase::systemFont(QFontDatabase::FixedFont)`. Line height is the default; the mockup's 22px is not required.
- Sizes are device-independent px. Tolerance ±1px for font-driven heights; exact for the fixed sizes in §4.
- Default window size 1200×760, minimum 640×400.
- Window title is `setWindowTitle("<note title> - CimpleNote")` for the taskbar, Alt+Tab and accessibility. `<note title>` follows §7 (empty → `Untitled`). U1's `tst_smoke` title assert `CimpleNote` is updated in U4 to this format.

macOS and Windows use `Qt::ExpandedClientAreaHint` + `Qt::NoTitleBarBackgroundHint` (Qt 6.9+; we pin 6.12). Stock Qt, no native Objective-C, no Win32 custom code, no QWindowKit.

- macOS: native traffic lights stay at their native spot (12px circles, 8px apart, first at x=13, centred at y≈14 in the 28px band). The row matches the lights, not the other way round. In full screen the lights vanish and the left inset becomes 8.
- Windows: Qt's Windows plugin paints the caption buttons (46×32 at 100% scale, glyph 10×10, 1px stroke, colour `Text`), flush with the top-right of the 32px row (right inset 146 = 3×46). The Snap Layouts hover flyout is accepted as missing. Win+Z and drag-to-edge snap stay. Caption hover/pressed colours are the Win11 stand-ins in SPEC-DRAFT-a3 (not `QPalette` roles): min/max hover `#D6D9DD` / `#2A2E34`, pressed `#C8CCD2` / `#252A2F`; close hover `#C42B1C` glyph `#FFFFFF`; close pressed `#C73E31` / `#B32A1D` glyph `#FFFFFF`; inactive glyph `Disabled` Text.

Linux: `Qt::ExpandedClientAreaHint` is not implemented on X11 or Wayland. Linux is a frameless window (`Qt::FramelessWindowHint`) that draws its own controls, drag area and resize edges. Controls are chosen at runtime from `XDG_CURRENT_DESKTOP`:

| Desktop | Controls | Notes |
|---|---|---|
| KDE or unknown | Minimize, maximize, close at the right | Breeze-like: 24×24 square, 2px radius, 12px glyphs, 4px gap, 8px right margin. Hover `Light`, pressed `Midlight`. |
| GNOME | Close only | Adwaita-like: 24×24 round button at the right, 8px margin. Glyph 12px, stroke 1.5. Fill light `rgba(26,31,38,.08)`, hover `.14`, pressed `.22`; dark `rgba(230,232,235,.10)`, `.17`, `.25`. |
| Hyprland, sway, i3, or any other tiling WM | Close only | Flat 24×24, 3px radius, no fill at rest, hover `Light`, pressed `Midlight`. No minimize. No resize zones, no maximize and no outline. Rotanak's daily driver is Omarchy (Hyprland). |

- Drag: mouse press on empty row space calls `QWindow::startSystemMove()` (from the press handler; required on Wayland). Double-click toggles maximize (macOS: zoom), except on tilers.
- Resize: an invisible 6px hit zone on every edge and corner calls `startSystemResize`. Off when maximized, and on tilers (the WM sizes the window). The zone is not a visible chrome element.
- Border: a 1px `Mid` outline around the window on GNOME and KDE (frameless, no compositor shadow). No outline on tilers (the WM draws its own border and gaps). Hyprland mockup gap (`#5A6570` / `#0B0D10`) and WM border (`#2AA8C8`) are stand-ins for wallpaper and the compositor, not `QPalette` roles and not painted by the app.

## 2. One row
`QMainWindow` → central `QWidget` (`objectName: shell`), `QVBoxLayout`, margins 0, spacing 0:

1. Title-bar row (`objectName: titleRow`). Height **32** on Windows and Linux (matches the Win11 46×32 caption buttons; the buttons fill the row exactly). Height **28** on macOS (native traffic lights untouched). Background `AlternateBase`. A 1px `Mid` bottom hairline is painted as an overlay so it does not shrink the content box.
2. Editors: `QStackedWidget` (`editorStack`), one `QPlainTextEdit` per tab, each with `objectName: editor`; the current one is the visible one. The stack order follows `QTabBar::tabMoved`. There is no row between `titleRow` and the editor.

The row is one horizontal layout. Order:

```
[mac inset] Menu | tabs | + | ....free drag space.... | [window controls]
```

- macOS left inset is **78px padding** on `titleRow` (not a layout child), so the native lights have 13px clear and content starts at 78. Windows right inset is 146px padding (Qt-painted captions, not our widgets). Linux right inset is 92 (KDE/unknown) or 40 (GNOME/Hyprland) for the buttons we draw, which are trailing children of the row layout, not interactive file/app controls.
- `menuButton` (`QToolButton`, objectName `menuButton`) is the **first child** of the row layout on every OS. 24×24, Lucide `menu`, 16px icon, tooltip `Menu`, auto-raise, radius 3. On Windows, KDE, GNOME and Hyprland it sits at the far left of the row (8px pad from the content edge). On macOS it sits immediately after the 78px inset. Then 8px before the tabs. Hover `Light`, pressed `Midlight`, focus 1px `Highlight` inset with `Light` fill, open state same as hover. This is the only file/app control in the row. The button opens a `QMenu` anchored under it and **left-aligned** to it.
- Tabs: `QTabBar` (`tabBar`), closable, movable, `documentMode` true, `usesScrollButtons` when they overflow. Tabs fill the full row height. Max width 200, `ElideRight`.
- `+` (`QToolButton`, objectName `newTabButton`, bound to `newTabAction`): 24×24 on every OS, 16px Lucide `plus`, 4px after the last tab, tooltip `New note`.
- Drag space: one empty widget (`objectName: dragRegion`), `flex`/stretch, minimum width 48px, ignores mouse events for other handlers and calls `windowHandle()->startSystemMove()` on left press. The tab bar is width-capped; tabs never push into the free space. Every pixel of the row that is not a tab, the `+`, `menuButton` or an OS control is drag region. Right click on the free space opens the OS window menu where the OS has one. Tab drag-reorder stays inside the tab bar; dragging a tab out of the bar is not supported in this unit.
- The right side holds only the caption/window controls (none extra on macOS).

No `QTabWidget`. No status bar. No `QMenuBar`. No separate 40px header, no Open/Save tool buttons in the row, and no separate note-title label: there is no `noteTitle` object. The active tab already shows the note title.

Active tab: no accent strip on the top edge. It is distinguished only by sharing the editor `Base` background (it merges into the editor) and covering the row hairline. 3px top radii. Owner request 2026-12-05 12:58 ICT.

Shared centre line: every icon's ink bounding-box centre sits on the row's vertical middle within 0.5px (row-local y = 16 on Windows/Linux, 14 on macOS). That covers tab text, the 16×16 close/modified slot (glyph 12×12), `+` and Menu (24×24, 16×16 icon), the Win11 caption glyphs, the GNOME/KDE/Hyprland controls and the macOS traffic lights.

## 3. Palette (installed by `src/app/Theme.cpp`, the ONLY file in `src/` allowed hex colours)
`Theme::apply(Qt::ColorScheme)` builds a full `QPalette` from this table, calls `QApplication::setPalette`, then reloads the stylesheet (§5). It is called at startup with `styleHints()->colorScheme()` and on every `colorSchemeChanged`. `Qt::ColorScheme::Unknown` means Light.

| Role | Light | Dark |
|---|---|---|
| Window, Button | `#D8DCE2` | `#22272E` |
| Base | `#F3F5F7` | `#171B20` |
| AlternateBase | `#E4E7EB` | `#1C2127` |
| Text, WindowText, ButtonText | `#1A1F26` | `#E6E8EB` |
| Highlight | `#3E5C8A` | `#6B8FC4` |
| HighlightedText | `#F3F5F7` | `#171B20` |
| Mid | `#B0B6BE` | `#3E4650` |
| Midlight | `#C4C9D0` | `#323940` |
| Dark | `#7A828C` | `#0F1215` |
| Light | `#EEF0F3` | `#2C333B` |
| ToolTipBase | `#1A1F26` | `#E6E8EB` |
| ToolTipText | `#F3F5F7` | `#171B20` |
| PlaceholderText | same as Disabled Text | same |
| Disabled group: Text, WindowText, ButtonText | `#7A828C` | `#8A929C` |
All other roles in the Disabled group copy the Active group.

## 4. Sizes and type
| Thing | Value |
|---|---|
| Title-bar row (`titleRow`) | 32 high on Windows and Linux; 28 high on macOS; tabs fill that height |
| Tab | padding left 12, right 8; 6px gap before the close/marker slot; min width 80, max width **200**; text `ElideRight` |
| Tab text | chrome font, pixel size 12; active tab weight 500, others 400 |
| Close/marker slot | 16×16 `TabButton` (§6), `QTabBar::RightSide` |
| `menuButton` | 24×24, icon 16×16, auto-raise, radius 3; 8px after the OS inset / content edge, 8px before the tabs |
| `newTabButton` | 24×24, icon 16×16, auto-raise, radius 3; 4px after the last tab |
| `dragRegion` | stretch, minimum width 48 |
| Menu panel | min-width 252, 2px radius, 1px `Mid` border, no shadow, `Base` fill, 4px 0 padding |
| Menu item | height 28; padding 0 12; 13px text; gap 28 between label and shortcut |
| Menu separator | 1px `Mid`, margin 4px 8px, between Save As… and Close tab |
| Editor | fixed font pixel size 14, frame none, document margin 12, no placeholder text |
| Tooltip | chrome font pixel size 12, padding 4×8, radius 2, 1px Mid border |

## 5. Stylesheet
One file `resources/style/app.qss`, in the Qt resource file, applied with `qApp->setStyleSheet`. Colours only as `palette(<role>)`, never hex or `rgb()` (`repo_rules` checks). It holds only what `QPalette` can't express:
- Title-bar row background `palette(alternate-base)`. 1px `palette(mid)` bottom hairline painted as an overlay (does not shrink the 32/28px content box).
- Inactive tabs transparent, so the hairline shows under them.
- Selected tab: background `palette(base)` (same as the editor), 3px top radii, no accent strip on the top edge, no bottom border; the tab covers the hairline and merges into the editor.
- Hover tab (not selected): background `palette(light)`.
- Tool buttons (`menuButton`, `newTabButton`): transparent; hover `palette(light)`; pressed `palette(midlight)`; focus 1px `palette(highlight)` border inset 2 with `palette(light)` fill; radius 3. `menuButton` open state is the same as hover.
- `QMenu`: `palette(base)` fill, 1px `palette(mid)` border, 2px radius, no shadow. Item hover: `palette(highlight)` fill, `palette(highlighted-text)` for label and shortcut. Disabled: Disabled Text for label and shortcut.
- Tooltip: `QToolTip` per §4.
- Linux GNOME/KDE window: 1px `palette(mid)` outline. No outline on tilers.
Live switch = `Theme::apply` sets the palette, then re-sets the same stylesheet string so `palette()` refs resolve again.

## 6. Tab close button and unsaved marker
Class `TabButton` (`src/app/TabButton.{h,cpp}`), a `QAbstractButton` painted with `QPainter` from palette roles, 16×16, tooltip `Close`.
| Tab state | Not hovered | Hovered (tab or button) |
|---|---|---|
| Inactive, clean | hidden (paints nothing, still takes space so tab width is stable) | Lucide `x` 12×12, stroke 2, ButtonText, on a radius-3 Mid fill |
| Inactive, modified | 6px disc, Text | `x` as above |
| Active, clean | `x` 12×12, no fill | `x` on Mid fill |
| Active, modified | 6px disc, Text | `x` on Mid fill |
Clicking `x` closes the tab (§7). The disc is visible on every modified tab, including the active one, until hover.

## 7. Behaviour
The hamburger opens a `QMenu` anchored under `menuButton` and left-aligned to it. No other items than the list below. No icon column. Shortcuts right-aligned in the item, shown with `QKeySequence::NativeText` (macOS shows ⌘ and ⇧). Typographic ellipsis in `Open…` and `Save As…`.

| Action | Menu text (exact) | Shortcut | Tooltip (exact, icon-only) | Result |
|---|---|---|---|---|
| `newTabAction` | `New tab` | `QKeySequence::New` (Ctrl+N) | `New note` (on `newTabButton` only) | new tab `Untitled`, empty, becomes current, editor focused |
| `openAction` | `Open…` | `QKeySequence::Open` (Ctrl+O) | — | file dialog; opens the file in a new tab; if it is already open, switch to that tab |
| `saveAction` | `Save` | `QKeySequence::Save` (Ctrl+S) | — | saves the current tab through `safeWrite`; Untitled → Save As dialog. Disabled when the current tab is not modified |
| `saveAsAction` | `Save As…` | `QKeySequence::SaveAs` (Ctrl+Shift+S) | — | Save As dialog, then `safeWrite` |
| — | separator | — | — | between Save As… and Close tab |
| `closeTabAction` | `Close tab` | `QKeySequence::Close` (Ctrl+W); also the tab `x` | `Close` (on `TabButton` only) | clean: closes. Modified: prompt (below) |
| `quitAction` | `Quit` | `QKeySequence::Quit` (Ctrl+Q) | — | close the window (prompts as below) |
| next / prev tab | not in the menu | `QKeySequence::NextChild` / `QKeySequence::PreviousChild` (Qt picks the right keys per OS; never a hand-written Ctrl+Tab, which is ⌘Tab on macOS) | — | wraps around |

- Tab text = the note's first non-empty line, trimmed; empty → `Untitled`. Updated on every edit. The same string is the `<note title>` in the window title (§1). There is no `noteTitle` object.
- Modified = the document's `isModified()`; `saveAction` and the marker follow `modificationChanged`.
- Close prompt: `QMessageBox::question` titled `CimpleNote`, text `Save changes to "<title>"?`, buttons Save | Discard | Cancel, default Save, Escape = Cancel. Save → `safeWrite` (on failure: error dialog, tab stays open). Discard → close. Cancel → nothing changes (text, cursor, undo kept).
- Closing the last tab opens a new empty `Untitled` tab; the window is never tab-less.
- Closing the window (including `quitAction`): prompt for each modified tab in tab order; any Cancel aborts the whole close.
- Reorder by drag (`setMovable(true)`); the stack and the close order follow.
- Startup: one empty `Untitled` tab.

## 8. Icons
Lucide (ISC, Rotanak's yes 12:24 PM ICT): `plus`, `menu`, `x`, vendored as the upstream SVG files in `resources/icons/` with the licence at `LICENSES/Lucide-ISC.txt` and a line in `THIRD-PARTY-NOTICES.md`. `folder-open` and `save` are not used (the file actions live in the Menu as text). Rendered by `src/app/Icons.{h,cpp}`: read the SVG, replace `currentColor` with the ButtonText hex of the current palette, render with `QSvgRenderer` at 16×16 × devicePixelRatio, cache per scheme, re-render on scheme change. Disabled icon uses the Disabled ButtonText. This adds the Qt module `Qt6::Svg` (part of Qt 6, same LGPL, same install; deploy tools pick it up). `x` on `TabButton` is drawn from the same SVG at 12×12. OS controls (traffic lights, Win11 caption glyphs, GNOME/KDE/Hyprland buttons) are drawn by the OS or by us as chrome, not from this icon set.

## 9. What the tests assert (`tst_shell`, `tst_theme`)
Assertions name the exact objectName, text, shortcut or path (team rule #8199). Real `QTest` input, no setters.
- objectName `menuButton` exists and is the first child in the row layout (`titleRow`).
- The `QMenu` on `menuButton` has action texts and shortcuts exactly as listed in §7: `New tab`, `Open…`, `Save`, `Save As…`, separator, `Close tab`, `Quit`, with `QKeySequence::New`, `Open`, `Save`, `SaveAs`, `Close`, `Quit` respectively. `saveAction` is disabled on an unmodified tab and enabled when that tab is modified.
- There is no `noteTitle` object. There is no Open or Save tool button in `titleRow`.
- Row height (`titleRow`) is 32 on non-mac and 28 on mac.
- `newTabButton` is 24×24, `menuButton` is 24×24, `TabButton` is 16×16. `titleRow` sits above the current `editor` with no widget between them.
- Tab max width 200: a 300-character title elides and the tab is ≤ 200 wide.
- Palette: for each scheme, every role in §3 equals the table hex exactly (`QColor::name()`).
- Tooltips equal §7 exactly: `newTabButton` is `New note`, `menuButton` is `Menu`, `TabButton` is `Close`.
- The marker state table in §6, driven by real `QTest` mouse moves and key presses (no setters).
- The close prompt: Cancel keeps text, cursor position and undo; Discard closes; Save writes through `safeWrite` (sha256 of the file = sha256 of the text as UTF-8).
- Window title is exactly `<note title> - CimpleNote` (empty tab: `Untitled - CimpleNote`).
- `grab()` PNG of the window per OS per scheme (6 PNGs) uploaded next to the a3 reference PNGs; Keel compares them by eye against this spec before the PR is accepted.
- Manual checklist: `RISK-titlebar.md` (sha256 `d651848b`). CI does not tick those lines.
