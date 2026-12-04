# Software Requirements Specification (SRS)

**System:** VMTC – Virtual Memory Manager with Thrashing Control and Working-Set Model
**Kind:** user-space simulator of an operating-system memory manager (C11, POSIX threads)

## 1. Purpose and scope

VMTC simulates the part of an operating system that gives every process a large private address space on top of a small
physical memory. It implements demand paging, four page-replacement policies, a TLB, memory protection, a
multiprogrammed CPU scheduler, a simulated paging disk, and a controller that detects and cures **thrashing**.

*In scope:* paging, single- and two-level page tables, software TLB, FIFO / LRU / Clock / Optimal, global and local frame
allocation, thrashing detection (page-fault frequency and working set), load control, workload generation, logging,
performance analysis.
*Out of scope:* modifying a real kernel, real MMU hardware, segmentation, file-system level swapping.

## 2. Definitions

| Term | Meaning |
|------|---------|
| Page / frame | fixed-size block of virtual / physical memory (4 KiB) |
| PTE | page table entry: frame number + valid, write, dirty, reference, in-flight bits |
| Page fault | access to a page that is not resident |
| Working set W(t,Δ) | distinct pages a process referenced in its last Δ references |
| PFF | page-fault frequency = faults / references in a sampling interval |
| Thrashing | the system spends more time paging than executing; CPU utilisation collapses |
| Tick | unit of simulated time; one memory reference costs one tick |

## 3. Functional requirements

| ID | Requirement | Verified by |
|----|-------------|-------------|
| FR-01 | The system shall translate 32-bit virtual addresses to physical addresses by splitting them into page number and offset. | `test_mmu` |
| FR-02 | The system shall support a single-level and a two-level page table, selectable at run time. | `test_pagetable`, `test_sim` |
| FR-03 | The system shall maintain a frame table recording owner, page, load order and last use of every physical frame. | `test_mmu`, `test_concurrency` |
| FR-04 | The system shall provide a software TLB that caches translations and reports hit and miss counts. | `test_tlb`, `test_mmu` |
| FR-05 | The system shall load pages on demand and run a page-fault handler that reserves a frame, evicts a victim if needed, and writes a dirty victim back before reuse. | `test_integrity` |
| FR-06 | The system shall provide FIFO, LRU, Clock (second chance) and Optimal replacement as interchangeable policies. | `test_policy`, `test_policy_adv` |
| FR-07 | The system shall support global and local frame allocation. | `test_sim`, `test_concurrency` |
| FR-08 | The system shall simulate a paging device with read and write latency and complete page-ins asynchronously. | `test_sim` |
| FR-09 | The system shall run several processes concurrently as threads under a round-robin CPU scheduler with the states New, Ready, Running, Waiting, Suspended and Terminated. | `test_sim` |
| FR-10 | The system shall reject invalid accesses: write to a read-only page, and access outside the address space. | `test_mmu`, `test_sim` |
| FR-11 | The system shall measure per-process working-set size and system page-fault frequency at fixed intervals. | `test_thrashing` |
| FR-12 | The system shall detect thrashing from the working-set demand and the page-fault frequency. | `test_thrashing` |
| FR-13 | The system shall recover from thrashing automatically by suspending processes and resuming them when memory pressure drops, and shall control the admission of new processes. | `test_thrashing` |
| FR-14 | The system shall generate reproducible workloads (sequential, loop, random, locality, Zipf) from presets or workload files. | `test_workload` |
| FR-15 | The system shall log events with simulated timestamps and report per-process and system statistics. | `cli_smoke.sh` |
| FR-16 | The system shall run the performance studies of the proposal and export their results as CSV, graphs and an HTML dashboard. | `make report` |

## 4. Non-functional requirements

| ID | Requirement |
|----|-------------|
| NFR-01 | **Correctness of swapping.** Every page access shall verify (owner, page number, write count) that the right data is in the right frame; the number of integrity errors shall be zero. |
| NFR-02 | **Thread safety.** Shared kernel structures shall be protected by mutexes and semaphores and shall be free of data races (clean under ThreadSanitizer). |
| NFR-03 | **Deadlock freedom.** All locks shall be acquired in a fixed global order, checked at run time. |
| NFR-04 | **Reproducibility.** The same seed and options shall always give identical results. |
| NFR-05 | **Portability.** Standard C11 and POSIX only; builds with GCC on Linux without external libraries. |
| NFR-06 | **Extensibility.** A new policy, command, option or observer shall be addable by adding one source file. |
| NFR-07 | **Usability.** Colour terminal interface, `help` for every option, clear error messages. |

## 5. System rules

| ID | Rule |
|----|------|
| R-01 | A process may only touch pages inside its own address space; any other access is a segmentation fault. |
| R-02 | The first `ro_pages` pages of a process are read-only; a write to them is a protection violation. |
| R-03 | On a protection violation or segmentation fault the memory manager kills the offending process (or, in `skip` mode, drops the access). Other processes are unaffected. |
| R-04 | A page becomes resident only through the page-fault handler; no other code maps pages. |
| R-05 | A dirty victim shall be written to the backing store **before** its frame is reused. |
| R-06 | A frame that is being filled (in-flight) or that has just been paged in and not yet used (pinned) shall never be chosen as a victim. This prevents livelock. |
| R-07 | Evicting a page shall invalidate its TLB entry and clear its valid bit atomically with respect to other threads. |
| R-08 | Locks are acquired in the order proc → mm → tlb → store → stats → log; a thread never requests a lock of lower or equal rank than one it holds. |
| R-09 | The paging disk is a single serial device: requests are served first-come-first-served and never overlap. |
| R-10 | Only one process runs on the (single) CPU at a time; the CPU is idle when every process waits for the disk. |
| R-11 | A fault that restarts after its I/O is not counted as a second TLB lookup. |
| R-12 | A process is admitted only if the working sets of the active processes plus its own demand fit in physical memory (when load control is on). |
| R-13 | Thrashing is declared only when demand exceeds memory **and** the page-fault frequency is above the high-water mark. |
| R-14 | After every control action the controller waits a cool-down period before acting again, so that suspend/resume does not oscillate. |
| R-15 | A suspended process loses all its frames; dirty pages are written to the backing store first. |

## 6. Process states

```mermaid
stateDiagram-v2
    [*] --> New
    New --> Ready: admitted
    Ready --> Running: dispatched
    Running --> Ready: quantum expired
    Running --> Waiting: page fault (disk I/O)
    Waiting --> Ready: I/O complete
    Ready --> Suspended: load control swaps out
    Waiting --> Suspended: swapped out when I/O completes
    Suspended --> Ready: load control swaps in
    Running --> Terminated: finished or killed
    Terminated --> [*]
```

## 7. Use cases

1. **Study a replacement policy** – replay a reference string and compare policies (`vmtc trace --compare`).
2. **Run a multiprogrammed workload** – choose workload, policy, allocation mode; read per-process results (`vmtc run`).
3. **Watch thrashing and its cure** – `vmtc thrash`.
4. **Reproduce the planned experiments** – `make report`.
5. **Demonstrate protection** – `vmtc run --workload=protection`.
