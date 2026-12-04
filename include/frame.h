/*
 * frame.h - the frame table and the simulated physical memory.
 *
 * Everything here (frame table, page tables, physical memory) is protected by
 * the MM lock. Functions marked "lock held" must be called with MM_LOCK().
 */
#ifndef VMTC_FRAME_H
#define VMTC_FRAME_H

#include "common.h"
#include "klock.h"
#include "pagetable.h"

struct proc;

typedef enum { FRAME_FREE, FRAME_USED, FRAME_INFLIGHT } frame_state_t;

typedef struct {
    frame_state_t state;
    int       owner;         /* pid, or -1                                    */
    uint32_t  vpn;           /* virtual page stored in this frame             */
    pte_t    *pte;           /* reverse mapping: the PTE that points here     */
    uint64_t  load_seq;      /* when the page was loaded   (FIFO)             */
    uint64_t  last_use;      /* sequence of the last access (LRU)             */
    uint64_t  next_use;      /* index of next reference, UINT32_MAX = never   */
    bool      pinned;        /* just paged in: not evictable until the faulting
                                instruction has been retried (prevents livelock) */
} frame_t;

extern klock_t  g_mm_lock;
extern frame_t *g_frames;
extern int      g_nframes;
extern int      g_free_count;
extern uint8_t *g_physmem;

#define MM_LOCK()   klock_lock(&g_mm_lock)
#define MM_UNLOCK() klock_unlock(&g_mm_lock)

void     frames_init(int n);
void     frames_destroy(void);
uint8_t *frame_data(int f);

/* ---- all of the following: lock held ---------------------------------- */
int      frame_take_free(void);                  /* -1 when none            */
void     frame_give_free(int f);
bool     frame_evictable(int f, int scope);      /* scope: pid, or -1 = any */
/* Remove the page held by frame f: invalidates the TLB entry and the PTE and
 * writes the page to the backing store if dirty. The frame is left detached
 * (neither on the free list nor owned). Returns true when a write-back happened. */
bool     frame_evict(int f);
/* Free every frame of a process. `writeback`: save dirty pages first.
 * *dirty_out receives the number of write-backs.                           */
void     frames_release_proc(struct proc *p, bool writeback, int *dirty_out);
int      frames_used(void);

#endif
