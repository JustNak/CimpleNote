# Map

- UI: src/app
- tests: tests
- CI: .github/workflows/ci.yml
- Qt install: .github/actions/install-qt
- CI scripts: ci
- CMake: cmake
- verify kit: .cursor/skills/verify-cimplenote
- tabs: .cursor/skills/verify-cimplenote/features/tabs.md
- theme: .cursor/skills/verify-cimplenote/features/theme.md
- resources: resources
- gaps: docs/KNOWN-GAPS.md
- evidence: docs/evidence

# Commands

os: linux-debug linux-sanitizers macos-release windows-release
build: cmake --workflow --preset <os>
test: ctest --preset <os>
verify: .cursor/skills/verify-cimplenote/scripts/verify-cimplenote.sh

# Rules

Keep AGENTS.md at or under 350 words. [checked]
Keep AGENTS.md in ASCII with LF or CRLF line endings and no tabs. [checked]
Write each Map line as `- <label>: <path>`. [checked]
Keep a non-empty Map section with no other headings. [checked]
Put only an existing path in the Map section. [checked]
Use `<os>` or a preset name from CMakePresets.json after every --preset. [checked]
Do not include another presets file. [checked]
Set each configure preset generator to Unix Makefiles, Visual Studio 17 2022, or Xcode. [checked]
Allow only these repo-root files: AGENTS.md, README.md, LICENSE, THIRD-PARTY-NOTICES.md, CMakeLists.txt, CMakePresets.json, and .gitignore. [checked]
Allow only these repo-root directories: .cursor, .github, LICENSES, ci, cmake, docs, resources, src, and tests. [checked]
Add no .qml file. [checked]
Do not write QWidget or QtWidgets under src/storage or src/search. [checked]
Use only lowercase directory names under src. [checked]
Name every test source tests/tst_<area>.cpp. [checked]
Allow only CMakeLists.txt beside those test sources. [checked]
Give one src class its own .h and .cpp pair named after that class.
