#!/usr/bin/env python3
"""Per-translation-unit sanitizer flag check.

Each translation unit's argv is applied left to right, the way clang and gcc
apply it. The check fails closed when a token's effect is not in the model.

The enabled set must contain address and every check in the undefined group
except vptr, and it must not contain vptr. The undefined group includes vptr.
``all`` is address plus that group. The last ``-f(no-)sanitize-recover=``
update wins per check, and the recoverable set must be empty. The last of
``-fomit-frame-pointer`` and ``-fno-omit-frame-pointer`` must be
``-fno-omit-frame-pointer``.

``-w``, ``-Wno-everything``, ``-Wno-error*``, and ``-Wno-`` of all, extra,
pedantic, conversion, or shadow fail anywhere on the line, including when
CMake places ``CMAKE_CXX_FLAGS`` ahead of ``-Wall``. The literal required
flags must still be present.

``-Wno-error=deprecated-declarations`` is rejected on purpose. The rule is
every ``-Wno-error*`` token, not an allowlist of the required groups.

``@file``, ``-Xclang``, and ``-Xclang=...`` fail closed. An entry whose
arguments and command both exist must parse to the same argv. A side that
does not parse fails that entry.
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

# clang 18 -### expansion of -fsanitize=undefined, in cc1 order.
UNDEFINED = (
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
    "vptr",
)

# clang 18's default recover list for -fsanitize=address,undefined omits
# address, return, and unreachable.
DEFAULT_RECOVER = frozenset(UNDEFINED) - {"return", "unreachable"}

LEAF = frozenset(UNDEFINED) | {"address"}

REQUIRED_CHECKS = ("address",) + tuple(name for name in UNDEFINED if name != "vptr")

WARNING_GROUPS = ("all", "extra", "pedantic", "conversion", "shadow")

SOURCE_SUFFIXES = (".c", ".cc", ".cpp", ".cxx", ".C")


def expand_sanitizer_list(spec):
    """Return leaf check names, or None when a name is outside the model."""
    if spec == "":
        return None
    names = []
    for part in spec.split(","):
        if part == "undefined":
            names.extend(UNDEFINED)
        elif part == "shift":
            names.extend(("shift-base", "shift-exponent"))
        elif part == "all":
            names.append("address")
            names.extend(UNDEFINED)
        elif part in LEAF:
            names.append(part)
        else:
            return None
    return names


def classify_sanitizer(token):
    if token.startswith("-fno-sanitize-recover="):
        return "recover-off", token.split("=", 1)[1]
    if token.startswith("-fsanitize-recover="):
        return "recover-on", token.split("=", 1)[1]
    if token.startswith("-fno-sanitize="):
        return "off", token.split("=", 1)[1]
    if token.startswith("-fsanitize="):
        return "on", token.split("=", 1)[1]
    return None, None


def forbidden_warning(token):
    """Reject a warning suppression wherever it sits on the line.

    ``-Wno-error=deprecated-declarations`` matches ``-Wno-error*`` and is
    rejected by design, the same as ``-Wno-error=unused-variable``.
    """
    if token in ("-w", "-Wno-everything"):
        return True
    if token.startswith("-Wno-error"):
        return True
    for name in WARNING_GROUPS:
        if token == "-Wno-" + name or token.startswith("-Wno-" + name + "="):
            return True
    return False


def apply_sanitizer(kind, names, token, enabled, recover, enable_token, disable_token, recover_token):
    if kind == "on":
        for name in names:
            enabled.add(name)
            enable_token[name] = token
            if name in DEFAULT_RECOVER:
                recover.add(name)
                recover_token[name] = token
            else:
                recover.discard(name)
        return
    if kind == "off":
        for name in names:
            enabled.discard(name)
            recover.discard(name)
            disable_token[name] = token
        return
    if kind == "recover-on":
        for name in names:
            if name in enabled:
                recover.add(name)
                recover_token[name] = token
        return
    if kind == "recover-off":
        for name in names:
            recover.discard(name)


def effective_tokens(tokens):
    """Tokens whose presence leaves a final state the kit rejects."""
    enabled = set()
    recover = set()
    frame = None
    enable_token = {}
    disable_token = {}
    recover_token = {}
    offenders = []

    def offend(token):
        if token and token not in offenders:
            offenders.append(token)

    index = 0
    while index < len(tokens):
        token = tokens[index]
        if token.startswith("@"):
            offend(token)
            index += 1
            continue
        if token == "-Xclang":
            offend(token)
            index += 2 if index + 1 < len(tokens) else 1
            continue
        if token.startswith("-Xclang="):
            offend(token)
            index += 1
            continue
        if forbidden_warning(token):
            offend(token)
        if (
            token.startswith("-fsanitize") or token.startswith("-fno-sanitize")
        ) and classify_sanitizer(token) == (None, None):
            # -fsanitize-trap=, ignorelists, and any other spelling this
            # model does not apply. Named and rejected, not ignored.
            offend(token)
        kind, spec = classify_sanitizer(token)
        if kind is not None:
            names = expand_sanitizer_list(spec)
            if names is None:
                offend(token)
            else:
                apply_sanitizer(
                    kind,
                    names,
                    token,
                    enabled,
                    recover,
                    enable_token,
                    disable_token,
                    recover_token,
                )
        elif token == "-fomit-frame-pointer":
            frame = "omit"
        elif token == "-fno-omit-frame-pointer":
            frame = "keep"
        index += 1

    if "vptr" in enabled:
        offend(enable_token.get("vptr"))
    for name in REQUIRED_CHECKS:
        if name not in enabled and name in disable_token:
            offend(disable_token[name])
    if recover:
        latest = None
        latest_index = -1
        for name in recover:
            source = recover_token.get(name)
            if source is None:
                continue
            positions = [pos for pos, item in enumerate(tokens) if item == source]
            if not positions:
                continue
            pos = positions[-1]
            if pos >= latest_index:
                latest_index = pos
                latest = source
        offend(latest)
    if frame == "omit":
        offend("-fomit-frame-pointer")
    return offenders


def mismatch_token(arguments, command):
    limit = min(len(arguments), len(command))
    for index in range(limit):
        if arguments[index] != command[index]:
            return command[index]
    if len(command) > len(arguments):
        return command[len(arguments)]
    if len(arguments) > len(command):
        return arguments[len(command)]
    return None


def parse_side(entry):
    """Return (arguments, command, error_names).

    A missing side is None with no error. A present side that is not a token
    list is an error name. ``@file`` inside a parsed list is left for the
    effective check.
    """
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


def entry_failures(entry, relative):
    lines = []
    arguments, command, errors = parse_side(entry)
    if "arguments" in errors:
        lines.append("FAIL " + relative + " arguments do not parse")
    if "command" in errors:
        lines.append("FAIL " + relative + " command does not parse")
    if errors:
        return lines

    lists = []
    if arguments is not None and command is not None and arguments != command:
        token = mismatch_token(arguments, command)
        if token is not None:
            lines.append("FAIL " + relative + " contains token " + token)
        lists = [arguments, command]
    elif arguments is not None:
        lists = [arguments]
    else:
        lists = [command]

    for tokens in lists:
        for token in effective_tokens(tokens):
            line = "FAIL " + relative + " contains token " + token
            if line not in lines:
                lines.append(line)
    missing = [
        flag
        for flag in REQUIRED
        if any(flag not in tokens for tokens in lists)
    ]
    if missing:
        lines.append("FAIL " + relative + " missing " + ", ".join(missing))
    return lines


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
    for entry in commands:
        if not isinstance(entry, dict):
            continue
        relative = relative_path(entry, workspace)
        if relative is None:
            continue
        if relative in by_file:
            matched += 1
            by_file[relative].append(entry)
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
        lines = []
        for entry in entries:
            for line in entry_failures(entry, path):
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
