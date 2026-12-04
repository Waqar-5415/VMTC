#include "testlib.h"
#include "klock.h"

static klock_t mm  = KLOCK_INIT(LK_MM, "mm");
static klock_t tlb = KLOCK_INIT(LK_TLB, "tlb");
static klock_t lg  = KLOCK_INIT(LK_LOG, "log");

TEST(ascending_order_is_allowed)
{
    klock_reset_stats();
    klock_lock(&mm); klock_lock(&tlb); klock_lock(&lg);
    klock_unlock(&lg); klock_unlock(&tlb); klock_unlock(&mm);
    CHECK_EQ(klock_violations(), 0);
}

TEST(descending_order_is_reported)
{
    klock_reset_stats();
    klock_lock(&tlb);
    CHECK(klock_would_violate(LK_MM));        /* mm (2) < tlb (3): forbidden   */
    CHECK(!klock_would_violate(LK_LOG));
    klock_lock(&mm);                          /* non-strict: counted, allowed  */
    klock_unlock(&mm);
    klock_unlock(&tlb);
    CHECK_EQ(klock_violations(), 1);
}

TEST(same_rank_twice_is_a_violation)
{
    klock_reset_stats();
    klock_lock(&mm);
    CHECK(klock_would_violate(LK_MM));        /* would self-deadlock           */
    klock_unlock(&mm);
}

TEST(lock_can_be_released_in_any_order)
{
    klock_reset_stats();
    klock_lock(&mm); klock_lock(&tlb);
    klock_unlock(&mm);                        /* not LIFO                       */
    CHECK(!klock_would_violate(LK_LOG));
    klock_lock(&lg);
    klock_unlock(&tlb); klock_unlock(&lg);
    CHECK_EQ(klock_violations(), 0);
}

int main(void)
{
    printf("ranked kernel locks\n");
    RUN(ascending_order_is_allowed);
    RUN(descending_order_is_reported);
    RUN(same_rank_twice_is_a_violation);
    RUN(lock_can_be_released_in_any_order);
    TEST_DONE();
}
