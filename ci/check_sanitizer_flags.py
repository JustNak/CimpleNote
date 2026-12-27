#!/usr/bin/env python3
"""Per-translation-unit sanitizer flag check.

The sanitizer job's compile and link lines must equal the pinned lists
below, token for token, in order. The driver argv is parsed with
option-value pairing. The argument after ``-o``, ``-I``, ``-isystem``,
``-iquote``, ``-D``, ``-MT``, ``-MF``, or ``-MQ`` is that option's value,
so ``-MT -Werror`` does not count as the required ``-Werror``.

For each expected translation unit the checker removes only:

- the compiler path (basename ``clang++-18``)
- the source file
- ``-o`` and its object
- the pinned ``-I``, ``-isystem``, ``-D``, and ``-std=`` entries for that
  target

``-MD``, ``-MT``, and ``-MF`` are not in the compile database the Unix
Makefiles generator writes (CMake 3.31.6 on the sanitizer image, and CMake
3.28 locally). If one of those tokens appears, it is not on the pinned list
and it fails. The tokens that remain must equal
``EFFECTIVE_COMPILE``. Any unknown, extra, missing, or reordered token fails
and the message names it.

``-I``, ``-D``, and ``-std=`` are pinned per target. Any other include or
define fails. ``{source}`` is the workspace, ``{binary}`` is the directory
that contains the compile database, and ``{qt}`` is the one prefix shared by
the pinned ``-isystem`` suffixes.

The link lines are read from ``link.txt`` next to that compile database
(the file exists once CMake has configured). Each line is pinned the same
way, including ``-fsanitize=address,undefined`` on the two executables.
CMake 3.31 (the sanitizer image's ``apt`` cmake) also writes
``-Xlinker --dependency-file=CMakeFiles/<target>.dir/link.d`` on those two
lines, and those tokens are part of the pin. ``{qt}`` on a link line is
the prefix of ``libQt6Core.so.6.12.1``.

``clang++-18 -###`` is a second gate. It does not forgive a driver token
the lists reject. Either gate failing fails the check. A translation unit
prints ``PASS <tu> allowlist`` only when its compile tokens match, and
``PASS <tu> cc1`` only when the cc1 line matches. The cc1 line must contain:

- ``-mframe-pointer=all``
- a ``-fsanitize=`` list that contains address and the full undefined set
  and does not contain vptr
- no ``-fsanitize-recover=``
- no ``-fsanitize-trap=``
- ``-Werror`` and every required ``-W`` group
- no ``-w`` and no ``-Wno-error*``
- no ``-mllvm``
- no ``-include``

``CIMPLENOTE_REQUIRE_CLANG=1`` makes a missing compiler a failure. Without
that variable the checker prints ``SKIP`` and does not print ``PASS``.

``CIMPLENOTE_DISABLE_CHECKS`` is ignored unless ``CIMPLENOTE_MUTATION=1``.
The selftest sets both when it drops one check.
"""

import argparse
import difflib
import json
import os
import re
import shlex
import shutil
import subprocess
import sys

# Expected TUs are the sorted union of *.txt files in --expected-dir
# (default: ci/sanitizer_expected next to this script). On this branch
# that union is app.txt plus theme, core, storage, and perf pins.

_TU_LINE = re.compile(r"^[A-Za-z0-9_./+-]+$")


def default_expected_dir():
    return os.path.join(os.path.dirname(os.path.abspath(__file__)), "sanitizer_expected")


def load_expected_translation_units(directory):
    """Load the expected TU set as the union of *.txt files.

    Returns (sorted_paths, error_lines). A non-empty error list means fail
    closed: the directory is missing, not a directory, has no *.txt files,
    a file is empty or not UTF-8, a line is blank or malformed, or a TU is
    duplicated within or across files.
    """
    errors = []
    if not os.path.exists(directory):
        return [], ["FAIL missing expected translation unit directory " + directory]
    if not os.path.isdir(directory):
        return [], [
            "FAIL expected translation unit directory is not a directory " + directory
        ]
    try:
        names = sorted(
            name
            for name in os.listdir(directory)
            if name.endswith(".txt") and os.path.isfile(os.path.join(directory, name))
        )
    except OSError:
        return [], ["FAIL missing expected translation unit directory " + directory]
    if not names:
        return [], ["FAIL no expected translation unit files in " + directory]

    seen = {}
    for name in names:
        path = os.path.join(directory, name)
        try:
            with open(path, encoding="utf-8", errors="strict") as handle:
                raw = handle.read()
        except UnicodeDecodeError:
            errors.append("FAIL expected translation unit file is not valid UTF-8 " + path)
            continue
        except OSError:
            errors.append("FAIL missing expected translation unit file " + path)
            continue
        file_errors_before = len(errors)
        tus_in_file = 0
        for line in raw.splitlines():
            stripped = line.strip()
            if stripped == "":
                errors.append("FAIL blank expected translation unit line " + path)
                continue
            if stripped.startswith("#"):
                continue
            if line != stripped:
                errors.append("FAIL malformed expected translation unit line " + path)
                continue
            parts = stripped.split("/")
            if (
                not _TU_LINE.fullmatch(stripped)
                or stripped.startswith("/")
                or ".." in parts
                or "" in parts
                or "." in parts
            ):
                errors.append("FAIL malformed expected translation unit line " + path)
                continue
            if stripped in seen:
                errors.append(
                    "FAIL duplicate expected translation unit " + stripped + " in " + path
                )
                continue
            seen[stripped] = path
            tus_in_file += 1
        if tus_in_file == 0 and len(errors) == file_errors_before:
            errors.append("FAIL empty expected translation unit file " + path)
    if errors:
        return [], errors
    return sorted(seen.keys()), []

# g++ -print-file-name=libstdc++.so on the sanitizer image (Ubuntu 24.04, gcc 13).
GCC_INSTALL_DIR = "/usr/lib/gcc/x86_64-linux-gnu/13"
GCC_INSTALL = "--gcc-install-dir=" + GCC_INSTALL_DIR

# What remains after the compiler, the source, -o <obj>, and the pinned
# -I/-isystem/-D/-std entries are removed. Same list for every expected TU.
# A change to a pinned list is a reviewed diff that names every token it
# adds, removes, or reorders. A prefix, a substring, or an alias of a pinned
# token is a different token.
EFFECTIVE_COMPILE = [
    GCC_INSTALL,
    "-g",
    "-Wall",
    "-Wextra",
    "-Wpedantic",
    "-Wconversion",
    "-Wshadow",
    "-Werror",
    "-fsanitize=address,undefined",
    "-fno-sanitize-recover=all",
    "-fno-omit-frame-pointer",
    "-fno-sanitize=vptr",
    "-fPIC",
    "-c",
]

STD = "-std=c++20"

# Allowed -isystem suffixes for TUs that are not in TU_SPEC. Longest-first
# matching is applied in _split_qt_isystem so include/QtCore wins over include.
ISYSTEM_SUFFIXES = (
    "include",
    "include/QtCore",
    "include/QtGui",
    "include/QtWidgets",
    "include/QtSvg",
    "include/QtTest",
    "mkspecs/linux-g++",
)

# Bare …/include is not enough to prove a Qt prefix when the compile DB
# has no TU_SPEC entry to pin one.
ISYSTEM_QT_SPECIFIC_SUFFIXES = (
    "include/QtCore",
    "include/QtGui",
    "include/QtWidgets",
    "include/QtSvg",
    "include/QtTest",
    "mkspecs/linux-g++",
)

ALLOWED_DEFINES = (
    "QT_CORE_LIB",
    "QT_GUI_LIB",
    "QT_WIDGETS_LIB",
    "QT_SVG_LIB",
    "QT_TESTLIB_LIB",
    "QT_NO_DEBUG",
)

# defines: a string, or (name, (root, relative path)) which is emitted as
# -Dname="path" because that is the token CMake writes for Qt Test.
# includes: (root, relative path) pairs, root is "source" or "binary".
# isystem: suffixes of the Qt prefix, in the order CMake emits them.
TU_SPEC = {
    "src/app/MainWindow.cpp": {
        "defines": ["QT_CORE_LIB", "QT_GUI_LIB", "QT_SVG_LIB", "QT_WIDGETS_LIB"],
        "includes": [
            ("binary", "src/app/cimplenote_window_autogen/include"),
            ("source", "src/app"),
        ],
        "isystem": [
            "include/QtWidgets",
            "include",
            "include/QtCore",
            "mkspecs/linux-g++",
            "include/QtGui",
            "include/QtSvg",
        ],
    },
    "src/app/Theme.cpp": {
        "defines": ["QT_CORE_LIB", "QT_GUI_LIB", "QT_SVG_LIB", "QT_WIDGETS_LIB"],
        "includes": [
            ("binary", "src/app/cimplenote_window_autogen/include"),
            ("source", "src/app"),
        ],
        "isystem": [
            "include/QtWidgets",
            "include",
            "include/QtCore",
            "mkspecs/linux-g++",
            "include/QtGui",
            "include/QtSvg",
        ],
    },
    "src/app/Icons.cpp": {
        "defines": ["QT_CORE_LIB", "QT_GUI_LIB", "QT_SVG_LIB", "QT_WIDGETS_LIB"],
        "includes": [
            ("binary", "src/app/cimplenote_window_autogen/include"),
            ("source", "src/app"),
        ],
        "isystem": [
            "include/QtWidgets",
            "include",
            "include/QtCore",
            "mkspecs/linux-g++",
            "include/QtGui",
            "include/QtSvg",
        ],
    },
    "src/app/MarkdownHighlighter.cpp": {
        "defines": ["QT_CORE_LIB", "QT_GUI_LIB", "QT_SVG_LIB", "QT_WIDGETS_LIB"],
        "includes": [
            ("binary", "src/app/cimplenote_window_autogen/include"),
            ("source", "src/app"),
        ],
        "isystem": [
            "include/QtWidgets",
            "include",
            "include/QtCore",
            "mkspecs/linux-g++",
            "include/QtGui",
            "include/QtSvg",
        ],
    },
    "src/app/TabButton.cpp": {
        "defines": ["QT_CORE_LIB", "QT_GUI_LIB", "QT_SVG_LIB", "QT_WIDGETS_LIB"],
        "includes": [
            ("binary", "src/app/cimplenote_window_autogen/include"),
            ("source", "src/app"),
        ],
        "isystem": [
            "include/QtWidgets",
            "include",
            "include/QtCore",
            "mkspecs/linux-g++",
            "include/QtGui",
            "include/QtSvg",
        ],
    },
    "src/app/main.cpp": {
        "defines": ["QT_CORE_LIB", "QT_GUI_LIB", "QT_WIDGETS_LIB"],
        "includes": [
            ("binary", "src/app/CimpleNote_autogen/include"),
            ("binary", "src/app"),
            ("source", "src/app"),
        ],
        "isystem": [
            "include/QtCore",
            "include",
            "mkspecs/linux-g++",
            "include/QtWidgets",
            "include/QtGui",
        ],
    },
    "tests/tst_smoke.cpp": {
        "defines": [
            "QT_CORE_LIB",
            "QT_GUI_LIB",
            ("QT_TESTCASE_BUILDDIR", ("binary", "tests")),
            ("QT_TESTCASE_SOURCEDIR", ("source", "tests")),
            "QT_TESTLIB_LIB",
            "QT_WIDGETS_LIB",
        ],
        "includes": [
            ("binary", "tests/tst_smoke_autogen/include"),
            ("source", "src/app"),
        ],
        "isystem": [
            "include/QtCore",
            "include",
            "mkspecs/linux-g++",
            "include/QtWidgets",
            "include/QtGui",
            "include/QtTest",
        ],
    },
    "tests/tst_theme.cpp": {
        "defines": [
            "QT_CORE_LIB",
            "QT_GUI_LIB",
            ("QT_TESTCASE_BUILDDIR", ("binary", "tests")),
            ("QT_TESTCASE_SOURCEDIR", ("source", "tests")),
            "QT_TESTLIB_LIB",
            "QT_WIDGETS_LIB",
        ],
        "includes": [
            ("binary", "tests/tst_theme_autogen/include"),
            ("source", "src/app"),
        ],
        "isystem": [
            "include/QtCore",
            "include",
            "mkspecs/linux-g++",
            "include/QtTest",
            "include/QtWidgets",
            "include/QtGui",
        ],
    },
    "tests/tst_shell.cpp": {
        "defines": [
            "QT_CORE_LIB",
            "QT_GUI_LIB",
            ("QT_TESTCASE_BUILDDIR", ("binary", "tests")),
            ("QT_TESTCASE_SOURCEDIR", ("source", "tests")),
            "QT_TESTLIB_LIB",
            "QT_WIDGETS_LIB",
        ],
        "includes": [
            ("binary", "tests/tst_shell_autogen/include"),
            ("source", "src/app"),
        ],
        "isystem": [
            "include/QtCore",
            "include",
            "mkspecs/linux-g++",
            "include/QtTest",
            "include/QtWidgets",
            "include/QtGui",
        ],
    },
}

# Link lines from link.txt, without the compiler path. {qt} is the prefix
# that contains lib/libQt6Core.so.6.12.1.
QT_CORE_LIB = "/lib/libQt6Core.so.6.12.1"


def _qlib(qt):
    return qt + "/lib"


# Well-known modules auto-linked onto CimpleNote, in cmake/Modules.cmake order.
# Archives appear in CimpleNote's link.txt immediately after libcimplenote_window.a.
MODULE_NAMES = ("core", "storage", "markdown", "search")


def cimplenote_module_archives(expected):
    """``../<mod>/libcimplenote_<mod>.a`` for expected TUs under src/<mod>/."""
    archives = []
    for mod in MODULE_NAMES:
        prefix = "src/" + mod + "/"
        if any(path.startswith(prefix) for path in expected):
            archives.append("../" + mod + "/libcimplenote_" + mod + ".a")
    return tuple(archives)


def link_body(name, qt, module_archives=()):
    """Pinned tokens after the compiler path is removed."""
    qlib = _qlib(qt)
    if name == "CimpleNote":
        objects = [
            "CMakeFiles/CimpleNote.dir/CimpleNote_autogen/mocs_compilation.cpp.o",
            "CMakeFiles/CimpleNote.dir/main.cpp.o",
        ]
        libs = [
            "CMakeFiles/cimplenote_window_resources_1.dir/.qt/rcc/qrc_cimplenote_resources_init.cpp.o",
            "libcimplenote_window.a",
            *module_archives,
            qlib + "/libQt6Widgets.so.6.12.1",
            qlib + "/libQt6Svg.so.6.12.1",
            qlib + "/libQt6Gui.so.6.12.1",
            "/usr/lib/x86_64-linux-gnu/libGLX.so",
            "/usr/lib/x86_64-linux-gnu/libOpenGL.so",
            qlib + "/libQt6Core.so.6.12.1",
        ]
        output = "CimpleNote"
    elif name in ("tst_smoke", "tst_theme", "tst_shell"):
        objects = [
            "CMakeFiles/" + name + ".dir/" + name + "_autogen/mocs_compilation.cpp.o",
            "CMakeFiles/" + name + ".dir/" + name + ".cpp.o",
        ]
        # tst_smoke links cimplenote_window then Qt6::Test. theme_tests.cmake
        # and shell_tests.cmake use cimplenote_add_qt_test, which links Qt6::Test first.
        resource_init = (
            "../src/app/CMakeFiles/cimplenote_window_resources_1.dir/"
            ".qt/rcc/qrc_cimplenote_resources_init.cpp.o"
        )
        if name in ("tst_theme", "tst_shell"):
            libs = [
                resource_init,
                qlib + "/libQt6Test.so.6.12.1",
                "../src/app/libcimplenote_window.a",
                "../src/markdown/libcimplenote_markdown.a",
                qlib + "/libQt6Widgets.so.6.12.1",
                qlib + "/libQt6Svg.so.6.12.1",
                qlib + "/libQt6Gui.so.6.12.1",
                "/usr/lib/x86_64-linux-gnu/libGLX.so",
                "/usr/lib/x86_64-linux-gnu/libOpenGL.so",
                qlib + "/libQt6Core.so.6.12.1",
            ]
        else:
            libs = [
                resource_init,
                "../src/app/libcimplenote_window.a",
                "../src/markdown/libcimplenote_markdown.a",
                qlib + "/libQt6Test.so.6.12.1",
                qlib + "/libQt6Widgets.so.6.12.1",
                qlib + "/libQt6Svg.so.6.12.1",
                qlib + "/libQt6Gui.so.6.12.1",
                "/usr/lib/x86_64-linux-gnu/libGLX.so",
                "/usr/lib/x86_64-linux-gnu/libOpenGL.so",
                qlib + "/libQt6Core.so.6.12.1",
            ]
        output = name
    else:
        raise KeyError(name)
    return [
        GCC_INSTALL,
        "-g",
        "-fsanitize=address,undefined",
        # CMake 3.31 writes a link dependency file. CMake 3.28 does not.
        "-Xlinker",
        "--dependency-file=CMakeFiles/" + name + ".dir/link.d",
        *objects,
        "-o",
        output,
        "-Wl,-rpath," + qlib,
        *libs,
        "-Wl,-rpath-link," + qlib,
    ]


# ar/ranlib lines for the static library. The tool path's basename is
# checked separately; these are the tokens that follow it.
ARCHIVE_BODIES = [
    [
        "qc",
        "libcimplenote_window.a",
        "CMakeFiles/cimplenote_window.dir/cimplenote_window_autogen/mocs_compilation.cpp.o",
        "CMakeFiles/cimplenote_window.dir/MainWindow.cpp.o",
        "CMakeFiles/cimplenote_window.dir/Theme.cpp.o",
        "CMakeFiles/cimplenote_window.dir/Icons.cpp.o",
        "CMakeFiles/cimplenote_window.dir/TabButton.cpp.o",
        "CMakeFiles/cimplenote_window.dir/MarkdownHighlighter.cpp.o",
        "CMakeFiles/cimplenote_window.dir/.qt/rcc/qrc_cimplenote_resources.cpp.o",
    ],
    ["libcimplenote_window.a"],
]
# CMake's Clang binutils search on the sanitizer image (clang-18) selects
# these names. The basename is the pin; the directory is not.
ARCHIVE_TOOLS = ["llvm-ar-18", "llvm-ranlib-18"]

LINK_FILES = [
    ("cimplenote_window", "src/app/CMakeFiles/cimplenote_window.dir/link.txt"),
    ("CimpleNote", "src/app/CMakeFiles/CimpleNote.dir/link.txt"),
    ("tst_smoke", "tests/CMakeFiles/tst_smoke.dir/link.txt"),
    ("tst_theme", "tests/CMakeFiles/tst_theme.dir/link.txt"),
    ("tst_shell", "tests/CMakeFiles/tst_shell.dir/link.txt"),
]

CC1_SANITIZE = (
    "address",
    "alignment",
    "array-bounds",
    "bool",
    "builtin",
    "enum",
    "float-cast-overflow",
    "function",
    "integer-divide-by-zero",
    "nonnull-attribute",
    "null",
    "pointer-overflow",
    "return",
    "returns-nonnull-attribute",
    "shift-base",
    "shift-exponent",
    "signed-integer-overflow",
    "unreachable",
    "vla-bound",
)

CC1_WARNINGS = (
    "-Wall",
    "-Wextra",
    "-Wpedantic",
    "-Wconversion",
    "-Wshadow",
    "-Werror",
)

SOURCE_SUFFIXES = (".c", ".cc", ".cpp", ".cxx", ".C")

CHECK_NAMES = (
    "compile-effective",
    "compile-cmake",
    "pair",
    "link",
    "parse",
    "cc1-run",
    "cc1-frame",
    "cc1-sanitize",
    "cc1-recover",
    "cc1-trap",
    "cc1-warn",
    "cc1-now",
    "cc1-no-wno-error",
    "cc1-mllvm",
    "cc1-include",
)

BOOK_VALUE = {"-I", "-isystem", "-iquote", "-D", "-MT", "-MF", "-MQ"}
BOOK_BARE = {"-MD", "-MMD"}
# Values of these driver options are not flags. The option itself is not
# on the pinned lists, so the option token fails closed.
SKIP_VALUE = {
    "-include",
    "-imacros",
    "-mllvm",
    "-Xclang",
    "-Xassembler",
    "-Xlinker",
    "-Xpreprocessor",
}


def disabled_checks():
    """Checks dropped for the mutation selftest. Production ignores the list."""
    if os.environ.get("CIMPLENOTE_MUTATION") != "1":
        return frozenset()
    raw = os.environ.get("CIMPLENOTE_DISABLE_CHECKS", "")
    return frozenset(part for part in raw.split(",") if part)


def check_on(name):
    return name not in disabled_checks()


def clang_required():
    return os.environ.get("CIMPLENOTE_REQUIRE_CLANG") == "1"


def clang_binary():
    return shutil.which("clang++-18") or ""


def _root_path(root, relative, source, binary):
    base = source if root == "source" else binary
    return os.path.normpath(os.path.join(base, relative))


def bookkeeping_tokens(relative, source, binary, qt):
    """Pinned -D, -I, -isystem, and -std tokens, in the order CMake emits them."""
    spec = TU_SPEC[relative]
    tokens = []
    for item in spec["defines"]:
        if isinstance(item, str):
            tokens.append("-D" + item)
            continue
        name, (root, rel) = item
        path = _root_path(root, rel, source, binary)
        tokens.append('-D' + name + '="' + path + '"')
    for root, rel in spec["includes"]:
        # CMake joins -I with its path. -isystem stays two argv tokens.
        tokens.append("-I" + _root_path(root, rel, source, binary))
    for suffix in spec["isystem"]:
        tokens.append("-isystem")
        tokens.append(os.path.normpath(os.path.join(qt, suffix)))
    tokens.append(STD)
    return tokens


def compile_argv(relative, source, binary, qt, compiler="clang++-18"):
    """One translation unit's argv in the order CMake writes it."""
    spec = TU_SPEC[relative]
    defines = []
    includes = []
    isystem = []
    for item in spec["defines"]:
        if isinstance(item, str):
            defines.append("-D" + item)
        else:
            name, (root, rel) = item
            path = _root_path(root, rel, source, binary)
            defines.append('-D' + name + '="' + path + '"')
    for root, rel in spec["includes"]:
        includes.append("-I" + _root_path(root, rel, source, binary))
    for suffix in spec["isystem"]:
        isystem.extend(["-isystem", os.path.normpath(os.path.join(qt, suffix))])
    flags = [token for token in EFFECTIVE_COMPILE if token != "-c"]
    # -std sits between -g and -Wall on the real command line.
    std_at = flags.index("-Wall")
    flags = flags[:std_at] + [STD] + flags[std_at:]
    return [
        compiler,
        *defines,
        *includes,
        *isystem,
        *flags,
        "-o",
        relative + ".o",
        "-c",
        relative,
    ]


def module_compile_argv(
    relative,
    source,
    binary,
    qt="",
    defines=None,
    includes=None,
    isystem=None,
    compiler="clang++-18",
):
    """Argv for a TU that is not in TU_SPEC.

    defines are names without -D. includes are (root, rel) pairs. isystem
    entries are suffixes of qt. An empty isystem list is Qt-free.
    """
    define_tokens = ["-D" + name for name in (defines or ())]
    include_tokens = [
        "-I" + _root_path(root, rel, source, binary) for root, rel in (includes or ())
    ]
    isystem_tokens = []
    for suffix in (isystem or ()):
        isystem_tokens.extend(["-isystem", os.path.normpath(os.path.join(qt, suffix))])
    flags = [token for token in EFFECTIVE_COMPILE if token != "-c"]
    std_at = flags.index("-Wall")
    flags = flags[:std_at] + [STD] + flags[std_at:]
    return [
        compiler,
        *define_tokens,
        *include_tokens,
        *isystem_tokens,
        *flags,
        "-o",
        relative + ".o",
        "-c",
        relative,
    ]


def is_source(token, relative, absolute):
    if token == relative or token == absolute:
        return True
    norm = os.path.normpath(token)
    if norm == os.path.normpath(absolute) or norm == os.path.normpath(relative):
        return True
    return False


def _normalize_define(token):
    for name in ("QT_TESTCASE_BUILDDIR", "QT_TESTCASE_SOURCEDIR"):
        prefix = "-D" + name + "="
        if not token.startswith(prefix):
            continue
        raw = token[len(prefix):]
        quoted = len(raw) >= 2 and raw[0] == '"' and raw[-1] == '"'
        path = raw[1:-1] if quoted else raw
        path = os.path.normpath(path)
        if quoted:
            return prefix + '"' + path + '"'
        return prefix + path
    return token


def normalize_book(tokens):
    """Join nothing. Normalize -I/-isystem values and quoted Qt Test defines."""
    out = []
    index = 0
    while index < len(tokens):
        token = tokens[index]
        if token in ("-isystem", "-iquote") and index + 1 < len(tokens):
            out.append(token)
            out.append(os.path.normpath(tokens[index + 1]))
            index += 2
            continue
        if token == "-I" and index + 1 < len(tokens):
            out.append("-I" + os.path.normpath(tokens[index + 1]))
            index += 2
            continue
        if (
            token.startswith("-I")
            and not token.startswith("-include")
            and not token.startswith("-imacros")
        ):
            out.append("-I" + os.path.normpath(token[2:]))
            index += 1
            continue
        if token.startswith("-D"):
            out.append(_normalize_define(token))
            index += 1
            continue
        out.append(token)
        index += 1
    return out


def classify(argv, relative, absolute, pair):
    """Return (bookkeeping tokens, remainder tokens, notes).

    Notes are complete FAIL lines for a bad compiler or a missing source.
    """
    notes = []
    if not argv:
        return [], [], ["FAIL " + relative + " missing source file"]
    if os.path.basename(argv[0]) != "clang++-18":
        notes.append("FAIL " + relative + " contains token " + argv[0])
    book = []
    rest = []
    saw_source = False
    index = 1
    while index < len(argv):
        token = argv[index]
        if is_source(token, relative, absolute):
            saw_source = True
            index += 1
            continue
        if token == "-o":
            index += 2 if pair and index + 1 < len(argv) else 1
            continue
        if token in BOOK_VALUE:
            book.append(token)
            if pair and index + 1 < len(argv):
                book.append(argv[index + 1])
                index += 2
            else:
                index += 1
            continue
        if token in BOOK_BARE or token.startswith("-std="):
            book.append(token)
            index += 1
            continue
        if (
            token.startswith("-I")
            and not token.startswith("-include")
            and not token.startswith("-imacros")
        ):
            book.append(token)
            index += 1
            continue
        if token.startswith("-D") or token.startswith("-isystem") or token.startswith("-iquote"):
            book.append(token)
            index += 1
            continue
        if pair and (token in SKIP_VALUE or token == "--config"):
            rest.append(token)
            index += 2 if index + 1 < len(argv) else 1
            continue
        rest.append(token)
        index += 1
    if not saw_source:
        notes.append("FAIL " + relative + " missing source file")
    return book, rest, notes


def token_diff(actual, expected):
    """Yield (kind, token) for a token-for-token difference.

    kind is ``contains``, ``missing``, or ``reordered``. A token that moves
    and stays on the line is reordered. A token only on the actual line is
    an extra. A token only on the expected line is missing.
    """
    matcher = difflib.SequenceMatcher(a=expected, b=actual, autojunk=False)
    events = []
    for tag, i1, i2, j1, j2 in matcher.get_opcodes():
        if tag == "equal":
            continue
        if tag in ("replace", "insert"):
            for token in actual[j1:j2]:
                events.append(("ins", token))
        if tag in ("replace", "delete"):
            for token in expected[i1:i2]:
                events.append(("del", token))
    deleted = {}
    for kind, token in events:
        if kind == "del":
            deleted[token] = deleted.get(token, 0) + 1
    used = {}
    emitted = []
    for kind, token in events:
        if kind != "ins":
            continue
        left = deleted.get(token, 0) - used.get(token, 0)
        if left > 0:
            used[token] = used.get(token, 0) + 1
            emitted.append(("reordered", token))
        else:
            emitted.append(("contains", token))
    for kind, token in events:
        if kind != "del":
            continue
        if used.get(token, 0):
            used[token] -= 1
            continue
        emitted.append(("missing", token))
    return emitted


def format_diff(actual, expected, prefix):
    lines = []
    for kind, token in token_diff(actual, expected):
        if kind == "contains":
            lines.append(prefix + "contains token " + token)
        elif kind == "reordered":
            lines.append(prefix + "reordered token " + token)
        else:
            lines.append(prefix + "missing " + token)
    return lines


def _is_under(path, root):
    try:
        path_abs = os.path.realpath(path)
        root_abs = os.path.realpath(root)
        return os.path.commonpath([path_abs, root_abs]) == root_abs
    except (ValueError, OSError):
        return False


def _include_inside(path, source, binary, directory):
    if path == "" or directory == "":
        return False
    if os.path.isabs(path):
        resolved = os.path.realpath(path)
    else:
        resolved = os.path.realpath(os.path.join(directory, path))
    return _is_under(resolved, source) or _is_under(resolved, binary)


def _path_under_root(path, root):
    if path == "":
        return False
    path = os.path.normpath(path)
    if not os.path.isabs(path):
        path = os.path.join(root, path)
    return _is_under(path, root)


def _split_qt_isystem(path):
    path = os.path.normpath(path)
    suffixes = sorted(
        (os.path.normpath(item) for item in ISYSTEM_SUFFIXES),
        key=len,
        reverse=True,
    )
    for suffix in suffixes:
        if path == suffix:
            return "", suffix
        marker = os.sep + suffix
        if path.endswith(marker):
            return path[: -len(marker)], suffix
    return None, None


def _isystem_matches_db_prefix(path, db_qt_prefix):
    path = os.path.normpath(path)
    for suffix in ISYSTEM_SUFFIXES:
        if path == os.path.normpath(os.path.join(db_qt_prefix, suffix)):
            return True
    return False


def _define_allowed(token, source, binary):
    if not token.startswith("-D"):
        return False
    body = token[2:]
    if body in ALLOWED_DEFINES:
        return True
    for name, root in (
        ("QT_TESTCASE_BUILDDIR", binary),
        ("QT_TESTCASE_SOURCEDIR", source),
    ):
        prefix = name + "="
        if not body.startswith(prefix):
            continue
        raw = body[len(prefix) :]
        quoted = len(raw) >= 2 and raw[0] == '"' and raw[-1] == '"'
        if not quoted:
            return False
        return _path_under_root(raw[1:-1], root)
    return False


def generic_bookkeeping_failures(
    book, relative, source, binary, directory, db_qt_prefix
):
    """Fail-closed compile-cmake tokens for TUs that are not in TU_SPEC."""
    lines = []
    prefix = "FAIL " + relative + " "
    std_count = 0
    pending_isystem = []
    markdown_no_qt = relative.startswith("src/markdown/")
    index = 0
    while index < len(book):
        token = book[index]
        if token == STD:
            std_count += 1
            if std_count > 1:
                lines.append(prefix + "contains token " + token)
            index += 1
            continue
        if token.startswith("-std="):
            lines.append(prefix + "contains token " + token)
            index += 1
            continue
        if token.startswith("-D"):
            if markdown_no_qt and token.startswith("-DQT_"):
                lines.append(prefix + "contains token " + token)
            elif not _define_allowed(token, source, binary):
                lines.append(prefix + "contains token " + token)
            index += 1
            continue
        if (
            token.startswith("-I")
            and not token.startswith("-include")
            and not token.startswith("-imacros")
        ):
            if not _include_inside(token[2:], source, binary, directory):
                lines.append(prefix + "contains token " + token)
            index += 1
            continue
        if token == "-isystem" and index + 1 < len(book):
            path = book[index + 1]
            if markdown_no_qt:
                lines.append(prefix + "contains token " + path)
            elif db_qt_prefix == "__conflict__":
                lines.append(prefix + "contains token " + path)
            elif db_qt_prefix is not None:
                if not _isystem_matches_db_prefix(path, db_qt_prefix):
                    lines.append(prefix + "contains token " + path)
            else:
                pending_isystem.append(path)
            index += 2
            continue
        lines.append(prefix + "contains token " + token)
        index += 1
    if db_qt_prefix is None and pending_isystem:
        parsed = []
        prefixes = set()
        suffixes = set()
        for path in pending_isystem:
            found_prefix, suffix = _split_qt_isystem(path)
            if found_prefix is None:
                lines.append(prefix + "contains token " + path)
                continue
            parsed.append((found_prefix, suffix, path))
            prefixes.add(found_prefix)
            suffixes.add(suffix)
        specific = {os.path.normpath(item) for item in ISYSTEM_QT_SPECIFIC_SUFFIXES}
        if parsed and (len(prefixes) != 1 or not (suffixes & specific)):
            for _found, _suffix, path in parsed:
                lines.append(prefix + "contains token " + path)
    if std_count == 0:
        lines.append(prefix + "missing " + STD)
    return lines


def qt_prefix_from_book(tokens):
    """The Qt prefix implied by an -isystem path that ends in include/QtCore."""
    needle = "/include/QtCore"
    found = None
    index = 0
    while index < len(tokens):
        if tokens[index] == "-isystem" and index + 1 < len(tokens):
            value = tokens[index + 1]
            if value.endswith(needle):
                prefix = value[: -len(needle)]
                if found is None:
                    found = prefix
                elif found != prefix:
                    return None
            index += 2
            continue
        index += 1
    return found


def driver_failures(
    argv, relative, absolute, source, binary, directory="", db_qt_prefix=None
):
    lines = []
    pair = check_on("pair")
    book, rest, notes = classify(argv, relative, absolute, pair)
    lines.extend(notes)
    book = normalize_book(book)
    if check_on("compile-cmake"):
        if relative in TU_SPEC:
            qt = qt_prefix_from_book(book)
            if qt is None:
                qt = "__qt_prefix_missing__"
            expected = normalize_book(bookkeeping_tokens(relative, source, binary, qt))
            lines.extend(format_diff(book, expected, "FAIL " + relative + " "))
        else:
            lines.extend(
                generic_bookkeeping_failures(
                    book, relative, source, binary, directory, db_qt_prefix
                )
            )
    if check_on("compile-effective"):
        lines.extend(format_diff(rest, EFFECTIVE_COMPILE, "FAIL " + relative + " "))
    return lines


def cc1_failures(tokens, relative):
    lines = []
    if check_on("cc1-frame"):
        frame = [token for token in tokens if token.startswith("-mframe-pointer=")]
        if "-mframe-pointer=all" not in tokens:
            lines.append("FAIL " + relative + " cc1 missing -mframe-pointer=all")
        for token in frame:
            if token != "-mframe-pointer=all":
                lines.append("FAIL " + relative + " cc1 contains token " + token)
    enabled = set()
    sanitize_tokens = []
    disables = []
    for token in tokens:
        if token.startswith("-fsanitize="):
            sanitize_tokens.append(token)
            enabled.update(part for part in token.split("=", 1)[1].split(",") if part)
        elif token.startswith("-fno-sanitize="):
            disables.append(token)
            for part in token.split("=", 1)[1].split(","):
                enabled.discard(part)
    if check_on("cc1-sanitize"):
        for token in sanitize_tokens:
            names = [part for part in token.split("=", 1)[1].split(",") if part]
            if "vptr" in names:
                lines.append("FAIL " + relative + " cc1 contains token " + token)
        for token in disables:
            lines.append("FAIL " + relative + " cc1 contains token " + token)
        for name in CC1_SANITIZE:
            if name not in enabled:
                lines.append("FAIL " + relative + " cc1 missing sanitizer " + name)
    if check_on("cc1-recover"):
        for token in tokens:
            if token.startswith("-fsanitize-recover="):
                lines.append("FAIL " + relative + " cc1 contains token " + token)
    if check_on("cc1-trap"):
        for token in tokens:
            if token.startswith("-fsanitize-trap="):
                lines.append("FAIL " + relative + " cc1 contains token " + token)
    if check_on("cc1-warn"):
        for token in CC1_WARNINGS:
            if token not in tokens:
                lines.append("FAIL " + relative + " cc1 missing " + token)
    if check_on("cc1-now"):
        if "-w" in tokens:
            lines.append("FAIL " + relative + " cc1 contains token -w")
    if check_on("cc1-no-wno-error"):
        for token in tokens:
            if token.startswith("-Wno-error"):
                lines.append("FAIL " + relative + " cc1 contains token " + token)
    if check_on("cc1-mllvm"):
        if "-mllvm" in tokens:
            lines.append("FAIL " + relative + " cc1 contains token -mllvm")
    if check_on("cc1-include"):
        if "-include" in tokens:
            lines.append("FAIL " + relative + " cc1 contains token -include")
    return lines


def extract_cc1(text):
    for line in text.splitlines():
        if '"-cc1"' not in line:
            continue
        try:
            return shlex.split(line)
        except ValueError:
            return None
    return None


def run_cc1(argv, directory):
    if not check_on("cc1-run"):
        return [], None
    clang = clang_binary()
    if not clang:
        if clang_required():
            return ["FAIL clang++-18 not found"], None
        return ["SKIP clang++-18 cc1 check"], None
    if not argv:
        return ["FAIL clang -### missing argv"], None
    proc = subprocess.run(
        [clang, "-###", *argv[1:]],
        cwd=directory if directory else None,
        check=False,
        capture_output=True,
        text=True,
    )
    text = proc.stdout + "\n" + proc.stderr
    tokens = extract_cc1(text)
    if tokens is None:
        return ["FAIL clang -### exited " + str(proc.returncode) + " with no cc1 line"], None
    return [], tokens


def mismatch_lines(arguments, command, relative):
    if not check_on("compile-effective"):
        return []
    limit = min(len(arguments), len(command))
    for index in range(limit):
        if arguments[index] != command[index]:
            return ["FAIL " + relative + " contains token " + command[index]]
    if len(command) > len(arguments):
        return ["FAIL " + relative + " contains token " + command[len(arguments)]]
    if len(arguments) > len(command):
        return ["FAIL " + relative + " contains token " + arguments[len(command)]]
    return []


def parse_side(entry):
    arguments = None
    command = None
    errors = []
    saw_arguments = "arguments" in entry
    saw_command = "command" in entry
    if saw_arguments:
        raw = entry.get("arguments")
        if isinstance(raw, list) and all(isinstance(item, str) for item in raw):
            arguments = list(raw)
        else:
            errors.append("arguments")
    if saw_command:
        raw = entry.get("command")
        if isinstance(raw, str):
            try:
                command = shlex.split(raw)
            except ValueError:
                errors.append("command")
        else:
            errors.append("command")
    if not saw_arguments and not saw_command:
        errors.append("absent")
    return arguments, command, errors


def _no_arguments(arguments, command):
    if arguments is None and command is None:
        return True
    if arguments is not None and len(arguments) == 0:
        return True
    if command is not None and len(command) == 0:
        return True
    return False


def derive_db_qt_prefix(commands, workspace):
    """Qt prefix shared by TU_SPEC entries in the compile database, or None.

    Conflicting prefixes return ``__conflict__`` so generic ``-isystem``
    checks reject every path instead of falling back to standalone mode.
    """
    found = None
    for entry in commands:
        if not isinstance(entry, dict):
            continue
        relative, absolute = relative_path(entry, workspace)
        if relative is None or relative not in TU_SPEC:
            continue
        arguments, command, _errors = parse_side(entry)
        argv = arguments if arguments is not None else command
        if not argv:
            continue
        book, _rest, _notes = classify(argv, relative, absolute, True)
        book = normalize_book(book)
        prefix = qt_prefix_from_book(book)
        if prefix is None:
            continue
        if found is None:
            found = prefix
        elif found != prefix:
            return "__conflict__"
    return found


def entry_gates(entry, relative, absolute, source, binary, db_qt_prefix=None):
    """Return (allowlist lines, cc1 lines). Empty means that gate passed."""
    allow = []
    cc1 = []
    arguments, command, errors = parse_side(entry)
    if not check_on("parse"):
        errors = []
        if arguments is None and command is None:
            return allow, cc1
    elif "absent" in errors or (not errors and _no_arguments(arguments, command)):
        return (
            ["FAIL " + relative + " entry has no arguments"],
            ["FAIL " + relative + " cc1 entry has no arguments"],
        )
    if "arguments" in errors:
        allow.append("FAIL " + relative + " arguments do not parse")
        cc1.append("FAIL " + relative + " cc1 arguments do not parse")
    if "command" in errors:
        allow.append("FAIL " + relative + " command does not parse")
        cc1.append("FAIL " + relative + " cc1 command does not parse")
    if errors:
        return allow, cc1

    if arguments is not None and command is not None:
        if arguments != command:
            for line in mismatch_lines(arguments, command, relative):
                if line not in allow:
                    allow.append(line)
        lists = [arguments, command]
    elif arguments is not None:
        lists = [arguments]
    else:
        lists = [command]

    directory = entry.get("directory") or os.getcwd()
    if not isinstance(directory, str) or directory == "":
        directory = os.getcwd()
    for tokens in lists:
        for line in driver_failures(
            tokens, relative, absolute, source, binary, directory, db_qt_prefix
        ):
            if line not in allow:
                allow.append(line)
        cc1_notes, cc1_tokens = run_cc1(tokens, directory)
        for note in cc1_notes:
            if note.startswith("FAIL clang") or note.startswith("SKIP clang"):
                if note.startswith("SKIP"):
                    line = "SKIP " + relative + " clang++-18 cc1 check"
                elif note == "FAIL clang++-18 not found":
                    line = "FAIL " + relative + " clang++-18 not found"
                else:
                    line = "FAIL " + relative + " " + note[len("FAIL "):]
            else:
                line = note
            if line not in cc1:
                cc1.append(line)
        if cc1_tokens is not None:
            for line in cc1_failures(cc1_tokens, relative):
                if line not in cc1:
                    cc1.append(line)
    return allow, cc1


def qt_prefix_from_link(tokens):
    for token in tokens:
        if token.endswith(QT_CORE_LIB):
            return token[: -len(QT_CORE_LIB)]
    return None


def _link_command_tokens(text):
    lines = []
    for raw in text.splitlines():
        if raw.strip() == "":
            continue
        try:
            lines.append(shlex.split(raw))
        except ValueError:
            lines.append(None)
    return lines


def archive_failures(commands):
    prefix = "FAIL link cimplenote_window "
    lines = []
    if len(commands) != len(ARCHIVE_BODIES):
        lines.append(prefix + "missing link command")
    for index, expected_body in enumerate(ARCHIVE_BODIES):
        if index >= len(commands) or commands[index] is None:
            lines.append(prefix + "missing " + ARCHIVE_TOOLS[index])
            continue
        actual = commands[index]
        tool = os.path.basename(actual[0]) if actual else ""
        if tool != ARCHIVE_TOOLS[index]:
            shown = actual[0] if actual else ""
            lines.append(prefix + "contains token " + shown)
            continue
        lines.extend(format_diff(actual[1:], expected_body, prefix))
    return lines


def executable_link_failures(name, command, module_archives=()):
    prefix = "FAIL link " + name + " "
    if command is None:
        return [prefix + "missing link command"]
    tokens = list(command)
    if not tokens or os.path.basename(tokens[0]) != "clang++-18":
        shown = tokens[0] if tokens else ""
        return [prefix + "contains token " + shown]
    body = tokens[1:]
    qt = qt_prefix_from_link(body)
    if qt is None:
        qt = "__qt_prefix_missing__"
    if not check_on("link"):
        return []
    return format_diff(
        body, link_body(name, qt, module_archives=module_archives), prefix
    )


def link_report(binary, expected=None):
    """Return (name, failure lines) for each pinned link.txt.

    An empty failure list means that link matched. The link check is skipped
    entirely when the mutation selftest drops it, and this returns no rows.
    """
    if not check_on("link"):
        return []
    module_archives = cimplenote_module_archives(expected or ())
    rows = []
    for name, relative in LINK_FILES:
        path = os.path.join(binary, relative)
        prefix = "FAIL link " + name + " "
        if not os.path.isfile(path):
            rows.append((name, [prefix + "missing link.txt"]))
            continue
        with open(path, encoding="utf-8") as handle:
            commands = _link_command_tokens(handle.read())
        if name == "cimplenote_window":
            rows.append((name, archive_failures(commands)))
            continue
        if len(commands) != 1:
            rows.append((name, [prefix + "missing link command"]))
            continue
        archives = module_archives if name == "CimpleNote" else ()
        rows.append((name, executable_link_failures(name, commands[0], archives)))
    return rows


def relative_path(entry, workspace):
    raw = entry.get("file")
    if not isinstance(raw, str) or raw == "":
        return None, None
    directory = entry.get("directory", workspace)
    if not isinstance(directory, str) or directory == "":
        directory = workspace
    absolute = raw if os.path.isabs(raw) else os.path.join(directory, raw)
    absolute = os.path.abspath(absolute)
    relative = os.path.relpath(absolute, workspace).replace(os.sep, "/")
    return relative, absolute


def is_project_translation_unit(relative):
    if not (relative.startswith("src/") or relative.startswith("tests/")):
        return False
    return relative.endswith(SOURCE_SUFFIXES)


def check(db_path, workspace, expected_dir=None):
    if expected_dir is None:
        expected_dir = default_expected_dir()
    expected, pin_errors = load_expected_translation_units(expected_dir)
    if pin_errors:
        for line in pin_errors:
            print(line, flush=True)
        return 1

    workspace = os.path.abspath(workspace)
    binary = os.path.dirname(os.path.abspath(db_path))
    if not os.path.isfile(db_path):
        print("FAIL missing compile database " + db_path, flush=True)
        return 1

    try:
        with open(db_path, encoding="utf-8") as handle:
            commands = json.load(handle)
    except json.JSONDecodeError:
        print("FAIL compile database is not valid JSON " + db_path, flush=True)
        return 1

    if not isinstance(commands, list) or len(commands) == 0:
        print("FAIL empty compile database", flush=True)
        return 1

    db_qt_prefix = derive_db_qt_prefix(commands, workspace)
    by_file = {path: [] for path in expected}
    matched = 0
    unexpected = []
    seen_unexpected = set()
    absolutes = {}
    for entry in commands:
        if not isinstance(entry, dict):
            continue
        relative, absolute = relative_path(entry, workspace)
        if relative is None:
            continue
        if relative in by_file:
            matched += 1
            by_file[relative].append(entry)
            absolutes[relative] = absolute
            continue
        if is_project_translation_unit(relative) and relative not in seen_unexpected:
            seen_unexpected.add(relative)
            unexpected.append(relative)

    failed = False
    for path in unexpected:
        print("FAIL " + path + " is not in the expected translation unit list", flush=True)
        failed = True
    if matched == 0:
        print("FAIL no translation units matched", flush=True)
        failed = True
    for path in expected:
        entries = by_file[path]
        if not entries:
            print("FAIL " + path + " missing from compile database", flush=True)
            failed = True
            continue
        absolute = absolutes.get(path, os.path.join(workspace, path))
        allow_lines = []
        cc1_lines = []
        for entry in entries:
            allow_part, cc1_part = entry_gates(
                entry, path, absolute, workspace, binary, db_qt_prefix
            )
            for line in allow_part:
                if line not in allow_lines:
                    allow_lines.append(line)
            for line in cc1_part:
                if line not in cc1_lines:
                    cc1_lines.append(line)
        if allow_lines:
            for line in allow_lines:
                print(line, flush=True)
            failed = True
        else:
            print("PASS " + path + " allowlist", flush=True)
        if cc1_lines:
            for line in cc1_lines:
                print(line, flush=True)
            failed = True
        else:
            print("PASS " + path + " cc1", flush=True)

    if os.path.isfile(os.path.join(binary, "CMakeCache.txt")):
        for name, link_lines in link_report(binary, expected):
            if link_lines:
                for line in link_lines:
                    print(line, flush=True)
                failed = True
            else:
                print("PASS link " + name + " allowlist", flush=True)
    return 1 if failed else 0


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("db_path")
    parser.add_argument("--workspace", default=os.environ.get("GITHUB_WORKSPACE", os.getcwd()))
    parser.add_argument("--expected-dir", default=default_expected_dir())
    args = parser.parse_args()
    return check(args.db_path, args.workspace, args.expected_dir)


if __name__ == "__main__":
    sys.exit(main())
