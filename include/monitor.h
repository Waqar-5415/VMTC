/*
 * monitor.h - the thrashing monitor.
 *
 * Two measurements per sampling interval:
 *   working-set size  W(t, delta) = number of distinct pages a process has
 *                     referenced in its last `delta` references (Denning)
 *   page-fault freq.  PFF = page faults / references in the interval
 *
 * The sum of the working sets D = sum(W_i) is the memory the system *needs*;
 * if D exceeds the number of frames m, thrashing is on its way.
 */
#ifndef VMTC_MONITOR_H
#define VMTC_MONITOR_H

#include "proc.h"

typedef struct {
    tick_t t;
    double util;          /* CPU utilisation in the last interval          */
    double pff;           /* system page-fault frequency (faults / ref)    */
    double demand;        /* D = sum of working sets of the active processes */
    int    active, suspended, frames_used;
} tl_sample_t;

typedef enum { MON_SUSPEND = 1, MON_RESUME = 2, MON_DEFER = 3 } mon_action_t;
typedef struct { tick_t t; int action, pid; } mon_event_t;

void     monitor_sample(tick_t now);        /* take one sample (updates the PCBs) */
bool     monitor_due(tick_t now);
tick_t   monitor_next_sample(void);
double   monitor_system_pff(void);
double   monitor_window_util(void);
uint32_t monitor_commit(const proc_t *p);   /* memory the process needs (frames)  */
uint32_t monitor_demand_active(void);       /* D over ready/running/waiting       */
void     monitor_mark(mon_action_t a, int pid);
const tl_sample_t  *monitor_timeline(int *n);
const mon_event_t  *monitor_events(int *n);
int      monitor_window(void);

#endif
