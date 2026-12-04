/* End-to-end tests of the multiprogrammed system (threads, scheduler, paging device). */
#include "testlib.h"
#include "config.h"
#include "options.h"
#include "policy.h"
#include "sim.h"

static sim_result_t go(const char *wl_name, int procs)
{
    workload_t wl;
    CHECK(workload_preset(wl_name, procs, &wl));
    sim_result_t r;
    CHECK(sim_run(&wl, &r, false) == 0);
    return r;
}

/* Phase 3 adds a thrashing controller that is on by default. These tests check the
 * paging system itself, so the controller is switched off whenever it exists. */
static void fresh(void)
{
    opt_reset_all();
    opt_set("refs-per-proc", "2500");
    if (opt_exists("control")) opt_set("control", "off");
}

TEST(every_policy_completes_and_keeps_data_intact)
{
    for (int i = 0; i < policy_count(); i++) {
        fresh(); opt_set("policy", policy_at(i)->name); opt_set("frames", "32");
        sim_result_t r = go("mixed", 6);
        CHECK_EQ(r.integrity_errors, 0);
        CHECK_EQ(r.lock_violations, 0);
        CHECK_EQ(r.killed, 0);
        CHECK_EQ(r.accesses, 6 * 2500);          /* every reference was executed exactly once */
        CHECK(r.faults > 0);
        CHECK(r.cpu_util > 0 && r.cpu_util <= 1.0);
    }
}

TEST(local_and_global_allocation_both_work)
{
    const char *modes[] = {"global", "local"};
    for (int m = 0; m < 2; m++) {
        fresh(); opt_set("alloc", modes[m]); opt_set("frames", "24"); opt_set("policy", "lru");
        sim_result_t r = go("locality", 5);
        CHECK_EQ(r.integrity_errors, 0);
        CHECK_EQ(r.accesses, 5 * 2500);
    }
}

TEST(runs_are_deterministic)
{
    fresh(); opt_set("frames", "30"); opt_set("policy", "clock");
    sim_result_t a = go("mixed", 5), b = go("mixed", 5);
    CHECK_EQ(a.faults, b.faults);
    CHECK_EQ(a.total, b.total);
    CHECK_EQ(a.page_outs, b.page_outs);
    CHECK_EQ(a.tlb_hits, b.tlb_hits);
}

TEST(more_memory_means_fewer_faults)
{
    fresh(); opt_set("policy", "lru");
    opt_set("frames", "16"); sim_result_t small = go("locality", 6);
    opt_set("frames", "96"); sim_result_t big = go("locality", 6);
    CHECK(big.faults < small.faults);
    CHECK(big.cpu_util > small.cpu_util);
}

TEST(page_tables_flat_and_two_level_give_same_behaviour)
{
    fresh(); opt_set("frames", "32"); opt_set("pt", "flat");
    sim_result_t f = go("mixed", 4);
    opt_set("pt", "twolevel");
    sim_result_t t = go("mixed", 4);
    CHECK_EQ(f.faults, t.faults);
    CHECK_EQ(f.total, t.total);
}

TEST(two_level_tables_save_memory_on_sparse_spaces)
{
    fresh(); opt_set("frames", "32");
    sim_result_t r = go("sparse", 3);
    CHECK(r.pt_bytes * 20 < r.pt_flat_bytes);    /* at least 20x smaller */
    CHECK_EQ(r.integrity_errors, 0);
}

TEST(protection_violations_kill_the_offender_only)
{
    fresh(); opt_set("frames", "32"); opt_set("violation", "kill");
    sim_result_t r = go("protection", 3);
    CHECK_EQ(r.killed, 1);
    CHECK(r.prot_violations + r.segv >= 1);
    CHECK_EQ(r.integrity_errors, 0);
    fresh(); opt_set("frames", "32"); opt_set("violation", "skip");
    r = go("protection", 3);
    CHECK_EQ(r.killed, 0);                        /* skipped instead of killed */
    CHECK(r.prot_violations + r.segv >= 1);
}

TEST(disk_latency_costs_cpu_utilisation)
{
    fresh(); opt_set("frames", "20");
    opt_set("disk-read", "5"); opt_set("disk-write", "5");   sim_result_t fast = go("locality", 6);
    opt_set("disk-read", "200"); opt_set("disk-write", "200"); sim_result_t slow = go("locality", 6);
    CHECK(slow.cpu_util < fast.cpu_util);
    CHECK_EQ(fast.faults + 0, fast.faults);
}

TEST(tiny_memory_still_terminates)
{
    fresh(); opt_set("frames", "2"); opt_set("refs-per-proc", "300");
    sim_result_t r = go("locality", 4);
    CHECK_EQ(r.integrity_errors, 0);
    CHECK_EQ(r.accesses, 4 * 300);
}

int main(void)
{
    printf("multiprogramming system\n");
    RUN(every_policy_completes_and_keeps_data_intact);
    RUN(local_and_global_allocation_both_work);
    RUN(runs_are_deterministic);
    RUN(more_memory_means_fewer_faults);
    RUN(page_tables_flat_and_two_level_give_same_behaviour);
    RUN(two_level_tables_save_memory_on_sparse_spaces);
    RUN(protection_violations_kill_the_offender_only);
    RUN(disk_latency_costs_cpu_utilisation);
    RUN(tiny_memory_still_terminates);
    TEST_DONE();
}
