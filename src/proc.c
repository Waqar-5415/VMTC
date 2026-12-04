#include "proc.h"
#include "frame.h"
#include "store.h"
#include "tlb.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

proc_t *g_procs[MAX_PROCS];
int     g_nprocs;

const char *proc_state_name(proc_state_t s)
{
    static const char *n[PS_COUNT] = {"New", "Ready", "Running", "Waiting", "Suspended", "Terminated"};
    return s < PS_COUNT ? n[s] : "?";
}

proc_t *proc_get(int pid)
{
    return (pid >= 0 && pid < g_nprocs) ? g_procs[pid] : NULL;
}

proc_t *proc_create(const proc_spec_t *spec)
{
    if (g_nprocs >= MAX_PROCS) { fprintf(stderr, "vmtc: process table full\n"); return NULL; }
    proc_t *p = xcalloc(1, sizeof *p);
    p->pid = g_nprocs;
    snprintf(p->name, sizeof p->name, "%s", spec->name ? spec->name : "proc");
    p->state = PS_NEW;
    p->vpages = spec->vpages;
    p->ro_pages = spec->ro_pages;
    p->demand = spec->demand;
    p->arrival = spec->arrival;
    p->refs = spec->refs;
    p->nrefs = spec->nrefs;
    atomic_store(&p->quota, 1 << 20);        /* unlimited until a policy says otherwise */
    sem_init(&p->run_sem, 0, 0);

    if (pt_init(p) != 0) { free(p); fprintf(stderr, "vmtc: bad address space size\n"); return NULL; }
    p->expect_ver = xcalloc(p->vpages, sizeof(uint32_t));

    /* next_use[i] = index of the next reference to the same page (for OPT) */
    p->next_use = xmalloc(sizeof(uint32_t) * (p->nrefs ? p->nrefs : 1));
    uint32_t *last = xmalloc(sizeof(uint32_t) * p->vpages);
    for (uint32_t i = 0; i < p->vpages; i++) last[i] = UINT32_MAX;
    for (size_t i = p->nrefs; i-- > 0;) {
        uint32_t vpn = p->refs[i].vaddr >> PAGE_SHIFT;
        if (vpn >= p->vpages) { p->next_use[i] = UINT32_MAX; continue; }
        p->next_use[i] = last[vpn];
        last[vpn] = (uint32_t)i;
    }
    free(last);

    store_attach(p);
    g_procs[g_nprocs++] = p;
    return p;
}

void proc_release_memory(proc_t *p)
{
    MM_LOCK();
    frames_release_proc(p, false, NULL);
    MM_UNLOCK();
    tlb_flush_pid(p->pid);
}

void proc_destroy(proc_t *p)
{
    if (!p) return;
    if (p->thread_started) {
        p->stop_thread = true;
        sem_post(&p->run_sem);
        pthread_join(p->thread, NULL);
        p->thread_started = false;
    }
    store_detach(p->pid);
    pt_free(p);
    free(p->refs);
    free(p->next_use);
    free(p->expect_ver);
    sem_destroy(&p->run_sem);
    g_procs[p->pid] = NULL;
    free(p);
}

void proc_table_reset(void)
{
    for (int i = 0; i < g_nprocs; i++) proc_destroy(g_procs[i]);
    g_nprocs = 0;
}

int proc_count_in_state(proc_state_t s)
{
    int n = 0;
    for (int i = 0; i < g_nprocs; i++) if (g_procs[i] && g_procs[i]->state == s) n++;
    return n;
}
