#!/usr/bin/env bash
# Launch, doctor, drive the window feature, record evidence, then clean up
# without deleting verify-out/.
set -euo pipefail

root="$(git rev-parse --show-toplevel)"
cd "${root}"

prefix="${CMAKE_PREFIX_PATH:-${HOME}/Qt/6.12.1/gcc_64}"
export CMAKE_PREFIX_PATH="${prefix}"
export LD_LIBRARY_PATH="${prefix}/lib${LD_LIBRARY_PATH:+:${LD_LIBRARY_PATH}}"
export QT_QPA_PLATFORM=offscreen

sha="$(git rev-parse HEAD)"
evidence="${root}/verify-out/${sha}"
mkdir -p "${evidence}"
transcript="${evidence}/transcript.txt"
pidfile="${evidence}/cimplenote.pid"
: > "${transcript}"

log() {
  printf '%s\n' "$*" | tee -a "${transcript}"
}

run_to() {
  local outfile="$1"
  shift
  log "+ $*"
  set +e
  "$@" >"${outfile}.stdout" 2>"${outfile}.stderr"
  local status=$?
  set -e
  printf 'exit=%s\n' "${status}" | tee -a "${transcript}" "${outfile}" >/dev/null
  {
    echo "command: $*"
    echo "exit=${status}"
    echo "--- stdout ---"
    cat "${outfile}.stdout"
    echo "--- stderr ---"
    cat "${outfile}.stderr"
  } | tee -a "${transcript}" > "${outfile}"
  rm -f "${outfile}.stdout" "${outfile}.stderr"
  return "${status}"
}

cleanup() {
  local status=$?
  if [[ -f "${pidfile}" ]]; then
    local pid
    pid="$(cat "${pidfile}")"
    if [[ -n "${pid}" ]] && kill -0 "${pid}" 2>/dev/null; then
      log "cleanup: kill ${pid}"
      kill "${pid}" 2>/dev/null || true
      wait "${pid}" 2>/dev/null || true
    fi
    rm -f "${pidfile}"
  fi
  log "cleanup: evidence kept at ${evidence}"
  log "--- verify-out listing after cleanup ---"
  ls -la "${evidence}" | tee -a "${transcript}"
  exit "${status}"
}
trap cleanup EXIT

log "prefix=${prefix}"
log "sha=${sha}"
log "evidence=${evidence}"

log "=== Launch: configure and build linux-debug ==="
cmake --preset linux-debug 2>&1 | tee -a "${transcript}"
cmake --build --preset linux-debug 2>&1 | tee -a "${transcript}"

app="${root}/build/linux-debug/src/app/CimpleNote"
tst="${root}/build/linux-debug/tests/tst_smoke"

log "=== Launch: offscreen --smoke ==="
run_to "${evidence}/smoke.txt" timeout 30s "${app}" --smoke

log "=== Doctor ==="
if [[ ! -x "${app}" ]]; then
  log "FAIL doctor: CimpleNote binary missing at ${app}"
  exit 1
fi
log "PASS doctor: binary exists ${app}"
run_to "${evidence}/version.txt" "${app}" --version
version_block="$(sed -n '/^--- stdout ---$/,/^--- stderr ---$/{/^--- /d;p;}' "${evidence}/version.txt")"
version_line="${version_block%%$'\n'*}"
version_line="${version_line//$'\r'/}"
log "version_line=${version_line}"
head_sha="$(git rev-parse HEAD)"
if [[ ! "${version_line}" =~ ^CimpleNote\ 6\.12\.[0-9]+\ git\ [0-9a-fA-F]{40}$ ]]; then
  log "FAIL doctor: --version [${version_line}] is not Qt 6.12.x plus a git SHA"
  exit 1
fi
version_sha="${version_line##* }"
if [[ "${version_sha}" != "${head_sha}" ]]; then
  log "FAIL doctor: --version git SHA ${version_sha} does not match HEAD ${head_sha}"
  exit 1
fi
log "PASS doctor: Qt 6.12.x and git SHA matches HEAD"

log "=== Drive: window via tst_smoke ==="
export CIMPLENOTE_ARTIFACT_DIR="${evidence}"
if [[ -z "${CIMPLENOTE_FONT_FILE:-}" && -f /usr/share/fonts/truetype/dejavu/DejaVuSans.ttf ]]; then
  export CIMPLENOTE_FONT_FILE=/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf
fi
log "CIMPLENOTE_FONT_FILE=${CIMPLENOTE_FONT_FILE:-}"
run_to "${evidence}/ctest.txt" ctest --preset linux-debug --output-on-failure --verbose

if [[ ! -s "${evidence}/tst_smoke.png" ]]; then
  log "FAIL drive: missing ${evidence}/tst_smoke.png"
  exit 1
fi
if [[ ! -s "${evidence}/tst_smoke_screen.png" ]]; then
  log "FAIL drive: missing ${evidence}/tst_smoke_screen.png"
  exit 1
fi
log "PASS drive: window feature wrote tst_smoke.png and tst_smoke_screen.png"
log "binary under test was ${tst}"
