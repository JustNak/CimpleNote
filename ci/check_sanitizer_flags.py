#!/usr/bin/env python3
"""Per-translation-unit sanitizer flag check.

The driver argv is parsed with option-value pairing. The argument after
``-o``, ``-MT``, ``-MF``, ``-MQ``, ``-I``, ``-isystem``, ``-iquote``, ``-D``,
or ``-x`` is not a flag, so ``-MT -Werror`` does not count as ``-Werror``.

A flag token must be on the allowlist:

- the compiler (argv[0], when it does not start with ``-`` or ``@``)
- ``-c`` and ``-o``
- ``-I``, ``-isystem``, ``-iquote``, and ``-D`` forms
- ``-std=``
- ``-g`` and ``-O``
- ``-fPIC`` and ``-fPIE``
- ``-fdiagnostics-color*``
- ``-MD``, ``-MMD``, ``-MT``, ``-MF``, and ``-MQ``
- the required flags, each sanitizer flag at most once
- the translation unit's source file
- ``--gcc-install-dir=``

``--gcc-install-dir=`` is the one extra spelling in the linux-sanitizers
compile database. That database is Clang 18, Debug, Unix Makefiles, with
``CXXFLAGS=--gcc-install-dir=...``. Every other token there was already on
the list above (``-D``, ``-I``, ``-isystem``, ``-g``, ``-std=c++20``,
``-fPIC``, ``-o``, ``-c``, and the required flags).

Anything else fails closed and names that token and the translation unit.
That includes ``--*``, ``-W*`` other than the required warnings, ``-Wp,*``,
``-Wl,*``, ``-X*``, ``-mllvm``, ``-include``, ``--config*``, ``@*``, ``-w``,
and any ``-fsanitize*`` or ``-fno-sanitize*`` that is not one of the required
flags. There is no left-to-right recover model and no sanitizer-group
expansion.

``-Wno-error=deprecated-declarations`` is rejected on purpose. It is a
``-Wno-error*`` token, and every such token is rejected, in any position.

When ``clang++-18`` is on ``PATH``, each translation unit's exact argv is
run as ``clang++-18 -###`` and the cc1 line must contain all of:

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
import json
import os
import shlex
import shutil
import subprocess
import sys

EXPECTED = [
    "src/app/MainWindow.cpp",
    "src/app/main.cpp",
    "tests/tst_smoke.cpp",
]

# Sanitizer spellings may appear once. A second copy is an extra flag.
SANITIZE_ONCE = (
    "-fsanitize=address,undefined",
    "-fno-sanitize-recover=all",
    "-fno-sanitize=vptr",
)

REPEATABLE = (
    "-fno-omit-frame-pointer",
    "-Wall",
    "-Wextra",
    "-Wpedantic",
    "-Wconversion",
    "-Wshadow",
    "-Werror",
)

REQUIRED = SANITIZE_ONCE + REPEATABLE

# cc1 -fsanitize= list from clang++-18 -### for the required driver flags
# at -O0, with vptr removed. This is the set the cc1 line must contain.
# It is not a driver-side group expander.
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

# These options take the next argv element as a value. The value is not a flag.
TAKES_VALUE = {
    "-o",
    "-I",
    "-isystem",
    "-iquote",
    "-D",
    "-x",
    "-MT",
    "-MF",
    "-MQ",
    "-include",
    "-imacros",
    "-mllvm",
    "-Xclang",
    "-Xassembler",
    "-Xlinker",
    "-Xpreprocessor",
    "--config",
}

SOURCE_SUFFIXES = (".c", ".cc", ".cpp", ".cxx", ".C")

CHECK_NAMES = (
    "allow",
    "pair",
    "required",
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


def allowed_flag(token, sanitize_seen):
    if token in ("-c", "-MD", "-MMD", "-fPIC", "-fPIE", "-g", "-g0", "-g1", "-g2", "-g3"):
        return True
    if token in ("-o", "-I", "-isystem", "-iquote", "-D", "-x", "-MT", "-MF", "-MQ"):
        return True
    if token in REPEATABLE:
        return True
    if token in SANITIZE_ONCE:
        sanitize_seen[token] = sanitize_seen.get(token, 0) + 1
        return sanitize_seen[token] == 1
    if token.startswith("--gcc-install-dir="):
        return True
    if token.startswith("-std="):
        return True
    if token.startswith("-fdiagnostics-color"):
        return True
    if len(token) >= 2 and token[1] == "O":
        return True
    if token.startswith("-isystem") or token.startswith("-iquote"):
        return True
    # -include starts with -I. It is not an include path.
    if token.startswith("-I") and not token.startswith("-include") and not token.startswith("-imacros"):
        return True
    if token.startswith("-D"):
        return True
    return False


def is_source(token, relative, absolute):
    if token == relative or token == absolute:
        return True
    norm = os.path.normpath(token)
    if norm == os.path.normpath(absolute) or norm == os.path.normpath(relative):
        return True
    return False


def iter_driver(argv, pair):
    """Yield (token, kind) where kind is compiler, flag, or positional.

    When pairing is on, the value after an option in TAKES_VALUE is omitted.
    """
    if not argv:
        return
    yield argv[0], "compiler"
    index = 1
    while index < len(argv):
        token = argv[index]
        if pair and token in TAKES_VALUE:
            yield token, "flag"
            index += 2 if index + 1 < len(argv) else 1
            continue
        if token.startswith("-") or token.startswith("@") or token.startswith("--"):
            yield token, "flag"
        else:
            yield token, "positional"
        index += 1


def driver_failures(argv, relative, absolute):
    lines = []
    present = set()
    sanitize_seen = {}
    pair = check_on("pair")
    allow = check_on("allow")
    for token, kind in iter_driver(argv, pair):
        if kind == "compiler":
            if allow and (token.startswith("-") or token.startswith("@") or token == ""):
                lines.append("FAIL " + relative + " contains token " + token)
            continue
        if kind == "positional":
            if is_source(token, relative, absolute):
                present.add("source")
                continue
            if allow:
                lines.append("FAIL " + relative + " contains token " + token)
            continue
        if token in REQUIRED:
            present.add(token)
        if allow and not allowed_flag(token, sanitize_seen):
            lines.append("FAIL " + relative + " contains token " + token)
    if allow and "source" not in present:
        lines.append("FAIL " + relative + " missing source file")
    if check_on("required"):
        missing = [flag for flag in REQUIRED if flag not in present]
        if missing:
            lines.append("FAIL " + relative + " missing " + ", ".join(missing))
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
    """Return (failure lines without the TU prefix's body, cc1 tokens).

    failure entries are complete 'FAIL ...' lines when clang cannot be read.
    """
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
    """Report the first token that differs when both sides exist.

    Both sides are still scanned. This names a difference the allowlist
    would otherwise miss, such as an extra allowed token on one side only.
    """
    if not check_on("allow"):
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
    if "arguments" in entry:
        raw = entry.get("arguments")
        if isinstance(raw, list) and all(isinstance(item, str) for item in raw):
            arguments = list(raw)
        else:
            errors.append("arguments")
    if "command" in entry:
        raw = entry.get("command")
        if isinstance(raw, str):
            try:
                command = shlex.split(raw)
            except ValueError:
                errors.append("command")
        else:
            errors.append("command")
    if arguments is None and command is None and not errors:
        errors.append("command")
    return arguments, command, errors


def entry_failures(entry, relative, absolute):
    lines = []
    arguments, command, errors = parse_side(entry)
    if not check_on("parse"):
        errors = []
        if arguments is None and command is None:
            return lines
    if "arguments" in errors:
        lines.append("FAIL " + relative + " arguments do not parse")
    if "command" in errors:
        lines.append("FAIL " + relative + " command does not parse")
    if errors:
        return lines

    lists = []
    if arguments is not None and command is not None:
        if arguments != command:
            for line in mismatch_lines(arguments, command, relative):
                if line not in lines:
                    lines.append(line)
        lists = [arguments, command]
    elif arguments is not None:
        lists = [arguments]
    else:
        lists = [command]

    directory = entry.get("directory") or os.getcwd()
    if not isinstance(directory, str) or directory == "":
        directory = os.getcwd()
    for tokens in lists:
        for line in driver_failures(tokens, relative, absolute):
            if line not in lines:
                lines.append(line)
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
            if line not in lines:
                lines.append(line)
        if cc1_tokens is not None:
            for line in cc1_failures(cc1_tokens, relative):
                if line not in lines:
                    lines.append(line)
    return lines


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


def check(db_path, workspace):
    workspace = os.path.abspath(workspace)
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

    by_file = {path: [] for path in EXPECTED}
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
    for path in EXPECTED:
        entries = by_file[path]
        if not entries:
            print("FAIL " + path + " missing from compile database", flush=True)
            failed = True
            continue
        absolute = absolutes.get(path, os.path.join(workspace, path))
        lines = []
        for entry in entries:
            for line in entry_failures(entry, path, absolute):
                if line not in lines:
                    lines.append(line)
        if lines:
            for line in lines:
                print(line, flush=True)
            failed = True
        else:
            print("PASS " + path, flush=True)
    return 1 if failed else 0


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("db_path")
    parser.add_argument("--workspace", default=os.environ.get("GITHUB_WORKSPACE", os.getcwd()))
    args = parser.parse_args()
    return check(args.db_path, args.workspace)


if __name__ == "__main__":
    sys.exit(main())
