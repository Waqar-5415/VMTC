/*
 * Free-running concurrency test: several threads, each running its own
 * process, hammer the shared frame table, TLB and backing store at the same
 * time with NO scheduler serialising them. Run under ThreadSanitizer
 * (make tsan) it proves the kernel structures are protected correctly and
 * that the lock order is never violated.
 */
#include "testlib.h"
#include "config.h"
#include "fault.h"
#include "frame.h"
#include "klock.h"
#include "mmu.h"
#include "options.h"
#include "policy.h"
#include "proc.h"
#include "stats.h"
#include "tlb.h"
#include "vm.h"
#include "workload.h"

#define THREADS 4
#define REFS 4000

static void *worker(void *arg)
{
    proc_t *p = arg;
    while (p->pos < p->nrefs) {
        const ref_t *r = &p->refs[p->pos];
        mmu_result_t res;
        mmu_status_t st = mmu_access(p, r, &res);
        if (st == MMU_FAULT) {
            fault_req_t rq;
            if (fault_begin(p, res.vpn, r->write != 0, &rq) == FAULT_PENDING) fault_finish(&rq);
            continue;
        }
        p->pos++;
    }
    return NULL;
}

static void stress(const char *policy, const char *alloc)
{
    opt_reset_all();
    opt_set("frames", "20"); opt_set("policy", policy); opt_set("alloc", alloc);
    opt_set("tlb", "8"); opt_set("refs-per-proc", "4000"); opt_set("strict-locks", "on");
    CHECK(vm_boot() == 0);
    workload_t wl;
    CHECK(workload_preset("locality", THREADS, &wl));
    workload_instantiate(&wl, 5);
    for (int i = 0; i < g_nprocs; i++) atomic_store(&g_procs[i]->quota, 20 / THREADS);

    pthread_t th[THREADS];
    for (int i = 0; i < THREADS; i++) pthread_create(&th[i], NULL, worker, g_procs[i]);
    for (int i = 0; i < THREADS; i++) pthread_join(th[i], NULL);

    /* invariants of the frame table after the storm */
    int used = 0, owned = 0, bad = 0;
    for (int f = 0; f < g_nframes; f++) {
        const frame_t *fr = &g_frames[f];
        if (fr->state == FRAME_USED) {
            used++;
            if (!fr->pte || !(fr->pte->flags & PTE_VALID) || fr->pte->frame != (uint32_t)f) bad++;
        }
    }
    for (int i = 0; i < g_nprocs; i++) owned += atomic_load(&g_procs[i]->resident);
    CHECK_EQ(bad, 0);
    CHECK_EQ(used, owned);                        /* resident counters agree with the table */
    CHECK_EQ(used + g_free_count, g_nframes);
    CHECK_EQ(STAT_GET(integrity_errors), 0);
    CHECK_EQ(klock_violations(), 0);
    CHECK_EQ(STAT_GET(accesses), (uint64_t)THREADS * REFS);
    vm_halt();
}

TEST(threads_share_memory_safely_lru_global)   { stress("lru", "global"); }
TEST(threads_share_memory_safely_clock_local)  { stress("clock", "local"); }
TEST(threads_share_memory_safely_fifo_global)  { stress("fifo", "global"); }

int main(void)
{
    printf("concurrent access to the kernel structures\n");
    RUN(threads_share_memory_safely_lru_global);
    RUN(threads_share_memory_safely_clock_local);
    RUN(threads_share_memory_safely_fifo_global);
    TEST_DONE();
}
