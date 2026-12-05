#!/usr/bin/env bash
# Red and green proofs for git status --porcelain=v1 -z --ignored and
# git ls-files -v -z.
# A path with a space is quoted by porcelain without -z. Untracked and ignored
# paths under verify-out/, build/, artifacts/, .qt/, and aqtinstall.log are
# clean. A tracked change, rename, skip-worktree bit, or assume-unchanged bit
# is dirty even under those prefixes. Ignored editor files stay dirty.
# stderr or a non-zero git exit is dirty and prints FAIL. CMake bakes unknown
# for the same failures, not <sha>-dirty.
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
unreadable=""
extra_dirs=()
cleanup() {
  if [ -n "${unreadable}" ]; then
    chmod -R u+rwx "${unreadable}" 2>/dev/null || true
  fi
  local dir=""
  for dir in "${extra_dirs[@]}"; do
    chmod -R u+rwx "${dir}" 2>/dev/null || true
    rm -rf "${dir}"
  done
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
  local status_err="${7:-}"
  local ls_err="${8:-}"
  local sha_raw="aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"
  local -a extra=()
  if [ "${use_files}" -eq 1 ]; then
    dump_status
    extra+=(-DSTATUS="${status_file}" -DLSFILES="${ls_file}")
  fi
  cmake -DROOT="${ROOT}" -DMODE=sha -DREV_OK="${rev_ok}" -DSHA_RAW="${sha_raw}" \
    -DSTATUS_RC="${status_rc}" -DLS_RC="${ls_rc}" \
    -DSTATUS_ERR="${status_err}" -DLS_ERR="${ls_err}" \
    "${extra[@]}" \
    -DEXPECT="${want}" -DLABEL="${label}" \
    -P "${ROOT}/ci/selftest_git_status.cmake"
}

mkdir -p "${tmp}/verify-out"
echo plain > "${tmp}/verify-out/plain"
expect_bash 0 "untracked unquoted verify-out path is clean"
expect_cmake 0 "untracked unquoted verify-out path is clean"

# A tracked directory is listed file by file, so the space in the name is quoted.
git -C "${tmp}" add -f -- "verify-out/plain"
git -C "${tmp}" commit -q -m "track verify-out directory"
echo spaced > "${tmp}/verify-out/has space"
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
expect_bash 0 "untracked quoted verify-out path is clean"
expect_cmake 0 "untracked quoted verify-out path is clean"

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

# A rename is a tracked change. Both NUL records are dirty, including when
# the destination stays under verify-out/.
git -C "${tmp}" add -f -- "verify-out/plain" "verify-out/has space"
git -C "${tmp}" commit -q -m "track verify-out"
git -C "${tmp}" mv -- "verify-out/has space" "verify-out/renamed space"
expect_bash 1 "tracked rename inside verify-out is dirty"
expect_cmake 1 "tracked rename inside verify-out is dirty"
git -C "${tmp}" mv -- "verify-out/renamed space" "renamed outside"
expect_bash 1 "quoted rename out of verify-out is dirty"
expect_cmake 1 "quoted rename out of verify-out is dirty"

git -C "${tmp}" reset -q --hard HEAD
git -C "${tmp}" clean -q -fd

printf '%s\n' '*.log' '/build/' '/artifacts/' '/.qt/' 'aqtinstall.log' '.vscode/' '.idea/' '*.user' > "${tmp}/.gitignore"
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

mkdir -p "${tmp}/.vscode" "${tmp}/.idea"
echo settings > "${tmp}/.vscode/settings.json"
echo workspace > "${tmp}/.idea/workspace.xml"
echo user > "${tmp}/editor.user"
expect_bash 1 "ignored editor files stay dirty"
expect_cmake 1 "ignored editor files stay dirty"
rm -rf "${tmp}/.vscode" "${tmp}/.idea" "${tmp}/editor.user"

mkdir -p "${tmp}/build"
echo base > "${tmp}/build/tracked-edit.txt"
git -C "${tmp}" add -f -- "build/tracked-edit.txt"
git -C "${tmp}" commit -q -m "track a file under build"
echo more >> "${tmp}/build/tracked-edit.txt"
expect_bash 1 "tracked edit under build is dirty"
expect_cmake 1 "tracked edit under build is dirty"
git -C "${tmp}" checkout -q -- "build/tracked-edit.txt"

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
git -C "${tmp}" update-index --skip-worktree -- "verify-out/plain"
expect_bash 1 "skip-worktree file under verify-out is dirty"
expect_cmake 1 "skip-worktree file under verify-out is dirty"
git -C "${tmp}" update-index --no-skip-worktree -- "verify-out/plain"

git -C "${tmp}" update-index --assume-unchanged -- tracked
expect_bash 1 "assume-unchanged file is dirty"
expect_cmake 1 "assume-unchanged file is dirty"
git -C "${tmp}" update-index --no-assume-unchanged -- tracked

git -C "${tmp}" update-index --assume-unchanged -- "verify-out/plain"
expect_bash 1 "assume-unchanged file under verify-out is dirty"
expect_cmake 1 "assume-unchanged file under verify-out is dirty"
git -C "${tmp}" update-index --no-assume-unchanged -- "verify-out/plain"

expect_sha 0 0 0 "unknown" "rev-parse failure bakes unknown" 0
expect_sha 1 128 0 "unknown" "git status failure bakes unknown" 0
expect_sha 1 0 128 "unknown" "git ls-files failure bakes unknown" 0
expect_sha 1 0 0 "unknown" "git stderr bakes unknown" 0 "warning: could not open directory"
expect_sha 1 128 0 "unknown" "exit with empty stderr bakes unknown" 0 "" ""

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

mkdir -p "${tmp}/build/unreadable"
unreadable="${tmp}/build/unreadable"
chmod 000 "${tmp}/build/unreadable"
set +e
stderr_output="$(doctor_tree_is_dirty "${tmp}" 2>/dev/null)"
stderr_status=$?
set -e
chmod 755 "${tmp}/build/unreadable"
unreadable=""
rmdir "${tmp}/build/unreadable" 2>/dev/null || rm -rf "${tmp}/build/unreadable"
if [ "${stderr_status}" -ne 0 ] || [ "${stderr_output}" != "FAIL doctor: git status failed" ]; then
  echo "FAIL doctor git stderr status=${stderr_status} output=[${stderr_output}]"
  exit 1
fi
echo "PASS doctor git stderr is dirty"

sub_root="$(mktemp -d)"
extra_dirs+=("${sub_root}")
sub_src="$(mktemp -d)"
extra_dirs+=("${sub_src}")
git -C "${sub_src}" init -q
git -C "${sub_src}" config user.email "cimplenote@example.com"
git -C "${sub_src}" config user.name "CimpleNote"
echo base > "${sub_src}/file"
git -C "${sub_src}" add file
git -C "${sub_src}" commit -q -m init
git -C "${sub_root}" init -q
git -C "${sub_root}" config user.email "cimplenote@example.com"
git -C "${sub_root}" config user.name "CimpleNote"
git -C "${sub_root}" config protocol.file.allow always
echo root > "${sub_root}/root"
git -C "${sub_root}" add root
git -C "${sub_root}" commit -q -m init
git -C "${sub_root}" -c protocol.file.allow=always submodule add "${sub_src}" proof-sub
git -C "${sub_root}" commit -q -m "add submodule"
echo dirt >> "${sub_root}/proof-sub/file"
git -C "${sub_root}" config submodule.proof-sub.ignore dirty
saved_tmp="${tmp}"
tmp="${sub_root}"
expect_bash 1 "dirty submodule with ignore=dirty is dirty"
tmp="${saved_tmp}"
echo "PASS doctor submodule ignore=dirty"

hidden_root="$(mktemp -d)"
extra_dirs+=("${hidden_root}")
git -C "${hidden_root}" init -q
git -C "${hidden_root}" config user.email "cimplenote@example.com"
git -C "${hidden_root}" config user.name "CimpleNote"
git -C "${hidden_root}" config status.showUntrackedFiles no
echo tracked > "${hidden_root}/tracked"
git -C "${hidden_root}" add tracked
git -C "${hidden_root}" commit -q -m init
echo hidden > "${hidden_root}/hidden.txt"
saved_tmp="${tmp}"
tmp="${hidden_root}"
expect_bash 1 "untracked file is dirty when showUntrackedFiles=no"
tmp="${saved_tmp}"

# Mutation. Each dropped check must change the fixture that exists to catch it.
# Real git almost never exits non-zero with empty stderr, so the exit check is
# killed by the CMake fixture (rc 128, empty stderr), not by a live git command.
mutation_killed=0
mutation_total=0

note_drop() {
  local name="$1"
  local killed="$2"
  mutation_total=$((mutation_total + 1))
  if [ "${killed}" -eq 1 ]; then
    mutation_killed=$((mutation_killed + 1))
    echo "DROP ${name} KILLED"
  else
    echo "DROP ${name} SURVIVED"
  fi
}

dirty_bit() {
  local root="$1"
  if doctor_tree_is_dirty "${root}" >/dev/null; then
    echo 1
  else
    echo 0
  fi
}

# stderr: an unreadable ignored directory. The path is exempt. stderr is the only signal.
stderr_repo="$(mktemp -d)"
extra_dirs+=("${stderr_repo}")
git -C "${stderr_repo}" init -q
git -C "${stderr_repo}" config user.email "cimplenote@example.com"
git -C "${stderr_repo}" config user.name "CimpleNote"
echo tracked > "${stderr_repo}/tracked"
git -C "${stderr_repo}" add tracked
git -C "${stderr_repo}" commit -q -m init
printf '%s\n' '/build/' > "${stderr_repo}/.gitignore"
git -C "${stderr_repo}" add .gitignore
git -C "${stderr_repo}" commit -q -m ignore
mkdir -p "${stderr_repo}/build/unreadable"
chmod 000 "${stderr_repo}/build/unreadable"
on_bit="$(dirty_bit "${stderr_repo}")"
CIMPLENOTE_MUTATION=1 CIMPLENOTE_DISABLE_GIT_CHECKS=stderr
export CIMPLENOTE_MUTATION CIMPLENOTE_DISABLE_GIT_CHECKS
off_bit="$(dirty_bit "${stderr_repo}")"
unset CIMPLENOTE_MUTATION CIMPLENOTE_DISABLE_GIT_CHECKS
chmod 755 "${stderr_repo}/build/unreadable"
if [ "${on_bit}" -eq 1 ] && [ "${off_bit}" -eq 0 ]; then
  note_drop stderr 1
else
  echo "FAIL drop stderr on=${on_bit} off=${off_bit}"
  note_drop stderr 0
fi

# exempt-tracked: a tracked edit under build/.
track_repo="$(mktemp -d)"
extra_dirs+=("${track_repo}")
git -C "${track_repo}" init -q
git -C "${track_repo}" config user.email "cimplenote@example.com"
git -C "${track_repo}" config user.name "CimpleNote"
mkdir -p "${track_repo}/build"
echo base > "${track_repo}/build/tracked.txt"
git -C "${track_repo}" add -f -- build/tracked.txt
git -C "${track_repo}" commit -q -m init
echo more >> "${track_repo}/build/tracked.txt"
on_bit="$(dirty_bit "${track_repo}")"
CIMPLENOTE_MUTATION=1 CIMPLENOTE_DISABLE_GIT_CHECKS=exempt-tracked
export CIMPLENOTE_MUTATION CIMPLENOTE_DISABLE_GIT_CHECKS
off_bit="$(dirty_bit "${track_repo}")"
unset CIMPLENOTE_MUTATION CIMPLENOTE_DISABLE_GIT_CHECKS
if [ "${on_bit}" -eq 1 ] && [ "${off_bit}" -eq 0 ]; then
  note_drop exempt-tracked 1
else
  echo "FAIL drop exempt-tracked on=${on_bit} off=${off_bit}"
  note_drop exempt-tracked 0
fi

# skip: S under verify-out, worktree matches the index.
skip_repo="$(mktemp -d)"
extra_dirs+=("${skip_repo}")
git -C "${skip_repo}" init -q
git -C "${skip_repo}" config user.email "cimplenote@example.com"
git -C "${skip_repo}" config user.name "CimpleNote"
mkdir -p "${skip_repo}/verify-out"
echo plain > "${skip_repo}/verify-out/plain"
git -C "${skip_repo}" add -f -- verify-out/plain
git -C "${skip_repo}" commit -q -m init
git -C "${skip_repo}" update-index --skip-worktree -- verify-out/plain
on_bit="$(dirty_bit "${skip_repo}")"
CIMPLENOTE_MUTATION=1 CIMPLENOTE_DISABLE_GIT_CHECKS=skip
export CIMPLENOTE_MUTATION CIMPLENOTE_DISABLE_GIT_CHECKS
off_bit="$(dirty_bit "${skip_repo}")"
unset CIMPLENOTE_MUTATION CIMPLENOTE_DISABLE_GIT_CHECKS
if [ "${on_bit}" -eq 1 ] && [ "${off_bit}" -eq 0 ]; then
  note_drop skip 1
else
  echo "FAIL drop skip on=${on_bit} off=${off_bit}"
  note_drop skip 0
fi

# assume: lowercase tag under verify-out.
assume_repo="$(mktemp -d)"
extra_dirs+=("${assume_repo}")
git -C "${assume_repo}" init -q
git -C "${assume_repo}" config user.email "cimplenote@example.com"
git -C "${assume_repo}" config user.name "CimpleNote"
mkdir -p "${assume_repo}/verify-out"
echo plain > "${assume_repo}/verify-out/plain"
git -C "${assume_repo}" add -f -- verify-out/plain
git -C "${assume_repo}" commit -q -m init
git -C "${assume_repo}" update-index --assume-unchanged -- verify-out/plain
on_bit="$(dirty_bit "${assume_repo}")"
CIMPLENOTE_MUTATION=1 CIMPLENOTE_DISABLE_GIT_CHECKS=assume
export CIMPLENOTE_MUTATION CIMPLENOTE_DISABLE_GIT_CHECKS
off_bit="$(dirty_bit "${assume_repo}")"
unset CIMPLENOTE_MUTATION CIMPLENOTE_DISABLE_GIT_CHECKS
if [ "${on_bit}" -eq 1 ] && [ "${off_bit}" -eq 0 ]; then
  note_drop assume 1
else
  echo "FAIL drop assume on=${on_bit} off=${off_bit}"
  note_drop assume 0
fi

# submodule: ignore=dirty hides the change unless the override is on.
on_bit="$(dirty_bit "${sub_root}")"
CIMPLENOTE_MUTATION=1 CIMPLENOTE_DISABLE_GIT_CHECKS=submodule
export CIMPLENOTE_MUTATION CIMPLENOTE_DISABLE_GIT_CHECKS
off_bit="$(dirty_bit "${sub_root}")"
unset CIMPLENOTE_MUTATION CIMPLENOTE_DISABLE_GIT_CHECKS
if [ "${on_bit}" -eq 1 ] && [ "${off_bit}" -eq 0 ]; then
  note_drop submodule 1
else
  echo "FAIL drop submodule on=${on_bit} off=${off_bit}"
  note_drop submodule 0
fi

# untracked-all: status.showUntrackedFiles=no hides hidden.txt.
on_bit="$(dirty_bit "${hidden_root}")"
CIMPLENOTE_MUTATION=1 CIMPLENOTE_DISABLE_GIT_CHECKS=untracked-all
export CIMPLENOTE_MUTATION CIMPLENOTE_DISABLE_GIT_CHECKS
off_bit="$(dirty_bit "${hidden_root}")"
unset CIMPLENOTE_MUTATION CIMPLENOTE_DISABLE_GIT_CHECKS
if [ "${on_bit}" -eq 1 ] && [ "${off_bit}" -eq 0 ]; then
  note_drop untracked-all 1
else
  echo "FAIL drop untracked-all on=${on_bit} off=${off_bit}"
  note_drop untracked-all 0
fi

# ignored: noise.log is invisible without --ignored.
ignore_repo="$(mktemp -d)"
extra_dirs+=("${ignore_repo}")
git -C "${ignore_repo}" init -q
git -C "${ignore_repo}" config user.email "cimplenote@example.com"
git -C "${ignore_repo}" config user.name "CimpleNote"
printf '%s\n' '*.log' > "${ignore_repo}/.gitignore"
echo tracked > "${ignore_repo}/tracked"
git -C "${ignore_repo}" add .gitignore tracked
git -C "${ignore_repo}" commit -q -m init
echo noise > "${ignore_repo}/noise.log"
on_bit="$(dirty_bit "${ignore_repo}")"
CIMPLENOTE_MUTATION=1 CIMPLENOTE_DISABLE_GIT_CHECKS=ignored
export CIMPLENOTE_MUTATION CIMPLENOTE_DISABLE_GIT_CHECKS
off_bit="$(dirty_bit "${ignore_repo}")"
unset CIMPLENOTE_MUTATION CIMPLENOTE_DISABLE_GIT_CHECKS
if [ "${on_bit}" -eq 1 ] && [ "${off_bit}" -eq 0 ]; then
  note_drop ignored 1
else
  echo "FAIL drop ignored on=${on_bit} off=${off_bit}"
  note_drop ignored 0
fi

sha_raw="aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"
cmake_drop() {
  local name="$1"
  local status_rc="$2"
  local status_err="$3"
  local status_path="$4"
  local ls_path="$5"
  local on_expect="$6"
  local off_expect="$7"
  local on_baked=""
  local off_baked=""
  on_baked="$(cmake -DROOT="${ROOT}" -DMODE=sha -DREV_OK=1 -DSHA_RAW="${sha_raw}" \
    -DSTATUS_RC="${status_rc}" -DLS_RC=0 \
    -DSTATUS_ERR="${status_err}" -DLS_ERR="" \
    -DSTATUS="${status_path}" -DLSFILES="${ls_path}" \
    -DEXPECT="${on_expect}" -DLABEL="cmake ${name} on" \
    -P "${ROOT}/ci/selftest_git_status.cmake" 2>&1)" || true
  off_baked="$(CIMPLENOTE_MUTATION=1 CIMPLENOTE_DISABLE_GIT_CHECKS="${name}" \
    cmake -DROOT="${ROOT}" -DMODE=sha -DREV_OK=1 -DSHA_RAW="${sha_raw}" \
    -DSTATUS_RC="${status_rc}" -DLS_RC=0 \
    -DSTATUS_ERR="${status_err}" -DLS_ERR="" \
    -DSTATUS="${status_path}" -DLSFILES="${ls_path}" \
    -DEXPECT="${off_expect}" -DLABEL="cmake ${name} off" \
    -P "${ROOT}/ci/selftest_git_status.cmake" 2>&1)" || true
  if printf '%s\n' "${on_baked}" | grep -q "PASS cmake git sha cmake ${name} on" \
    && printf '%s\n' "${off_baked}" | grep -q "PASS cmake git sha cmake ${name} off"; then
    note_drop "cmake-${name}" 1
  else
    echo "FAIL cmake drop ${name}"
    echo "ON ${on_baked}"
    echo "OFF ${off_baked}"
    note_drop "cmake-${name}" 0
  fi
}

empty_status="$(mktemp)"
empty_ls="$(mktemp)"
: > "${empty_status}"
: > "${empty_ls}"
cmake_drop exit 128 "" "${empty_status}" "${empty_ls}" "unknown" "${sha_raw}"
cmake_drop stderr 0 "warning: could not open directory" "${empty_status}" "${empty_ls}" "unknown" "${sha_raw}"

tracked_status="$(mktemp)"
printf ' M build/tracked.txt\0' > "${tracked_status}"
cmake_drop exempt-tracked 0 "" "${tracked_status}" "${empty_ls}" "${sha_raw}-dirty" "${sha_raw}"

skip_ls="$(mktemp)"
printf 'S verify-out/plain\0' > "${skip_ls}"
cmake_drop skip 0 "" "${empty_status}" "${skip_ls}" "${sha_raw}-dirty" "${sha_raw}"

assume_ls="$(mktemp)"
printf 'h verify-out/plain\0' > "${assume_ls}"
cmake_drop assume 0 "" "${empty_status}" "${assume_ls}" "${sha_raw}-dirty" "${sha_raw}"

args_on="$(cmake -DROOT="${ROOT}" -DMODE=args \
  -DIGNORE_TEXT="submodule.proof-sub.ignore dirty" \
  -DEXPECT_STATUS="status --porcelain=v1 -z --ignored --ignore-submodules=none" \
  -DEXPECT_CONFIG="-c status.showUntrackedFiles=all -c submodule.recurse=false -c submodule.proof-sub.ignore=none" \
  -DLABEL="args on" -P "${ROOT}/ci/selftest_git_status.cmake" 2>&1)" || true
args_sub="$(CIMPLENOTE_MUTATION=1 CIMPLENOTE_DISABLE_GIT_CHECKS=submodule \
  cmake -DROOT="${ROOT}" -DMODE=args \
  -DIGNORE_TEXT="submodule.proof-sub.ignore dirty" \
  -DEXPECT_STATUS="status --porcelain=v1 -z --ignored" \
  -DEXPECT_CONFIG="-c status.showUntrackedFiles=all -c submodule.recurse=false" \
  -DLABEL="args submodule off" -P "${ROOT}/ci/selftest_git_status.cmake" 2>&1)" || true
args_untracked="$(CIMPLENOTE_MUTATION=1 CIMPLENOTE_DISABLE_GIT_CHECKS=untracked-all \
  cmake -DROOT="${ROOT}" -DMODE=args \
  -DIGNORE_TEXT="" \
  -DEXPECT_STATUS="status --porcelain=v1 -z --ignored --ignore-submodules=none" \
  -DEXPECT_CONFIG="-c submodule.recurse=false" \
  -DLABEL="args untracked off" -P "${ROOT}/ci/selftest_git_status.cmake" 2>&1)" || true
args_ignored="$(CIMPLENOTE_MUTATION=1 CIMPLENOTE_DISABLE_GIT_CHECKS=ignored \
  cmake -DROOT="${ROOT}" -DMODE=args \
  -DIGNORE_TEXT="" \
  -DEXPECT_STATUS="status --porcelain=v1 -z --ignore-submodules=none" \
  -DEXPECT_CONFIG="-c status.showUntrackedFiles=all -c submodule.recurse=false" \
  -DLABEL="args ignored off" -P "${ROOT}/ci/selftest_git_status.cmake" 2>&1)" || true
if printf '%s\n' "${args_on}" | grep -q "PASS cmake git args args on" \
  && printf '%s\n' "${args_sub}" | grep -q "PASS cmake git args args submodule off" \
  && printf '%s\n' "${args_untracked}" | grep -q "PASS cmake git args args untracked off" \
  && printf '%s\n' "${args_ignored}" | grep -q "PASS cmake git args args ignored off"; then
  note_drop cmake-submodule 1
  note_drop cmake-untracked-all 1
  note_drop cmake-ignored 1
else
  echo "FAIL cmake args"
  echo "ON ${args_on}"
  echo "SUB ${args_sub}"
  echo "UNTRACKED ${args_untracked}"
  echo "IGNORED ${args_ignored}"
  note_drop cmake-submodule 0
  note_drop cmake-untracked-all 0
  note_drop cmake-ignored 0
fi
rm -f "${empty_status}" "${empty_ls}" "${tracked_status}" "${skip_ls}" "${assume_ls}"

echo "GIT FIXTURES killed ${mutation_killed}/${mutation_total}"
if [ "${mutation_killed}" -ne "${mutation_total}" ]; then
  echo "FAIL git mutation ${mutation_killed}/${mutation_total}"
  exit 1
fi

echo "PASS git status porcelain -z selftest"
