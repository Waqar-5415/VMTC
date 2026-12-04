/*
 * klock.h - ranked mutexes ("kernel locks").
 *
 * Deadlock avoidance by a fixed global lock order. Every lock has a rank and
 * a thread may only acquire a lock whose rank is STRICTLY HIGHER than the
 * highest rank it already holds:
 *
 *     LK_PROC(1) < LK_MM(2) < LK_TLB(3) < LK_STORE(4) < LK_STATS(5) < LK_LOG(6)
 *
 * Because every thread climbs the same ladder, a cycle of waiting threads
 * (the Coffman "circular wait" condition) can never form. The wrapper checks
 * the rule at run time and counts / reports violations.
 */
#ifndef VMTC_KLOCK_H
#define VMTC_KLOCK_H

#include "common.h"

typedef enum {
    LK_PROC  = 1,   /* process table, run queue, process states        */
    LK_MM    = 2,   /* frame table, page tables, physical memory        */
    LK_TLB   = 3,   /* software TLB                                      */
    LK_STORE = 4,   /* backing store / paging device queue              */
    LK_STATS = 5,   /* global statistics and timeline                   */
    LK_LOG   = 6    /* event log (may be taken while holding any other)  */
} lock_rank_t;

typedef struct {
    pthread_mutex_t m;
    lock_rank_t     rank;
    const char     *name;
    _Atomic uint64_t acquisitions;
    _Atomic uint64_t contended;
} klock_t;

#define KLOCK_INIT(r, n) { PTHREAD_MUTEX_INITIALIZER, (r), (n), 0, 0 }

void     klock_lock(klock_t *k);
void     klock_unlock(klock_t *k);
void     klock_set_strict(bool strict);      /* abort() on the first violation */
uint64_t klock_violations(void);
void     klock_reset_stats(void);
/* Test hook: would acquiring `rank` now violate the order for this thread? */
bool     klock_would_violate(lock_rank_t rank);
void     klock_report(void);

#endif
