/*
 * The load controller: closes the loop of the thrashing monitor.
 *
 *   admission    a new process is admitted only if the working sets of the
 *                active processes plus its own demand fit in memory
 *   detection    thrashing = demand D exceeds the frames m  AND  the system
 *                page-fault frequency is above the high-water mark
 *   suspension   swap a process out (its frames are released)
 *   resumption   when D + W(candidate) fits below the headroom and the fault
 *                frequency is under the low-water mark, swap a process back in
 *   quotas       with local allocation, every process gets a frame quota that
 *                follows its working set
 *
 * A cool-down after every action lets its effect show up in the next samples
 * (hysteresis), which prevents suspend / resume oscillation.
 */
#include "config.h"
#include "events.h"
#include "frame.h"
#include "log.h"
#include "monitor.h"
#include "options.h"
#include "scheduler.h"
#include "simclock.h"
#include <stdio.h>
#include <string.h>

static bool opt_control;
static int  opt_pff_high, opt_pff_low, opt_headroom, opt_cooldown;
static char opt_victim[16];
static tick_t last_action;

__attribute__((constructor)) static void reg_opts(void)
{
    opt_register_bool("Thrashing control", "control", &opt_control, true,
                      "enable admission control and automatic suspend/resume");
    opt_register_int("Thrashing control", "pff-high", &opt_pff_high, 5, 1, 100,
                     "thrashing when system faults per 100 references exceed this");
    opt_register_int("Thrashing control", "pff-low", &opt_pff_low, 2, 0, 100,
                     "resume processes only when faults per 100 references are below this");
    opt_register_int("Thrashing control", "headroom", &opt_headroom, 85, 10, 100,
                     "resume only if demand stays below this % of the frames");
    opt_register_int("Thrashing control", "cooldown", &opt_cooldown, 600, 0, 1000000,
                     "minimum ticks between two control actions");
    opt_register_str("Thrashing control", "victim", opt_victim, sizeof opt_victim, "largest-ws",
                     "largest-ws|most-faults|newest|smallest-ws", "which process to suspend");
}

bool loadctl_enabled(void) { return opt_control; }

static bool active_state(const proc_t *p)
{
    return p->state == PS_READY || p->state == PS_RUNNING || p->state == PS_WAITING;
}

static bool admit(proc_t *p)
{
    if (!opt_control || sched_active() == 0) return true;
    if (monitor_demand_active() + p->demand <= (uint32_t)g_cfg.frames) return true;
    return false;                                   /* stays in the New state for now */
}

static int pick_victim(void)
{
    int best = -1;
    double best_key = -1e300;
    for (int i = 0; i < g_nprocs; i++) {
        proc_t *p = g_procs[i];
        if (!p || !(p->state == PS_READY || p->state == PS_WAITING) || p->suspend_pending) continue;
        double key;
        if (!strcmp(opt_victim, "most-faults"))      key = p->fault_rate;
        else if (!strcmp(opt_victim, "newest"))      key = (double)p->arrival + p->pid * 1e-3;
        else if (!strcmp(opt_victim, "smallest-ws")) key = -(double)monitor_commit(p);
        else                                         key = (double)monitor_commit(p);
        if (key > best_key) { best_key = key; best = i; }
    }
    return best;
}

static int oldest_suspended(void)
{
    int best = -1;
    for (int i = 0; i < g_nprocs; i++) {
        proc_t *p = g_procs[i];
        if (p && p->state == PS_SUSPENDED && (best < 0 || p->state_since < g_procs[best]->state_since)) best = i;
    }
    return best;
}

static void control_step(tick_t now)
{
    uint32_t D = monitor_demand_active(), m = (uint32_t)g_cfg.frames;
    double pff = monitor_system_pff() * 100.0;
    int active = sched_active();

    /* nothing is running: bring somebody back, whatever the numbers say */
    if (active == 0) {
        int s = oldest_suspended();
        if (s >= 0 && sched_resume(s)) { monitor_mark(MON_RESUME, s); last_action = now; }
        return;
    }
    if (now < last_action + (tick_t)opt_cooldown) return;

    if (active > 1 && D > m && pff > opt_pff_high) {
        int v = pick_victim();
        if (v >= 0 && sched_suspend(v)) {
            log_event(1, EV_LOAD, "THRASHING: demand %u > %u frames, PFF %.1f/100 -> suspend pid %d (W=%u)", D, m, pff, v,
                      monitor_commit(g_procs[v]));
            monitor_mark(MON_SUSPEND, v);
            last_action = now;
        }
        return;
    }
    int s = oldest_suspended();
    if (s >= 0 && pff < opt_pff_low && D + monitor_commit(g_procs[s]) <= m * (uint32_t)opt_headroom / 100) {
        if (sched_resume(s)) {
            log_event(1, EV_LOAD, "recovered: demand %u, PFF %.1f/100 -> resume pid %d (W=%u)", D, pff, s,
                      monitor_commit(g_procs[s]));
            monitor_mark(MON_RESUME, s);
            last_action = now;
        }
    }
}

static void on_tick(tick_t now)
{
    if (!monitor_due(now)) return;
    monitor_sample(now);
    if (!opt_control) return;
    control_step(now);
    if (strcmp(g_cfg.alloc, "local") == 0) sched_rebalance();
}

static tick_t next_wakeup(tick_t now)
{
    tick_t t = monitor_next_sample();
    return t > now ? t : now + 1;
}

/* local allocation: quota follows the measured working set (+10% slack) */
static bool set_quotas(void)
{
    if (!opt_control || strcmp(g_cfg.alloc, "local") != 0) return false;
    uint32_t want[MAX_PROCS], total = 0;
    for (int i = 0; i < g_nprocs; i++) {
        want[i] = 0;
        proc_t *p = g_procs[i];
        if (!p || !active_state(p)) continue;
        uint32_t c = monitor_commit(p);
        want[i] = MAX(2u, c + c / 10);
        total += want[i];
    }
    if (!total) return true;
    for (int i = 0; i < g_nprocs; i++) {
        if (!want[i]) continue;
        uint32_t q = (uint32_t)((uint64_t)want[i] * (uint64_t)g_cfg.frames / total);   /* scale to fit memory */
        atomic_store(&g_procs[i]->quota, (int)MAX(1u, q));
    }
    return true;
}

static void begin(void) { last_action = 0; }

static const observer_t obs = {
    .name = "loadctl", .sim_begin = begin, .on_tick = on_tick, .next_wakeup = next_wakeup,
    .admit = admit, .set_quotas = set_quotas,
};

__attribute__((constructor)) static void reg(void) { observer_register(&obs); }
