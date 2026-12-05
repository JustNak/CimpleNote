#!/usr/bin/env bash
# Red and green proofs for git status --porcelain=v1 -z.
# A path with a space is quoted by porcelain without -z. Quoted and unquoted
# paths under verify-out/ are clean. The same paths outside it are dirty.
# The CMake parser reads the same NUL-separated bytes.

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
# shellcheck source=ci/runtime_checks.sh
source "${ROOT}/ci/runtime_checks.sh"

tmp="$(mktemp -d)"
trap 'rm -rf "${tmp}"' EXIT

git -C "${tmp}" init -q
git -C "${tmp}" config user.email "cimplenote@example.com"
git -C "${tmp}" config user.name "CimpleNote"
echo tracked > "${tmp}/tracked"
git -C "${tmp}" add tracked
git -C "${tmp}" commit -q -m init

# Outside the temporary repository. A file inside it shows up as untracked.
status_file="$(mktemp)"
trap 'rm -rf "${tmp}" "${status_file}"' EXIT

dump_status() {
  git -C "${tmp}" status --porcelain=v1 -z > "${status_file}"
}

expect_bash() {
  local want_dirty="$1"
  local label="$2"
  local is_dirty=0
  if doctor_tree_is_dirty "${tmp}"; then
    is_dirty=1
  fi
  if [ "${is_dirty}" -ne "${want_dirty}" ]; then
    echo "FAIL doctor ${label} dirty=${is_dirty} expected ${want_dirty}"
    git -C "${tmp}" status --porcelain=v1 -z | od -An -tx1
    exit 1
  fi
  echo "PASS doctor ${label}"
}

expect_cmake() {
  local want_dirty="$1"
  local label="$2"
  dump_status
  cmake -DROOT="${ROOT}" -DSTATUS="${status_file}" -DEXPECT="${want_dirty}" -DLABEL="${label}" \
    -P "${ROOT}/ci/selftest_git_status.cmake"
}

mkdir -p "${tmp}/verify-out"
echo plain > "${tmp}/verify-out/plain"
git -C "${tmp}" add -f -- "verify-out/plain"
expect_bash 0 "unquoted verify-out path is ignored"
expect_cmake 0 "unquoted verify-out path is ignored"

echo spaced > "${tmp}/verify-out/has space"
git -C "${tmp}" add -f -- "verify-out/has space"
quoted="$(git -C "${tmp}" status --porcelain)"
case "${quoted}" in
  *'"verify-out/has space"'*)
    echo "PASS git quotes verify-out/has space without -z"
    ;;
  *)
    echo "FAIL git did not quote verify-out/has space: [${quoted}]"
    exit 1
    ;;
esac
expect_bash 0 "quoted verify-out path is ignored"
expect_cmake 0 "quoted verify-out path is ignored"

echo outside > "${tmp}/unquoted-dirty.txt"
expect_bash 1 "unquoted path outside verify-out is dirty"
expect_cmake 1 "unquoted path outside verify-out is dirty"
rm -f "${tmp}/unquoted-dirty.txt"

echo outside > "${tmp}/quoted dirty.txt"
quoted="$(git -C "${tmp}" status --porcelain)"
case "${quoted}" in
  *'"quoted dirty.txt"'*)
    echo "PASS git quotes quoted dirty.txt without -z"
    ;;
  *)
    echo "FAIL git did not quote quoted dirty.txt: [${quoted}]"
    exit 1
    ;;
esac
expect_bash 1 "quoted path outside verify-out is dirty"
expect_cmake 1 "quoted path outside verify-out is dirty"
rm -f "${tmp}/quoted dirty.txt"

expect_bash 0 "tree is clean after removing paths outside verify-out"
expect_cmake 0 "tree is clean after removing paths outside verify-out"

# Rename inside verify-out uses a second NUL record. Both paths stay ignored.
git -C "${tmp}" mv -- "verify-out/has space" "verify-out/renamed space"
expect_bash 0 "quoted rename inside verify-out is ignored"
expect_cmake 0 "quoted rename inside verify-out is ignored"
git -C "${tmp}" mv -- "verify-out/renamed space" "renamed outside"
expect_bash 1 "quoted rename out of verify-out is dirty"
expect_cmake 1 "quoted rename out of verify-out is dirty"

echo "PASS git status porcelain -z selftest"
