# Algorithms (Phase 2)

## Clock (second chance)

```
hand ← 0                                   # persistent
select_victim(scope):
    repeat at most 2·N + 1 times:
        f ← hand ; hand ← (hand + 1) mod N
        if not evictable(f, scope): continue
        if PTE(f).REF = 1:  PTE(f).REF ← 0 ; continue       # second chance
        return f
    return NONE
```
The MMU sets `REF` on every access. A page used since the hand last passed survives; otherwise it is evicted. Cost is O(1)
amortised and needs one bit per page – a practical approximation of LRU. Like FIFO, Clock is **not** a stack algorithm and
can show Belady's anomaly (`vmtc belady`).

## Optimal (Belady's MIN)

```
at process creation:  next_use[i] ← index of the next reference to the same page after i   (one backward pass)
on every access i:    frame.next_use ← next_use[i]
select_victim(scope): evictable frame with the largest (frame.next_use − owner.pos)      # never used again = ∞
                      ties → the older page
```
Needs the future, so it is a baseline only. With several processes "distance" is measured in each owner's own reference
count – still a well-defined, very strong baseline.

## Round-robin scheduling

```
loop:
    admit arrived processes (load controller may refuse)
    complete due disk I/O  (Waiting → Ready)
    run observers (monitor + load controller)
    p ← ready queue head
    if none: advance the clock to the next event (arrival, I/O completion, monitor wake-up)   # CPU idle
    else:    run p for up to `quantum` references or until it faults / ends
             quantum over → back of the queue ; fault → Waiting ; end → Terminated
```

## Paging-device model

* One disk, served in order. A request starts at `max(now, disk_free)` and takes `read` ticks, plus `write` ticks first if the victim was dirty.
* A faulting process sleeps (state **Waiting**); the CPU runs somebody else. If nobody is ready the CPU is **idle** and the clock jumps to the next completion.
* Suspending a process writes its dirty pages out in the background and charges that time to the disk.

## Frame allocation

| Mode | Victim comes from | Effect |
|------|-------------------|--------|
| global | any process's frames | memory flows to whoever needs it; a greedy process can hurt others |
| local | the faulting process's own frames (up to its quota); a process below quota takes a frame from the process furthest over its quota | isolation; wastes frames when demand is unequal |

Quotas default to an equal share of memory (`frames / active processes`); with load control on they follow the measured working sets (Phase 3).

## Workload patterns

| Pattern | Reference behaviour | Typical effect |
|---------|--------------------|----------------|
| `sequential` | sweeps the address space | one touch per page; cache-hostile |
| `loop` | cycles over `ws` pages | LRU/FIFO worst case when `ws` > frames |
| `random` | uniform over `ws` pages | no locality |
| `locality` | phases; most references in a window of `ws` pages | the realistic case; defines a working set |
| `zipf` | few hot pages get most references | interactive programs |
