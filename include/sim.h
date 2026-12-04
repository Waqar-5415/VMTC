/*
 * sim.h - run a whole workload through the system and collect the results.
 */
#ifndef VMTC_SIM_H
#define VMTC_SIM_H

#include "common.h"
#include "workload.h"

typedef struct {
    int      nprocs, killed, suspensions;
    tick_t   total, busy, idle, disk_busy;
    double   cpu_util, disk_util;
    uint64_t accesses, faults, tlb_hits, tlb_misses, evictions, page_outs, prot_violations, segv;
    uint64_t integrity_errors, lock_violations, no_frame_stalls;
    double   fault_rate;           /* faults per reference                    */
    double   tlb_ratio;
    double   avg_turnaround, avg_wait, avg_response, avg_io_wait;
    double   frame_util;
    double   throughput;           /* references completed per 1000 ticks     */
    size_t   pt_bytes, pt_flat_bytes;
} sim_result_t;

/* Boot, create the processes, run to completion, collect results. */
int  sim_run(const workload_t *wl, sim_result_t *out, bool print_report);
/* Build the workload selected by --workload / --workload-file / --procs. */
bool sim_select_workload(workload_t *wl);
void sim_print_result(const sim_result_t *r);

#endif
