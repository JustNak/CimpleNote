#!/usr/bin/env python3
"""Require dynamic Qt linkage on each binary's own tool output.

The app and the test are checked separately. A library that appears only in
the other binary does not satisfy this one.
"""

import argparse
import sys

# Tokens the previous joined grep required, split per binary.
# dumpbin /dependents lists direct imports. CimpleNote.exe imports
# Qt6Widgets.dll and Qt6Core.dll and does not import Qt6Gui.dll;
# tst_smoke.exe imports Qt6Gui.dll. ldd and otool show Gui on the app.
FORMATS = {
    "ldd": {
        "app": ["libQt6Core.so", "libQt6Gui.so", "libQt6Widgets.so"],
        "test": ["libQt6Core.so", "libQt6Gui.so", "libQt6Widgets.so", "libQt6Test.so"],
        "reject": "not a dynamic executable",
    },
    "otool": {
        "app": ["QtCore", "QtGui", "QtWidgets"],
        "test": ["QtCore", "QtGui", "QtWidgets", "QtTest"],
        "reject": "not a dynamic executable",
    },
    "dumpbin": {
        "app": ["Qt6Core.dll", "Qt6Widgets.dll"],
        "test": ["Qt6Core.dll", "Qt6Gui.dll", "Qt6Widgets.dll", "Qt6Test.dll"],
        "reject": "not a dynamic executable",
    },
}


def check_one(label, text, tokens, reject):
    failed = False
    if reject in text:
        print("FAIL " + label + " is not dynamically linked", flush=True)
        failed = True
    for token in tokens:
        if token not in text:
            print("FAIL " + label + " missing " + token, flush=True)
            failed = True
    if not failed:
        print("PASS " + label + " linkage", flush=True)
    return failed


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--format", required=True, choices=sorted(FORMATS))
    parser.add_argument("--app-text", required=True)
    parser.add_argument("--app-label", required=True)
    parser.add_argument("--test-text", required=True)
    parser.add_argument("--test-label", required=True)
    args = parser.parse_args()
    spec = FORMATS[args.format]
    try:
        with open(args.app_text, encoding="utf-8", errors="replace") as handle:
            app_text = handle.read()
        with open(args.test_text, encoding="utf-8", errors="replace") as handle:
            test_text = handle.read()
    except OSError as exc:
        print("FAIL linkage text unreadable " + str(exc), flush=True)
        return 1
    failed = check_one(args.app_label, app_text, spec["app"], spec["reject"])
    failed = check_one(args.test_label, test_text, spec["test"], spec["reject"]) or failed
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
