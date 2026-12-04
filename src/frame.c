#include "frame.h"
#include "log.h"
#include "proc.h"
#include "stats.h"
#include "store.h"
#include "tlb.h"
#include <string.h>

klock_t  g_mm_lock = KLOCK_INIT(LK_MM, "mm");
frame_t *g_frames;
int      g_nframes;
int      g_free_count;
uint8_t *g_physmem;
static int *free_stack;

void frames_init(int n)
{
    frames_destroy();
    g_nframes = n;
    g_frames = xcalloc(n, sizeof(frame_t));
    g_physmem = xcalloc((size_t)n, PAGE_SIZE);
    free_stack = xmalloc(sizeof(int) * n);
    g_free_count = 0;
    /* push in reverse so that frame 0 is handed out first */
    for (int i = n - 1; i >= 0; i--) {
        g_frames[i].state = FRAME_FREE;
        g_frames[i].owner = -1;
        free_stack[g_free_count++] = i;
    }
}

void frames_destroy(void)
{
    free(g_frames); free(g_physmem); free(free_stack);
    g_frames = NULL; g_physmem = NULL; free_stack = NULL;
    g_nframes = 0; g_free_count = 0;
}

uint8_t *frame_data(int f) { return g_physmem + (size_t)f * PAGE_SIZE; }

int frame_take_free(void)
{
    if (g_free_count == 0) return -1;
    return free_stack[--g_free_count];
}

void frame_give_free(int f)
{
    g_frames[f].state = FRAME_FREE;
    g_frames[f].owner = -1;
    g_frames[f].pte = NULL;
    g_frames[f].pinned = false;
    free_stack[g_free_count++] = f;
}

bool frame_evictable(int f, int scope)
{
    const frame_t *fr = &g_frames[f];
    return fr->state == FRAME_USED && !fr->pinned && (scope < 0 || fr->owner == scope);
}

bool frame_evict(int f)
{
    frame_t *fr = &g_frames[f];
    proc_t *owner = proc_get(fr->owner);
    bool dirty = false;

    if (fr->pte) {
        dirty = (fr->pte->flags & PTE_DIRTY) != 0;
        if (dirty) {
            store_write(fr->owner, fr->vpn, frame_data(f));
            STAT_INC(page_outs);
            if (owner) owner->writebacks++;
        }
        fr->pte->flags &= ~(PTE_VALID | PTE_DIRTY | PTE_REF);
    }
    tlb_invalidate(fr->owner, fr->vpn);
    if (owner) {
        atomic_fetch_sub(&owner->resident, 1);
        owner->evicted_from++;
    }
    STAT_INC(evictions);
    fr->state = FRAME_FREE;      /* detached */
    fr->pinned = false;
    fr->owner = -1;
    fr->pte = NULL;
    return dirty;
}

void frames_release_proc(proc_t *p, bool writeback, int *dirty_out)
{
    int dirty = 0;
    for (int f = 0; f < g_nframes; f++) {
        frame_t *fr = &g_frames[f];
        if (fr->owner != p->pid || fr->state == FRAME_FREE) continue;
        if (fr->state == FRAME_USED && fr->pte) {
            if (writeback && (fr->pte->flags & PTE_DIRTY)) {
                store_write(p->pid, fr->vpn, frame_data(f));
                STAT_INC(page_outs);
                p->writebacks++;
                dirty++;
            }
            fr->pte->flags &= ~(PTE_VALID | PTE_DIRTY | PTE_REF);
        } else if (fr->state == FRAME_INFLIGHT && fr->pte) {
            fr->pte->flags &= ~PTE_INFLIGHT;
        }
        tlb_invalidate(p->pid, fr->vpn);
        frame_give_free(f);
    }
    atomic_store(&p->resident, 0);
    if (dirty_out) *dirty_out = dirty;
}

int frames_used(void) { return g_nframes - g_free_count; }
