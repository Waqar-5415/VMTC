#include "testlib.h"
#include "config.h"
#include "options.h"
#include "policy.h"
#include "trace.h"

static uint64_t faults(const char *policy, int frames, const char *refs)
{
    uint32_t *pg; uint8_t *wr;
    long n = trace_parse(refs, &pg, &wr);
    opt_reset_all();
    opt_set("policy", policy);
    char buf[16]; snprintf(buf, sizeof buf, "%d", frames);
    opt_set("frames", buf);
    trace_result_t r;
    CHECK(trace_run(pg, wr, (size_t)n, false, &r) == 0);
    CHECK_EQ(r.integrity_errors, 0);
    free(pg); free(wr);
    return r.faults;
}

#define TEXTBOOK "7 0 1 2 0 3 0 4 2 3 0 3 2 1 2 0 1 7 0 1"
#define BELADY   "1 2 3 4 1 2 5 1 2 3 4 5"

TEST(registry_lists_policies_in_order)
{
    CHECK(policy_count() >= 2);
    CHECK(policy_find("fifo") != NULL);
    CHECK(policy_find("lru") != NULL);
    CHECK(policy_find("nonsense") == NULL);
    CHECK(policy_at(0)->order <= policy_at(1)->order);
}

TEST(fifo_on_textbook_string)  { CHECK_EQ(faults("fifo", 3, TEXTBOOK), 15); }
TEST(lru_on_textbook_string)   { CHECK_EQ(faults("lru", 3, TEXTBOOK), 12); }

TEST(fifo_shows_beladys_anomaly)
{
    CHECK_EQ(faults("fifo", 3, BELADY), 9);
    CHECK_EQ(faults("fifo", 4, BELADY), 10);       /* more frames, MORE faults */
}

TEST(lru_has_no_anomaly)
{
    uint64_t prev = UINT64_MAX;
    for (int f = 1; f <= 7; f++) {
        uint64_t n = faults("lru", f, BELADY);
        CHECK(n <= prev);                          /* never increases          */
        prev = n;
    }
}

TEST(everything_fits_means_only_cold_faults)
{
    CHECK_EQ(faults("fifo", 8, TEXTBOOK), 6);      /* 6 distinct pages: 7 0 1 2 3 4 */
    CHECK_EQ(faults("lru", 8, TEXTBOOK), 6);
}

int main(void)
{
    printf("page replacement (FIFO, LRU)\n");
    RUN(registry_lists_policies_in_order);
    RUN(fifo_on_textbook_string);
    RUN(lru_on_textbook_string);
    RUN(fifo_shows_beladys_anomaly);
    RUN(lru_has_no_anomaly);
    RUN(everything_fits_means_only_cold_faults);
    TEST_DONE();
}
