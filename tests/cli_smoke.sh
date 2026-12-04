#!/bin/sh
# Smoke test of the command line interface (foundation commands).
BIN=${1:-bin/vmtc}
fail=0
run() {
  printf '  %-62s' "$*"
  if "$BIN" --quiet --no-color "$@" >/dev/null 2>&1; then echo ok; else echo FAILED; fail=1; fi
}
echo "command line smoke test"
run help
run info
run trace
run trace --compare
run trace --refs "1 2 3 4 1 2 5 1 2 3 4 5" --frames 4 --policy fifo
printf '  %-62s' "unknown option is rejected"
if "$BIN" --quiet --nonsense >/dev/null 2>&1; then echo FAILED; fail=1; else echo ok; fi
[ $fail -eq 0 ] && echo "CLI SMOKE TEST PASSED" || { echo "CLI SMOKE TEST FAILED"; exit 1; }
