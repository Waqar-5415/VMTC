# Thrashing, the working-set model and the load controller (Phase 3)

## 1. What thrashing is

When the processes in memory together need more frames than exist, each process keeps losing the pages it is about to
use. Page faults multiply, the disk saturates, processes spend their time waiting, **CPU utilisation falls** – and a naive
scheduler reacts by admitting *more* processes, which makes it worse.

```
 CPU utilisation
   │        ╭──╮
   │      ╭─╯  ╰╮            without control: collapse
   │    ╭─╯     ╰──╮
   │  ╭─╯           ╰───╮___
   │ ─────────────────────────────  with working-set control: stays level
   └──────────────────────────────▶ degree of multiprogramming
```

## 2. The measurements (`monitor.c`)

**Working set** `W(t, Δ)` – the distinct pages a process touched in its last `Δ` references (`--ws-window`, default 400).
Implementation: a ring buffer of the last Δ page numbers and a per-page counter → *O(1)* per reference.

```
on_ref(p, vpn):
    if ring full: old ← ring[head] ; if --count[old] = 0: distinct--
    ring[head] ← vpn ; if count[vpn]++ = 0: distinct++ ; head ← (head+1) mod Δ
W(p) = distinct
```

**Demand** `D = Σ W(p)` over the active processes. Until a process has been observed for a full window its *declared* demand is used.

**Page-fault frequency (PFF)** – faults / references in the last sampling interval (`--interval`, default 300 ticks), per
process and for the whole system. The monitor also records CPU utilisation of the interval and writes a time line.

## 3. The controller (`loadctl.c`)

```
every sampling interval:
    sample()                                   # update W, PFF, utilisation
    D ← Σ W(active) ; m ← frames ; pff ← system PFF (per 100 refs)
    if no process is active:        resume the oldest suspended one
    elif now < last_action + cooldown: return                     # hysteresis (R-14)
    elif active > 1 and D > m and pff > PFF_HIGH:                 # thrashing (R-13)
         suspend one process (victim rule) ; last_action ← now
    elif a process is suspended and pff < PFF_LOW and D + W(oldest) ≤ headroom·m:
         resume it ; last_action ← now

admission of a new process p:  allow if D + demand(p) ≤ m, or if nothing is active   (R-12)
quota (local allocation):      quota(p) ∝ 1.1 · W(p), scaled to fit memory
```

### Why two conditions for "thrashing"?

* `D > m` alone is not enough: a process can have a big working set and still run fine if the replacement policy keeps it resident.
* `PFF` alone is not enough: faults are also high during start-up and at phase changes.
* **Both together** mean: the memory *needed* exceeds the memory *available*, and the system is visibly paying for it.

### Victim rules (`--victim`)

| Rule | Picks | Effect |
|------|-------|--------|
| `largest-ws` (default) | process with the biggest working set | frees the most memory per suspension |
| `most-faults` | highest recent fault rate | removes the worst offender |
| `newest` | most recent arrival | protects work already done (LIFO) |
| `smallest-ws` | smallest working set | cheapest to swap back in |

### Parameters

| Option | Default | Meaning |
|--------|---------|---------|
| `--control` | on | master switch |
| `--ws-window` | 400 | Δ in references |
| `--interval` | 300 | sampling interval in ticks |
| `--pff-high` | 5 | thrashing threshold, faults per 100 refs |
| `--pff-low` | 2 | resume threshold |
| `--headroom` | 85 | resume only if demand stays below this % of memory |
| `--cooldown` | 600 | minimum ticks between two actions |
| `--victim` | largest-ws | see above |

Tuning hint: with `disk-read=30` one fault costs ≈ 32 ticks, so 5 faults/100 refs already means CPU utilisation
< 40 %. If you slow the disk, lower `--pff-high`.

## 4. Result in one picture

`./bin/vmtc thrash` runs the same 8-process, 1.8×-memory workload twice and prints the timelines side by side; the
numbers are in `docs/EXPERIMENTS.md` and the graphs in `results/figures/`.

## 5. Limits of this controller (honest notes)

* It cannot fix a bad policy: a loop larger than memory faults on every reference under LRU/FIFO/Clock even when `D ≤ m`.
* With only 2–3 processes it sometimes suspends one unnecessarily (the price of a conservative rule: CPU utilisation 60 % instead of 64 % at *n* = 3 in the scaling experiment).
* Suspension discards the working set, so a resumed process pays a warm-up cost.
