# VMTC – Virtual Memory Manager with Thrashing Control
### Final project report (draft to be formatted for submission)

## Abstract
VMTC is a user-space simulator of the memory-management subsystem of an operating system. It implements demand paging with
single- and two-level page tables, a software TLB, four replacement policies (FIFO, LRU, Clock, Optimal), global and local
frame allocation, memory protection, a multiprogrammed round-robin scheduler with one POSIX thread per process, a simulated
paging disk, and a thrashing controller based on the working-set model and page-fault frequency. Experiments show the
classic thrashing collapse (CPU utilisation falls from 64 % to 9 % as the degree of multiprogramming grows from 3 to 14)
and that the controller keeps it at about 59 %. The code is covered by 12 test programs and is clean under ThreadSanitizer
and AddressSanitizer.

## 1. Introduction
**Problem.** Virtual memory lets many processes share a small physical memory. When their working sets no longer fit,
the system thrashes: page faults dominate, the disk saturates and CPU utilisation collapses. The goal of the project is to
build a manager that implements the standard mechanisms **and** detects and cures thrashing automatically.

**Objectives.** (1) paging with page tables, frame table and TLB; (2) four replacement policies; (3) concurrent processes with
safe synchronisation; (4) thrashing detection by PFF and working set; (5) automatic recovery by load control; (6) a measured
performance study.

## 2. Background
Demand paging, the page-fault sequence, replacement algorithms and Belady's anomaly, TLB and effective access time
(`EAT = h·t_mem + (1−h)·2·t_mem`), Denning's working-set model, page-fault-frequency control, local versus global
allocation, lock ordering and Coffman's conditions for deadlock. (Textbook material – see `docs/DESIGN_MEMORY.md`,
`docs/CONCURRENCY.md`, `docs/THRASHING.md` for how each idea appears in the code.)

## 3. Requirements
16 functional and 7 non-functional requirements and 15 system rules – `docs/SRS.md`.

## 4. Design
* Architecture and the monolithic-versus-microkernel decision – `docs/ARCHITECTURE.md`.
* Data structures, translation and fault-handling pseudocode – `docs/DESIGN_MEMORY.md`.
* Clock, Optimal, scheduling, disk model – `docs/ALGORITHMS.md`.
* Thread model, lock hierarchy, deadlock-freedom argument, livelock cure – `docs/CONCURRENCY.md`.
* Monitor and load controller – `docs/THRASHING.md`.

## 5. Implementation
C11 with POSIX threads and semaphores, about 3 800 lines in `src/`, plus about 1 200 lines of tests. Notable decisions:
self-registering policies/commands/options/observers; a simulated clock so that runs are deterministic; ranked mutexes
checked at run time; a data-integrity check on every access (page header with owner, page number and write count).

## 6. Testing
`docs/TEST_PLAN.md`: 12 test programs, CLI smoke test, ThreadSanitizer, AddressSanitizer. Bugs found by testing include a
livelock under extreme memory pressure.

## 7. Results and discussion
`docs/EXPERIMENTS.md` with graphs `results/figures/*.png`:
E1 policies · E2 TLB · E3 multiprogramming · E4 thrashing timeline · E5 allocation · E6 Belady · E7 page tables.

Headline results: Optimal < LRU ≈ Clock < FIFO in fault rate; TLB hit ratio saturates once it covers the active pages;
utilisation peaks at 64 % (3 processes) then collapses to 9 % (14 processes) without control and stays at 59 % with it;
under the thrashing workload total running time drops by 78 % and page faults by 86 %; two-level page tables use 89× less
memory on sparse address spaces but more on tiny ones.

## 8. Limitations and future work
Synthetic workloads and a simple time model; one CPU and one disk; no shared pages or copy-on-write; Optimal uses
per-process distances. Possible extensions: multiple CPUs, NUMA, huge pages, adaptive tuning of the PFF thresholds, an
aging policy, replaying real memory traces.

## 9. Conclusion
The manager implements the mechanisms of a real virtual-memory system, keeps every page's contents provably correct, is
free of data races and deadlocks, and demonstrates that a working-set-based load controller removes thrashing.

## Appendix – how to reproduce
```
make && make test && make smoke
./bin/vmtc thrash            # live demonstration
make report                  # experiments, graphs, results/dashboard.html
```
