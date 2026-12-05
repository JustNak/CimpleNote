#!/usr/bin/env python3
"""Per-translation-unit sanitizer flag check.

Fails when a required flag is missing, when a later argv token negates a
required flag, when the compile database is missing, empty, or not JSON, or
when a src/ or tests/ translation unit is absent from the expected allowlist.

A token negates a required flag only when it appears after the last copy of
that flag. The failure line names the offending token.
"""

import argparse
import json
import os
import shlex
import sys

EXPECTED = [
    "src/app/MainWindow.cpp",
    "src/app/main.cpp",
    "tests/tst_smoke.cpp",
]

REQUIRED = [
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
]

SOURCE_SUFFIXES = (".c", ".cc", ".cpp", ".cxx", ".C")


def argv_of(entry):
    arguments = entry.get("arguments")
    if isinstance(arguments, list):
        return [str(item) for item in arguments]
    command = entry.get("command")
    if isinstance(command, str) and command:
        return shlex.split(command)
    return []


def relative_path(entry, workspace):
    raw = entry.get("file")
    if not isinstance(raw, str) or raw == "":
        return None
    directory = entry.get("directory", workspace)
    if not isinstance(directory, str) or directory == "":
        directory = workspace
    absolute = raw if os.path.isabs(raw) else os.path.join(directory, raw)
    return os.path.relpath(os.path.abspath(absolute), workspace).replace(os.sep, "/")


def is_project_translation_unit(relative):
    if not (relative.startswith("src/") or relative.startswith("tests/")):
        return False
    return relative.endswith(SOURCE_SUFFIXES)


WARNING_NAMES = {
    "-Wall": "all",
    "-Wextra": "extra",
    "-Wpedantic": "pedantic",
    "-Wconversion": "conversion",
    "-Wshadow": "shadow",
    "-Werror": "error",
}


def last_index(tokens, flag):
    found = None
    for index, token in enumerate(tokens):
        if token == flag:
            found = index
    return found


def token_negates(flag, token):
    """True when token undoes flag. Equality, not a substring of a longer flag."""
    if flag == "-fsanitize=address,undefined":
        if not token.startswith("-fno-sanitize="):
            return False
        names = token.split("=", 1)[1].split(",")
        return "address" in names or "undefined" in names or "all" in names
    if flag == "-fno-sanitize-recover=all":
        return token.startswith("-fsanitize-recover=")
    warning = WARNING_NAMES.get(flag)
    if warning is None:
        return False
    if token in ("-w", "-Wno-everything"):
        return True
    if warning == "error":
        return token == "-Wno-error" or token.startswith("-Wno-error=")
    return token == "-Wno-" + warning


def negation_tokens(tokens):
    """Offending tokens that sit after the last copy of a flag they negate."""
    found = []
    for index, token in enumerate(tokens):
        for flag in REQUIRED:
            last = last_index(tokens, flag)
            if last is None or index <= last:
                continue
            if token_negates(flag, token) and token not in found:
                found.append(token)
                break
    return found


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("db_path")
    parser.add_argument("--workspace", default=os.environ.get("GITHUB_WORKSPACE", os.getcwd()))
    args = parser.parse_args()
    workspace = os.path.abspath(args.workspace)
    db_path = args.db_path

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

    expected = list(EXPECTED)
    by_file = {path: [] for path in expected}
    matched = 0
    unexpected = []
    seen_unexpected = set()
    for entry in commands:
        if not isinstance(entry, dict):
            continue
        relative = relative_path(entry, workspace)
        if relative is None:
            continue
        if relative in by_file:
            matched += 1
            # Keep argv order. A later token can negate an earlier flag.
            by_file[relative].append(argv_of(entry))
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
        argsets = by_file[path]
        if not argsets:
            print("FAIL " + path + " missing from compile database", flush=True)
            failed = True
            continue
        missing = [flag for flag in REQUIRED if any(flag not in tokens for tokens in argsets)]
        suppressed = []
        for tokens in argsets:
            for token in negation_tokens(tokens):
                if token not in suppressed:
                    suppressed.append(token)
        if missing:
            print("FAIL " + path + " missing " + ", ".join(missing), flush=True)
            failed = True
        for token in suppressed:
            print("FAIL " + path + " contains token " + token, flush=True)
            failed = True
        if not missing and not suppressed:
            print("PASS " + path, flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
