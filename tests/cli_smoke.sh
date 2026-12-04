#!/bin/sh
# Smoke test of the command line interface: every command must run and exit 0.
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
run belady
run run --workload=mixed --refs-per-proc=1500
run run --workload=protection --refs-per-proc=1500 --violation=skip
run run --workload=thrash --refs-per-proc=1500 --policy=clock --alloc=local
run run --workload-file=workloads/mixed.wl --refs-per-proc=1500
run thrash
run experiment belady --out=/tmp/vmtc_smoke
run experiment pagetables --out=/tmp/vmtc_smoke
# errors must be reported, not crash
printf '  %-62s' "unknown option is rejected"
if "$BIN" --quiet --nonsense >/dev/null 2>&1; then echo FAILED; fail=1; else echo ok; fi
printf '  %-62s' "unknown policy is rejected"
if "$BIN" --quiet trace --policy=random >/dev/null 2>&1; then echo FAILED; fail=1; else echo ok; fi
if [ "$fail" -eq 0 ]; then echo "CLI SMOKE TEST PASSED"; else echo "CLI SMOKE TEST FAILED"; exit 1; fi
