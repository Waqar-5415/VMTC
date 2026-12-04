# Design of the memory structures and algorithms

## 1. Address layout

```
 31                    22 21                    12 11                 0
 ┌────────────────────────┬────────────────────────┬───────────────────┐
 │   directory index (10) │     leaf index (10)    │    offset (12)    │
 └────────────────────────┴────────────────────────┴───────────────────┘
            virtual page number (vpn) = bits 31..12  (20 bits, 2^20 pages)
```

Page size 4096 B. The offset is never translated.

## 2. Page table entry

```
 flags (32 bit)                                         frame (32 bit)
 ┌────────┬──────────┬─────┬───────┬───────┬───────┐   ┌──────────────┐
 │ unused │ INFLIGHT │ REF │ DIRTY │ WRITE │ VALID │   │ frame number │
 └────────┴──────────┴─────┴───────┴───────┴───────┘   └──────────────┘
```

| Bit | Set by | Meaning |
|-----|--------|---------|
| VALID | fault handler | page is in physical memory |
| WRITE | page-table creation | protection: writes allowed (`vpn >= ro_pages`) |
| DIRTY | MMU on a write | must be written back before eviction |
| REF | MMU on every access | used by Clock; cleared by the hand |
| INFLIGHT | fault handler | page-in under way |

**Single-level table:** `pte_t table[vpages]`. Lookup is one array access; memory is `8 × vpages` bytes whether used or not.

**Two-level table:** `dir[ceil(vpages/1024)]` of pointers to 1024-entry leaves, allocated on first touch.
Memory = `8 B × dirs + 8 KiB × touched leaves`. For a sparse 400 000-page space that is ≈ 215 KB instead of 19 MB
(`results/pagetables.csv`); for a small dense space it is *larger* – the experiment shows both sides.

## 3. Frame table

```c
frame_t { state: FREE | USED | INFLIGHT; owner pid; vpn; pte* (reverse map);
          load_seq (FIFO); last_use (LRU); next_use (OPT); pinned }
```

* Free frames sit on a stack. `frame_take_free()` is O(1).
* `INFLIGHT` – reserved for a page being read from disk; not evictable.
* `pinned` – the page has just been mapped; it cannot be evicted until the faulting instruction has been retried once.
  Without this rule two processes can evict each other's freshly loaded pages forever (livelock) – found and fixed during testing.

## 4. TLB

Fully associative, `N` entries, true-LRU replacement, entries tagged `(pid, vpn)` so no flush is needed on a context
switch. On eviction of a page the matching entry is invalidated (a "TLB shootdown").

## 5. Address translation and protection – pseudocode

```
translate(proc, vaddr, is_write):
    vpn, off ← vaddr >> 12, vaddr & 0xFFF
    if vpn ≥ proc.vpages:                      return SEGV
    if entry ← TLB.lookup(proc.pid, vpn):
        if is_write and not entry.writable:    return PROTECTION
        pte ← entry.pte ; frame ← entry.frame
    else:
        pte ← page_table.get(proc, vpn)
        if is_write and not pte.WRITE:         return PROTECTION
        if not pte.VALID:                      return PAGE_FAULT
        TLB.insert(proc.pid, vpn, pte.frame, pte.WRITE)
        frame ← pte.frame
    pte.REF ← 1 ; if is_write: pte.DIRTY ← 1
    return OK, paddr = frame << 12 | off
```

Protection is checked on **both** paths – also on a TLB hit (tested in `test_mmu`).

## 6. Page-fault handling – pseudocode

```
fault_begin(proc, vpn, is_write):                       # under the MM lock
    frame ← choose_frame(proc)
        global:  free frame, else policy.select_victim(any)
        local :  if proc.resident < proc.quota and free frame exists: take it
                 elif proc.resident ≥ proc.quota:  policy.select_victim(own frames)
                 else: steal from the process furthest over its quota
    if frame is NONE: return NO_FRAME                    # every frame busy; retry later
    if frame holds a page:                               # evict the victim
        if victim.DIRTY: backing_store.write(victim)  ; cost += write_latency
        victim.PTE.VALID ← 0 ; TLB.invalidate(victim)
    frame.state ← INFLIGHT ; backing_store.read(proc, vpn) → frame
    cost += read_latency
    return PENDING(frame, cost)

fault_finish(req):                                       # after the disk delay
    frame.state ← USED ; frame.pinned ← 1
    PTE ← (frame, VALID, REF)
    policy.on_load(frame)
```

The two halves let a process sleep while the (single, serial) paging disk works – see `docs/CONCURRENCY.md`.

## 7. FIFO and LRU – pseudocode

```
FIFO.select_victim(scope):  return the evictable frame with the smallest load_seq
LRU .select_victim(scope):  return the evictable frame with the smallest last_use
        (last_use = global access sequence number, updated by the MMU on every access: exact LRU)
```

*Evictable* means: state USED, not pinned, and (for local replacement) owned by the faulting process.

### Worked example (3 frames, textbook string `7 0 1 2 0 3 0 4 2 3 0 3 2 1 2 0 1 7 0 1`)

| Policy | Page faults |
|--------|------------:|
| FIFO | 15 |
| LRU | 12 |
| Clock | 14 |
| Optimal | 9 |

Reproduce with `./bin/vmtc trace --compare` (these values are also asserted by the test-suite).

## 8. Data-integrity check

Each page starts with a 16-byte header `{magic, pid, vpn, version}`. Every write increments `version` and a per-process
expected counter. Every access compares them. A lost write-back, a wrong frame or a stale TLB entry shows up as an
*integrity error* – the simulator ends every run with that counter at **0**.
