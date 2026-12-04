/*
 * sched.h - round-robin CPU scheduler, process threads and the frame-quota
 * manager. Every process is a real POSIX thread; the scheduler hands the CPU
 * to exactly one of them at a time with a semaphore, so runs are repeatable.
 */
#ifndef VMTC_SCHEDULER_H
#define VMTC_SCHEDULER_H

#include "proc.h"

void   sched_reset(void);
void   sched_run(void);                      /* runs until every process has terminated */
bool   sched_suspend(int pid);               /* load control: swap a process out       */
bool   sched_resume(int pid);
int    sched_active(void);                   /* ready + running + waiting               */
int    sched_count(proc_state_t s);
void   sched_rebalance(void);                /* recompute per-process frame quotas      */
int    sched_quantum(void);
double sched_frame_util(void);               /* average fraction of frames in use       */
uint64_t sched_dispatches(void);

#endif
