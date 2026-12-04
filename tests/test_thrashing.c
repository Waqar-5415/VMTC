/* Thrashing monitor and load controller. */
#include "testlib.h"
#include "config.h"
#include "monitor.h"
#include "options.h"
#include "sim.h"

static void fresh(void)
{
    opt_reset_all();
    opt_set("refs-per-proc", "4000");
}

static sim_result_t go(const char *wl_name, int procs)
{
    workload_t wl;
    CHECK(workload_preset(wl_name, procs, &wl));
    sim_result_t r;
    CHECK(sim_run(&wl, &r, false) == 0);
    return r;
}

TEST(working_set_size_is_measured_correctly)
{
    fresh(); opt_set("frames", "32"); opt_set("ws-window", "100"); opt_set("interval", "200");
    workload_t wl;
    memset(&wl, 0, sizeof wl);
    wl.n = 1;
    snprintf(wl.p[0].name, 32, "looper"); snprintf(wl.p[0].pattern, 16, "loop");
    wl.p[0].vpages = 64; wl.p[0].ws = 5; wl.p[0].refs = 3000; wl.p[0].write_pct = 20;
    sim_result_t r;
    CHECK(sim_run(&wl, &r, false) == 0);
    int n; const tl_sample_t *tl = monitor_timeline(&n);
    CHECK(n > 5);
    int ok = 0;
    for (int i = n / 2; i < n - 1; i++) ok += (tl[i].demand == 5);     /* W(t, 100) of a 5-page loop is 5 */
    CHECK(ok >= (n / 2) - 2);
}

TEST(thrashing_is_detected_and_controlled)
{
    fresh(); opt_set("frames", "64"); opt_set("policy", "lru");
    opt_set("control", "off");
    sim_result_t off = go("thrash", 8);
    opt_set("control", "on");
    sim_result_t on = go("thrash", 8);
    CHECK(on.suspensions > 0);
    CHECK_EQ(off.suspensions, 0);
    CHECK(on.faults * 2 < off.faults);             /* at least 2x fewer faults           */
    CHECK(on.total * 2 < off.total);               /* and at least 2x faster overall     */
    CHECK(on.cpu_util > off.cpu_util * 2);
    CHECK_EQ(on.integrity_errors, 0);
    CHECK_EQ(on.accesses, off.accesses);           /* the same work was done             */
    int n; monitor_timeline(&n);
    CHECK(n > 10);
}

TEST(admission_control_keeps_processes_out_of_memory)
{
    fresh(); opt_set("frames", "64"); opt_set("control", "on");
    sim_result_t r = go("scale", 12);              /* 12 x 10 pages of working set vs 64 frames */
    int n; const tl_sample_t *tl = monitor_timeline(&n);
    CHECK(n > 0);
    CHECK(tl[0].active < 12);                      /* not everybody was admitted at once */
    CHECK_EQ(r.integrity_errors, 0);
    CHECK_EQ(r.accesses, 12 * 4000);               /* ... but everybody finished         */
}

TEST(control_does_nothing_when_memory_is_sufficient)
{
    /* two processes with a working set of about 10 pages each fit easily in 64 frames */
    fresh(); opt_set("frames", "64");
    opt_set("control", "off"); sim_result_t off = go("scale", 2);
    opt_set("control", "on");  sim_result_t on = go("scale", 2);
    CHECK_EQ(on.suspensions, 0);
    CHECK_EQ(on.faults, off.faults);
    CHECK_EQ(on.total, off.total);
}

TEST(every_victim_rule_recovers_from_thrashing)
{
    const char *rules[] = {"largest-ws", "most-faults", "newest", "smallest-ws"};
    fresh(); opt_set("frames", "64"); opt_set("control", "off");
    sim_result_t off = go("thrash", 8);
    for (int i = 0; i < 4; i++) {
        opt_set("control", "on"); opt_set("victim", rules[i]);
        sim_result_t r = go("thrash", 8);
        CHECK(r.total < off.total);
        CHECK_EQ(r.integrity_errors, 0);
        CHECK_EQ(r.accesses, off.accesses);
    }
}

TEST(local_allocation_follows_the_working_set)
{
    fresh(); opt_set("frames", "64"); opt_set("alloc", "local");
    opt_set("control", "off"); sim_result_t off = go("thrash", 8);
    opt_set("control", "on");  sim_result_t on = go("thrash", 8);
    CHECK(on.faults < off.faults);
    CHECK_EQ(on.integrity_errors, 0);
}

TEST(controlled_runs_are_deterministic)
{
    fresh(); opt_set("frames", "64"); opt_set("control", "on");
    sim_result_t a = go("thrash", 8), b = go("thrash", 8);
    CHECK_EQ(a.total, b.total);
    CHECK_EQ(a.faults, b.faults);
    CHECK_EQ(a.suspensions, b.suspensions);
}

TEST(no_lock_order_violations_with_control)
{
    fresh(); opt_set("frames", "48"); opt_set("control", "on"); opt_set("strict-locks", "on");
    sim_result_t r = go("mixed", 8);
    CHECK_EQ(r.lock_violations, 0);
}

int main(void)
{
    printf("thrashing monitor and load control\n");
    RUN(working_set_size_is_measured_correctly);
    RUN(thrashing_is_detected_and_controlled);
    RUN(admission_control_keeps_processes_out_of_memory);
    RUN(control_does_nothing_when_memory_is_sufficient);
    RUN(every_victim_rule_recovers_from_thrashing);
    RUN(local_allocation_follows_the_working_set);
    RUN(controlled_runs_are_deterministic);
    RUN(no_lock_order_violations_with_control);
    TEST_DONE();
}
