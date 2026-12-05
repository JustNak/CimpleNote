#!/usr/bin/env python3
"""One mutant compile database per sanitizer-flag case.

Each mutant must fail, and the failure line must name that case's token and
translation unit. A run that exits 0, or that matches any other line, fails
this selftest. The synthetic good database must pass. When --compile-commands
is set, that real CMake database must pass too.

When clang++-18 is on PATH, its -### output for the real flags must show the
cc1 state this model is locked to. CIMPLENOTE_REQUIRE_CLANG=1 makes a missing
compiler a failure.
"""

import argparse
import json
import os
import shlex
import subprocess
import sys
import tempfile

CHECKER = os.path.join(os.path.dirname(os.path.abspath(__file__)), "check_sanitizer_flags.py")

TU = "src/app/main.cpp"

# cc1 line from clang++-18 -### for the kit flags, with vptr removed and
# nothing recoverable. address is not in the default recover list.
CC1_SANITIZE = (
    "-fsanitize=address,alignment,array-bounds,bool,builtin,enum,"
    "float-cast-overflow,function,integer-divide-by-zero,nonnull-attribute,"
    "null,pointer-overflow,return,returns-nonnull-attribute,shift-base,"
    "shift-exponent,signed-integer-overflow,unreachable,vla-bound"
)


def good_tokens():
    return [
        "clang++-18",
        "-fsanitize=address,undefined",
        "-fno-sanitize-recover=all",
        "-fno-omit-frame-pointer",
        "-fno-sanitize=vptr",
        "-Wall",
        "-Wextra",
        "-Wpedantic",
        "-Wconversion",
        "-Wshadow",
        "-Werror",
        "-c",
        "file.cpp",
    ]


def command_entry(workspace, tu, tokens):
    return {
        "directory": workspace,
        "file": tu,
        "command": shlex.join(tokens),
    }


def database(workspace, main_tokens, extra_main=None):
    entries = [command_entry(workspace, "src/app/MainWindow.cpp", good_tokens())]
    entries.append(command_entry(workspace, TU, main_tokens))
    if extra_main is not None:
        entries.append(extra_main)
    entries.append(command_entry(workspace, "tests/tst_smoke.cpp", good_tokens()))
    return entries


def run_checker(db_path, workspace):
    proc = subprocess.run(
        [sys.executable, CHECKER, db_path, "--workspace", workspace],
        check=False,
        capture_output=True,
        text=True,
    )
    return proc.returncode, proc.stdout.splitlines(), proc.stderr


def write_db(directory, name, entries):
    path = os.path.join(directory, name + ".json")
    with open(path, "w", encoding="utf-8") as handle:
        json.dump(entries, handle)
    return path


def expect_case(failures, name, db_path, workspace, expected, token, tu):
    code, actual, stderr = run_checker(db_path, workspace)
    if stderr:
        failures.append(name + " wrote to stderr: " + stderr)
    if code == 0:
        failures.append(name + " exited 0")
    if actual != expected:
        failures.append(name + " lines\n  expected " + repr(expected) + "\n  actual   " + repr(actual))
        return
    if token is not None:
        line = "FAIL " + tu + " contains token " + token
        if line not in actual:
            failures.append(name + " did not name the token")
            return
        print("MUTANT " + token + " | " + tu + " | " + line, flush=True)
    else:
        print("MUTANT " + name + " | " + tu + " | " + " || ".join(actual), flush=True)


def token_case(workspace, directory, failures, name, token, mutate):
    tokens = mutate(good_tokens())
    path = write_db(directory, name, database(workspace, tokens))
    expected = [
        "PASS src/app/MainWindow.cpp",
        "FAIL " + TU + " contains token " + token,
        "PASS tests/tst_smoke.cpp",
    ]
    expect_case(failures, name, path, workspace, expected, token, TU)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--compile-commands", default="")
    parser.add_argument("--workspace", default=os.environ.get("GITHUB_WORKSPACE", os.getcwd()))
    args = parser.parse_args()
    failures = []

    with tempfile.TemporaryDirectory(prefix="cimplenote-flag-mutants-") as directory:
        workspace = directory
        appends = [
            ("omit-frame-pointer", "-fomit-frame-pointer"),
            ("sanitize-vptr", "-fsanitize=vptr"),
            ("sanitize-undefined", "-fsanitize=undefined"),
            ("sanitize-address-undefined-again", "-fsanitize=address,undefined"),
            ("at-file", "@neg.rsp"),
            ("dash-w-after", "-w"),
            ("xclang-joined", "-Xclang=-fno-sanitize=address"),
            ("xclang-separate", "-Xclang"),
            ("no-sanitize-address", "-fno-sanitize=address"),
            ("no-sanitize-undefined", "-fno-sanitize=undefined"),
            ("no-sanitize-all", "-fno-sanitize=all"),
            ("sanitize-recover-undefined", "-fsanitize-recover=undefined"),
            ("Wno-everything", "-Wno-everything"),
            ("Wno-conversion", "-Wno-conversion"),
            ("Wno-shadow", "-Wno-shadow"),
            ("Wno-pedantic", "-Wno-pedantic"),
            ("Wno-extra", "-Wno-extra"),
            ("Wno-all", "-Wno-all"),
            ("Wno-error", "-Wno-error"),
            ("Wno-error-equals", "-Wno-error=conversion"),
            ("sanitize-trap", "-fsanitize-trap=undefined"),
        ]
        for name, token in appends:
            token_case(
                workspace,
                directory,
                failures,
                name,
                token,
                lambda tokens, token=token: tokens + [token],
            )

        token_case(
            workspace,
            directory,
            failures,
            "dash-w-before",
            "-w",
            lambda tokens: ["-w"] + tokens,
        )

        def before_wall(tokens, flag):
            rewritten = []
            for token in tokens:
                if token == "-Wall":
                    rewritten.append(flag)
                rewritten.append(token)
            return rewritten

        # -Wno-error* fails in front of -Wall. deprecated-declarations is
        # rejected by design: the rule is every -Wno-error* token.
        token_case(
            workspace,
            directory,
            failures,
            "wno-error-unused-before-wall",
            "-Wno-error=unused-variable",
            lambda tokens: before_wall(tokens, "-Wno-error=unused-variable"),
        )
        token_case(
            workspace,
            directory,
            failures,
            "wno-error-deprecated-before-wall",
            "-Wno-error=deprecated-declarations",
            lambda tokens: before_wall(tokens, "-Wno-error=deprecated-declarations"),
        )
        # CMAKE_CXX_FLAGS is emitted after the compiler and before -Wall.
        token_case(
            workspace,
            directory,
            failures,
            "cmake-cxx-flags-w",
            "-w",
            lambda tokens: [tokens[0], "-w", *tokens[1:]],
        )

        # The second entry is the good command plus @neg.rsp and nothing else.
        extra = command_entry(workspace, TU, good_tokens() + ["@neg.rsp"])
        path = write_db(directory, "duplicate-at-file", database(workspace, good_tokens(), extra))
        expect_case(
            failures,
            "duplicate-at-file",
            path,
            workspace,
            [
                "PASS src/app/MainWindow.cpp",
                "FAIL " + TU + " contains token @neg.rsp",
                "PASS tests/tst_smoke.cpp",
            ],
            "@neg.rsp",
            TU,
        )

        dirty = good_tokens() + ["-fno-sanitize=address"]
        clean = good_tokens()
        both = {
            "directory": workspace,
            "file": TU,
            "arguments": clean,
            "command": shlex.join(dirty),
        }
        entries = [
            command_entry(workspace, "src/app/MainWindow.cpp", good_tokens()),
            both,
            command_entry(workspace, "tests/tst_smoke.cpp", good_tokens()),
        ]
        path = write_db(directory, "command-dirtier-than-arguments", entries)
        expect_case(
            failures,
            "command-dirtier-than-arguments",
            path,
            workspace,
            [
                "PASS src/app/MainWindow.cpp",
                "FAIL " + TU + " contains token -fno-sanitize=address",
                "PASS tests/tst_smoke.cpp",
            ],
            "-fno-sanitize=address",
            TU,
        )

        bad_arguments = {
            "directory": workspace,
            "file": TU,
            "arguments": {"not": "a list"},
            "command": shlex.join(good_tokens()),
        }
        entries = [
            command_entry(workspace, "src/app/MainWindow.cpp", good_tokens()),
            bad_arguments,
            command_entry(workspace, "tests/tst_smoke.cpp", good_tokens()),
        ]
        path = write_db(directory, "arguments-do-not-parse", entries)
        expect_case(
            failures,
            "arguments-do-not-parse",
            path,
            workspace,
            [
                "PASS src/app/MainWindow.cpp",
                "FAIL " + TU + " arguments do not parse",
                "PASS tests/tst_smoke.cpp",
            ],
            None,
            TU,
        )

        bad_command = {
            "directory": workspace,
            "file": TU,
            "command": "clang++-18 'unterminated",
        }
        entries = [
            command_entry(workspace, "src/app/MainWindow.cpp", good_tokens()),
            bad_command,
            command_entry(workspace, "tests/tst_smoke.cpp", good_tokens()),
        ]
        path = write_db(directory, "command-does-not-parse", entries)
        expect_case(
            failures,
            "command-does-not-parse",
            path,
            workspace,
            [
                "PASS src/app/MainWindow.cpp",
                "FAIL " + TU + " command does not parse",
                "PASS tests/tst_smoke.cpp",
            ],
            None,
            TU,
        )

        missing_flag = [token for token in good_tokens() if token != "-Werror"]
        path = write_db(directory, "missing-werror", database(workspace, missing_flag))
        expect_case(
            failures,
            "missing-werror",
            path,
            workspace,
            [
                "PASS src/app/MainWindow.cpp",
                "FAIL " + TU + " missing -Werror",
                "PASS tests/tst_smoke.cpp",
            ],
            None,
            TU,
        )

        no_recover_off = [token for token in good_tokens() if token != "-fno-sanitize-recover=all"]
        path = write_db(directory, "missing-no-recover", database(workspace, no_recover_off))
        expect_case(
            failures,
            "missing-no-recover",
            path,
            workspace,
            [
                "PASS src/app/MainWindow.cpp",
                "FAIL " + TU + " contains token -fsanitize=address,undefined",
                "FAIL " + TU + " missing -fno-sanitize-recover=all",
                "PASS tests/tst_smoke.cpp",
            ],
            "-fsanitize=address,undefined",
            TU,
        )

        path = write_db(directory, "synthetic-good", database(workspace, good_tokens()))
        code, actual, stderr = run_checker(path, workspace)
        expected = [
            "PASS src/app/MainWindow.cpp",
            "PASS src/app/main.cpp",
            "PASS tests/tst_smoke.cpp",
        ]
        if code != 0 or actual != expected or stderr:
            failures.append("synthetic control\n  " + repr(actual) + " code " + str(code) + " " + stderr)
        else:
            print("CONTROL synthetic | " + " || ".join(actual), flush=True)

        missing_db = os.path.join(directory, "missing.json")
        code, actual, stderr = run_checker(missing_db, workspace)
        expected = ["FAIL missing compile database " + missing_db]
        if code == 0 or actual != expected or stderr:
            failures.append("missing database\n  " + repr(actual))
        else:
            print("MUTANT missing-database | " + missing_db + " | " + actual[0], flush=True)

        invalid_db = os.path.join(directory, "invalid.json")
        with open(invalid_db, "w", encoding="utf-8") as handle:
            handle.write("{")
        code, actual, stderr = run_checker(invalid_db, workspace)
        expected = ["FAIL compile database is not valid JSON " + invalid_db]
        if code == 0 or actual != expected or stderr:
            failures.append("invalid json\n  " + repr(actual))
        else:
            print("MUTANT invalid-json | " + invalid_db + " | " + actual[0], flush=True)

        empty_db = write_db(directory, "empty", [])
        code, actual, stderr = run_checker(empty_db, workspace)
        if code == 0 or actual != ["FAIL empty compile database"] or stderr:
            failures.append("empty database\n  " + repr(actual))
        else:
            print("MUTANT empty-database | " + empty_db + " | " + actual[0], flush=True)

        unexpected = database(workspace, good_tokens())
        unexpected.append(command_entry(workspace, "src/extra.cpp", good_tokens()))
        path = write_db(directory, "unexpected-tu", unexpected)
        code, actual, stderr = run_checker(path, workspace)
        expected = [
            "FAIL src/extra.cpp is not in the expected translation unit list",
            "PASS src/app/MainWindow.cpp",
            "PASS src/app/main.cpp",
            "PASS tests/tst_smoke.cpp",
        ]
        if code == 0 or actual != expected or stderr:
            failures.append("unexpected tu\n  " + repr(actual))
        else:
            print("MUTANT unexpected-tu | src/extra.cpp | " + actual[0], flush=True)

        only_two = [
            command_entry(workspace, TU, good_tokens()),
            command_entry(workspace, "tests/tst_smoke.cpp", good_tokens()),
        ]
        path = write_db(directory, "missing-tu", only_two)
        code, actual, stderr = run_checker(path, workspace)
        expected = [
            "FAIL src/app/MainWindow.cpp missing from compile database",
            "PASS src/app/main.cpp",
            "PASS tests/tst_smoke.cpp",
        ]
        if code == 0 or actual != expected or stderr:
            failures.append("missing tu\n  " + repr(actual))
        else:
            print("MUTANT missing-tu | src/app/MainWindow.cpp | " + actual[0], flush=True)

        nobody = [command_entry(workspace, "build/other.cpp", good_tokens())]
        path = write_db(directory, "no-tu", nobody)
        code, actual, stderr = run_checker(path, workspace)
        expected = [
            "FAIL no translation units matched",
            "FAIL src/app/MainWindow.cpp missing from compile database",
            "FAIL src/app/main.cpp missing from compile database",
            "FAIL tests/tst_smoke.cpp missing from compile database",
        ]
        if code == 0 or actual != expected or stderr:
            failures.append("no tu\n  " + repr(actual))
        else:
            print("MUTANT no-tu | " + path + " | " + actual[0], flush=True)

    if args.compile_commands:
        code, actual, stderr = run_checker(args.compile_commands, args.workspace)
        expected = [
            "PASS src/app/MainWindow.cpp",
            "PASS src/app/main.cpp",
            "PASS tests/tst_smoke.cpp",
        ]
        if code != 0 or actual != expected or stderr:
            failures.append(
                "real compile database\n  "
                + repr(actual)
                + " code "
                + str(code)
                + " "
                + stderr
            )
        else:
            print("CONTROL real | " + args.compile_commands + " | " + " || ".join(actual), flush=True)

    clang = "clang++-18"
    require = os.environ.get("CIMPLENOTE_REQUIRE_CLANG", "") == "1"
    if require or shutil_which(clang):
        if not shutil_which(clang):
            failures.append("clang++-18 not found")
        else:
            proc = subprocess.run(
                [
                    clang,
                    "-###",
                    "-fsanitize=address,undefined",
                    "-fno-sanitize-recover=all",
                    "-fno-omit-frame-pointer",
                    "-fno-sanitize=vptr",
                    "-x",
                    "c++",
                    "-c",
                    "/dev/null",
                    "-o",
                    "/dev/null",
                ],
                check=False,
                capture_output=True,
                text=True,
            )
            text = proc.stdout + "\n" + proc.stderr
            print("clang -### exit " + str(proc.returncode), flush=True)
            for line in text.splitlines():
                if "cc1" in line or "-fsanitize=" in line or "frame-pointer" in line:
                    print("clang -### " + line, flush=True)
            if CC1_SANITIZE not in text:
                failures.append("clang -### missing " + CC1_SANITIZE)
            if "-mframe-pointer=all" not in text:
                failures.append("clang -### missing -mframe-pointer=all")
            if "-fsanitize-recover=" in text or ",vptr" in text:
                failures.append("clang -### still has recover or vptr")
            if not failures or (CC1_SANITIZE in text and "-mframe-pointer=all" in text and ",vptr" not in text):
                if CC1_SANITIZE in text and "-mframe-pointer=all" in text and ",vptr" not in text and "-fsanitize-recover=" not in text:
                    print("PASS clang -### cc1 sanitizer state", flush=True)

    if failures:
        for item in failures:
            print("FAIL selftest " + item, flush=True)
        return 1
    print("PASS sanitizer flag selftest", flush=True)
    return 0


def shutil_which(name):
    path = os.environ.get("PATH", "")
    for directory in path.split(os.pathsep):
        candidate = os.path.join(directory, name)
        if os.path.isfile(candidate) and os.access(candidate, os.X_OK):
            return candidate
    return ""


if __name__ == "__main__":
    sys.exit(main())
