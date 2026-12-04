# Architecture

## 1. Where does memory management live? Monolithic kernel versus microkernel

| | Monolithic kernel (e.g. Linux) | Microkernel (e.g. MINIX, L4) |
|---|---|---|
| Page tables, frame allocator, replacement | inside the kernel | page tables + frame allocation in the kernel; **replacement policy and backing store in user-space pagers** |
| Page-fault path | trap → kernel handler, no context switch to another address space | trap → kernel → IPC message to a pager process → reply → map |
| Speed | fastest: direct function calls, shared data structures | slower: IPC on every fault |
| Flexibility | changing the policy means changing the kernel | a pager can be replaced or restarted without touching the kernel |
| Reliability | a bug in the memory manager crashes the system | a crashed pager only affects the processes it serves |
| Complexity of synchronisation | one big set of locks | message passing, fewer shared structures |

**Decision.** VMTC follows the **monolithic** placement: the MMU, the fault handler, the frame table and the replacement
policies are one module set sharing data structures protected by ranked locks. The *interface* between the fault handler
and the policy (`policy_ops_t`) is deliberately narrow, so a policy could be moved to a user-space pager later – the
design keeps the option open without paying the IPC cost that would distort the fault-rate measurements.

## 2. Component overview

```mermaid
flowchart TB
    WG[Workload generator] -->|reference strings| PM[Process manager + PCB]
    PM --> SCH[Round-robin scheduler]
    SCH -->|dispatch| P[Process threads]
    P -->|virtual address| MMU[MMU: translate + protect]
    MMU <--> TLB[TLB]
    MMU <--> PT[Page tables<br/>flat / two-level]
    MMU -->|invalid page| FH[Page fault handler]
    FH <--> FT[Frame table + physical memory]
    FH -->|choose victim| POL[Replacement policy<br/>FIFO · LRU · Clock · OPT]
    FH -->|I/O request| PD[Paging device thread]
    PD <--> BS[Backing store]
    PD -->|I/O complete| SCH
    MON[Thrashing monitor<br/>PFF + working set] -.observes.-> P
    MON --> LC[Load controller]
    LC -->|suspend / resume / admit| SCH
```

### Components and where they live

| # | Component (from the proposal) | Source | Phase |
|---|-------------------------------|--------|-------|
| 1 | Process Manager and PCB | `proc.c`, `proc_state.c`, `include/proc.h` | 1 / 2 |
| 2 | Page Table Manager | `pagetable.c` | 1 |
| 3 | Frame Table Manager | `frame.c` | 1 |
| 4 | TLB module | `tlb.c` | 1 |
| 5 | Page Fault Handler | `fault.c` | 1 |
| 6 | Replacement Policy module | `policy.c`, `policy_fifo.c`, `policy_lru.c` · `policy_clock.c`, `policy_opt.c` | 1 · 2 |
| 7 | Backing Store simulator | `store.c`, `paging_device.c` | 1 · 2 |
| 8 | Thrashing Monitor | `monitor.c` | 3 |
| 9 | Load Controller | `loadctl.c` | 3 |
| 10 | Workload generator and Logger | `workload.c` · `log.c` | 2 · 1 |
| – | MMU (translation, protection, data check) | `mmu.c` | 1 |
| – | Scheduler | `scheduler.c`, `events.c` | 2 |
| – | Experiments, graphs | `experiment.c`, `tools/report.py` | 3 |

### Plug-in structure

Features register themselves from constructors, so adding one never means editing a central file:

| Registry | Header | Example |
|----------|--------|---------|
| policies | `policy.h` | `policy_clock.c` |
| options (command-line / config) | `options.h` | every module declares its own flags |
| commands | `command.h` | `cmd_trace.c`, `cmd_run.c`, `cmd_thrash.c` |
| observers (hooks into the run) | `events.h` | `monitor.c`, `loadctl.c` |

## 3. Flow of one memory reference

```mermaid
sequenceDiagram
    participant P as Process thread
    participant M as MMU
    participant T as TLB
    participant F as Fault handler
    participant D as Paging device
    P->>M: access(vaddr, R/W)
    M->>M: vpn = vaddr >> 12 ; bounds check
    M->>T: lookup(pid, vpn)
    alt TLB hit
        T-->>M: frame, writable?
    else TLB miss
        M->>M: walk page table
        alt page valid
            M->>T: insert
        else page fault
            M-->>P: MMU_FAULT
            P->>F: fault_begin(vpn)
            F->>F: free frame? else policy.select_victim()
            F->>F: write dirty victim back, invalidate TLB
            F->>D: submit page-in (process → Waiting)
            D-->>F: fault_finish() after disk delay
            F-->>P: process Ready, instruction restarts
        end
    end
    M-->>P: paddr = frame<<12 | offset
```

## 4. Layered view

```
  commands         trace · run · thrash · belady · experiment · info · help
  ─────────────────────────────────────────────────────────────────────────
  simulation       sim.c · workload.c · scheduler.c · events.c · paging_device.c
  control          monitor.c · loadctl.c
  ─────────────────────────────────────────────────────────────────────────
  virtual memory   mmu.c · fault.c · policy*.c · tlb.c · frame.c · pagetable.c · store.c
  ─────────────────────────────────────────────────────────────────────────
  kernel services  klock.c (ranked locks) · simclock.c · stats.c · log.c
  platform         options.c · ui.c · util.c · command.c
```

Dependencies only point **downwards**; the control layer talks to the simulation layer through observers.

## 5. Lock hierarchy

| Rank | Lock | Protects |
|------|------|----------|
| 1 | `proc` | process states, run queue |
| 2 | `mm` | frame table, page tables, physical memory |
| 3 | `tlb` | TLB entries |
| 4 | `store` / `pdev` | swap pages, paging-device queue |
| 5 | `stats` | global statistics |
| 6 | `log` | event log output |

A thread may only acquire a lock with a **strictly higher** rank than any lock it already holds. `klock.c` checks this at
run time (`--strict-locks` aborts on a violation). See `docs/CONCURRENCY.md` for the proof sketch.
