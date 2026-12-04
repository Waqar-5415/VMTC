/*
 * paging_device.h - the simulated disk. A dedicated device thread installs
 * pages when their I/O completes. The scheduler and the device thread hand
 * work to each other with two semaphores, so a run is fully deterministic.
 */
#ifndef VMTC_PAGING_DEVICE_H
#define VMTC_PAGING_DEVICE_H

#include "proc.h"

void   pd_start(void);                         /* spawn the device thread      */
void   pd_stop(void);
void   pd_reset(void);
void   pd_submit(proc_t *p);                   /* queue p->req (disk is serial) */
void   pd_charge_writes(int pages);            /* background write-backs        */
/* If a request is due at `now`, let the device thread finish it and return its
 * process (page already mapped). NULL when nothing is due.                    */
proc_t *pd_pop_completion(tick_t now);
tick_t pd_next_completion(void);               /* TICK_NEVER when idle         */
tick_t pd_busy_ticks(void);
uint64_t pd_requests(void);

#endif
