#include "simclock.h"

static _Atomic tick_t g_now, g_busy, g_idle;
static _Atomic uint64_t g_seq;

void   sim_clock_reset(void) { g_now = 0; g_busy = 0; g_idle = 0; g_seq = 0; }
tick_t sim_now(void)         { return atomic_load(&g_now); }
tick_t sim_busy_ticks(void)  { return atomic_load(&g_busy); }
tick_t sim_idle_ticks(void)  { return atomic_load(&g_idle); }
uint64_t sim_next_seq(void)  { return atomic_fetch_add(&g_seq, 1) + 1; }

void sim_advance_busy(tick_t n)
{
    atomic_fetch_add(&g_now, n);
    atomic_fetch_add(&g_busy, n);
}

void sim_advance_idle_to(tick_t t)
{
    tick_t now = atomic_load(&g_now);
    if (t > now) {
        atomic_fetch_add(&g_idle, t - now);
        atomic_store(&g_now, t);
    }
}
