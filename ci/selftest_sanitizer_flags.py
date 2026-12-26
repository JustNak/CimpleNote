#!/usr/bin/env python3
"""Mutant compile databases for the sanitizer flag check.

Each mutant must fail, and the failure lines must name that case's token and
translation unit. A run that exits 0, or that prints any other line, fails
this selftest. The synthetic good database must pass, including when
The CMake order is the passing control. Placing ``-fno-sanitize-recover=all``
before ``-fsanitize=address,undefined`` is a reordered token: the driver check
fails and names that token, while ``clang++-18 -###`` stays clean. When
--compile-commands is set, the real CMake database and its link.txt lines must
pass too, and this script prints that cc1 line.

``-Wno-error=deprecated-declarations`` is rejected on purpose. It is a
``-Wno-error*`` token.

With every check enabled, every mutant must be killed. The script then drops
each check in ``check_sanitizer_flags.CHECK_NAMES`` and requires the selftest
expectations to fail, so a removed check cannot hide. ``CIMPLENOTE_MUTATION=1``
is set only for that pass. Without ``clang++-18``, and without
``CIMPLENOTE_REQUIRE_CLANG=1``, the translation-unit cases print SKIP and this
script does not print PASS for them.
"""

import argparse
import json
import os
import shlex
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
CHECKER = os.path.join(os.path.dirname(os.path.abspath(__file__)), "check_sanitizer_flags.py")
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check_sanitizer_flags as checker  # noqa: E402

TU = "src/app/main.cpp"
OTHERS = ("src/app/MainWindow.cpp", "tests/tst_smoke.cpp")
CORE_TU = "src/core/Doc.cpp"
MD_TU = "src/markdown/Parser.cpp"

# cc1 tokens observed from clang++-18 -### for the planted driver flags.
CC1_WITH_VPTR = (
    "-fsanitize=address,alignment,array-bounds,bool,builtin,enum,"
    "float-cast-overflow,function,integer-divide-by-zero,nonnull-attribute,"
    "null,pointer-overflow,return,returns-nonnull-attribute,shift-base,"
    "shift-exponent,signed-integer-overflow,unreachable,vla-bound,vptr"
)
CC1_RECOVER = (
    "-fsanitize-recover=alignment,array-bounds,bool,builtin,enum,"
    "float-cast-overflow,function,integer-divide-by-zero,nonnull-attribute,"
    "null,pointer-overflow,returns-nonnull-attribute,shift-base,"
    "shift-exponent,signed-integer-overflow,vla-bound"
)
CC1_TRAP = (
    "-fsanitize-trap=alignment,array-bounds,bool,builtin,enum,"
    "float-cast-overflow,function,integer-divide-by-zero,nonnull-attribute,"
    "null,pointer-overflow,return,returns-nonnull-attribute,shift-base,"
    "shift-exponent,signed-integer-overflow,unreachable,vla-bound"
)
CC1_NAMES = (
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


def clang_path():
    return checker.clang_binary()


QT = "/opt/qt/6.12.1/gcc_64"

APP_TUS = (
    "src/app/MainWindow.cpp",
    "src/app/main.cpp",
    "tests/tst_smoke.cpp",
)

APP_PIN_BODY = "src/app/MainWindow.cpp\nsrc/app/main.cpp\ntests/tst_smoke.cpp\n"


def good_tokens(tu, source, binary):
    return checker.compile_argv(tu, source, binary, QT)


def core_tokens(source, binary, extra=None, drop=None):
    tokens = checker.module_compile_argv(
        CORE_TU,
        source,
        binary,
        QT,
        defines=["QT_CORE_LIB"],
        includes=[
            ("source", "src/core"),
            ("binary", "src/core/cimplenote_core_autogen/include"),
        ],
        isystem=["include/QtCore", "include", "mkspecs/linux-g++"],
    )
    if drop is not None:
        tokens = [token for token in tokens if token != drop]
    if extra:
        tokens = list(tokens) + list(extra)
    return tokens


def markdown_tokens(source, binary, extra=None):
    tokens = checker.module_compile_argv(
        MD_TU,
        source,
        binary,
        "",
        defines=(),
        includes=[("source", "src/markdown")],
        isystem=(),
    )
    if extra:
        tokens = list(tokens) + list(extra)
    return tokens


def command_entry(workspace, tu, tokens):
    return {
        "directory": workspace,
        "file": tu,
        "command": shlex.join(tokens),
    }


def database(workspace, binary, main_tokens, extra_main=None):
    entries = [
        command_entry(
            workspace,
            "src/app/MainWindow.cpp",
            good_tokens("src/app/MainWindow.cpp", workspace, binary),
        )
    ]
    entries.append(command_entry(workspace, TU, main_tokens))
    if extra_main is not None:
        entries.append(extra_main)
    entries.append(
        command_entry(
            workspace,
            "tests/tst_smoke.cpp",
            good_tokens("tests/tst_smoke.cpp", workspace, binary),
        )
    )
    return entries


def _gate_rows(path, fail_lines):
    allow_fail = []
    cc1_fail = []
    for line in fail_lines:
        if (
            " cc1 " in line
            or "clang -###" in line
            or line.startswith("SKIP " + path)
            or line.endswith("clang++-18 not found")
        ):
            cc1_fail.append(line)
        else:
            allow_fail.append(line)
    rows = []
    rows.extend(allow_fail)
    if not allow_fail:
        rows.append("PASS " + path + " allowlist")
    rows.extend(cc1_fail)
    if not cc1_fail:
        rows.append("PASS " + path + " cc1")
    return rows


def framed(main_lines):
    return (
        _gate_rows("src/app/MainWindow.cpp", [])
        + _gate_rows(TU, main_lines)
        + _gate_rows("tests/tst_smoke.cpp", [])
    )


def missing_sanitizers(names):
    return ["FAIL " + TU + " cc1 missing sanitizer " + name for name in names]


def before_wall(tokens, flag):
    rewritten = []
    for token in tokens:
        if token == "-Wall":
            rewritten.append(flag)
        rewritten.append(token)
    return rewritten


def reorder_recover(tokens):
    flag = "-fno-sanitize-recover=all"
    sanitizer = "-fsanitize=address,undefined"
    body = [token for token in tokens if token != flag]
    rewritten = []
    for token in body:
        if token == sanitizer:
            rewritten.append(flag)
        rewritten.append(token)
    return rewritten


def run_checker(db_path, workspace, env=None, expected_dir=None):
    cmd = [sys.executable, CHECKER, db_path, "--workspace", workspace]
    if expected_dir is not None:
        cmd.extend(["--expected-dir", expected_dir])
    proc = subprocess.run(
        cmd,
        check=False,
        capture_output=True,
        text=True,
        env=env,
    )
    return proc.returncode, proc.stdout.splitlines(), proc.stderr


def unpack_case(item):
    if len(item) == 5:
        return item
    return (*item, None)


def write_expected_dir(directory, files):
    os.makedirs(directory, exist_ok=True)
    paths = {}
    for name, body in files.items():
        path = os.path.join(directory, name)
        with open(path, "w", encoding="utf-8", newline="\n") as handle:
            handle.write(body)
        paths[name] = path
    return directory, paths


def write_db(directory, name, entries):
    path = os.path.join(directory, name + ".json")
    with open(path, "w", encoding="utf-8") as handle:
        json.dump(entries, handle)
    return path


def write_tu_file(directory, relative):
    os.makedirs(os.path.join(directory, os.path.dirname(relative)), exist_ok=True)
    with open(os.path.join(directory, relative), "w", encoding="utf-8") as handle:
        handle.write("int cimplenote_tu;\n")


def prepare_tree(directory):
    for relative in ("src/app/MainWindow.cpp", TU, "tests/tst_smoke.cpp", CORE_TU, MD_TU):
        write_tu_file(directory, relative)
    with open(os.path.join(directory, "w.cfg"), "w", encoding="utf-8") as handle:
        handle.write("-w\n")
    with open(os.path.join(directory, "silence.h"), "w", encoding="utf-8") as handle:
        handle.write("\n")
    with open(os.path.join(directory, "neg.rsp"), "w", encoding="utf-8") as handle:
        handle.write("-w\n")


def insert_after(tokens, anchor, flag):
    rewritten = []
    for token in tokens:
        rewritten.append(token)
        if token == anchor:
            rewritten.append(flag)
    return rewritten


def move_before(tokens, flag, anchor):
    body = [token for token in tokens if token != flag]
    rewritten = []
    for token in body:
        if token == anchor:
            rewritten.append(flag)
        rewritten.append(token)
    return rewritten


def build_cases(workspace, binary):
    base = good_tokens(TU, workspace, binary)
    cases = []

    def add(name, tokens, main_lines, must_fail=True):
        cases.append((name, tokens, framed(main_lines), must_fail))

    def fail(token):
        return "FAIL " + TU + " contains token " + token

    def cc1(token):
        return "FAIL " + TU + " cc1 contains token " + token

    add("synthetic-good", base, [], must_fail=False)
    # cc1 for this order has no -fsanitize-recover= and no vptr. The driver
    # list is still rejected because the token is not in CMake's order.
    add("recover-before-sanitize", reorder_recover(base), [
        "FAIL " + TU + " reordered token -fno-sanitize-recover=all",
    ])
    add("reorder-werror", move_before(base, "-Werror", "-Wall"), [
        "FAIL " + TU + " reordered token -Werror",
    ])
    add("extra-o1", insert_after(base, "-g", "-O1"), [fail("-O1")])
    add("warn-no-everything", base + ["--warn-no-everything"], [fail("--warn-no-everything")])
    add(
        "std-not-cxx20",
        ["-std=c++17" if token == "-std=c++20" else token for token in base],
        [fail("-std=c++17"), "FAIL " + TU + " missing -std=c++20"],
    )
    add(
        "prefix-sanitize",
        [
            "-fsanitize=address" if token == "-fsanitize=address,undefined" else token
            for token in base
        ],
        [
            fail("-fsanitize=address"),
            "FAIL " + TU + " missing -fsanitize=address,undefined",
            *missing_sanitizers(CC1_NAMES[1:]),
        ],
    )
    add(
        "substring-werror",
        ["-Werror=unused-variable" if token == "-Werror" else token for token in base],
        [
            fail("-Werror=unused-variable"),
            "FAIL " + TU + " missing -Werror",
            "FAIL " + TU + " cc1 missing -Werror",
        ],
    )
    add(
        "alias-std",
        ["--std=c++20" if token == "-std=c++20" else token for token in base],
        ["FAIL " + TU + " missing -std=c++20", fail("--std=c++20")],
    )

    appended = [
        ("omit-frame-pointer", "-fomit-frame-pointer", [
            fail("-fomit-frame-pointer"),
            "FAIL " + TU + " cc1 missing -mframe-pointer=all",
            cc1("-mframe-pointer=none"),
        ]),
        ("sanitize-vptr", "-fsanitize=vptr", [fail("-fsanitize=vptr"), cc1(CC1_WITH_VPTR)]),
        ("sanitize-undefined", "-fsanitize=undefined", [fail("-fsanitize=undefined"), cc1(CC1_WITH_VPTR)]),
        ("sanitize-address-undefined-again", "-fsanitize=address,undefined", [
            fail("-fsanitize=address,undefined"),
            cc1(CC1_WITH_VPTR),
        ]),
        ("at-file", "@neg.rsp", [fail("@neg.rsp"), cc1("-w")]),
        ("dash-w-after", "-w", [fail("-w"), cc1("-w")]),
        ("xclang-joined", "-Xclang=-fno-sanitize=address", [
            fail("-Xclang=-fno-sanitize=address"),
            cc1("-fno-sanitize=address"),
            "FAIL " + TU + " cc1 missing sanitizer address",
        ]),
        ("no-sanitize-address", "-fno-sanitize=address", [
            fail("-fno-sanitize=address"),
            "FAIL " + TU + " cc1 missing sanitizer address",
        ]),
        ("no-sanitize-undefined", "-fno-sanitize=undefined", [
            fail("-fno-sanitize=undefined"),
            *missing_sanitizers(CC1_NAMES[1:]),
        ]),
        ("no-sanitize-all", "-fno-sanitize=all", [
            fail("-fno-sanitize=all"),
            *missing_sanitizers(CC1_NAMES),
        ]),
        ("sanitize-recover-undefined", "-fsanitize-recover=undefined", [
            fail("-fsanitize-recover=undefined"),
            cc1(CC1_RECOVER),
        ]),
        ("Wno-everything", "-Wno-everything", [fail("-Wno-everything")]),
        ("Wno-conversion", "-Wno-conversion", [fail("-Wno-conversion")]),
        ("Wno-shadow", "-Wno-shadow", [fail("-Wno-shadow")]),
        ("Wno-pedantic", "-Wno-pedantic", [fail("-Wno-pedantic")]),
        ("Wno-extra", "-Wno-extra", [fail("-Wno-extra")]),
        ("Wno-all", "-Wno-all", [fail("-Wno-all")]),
        ("Wno-error", "-Wno-error", [fail("-Wno-error"), cc1("-Wno-error")]),
        ("Wno-error-equals", "-Wno-error=conversion", [
            fail("-Wno-error=conversion"),
            cc1("-Wno-error=conversion"),
        ]),
        ("sanitize-trap", "-fsanitize-trap=undefined", [
            fail("-fsanitize-trap=undefined"),
            cc1(CC1_TRAP),
        ]),
        ("no-warnings", "--no-warnings", [fail("--no-warnings"), cc1("-w")]),
        ("warn-no-error", "--warn-no-error", [fail("--warn-no-error"), cc1("-Wno-error")]),
        ("wp-w", "-Wp,-w", [fail("-Wp,-w"), cc1("-w")]),
        ("config", "--config=w.cfg", [
            fail("--config=w.cfg"),
            "FAIL " + TU + " clang -### exited 1 with no cc1 line",
        ]),
        ("include", "-include", None),
        ("momit-leaf", "-momit-leaf-frame-pointer", [
            fail("-momit-leaf-frame-pointer"),
            "FAIL " + TU + " cc1 missing -mframe-pointer=all",
            cc1("-mframe-pointer=non-leaf"),
        ]),
    ]
    for name, token, lines in appended:
        if name == "include":
            add(name, base + ["-include", "silence.h"], [fail("-include"), cc1("-include")])
            continue
        add(name, base + [token], lines)

    add("xclang-separate", base + ["-Xclang", "-fno-sanitize=address"], [
        fail("-Xclang"),
        cc1("-fno-sanitize=address"),
        "FAIL " + TU + " cc1 missing sanitizer address",
    ])
    add("dash-w-before", ["-w", *base], [fail("-w"), fail("clang++-18")])
    add("mllvm-asan-stack", base + ["-mllvm", "-asan-stack=0"], [fail("-mllvm"), cc1("-mllvm")])
    add("recover-then-sanitize", base + ["-fsanitize-recover=address", "-fsanitize=address"], [
        fail("-fsanitize-recover=address"),
        fail("-fsanitize=address"),
        cc1("-fsanitize-recover=address"),
    ])
    add("mt-werror", [token for token in base if token != "-Werror"] + ["-MT", "-Werror"], [
        "FAIL " + TU + " contains token -MT",
        "FAIL " + TU + " contains token -Werror",
        "FAIL " + TU + " missing -Werror",
        "FAIL " + TU + " cc1 missing -Werror",
    ])
    add("missing-werror", [token for token in base if token != "-Werror"], [
        "FAIL " + TU + " missing -Werror",
        "FAIL " + TU + " cc1 missing -Werror",
    ])
    add("missing-no-recover", [token for token in base if token != "-fno-sanitize-recover=all"], [
        "FAIL " + TU + " missing -fno-sanitize-recover=all",
        cc1(CC1_RECOVER),
    ])
    add(
        "wno-error-unused-before-wall",
        before_wall(base, "-Wno-error=unused-variable"),
        [fail("-Wno-error=unused-variable"), cc1("-Wno-error=unused-variable")],
    )
    add(
        "wno-error-deprecated-before-wall",
        before_wall(base, "-Wno-error=deprecated-declarations"),
        [
            fail("-Wno-error=deprecated-declarations"),
            cc1("-Wno-error=deprecated-declarations"),
        ],
    )
    add("cmake-cxx-flags-w", [base[0], "-w", *base[1:]], [fail("-w"), cc1("-w")])
    return cases


def _write_link_tree(binary, qt, extra=None, module_archives=()):
    for name, relative in checker.LINK_FILES:
        path = os.path.join(binary, relative)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        if name == "cimplenote_window":
            lines = [
                " ".join([
                    "/usr/bin/llvm-ar-18",
                    "qc",
                    "libcimplenote_window.a",
                    "CMakeFiles/cimplenote_window.dir/cimplenote_window_autogen/mocs_compilation.cpp.o",
                    "CMakeFiles/cimplenote_window.dir/MainWindow.cpp.o",
                ]),
                "/usr/bin/llvm-ranlib-18 libcimplenote_window.a",
            ]
        else:
            archives = module_archives if name == "CimpleNote" else ()
            body = checker.link_body(name, qt, module_archives=archives)
            if extra and name == "CimpleNote":
                body = [body[0], body[1], extra, *body[2:]]
            lines = [shlex.join(["/usr/bin/clang++-18", *body])]
        with open(path, "w", encoding="utf-8") as handle:
            handle.write("\n".join(lines) + "\n")


def gcc_install_case(source, binary):
    """The pinned gcc dir passes. A different dir fails and names that token."""
    try:
        lib = subprocess.check_output(["g++", "-print-file-name=libstdc++.so"], text=True).strip()
    except (OSError, subprocess.CalledProcessError):
        return None
    found = os.path.dirname(lib)
    if not found or not os.path.isdir(found):
        return None
    tokens = good_tokens(TU, source, binary)
    if found == checker.GCC_INSTALL_DIR:
        return tokens, framed([]), False
    swapped = [
        "--gcc-install-dir=" + found if token.startswith("--gcc-install-dir=") else token
        for token in tokens
    ]
    expected = framed([
        "FAIL " + TU + " contains token --gcc-install-dir=" + found,
        "FAIL " + TU + " missing " + checker.GCC_INSTALL,
    ])
    return swapped, expected, True


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--compile-commands", default="")
    parser.add_argument("--workspace", default=os.environ.get("GITHUB_WORKSPACE", os.getcwd()))
    args = parser.parse_args()
    failures = []
    require = os.environ.get("CIMPLENOTE_REQUIRE_CLANG") == "1"
    os.environ.pop("CIMPLENOTE_MUTATION", None)
    os.environ.pop("CIMPLENOTE_DISABLE_CHECKS", None)

    with tempfile.TemporaryDirectory(prefix="cimplenote-flag-mutants-") as directory:
        prepare_tree(directory)
        workspace = directory
        app_only_pins, _ = write_expected_dir(
            os.path.join(directory, "app-only-expected"),
            {
                "app.txt": (
                    "src/app/MainWindow.cpp\n"
                    "src/app/main.cpp\n"
                    "tests/tst_smoke.cpp\n"
                )
            },
        )

        def pins_for(explicit):
            return app_only_pins if explicit is None else explicit

        structural = []

        def remember(name, path, expected, must_fail, expected_dir=None):
            structural.append((name, path, expected, must_fail, expected_dir))

        expected_dir = checker.default_expected_dir()
        tus, pin_errors = checker.load_expected_translation_units(expected_dir)
        expected_union = [
            "src/app/MainWindow.cpp",
            "src/app/main.cpp",
            "src/core/Document.cpp",
            "src/markdown/BlockState.cpp",
            "src/markdown/HtmlRenderer.cpp",
            "src/markdown/InlineScanner.cpp",
            "src/markdown/MarkdownEngine.cpp",
            "src/markdown/Span.cpp",
            "src/storage/FileLoader.cpp",
            "src/storage/SafeWrite.cpp",
            "tests/tst_core.cpp",
            "tests/tst_markdown.cpp",
            "tests/tst_perf_editor.cpp",
            "tests/tst_perf_startup.cpp",
            "tests/tst_smoke.cpp",
            "tests/tst_storage.cpp",
        ]
        missing_app = [path for path in APP_TUS if path not in tus]
        repo_root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
        missing_files = [
            path
            for path in tus
            if not os.path.isfile(os.path.join(repo_root, path.replace("/", os.sep)))
        ]
        if pin_errors or tus != expected_union or missing_app or missing_files:
            failures.append(
                "default expected TU union\n  "
                + repr(tus)
                + " "
                + repr(pin_errors)
                + " missing_app="
                + repr(missing_app)
                + " missing_files="
                + repr(missing_files)
            )
        else:
            print("CONTROL expected-tu-union | " + repr(tus), flush=True)
            print(
                "CONTROL expected-tu-paths-exist | "
                + expected_dir
                + " | "
                + str(len(tus)),
                flush=True,
            )

        missing_db = os.path.join(directory, "missing.json")
        remember("missing-database", missing_db, ["FAIL missing compile database " + missing_db], True)
        invalid_db = os.path.join(directory, "invalid.json")
        with open(invalid_db, "w", encoding="utf-8") as handle:
            handle.write("{")
        remember(
            "invalid-json",
            invalid_db,
            ["FAIL compile database is not valid JSON " + invalid_db],
            True,
        )
        empty_db = write_db(directory, "empty", [])
        remember("empty-database", empty_db, ["FAIL empty compile database"], True)

        missing_pins = os.path.join(directory, "no-such-expected-dir")
        remember(
            "missing-expected-dir",
            missing_db,
            ["FAIL missing expected translation unit directory " + missing_pins],
            True,
            missing_pins,
        )
        empty_pin_dir = os.path.join(directory, "empty-expected-dir")
        os.makedirs(empty_pin_dir, exist_ok=True)
        remember(
            "empty-expected-dir",
            missing_db,
            ["FAIL no expected translation unit files in " + empty_pin_dir],
            True,
            empty_pin_dir,
        )
        file_as_dir = os.path.join(directory, "expected-dir-is-file")
        with open(file_as_dir, "w", encoding="utf-8") as handle:
            handle.write("not a directory\n")
        remember(
            "expected-dir-is-file",
            missing_db,
            ["FAIL expected translation unit directory is not a directory " + file_as_dir],
            True,
            file_as_dir,
        )
        empty_file_dir, empty_file_paths = write_expected_dir(
            os.path.join(directory, "empty-pin-file"),
            {"app.txt": ""},
        )
        remember(
            "empty-pin-file",
            missing_db,
            ["FAIL empty expected translation unit file " + empty_file_paths["app.txt"]],
            True,
            empty_file_dir,
        )
        comment_only_dir, comment_only_paths = write_expected_dir(
            os.path.join(directory, "comment-only-pin-file"),
            {"app.txt": "# no translation units\n"},
        )
        remember(
            "comment-only-pin-file",
            missing_db,
            ["FAIL empty expected translation unit file " + comment_only_paths["app.txt"]],
            True,
            comment_only_dir,
        )
        blank_pin_dir, blank_pin_paths = write_expected_dir(
            os.path.join(directory, "blank-pin-line"),
            {"app.txt": "src/app/main.cpp\n\nsrc/app/MainWindow.cpp\n"},
        )
        remember(
            "blank-pin-line",
            missing_db,
            ["FAIL blank expected translation unit line " + blank_pin_paths["app.txt"]],
            True,
            blank_pin_dir,
        )
        dup_across_dir, dup_across_paths = write_expected_dir(
            os.path.join(directory, "dup-across-pin-files"),
            {
                "a.txt": "src/app/main.cpp\n",
                "b.txt": "src/app/main.cpp\n",
            },
        )
        remember(
            "duplicate-tu-across-pin-files",
            missing_db,
            [
                "FAIL duplicate expected translation unit src/app/main.cpp in "
                + dup_across_paths["b.txt"]
            ],
            True,
            dup_across_dir,
        )
        dup_within_dir, dup_within_paths = write_expected_dir(
            os.path.join(directory, "dup-within-pin-file"),
            {"app.txt": "src/app/main.cpp\nsrc/app/main.cpp\n"},
        )
        remember(
            "duplicate-tu-within-pin-file",
            missing_db,
            [
                "FAIL duplicate expected translation unit src/app/main.cpp in "
                + dup_within_paths["app.txt"]
            ],
            True,
            dup_within_dir,
        )
        utf_dir = os.path.join(directory, "non-utf8-pin-file")
        os.makedirs(utf_dir, exist_ok=True)
        utf_path = os.path.join(utf_dir, "app.txt")
        with open(utf_path, "wb") as handle:
            handle.write(b"\xff\xfe src/app/main.cpp\n")
        remember(
            "non-utf8-pin-file",
            missing_db,
            ["FAIL expected translation unit file is not valid UTF-8 " + utf_path],
            True,
            utf_dir,
        )
        malformed_dir, malformed_paths = write_expected_dir(
            os.path.join(directory, "malformed-pin-line"),
            {"app.txt": "src/app/main.cpp extra\n"},
        )
        remember(
            "malformed-pin-line",
            missing_db,
            ["FAIL malformed expected translation unit line " + malformed_paths["app.txt"]],
            True,
            malformed_dir,
        )
        dot_pin_dir, dot_pin_paths = write_expected_dir(
            os.path.join(directory, "dot-pin-path"),
            {"app.txt": "./src/app/main.cpp\n"},
        )
        remember(
            "dot-pin-path",
            missing_db,
            ["FAIL malformed expected translation unit line " + dot_pin_paths["app.txt"]],
            True,
            dot_pin_dir,
        )
        slash_pin_dir, slash_pin_paths = write_expected_dir(
            os.path.join(directory, "double-slash-pin-path"),
            {"app.txt": "src//app/main.cpp\n"},
        )
        remember(
            "double-slash-pin-path",
            missing_db,
            ["FAIL malformed expected translation unit line " + slash_pin_paths["app.txt"]],
            True,
            slash_pin_dir,
        )

        for item in structural:
            name, path, expected, must_fail, expected_dir = unpack_case(item)
            code, actual, stderr = run_checker(
                path, workspace, expected_dir=pins_for(expected_dir)
            )
            if stderr or code == 0 or actual != expected:
                failures.append(name + "\n  " + repr(actual) + " code " + str(code) + " " + stderr)
            else:
                print("MUTANT " + name + " | " + path + " | " + actual[0], flush=True)

        if not clang_path():
            if require:
                print("FAIL clang++-18 not found", flush=True)
                return 1
            print("SKIP clang++-18 cc1 check", flush=True)
            if failures:
                for item in failures:
                    print("FAIL selftest " + item, flush=True)
                return 1
            print("SKIP sanitizer flag selftest", flush=True)
            return 0

        binary = directory
        fixtures = []
        app_only_dir, _ = write_expected_dir(
            os.path.join(directory, "app-only-pins"),
            {
                "app.txt": "src/app/MainWindow.cpp\nsrc/app/main.cpp\ntests/tst_smoke.cpp\n",
            },
        )
        for name, tokens, expected, must_fail in build_cases(workspace, binary):
            path = write_db(directory, name, database(workspace, binary, tokens))
            fixtures.append((name, path, expected, must_fail))

        extra = command_entry(workspace, TU, good_tokens(TU, workspace, binary) + ["@neg.rsp"])
        path = write_db(
            directory,
            "duplicate-at-file",
            database(workspace, binary, good_tokens(TU, workspace, binary), extra),
        )
        fixtures.append((
            "duplicate-at-file",
            path,
            framed([
                "FAIL " + TU + " contains token @neg.rsp",
                "FAIL " + TU + " cc1 contains token -w",
            ]),
            True,
        ))

        clean = good_tokens(TU, workspace, binary)
        dirty = clean + ["-fno-sanitize=address"]
        both = {
            "directory": workspace,
            "file": TU,
            "arguments": clean,
            "command": shlex.join(dirty),
        }
        path = write_db(
            directory,
            "command-dirtier-than-arguments",
            [
                command_entry(
                    workspace,
                    "src/app/MainWindow.cpp",
                    good_tokens("src/app/MainWindow.cpp", workspace, binary),
                ),
                both,
                command_entry(
                    workspace,
                    "tests/tst_smoke.cpp",
                    good_tokens("tests/tst_smoke.cpp", workspace, binary),
                ),
            ],
        )
        fixtures.append((
            "command-dirtier-than-arguments",
            path,
            framed([
                "FAIL " + TU + " contains token -fno-sanitize=address",
                "FAIL " + TU + " cc1 missing sanitizer address",
            ]),
            True,
        ))

        bad_arguments = {
            "directory": workspace,
            "file": TU,
            "arguments": {"not": "a list"},
            "command": shlex.join(good_tokens(TU, workspace, binary)),
        }
        path = write_db(
            directory,
            "arguments-do-not-parse",
            [
                command_entry(
                    workspace,
                    "src/app/MainWindow.cpp",
                    good_tokens("src/app/MainWindow.cpp", workspace, binary),
                ),
                bad_arguments,
                command_entry(
                    workspace,
                    "tests/tst_smoke.cpp",
                    good_tokens("tests/tst_smoke.cpp", workspace, binary),
                ),
            ],
        )
        fixtures.append((
            "arguments-do-not-parse",
            path,
            framed([
                "FAIL " + TU + " arguments do not parse",
                "FAIL " + TU + " cc1 arguments do not parse",
            ]),
            True,
        ))

        bad_command = {"directory": workspace, "file": TU, "command": "clang++-18 'unterminated"}
        path = write_db(
            directory,
            "command-does-not-parse",
            [
                command_entry(
                    workspace,
                    "src/app/MainWindow.cpp",
                    good_tokens("src/app/MainWindow.cpp", workspace, binary),
                ),
                bad_command,
                command_entry(
                    workspace,
                    "tests/tst_smoke.cpp",
                    good_tokens("tests/tst_smoke.cpp", workspace, binary),
                ),
            ],
        )
        fixtures.append((
            "command-does-not-parse",
            path,
            framed([
                "FAIL " + TU + " command does not parse",
                "FAIL " + TU + " cc1 command does not parse",
            ]),
            True,
        ))

        no_args = {"directory": workspace, "file": TU, "arguments": []}
        path = write_db(
            directory,
            "no-arguments",
            [
                command_entry(
                    workspace,
                    "src/app/MainWindow.cpp",
                    good_tokens("src/app/MainWindow.cpp", workspace, binary),
                ),
                no_args,
                command_entry(
                    workspace,
                    "tests/tst_smoke.cpp",
                    good_tokens("tests/tst_smoke.cpp", workspace, binary),
                ),
            ],
        )
        fixtures.append((
            "no-arguments",
            path,
            framed([
                "FAIL " + TU + " entry has no arguments",
                "FAIL " + TU + " cc1 entry has no arguments",
            ]),
            True,
        ))

        unexpected = database(workspace, binary, good_tokens(TU, workspace, binary))
        unexpected.append(command_entry(workspace, "src/extra.cpp", ["clang++-18", "-c", "src/extra.cpp"]))
        # src/extra.cpp must exist or clang -### on the good TUs is unaffected.
        # The unexpected TU is not scanned.
        path = write_db(directory, "unexpected-tu", unexpected)
        fixtures.append((
            "unexpected-tu",
            path,
            [
                "FAIL src/extra.cpp is not in the expected translation unit list",
                *_gate_rows("src/app/MainWindow.cpp", []),
                *_gate_rows("src/app/main.cpp", []),
                *_gate_rows("tests/tst_smoke.cpp", []),
            ],
            True,
        ))

        only_two = [
            command_entry(workspace, TU, good_tokens(TU, workspace, binary)),
            command_entry(
                workspace,
                "tests/tst_smoke.cpp",
                good_tokens("tests/tst_smoke.cpp", workspace, binary),
            ),
        ]
        path = write_db(directory, "missing-tu", only_two)
        fixtures.append((
            "missing-tu",
            path,
            [
                "FAIL src/app/MainWindow.cpp missing from compile database",
                *_gate_rows("src/app/main.cpp", []),
                *_gate_rows("tests/tst_smoke.cpp", []),
            ],
            True,
        ))

        nobody = [command_entry(workspace, "build/other.cpp", ["clang++-18", "-c", "build/other.cpp"])]
        path = write_db(directory, "no-tu", nobody)
        fixtures.append((
            "no-tu",
            path,
            [
                "FAIL no translation units matched",
                "FAIL src/app/MainWindow.cpp missing from compile database",
                "FAIL src/app/main.cpp missing from compile database",
                "FAIL tests/tst_smoke.cpp missing from compile database",
            ],
            True,
        ))

        gcc_case = gcc_install_case(workspace, binary)
        if gcc_case is not None:
            gcc_tokens, gcc_expected, gcc_fail = gcc_case
            path = write_db(directory, "gcc-install-dir", database(workspace, binary, gcc_tokens))
            fixtures.append(("gcc-install-dir", path, gcc_expected, gcc_fail))

        link_dir = os.path.join(directory, "link-extra")
        os.makedirs(link_dir, exist_ok=True)
        with open(os.path.join(link_dir, "CMakeCache.txt"), "w", encoding="utf-8") as handle:
            handle.write("# synthetic cmake cache for the link pin\n")
        link_db = write_db(
            link_dir,
            "compile_commands",
            database(workspace, link_dir, good_tokens(TU, workspace, link_dir)),
        )
        _write_link_tree(link_dir, QT, extra="-Wl,--as-needed")
        fixtures.append((
            "link-extra",
            link_db,
            [
                *_gate_rows("src/app/MainWindow.cpp", []),
                *_gate_rows("src/app/main.cpp", []),
                *_gate_rows("tests/tst_smoke.cpp", []),
                "PASS link cimplenote_window allowlist",
                "FAIL link CimpleNote contains token -Wl,--as-needed",
                "PASS link tst_smoke allowlist",
            ],
            True,
        ))

        core_archive = "../core/libcimplenote_core.a"
        link_core_pass_dir = os.path.join(directory, "link-core-pass")
        os.makedirs(link_core_pass_dir, exist_ok=True)
        with open(
            os.path.join(link_core_pass_dir, "CMakeCache.txt"), "w", encoding="utf-8"
        ) as handle:
            handle.write("# synthetic cmake cache for the module link pin\n")
        core_pass_pins, _ = write_expected_dir(
            os.path.join(directory, "link-core-pass-pins"),
            {
                "app.txt": "src/app/MainWindow.cpp\nsrc/app/main.cpp\ntests/tst_smoke.cpp\n",
                "core.txt": CORE_TU + "\n",
            },
        )
        core_pass_entries = database(
            workspace, link_core_pass_dir, good_tokens(TU, workspace, link_core_pass_dir)
        )
        core_pass_entries.append(
            command_entry(
                workspace,
                CORE_TU,
                core_tokens(workspace, link_core_pass_dir),
            )
        )
        core_pass_db = write_db(
            link_core_pass_dir, "compile_commands", core_pass_entries
        )
        _write_link_tree(
            link_core_pass_dir, QT, module_archives=(core_archive,)
        )
        fixtures.append((
            "link-core-module-pass",
            core_pass_db,
            [
                *_gate_rows("src/app/MainWindow.cpp", []),
                *_gate_rows("src/app/main.cpp", []),
                *_gate_rows(CORE_TU, []),
                *_gate_rows("tests/tst_smoke.cpp", []),
                "PASS link cimplenote_window allowlist",
                "PASS link CimpleNote allowlist",
                "PASS link tst_smoke allowlist",
            ],
            False,
            core_pass_pins,
        ))

        link_core_fail_dir = os.path.join(directory, "link-core-fail")
        os.makedirs(link_core_fail_dir, exist_ok=True)
        with open(
            os.path.join(link_core_fail_dir, "CMakeCache.txt"), "w", encoding="utf-8"
        ) as handle:
            handle.write("# synthetic cmake cache for the unexpected archive\n")
        core_fail_db = write_db(
            link_core_fail_dir,
            "compile_commands",
            database(
                workspace,
                link_core_fail_dir,
                good_tokens(TU, workspace, link_core_fail_dir),
            ),
        )
        _write_link_tree(
            link_core_fail_dir, QT, module_archives=(core_archive,)
        )
        fixtures.append((
            "link-core-module-unexpected",
            core_fail_db,
            [
                *_gate_rows("src/app/MainWindow.cpp", []),
                *_gate_rows("src/app/main.cpp", []),
                *_gate_rows("tests/tst_smoke.cpp", []),
                "PASS link cimplenote_window allowlist",
                "FAIL link CimpleNote contains token " + core_archive,
                "PASS link tst_smoke allowlist",
            ],
            True,
        ))

        union_dir, _ = write_expected_dir(
            os.path.join(directory, "split-pin-union"),
            {
                "app.txt": "src/app/MainWindow.cpp\nsrc/app/main.cpp\n",
                "tests.txt": "tests/tst_smoke.cpp\n",
            },
        )
        union_tus, union_errors = checker.load_expected_translation_units(union_dir)
        if union_errors or union_tus != [
            "src/app/MainWindow.cpp",
            "src/app/main.cpp",
            "tests/tst_smoke.cpp",
        ]:
            failures.append(
                "split-pin-union load\n  " + repr(union_tus) + " " + repr(union_errors)
            )
        else:
            print("CONTROL split-pin-union | " + repr(union_tus), flush=True)
        union_db = write_db(
            directory,
            "split-pin-union",
            database(workspace, binary, good_tokens(TU, workspace, binary)),
        )
        fixtures.append((
            "split-pin-union",
            union_db,
            framed([]),
            False,
            union_dir,
        ))

        module_pin_dir, _ = write_expected_dir(
            os.path.join(directory, "module-new-tus-pins"),
            {
                "app.txt": "src/app/MainWindow.cpp\nsrc/app/main.cpp\ntests/tst_smoke.cpp\n",
                "core.txt": CORE_TU + "\n",
                "markdown.txt": MD_TU + "\n",
            },
        )
        module_entries = database(
            workspace, binary, good_tokens(TU, workspace, binary)
        )
        module_entries.append(
            command_entry(workspace, CORE_TU, core_tokens(workspace, binary))
        )
        module_entries.append(
            command_entry(workspace, MD_TU, markdown_tokens(workspace, binary))
        )
        module_db = write_db(directory, "module-new-tus", module_entries)
        fixtures.append((
            "module-new-tus",
            module_db,
            [
                *_gate_rows("src/app/MainWindow.cpp", []),
                *_gate_rows("src/app/main.cpp", []),
                *_gate_rows(CORE_TU, []),
                *_gate_rows(MD_TU, []),
                *_gate_rows("tests/tst_smoke.cpp", []),
            ],
            False,
            module_pin_dir,
        ))

        core_pin_dir, _ = write_expected_dir(
            os.path.join(directory, "module-core-only-pins"),
            {"core.txt": CORE_TU + "\n"},
        )

        def core_fixture(name, tokens, fail_lines, must_fail=True):
            path = write_db(
                directory,
                name,
                [command_entry(workspace, CORE_TU, tokens)],
            )
            fixtures.append((
                name,
                path,
                _gate_rows(CORE_TU, fail_lines),
                must_fail,
                core_pin_dir,
            ))

        core_fixture(
            "module-bad-define",
            core_tokens(workspace, binary, extra=["-DFOO"]),
            ["FAIL " + CORE_TU + " contains token -DFOO"],
        )
        core_fixture(
            "module-bad-include",
            core_tokens(
                workspace, binary, extra=["-I/tmp/cimplenote-outside-include"]
            ),
            [
                "FAIL "
                + CORE_TU
                + " contains token -I/tmp/cimplenote-outside-include"
            ],
        )
        core_fixture(
            "module-missing-std",
            core_tokens(workspace, binary, drop="-std=c++20"),
            ["FAIL " + CORE_TU + " missing -std=c++20"],
        )
        core_fixture(
            "module-dropped-sanitize",
            core_tokens(workspace, binary, drop="-fsanitize=address,undefined"),
            [
                "FAIL " + CORE_TU + " missing -fsanitize=address,undefined",
                *["FAIL " + CORE_TU + " cc1 missing sanitizer " + name for name in CC1_NAMES],
            ],
        )
        core_fixture(
            "module-relative-include-escape",
            core_tokens(workspace, binary, extra=["-I../repo2/include"]),
            ["FAIL " + CORE_TU + " contains token -I../repo2/include"],
        )

        md_pin_dir, _ = write_expected_dir(
            os.path.join(directory, "module-md-only-pins"),
            {"markdown.txt": MD_TU + "\n"},
        )
        md_isystem_db = write_db(
            directory,
            "module-markdown-isystem",
            [
                command_entry(
                    workspace,
                    MD_TU,
                    markdown_tokens(
                        workspace, binary, extra=["-isystem", "/tmp/repo2/include"]
                    ),
                )
            ],
        )
        fixtures.append((
            "module-markdown-isystem",
            md_isystem_db,
            _gate_rows(
                MD_TU,
                ["FAIL " + MD_TU + " contains token /tmp/repo2/include"],
            ),
            True,
            md_pin_dir,
        ))
        md_qt_define_db = write_db(
            directory,
            "module-markdown-qt-define",
            [
                command_entry(
                    workspace,
                    MD_TU,
                    markdown_tokens(
                        workspace, binary, extra=["-DQT_WIDGETS_LIB"]
                    ),
                )
            ],
        )
        fixtures.append((
            "module-markdown-qt-define",
            md_qt_define_db,
            _gate_rows(
                MD_TU,
                ["FAIL " + MD_TU + " contains token -DQT_WIDGETS_LIB"],
            ),
            True,
            md_pin_dir,
        ))

        wrong_qt_dir, _ = write_expected_dir(
            os.path.join(directory, "module-wrong-qt-prefix-pins"),
            {
                "app.txt": "src/app/MainWindow.cpp\nsrc/app/main.cpp\ntests/tst_smoke.cpp\n",
                "core.txt": CORE_TU + "\n",
            },
        )
        wrong_qt_entries = database(
            workspace, binary, good_tokens(TU, workspace, binary)
        )
        wrong_qt_entries.append(
            command_entry(
                workspace,
                CORE_TU,
                core_tokens(
                    workspace,
                    binary,
                    extra=["-isystem", "/tmp/repo2/include/QtCore"],
                ),
            )
        )
        wrong_qt_db = write_db(directory, "module-wrong-qt-prefix", wrong_qt_entries)
        fixtures.append((
            "module-wrong-qt-prefix",
            wrong_qt_db,
            [
                *_gate_rows("src/app/MainWindow.cpp", []),
                *_gate_rows("src/app/main.cpp", []),
                *_gate_rows(
                    CORE_TU,
                    ["FAIL " + CORE_TU + " contains token /tmp/repo2/include/QtCore"],
                ),
                *_gate_rows("tests/tst_smoke.cpp", []),
            ],
            True,
            wrong_qt_dir,
        ))

        killed = 0
        mutants = []
        for item in fixtures:
            name, path, expected, must_fail, expected_dir = unpack_case(item)
            if expected_dir is None:
                expected_dir = app_only_dir
            code, actual, stderr = run_checker(
                path, workspace, expected_dir=pins_for(expected_dir)
            )
            if stderr or actual != expected or (must_fail and code == 0) or ((not must_fail) and code != 0):
                failures.append(name + "\n  expected " + repr(expected) + "\n  actual   " + repr(actual) + " code " + str(code) + " " + stderr)
                continue
            if must_fail:
                killed += 1
                mutants.append((name, path, expected))
                shown = next((line for line in actual if line.startswith("FAIL")), actual[0] if actual else "")
                print("MUTANT " + name + " | " + TU + " | " + shown, flush=True)
            else:
                print("CONTROL " + name + " | " + " || ".join(actual), flush=True)
        mutant_total = sum(1 for item in fixtures if item[3])
        print("FIXTURES killed " + str(killed) + "/" + str(mutant_total), flush=True)
        if killed != mutant_total:
            failures.append("fixture kill count " + str(killed) + "/" + str(mutant_total))

        drop_killed = 0
        for check_name in checker.CHECK_NAMES:
            env = os.environ.copy()
            env["CIMPLENOTE_MUTATION"] = "1"
            env["CIMPLENOTE_DISABLE_CHECKS"] = check_name
            noticed = False
            still = 0
            for item in fixtures:
                name, path, expected, must_fail, expected_dir = unpack_case(item)
                if expected_dir is None:
                    expected_dir = app_only_dir
                code, actual, stderr = run_checker(
                    path, workspace, env, expected_dir=pins_for(expected_dir)
                )
                if must_fail and code != 0:
                    still += 1
                if actual != expected or stderr or (must_fail and code == 0) or ((not must_fail) and code != 0):
                    noticed = True
            if noticed:
                drop_killed += 1
                print(
                    "DROP " + check_name + " KILLED still_failing " + str(still) + "/" + str(mutant_total),
                    flush=True,
                )
            else:
                print(
                    "DROP " + check_name + " SURVIVED still_failing " + str(still) + "/" + str(mutant_total),
                    flush=True,
                )
                failures.append("check-drop survived " + check_name)
        print(
            "CHECK-DROPS killed " + str(drop_killed) + "/" + str(len(checker.CHECK_NAMES)),
            flush=True,
        )

    if args.compile_commands:
        code, actual, stderr = run_checker(args.compile_commands, args.workspace)
        real_tus, real_pin_errors = checker.load_expected_translation_units(
            checker.default_expected_dir()
        )
        expected = []
        if real_pin_errors:
            expected = list(real_pin_errors)
        else:
            for path in real_tus:
                expected.extend(_gate_rows(path, []))
            expected.extend(
                [
                    "PASS link cimplenote_window allowlist",
                    "PASS link CimpleNote allowlist",
                    "PASS link tst_smoke allowlist",
                ]
            )
        if code != 0 or actual != expected or stderr:
            failures.append("real compile database\n  " + repr(actual) + " code " + str(code) + " " + stderr)
        else:
            print("CONTROL real | " + args.compile_commands + " | " + " || ".join(actual), flush=True)
            print_real_cc1(args.compile_commands, failures)

    if failures:
        for item in failures:
            print("FAIL selftest " + item, flush=True)
        return 1
    print("PASS sanitizer flag selftest", flush=True)
    return 0


def print_real_cc1(db_path, failures):
    with open(db_path, encoding="utf-8") as handle:
        commands = json.load(handle)
    argv = None
    directory = os.getcwd()
    for entry in commands:
        raw = entry.get("file", "")
        if raw.replace("\\", "/").endswith("src/app/main.cpp"):
            directory = entry.get("directory") or directory
            if "arguments" in entry and isinstance(entry["arguments"], list):
                argv = entry["arguments"]
            else:
                argv = shlex.split(entry["command"])
            break
    if not argv:
        failures.append("real cc1 main.cpp missing from database")
        return
    proc = subprocess.run(
        [clang_path(), "-###", *argv[1:]],
        cwd=directory,
        check=False,
        capture_output=True,
        text=True,
    )
    text = proc.stdout + "\n" + proc.stderr
    cc1 = ""
    for line in text.splitlines():
        if '"-cc1"' in line:
            cc1 = line
            print("clang -### " + line, flush=True)
            break
    if not cc1:
        failures.append("real cc1 line missing")
        return
    tokens = shlex.split(cc1)
    sanitize = [token for token in tokens if token.startswith("-fsanitize=")]
    frame = [token for token in tokens if token.startswith("-mframe-pointer=")]
    recover = [token for token in tokens if token.startswith("-fsanitize-recover=")]
    trap = [token for token in tokens if token.startswith("-fsanitize-trap=")]
    print("clang -### frame " + " ".join(frame), flush=True)
    print("clang -### sanitize " + " ".join(sanitize), flush=True)
    if recover or trap or "-mframe-pointer=all" not in tokens:
        failures.append("real cc1 frame/recover/trap " + " ".join(frame + recover + trap))
        return
    if not sanitize or "vptr" in sanitize[0].split("=", 1)[1].split(","):
        failures.append("real cc1 sanitize list " + " ".join(sanitize))
        return
    print("PASS clang -### cc1 sanitizer state", flush=True)


if __name__ == "__main__":
    sys.exit(main())
