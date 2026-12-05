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

# Dirty when git status --porcelain=v1 -z --ignored has a path that is not
# allowed, or when git ls-files -v -z shows skip-worktree (S) or
# assume-unchanged (lowercase tag) on a path that is not allowed. -z keeps
# spaces intact. Porcelain without -z quotes those paths, and a quoted
# verify-out path does not match the verify-out/ prefix.
# Allowed: verify-out/, plus the generated paths this repo gitignores so a
# configure is not dirty just because CMake created build/ or CI unpacked
# .qt/: build/, artifacts/, .qt/, and aqtinstall.log. Every other ignored
# path is dirty.
# Returns 0 when dirty, 1 when clean.
# A rename or copy is two NUL records; the original path is checked too.
# A git status or git ls-files error prints "FAIL doctor: git status failed"
# and returns dirty. The caller still prints the dirty FAIL line.
doctor_tree_is_dirty() {
  local root="$1"
  local entry=""
  local path=""
  local xy=""
  local tag=""
  local expect_orig=0
  local dirty=0
  local status_file=""
  local ls_file=""
  status_file="$(mktemp)"
  ls_file="$(mktemp)"
  if ! git -C "${root}" status --porcelain=v1 -z --ignored >"${status_file}"; then
    rm -f "${status_file}" "${ls_file}"
    echo "FAIL doctor: git status failed"
    return 0
  fi
  if ! git -C "${root}" ls-files -v -z >"${ls_file}"; then
    rm -f "${status_file}" "${ls_file}"
    echo "FAIL doctor: git status failed"
    return 0
  fi
  while IFS= read -r -d '' entry || [ -n "${entry}" ]; do
    if [ -z "${entry}" ]; then
      dirty=1
      continue
    fi
    if [ "${expect_orig}" -eq 1 ]; then
      path="${entry}"
      expect_orig=0
    else
      if [ "${#entry}" -lt 4 ]; then
        dirty=1
        continue
      fi
      xy="${entry:0:1}"
      path="${entry:3}"
      case "${xy}" in
        R|C) expect_orig=1 ;;
      esac
    fi
    case "${path}" in
      verify-out|verify-out/*|build|build/*|artifacts|artifacts/*|.qt|.qt/*|aqtinstall.log) ;;
      *) dirty=1 ;;
    esac
  done < "${status_file}"
  while IFS= read -r -d '' entry || [ -n "${entry}" ]; do
    if [ -z "${entry}" ] || [ "${#entry}" -lt 2 ] || [ "${entry:1:1}" != " " ]; then
      dirty=1
      continue
    fi
    tag="${entry:0:1}"
    path="${entry:2}"
    case "${path}" in
      verify-out|verify-out/*|build|build/*|artifacts|artifacts/*|.qt|.qt/*|aqtinstall.log) continue ;;
    esac
    # H is a normal cached file. S is skip-worktree. Lowercase is
    # assume-unchanged. Any other tag is dirty as well.
    if [ "${tag}" != "H" ]; then
      dirty=1
    fi
  done < "${ls_file}"
  rm -f "${status_file}" "${ls_file}"
  if [ "${expect_orig}" -eq 1 ] || [ "${dirty}" -eq 1 ]; then
    return 0
  fi
  return 1
}

# Run a command and return 124 when it is still alive after the limit.
# GNU timeout is used when it exists. macOS runners do not ship it.
run_bounded() {
  local seconds="$1"
  shift
  if command -v timeout >/dev/null 2>&1; then
    timeout "${seconds}s" "$@"
    return $?
  fi
  "$@" &
  local pid=$!
  local elapsed=0
  while kill -0 "${pid}" 2>/dev/null; do
    if [ "${elapsed}" -ge "${seconds}" ]; then
      kill "${pid}" 2>/dev/null || true
      wait "${pid}" 2>/dev/null || true
      return 124
    fi
    sleep 1
    elapsed=$((elapsed + 1))
  done
  wait "${pid}"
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
  if [ "${output}" != "CimpleNote smoke: shown title=CimpleNote" ]; then
    echo "FAIL --smoke output [${output}] expected [CimpleNote smoke: shown title=CimpleNote]"
    failed=1
  fi
  return "${failed}"
}

# --version is handled by QCoreApplication before any platform plugin.
check_version_without_display() {
  local app="$1"
  local status=0
  local errexit=0
  case $- in
    *e*) errexit=1 ;;
  esac
  set +e
  QT_QPA_PLATFORM=not-a-platform "${app}" --version >/dev/null
  status=$?
  if [ "${errexit}" -eq 1 ]; then
    set -e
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
