/*
 * trace.h - run a single reference string through the whole VM stack. Used by
 * the `trace` command, the tests and the Belady's-anomaly demo.
 */
#ifndef VMTC_TRACE_H
#define VMTC_TRACE_H

#include "common.h"

typedef struct {
    uint64_t refs, faults, hits, evictions, writebacks;
    uint64_t tlb_hits, tlb_misses;
    tick_t   ticks;                 /* total simulated time                  */
    double   fault_rate;
    double   tlb_hit_ratio;
    double   eat;                   /* effective access time (ticks / ref)   */
    uint64_t integrity_errors;
} trace_result_t;

/* Parse "7 0 1 2w 0 3": page numbers, optional 'w' suffix = write.
 * Returns the number of references, or -1.                                 */
long trace_parse(const char *text, uint32_t **pages, uint8_t **writes);

/* Run with the current configuration (frames, policy, tlb ...). */
int  trace_run(const uint32_t *pages, const uint8_t *writes, size_t n, bool show_table,
               trace_result_t *out);

#endif
