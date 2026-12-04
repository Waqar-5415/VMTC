# Experiments and results

Everything below was produced by `./bin/vmtc experiment all` (or `make report`) with the default configuration
(`--frames=64` unless stated, disk 30/30 ticks, seeds 42–44 averaged). The CSV files are in `results/`, the graphs in
`results/figures/`, and an overview page in `results/dashboard.html`. All runs ended with **0 integrity errors and 0
lock-order violations**.

## E1 – Replacement policies (`policies.csv`, `figures/policies.png`)
6 processes, 48 frames, global allocation. Page-fault rate:

| Workload | FIFO | LRU | Clock | Optimal |
|----------|-----:|----:|------:|--------:|
| locality | 17.6 % | 10.8 % | 11.7 % | 6.8 % |
| mixed | 6.4 % | 3.3 % | 3.4 % | 2.6 % |
| interactive | 9.4 % | 5.8 % | 6.2 % | 4.9 % |
| loops | 100 % | 100 % | 100 % | 1.3 % |
| batch | 100 % | 100 % | 100 % | 42.5 % |

**Reading.** Optimal is the bound nobody can beat. LRU and Clock are within about 10 % of each other and clearly better than
FIFO whenever the programs have locality; Clock pays a small price for using one bit instead of exact recency. For
cyclic scans bigger than memory (*loops*, *batch*) every history-based policy evicts exactly the page that is needed next
– "sequential flooding" – while Optimal keeps part of the loop resident.

## E2 – TLB size (`tlb.csv`, `figures/tlb.png`)
TLB hit ratio (LRU, 64 frames):

| entries | 1 | 4 | 16 | 32 | 64 | 128 |
|---------|--:|--:|---:|---:|---:|----:|
| locality | 10 % | 31 % | 51 % | 69 % | 88 % | 88 % |
| mixed | 9 % | 25 % | 58 % | 83 % | 97 % | 97 % |
| interactive | 18 % | 50 % | 70 % | 87 % | 94 % | 94 % |

**Reading.** The curve rises until the TLB covers the active pages of all processes (entries are tagged with the process
id, so six processes share it) and is flat afterwards.

## E3 – Degree of multiprogramming (`multiprog.csv`, `figures/multiprogramming.png`)
*n* identical processes, working set ≈ 10 pages each, 64 frames.

| n | CPU util., no control | CPU util., with control | avg turnaround (no control → control) |
|--:|---:|---:|---|
| 1 | 58.5 % | 58.5 % | 10.7 k (same) |
| 3 | **64.4 %** (peak) | 60.2 % | 29 k → 25 k |
| 6 | 43.2 % | 58.9 % | 90 k → 52 k |
| 10 | 17.1 % | 59.6 % | 470 k → 76 k |
| 14 | **9.1 %** | **59.3 %** | 2.0 M → 100 k |

**Reading.** The classic thrashing curve: utilisation peaks at three processes and then collapses to 9 %. With the
working-set controller it stays at ≈ 59 % for any *n*, and average turnaround at 14 processes improves twenty-fold.
The controller is not free: at *n* = 3–4 it costs about 4 points of utilisation by suspending processes that would have fit.

## E4 – Thrashing timeline (`timeline_*.csv`, `events_*.csv`, `figures/timeline.png`)
8 processes, total working set 1.8× memory, LRU.

| | no control | with control |
|---|---:|---:|
| CPU utilisation | 13.7 % | 44.7 % |
| total time | 533 410 ticks | 115 173 ticks (−78 %) |
| page faults | 12 626 (26.3 %) | 1 757 (3.7 %) |
| avg turnaround | 507 784 | 85 645 |

Without control the page-fault frequency stays around 50 per 100 references for the whole run. With control it falls
below the 5 % mark within a few samples, and the controller suspends up to seven processes and resumes them one by one as
others finish.

## E5 – Global versus local allocation (`alloc.csv`, `figures/allocation.png`)
48 frames, 6 processes, fault rate:

| Workload | policy | global | local |
|----------|--------|-------:|------:|
| mixed | FIFO | 6.4 % | **4.1 %** |
| mixed | LRU | 3.3 % | 3.3 % |
| locality | LRU | 10.8 % | **9.6 %** |
| locality | Clock | **11.7 %** | 12.5 % |
| interactive | LRU | 5.8 % | 5.7 % |

**Reading.** Local allocation isolates well-behaved processes from greedy ones (FIFO on *mixed* improves by a third) but
with equal fixed shares it cannot move memory to a process that needs more. Global allocation is better when demands are
unequal and a good policy is used. Frame utilisation was 96–99 % in every case.

## E6 – Belady's anomaly (`belady.csv`, `figures/belady.png`)
String `1 2 3 4 1 2 5 1 2 3 4 5`: FIFO 9 faults with 3 frames, **10 with 4**. Clock shows it too. LRU (8 with 4 frames) and Optimal never increase.

## E7 – Page-table memory (`pagetables.csv`, `figures/pagetables.png`)

| Workload | single-level | two-level |
|----------|-------------:|----------:|
| mixed (small dense spaces) | 5 KiB | 48 KiB |
| interactive | 12 KiB | 48 KiB |
| sparse (400 000-page spaces) | 18.3 MiB | **210 KiB** (≈ 89× less) |

**Reading.** A two-level table has a fixed cost per touched 4 MiB region: worse for tiny address spaces, enormously better
for large sparse ones – which is why real systems use it.

## Threats to validity
* The simulator uses a simple time model (1 tick per reference, fixed disk latency); absolute numbers are not those of real hardware – the *shapes* of the curves are the result.
* Workloads are synthetic; locality parameters were chosen to be realistic, not measured from real programs.
* Results are averaged over three seeds for E1–E5; E4 and E6 are single deterministic runs.
