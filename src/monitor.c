#include "monitor.h"
#include "config.h"
#include "events.h"
#include "frame.h"
#include "options.h"
#include "scheduler.h"
#include "simclock.h"
#include <string.h>

static int opt_window, opt_interval;

typedef struct {
    uint32_t *ring;
    uint16_t *count;
    uint32_t  head, filled, distinct;
    uint64_t  refs_total, win_refs, win_faults;
} ws_t;

static ws_t ws[MAX_PROCS];
static tl_sample_t *tl;
static int ntl, cap_tl;
static mon_event_t *evs;
static int nev, cap_ev;
static tick_t last_sample, prev_busy;
static double sys_pff, win_util;
static uint64_t sys_faults_win, sys_refs_win;

__attribute__((constructor)) static void reg_opts(void)
{
    opt_register_int("Thrashing control", "ws-window", &opt_window, 400, 10, 50000,
                     "working-set window delta (references per process)");
    opt_register_int("Thrashing control", "interval", &opt_interval, 300, 10, 1000000,
                     "monitor sampling interval (ticks)");
}

int monitor_window(void) { return opt_window; }

static void free_all(void)
{
    for (int i = 0; i < MAX_PROCS; i++) { free(ws[i].ring); free(ws[i].count); memset(&ws[i], 0, sizeof ws[i]); }
}

static void begin(void)
{
    free_all();
    free(tl); free(evs);
    tl = NULL; evs = NULL; ntl = cap_tl = nev = cap_ev = 0;
    last_sample = 0; prev_busy = 0; sys_pff = 0; win_util = 1;
    sys_faults_win = sys_refs_win = 0;
    for (int i = 0; i < g_nprocs; i++) {
        ws[i].ring = xcalloc((size_t)opt_window, sizeof(uint32_t));
        ws[i].count = xcalloc(g_procs[i]->vpages, sizeof(uint16_t));
    }
}

static void end(void) { free_all(); }     /* timeline and events stay readable after the run */

static void on_ref(proc_t *p, uint32_t vpn)
{
    ws_t *w = &ws[p->pid];
    if (!w->ring) return;
    if (w->filled == (uint32_t)opt_window) {
        uint32_t old = w->ring[w->head];
        if (--w->count[old] == 0) w->distinct--;
    } else {
        w->filled++;
    }
    w->ring[w->head] = vpn;
    if (w->count[vpn]++ == 0) w->distinct++;
    w->head = (w->head + 1) % (uint32_t)opt_window;
    w->refs_total++;
    w->win_refs++;
    sys_refs_win++;
}

static void on_fault(proc_t *p, uint32_t vpn)
{
    (void)vpn;
    ws[p->pid].win_faults++;
    sys_faults_win++;
}

uint32_t monitor_commit(const proc_t *p)
{
    const ws_t *w = &ws[p->pid];
    /* until a full window has been observed, trust the declared demand */
    if (w->refs_total < (uint64_t)opt_window) return MAX(p->demand, w->distinct);
    return MAX(1u, p->ws_size);
}

uint32_t monitor_demand_active(void)
{
    uint32_t d = 0;
    for (int i = 0; i < g_nprocs; i++) {
        proc_t *p = g_procs[i];
        if (p && (p->state == PS_READY || p->state == PS_RUNNING || p->state == PS_WAITING)) d += monitor_commit(p);
    }
    return d;
}

bool   monitor_due(tick_t now)  { return now >= last_sample + (tick_t)opt_interval; }
tick_t monitor_next_sample(void) { return last_sample + (tick_t)opt_interval; }
double monitor_system_pff(void)  { return sys_pff; }
double monitor_window_util(void) { return win_util; }

void monitor_sample(tick_t now)
{
    for (int i = 0; i < g_nprocs; i++) {
        proc_t *p = g_procs[i];
        if (!p || p->state == PS_TERMINATED || p->state == PS_NEW) continue;
        ws_t *w = &ws[i];
        p->ws_size = w->distinct;
        p->fault_rate = w->win_refs ? (double)w->win_faults / (double)w->win_refs : 0;
        w->win_refs = w->win_faults = 0;
    }
    tick_t busy = sim_busy_ticks(), dt = now - last_sample;
    win_util = dt ? (double)(busy - prev_busy) / (double)dt : 1.0;
    if (win_util > 1) win_util = 1;
    sys_pff = sys_refs_win ? (double)sys_faults_win / (double)sys_refs_win : 0;
    sys_faults_win = sys_refs_win = 0;
    prev_busy = busy;
    last_sample = now;

    if (ntl == cap_tl) { cap_tl = cap_tl ? cap_tl * 2 : 256; tl = xrealloc(tl, sizeof *tl * (size_t)cap_tl); }
    tl[ntl++] = (tl_sample_t){ now, win_util, sys_pff, monitor_demand_active(), sched_active(),
                               sched_count(PS_SUSPENDED), frames_used() };
}

void monitor_mark(mon_action_t a, int pid)
{
    if (nev == cap_ev) { cap_ev = cap_ev ? cap_ev * 2 : 64; evs = xrealloc(evs, sizeof *evs * (size_t)cap_ev); }
    evs[nev++] = (mon_event_t){ sim_now(), (int)a, pid };
}

const tl_sample_t *monitor_timeline(int *n) { *n = ntl; return tl; }
const mon_event_t *monitor_events(int *n)   { *n = nev; return evs; }

static const observer_t obs = {
    .name = "monitor", .sim_begin = begin, .sim_end = end, .on_ref = on_ref, .on_fault = on_fault,
};

__attribute__((constructor)) static void reg(void) { observer_register(&obs); }
