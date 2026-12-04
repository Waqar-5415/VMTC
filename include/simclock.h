/*
 * simclock.h - the simulated clock.
 *
 * Time only moves when the simulator says so, which makes every run
 * reproducible. Busy ticks (CPU executing) and idle ticks (CPU waiting for the
 * paging device) are tracked separately; CPU utilisation = busy / total.
 */
#ifndef VMTC_SIMCLOCK_H
#define VMTC_SIMCLOCK_H

#include "common.h"

void   sim_clock_reset(void);
tick_t sim_now(void);
void   sim_advance_busy(tick_t n);         /* CPU did useful work         */
void   sim_advance_idle_to(tick_t t);      /* CPU idle until time t       */
tick_t sim_busy_ticks(void);
tick_t sim_idle_ticks(void);
/* monotonically increasing sequence number used for exact FIFO / LRU order */
uint64_t sim_next_seq(void);

#endif
