# Known gaps

## G1: flags that reach the compiler without appearing in the build files

`ci/check_sanitizer_flags.py` checks the compile database and `link.txt` that a commit produces. It does not defend against a tampered compile database, a tampered CI environment, or a tampered runner image. These three channels are out of scope for a commit-level guard. Each was shown to pass both gates at `63f706bcdd0c2a6d54a89412f7d72f996bd38715`:

- **H1, response file in the `-o` slot.** The allowlist skips the operand after `-o`. Repro: give a compile database entry `-o @x.rsp`, where `x.rsp` contains `main.o --warn-no-everything` (or `-fsanitize-ignorelist=<file>`). Both gates print `PASS`, and the compile ignores `-Werror` or drops ASan instrumentation.
- **H2, `CCC_OVERRIDE_OPTIONS`.** The cc1 gate inherits the environment. Repro: `CCC_OVERRIDE_OPTIONS='+-Wno-everything' python3 ci/check_sanitizer_flags.py ...` on the clean pinned database. Both gates print `PASS`.
- **H3, default clang config file.** Clang 18 loads `clang++.cfg` from `/usr/lib/llvm-18/bin`. Repro: put a `clang++.cfg` containing `-fsanitize-ignorelist=<file>` in that directory. Both gates print `PASS`, and the IR loses `sanitize_address`.

The full commands and output are in the independent checker report for this PR, `reviews/CHECKER-U1v-r3-63f706b.md` (sha256 `5f1662b1…`), kept in the maintainer's project notes outside this repository.

Smaller findings from the same report are left for a follow-up change:

- an extra translation unit outside `src/` and `tests/` is ignored
- the pins depend on the runner image (gcc 13 install dir, CMake 3.31 dependency file, Qt soname)
- `CPATH` and `LIBRARY_PATH` are not checked
- a missing `CMakeCache.txt` skips the link gate
- the path prefix check is case-sensitive, and duplicate entries are not rejected
- the doctor check does not name the dirty path
