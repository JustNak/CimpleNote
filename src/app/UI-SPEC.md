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

## 10. U4 floating UI revision (Keel, 2026-12-26 ICT; §10.0 tweak 16:03 ICT; §10.9–§10.10 polish 2026-12-27 ICT) — supersedes the flat layout of PR #9 `11c02192`

Status: merge of PR #9 is HELD. Rotanak reviewed the PR #9 screenshots and asked for "a cohesive, proper floating UI rather than the current flat topbar/sidebar cutout layout" (via Atlas, `ask-ivflv4`). Forge implemented that first §10 on PR #9 at `47185b6e` ("Float the sidebar and editor as 10px cards on a shared frame"). Rotanak then asked for the §10.0 tweak below: one unified frame that includes the sidebar, and a single lifted note card. This section is the spec for that revision. Where §10 conflicts with §1–§9 or with what PR #9 ships, §10 wins. Everything §10 does not mention stays as PR #9 ships it (behaviour, texts, shortcuts, tooltips, per-OS window flags, Linux frameless chrome, resize bands, close prompts). Forge copies this file, including §10, to `src/app/UI-SPEC.md` in the revision commit. The coder makes no design decisions; anything not covered here: stop and ask Keel via Atlas.

Design read: existing screen, a calm desktop notes app. Dials: VARIANCE 3, MOTION 2, DENSITY match existing (PR #9 spacing, 12px chrome text, 14px editor text, 220px sidebar).

What PR #9 `11c02192` shipped (measured from the CI grabs, 800×600): `titleRow` 36px (Linux/Windows) / 32px (macOS) and the editor share `Base`; the 220px `sidebar` is `AlternateBase` with a 1px `Mid` right border at x=219, flush to the left edge, flush to the bottom edge, and starting directly under `titleRow` (top y=36 / 32). That flush join is the flat cutout seam this section removes.

### 10.0 Tweak (Rotanak, 2026-12-26 16:03 ICT): unified frame + single lifted note card
Supersedes every §10 line below that describes the sidebar as a bordered, filled floating card.
- `shell`, `titleRow` **and** the collapsible `sidebar` form **one unified quiet `frameBg` surface**: `Window` `#D8DCE2` in Light, `Base` `#171B20` in Dark.
- The sidebar is flush with the frame: no rounded-rect card fill, no 1px hairline around the sidebar, no card elevation. Its `sidebar` widget paints no background of its own (transparent, or exactly `frameBg`).
- The sidebar keeps its 220px column and position (§10.1): x = 8, y = 40 (macOS 36), 8px gap to `editorSurface`.
- Inside the sidebar, hover, the active/selected note row and the row highlight use **`AlternateBase`** (`#E4E7EB` Light, `#1C2127` Dark). It sits between `frameBg` and the note card in both schemes, so it stays quieter than the lifted card. The previous sidebar row highlight `Light` (`#EEF0F3` / `#2C333B`) is no longer used inside the sidebar: in Dark, `Light` `#2C333B` is lighter than the note card `#22272E` and would compete with it.
- `editorSurface` is the **only** lifted, 10px-rounded floating card: `Base` `#F3F5F7` Light, `Window` `#22272E` Dark, with its 1px `Midlight` hairline (`#C4C9D0` Light, `#323940` Dark). Insets unchanged: 8px from the left (collapsed), right and bottom window edges, 4px below `titleRow`, 8px right of the sidebar when open.
- Unchanged by the tweak: pure antialiased `QPainter` rules (§10.4), bare-stroke Lucide icons, zero tinted icon containers, zero decorative pills, the U5b split-pane lock (§10.7), and the verbatim copy to `src/app/UI-SPEC.md`.
- The HiDPI `TabButton.cpp` fix (§10.6) already landed on PR #9 at `47185b6e` and stays preserved.

### 10.1 Spatial system
All values are device-independent px, exact (±0 on geometry; ±1 only for font-driven text).

| Token | Value |
|---|---|
| Outer margin `m` | **8** on left, right and bottom of the window |
| Gap below `titleRow` | **4** (top of the sidebar column and of `editorSurface` = `titleRow` bottom + 4) |
| Gap between sidebar column and editor surface | **8** |
| Corner radius `R` | **10** on `editorSurface`, all four corners. Locked. The sidebar has no corners (it is part of the frame). Rejected: 12, because the inner list rows and pills are radius 6 and 12 reads as a card UI inside an 8px frame. |
| Hairline | **1** logical px, `surfaceBorder` (§10.3), around `editorSurface` only |
| Sidebar width | **220** (unchanged) |
| `titleRow` height | **36** Linux/Windows, **32** macOS (unchanged from PR #9) |

Window coordinates, origin top-left of the client area, `W`×`H`:

| Element | x | y | width | height |
|---|---|---|---|---|
| `titleRow` | 0 | 0 | W | 36 (mac 32) |
| `sidebar` (expanded) | 8 | 40 (mac 36) | 220 | H − top − 8 |
| editor surface `editorSurface`, sidebar expanded | 236 | 40 (mac 36) | W − 236 − 8 (= W − 244) | H − top − 8 |
| editor surface `editorSurface`, sidebar collapsed | 8 | 40 (mac 36) | W − 16 | H − top − 8 |

- Outer frame: `shell`, `titleRow` and the `sidebar` area are one `frameBg` surface (§10.3). There is **no** full-width horizontal divider under `titleRow`, and **no** vertical seam between the sidebar and the editor area. The only line in the content area is the 1px hairline around `editorSurface` (plus the existing 1px Linux GNOME/KDE window outline, unchanged).
- Top chrome row: `titleRow` sits directly on the frame, same fill, no slab. Order unchanged: `[mac inset] menuButton | tabs | + | dragRegion | [window controls]`. `menuButton` is the sidebar toggle (unchanged from PR #9; click toggles `sidebar`; the DelayedPopup `QMenu` stays the fallback).
- Tabs stay the PR #9 pills: radius 6, `margin: 4px 2px`, painted height 28 (y=4..31) on Linux/Windows and 24 (y=4..27) on macOS, active fill `Light`, weight 500, inactive transparent with Disabled Text, hover `Light`. **No active-tab top lightbar, no tab outline.** The active pill stays the `Light` lift on the frame.
- `+` (`newTabButton`) and `menuButton` stay 24×24, radius 6, bare-stroke 16px Lucide icons.
- Alignment grid (Linux, Windows, macOS full screen):
  - `menuButton` left edge x = **8**, equal to the left edge of the `sidebar` column below it and to the left edge of `editorSurface` when the sidebar is collapsed.
  - `menuButton` right edge x = 32; 8px gap; the tab bar starts at x = **40**, and the first painted pill starts at x = **42** (the tab's 2px horizontal QSS margin).
  - The sidebar's inner content keeps its PR #9 insets (layout margins 8, list rows start 2px further in), so the `Open Notes` heading starts at window x = 8 + 8 = 16.
- macOS windowed: native traffic lights stay at their native spot; `menuButton` left edge stays at the 78px inset (unchanged). The `sidebar` column still starts at x = 8, so it runs under the lights' column but below the row. Rejected: starting the sidebar at x = 78 on macOS, which leaves a 70px dead frame gutter and makes the collapsed/expanded editor left edge differ per OS.
- Right side: window controls unchanged per OS (Windows 146px caption inset, Linux KDE 92 / GNOME and tilers 40). The right edge of `editorSurface` is W − 8 on every OS.
- Maximized, full screen and tilers keep the same 8 / 4 insets, so the floating look does not snap flat.
- Linux resize bands stay 6px left/right/bottom and 4px top (`kTop = 4`), inside the 8px frame margin, so they never overlap `editorSurface`.
- Inside, content padding is unchanged: `editorPage` margins 32 left/right, 28 top/bottom, measured from the inside of `editorSurface`; sidebar layout margins 8, 12, 8, 12.

### 10.2 Sidebar and editor surface
- `sidebar` (`objectName: sidebar`): a 220px column on the unified frame (§10.0), positioned per §10.1. No card fill, no radius, no border on any side. Hidden at startup (unchanged). Contents unchanged: `Open Notes` heading, `sidebarTabList`, `sidebarDivider`, and the six text rows `sidebarNewTab`, `sidebarOpen`, `sidebarSave`, `sidebarSaveAs`, `sidebarCloseTab`, `sidebarQuit` with their native shortcut hints. The divider inside the sidebar stays.
- Sidebar row states: `sidebarTabList` rows and the six file-action rows paint `AlternateBase` on hover and on the selected/current note row, radius 6 (unchanged shape). Rest state is `frameBg`. Pressed may use `Midlight`. No other fill inside the sidebar.
- Progressive disclosure: file and tab actions live in the sidebar, so the collapsed default view is only the top row and the note card. Every shortcut in §7 keeps working while the sidebar is collapsed (actions stay on `MainWindow`, unchanged).
- Editor surface (`objectName: editorSurface`, container around `editorStack`): the only floating card, inset per §10.1, radius 10, fill `surfaceBg`, 1px `surfaceBorder` hairline. `editorStack` and each `editorPage` / `editor` are transparent-backed or filled `surfaceBg`, never `Base` when `surfaceBg` differs from `Base` (dark mode, §10.3).
- Collapse/expand is immediate (MOTION 2: no slide animation in this revision). If an animation is added later it only moves geometry, ≤ 150 ms, ease-out, and honours reduced motion.

### 10.3 Surface tokens
No new hex values. `src/app/Theme.cpp` stays the only file in `src/` with hex colours, and its palette table (§3) is unchanged, so the §9 palette assertions stay valid. The semantic names below are aliases resolved from existing `QPalette` roles in code, never new hex.

| Semantic name | Light role | Light hex | Dark role | Dark hex |
|---|---|---|---|---|
| `frameBg` (`shell`, `titleRow`, `sidebar` area) | `Window` | `#D8DCE2` | `Base` | `#171B20` |
| `sidebarRowBg` (sidebar hover / selected row) | `AlternateBase` | `#E4E7EB` | `AlternateBase` | `#1C2127` |
| `surfaceBg` (`editorSurface`, the note card) | `Base` | `#F3F5F7` | `Window` | `#22272E` |
| `surfaceBorder` (`editorSurface` hairline, split divider) | `Midlight` | `#C4C9D0` | `Midlight` | `#323940` |

`47185b6e` paints the sidebar card with a `sidebarBg` = `AlternateBase` helper. After the tweak that fill goes away; `AlternateBase` moves to the sidebar row highlight (`sidebarRowBg`).

Hierarchy: in both schemes the frame (including the sidebar) is the lowest tone, the sidebar row highlight sits one step up, and the note card is the lightest, lifted tone (soft near-white `#F3F5F7` in light, lifted charcoal `#22272E` in dark). No pure `#000000` or `#FFFFFF`.
Why the dark mapping differs from light: in dark mode `Base` `#171B20` is the darkest surface and `Window` `#22272E` is lighter, so reusing `Base` for the note card would make it darker than its frame and read as a hole, not a lifted card.
Top-row tab pills and hover fills stay `Light` (`#EEF0F3` / `#2C333B`).
Rejected: adding new hex entries to the palette, because the existing roles already give the tonal ladder in both schemes.

### 10.4 Painting and performance
- `editorSurface` paints itself in its `paintEvent` with `QPainter`, `QPainter::Antialiasing` on: fill `drawRoundedRect(rect, 10, 10)`, then the hairline. The sidebar paints no card shape.
- Hairline: `QPen` width 1.0 logical px (not cosmetic), colour `surfaceBorder`, no brush. Stroke path is the card rect inset by 0.5 px on every side with radius 9.5, so the 1px stroke lies fully inside the card and stays crisp at 1x and 2x.
- Corners: children must not paint square corners over the card radius. Use a mouse-transparent overlay child that repaints the four corner cut-outs in `frameBg` and then the hairline on top, or inset children so they never reach the corner arcs. Do **not** use `QWidget::setMask` for the rounded shape (region masks are not antialiased and give jagged corners).
- Scrollbars and editor content stay inside the hairline (1px inset from the card edge).
- **Forbidden:** `QGraphicsDropShadowEffect`, `QGraphicsBlurEffect`, any blur shader, any offscreen blur or shadow layer, and translucent window backgrounds. Lift comes only from tone plus the hairline.
- Budget: `tst_theme` stays **< 16 ms** per scheme switch (same budget as today; never edit the budget). Resize and typing must show no paint regression against PR #9.
- `resources/style/app.qss` keeps colours as `palette(<role>)` only. The dark `surfaceBg` = `Window` and `frameBg` = `Base` mappings cannot be written as one `palette()` role for both schemes, so those fills are painted in C++ from the palette, not in QSS.

### 10.5 Taste and anti-slop (locked)
- Bare-stroke Lucide icons only, rendered as today (`Icons::stroke`, ButtonText colour). No tinted rounded-square or circular icon containers.
- No decorative pills. Pills are only the tabs, the sidebar row hover/selection and button hover fills that already exist.
- No active-tab top lightbar, no heavy outlines, no gradients, no glass.
- One card radius: 10, on `editorSurface` only. Inner controls keep their existing radii (6 pills and list rows, 3 Linux caption buttons).

### 10.6 HiDPI `TabButton` glyph fix (landed on PR #9 at `47185b6e`, stays preserved)
Lens (non-blocking Low, `reviews/LENS-PR9-U4.md`) found that the tab close `x` was drawn with a logical-sized source rect. `QPainter::drawPixmap(target, pixmap, source)` takes `source` in pixmap device pixels, so at 2x the 24×24 device pixmap was cropped to its top-left quarter. CI runs at 1x, so it passed there.

At `11c02192` the two calls were on lines **136** and **155**, and each passed `QRectF(QPointF(0, 0), QSizeF(glyph.size()) / glyph.devicePixelRatio())` as the source. Lines 135 and 154, which Lens cited, are the `const qreal y = (height() - 12) / 2.0;` lines directly above them.

Landed at `47185b6e`, line 136 (hover branch):
```cpp
        painter.drawPixmap(QRectF(x, y, 12, 12), glyph, QRectF());
```
Landed at `47185b6e`, line 155 (active, clean branch):
```cpp
    painter.drawPixmap(QRectF(x, y, 12, 12), glyph, QRectF());
```
The null source rect draws the whole pixmap. `47185b6e` also added `hidpiTabGlyphNotCropped` to `tst_shell`, which checks all four quadrants of the glyph and skips unless the device pixel ratio is at least 1.5. Keep both lines and that test as they are; do not reintroduce a logical-sized source rect.

### 10.7 U5b preview lock (Rotanak's pick via Atlas `ask-ivflv4`; details locked 2026-12-26 via Forge `ask-7w7h7g`)
- U5b preview is a **split pane**: editor and live preview side by side **inside** `editorSurface`, editor on the left, preview on the right.
- **Split geometry:** Default **50/50** horizontal split using a zero-chrome `QSplitter` inside `editorSurface` (`handleWidth() == 1`, painted in `surfaceBorder` / `Midlight` hairline — no grip dots, no bevel, no gap, no second floating card, no shadow; draggable with 200px min width per pane). Split open or closed, `editorSurface` keeps the §10.1 insets, radius 10 and hairline.
- **Widget & safety:** Use **`QTextBrowser`** (`QFrame::NoFrame`, `setOpenLinks(false)`) with `anchorClicked` opening only `http`/`https` URLs via `QDesktopServices::openUrl` (ignore `file://` and other schemes). Rejected: read-only `QTextEdit` (no native link cursor/activation), `QtWebEngine` (violates pure Qt Widgets / binary & RAM budgets).
- **Styling & typography (font size locked 2026-12-27 ICT):** Derive preview background, text, code-block fill (`AlternateBase`), blockquote/table/code hairlines (`Midlight`), and link color (`Link`) strictly from the active `QPalette` / `Theme` roles — zero hardcoded hex outside `Theme.cpp`, matching the editor's inner padding, and updating live on `QStyleHints::colorSchemeChanged` within the `< 16 ms` `tst_theme` budget. Lock body text size to **`14px`** (matching the `14px` editor text; set via `QFont::setPixelSize(14)` on `document()->setDefaultFont(...)` **and** `body { font-size: 14px; }` in the document stylesheet — **never `pt`**, which caused ~9–10px rendering across DPIs). Proportional px scale: inline/fenced code **`13px`** (`QFontDatabase::FixedFont`), `h1: 22px`, `h2: 18px`, `h3: 16px`, `h4–h6: 14px` (semibold/bold), body line-height ~1.55.
- **Debounce & fast-mode guard:** Debounce live preview HTML regeneration at **120 ms** (`QTimer` single-shot) on `textChanged` only while the preview pane is open; do **zero** preview work when closed. In fast mode (≥50 MB), disable live preview and show one quiet centered line (`Preview unavailable for large files`).
- **Scroll:** **Independent scroll** in v1 (zero scroll-sync jank or anchor-mapping complexity).
- **Sidebar row & shortcut:** The preview toggle lives in the collapsible sidebar as a single checkable row labeled **`Preview`** (active state uses `AlternateBase` per §10.3, never `Light`), with right-aligned shortcut hint **`Ctrl+Shift+M`** (`⇧⌘M` on macOS). Locked shortcut: **`QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_M)`** (works while sidebar is collapsed; zero conflict with `Ctrl+Shift+P` command palettes, `Ctrl+Shift+V` paste-plain-text, or `Cmd+M` macOS minimize).

### 10.8 Verification gate for the revision (before Rotanak is asked to merge)
- `tst_theme` < 16 ms per scheme switch, reported with numbers.
- All existing `tst_shell`, `tst_theme`, `tst_smoke` checks pass, updated only where §10 changes geometry or colour: row heights 36/32, pill y-ranges, sidebar width 220, menu contents, shortcuts, tooltips, close prompts, Linux chrome masks, `hidpiTabGlyphNotCropped`. Geometry assertions name the exact objectName (`sidebar`, `editorSurface`, `titleRow`, `menuButton`) and the exact expected rect from §10.1 (rule #8199). No budget, baseline or assertion is loosened to get green.
- New or updated `tst_shell` assertions: `sidebar` and `editorSurface` rects equal §10.1 in both sidebar states; sampled `editorSurface` fill pixels equal `surfaceBg` per scheme; sampled pixels inside the sidebar column away from any row, and in the frame around the card, equal `frameBg` per scheme; no `Midlight` hairline pixel on the sidebar's left, right, top or bottom edge; hovered and selected sidebar rows equal `AlternateBase`; a pixel just outside each `editorSurface` edge equals `frameBg`; no horizontal `Mid`/`Midlight` line across the full width directly under `titleRow`; `menuButton` left edge equals `sidebar` left edge on Linux and Windows.
- HiDPI: `hidpiTabGlyphNotCropped` run at device pixel ratio 2 (for example `QT_SCALE_FACTOR=2`), not skipped, shows the full 12×12 `x` on a hovered tab and on the active clean tab.
- CI green on linux, windows, macos and sanitizers.
- Screenshots of all four states, per OS (linux, windows, macos): light collapsed, light expanded, dark collapsed, dark expanded (12 PNGs), attached before merge. Keel compares them against §10 by eye.
- `RISK-titlebar.md` manual checklist stays required per OS, ticked by Rotanak.

### 10.9 Sidebar polish pass (Rotanak, 2026-12-27 ICT, via Atlas `ask-f4wrzs`) — supersedes §10.1/§10.2/§10.7/§10.8 where refined
Status: follow-up polish on merged `U4` (`8abcc0a6`), sequenced by Forge alongside or right after `U5a`/`U5b` with zero churn. Where §10.9 conflicts with §10.1, §10.2, §10.7, or §10.8, §10.9 wins. Everything else in §10 stays locked: unified `frameBg` shell (topbar + sidebar), single lifted 10px-rounded `editorSurface` card (`surfaceBg` + 1px `Midlight` hairline), `AlternateBase` quiet sidebar row contrast, bare-stroke Lucide SVGs (zero tinted boxes or decorative pills), `tst_theme < 16 ms`, and all keyboard shortcuts active in both collapsed and expanded states.

- **Collapsed state (minimal top-left chrome):**
  - Replace the top-left hamburger `≡` toggle in `titleRow` with **`sidebarOpenButton`** (`objectName: sidebarOpenButton`, 24×24, radius 6, tooltip `Show sidebar`), rendering the bare-stroke 16px Lucide **`panel-left`** icon (`Icons::stroke`, `ButtonText`).
  - Position matches §10.1: left edge x = **8** on Linux/Windows/macOS fullscreen (x = **78** on macOS windowed), 8px gap to tabs.
  - Clicking `sidebarOpenButton` expands the sidebar and hides `sidebarOpenButton` so only one sidebar toggle is ever visible.
- **Expanded sidebar header (single top row aligned cleanly with `titleRow`):**
  - When expanded, the top row (`y = 0..36` Linux/Windows, `y = 0..32` macOS, same unified `frameBg` surface, no extra stacked header row) hosts the sidebar header directly above the 220px sidebar column (`x = 8..228`):
    - **Top-left corner:** **`menuButton`** (`objectName: menuButton`, 24×24, radius 6, tooltip `Menu`), rendering the bare-stroke 16px Lucide **`menu`** (`≡`) icon. Left edge x = **8** on Linux/Windows/macOS fullscreen (x = **78** on macOS windowed, clearing native traffic lights). Clicking `menuButton` opens the app/File popup `QMenu` immediately (`InstantPopup`), left-aligned beneath `menuButton`, containing the six actions with native shortcut hints: `New tab`, `Open...`, `Save`, `Save As...`, `Close tab`, `Quit`.
    - **Top-right corner:** **`sidebarCloseButton`** (`objectName: sidebarCloseButton`, 24×24, radius 6, tooltip `Hide sidebar`), rendering the bare-stroke 16px Lucide **`panel-left-close`** icon. Right edge x = **228** (aligned flush with the sidebar column's right edge; left edge x = 204). Clicking collapses the sidebar and restores `sidebarOpenButton`.
  - While expanded, the tab strip (`tabBar` + `+` `newTabButton`) shifts to start at **x = 236** (aligned flush with `editorSurface`'s left edge `236`, 8px right of `sidebarCloseButton`).
- **Sidebar body (note-focused, zero File-menu dump):**
  - **Remove** the 6-row static File-menu dump (`sidebarNewTab`, `sidebarOpen`, `sidebarSave`, `sidebarSaveAs`, `sidebarCloseTab`, `sidebarQuit`) and `sidebarDivider` from the bottom of the sidebar. All six actions stay bound on `MainWindow` so every keyboard shortcut works whether the sidebar is collapsed or expanded, and are reachable by mouse through `menuButton` (`≡`).
  - Sidebar body contains only:
    1. `Open Notes` quiet heading (`11px`, `PlaceholderText`/`Disabled Text`).
    2. `sidebarTabList` (flexible vertical stretch `1`, hover/selected fill `AlternateBase`, radius 6, rest `frameBg`).
    3. **Compact `U5b` preview footer (when `U5b` is present):** one quiet checkable footer row (`objectName: sidebarPreviewRow`) pinned at the bottom of the sidebar (separated from `sidebarTabList` by an 8px gap or 1px `Midlight` hairline), labeled **`Preview`** with right-aligned shortcut hint **`Ctrl+Shift+M`** (`⇧⌘M` on macOS), active/hover fill `AlternateBase` (never `Light`). Keeps `sidebarTabList` clean and uncluttered.
- **Rejected alternatives:**
  - *Keeping the 6-row static File-menu dump in the sidebar:* clutters the writing sidebar with infrequent commands (`Quit`, `Save As...`) that belong in an on-demand popup menu and keyboard shortcuts.
  - *Stacking a second 32–36px header row inside `sidebar` below `titleRow`:* wastes vertical space and breaks horizontal alignment with the tab bar.
  - *Keeping both `panel-left` and `≡` visible in the collapsed top bar:* adds chrome to the minimal default editor view; shortcuts remain active while collapsed, and one click opens the sidebar with `≡` immediately top-left.
  - *Leaving `sidebarOpenButton` visible while expanded:* creates duplicate, ambiguous toggle controls.
- **Verification additions (extends §10.8, rule #8199):**
  - `tst_shell` verifies: collapsed state shows `sidebarOpenButton` (`panel-left`, tooltip `Show sidebar`) and hides `menuButton`/`sidebarCloseButton`; expanded state hides `sidebarOpenButton`, shows `menuButton` (`≡`, tooltip `Menu`) at sidebar top-left and `sidebarCloseButton` (`panel-left-close`, tooltip `Hide sidebar`) at sidebar top-right (`x + width == 228`), aligns tab strip start with `editorSurface` left edge (`236`), and opens the 6-item File `QMenu` on `menuButton` click; none of the six removed static sidebar rows exist in `sidebar`; all six shortcuts still trigger while collapsed; `tst_theme < 16 ms` holds; 12 OS×scheme×state PNGs verified by eye before merge.

### 10.10 Post-PR #10 polish pass (Rotanak, 2026-12-27 ICT, via Atlas `ask-mef75n`, `ask-rgqqez`, `ask-zqotha`)
Status: bundled 4-item polish PR following PR #10 (`U5b` + §10.9). Full 4/4 CI + screenshots + Lens review before merge.

1. **Leading file-type icon on `sidebarTabList` rows (replaces leading dot):**
   - Remove the leading bullet/dot from `sidebarTabList` note rows and render a **14×14 bare-stroke Lucide SVG icon** (`Icons::stroke`, `ButtonText` colour, rendered via `QSvgRenderer` at `14×14 × devicePixelRatio`, zero tinted boxes or pill backgrounds; vendor upstream SVGs in `resources/icons/` under existing `LICENSES/Lucide-ISC.txt` and `THIRD-PARTY-NOTICES.md`).
   - **File-type mapping (by file extension, case-insensitive):**
     - `.md`, `.markdown`, `.mdown`, `.mkd` → Lucide **`file-code`** (bare-stroke paper with markup/code brackets).
     - `.txt`, untitled / unsaved notes, and all other extensions → Lucide **`file-text`** (bare-stroke paper with text lines).
   - **Unsaved / dirty state (zero collision with leading icon):** paint a **6px filled disc** in `Text` colour, vertically centered at the **trailing (right) edge** of modified rows (matching §6's 6px `Text` tab disc). Clean rows paint nothing in the trailing slot; modified rows reserve space so the elided title never overlaps the disc. The leading file-type icon always stays visible.
   - **Row horizontal layout:** `[8px left pad] [14×14 icon] [8px gap] [elided note title] [8px gap] [trailing 6px dirty disc when modified] [8px right pad]`.
2. **Preview typography (locked in §10.7 above):**
   - `QTextBrowser` body text locked to **`14px`** (`QFont::setPixelSize(14)` on `document()->setDefaultFont(...)` + `body { font-size: 14px; }`, zero `pt` units), matching the 14px editor text (`13px` monospace code; `h1 22px / h2 18px / h3 16px / h4–h6 14px`).
3. **`sidebarPreviewRow` shortcut hint hierarchy:**
   - Primary label **`Preview`** stays **`12px`**, **`ButtonText`** palette role.
   - Right-aligned shortcut hint (**`Ctrl+Shift+M`** / **`⇧⌘M`** on macOS, `objectName: sidebarPreviewShortcut`) is locked to subordinate secondary styling: **`11px`**, regular weight (`400`), **`PlaceholderText`** palette role (fallback: `Disabled` `ButtonText` — never full `WindowText` or `ButtonText`), zero keycap pill/border.
4. **Resizable sidebar drag sash (between `sidebar` and `editorSurface`):**
   - Add a zero-chrome drag sash (`objectName: sidebarResizeHandle`) occupying the **8px** vertical gap between `sidebar` (`x = 8..8+w`) and `editorSurface` (`x = 8+w+8..W-8`), spanning `y = titleRow.height() + 4` to `H - 8`.
   - **Appearance & visibility:** transparent / `frameBg` only (no permanent divider line, no grip dots, no bevel); cursor `Qt::SplitHCursor` on hover. Hidden (`setVisible(false)`) whenever the sidebar is collapsed so it never intercepts clicks near `editorSurface`.
   - **Exact bounds & clamping:**
     - Default width: **`220px`**.
     - Minimum width: **`180px`** (guarantees `menuButton` + `sidebarCloseButton` never collide even on macOS windowed with 78px traffic-light inset, and `Preview` + `Ctrl+Shift+M` never clips).
     - Dynamic maximum width: `maxW = std::clamp(std::min(360, W - 24 - minEditorW), 180, 360)`, where `minEditorW = 320` when preview is closed and `401` (`200 + 1 + 200` per §10.7) when split preview is open (`24 = 8 left + 8 gap + 8 right`).
     - Re-clamp active width on window resize and when split preview toggles open. Preserve the user's dragged width across sidebar collapse/expand (clamped to current bounds on expand).
   - **Live alignment during drag:** `sidebarCloseButton` stays flush with the sidebar's right edge (`x = 8 + w - 24`), `editorSurface` starts at `x = 8 + w + 8`, and the expanded tab strip (`tabBar` + `+`) starts at `x = 8 + w + 8` (flush with `editorSurface`'s left edge) on every drag frame. Pure geometry updates during drag (no QSS reparsing, `tst_theme < 16 ms`).
- **Rejected alternatives:**
  - *Replacing the leading file icon with a dirty dot or overlaying a corner badge:* hides file type or muddies a 14px bare-stroke icon.
  - *Prefixing `*` to titles or adding tinted icon containers / keycap pills around shortcuts:* noisy and violates §10.5 anti-slop lock.
  - *`pt`-based preview font sizing:* renders ~9–10px vs 14px editor across DPIs.
  - *Same 12px full-contrast `ButtonText` for `Ctrl+Shift+M`:* competes with `Preview` as a second primary label.
  - *Standard visible `QSplitter` handle or uncapped sidebar max width:* breaks the unified 8px `frameBg` gap or crushes `editorSurface` / split preview on narrow windows.
- **Verification additions (rule #8199):**
  - `tst_shell` verifies: (1) `sidebarTabList` rows render non-null leading Lucide icons (`file-text` for untitled/`.txt`, `file-code` for `.md`), contain no leading `•`, and show the trailing dirty indicator only when `isModified()` without replacing the icon; (2) `QTextBrowser` default font has `pixelSize() == 14` and stylesheet uses `14px` body size (no `pt`); (3) `sidebarPreviewShortcut` uses 11px and muted palette role (`PlaceholderText` / `Disabled ButtonText`, strictly distinct from `ButtonText`); (4) `sidebarResizeHandle` is hidden when collapsed, visible in the 8px gap with `Qt::SplitHCursor` when expanded, drags `sidebar` width between `180` and `maxW`, re-clamps on window resize / preview toggle, preserves width across collapse/expand, and keeps `sidebarCloseButton` flush right (`8 + w`) and tab strip aligned with `editorSurface` (`8 + w + 8`).
  - Full 4/4 CI (linux, windows, macos, sanitizers) + screenshots showing `.txt`/`.md`/modified sidebar rows, muted `Preview` shortcut hint, 14px split preview, and resized sidebar + Lens review.

### 10.11 Sidebar toggle shortcut and preview-row removal (Rotanak, 2026-12-27 ICT, via Atlas `ask-5xqerf`)
Status: small PR on top of `main` `2f292ae6ef2af7e6fe2a6040bf427b0c7376652f` (PR #11). Where §10.11 conflicts with §10.7, §10.9 or §10.10, §10.11 wins. Everything §10.11 does not name stays as `2f292ae6` ships it.

1. **Remove the sidebar preview row.**
   - Delete `sidebarPreviewRow` and `sidebarPreviewShortcut` entirely, together with their only implementation (`FileActionRow`, `MainWindow::setupSidebarActions()`), the `QWidget#sidebar QLabel#sidebarPreviewShortcut` rule in `resources/style/app.qss`, and the `sidebarLayout->addSpacing(8)` gap that sat above the row.
   - The sidebar body is now exactly `sidebarHeading` (`Open Notes`) and `sidebarTabList`. `sidebarTabList` takes the freed height and ends at the existing 12px bottom layout margin.
   - `previewAction` stays on `MainWindow` unchanged: checkable, `QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_M)`, `Qt::WindowShortcut`, added with `addAction`. All §10.7 preview behaviour stays.
   - No replacement button, row, icon or menu item for Preview. `appMenu` keeps exactly the §7 items.
   - `kSidebarMinWidth` stays **180**. The §10.10 resize bounds stay unchanged.
2. **Sidebar toggle shortcut: `Ctrl+\` (Linux, Windows) / `⌘\` (macOS).**
   - One `QAction` named `toggleSidebarAction` (`objectName: toggleSidebarAction`), parented to `MainWindow`, shortcut `QKeySequence(Qt::CTRL | Qt::Key_Backslash)`, context `Qt::WindowShortcut`, added with `addAction`, `setAutoRepeat(false)`. Not in `appMenu`.
   - Triggering it calls `setSidebarVisible(sidebar->isHidden())`, the same path both buttons use, so chrome, resize handle, saved width and minimum window width update identically. It does not move keyboard focus and inserts no text into the editor.
   - Do not attach it with `QToolButton::setDefaultAction`; that would overwrite the button tooltips.
3. **Tooltips.**
   - `sidebarOpenButton`: `Expand Sidebar ` followed by `toggleSidebarAction->shortcut().toString(QKeySequence::NativeText)`.
   - `sidebarCloseButton`: `Collapse Sidebar ` followed by the same string.
   - One space between the label and the shortcut, no parentheses. Build both from the action's shortcut, never a hand-written string. Expected: `Expand Sidebar Ctrl+\` and `Collapse Sidebar Ctrl+\` on Linux and Windows; `Expand Sidebar ⌘\` and `Collapse Sidebar ⌘\` on macOS.
- **Rejected alternatives:**
  - *`Ctrl+B` / `⌘B`:* the common bold shortcut, which a Markdown editor should leave free.
  - *`Ctrl+Shift+B`, `Ctrl+Alt+S` and other chords:* harder to reach than the preferred single-modifier key, and `Ctrl+Alt` is AltGr on many layouts.
  - *macOS-style `⌃⌘S`:* differs per OS and has no matching default on Linux or Windows.
  - *Moving Preview into `appMenu` or the title row:* Rotanak asked for no replacement control.
- **Risks:** on keyboard layouts where `\` needs AltGr or Option, this shortcut may be awkward or unreachable. The two buttons remain the fallback. What would change my mind: reports that `Ctrl+\` fails on a layout Rotanak uses, in which case add a second binding to the same action rather than replacing this one.
- **Verification (`tst_shell`, real `QTest` input, rule #8199):**
  - `window.findChild<QObject *>(QStringLiteral("sidebarPreviewRow")) == nullptr` and `window.findChild<QObject *>(QStringLiteral("sidebarPreviewShortcut")) == nullptr`, both collapsed and expanded.
  - `sidebar->layout()->count() == 2`, item 0 is `sidebarHeading`, item 1 is `sidebarTabList`. Expanded, `sidebarTabList->geometry().bottom() + 1 == sidebar->height() - 12`.
  - `previewAction` is non-null, `window.actions().contains(previewAction)`, `previewAction->shortcut() == QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_M)`. `QTest::keySequence` on the focused `editor` with that key opens and then closes `markdownPreview`, once with the sidebar collapsed and once expanded.
  - `appMenu->actions()` is exactly `New tab`, `Open…`, `Save`, `Save As…`, separator, `Close tab`, `Quit`, and contains neither `previewAction` nor `toggleSidebarAction`.
  - `toggleSidebarAction` is non-null, `window.actions().contains(toggleSidebarAction)`, `toggleSidebarAction->shortcuts() == QList<QKeySequence>{QKeySequence(Qt::CTRL | Qt::Key_Backslash)}`, `shortcutContext() == Qt::WindowShortcut`, `autoRepeat() == false`. No other `QAction` in the window has that sequence in its `shortcuts()`.
  - With focus in `editor` and the sidebar collapsed, `QTest::keySequence(editor, QKeySequence(Qt::CTRL | Qt::Key_Backslash))` makes `sidebar`, `sidebarCloseButton` and `sidebarResizeHandle` visible and hides `sidebarOpenButton`. A second press hides `sidebar`, `sidebarCloseButton` and `sidebarResizeHandle` and shows `sidebarOpenButton`. `editor->toPlainText()` is unchanged and `editor` keeps focus across both presses. After dragging the sidebar to 260, toggling closed and open with the shortcut restores `sidebar->width() == 260`.
  - `sidebarOpenButton->toolTip()` equals `QStringLiteral("Expand Sidebar ") + QKeySequence(Qt::CTRL | Qt::Key_Backslash).toString(QKeySequence::NativeText)`, and `sidebarCloseButton->toolTip()` equals `QStringLiteral("Collapse Sidebar ") +` the same. Also pin the literal per OS: `Expand Sidebar Ctrl+\` / `Collapse Sidebar Ctrl+\` on Linux and Windows, `Expand Sidebar ⌘\` / `Collapse Sidebar ⌘\` on macOS.
  - Replace the old `Show sidebar` and `Hide sidebar` tooltip assertions with the ones above. Replace the `sidebarPreviewRow` click in the preview test with the `Ctrl+Shift+M` key press and keep every assertion after it. Delete `sidebarShortcutText` and `assertPreviewShortcutMuted`.
  - The hover checks in `tst_shell` and `tst_theme` that sampled `sidebarPreviewRow` move to a non-selected `sidebarTabList` row: create a second tab, `QTest::mouseMove` onto the non-current row, and assert a pixel in that row's empty area equals `AlternateBase`. Do not drop the hover check.
  - Dragging `sidebarResizeHandle` fully left still stops at `sidebar->width() == 180`.
  - `tst_theme` < 16 ms per scheme switch.
- **Gate before Rotanak is asked to merge:** independent fresh-context checker, 4/4 CI (linux, windows, macos, sanitizers), Lens review, and screenshots of the expanded sidebar without the preview row plus both tooltips shown on screen. The tooltip shots must include the tooltip window itself, which a plain `window.grab()` leaves out.

### 10.12 Quieter `+` and sidebar-toggle icons (Rotanak, 2026-12-27 ICT, via Atlas `ask-abx4zs`)
Status: small PR on top of `main` `c602020cb5a67a7b0526d607c8fed1120363c045`. This section changes only the `QIcon::Normal` SVG stroke colour of three buttons. Everything else stays as `c602020c` ships it.

- **Buttons:** `newTabButton` (`Icons::plus()`), `sidebarOpenButton` (`Icons::panelLeft()`) and `sidebarCloseButton` (`Icons::panelLeftClose()`).
- **Tone:** add `Theme::mutedIconStroke(const QPalette &palette)` in `src/app/Theme.{h,cpp}`. It blends two existing roles per channel, with no new hex: `channel = (ButtonText + 3 * PlaceholderText + 2) / 4` in integer math, using `palette.color(QPalette::Active, QPalette::ButtonText)` and `palette.color(QPalette::Active, QPalette::PlaceholderText)`.
  - Light: `#626973`. Contrast is 4.03:1 on `frameBg` `#D8DCE2`, 4.86:1 on the hover fill `#EEF0F3` and 3.33:1 on the pressed fill `#C4C9D0`.
  - Dark: `#A1A8B0`. Contrast is 7.20:1 on `frameBg` `#171B20`, 5.32:1 on the hover fill `#2C333B` and 4.87:1 on the pressed fill `#323940`.
- The same stroke colour is used at rest, on hover, on press and on focus. The `QIcon::Disabled` pixmap stays Disabled `ButtonText`. `MainWindow::applyIcons()` already re-renders these icons on a scheme switch.
- **Unchanged:** `menuButton`, the sidebar file icons, the `TabButton` `x`, icon size, stroke width, button geometry, hover, pressed and focus fills, tooltips, shortcuts and the §3 palette.
- **Rejected alternatives:**
  - *Plain `PlaceholderText`:* 2.83:1 on the light frame and 2.34:1 on the light pressed fill, below the 3:1 legibility floor for icons, and it would look identical to a disabled icon.
  - *Lowering the icon's opacity:* `Icons::stroke` writes an RGB hex into the SVG, so alpha would be dropped, and an opacity effect adds paint cost.
  - *A new palette hex:* the blend of two existing roles already gives the tone in both schemes.
  - *Switching back to full `ButtonText` on hover:* Rotanak asked for a lighter SVG only, and the hover fill already signals hover.
- **Risks:** `menuButton` stays full `ButtonText`, so in the expanded state it reads slightly stronger than `sidebarCloseButton` beside it. What would change my mind: if Rotanak finds that mismatch distracting, extend the same tone to `menuButton`; if he wants it lighter still, raise the `PlaceholderText` share only while contrast on the pressed fill stays at or above 3:1.
- **Verification (`tst_theme`, run for both `Qt::ColorScheme::Light` and `Qt::ColorScheme::Dark`, rule #8199):**
  - `Theme::mutedIconStroke(Theme::paletteFor(scheme)).name()` equals `#626973` in Light and `#a1a8b0` in Dark.
  - For each of `newTabButton` with `:/icons/plus.svg`, `sidebarOpenButton` with `:/icons/panel-left.svg` and `sidebarCloseButton` with `:/icons/panel-left-close.svg`: `button->icon().pixmap(QSize(16, 16), QIcon::Normal).toImage()` equals `Icons::stroke(path, 16, Theme::mutedIconStroke(palette)).toImage()` at the same device pixel ratio, and differs from the same stroke rendered in `ButtonText`.
  - For the same three buttons, `button->icon().pixmap(QSize(16, 16), QIcon::Disabled).toImage()` equals `Icons::stroke(path, 16, Disabled ButtonText).toImage()`.
  - `menuButton`'s `QIcon::Normal` pixmap still equals `Icons::stroke(QStringLiteral(":/icons/menu.svg"), 16, ButtonText)`.
  - The WCAG contrast ratio of `Theme::mutedIconStroke(palette)` against `Theme::frameBg(palette)`, `Light` and `Midlight` is at least 3.0 in both schemes.
  - Switching one live window from Light to Dark updates all three buttons to the Dark stroke without recreating the window.
  - `tst_theme` stays < 16 ms per scheme switch. All existing `tst_shell` checks pass unchanged.
- **Gate before Rotanak is asked to merge:** independent fresh-context checker, 4/4 CI (linux, windows, macos, sanitizers), Lens review, and light and dark screenshots of both the collapsed and expanded sidebar.

### 10.13 Tab close × placement (Rotanak, 2026-12-27 ICT, via Atlas `ask-q6gjny`)
Status: its own small PR from `main` after PR #13 (§10.12) merges. Do not fold it into PR #13. Where §10.13 conflicts with §4, §10.13 wins. Everything §10.13 does not name stays as shipped.

Cause on `c602020c`: `QTabBar#tabBar::tab` uses `padding: 0px 12px` with `min-width: 80px`, and the style places and centres the title and `TabButton`. On the `Untitled` tab in `u1012-screenshots/checker-099c17f4/pr13-light-collapsed.png` the painted pill is 104px wide (x 42 to 145), the title starts 19px in, and the × ink ends about 3px from the pill's right edge.

- **Painted pill:** `pill = tabRect(i).adjusted(2, 4, -2, -4)`, radius 6. This is the same pill as today. Every inset below is measured from the edges of `pill`, on Linux, Windows and macOS alike.
- **Layout inside `pill`, left to right:**
  - Title origin: `pill.left() + 12`. The title is left-aligned on every tab, short or long, and never centred.
  - Gap: **6** from the end of the title's advance width to the left edge of the `TabButton` slot.
  - Slot: `TabButton` is 16×16 at `x = pill.right() + 1 - 8 - 16`, so its right edge is **8** from the pill's right edge. The × ink then ends about 12px from the pill's right edge, matching the 12px left inset.
  - Vertical: `TabButton` y is `tabRect(i).top() + (tabRect(i).height() - 16) / 2`, which is 10 on Linux and Windows and 8 on macOS. The title stays vertically centred in `pill`.
- **Tab width:** `tabRect` width = `clamp(titleWidth + 46, 80, 200)`, where 46 = 4 margins + 12 + 6 + 16 + 8. `titleWidth` is the horizontal advance of the full title in the 12px chrome font at weight 500, whether or not the tab is selected, so selecting, hovering or editing the dirty state never changes the width.
  - Between 80 and 200 the gap is exactly 6.
  - At the 80 minimum, the title stays at +12 and the slot stays 8 from the right, so any spare width sits in the gap.
  - At the 200 maximum, the title is elided with `Qt::ElideRight` to fit `pill.width() - 42`, and the elided text ends at or before `slot.left() - 6`.
- **Ownership:** `NoteTabBar` computes these rects itself and paints the pill and title from them. It places each `TabButton` at the slot rect after every tab layout. Do not rely on the style's `SE_TabBarTabText` or `SE_TabBarTabRightButton` rects. Remove the `padding`, `min-width` and `max-width` from `QTabBar#tabBar::tab`. Keep the current pill fills and title colours and weights: selected `Light` fill with `Text` at 500, hovered unselected `Light` fill with `Text`, inactive transparent with Disabled `Text` at 400. Drag reordering, scroll buttons and `tabButton(i, QTabBar::RightSide)` keep working.
- **Unchanged:** `TabButton` painting, the × colour (`ButtonText`), the dirty disc in the same slot, the §6 marker states, and the §10.6 HiDPI fix.
- **Rejected alternatives:**
  - *Retuning the QSS padding:* the style still decides where the title and button go, and the `min-width` content box keeps stretching short tabs.
  - *Moving the × next to a short title instead of anchoring it right:* the right inset would vary from tab to tab.
  - *Dropping the 80px minimum:* Atlas asked to keep the min and max widths.
- **Risks:** short tabs get narrower than today, because the effective minimum drops from 108 to the specified 80. Custom painting can break the look of a tab while it is dragged. What would change my mind: if Rotanak finds 80px tabs too cramped, raise the minimum rather than adding padding.
- **Verification (`tst_shell`, rule #8199):** run on three tabs: a short title `Untitled`, a long title of 300 `W` characters, and a dirty tab titled `Notes for Monday`. For each, make it the active tab and grab the window.
  - Find the painted pill by scanning the `Light` fill pixels inside `tabRect(i)`. Its rect equals `tabRect(i).adjusted(2, 4, -2, -4)` within 1px.
  - `tabButton(i, QTabBar::RightSide)->geometry()` equals `QRect(pill.right() + 1 - 24, tabRect(i).top() + (tabRect(i).height() - 16) / 2, 16, 16)`, using the scanned pill.
  - The leftmost title ink pixel is between `pill.left() + 12` and `pill.left() + 14` on all three tabs.
  - For the short and dirty tabs, `tabRect(i).width()` equals `clamp(titleWidth + 46, 80, 200)`. When that width is above 80, the rightmost title ink pixel is between `slot.left() - 9` and `slot.left() - 6`.
  - For the long tab, `tabRect(i).width() == 200` and no title ink pixel lies at or right of `slot.left() - 5`.
  - A title `a` gives `tabRect` width 80, with the same title origin and slot position.
  - The dirty tab has `markerState() == "disc"` and the same slot geometry as a clean tab.
  - `tabRect(i)` and the `TabButton` geometry are identical before and after hovering the tab, toggling `isModified()`, and selecting another tab.
  - `hidpiTabGlyphNotCropped`, `tabReorderKeepsStack` and the existing tab tests pass unchanged. `tst_theme` stays < 16 ms per scheme switch.
- **Gate before Rotanak is asked to merge:** 4/4 CI (linux, windows, macos, sanitizers) and screenshots on Linux, Windows and macOS, in light and dark, of an active clean tab with the × visible and of a hovered tab.

### 10.14 Even vertical spacing around the top bar (Rotanak, 2026-12-27 ICT, via Atlas `ask-i5623y`)
Status: bundle into the §10.13 PR if that PR has not gone to its checker yet. Otherwise stack it as a small follow-up PR on top of §10.13. Base is `main` `62a5ebba8fef0d58bfb9b43b83a484a3a061b37d` (PR #13 merged). Where §10.14 conflicts with §10.0, §10.1 or §10.10, §10.14 wins. Everything §10.14 does not name stays as shipped.

Cause on `62a5ebba`: the `contentRow` layout has `setContentsMargins(8, 4, 8, 8)`. The painted pill starts 4px below the window top and ends 4px above the bottom of `titleRow`, so the gap under the pill is 8px. Linux and Windows: pill y=4..31, `editorSurface` y=40. macOS: pill y=4..27, `editorSurface` y=36. Markup: `artifacts/request-10.14-topbar-gap.png`.

- **Gap below `titleRow`:** **0**. The `contentRow` layout margins become `8, 0, 8, 8`.
- **Visible spacing:** **4** above the painted pill and **4** below it, on every OS.
  - Linux and Windows: pill y=4..31, content top y=**36**.
  - macOS: pill y=4..27, content top y=**32**.
- **Rects** in `shell` coordinates, `W`×`H`, with `top` = 36 on Linux and Windows and 32 on macOS, and `w` = the current sidebar width (default 220):

| Element | x | y | width | height |
|---|---|---|---|---|
| `titleRow` | 0 | 0 | W | top |
| `sidebar` (expanded) | 8 | top | w | H − top − 8 |
| `sidebarResizeHandle` (expanded) | 8 + w | top | 8 | H − top − 8 |
| `editorSurface`, sidebar expanded | 8 + w + 8 | top | W − w − 24 | H − top − 8 |
| `editorSurface`, sidebar collapsed | 8 | top | W − 16 | H − top − 8 |

- **States:** the same rects hold collapsed, expanded, maximized, full screen and on tilers. There is no per-state exception.
- **Unchanged:** `titleRow` height, the pill geometry and the rest of §10.13, the vertical centre line, icons, window controls, the 8px left, right and bottom frame margins, the 8px sidebar-to-editor gap, the sidebar's inner layout margins `8, 12, 8, 12`, and the Linux resize bands.
- **Rejected alternatives:**
  - *Moving the pill down 2px inside `titleRow`:* this breaks the centre line shared with the icons and window controls, and invalidates §10.13's vertical geometry.
  - *Raising the space above the pill to 8px:* this makes the top bar taller and wastes the space Atlas asked to recover.
- **Risks:** the 24px toolbar buttons now sit 6px (Linux/Windows) or 4px (macOS) above `editorSurface`, so their hover fill is closer to the card. What would change my mind: if Rotanak finds that too tight, increase both pill gaps equally rather than restoring the gap below `titleRow`.
- **Verification (`tst_shell`, rule #8199):**
  - `assertFloatingGeometry` compares each whole rect with `QCOMPARE`, using the literal `top` for the OS (32 on macOS, 36 elsewhere) and the table above. `assertSidebarFlush` does the same for `sidebarResizeHandle`. The `contentRow` layout margins equal `QMargins(8, 0, 8, 8)`.
  - In `assertActiveTabPill`, for light and dark, scan the `Light` fill of the active pill as today. `above = first` and `below = editorSurface top in shell coordinates − (last + 1)`. Both are 4 within 1px, and `qAbs(above − below) <= 1`. The §10.13 pill `tabRect(i).adjusted(2, 4, -2, -4)` mapped to `shell` has `top() == 4` and `bottom() + 1 + 4 == top`.
  - Run the rect checks collapsed and expanded in the normal window, after `showMaximized()` with `isMaximized()` true, and after `showFullScreen()` with `isFullScreen()` true. On Linux also run them in the existing Hyprland tiler case, after showing that window.
  - The no-divider scans in `tst_shell` (`assertNoTitleRowDivider`) and `tst_theme` currently read y = `titleRow->height()`, which is now the `editorSurface` hairline. Move that scan to y = `titleRow->height() - 1` over the same x range. Also scan y = `titleRow->height()` from x = 8 up to `editorSurface`'s left edge when expanded. Keep the `hits < 4` limit on each scan.
  - All §10.13 assertions and the existing pill checks pass unchanged. `tst_theme` stays < 16 ms per scheme switch.
- **Gate before Rotanak is asked to merge:** 4/4 CI (linux, windows, macos, sanitizers) and 12 screenshots covering Linux, Windows and macOS, light and dark, collapsed and expanded.
