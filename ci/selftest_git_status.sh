#!/usr/bin/env bash
# Red and green proofs for git status --porcelain=v1 -z --ignored and
# git ls-files -v -z.
# A path with a space is quoted by porcelain without -z. Quoted and unquoted
# paths under verify-out/ are clean. The same paths outside it are dirty.
# Ignored files, skip-worktree files, and assume-unchanged files outside
# verify-out/ are dirty. A git error is dirty and prints FAIL. CMake bakes
# unknown when status or ls-files fails.
# The CMake parser reads the same NUL-separated bytes.

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
# shellcheck source=ci/runtime_checks.sh
source "${ROOT}/ci/runtime_checks.sh"

tmp=""
status_file=""
ls_file=""
not_repo=""
broken=""
cleanup() {
  rm -rf "${tmp}" "${not_repo}" "${broken}"
  rm -f "${status_file}" "${ls_file}"
}
trap cleanup EXIT

tmp="$(mktemp -d)"
git -C "${tmp}" init -q
git -C "${tmp}" config user.email "cimplenote@example.com"
git -C "${tmp}" config user.name "CimpleNote"
echo tracked > "${tmp}/tracked"
git -C "${tmp}" add tracked
git -C "${tmp}" commit -q -m init

# Outside the temporary repository. A file inside it shows up as untracked.
status_file="$(mktemp)"
ls_file="$(mktemp)"

dump_status() {
  git -C "${tmp}" status --porcelain=v1 -z --ignored > "${status_file}"
  git -C "${tmp}" ls-files -v -z > "${ls_file}"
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
    git -C "${tmp}" status --porcelain=v1 -z --ignored | od -An -tx1
    git -C "${tmp}" ls-files -v -z | od -An -tx1
    exit 1
  fi
  echo "PASS doctor ${label}"
}

expect_cmake() {
  local want_dirty="$1"
  local label="$2"
  dump_status
  cmake -DROOT="${ROOT}" -DSTATUS="${status_file}" -DLSFILES="${ls_file}" -DEXPECT="${want_dirty}" -DLABEL="${label}" \
    -P "${ROOT}/ci/selftest_git_status.cmake"
}

expect_sha() {
  local rev_ok="$1"
  local status_rc="$2"
  local ls_rc="$3"
  local want="$4"
  local label="$5"
  local use_files="${6:-0}"
  local sha_raw="aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"
  if [ "${use_files}" -eq 1 ]; then
    dump_status
    cmake -DROOT="${ROOT}" -DMODE=sha -DREV_OK="${rev_ok}" -DSHA_RAW="${sha_raw}" \
      -DSTATUS_RC="${status_rc}" -DLS_RC="${ls_rc}" \
      -DSTATUS="${status_file}" -DLSFILES="${ls_file}" \
      -DEXPECT="${want}" -DLABEL="${label}" \
      -P "${ROOT}/ci/selftest_git_status.cmake"
  else
    cmake -DROOT="${ROOT}" -DMODE=sha -DREV_OK="${rev_ok}" -DSHA_RAW="${sha_raw}" \
      -DSTATUS_RC="${status_rc}" -DLS_RC="${ls_rc}" \
      -DEXPECT="${want}" -DLABEL="${label}" \
      -P "${ROOT}/ci/selftest_git_status.cmake"
  fi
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

git -C "${tmp}" reset -q --hard HEAD
git -C "${tmp}" clean -q -fd

printf '%s\n' '*.log' '/build/' '/artifacts/' '/.qt/' 'aqtinstall.log' > "${tmp}/.gitignore"
git -C "${tmp}" add -- .gitignore
git -C "${tmp}" commit -q -m ignore

echo noise > "${tmp}/noise.log"
expect_bash 1 "ignored file outside verify-out is dirty"
expect_cmake 1 "ignored file outside verify-out is dirty"
expect_sha 1 0 0 "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa-dirty" "ignored file bakes dirty" 1
rm -f "${tmp}/noise.log"

mkdir -p "${tmp}/verify-out"
echo noise > "${tmp}/verify-out/noise.log"
expect_bash 0 "ignored file under verify-out is ignored"
expect_cmake 0 "ignored file under verify-out is ignored"
expect_sha 1 0 0 "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa" "ignored file under verify-out stays clean" 1
rm -f "${tmp}/verify-out/noise.log"

mkdir -p "${tmp}/build" "${tmp}/artifacts" "${tmp}/.qt"
echo obj > "${tmp}/build/obj.o"
echo grab > "${tmp}/artifacts/grab.png"
echo kit > "${tmp}/.qt/kit"
echo log > "${tmp}/aqtinstall.log"
expect_bash 0 "generated ignored paths are ignored"
expect_cmake 0 "generated ignored paths are ignored"
rm -rf "${tmp}/build" "${tmp}/artifacts" "${tmp}/.qt" "${tmp}/aqtinstall.log"

echo extra > "${tmp}/build-extra.txt"
expect_bash 1 "build-extra outside the build directory is dirty"
expect_cmake 1 "build-extra outside the build directory is dirty"
rm -f "${tmp}/build-extra.txt"

git -C "${tmp}" update-index --skip-worktree -- tracked
expect_bash 1 "skip-worktree file is dirty"
expect_cmake 1 "skip-worktree file is dirty"
git -C "${tmp}" update-index --no-skip-worktree -- tracked

mkdir -p "${tmp}/verify-out"
echo plain > "${tmp}/verify-out/plain"
git -C "${tmp}" add -f -- "verify-out/plain"
git -C "${tmp}" commit -q -m "track verify-out"
git -C "${tmp}" update-index --skip-worktree -- "verify-out/plain"
expect_bash 0 "skip-worktree file under verify-out is ignored"
expect_cmake 0 "skip-worktree file under verify-out is ignored"
git -C "${tmp}" update-index --no-skip-worktree -- "verify-out/plain"

git -C "${tmp}" update-index --assume-unchanged -- tracked
expect_bash 1 "assume-unchanged file is dirty"
expect_cmake 1 "assume-unchanged file is dirty"
git -C "${tmp}" update-index --no-assume-unchanged -- tracked

git -C "${tmp}" update-index --assume-unchanged -- "verify-out/plain"
expect_bash 0 "assume-unchanged file under verify-out is ignored"
expect_cmake 0 "assume-unchanged file under verify-out is ignored"
git -C "${tmp}" update-index --no-assume-unchanged -- "verify-out/plain"

expect_sha 0 0 0 "unknown" "rev-parse failure bakes unknown" 0
expect_sha 1 128 0 "unknown" "git status failure bakes unknown" 0
expect_sha 1 0 128 "unknown" "git ls-files failure bakes unknown" 0

not_repo="$(mktemp -d)"
set +e
git_fail_output="$(doctor_tree_is_dirty "${not_repo}" 2>/dev/null)"
git_fail_status=$?
set -e
if [ "${git_fail_status}" -ne 0 ] || [ "${git_fail_output}" != "FAIL doctor: git status failed" ]; then
  echo "FAIL doctor non-repo status=${git_fail_status} output=[${git_fail_output}]"
  exit 1
fi
echo "PASS doctor git status failure is dirty"

broken="$(mktemp -d)"
git -C "${broken}" init -q
git -C "${broken}" config user.email "cimplenote@example.com"
git -C "${broken}" config user.name "CimpleNote"
echo a > "${broken}/a"
git -C "${broken}" add a
git -C "${broken}" commit -q -m init
printf 'junk' > "${broken}/.git/index"
set +e
broken_output="$(doctor_tree_is_dirty "${broken}" 2>/dev/null)"
broken_status=$?
set -e
if [ "${broken_status}" -ne 0 ] || [ "${broken_output}" != "FAIL doctor: git status failed" ]; then
  echo "FAIL doctor broken index status=${broken_status} output=[${broken_output}]"
  exit 1
fi
echo "PASS doctor broken index is dirty"

echo "PASS git status porcelain -z selftest"
