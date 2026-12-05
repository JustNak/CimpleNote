# CimpleNote

A minimal plain-text note editor. C++20 and Qt 6.12.1 Widgets.

## Build from source

Requirements: CMake 3.25 or newer, a C++20 compiler, and Qt 6.12.1
(modules Core, Gui, Widgets, and Test).

`CMAKE_PREFIX_PATH` must point at the Qt kit prefix, the directory that
contains `lib/cmake/Qt6`. Configure with `CMakePresets.json`. The presets
use the Unix Makefiles generator on Linux and macOS, and Visual Studio 17
2022 on Windows.

Install Qt from the official mirror with aqtinstall pinned to commit
`4c759852b1108cc801d8e24979136b895b5155d4`. PyPI aqtinstall 3.3.0 is the
latest release and does not understand the Qt 6.11+ Windows repository
layout. That commit is the pin CI uses.

```sh
python3 -m pip install --user \
  'aqtinstall @ git+https://github.com/miurahr/aqtinstall.git@4c759852b1108cc801d8e24979136b895b5155d4'
```

Linux (the `icu` archive is the ICU build shipped inside the Qt package):

```sh
python3 -m aqt install-qt linux desktop 6.12.1 linux_gcc_64 \
  --archives qtbase icu --base https://download.qt.io --outputdir "$HOME/Qt"
export CMAKE_PREFIX_PATH="$HOME/Qt/6.12.1/gcc_64"
cmake --preset linux-debug
cmake --build --preset linux-debug
ctest --preset linux-debug
./build/linux-debug/src/app/CimpleNote
```

The `linux-debug` test preset sets `QT_QPA_PLATFORM=offscreen`.

## Command line

`CimpleNote --version` prints one line and exits 0:

```text
CimpleNote 6.12.1 git <40-character git SHA>
```

The version is the runtime Qt version (`qVersion()`, 6.12.x). The git SHA is `git rev-parse HEAD` at configure time. It is the SHA baked into `cimplenote_build_id.h`. `--version` is printed by `QCoreApplication` before `QApplication` is created, so it does not load a platform plugin and does not need a display.

If `git` is missing, `git rev-parse HEAD` is not 40 hex digits, `git` writes to stderr, or `git` exits non-zero, configure still succeeds and the SHA is the literal `unknown`. If the work tree is dirty, the SHA is `<40 hex>-dirty`. Untracked and ignored paths under `verify-out/`, `build/`, `artifacts/`, `.qt/`, and `aqtinstall.log` are not dirty. A tracked change, rename, skip-worktree file, or assume-unchanged file is dirty anywhere, including under those prefixes. Ignored editor files (`.vscode/`, `.idea/`, `*.user`) stay dirty. A dirty submodule stays dirty even when `submodule.*.ignore` is `dirty`. Doctor fails on `unknown` and on the dirty marker.

`CimpleNote --smoke` shows the window, waits until it is exposed, prints exactly

```text
CimpleNote smoke: shown title=CimpleNote
```

on stdout and `platformName=<name>` on stderr, and exits 0. If the window is not shown, it exits non-zero. `--version` does not show the window. `--smoke` is the path that shows it.

The grab test on macOS runs with `QT_QPA_PLATFORM=offscreen`. `QScreen::grabWindow` under cocoa on the GitHub macOS runner captured a caret and a title edge and no glyphs (Actions run 47474489811, artifact `macos-screen-grab`). Offscreen composites the widget backing store, which is the image that contains the typed glyphs. On offscreen, that screen grab is the same backing store as `QWidget::grab()`. It is not an independent capture of a monitor. A separate macOS step runs the shipped binary `--smoke` with `QT_QPA_PLATFORM` unset and requires stderr to contain the line `platformName=cocoa`.

Linux and Windows offscreen use FreeType. The app does not choose a font. CI points `QT_QPA_FONTDIR` at one Latin face (DejaVu Sans, or Arial on Windows) so that face is the default. Linux offscreen also reads fonts through fontconfig, so CI sets `FONTCONFIG_FILE` to a config whose only directory is that same face. macOS offscreen uses Core Text, which ignores `QT_QPA_FONTDIR` and uses the runner's system fonts. The smoke test reads `editor->font()` as the window left it.

macOS (Apple Clang, Release):

```sh
python3 -m aqt install-qt mac desktop 6.12.1 clang_64 \
  --archives qtbase --base https://download.qt.io --outputdir "$HOME/Qt"
export CMAKE_PREFIX_PATH="$HOME/Qt/6.12.1/macos"
cmake --preset macos-release
cmake --build --preset macos-release
ctest --preset macos-release
./build/macos-release/src/app/CimpleNote
```

Windows (MSVC 2022, Release), from a Visual Studio developer prompt:

```bat
python -m aqt install-qt windows desktop 6.12.1 win64_msvc2022_64 --archives qtbase --base https://download.qt.io --outputdir %USERPROFILE%\Qt
set CMAKE_PREFIX_PATH=%USERPROFILE%\Qt\6.12.1\msvc2022_64
cmake --preset windows-release
cmake --build --preset windows-release
ctest --preset windows-release
build\windows-release\Release\CimpleNote.exe
```

Sanitizers on Linux (Clang 18). `clang-18` depends on
`libclang-common-18-dev` (builtin headers). The sanitizer static runtimes
`libclang_rt.asan-x86_64.a` and `libclang_rt.ubsan-x86_64.a` are in
`libclang-rt-18-dev`. Linking `-fsanitize=address,undefined` fails without
that package. The test preset sets `QT_QPA_PLATFORM=offscreen` and
`ASAN_OPTIONS=detect_leaks=1:abort_on_error=1`. If Clang picks a GCC
install that has no libstdc++, pass
`--gcc-install-dir` from `g++ -print-file-name=libstdc++.so`.

```sh
export CMAKE_PREFIX_PATH="$HOME/Qt/6.12.1/gcc_64"
cmake --preset linux-sanitizers
cmake --build --preset linux-sanitizers
ctest --preset linux-sanitizers
./build/linux-sanitizers/src/app/CimpleNote
```
