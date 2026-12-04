# Viva guide – questions every member should be able to answer

Each person built one part but must be able to explain the **whole** system.

## Phase 1 – foundation
* **What happens on a memory reference?** Bounds check → TLB → page-table walk → (fault) → physical address. `docs/ARCHITECTURE.md` §3.
* **Why a two-level page table?** Memory proportional to the touched regions, not to the address space: 215 KB instead of 19 MB for a sparse process. It costs one extra lookup and is bigger for tiny spaces.
* **Why tag TLB entries with the process id?** No flush on a context switch.
* **How is protection enforced?** A WRITE bit per page checked on *both* TLB hit and page-table walk; bounds check against the address-space size; violation → kill (or skip).
* **What must happen when a dirty page is evicted?** Written to the backing store before the frame is reused; TLB entry and PTE invalidated.
* **How do you know swapping is correct?** Each page has a header (pid, page, write count) verified on every access; integrity errors must be 0.
* **FIFO vs LRU?** FIFO ignores use and can show Belady's anomaly; LRU is a stack algorithm.

## Phase 2 – multiprogramming
* **Why does Clock exist?** True LRU needs a timestamp per access; Clock needs one reference bit and a hand.
* **Can Clock show Belady's anomaly?** Yes – `vmtc belady` demonstrates it.
* **Why is Optimal useful if it cannot be built?** It is the lower bound for any policy.
* **How do processes sleep during a page fault?** `fault_begin` / `fault_finish` are split; the process goes to Waiting, the device thread completes the I/O, the scheduler wakes the process.
* **Which semaphores are used?** `run_sem` per process, `yield_sem`, and the `go`/`done` pair for the device thread.
* **How is deadlock prevented?** Ranked locks: only strictly increasing rank → no circular wait. Checked at run time.
* **What is the livelock you found?** Fresh pages evicted before use; fixed by pinning until the retry.
* **Global vs local allocation?** Global: flexible, but a greedy process hurts others. Local: isolation, may waste frames.

## Phase 3 – thrashing control
* **Define the working set.** Distinct pages in the last Δ references.
* **How do you compute it cheaply?** Ring buffer + counters, O(1) per reference.
* **How do you detect thrashing?** Σ working sets > frames **and** system PFF above the high-water mark.
* **What does the controller do?** Admission control, suspend a process (victim rule), resume when pressure drops, quotas follow working sets.
* **Why a cool-down?** Hysteresis – the effect of an action takes a few samples to appear; without it the controller oscillates.
* **What do the graphs show?** Utilisation peaks at 3 processes (64 %), collapses to 9 % at 14 without control, stays ≈ 59 % with it.
* **Weaknesses?** Cannot fix cyclic scans larger than memory; needs tuning of thresholds; resumed processes warm up again.
* **How would you extend it?** Multiple CPUs, adaptive thresholds, replaying real traces.
