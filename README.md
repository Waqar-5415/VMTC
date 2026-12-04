# VMTC — Virtual Memory Manager with Thrashing Control

A user-space simulator of an operating-system memory manager, written in C11 with POSIX threads.
It models demand paging, page tables, a TLB, page-replacement policies and — in later stages — a
thrashing controller built on the working-set model.

```
 32-bit virtual address
 ┌────────────┬────────────┬──────────────┐
 │ dir (10)   │ leaf (10)  │ offset (12)  │   4 KiB pages
 └────────────┴────────────┴──────────────┘
```

## Project status

| Stage | Scope | State |
|-------|-------|-------|
| 1 | Foundation: requirements, architecture, page tables, frame table, TLB, backing store, MMU, page-fault handler, FIFO and LRU, step-by-step trace tool | **this commit** |
| 2 | Concurrency: processes as threads, scheduler, paging device, Clock and Optimal, workloads, global/local allocation | next |
| 3 | Thrashing control: working-set monitor, load controller, experiments, graphs, report | after that |

## Quick start

```sh
make            # build bin/vmtc
make test       # 7 test programs
make smoke      # command-line smoke test
./bin/vmtc info
./bin/vmtc trace --compare                      # FIFO vs LRU on the textbook string
./bin/vmtc trace --refs "1 2 3 4 1 2 5 1 2 3 4 5" --frames 3 --policy fifo
./bin/vmtc help                                 # every command and option
```

## What is implemented in this stage

* Single-level and two-level (lazily allocated) page tables with VALID/WRITE/DIRTY/REF flags
* Frame table with free list, pinning and per-owner eviction
* Fully-associative software TLB tagged by process id (no flush on switch)
* Protection: read-only regions, bounds check, segmentation-violation handling
* Backing store whose pages carry a verifiable header (integrity must always be 0 errors)
* Replacement policies behind one interface (`policy_ops_t`): FIFO, LRU
* Ranked locks with run-time order checking (`--strict-locks`)
* Self-registering commands and options — new ones need no edit to existing files

## Repository layout

```
include/   public headers          src/     implementation
tests/     unit tests + testlib.h  docs/    SRS, architecture, memory design
Makefile   builds everything under src/ automatically
```

## Documentation

* `docs/SRS.md` — requirements and system rules
* `docs/ARCHITECTURE.md` — monolithic vs microkernel decision, diagrams, lock hierarchy
* `docs/DESIGN_MEMORY.md` — data structures, pseudocode, worked example

## Sanitizers

`make asan` (address + undefined) and `make tsan` (thread) rebuild and run the suite.
