#include "scheduler.h"
#include "config.h"
#include "events.h"
#include "fault.h"
#include "frame.h"
#include "klock.h"
#include "log.h"
#include "mmu.h"
#include "options.h"
#include "paging_device.h"
#include "simclock.h"
#include "stats.h"
#include "tlb.h"
#include <stdio.h>
#include <string.h>

static int opt_quantum;
static klock_t proc_lock = KLOCK_INIT(LK_PROC, "proc");
static proc_t *rq_head, *rq_tail;
static sem_t   yield_sem;
static double  util_sum;
static uint64_t util_n, ndispatch;
static proc_t *waiting[MAX_PROCS];

__attribute__((constructor)) static void reg(void)
{
    opt_register_int("Scheduler", "quantum", &opt_quantum, 20, 1, 100000, "round-robin time slice (references)");
}

int sched_quantum(void) { return opt_quantum; }

/* ---- run queue (proc lock held) ----------------------------------------- */
static void rq_push(proc_t *p)
{
    p->next = NULL;
    if (rq_tail) rq_tail->next = p; else rq_head = p;
    rq_tail = p;
}
static proc_t *rq_pop(void)
{
    proc_t *p = rq_head;
    if (p) { rq_head = p->next; if (!rq_head) rq_tail = NULL; p->next = NULL; }
    return p;
}
static void rq_remove(proc_t *p)
{
    proc_t *prev = NULL;
    for (proc_t *q = rq_head; q; prev = q, q = q->next) {
        if (q != p) continue;
        if (prev) prev->next = q->next; else rq_head = q->next;
        if (rq_tail == q) rq_tail = prev;
        p->next = NULL;
        return;
    }
}

void sched_reset(void)
{
    rq_head = rq_tail = NULL;
    util_sum = 0; util_n = 0; ndispatch = 0;
    memset(waiting, 0, sizeof waiting);
}

int sched_count(proc_state_t s) { return proc_count_in_state(s); }
int sched_active(void) { return sched_count(PS_READY) + sched_count(PS_RUNNING) + sched_count(PS_WAITING); }
double sched_frame_util(void) { return util_n ? util_sum / (double)util_n : 0; }
uint64_t sched_dispatches(void) { return ndispatch; }

/* ---- frame quotas for local allocation ---------------------------------- */
void sched_rebalance(void)
{
    if (ev_set_quotas()) return;
    int active = sched_active();
    if (active < 1) active = 1;
    int share = MAX(1, g_cfg.frames / active);
    for (int i = 0; i < g_nprocs; i++) {
        proc_t *p = g_procs[i];
        if (p && p->state != PS_NEW && p->state != PS_TERMINATED) atomic_store(&p->quota, share);
    }
}

/* ---- the process thread --------------------------------------------------- */
static burst_t cpu_burst(proc_t *p)
{
    int quantum = opt_quantum;
    for (int n = 0; n < quantum;) {
        if (p->pos >= p->nrefs) return BURST_DONE;
        const ref_t *r = &p->refs[p->pos];
        mmu_result_t res;
        mmu_status_t st = mmu_access(p, r, &res);
        if (st == MMU_OK) {
            ev_on_ref(p, res.vpn);
            p->pos++; p->cpu_ticks++; n++;
            sim_advance_busy(1);
            continue;
        }
        if (st == MMU_FAULT) {
            ev_on_fault(p, res.vpn);
            fault_status_t fs = fault_begin(p, res.vpn, r->write != 0, &p->req);
            tick_t cost = MAX(1, g_cfg.fault_cost);
            sim_advance_busy(cost);
            p->cpu_ticks += cost;
            if (fs == FAULT_NO_FRAME) return BURST_YIELD;     /* every frame is busy; try again later */
            pd_submit(p);
            return BURST_BLOCKED;
        }
        /* protection violation or segmentation fault */
        if (!strcmp(g_cfg.violation, "kill")) {
            p->killed = true;
            return BURST_KILLED;
        }
        p->pos++; p->cpu_ticks++; n++;                         /* "skip": drop the access */
        sim_advance_busy(1);
    }
    return p->pos >= p->nrefs ? BURST_DONE : BURST_QUANTUM;
}

static void *proc_main(void *arg)
{
    proc_t *p = arg;
    for (;;) {
        sem_wait(&p->run_sem);
        if (p->stop_thread) break;
        p->burst = cpu_burst(p);
        sem_post(&yield_sem);
    }
    return NULL;
}

/* ---- scheduler -------------------------------------------------------------- */
static void admit(proc_t *p)
{
    klock_lock(&proc_lock);
    p->first_run = TICK_NEVER;
    p->state_since = sim_now();
    proc_set_state(p, PS_READY);
    rq_push(p);
    klock_unlock(&proc_lock);
    p->thread_started = true;
    pthread_create(&p->thread, NULL, proc_main, p);
    log_event(2, EV_SCHED, "pid %d (%s) admitted, declared demand %u pages", p->pid, p->name, p->demand);
    sched_rebalance();
}

static void admit_arrivals(bool force)
{
    for (int i = 0; i < g_nprocs; i++) {
        proc_t *p = g_procs[i];
        if (!p || p->state != PS_NEW || p->arrival > sim_now()) continue;
        if (!force && !ev_admit(p)) continue;
        admit(p);
        if (force) return;
    }
}

static void terminate(proc_t *p)
{
    MM_LOCK();
    frames_release_proc(p, false, NULL);
    MM_UNLOCK();
    klock_lock(&proc_lock);
    proc_set_state(p, PS_TERMINATED);
    klock_unlock(&proc_lock);
    p->finish = sim_now();
    if (p->thread_started) {
        p->stop_thread = true;
        sem_post(&p->run_sem);
        pthread_join(p->thread, NULL);
        p->thread_started = false;
    }
    log_event(2, EV_SCHED, "pid %d (%s) %s", p->pid, p->name, p->killed ? "KILLED by the memory manager" : "finished");
    ev_on_exit(p);
    sched_rebalance();
}

/* proc lock held; p is Ready or Waiting-with-completed-IO */
static void swap_out(proc_t *p)
{
    int dirty = 0;
    MM_LOCK();
    frames_release_proc(p, true, &dirty);
    MM_UNLOCK();
    pd_charge_writes(dirty);
    p->suspend_pending = false;
    p->suspensions++;
    proc_set_state(p, PS_SUSPENDED);
    log_event(1, EV_LOAD, "pid %d (%s) suspended, %d dirty pages written out", p->pid, p->name, dirty);
}

bool sched_suspend(int pid)
{
    proc_t *p = proc_get(pid);
    if (!p) return false;
    bool ok = false;
    klock_lock(&proc_lock);
    if (p->state == PS_READY) { rq_remove(p); swap_out(p); ok = true; }
    else if (p->state == PS_WAITING && !p->suspend_pending) { p->suspend_pending = true; ok = true; }
    klock_unlock(&proc_lock);
    if (ok) sched_rebalance();
    return ok;
}

bool sched_resume(int pid)
{
    proc_t *p = proc_get(pid);
    if (!p) return false;
    bool ok = false;
    klock_lock(&proc_lock);
    if (p->state == PS_SUSPENDED) { proc_set_state(p, PS_READY); rq_push(p); ok = true; }
    klock_unlock(&proc_lock);
    if (ok) { log_event(1, EV_LOAD, "pid %d (%s) resumed", p->pid, p->name); sched_rebalance(); }
    return ok;
}

static void complete_io(void)
{
    proc_t *p;
    while ((p = pd_pop_completion(sim_now())) != NULL) {
        klock_lock(&proc_lock);
        for (int i = 0; i < MAX_PROCS; i++) if (waiting[i] == p) waiting[i] = NULL;
        if (p->suspend_pending) swap_out(p);
        else { proc_set_state(p, PS_READY); rq_push(p); }
        klock_unlock(&proc_lock);
    }
}

static bool all_done(void)
{
    for (int i = 0; i < g_nprocs; i++)
        if (g_procs[i] && g_procs[i]->state != PS_TERMINATED) return false;
    return true;
}

static void idle_advance(void)
{
    tick_t now = sim_now(), t = pd_next_completion();
    for (int i = 0; i < g_nprocs; i++) {
        proc_t *p = g_procs[i];
        if (p && p->state == PS_NEW && p->arrival > now && p->arrival < t) t = p->arrival;
    }
    tick_t w = ev_next_wakeup(now);
    if (w < t) t = w;
    if (t == TICK_NEVER) {
        /* nothing can happen by itself: break the stalemate by force */
        proc_t *p = NULL;
        for (int i = 0; i < g_nprocs && !p; i++)
            if (g_procs[i] && g_procs[i]->state == PS_NEW && g_procs[i]->arrival <= now) p = g_procs[i];
        if (p) { admit(p); return; }
        for (int i = 0; i < g_nprocs; i++)
            if (g_procs[i] && g_procs[i]->state == PS_SUSPENDED) { sched_resume(i); return; }
        die("scheduler stalemate: no runnable process and no pending event");
    }
    if (t <= now) t = now + 1;
    sim_advance_idle_to(t);
}

static void dispatch(proc_t *p)
{
    klock_lock(&proc_lock);
    proc_set_state(p, PS_RUNNING);
    klock_unlock(&proc_lock);
    if (p->first_run == TICK_NEVER) p->first_run = sim_now();
    ndispatch++;
    util_sum += (double)frames_used() / (double)g_nframes;
    util_n++;

    sem_post(&p->run_sem);
    sem_wait(&yield_sem);

    klock_lock(&proc_lock);
    switch (p->burst) {
    case BURST_QUANTUM:
    case BURST_YIELD:
        proc_set_state(p, PS_READY);
        rq_push(p);
        break;
    case BURST_BLOCKED:
        proc_set_state(p, PS_WAITING);
        for (int i = 0; i < MAX_PROCS; i++) if (!waiting[i]) { waiting[i] = p; break; }
        break;
    case BURST_DONE:
    case BURST_KILLED:
        klock_unlock(&proc_lock);
        terminate(p);
        return;
    default: break;
    }
    klock_unlock(&proc_lock);
}

void sched_run(void)
{
    sem_init(&yield_sem, 0, 0);
    for (;;) {
        admit_arrivals(false);
        complete_io();
        ev_on_tick(sim_now());
        if (all_done()) break;
        klock_lock(&proc_lock);
        proc_t *p = rq_pop();
        klock_unlock(&proc_lock);
        if (!p) { idle_advance(); continue; }
        dispatch(p);
    }
    sem_destroy(&yield_sem);
}
