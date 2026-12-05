#!/usr/bin/env bash
# Launch, doctor, drive, and cleanup for the CimpleNote window.
# Evidence is verify-out/<HEAD>/ and is kept. A dirty tree never creates that
# directory. Cleanup kills only PIDs this script started and recorded.

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
cd "${ROOT}"

PREFIX="${CMAKE_PREFIX_PATH:-${HOME}/Qt/6.12.1/gcc_64}"
export CMAKE_PREFIX_PATH="${PREFIX}"
export LD_LIBRARY_PATH="${PREFIX}/lib${LD_LIBRARY_PATH:+:${LD_LIBRARY_PATH}}"
export QT_QPA_PLATFORM="${QT_QPA_PLATFORM:-offscreen}"
if [ -z "${QT_QPA_FONTDIR:-}" ] && [ -d /usr/share/fonts/truetype/dejavu ]; then
  export QT_QPA_FONTDIR=/usr/share/fonts/truetype/dejavu
fi
# fontconfig keeps the system default unless FONTCONFIG_FILE lists only the
# Latin face directory. QT_QPA_FONTDIR alone does not change that cache.
if [ "$(uname -s)" = "Linux" ] && [ -z "${FONTCONFIG_FILE:-}" ] && [ -n "${QT_QPA_FONTDIR:-}" ]; then
  font_conf="$(mktemp)"
  font_cache="$(mktemp -d)"
  printf '%s\n' \
    '<?xml version="1.0"?>' \
    '<!DOCTYPE fontconfig SYSTEM "urn:fontconfig:fonts.dtd">' \
    '<fontconfig>' \
    "  <dir>${QT_QPA_FONTDIR}</dir>" \
    "  <cachedir>${font_cache}</cachedir>" \
    '</fontconfig>' \
    > "${font_conf}"
  export FONTCONFIG_FILE="${font_conf}"
fi

# shellcheck source=ci/runtime_checks.sh
source "${ROOT}/ci/runtime_checks.sh"

LOG="$(mktemp)"
EVIDENCE=""
# PIDs this script backgrounded. Smoke and ctest are waited on, so this stays empty.
PIDS=()
APP="${ROOT}/build/linux-debug/src/app/CimpleNote"
HEAD=""

log() {
  printf '%s\n' "$*" | tee -a "${LOG}"
}

cleanup() {
  local status=$?
  set +e
  local pid=""
  if [ "${#PIDS[@]}" -gt 0 ]; then
    for pid in "${PIDS[@]}"; do
      if [ -n "${pid}" ] && kill -0 "${pid}" 2>/dev/null; then
        kill "${pid}" 2>/dev/null || true
        wait "${pid}" 2>/dev/null || true
      fi
    done
  fi
  if [ -n "${EVIDENCE}" ] && [ -d "${EVIDENCE}" ]; then
    {
      echo "===== ls -la ${EVIDENCE} after cleanup ====="
      ls -la "${EVIDENCE}"
    } | tee -a "${LOG}" >/dev/null
    cp "${LOG}" "${EVIDENCE}/transcript.txt"
    echo "===== ls -la ${EVIDENCE} after cleanup ====="
    ls -la "${EVIDENCE}"
  fi
  rm -f "${LOG}"
  exit "${status}"
}
trap cleanup EXIT

doctor() {
  local failed=0
  local version_output=""
  local version_status=0
  local expected=""
  local qt=""
  local report=""
  local check_status=0
  if [ ! -x "${APP}" ]; then
    log "FAIL doctor: binary does not exist: ${APP}"
    return 1
  fi
  log "doctor: binary exists: ${APP}"
  set +e
  version_output="$("${APP}" --version 2>"${LOG}.version.err")"
  version_status=$?
  set -e
  log "doctor: --version status=${version_status} stdout=${version_output}"
  if [ -s "${LOG}.version.err" ]; then
    log "doctor: --version stderr:"
    tee -a "${LOG}" <"${LOG}.version.err"
  fi
  rm -f "${LOG}.version.err"
  if [[ "${version_output}" =~ ^CimpleNote\ (6\.12\.[0-9]+)\ git\  ]]; then
    qt="${BASH_REMATCH[1]}"
  else
    log "FAIL doctor: --version is not Qt 6.12.x: [${version_output}]"
    failed=1
  fi
  expected="CimpleNote ${qt} git ${HEAD}"
  set +e
  report="$(check_version_line "${version_output}" "${version_status}" "${expected}")"
  check_status=$?
  set -e
  if [ -n "${report}" ]; then
    printf '%s\n' "${report}" | tee -a "${LOG}"
  fi
  if [ "${check_status}" -ne 0 ]; then
    failed=1
  fi
  set +e
  report="$(check_version_without_display "${APP}")"
  check_status=$?
  set -e
  if [ -n "${report}" ]; then
    printf '%s\n' "${report}" | tee -a "${LOG}"
  fi
  if [ "${check_status}" -ne 0 ]; then
    failed=1
  fi
  return "${failed}"
}

set +e
dirty_report="$(doctor_tree_is_dirty "${ROOT}" 2>&1)"
dirty_status=$?
set -e
if [ -n "${dirty_report}" ]; then
  log "${dirty_report}"
fi
if [ "${dirty_status}" -eq 0 ]; then
  log "FAIL doctor: working tree is dirty"
  set +e
  HEAD="$(git -C "${ROOT}" rev-parse HEAD 2>/dev/null)"
  set -e
  if [ -n "${HEAD}" ] && [ -e "${ROOT}/verify-out/${HEAD}" ]; then
    log "FAIL doctor wrote verify-out/${HEAD} from a dirty tree"
  fi
  exit 1
fi
set +e
HEAD="$(git -C "${ROOT}" rev-parse HEAD 2>/dev/null)"
head_status=$?
set -e
if [ "${head_status}" -ne 0 ] || [ -z "${HEAD}" ]; then
  log "FAIL doctor: git status failed"
  log "FAIL doctor: working tree is dirty"
  exit 1
fi

log "code head ${HEAD}"
log "fresh build dir ${ROOT}/build/linux-debug"
rm -rf "${ROOT}/build/linux-debug"
log "cmake configure linux-debug"
set +e
cmake --preset linux-debug
configure_status=$?
log "cmake build linux-debug"
cmake --build --preset linux-debug
build_status=$?
set -e
log "configure_status=${configure_status}"
log "build_status=${build_status}"

if [ ! -x "${APP}" ]; then
  log "FAIL doctor: binary does not exist: ${APP}"
  exit 1
fi
if [ "${configure_status}" -ne 0 ]; then
  log "FAIL doctor: cmake configure exited ${configure_status}"
  exit 1
fi
if [ "${build_status}" -ne 0 ]; then
  log "FAIL doctor: cmake --build exited ${build_status}"
  exit 1
fi

if ! doctor; then
  log "FAIL doctor"
  exit 1
fi

EVIDENCE="${ROOT}/verify-out/${HEAD}"
mkdir -p "${EVIDENCE}"
export CIMPLENOTE_ARTIFACT_DIR="${EVIDENCE}"

set +e
version_output="$("${APP}" --version 2>"${EVIDENCE}/version.err")"
version_status=$?
set -e
{
  echo "status=${version_status}"
  echo "stdout=${version_output}"
  echo "stderr:"
  cat "${EVIDENCE}/version.err"
} >"${EVIDENCE}/version.txt"

log "CimpleNote --smoke"
set +e
run_bounded 30 "${APP}" --smoke >"${EVIDENCE}/smoke.out" 2>"${EVIDENCE}/smoke.err"
smoke_status=$?
set -e
smoke_output="$(cat "${EVIDENCE}/smoke.out")"
rm -f "${EVIDENCE}/smoke.out"
if [ "${RUN_BOUNDED_TIMED_OUT}" -eq 1 ]; then
  log "FAIL --smoke timed out"
  log "doctor: rerun after failed drive"
  if ! doctor; then
    log "FAIL doctor: rerun after failed drive did not pass"
  fi
  exit 1
fi
{
  echo "status=${smoke_status}"
  echo "stdout=${smoke_output}"
  echo "stderr:"
  cat "${EVIDENCE}/smoke.err"
} >"${EVIDENCE}/smoke.txt"
log "smoke_status=${smoke_status}"
log "smoke_stdout=${smoke_output}"
set +e
report="$(check_smoke_line "${smoke_output}" "${smoke_status}")"
check_status=$?
set -e
if [ -n "${report}" ]; then
  printf '%s\n' "${report}" | tee -a "${LOG}"
fi
if [ "${check_status}" -ne 0 ]; then
  log "FAIL drive: --smoke"
  log "doctor: rerun after failed drive"
  if ! doctor; then
    log "FAIL doctor: rerun after failed drive did not pass"
  fi
  exit 1
fi

log "ctest linux-debug"
set +e
ctest --preset linux-debug --output-on-failure --verbose >"${EVIDENCE}/ctest.txt" 2>&1
ctest_status=$?
set -e
log "ctest_status=${ctest_status}"
log "----- version.txt -----"
tee -a "${LOG}" <"${EVIDENCE}/version.txt"
log "----- smoke.txt -----"
tee -a "${LOG}" <"${EVIDENCE}/smoke.txt"
log "----- ctest.txt -----"
tee -a "${LOG}" <"${EVIDENCE}/ctest.txt"
if [ "${ctest_status}" -ne 0 ]; then
  log "FAIL drive: ctest exited ${ctest_status}"
  log "doctor: rerun after failed drive"
  if ! doctor; then
    log "FAIL doctor: rerun after failed drive did not pass"
  fi
  exit 1
fi

if [ ! -s "${EVIDENCE}/tst_smoke.png" ]; then
  log "FAIL missing tst_smoke.png"
  exit 1
fi
if [ ! -s "${EVIDENCE}/tst_smoke_screen.png" ]; then
  log "FAIL missing tst_smoke_screen.png"
  exit 1
fi
log "doctor and drive passed"
