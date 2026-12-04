/*
 * Swap-correctness test. A random read/write workload runs with far fewer
 * frames than pages, under every policy, page table type and TLB size. Every
 * access verifies the page header (owner, page number, write count), so a lost
 * write-back or a page in the wrong frame is detected immediately.
 */
#include "testlib.h"
#include "config.h"
#include "options.h"
#include "policy.h"
#include "trace.h"
#include "fault.h"
#include "frame.h"
#include "mmu.h"
#include "proc.h"
#include "stats.h"
#include "store.h"
#include "vm.h"

static void run(const char *policy, const char *pt, int tlb, int frames)
{
    enum { N = 6000 };
    uint32_t pages[N]; uint8_t writes[N];
    rng_t r; rng_seed(&r, 7);
    for (int i = 0; i < N; i++) {
        /* 70% of references hit a hot set of 10 pages, the rest roam over 80 */
        pages[i] = rng_range(&r, 100) < 70 ? rng_range(&r, 10) : rng_range(&r, 80);
        writes[i] = rng_range(&r, 100) < 35;
    }
    opt_reset_all();
    opt_set("policy", policy);
    opt_set("pt", pt);
    char b[16];
    snprintf(b, sizeof b, "%d", tlb);    opt_set("tlb", b);
    snprintf(b, sizeof b, "%d", frames); opt_set("frames", b);
    trace_result_t res;
    CHECK(trace_run(pages, writes, N, false, &res) == 0);
    CHECK_EQ(res.integrity_errors, 0);
    CHECK(res.faults > 80);                    /* far more faults than cold misses */
    CHECK(res.writebacks > 0);                 /* dirty pages really went to disk  */
}

TEST(all_policies_keep_data_intact)
{
    for (int i = 0; i < policy_count(); i++) {
        const char *name = policy_at(i)->name;
        run(name, "twolevel", 16, 12);
        run(name, "flat", 0, 7);
        run(name, "twolevel", 4, 30);
    }
}

TEST(a_single_frame_still_works)
{
    run("fifo", "flat", 8, 1);
    run("lru", "twolevel", 2, 1);
}

TEST(corruption_is_detected)
{
    /* sanity check of the checker itself: tamper with a resident page */
    opt_reset_all();
    opt_set("frames", "2");
    CHECK(vm_boot() == 0);
    ref_t *refs = calloc(3, sizeof(ref_t));
    refs[0] = (ref_t){ (0u << PAGE_SHIFT) | 64, 1 };
    refs[1] = (ref_t){ (0u << PAGE_SHIFT) | 64, 0 };
    refs[2] = (ref_t){ (0u << PAGE_SHIFT) | 64, 0 };
    proc_spec_t sp = { .name = "t", .vpages = 4, .refs = refs, .nrefs = 3 };
    proc_t *p = proc_create(&sp);
    mmu_result_t r;
    p->pos = 0;
    CHECK_EQ(mmu_access(p, &refs[0], &r), MMU_FAULT);
    fault_req_t rq;
    fault_begin(p, 0, true, &rq);
    fault_finish(&rq);
    CHECK_EQ(mmu_access(p, &refs[0], &r), MMU_OK);
    CHECK_EQ(STAT_GET(integrity_errors), 0);
    ((page_hdr_t *)frame_data((int)r.frame))->version += 5;      /* simulate a lost write */
    p->pos = 1;
    CHECK_EQ(mmu_access(p, &refs[1], &r), MMU_OK);
    CHECK_EQ(STAT_GET(integrity_errors), 1);                      /* ... and it is caught   */
    p->pos = 2;
    CHECK_EQ(mmu_access(p, &refs[2], &r), MMU_OK);
    CHECK_EQ(STAT_GET(integrity_errors), 1);                      /* resynced, no cascade   */
    vm_halt();
}

int main(void)
{
    printf("data integrity across swapping\n");
    RUN(all_policies_keep_data_intact);
    RUN(a_single_frame_still_works);
    RUN(corruption_is_detected);
    TEST_DONE();
}
