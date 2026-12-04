# Concurrency design

## 1. Threads

| Thread | Count | Job |
|--------|-------|-----|
| scheduler (main) | 1 | admits processes, runs the round-robin loop, hands the CPU out, applies load control |
| process | one per admitted process | executes its reference string (`cpu_burst`) when given the CPU |
| paging device | 1 | installs a page (`fault_finish`) when its disk I/O completes |

Only **one** of them runs simulated work at any moment; control is passed with semaphores, so every run is deterministic
(same seed → identical numbers) while the locking is still real and checked.

```mermaid
sequenceDiagram
    participant S as Scheduler
    participant P as Process thread
    participant D as Device thread
    S->>P: sem_post(run_sem)  (dispatch)
    P->>P: up to `quantum` references
    P->>D: page fault → pd_submit (queue, compute completion tick)
    P-->>S: sem_post(yield_sem)  (burst result = BLOCKED)
    Note over S: other processes run, or CPU idles to next event
    S->>D: sem_post(go)  (a request is due)
    D->>D: fault_finish() — maps the page under the MM lock
    D-->>S: sem_post(done)
    S->>S: process Waiting → Ready
```

## 2. Synchronisation primitives

| Primitive | Where | Purpose |
|-----------|-------|---------|
| `run_sem` (per process) | scheduler → process | "you have the CPU" |
| `yield_sem` | process → scheduler | "my burst is over" + result |
| `go`, `done` | scheduler ↔ device | hand a completed request to the device thread and wait until it is installed |
| ranked mutexes `klock_t` | all kernel structures | mutual exclusion (table below) |

## 3. Lock hierarchy and deadlock freedom

| Rank | Lock | Protects | Typical holder |
|------|------|----------|----------------|
| 1 | `proc` | process states, run queue | scheduler |
| 2 | `mm` | frame table, page tables, physical memory | MMU, fault handler |
| 3 | `tlb` | TLB entries | MMU (nested in `mm`) |
| 4 | `store`, `pdev` | swap pages, device queue | fault handler (write-back), device |
| 5 | `stats` | counters | any |
| 6 | `log` | event log | any |

**Claim:** no deadlock can occur on these locks.
**Argument:** a deadlock needs a cycle of threads each holding a lock the next one wants (Coffman's *circular wait*). Every
`klock_lock()` requires a rank strictly greater than the highest rank the thread already holds. Along any wait chain the
rank of the lock being waited for therefore strictly increases, so the chain cannot return to its start. `klock.c`
verifies the rule on every acquisition (`--strict-locks` aborts on a violation, the test-suite asserts zero violations),
and `make tsan` runs the free-running stress test under ThreadSanitizer without a single report.

The other three Coffman conditions (mutual exclusion, hold-and-wait, no pre-emption) are *not* removed – breaking the circular
wait is enough.

## 4. Races that the design avoids

| Hazard | Protection |
|--------|-----------|
| eviction of a page while its owner uses it | the whole translate-and-touch of one reference runs under the `mm` lock |
| stale TLB entry after eviction | `frame_evict()` invalidates the entry under `mm` → `tlb` |
| two faults picking the same victim | selection and reservation happen inside one `mm` critical section; the frame becomes INFLIGHT before the lock is released |
| victim written back after being reused | write-back happens inside `frame_evict()` before the frame is handed out (rule R-05) |
| quota read while another thread changes it | `quota` and `resident` are `_Atomic` |

## 5. Livelock found by testing — and its cure

With 2 frames and 4 processes the first version never finished: process A's page arrived, but before A was scheduled again
process B's fault evicted it; A faulted again … Every thread was busy, nobody progressed. Real kernels hold the frame
until the faulting instruction has completed. VMTC does the same: `fault_finish()` sets `frame.pinned`, the retried access
clears it, and `frame_evictable()` refuses pinned frames (rule R-06). Regression test: `tiny_memory_still_terminates`.

## 6. Process state machine

`proc_set_state()` is the **only** way to change a state; it validates the transition against the table in
`proc_state.c`, accounts the time spent in the old state (ready-wait, I/O-wait, suspended) and aborts on an illegal
transition. See the diagram in `docs/SRS.md`.

## 7. Testing concurrency

| Test | What it does |
|------|--------------|
| `test_concurrency` | 4 free-running threads, no scheduler, share 20 frames (global/local; FIFO/LRU/Clock); afterwards checks frame-table invariants, counters, zero integrity errors, zero lock violations |
| `test_klock` | ranked-lock rules |
| `test_sim` | full scheduler + device thread + process threads, determinism |
| `make tsan` | all of the above under ThreadSanitizer |

*Note:* the Optimal policy reads other processes' progress, so it is only used with the deterministic scheduler, not in the free-running stress test.
