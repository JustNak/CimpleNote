#!/usr/bin/env bash
# run_bounded starts the child in its own session. A deadline sends TERM to
# that process group, then KILL after a 5 second grace. The timeout is the
# RUN_BOUNDED_TIMED_OUT flag. Exit status 124 from the child is not a timeout.

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
# shellcheck source=ci/runtime_checks.sh
source "${ROOT}/ci/runtime_checks.sh"

fail() {
  echo "FAIL run_bounded $*"
  exit 1
}

child="$(mktemp)"
cleanup() {
  rm -f "${child}"
  pkill -KILL -f 'sleep 317' 2>/dev/null || true
}
trap cleanup EXIT

cat > "${child}" << 'EOF'
#!/bin/bash
trap '' TERM
sleep 317 &
while true; do
  sleep 1
done
EOF
chmod +x "${child}"

start="$(date +%s)"
set +e
run_bounded 1 "${child}"
status=$?
set -e
end="$(date +%s)"
elapsed="$((end - start))"
if [ "${RUN_BOUNDED_TIMED_OUT}" -ne 1 ]; then
  fail "ignored-TERM flag=${RUN_BOUNDED_TIMED_OUT}"
fi
if [ "${status}" -ne 0 ]; then
  fail "ignored-TERM status=${status}"
fi
if [ "${elapsed}" -lt 4 ] || [ "${elapsed}" -ge 12 ]; then
  fail "ignored-TERM elapsed=${elapsed}"
fi
if ps -eo args | grep -F 'sleep 317' | grep -v grep >/dev/null; then
  fail "grandchild still running"
fi
echo "PASS run_bounded TERM-ignoring child and grandchild elapsed=${elapsed}"

set +e
run_bounded 5 true
status=$?
set -e
if [ "${RUN_BOUNDED_TIMED_OUT}" -ne 0 ] || [ "${status}" -ne 0 ]; then
  fail "true flag=${RUN_BOUNDED_TIMED_OUT} status=${status}"
fi
echo "PASS run_bounded true"

set +e
run_bounded 5 bash -c 'exit 124'
status=$?
set -e
if [ "${RUN_BOUNDED_TIMED_OUT}" -ne 0 ] || [ "${status}" -ne 124 ]; then
  fail "exit 124 flag=${RUN_BOUNDED_TIMED_OUT} status=${status}"
fi
echo "PASS run_bounded exit 124 is not a timeout"

echo "PASS run_bounded selftest"
