# Workloads

## Presets (`--workload=NAME --procs=N`)

| Name | What it models |
|------|----------------|
| `mixed` | six different behaviours at once (locality, loop, random, zipf, sequential) with staggered arrivals |
| `locality` | identical programs with phase-changing localities |
| `scale` | N identical processes with a **fixed** working set: used to measure CPU utilisation versus multiprogramming degree |
| `thrash` | N processes whose working sets together are 1.8× physical memory |
| `interactive` | many small, bursty processes |
| `batch` | big sequential / looping jobs |
| `loops` | cyclic scans |
| `sparse` | huge, mostly empty address spaces (shows why two-level tables exist) |
| `protection` | one process makes illegal accesses |

Common knobs: `--procs`, `--refs-per-proc`, `--write-pct`, `--locality-pct`, `--phase`, `--seed`.

## Workload files (`--workload-file=FILE`)

INI style, one `[process]` section per process. Keys: `name pattern vpages ro_pages ws refs arrival write_pct phase locality_pct bad_pct count`.
`count = 3` creates three copies. See `workloads/mixed.wl`.

```ini
[process]
name     = compiler
pattern  = locality
vpages   = 1024
ro_pages = 64        # first 64 pages are read-only "code"
ws       = 16        # working set / declared memory demand
phase    = 600       # references per locality phase
refs     = 6000
arrival  = 200
write_pct = 30
```

## Reproducibility

The reference string of process *k* is generated from `(seed, k)` only. Same seed → same strings → same results.
Legal programs never write to their read-only pages; `bad_pct` injects illegal accesses on purpose.
