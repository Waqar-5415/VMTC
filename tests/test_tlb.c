#include "testlib.h"
#include "config.h"
#include "options.h"
#include "simclock.h"
#include "tlb.h"

static pte_t dummy;

TEST(hit_and_miss)
{
    tlb_init(4);
    tlb_entry_t e;
    CHECK(!tlb_lookup(1, 10, &e));
    tlb_insert(1, 10, 7, true, &dummy);
    CHECK(tlb_lookup(1, 10, &e));
    CHECK_EQ(e.frame, 7);
    CHECK(e.writable);
    CHECK(!tlb_lookup(2, 10, &e));            /* different process: no match    */
    tlb_destroy();
}

TEST(lru_replacement_when_full)
{
    tlb_init(2);
    tlb_entry_t e;
    tlb_insert(1, 1, 1, true, &dummy);
    tlb_insert(1, 2, 2, true, &dummy);
    CHECK(tlb_lookup(1, 1, &e));              /* page 1 is now most recent      */
    tlb_insert(1, 3, 3, true, &dummy);        /* must evict page 2              */
    CHECK(tlb_lookup(1, 1, &e));
    CHECK(!tlb_lookup(1, 2, &e));
    CHECK(tlb_lookup(1, 3, &e));
    tlb_destroy();
}

TEST(invalidate_and_flush)
{
    tlb_init(8);
    tlb_entry_t e;
    tlb_insert(1, 1, 1, true, &dummy);
    tlb_insert(1, 2, 2, true, &dummy);
    tlb_insert(2, 1, 3, true, &dummy);
    tlb_invalidate(1, 1);
    CHECK(!tlb_lookup(1, 1, &e));
    CHECK(tlb_lookup(1, 2, &e));
    tlb_flush_pid(1);
    CHECK(!tlb_lookup(1, 2, &e));
    CHECK(tlb_lookup(2, 1, &e));              /* other process untouched        */
    CHECK_EQ(tlb_valid_entries(), 1);
    tlb_flush_all();
    CHECK_EQ(tlb_valid_entries(), 0);
    tlb_destroy();
}

TEST(size_zero_disables)
{
    tlb_init(0);
    tlb_entry_t e;
    tlb_insert(1, 1, 1, true, &dummy);
    CHECK(!tlb_lookup(1, 1, &e));
    CHECK_EQ(tlb_size(), 0);
    tlb_destroy();
}

int main(void)
{
    printf("TLB\n");
    RUN(hit_and_miss);
    RUN(lru_replacement_when_full);
    RUN(invalidate_and_flush);
    RUN(size_zero_disables);
    TEST_DONE();
}
