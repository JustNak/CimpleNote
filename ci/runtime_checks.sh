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

# Dirty when git status --porcelain has a path other than verify-out/.
# Returns 0 when dirty, 1 when clean. Ignored files are not listed.
doctor_tree_is_dirty() {
  local root="$1"
  local line=""
  local path=""
  while IFS= read -r line; do
    if [ -z "${line}" ]; then
      continue
    fi
    path="${line:3}"
    case "${path}" in
      verify-out|verify-out/*)
        continue
        ;;
      *)
        return 0
        ;;
    esac
  done < <(git -C "${root}" status --porcelain)
  return 1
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
