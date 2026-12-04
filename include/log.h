/*
 * log.h - event log. Levels: 0 off, 1 summary, 2 events (faults/evictions),
 * 3 trace (every reference). Events are time-stamped with the simulated clock
 * and can be mirrored to a plain-text file with --log=FILE for reproducible
 * experiments.
 */
#ifndef VMTC_LOG_H
#define VMTC_LOG_H

#include "common.h"

typedef enum { EV_SYS, EV_MMU, EV_FAULT, EV_EVICT, EV_IO, EV_SCHED, EV_LOAD, EV_MON } ev_cat_t;

void log_open(void);                    /* open --log file if requested    */
void log_close(void);
bool log_enabled(int level);
void log_event(int level, ev_cat_t cat, const char *fmt, ...)
    __attribute__((format(printf, 3, 4)));

#endif
