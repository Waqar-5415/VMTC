/* Clock and Optimal, and how all four policies relate to each other. */
#include "testlib.h"
#include "config.h"
#include "options.h"
#include "policy.h"
#include "trace.h"

static uint64_t faults(const char *policy, int frames, const uint32_t *pg, const uint8_t *wr, size_t n)
{
    opt_reset_all();
    opt_set("policy", policy);
    char b[16]; snprintf(b, sizeof b, "%d", frames); opt_set("frames", b);
    trace_result_t r;
    CHECK(trace_run(pg, wr, n, false, &r) == 0);
    CHECK_EQ(r.integrity_errors, 0);
    return r.faults;
}

#define TEXTBOOK "7 0 1 2 0 3 0 4 2 3 0 3 2 1 2 0 1 7 0 1"

TEST(all_four_policies_registered)
{
    CHECK(policy_find("fifo") && policy_find("lru") && policy_find("clock") && policy_find("opt"));
    CHECK_EQ(policy_count(), 4);
}

TEST(optimal_matches_the_textbook)
{
    uint32_t *pg; uint8_t *wr;
    long n = trace_parse(TEXTBOOK, &pg, &wr);
    CHECK_EQ(faults("opt", 3, pg, wr, (size_t)n), 9);
    free(pg); free(wr);
}

TEST(optimal_never_loses_to_any_policy)
{
    rng_t r; rng_seed(&r, 99);
    for (int trial = 0; trial < 12; trial++) {
        enum { N = 1500 };
        uint32_t pg[N]; uint8_t wr[N];
        uint32_t span = 8 + rng_range(&r, 40);
        for (int i = 0; i < N; i++) {
            pg[i] = rng_range(&r, 100) < 70 ? rng_range(&r, span / 3 + 1) : rng_range(&r, span);
            wr[i] = rng_range(&r, 4) == 0;
        }
        int frames = 3 + (int)rng_range(&r, 10);
        uint64_t opt = faults("opt", frames, pg, wr, N);
        CHECK(opt <= faults("fifo", frames, pg, wr, N));
        CHECK(opt <= faults("lru", frames, pg, wr, N));
        CHECK(opt <= faults("clock", frames, pg, wr, N));
    }
}

TEST(clock_gives_a_second_chance)
{
    /* 1 2 3 4 : the hand clears every bit and evicts page 1; page 2 is then
     * re-referenced (bit set), so when 5 arrives the hand skips page 2 and takes 3.
     * FIFO evicts the oldest page (2) and faults again on the final reference. */
    uint32_t pg[] = {1, 2, 3, 4, 2, 5, 2};
    uint8_t  wr[7] = {0};
    CHECK_EQ(faults("clock", 3, pg, wr, 7), 5);
    CHECK_EQ(faults("fifo", 3, pg, wr, 7), 6);
}

TEST(lru_and_clock_beat_fifo_on_locality)
{
    enum { N = 4000 };
    static uint32_t pg[N]; static uint8_t wr[N];
    rng_t r; rng_seed(&r, 5);
    for (int i = 0; i < N; i++) pg[i] = rng_range(&r, 100) < 90 ? rng_range(&r, 6) : 6 + rng_range(&r, 60);
    uint64_t f = faults("fifo", 8, pg, wr, N), l = faults("lru", 8, pg, wr, N), c = faults("clock", 8, pg, wr, N);
    CHECK(l < f);
    CHECK(c < f);
}

TEST(sequential_loop_is_lrus_worst_case)
{
    /* a loop over 5 pages with 4 frames: LRU faults on every reference, OPT does not */
    enum { N = 100 };
    uint32_t pg[N]; uint8_t wr[N] = {0};
    for (int i = 0; i < N; i++) pg[i] = (uint32_t)(i % 5);
    CHECK_EQ(faults("lru", 4, pg, wr, N), N);
    CHECK(faults("opt", 4, pg, wr, N) < N / 2);
}

int main(void)
{
    printf("page replacement (Clock, Optimal)\n");
    RUN(all_four_policies_registered);
    RUN(optimal_matches_the_textbook);
    RUN(optimal_never_loses_to_any_policy);
    RUN(clock_gives_a_second_chance);
    RUN(lru_and_clock_beat_fifo_on_locality);
    RUN(sequential_loop_is_lrus_worst_case);
    TEST_DONE();
}
