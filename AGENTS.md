# Map

UI src/app
tests tests
CI .github/workflows/ci.yml
Qt install .github/actions/install-qt
CI scripts ci
CMake cmake
verify kit .cursor/skills/verify-cimplenote
gaps docs/KNOWN-GAPS.md
evidence docs/evidence

# Commands

os: linux-debug linux-sanitizers macos-release windows-release
build: cmake --workflow --preset <os>
test: ctest --preset <os>
verify: .cursor/skills/verify-cimplenote/scripts/verify-cimplenote.sh

# Rules

Keep AGENTS.md at or under 350 words. [checked]
Put only an existing path in the Map section. [checked]
Use only a preset name that CMakePresets.json defines. [checked]
Allow only these repo-root files: AGENTS.md, README.md, LICENSE, THIRD-PARTY-NOTICES.md, CMakeLists.txt, CMakePresets.json, and .gitignore. Allow the dot directories .github and .cursor, and the directory LICENSES. [checked]
Add no .qml file. [checked]
Include no QtWidgets header and no QWidget header from src/storage or src/search. [checked]
Set no preset generator to Ninja. [checked]
Name every test file tests/tst_<area>.cpp. [checked]
Give one src class its own .h and .cpp pair named after that class.
extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra extra
