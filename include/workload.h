/*
 * workload.h - the workload generator: turns a description of processes into
 * reference strings. Reference strings are fully determined by the seed.
 *
 * Patterns
 *   sequential  sweeps the whole address space page by page
 *   loop        cycles over `ws` pages (worst case for LRU / FIFO)
 *   random      uniform over `ws` pages
 *   locality    phases of `phase` references; in each phase most references
 *               fall into a window of `ws` pages (Denning's locality model)
 *   zipf        a few hot pages receive most references
 */
#ifndef VMTC_WORKLOAD_H
#define VMTC_WORKLOAD_H

#include "common.h"

typedef struct {
    char     name[32];
    char     pattern[16];
    uint32_t vpages;         /* size of the address space (pages)            */
    uint32_t ro_pages;       /* read-only prefix (code / constants)          */
    uint32_t ws;             /* working-set size = declared memory demand    */
    uint32_t refs;           /* length of the reference string               */
    uint32_t arrival;        /* tick at which the process is created         */
    uint32_t write_pct;      /* 0..100                                        */
    uint32_t phase;          /* locality: references per phase               */
    uint32_t locality_pct;   /* locality: % of references inside the window  */
    uint32_t bad_pct;        /* % of illegal references (protection demo)    */
} wl_proc_t;

typedef struct {
    wl_proc_t p[MAX_PROCS];
    int n;
    char title[64];
} workload_t;

extern const char *const workload_preset_names[];

bool workload_preset(const char *name, int nprocs, workload_t *wl);   /* uses --frames, --refs-per-proc */
bool workload_load(const char *path, workload_t *wl);                  /* INI-style workload file        */
int  workload_instantiate(const workload_t *wl, uint64_t seed);         /* creates the processes          */
void workload_print(const workload_t *wl);

#endif
