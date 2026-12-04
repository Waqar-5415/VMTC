/*
 * stats.h - system-wide counters. Updated with relaxed atomics, so any thread
 * may bump them without taking a lock.
 */
#ifndef VMTC_STATS_H
#define VMTC_STATS_H

#include "common.h"

typedef struct {
    _Atomic uint64_t accesses;        /* completed memory references          */
    _Atomic uint64_t tlb_hits, tlb_misses;
    _Atomic uint64_t page_faults;
    _Atomic uint64_t page_ins;        /* pages read from the backing store    */
    _Atomic uint64_t page_outs;       /* dirty pages written back             */
    _Atomic uint64_t evictions;       /* victims chosen by the policy         */
    _Atomic uint64_t prot_violations; /* write to read-only page              */
    _Atomic uint64_t segv;            /* address outside the address space    */
    _Atomic uint64_t integrity_errors;/* wrong page contents (must stay 0)    */
    _Atomic uint64_t no_frame_stalls; /* fault could not find a frame yet     */
} vm_stats_t;

extern vm_stats_t g_stats;

#define STAT_INC(field)      atomic_fetch_add_explicit(&g_stats.field, 1, memory_order_relaxed)
#define STAT_ADD(field, n)   atomic_fetch_add_explicit(&g_stats.field, (n), memory_order_relaxed)
#define STAT_GET(field)      atomic_load_explicit(&g_stats.field, memory_order_relaxed)

void stats_reset(void);

#endif
