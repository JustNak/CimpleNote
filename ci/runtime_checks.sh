# Shared checks for the Linux, macOS, and sanitizer jobs and for Doctor.
# Source this file. It does not exit the caller.

first_executable() {
  local root="$1"
  local name="$2"
  local candidate=""
  while IFS= read -r candidate; do
    if [ -n "${candidate}" ] && [ -x "${candidate}" ]; then
      printf '%s\n' "${candidate}"
      return 0
    fi
  done < <(find "${root}" -type f -name "${name}")
}

# A git check is on unless the mutation selftest drops it.
# CIMPLENOTE_DISABLE_GIT_CHECKS is ignored unless CIMPLENOTE_MUTATION=1.
git_check_enabled() {
  local name="$1"
  if [ "${CIMPLENOTE_MUTATION:-}" != "1" ]; then
    return 0
  fi
  local disabled="${CIMPLENOTE_DISABLE_GIT_CHECKS:-}"
  case ",${disabled}," in
    *",${name},"*) return 1 ;;
  esac
  return 0
}

# Write porcelain and ls-files bytes. Sets:
#   GIT_CAPTURE_STATUS_RC, GIT_CAPTURE_LS_RC
#   GIT_CAPTURE_STATUS_ERR_TEXT, GIT_CAPTURE_LS_ERR_TEXT
# Exempt prefixes apply only to untracked and ignored paths. A tracked
# change, rename, skip-worktree bit, or assume-unchanged bit is dirty
# anywhere, including under verify-out/, build/, artifacts/, .qt/, and
# aqtinstall.log. Ignored editor files (.vscode/, .idea/, *.user) are not
# exempt and stay dirty. stderr or a non-zero exit fails closed.
capture_git_records() {
  local root="$1"
  local status_file="$2"
  local ls_file="$3"
  local -a configs=()
  local line=""
  local key=""
  local status_err=""
  local ls_err=""
  configs+=(-c submodule.recurse=false)
  if git_check_enabled untracked-all; then
    configs=(-c status.showUntrackedFiles=all "${configs[@]}")
  fi
  if git_check_enabled submodule; then
    while IFS= read -r line; do
      if [ -z "${line}" ]; then
        continue
      fi
      key="${line%% *}"
      key="${key%.ignore}"
      configs+=(-c "${key}.ignore=none")
    done < <(git -C "${root}" config --get-regexp '^submodule\..*\.ignore$' 2>/dev/null || true)
  fi
  status_err="$(mktemp)"
  ls_err="$(mktemp)"
  GIT_CAPTURE_STATUS_RC=0
  GIT_CAPTURE_LS_RC=0
  local -a status_cmd=(status --porcelain=v1 -z)
  if git_check_enabled ignored; then
    status_cmd+=(--ignored)
  fi
  if git_check_enabled submodule; then
    status_cmd+=(--ignore-submodules=none)
  fi
  git -C "${root}" "${configs[@]}" "${status_cmd[@]}" >"${status_file}" 2>"${status_err}" || GIT_CAPTURE_STATUS_RC=$?
  git -C "${root}" "${configs[@]}" ls-files -v -z >"${ls_file}" 2>"${ls_err}" || GIT_CAPTURE_LS_RC=$?
  GIT_CAPTURE_STATUS_ERR_TEXT="$(cat "${status_err}")"
  GIT_CAPTURE_LS_ERR_TEXT="$(cat "${ls_err}")"
  rm -f "${status_err}" "${ls_err}"
}

path_is_exempt() {
  case "$1" in
    verify-out|verify-out/*|build|build/*|artifacts|artifacts/*|.qt|.qt/*|aqtinstall.log) return 0 ;;
  esac
  return 1
}

# Returns 0 when dirty, 1 when clean.
# A git status or git ls-files error, or any stderr, prints
# "FAIL doctor: git status failed" and returns dirty.
doctor_tree_is_dirty() {
  local root="$1"
  local status_file=""
  local ls_file=""
  local entry=""
  local path=""
  local xy=""
  local tag=""
  local expect_orig=0
  local dirty=0
  local tracked=0
  status_file="$(mktemp)"
  ls_file="$(mktemp)"
  capture_git_records "${root}" "${status_file}" "${ls_file}"
  local git_failed=0
  if git_check_enabled exit; then
    if [ "${GIT_CAPTURE_STATUS_RC}" -ne 0 ] || [ "${GIT_CAPTURE_LS_RC}" -ne 0 ]; then
      git_failed=1
    fi
  fi
  if git_check_enabled stderr; then
    if [ -n "${GIT_CAPTURE_STATUS_ERR_TEXT}" ] || [ -n "${GIT_CAPTURE_LS_ERR_TEXT}" ]; then
      git_failed=1
    fi
  fi
  if [ "${git_failed}" -eq 1 ]; then
    rm -f "${status_file}" "${ls_file}"
    echo "FAIL doctor: git status failed"
    return 0
  fi
  while IFS= read -r -d '' entry || [ -n "${entry}" ]; do
    tracked=0
    if [ -z "${entry}" ]; then
      dirty=1
      continue
    fi
    if [ "${expect_orig}" -eq 1 ]; then
      path="${entry}"
      expect_orig=0
      tracked=1
    else
      if [ "${#entry}" -lt 4 ]; then
        dirty=1
        continue
      fi
      xy="${entry:0:2}"
      path="${entry:3}"
      case "${xy}" in
        R?|C?) expect_orig=1 ;;
      esac
      if [ "${xy}" = "??" ] || [ "${xy}" = "!!" ]; then
        tracked=0
      else
        tracked=1
      fi
    fi
    if [ "${tracked}" -eq 1 ] && git_check_enabled exempt-tracked; then
      dirty=1
      continue
    fi
    if ! path_is_exempt "${path}"; then
      dirty=1
    fi
  done < "${status_file}"
  while IFS= read -r -d '' entry || [ -n "${entry}" ]; do
    if [ -z "${entry}" ] || [ "${#entry}" -lt 3 ] || [ "${entry:1:1}" != " " ]; then
      dirty=1
      continue
    fi
    tag="${entry:0:1}"
    if [ "${tag}" = "H" ]; then
      continue
    fi
    if [ "${tag}" = "S" ]; then
      if git_check_enabled skip; then
        dirty=1
      fi
      continue
    fi
    case "${tag}" in
      [a-z])
        if git_check_enabled assume; then
          dirty=1
        fi
        ;;
      *) dirty=1 ;;
    esac
  done < "${ls_file}"
  rm -f "${status_file}" "${ls_file}"
  if [ "${expect_orig}" -eq 1 ] || [ "${dirty}" -eq 1 ]; then
    return 0
  fi
  return 1
}

# Run a command in its own session and process group.
# On the deadline, send TERM to the group, then KILL after a 5 second grace.
# RUN_BOUNDED_TIMED_OUT is 1 when the deadline fired. Callers must read that
# flag. A child that exits 124 is not a timeout. Do not invoke this inside
# $(...), which would discard the flag.
run_bounded() {
  local seconds="$1"
  shift
  RUN_BOUNDED_TIMED_OUT=0
  python3 -c 'import os, sys; os.setsid(); os.execvp(sys.argv[1], sys.argv[1:])' "$@" &
  local pid=$!
  local elapsed=0
  # Poll the leader, not the group. setsid() runs after the process starts,
  # so the group id is not the pid for a few milliseconds.
  while kill -0 "${pid}" 2>/dev/null; do
    if [ "${elapsed}" -ge "${seconds}" ]; then
      RUN_BOUNDED_TIMED_OUT=1
      kill -TERM -"${pid}" 2>/dev/null || true
      local grace=0
      while [ "${grace}" -lt 5 ]; do
        if ! kill -0 -"${pid}" 2>/dev/null; then
          break
        fi
        sleep 1
        grace=$((grace + 1))
      done
      # The leader may have exited on TERM while a grandchild stayed in the
      # group. KILL the group either way.
      kill -KILL -"${pid}" 2>/dev/null || true
      wait "${pid}" 2>/dev/null || true
      return 0
    fi
    sleep 1
    elapsed=$((elapsed + 1))
  done
  local status=0
  wait "${pid}" 2>/dev/null || status=$?
  return "${status}"
}

# Print every failing --version assertion. Return 0 only when all pass.
check_version_line() {
  local output="$1"
  local status="$2"
  local expected="$3"
  local failed=0
  local sha="${output##* git }"
  if [ "${status}" -ne 0 ]; then
    echo "FAIL --version exit status ${status}"
    failed=1
  fi
  if [ "${sha}" = "unknown" ]; then
    echo "FAIL doctor: --version git SHA is unknown"
    failed=1
  fi
  case "${sha}" in
    *-dirty*)
      echo "FAIL doctor: --version git SHA carries a dirty marker"
      failed=1
      ;;
  esac
  if [ "${output}" != "${expected}" ]; then
    echo "FAIL --version output [${output}] expected [${expected}]"
    failed=1
  fi
  return "${failed}"
}

check_smoke_line() {
  local output="$1"
  local status="$2"
  local failed=0
  if [ "${status}" -ne 0 ]; then
    echo "FAIL --smoke exit status ${status}"
    failed=1
  fi
  if [ "${output}" != "CimpleNote smoke: shown title=Untitled - CimpleNote" ]; then
    echo "FAIL --smoke output [${output}] expected [CimpleNote smoke: shown title=Untitled - CimpleNote]"
    failed=1
  fi
  return "${failed}"
}

# --version is handled by QCoreApplication before any platform plugin.
# The deadline is the same 30 second bound as the other probes. A hang sets
# RUN_BOUNDED_TIMED_OUT and prints the timed-out line.
check_version_without_display() {
  local app="$1"
  local status=0
  local errexit=0
  case $- in
    *e*) errexit=1 ;;
  esac
  set +e
  run_bounded 30 env QT_QPA_PLATFORM=not-a-platform "${app}" --version >/dev/null
  status=$?
  if [ "${errexit}" -eq 1 ]; then
    set -e
  fi
  if [ "${RUN_BOUNDED_TIMED_OUT}" -eq 1 ]; then
    echo "FAIL --version needs a display (platform not-a-platform timed out)"
    return 1
  fi
  if [ "${status}" -ne 0 ]; then
    echo "FAIL --version needs a display (platform not-a-platform exit ${status})"
    return 1
  fi
  return 0
}

check_native_cocoa_log() {
  local errfile="$1"
  if [ ! -f "${errfile}" ] || ! grep -qx "platformName=cocoa" "${errfile}"; then
    echo "FAIL native cocoa log missing platformName=cocoa"
    return 1
  fi
  return 0
}
