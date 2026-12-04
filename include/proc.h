/*
 * proc.h - the Process Control Block (PCB) and the process table.
 */
#ifndef VMTC_PROC_H
#define VMTC_PROC_H

#include "common.h"
#include "fault.h"
#include "pagetable.h"

typedef enum {
    PS_NEW, PS_READY, PS_RUNNING, PS_WAITING, PS_SUSPENDED, PS_TERMINATED, PS_COUNT
} proc_state_t;

const char *proc_state_name(proc_state_t s);

typedef struct { uint32_t vaddr; uint8_t write; } ref_t;

typedef enum { BURST_NONE, BURST_QUANTUM, BURST_BLOCKED, BURST_YIELD, BURST_DONE, BURST_KILLED } burst_t;

typedef struct proc {
    int  pid;
    char name[32];
    proc_state_t state;

    /* address space */
    uint32_t vpages;               /* size of the address space in pages     */
    uint32_t ro_pages;             /* first ro_pages pages are read-only     */
    uint32_t demand;               /* declared memory demand (frames)        */

    /* reference string (the "program") */
    ref_t   *refs;
    size_t   nrefs, pos;
    uint32_t *next_use;            /* index of next reference to same page   */

    /* page table */
    bool     pt_two_level;
    pte_t   *pt_flat;
    pte_t  **pt_dir;
    uint32_t pt_dir_len, pt_leaves;

    /* memory accounting (protected by the MM lock) */
    _Atomic int resident;          /* frames currently assigned              */
    _Atomic int quota;             /* frames this process may hold (local)   */
    uint32_t *expect_ver;          /* integrity: expected write count / page */
    bool     restart;              /* retrying an access after a page fault  */

    /* working-set data published by the thrashing monitor */
    uint32_t ws_size;
    double   fault_rate;

    /* timing */
    tick_t arrival, first_run, finish;
    tick_t cpu_ticks, ready_wait, io_wait, suspended_ticks;
    tick_t state_since;

    /* statistics */
    uint64_t accesses, faults, tlb_hits, tlb_misses;
    uint64_t evicted_from, writebacks, violations, integrity_errors, suspensions;
    bool     killed;

    /* scheduler / thread state */
    pthread_t thread;
    sem_t     run_sem;
    bool      thread_started, stop_thread;
    burst_t   burst;
    fault_req_t req;
    bool      suspend_pending;
    struct proc *next;             /* run-queue link                          */
} proc_t;

typedef struct {
    const char *name;
    uint32_t vpages, ro_pages, demand;
    tick_t   arrival;
    ref_t   *refs;                 /* ownership passes to the new process    */
    size_t   nrefs;
} proc_spec_t;

extern proc_t *g_procs[MAX_PROCS];
extern int     g_nprocs;

proc_t *proc_create(const proc_spec_t *spec);   /* NULL on failure          */
void    proc_destroy(proc_t *p);                /* frees PCB and tables     */
void    proc_table_reset(void);
proc_t *proc_get(int pid);
void    proc_release_memory(proc_t *p);         /* free table + swap space  */
int     proc_count_in_state(proc_state_t s);
bool    proc_transition_ok(proc_state_t from, proc_state_t to);
void    proc_set_state(proc_t *p, proc_state_t to);   /* validates + accounts time */

#endif
