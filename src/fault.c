#include "fault.h"
#include "config.h"
#include "frame.h"
#include "log.h"
#include "policy.h"
#include "proc.h"
#include "simclock.h"
#include "stats.h"
#include "store.h"
#include <string.h>

/* MM lock held. Returns a frame ready for reuse (free or just evicted), or -1. */
static int choose_frame(proc_t *p)
{
    bool local = strcmp(g_cfg.alloc, "local") == 0;

    if (!local) {
        int f = frame_take_free();
        return f >= 0 ? f : -2;               /* -2: need a victim, global scope */
    }

    int res = atomic_load(&p->resident), quota = atomic_load(&p->quota);
    if (g_free_count > 0 && res < quota) return frame_take_free();
    if (res >= quota && res > 0) return -3;   /* -3: victim from own frames   */

    /* below quota but memory is full: take a frame from the process that is
     * furthest over its quota */
    int donor = -1, most = 0;
    for (int i = 0; i < g_nprocs; i++) {
        proc_t *q = g_procs[i];
        if (!q || q == p) continue;
        int over = atomic_load(&q->resident) - atomic_load(&q->quota);
        if (over > most) { most = over; donor = i; }
    }
    if (donor >= 0) return -4 - donor;        /* victim from process `donor`   */
    if (g_free_count > 0) return frame_take_free();
    return -2;
}

fault_status_t fault_begin(proc_t *p, uint32_t vpn, bool write, fault_req_t *req)
{
    MM_LOCK();
    int f = choose_frame(p);
    if (f <= -2) {
        int scope = (f == -2) ? -1 : (f == -3) ? p->pid : -(f + 4);
        f = g_policy->select_victim(scope);
        if (f < 0 && scope >= 0) f = g_policy->select_victim(-1);   /* last resort */
    }
    if (f < 0) {
        STAT_INC(no_frame_stalls);
        MM_UNLOCK();
        return FAULT_NO_FRAME;
    }

    frame_t *fr = &g_frames[f];
    req->victim_pid = -1;
    req->victim_dirty = false;
    req->victim_vpn = 0;
    tick_t service = store_read_latency();

    if (fr->state == FRAME_USED) {
        req->victim_pid = fr->owner;
        req->victim_vpn = fr->vpn;
        req->victim_dirty = frame_evict(f);
        if (req->victim_dirty) service += store_write_latency();
        log_event(2, EV_EVICT, "%s evicts pid %d page %u from frame %d%s", g_policy->name, req->victim_pid,
                  req->victim_vpn, f, req->victim_dirty ? " (dirty, written back)" : "");
    }

    pte_t *pte = pt_get(p, vpn, true);
    pte->flags |= PTE_INFLIGHT;
    fr->state = FRAME_INFLIGHT;
    fr->owner = p->pid;
    fr->vpn = vpn;
    fr->pte = pte;
    atomic_fetch_add(&p->resident, 1);
    store_read(p->pid, vpn, frame_data(f));

    req->proc = p;
    req->vpn = vpn;
    req->write = write;
    req->frame = f;
    req->service = service;
    req->submitted = sim_now();
    req->done = TICK_NEVER;

    p->faults++;
    STAT_INC(page_faults);
    log_event(2, EV_FAULT, "pid %d page fault on page %u -> frame %d, disk time %llu ticks", p->pid, vpn, f,
              (unsigned long long)service);
    MM_UNLOCK();
    return FAULT_PENDING;
}

void fault_finish(fault_req_t *req)
{
    proc_t *p = req->proc;
    MM_LOCK();
    frame_t *fr = &g_frames[req->frame];
    pte_t *pte = fr->pte;

    fr->state = FRAME_USED;
    fr->pinned = true;                    /* released by the retried access */
    fr->load_seq = sim_next_seq();
    fr->last_use = fr->load_seq;
    fr->next_use = (uint32_t)p->pos;      /* needed right now: distance 0 for OPT */
    pte->frame = (uint32_t)req->frame;
    pte->flags = (pte->flags & PTE_WRITE) | PTE_VALID | PTE_REF;     /* clears INFLIGHT, DIRTY */
    p->restart = true;
    STAT_INC(page_ins);
    if (g_policy->on_load) g_policy->on_load(req->frame);
    log_event(2, EV_IO, "pid %d page %u mapped into frame %d", p->pid, req->vpn, req->frame);
    MM_UNLOCK();
}
