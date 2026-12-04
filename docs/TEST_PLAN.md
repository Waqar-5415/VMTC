# Test plan and results

## How to run

```
make test        # 12 unit / integration test programs
make smoke       # command-line smoke test
make tsan        # all tests under ThreadSanitizer (data races)
make asan        # all tests under AddressSanitizer + UBSan (memory errors)
make memcheck    # valgrind leak check of a trace run
```

## Test programs

| Program | Area | Highlights |
|---------|------|-----------|
| `test_pagetable` | page tables | lazy leaves, read-only region, 99 % memory saving on sparse space |
| `test_tlb` | TLB | hit/miss, LRU replacement, invalidation, flush, disabled TLB |
| `test_mmu` | MMU | demand paging, protection (also through the TLB), segmentation fault, offset preserved |
| `test_policy` | FIFO, LRU | textbook counts 15/12, Belady's anomaly, LRU monotone |
| `test_policy_adv` | Clock, Optimal | OPT = 9 on the textbook string, OPT never loses on 12 random traces, second-chance example, LRU's loop worst case |
| `test_integrity` | swapping | 6 000-reference random read/write runs under every policy / table type / TLB size / frame count; a deliberately corrupted page **is** detected |
| `test_klock` | locks | ascending order allowed, violations counted |
| `test_options` | options | validation, command-line parsing, defaults |
| `test_workload` | generator | determinism, address-space and read-only rules, patterns, file parsing |
| `test_sim` | whole system | every policy, global/local, determinism, flat = two-level behaviour, sparse saving, protection kill/skip, disk latency, 2-frame livelock regression |
| `test_concurrency` | threads | 4 free-running threads share 20 frames; frame-table invariants |
| `test_thrashing` | monitor + controller | working-set measurement, detection and cure, admission control, no action when memory suffices, all victim rules, determinism, no lock violations |

## Results

All 12 programs pass; `make smoke` passes (13 commands + 2 error cases); `make tsan` and `make asan` report nothing.

## Bugs the tests found (and the fixes)

| Bug | Found by | Fix |
|-----|----------|-----|
| double free of the reference array | first trace run | the process owns the array |
| step table overflowed a 12-column helper | AddressSanitizer | at most 8 frame columns are drawn |
| **livelock** with too few frames | `tiny_memory_still_terminates` hung | pin freshly loaded frames until the access is retried |
| Optimal evicted a page that had just been loaded | review of `next_use` | `fault_finish` sets `next_use` to "needed now" |
| a header called `sched.h` shadowed the system header | compile error | renamed `scheduler.h` |
