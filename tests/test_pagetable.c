#include "testlib.h"
#include "config.h"
#include "options.h"
#include "proc.h"
#include "store.h"
#include "vm.h"

static proc_t *make(uint32_t vpages, uint32_t ro)
{
    ref_t *refs = calloc(4, sizeof(ref_t));
    proc_spec_t s = { .name = "t", .vpages = vpages, .ro_pages = ro, .refs = refs, .nrefs = 4 };
    return proc_create(&s);
}

TEST(flat_table)
{
    opt_set("pt", "flat");
    CHECK(vm_boot() == 0);
    proc_t *p = make(100, 10);
    CHECK(p != NULL);
    CHECK(!p->pt_two_level);
    CHECK(pt_get(p, 99, false) != NULL);
    CHECK(pt_get(p, 100, false) == NULL);            /* out of range            */
    CHECK((pt_get(p, 3, false)->flags & PTE_WRITE) == 0);   /* read-only region */
    CHECK((pt_get(p, 10, false)->flags & PTE_WRITE) != 0);  /* writable         */
    CHECK_EQ(pt_bytes_actual(p), 100 * sizeof(pte_t));
    vm_halt();
}

TEST(two_level_allocates_lazily)
{
    opt_set("pt", "twolevel");
    CHECK(vm_boot() == 0);
    proc_t *p = make(8192, 4);                        /* 8 leaves possible       */
    CHECK(p->pt_two_level);
    CHECK_EQ(p->pt_leaves, 0);
    CHECK(pt_get(p, 5, false) == NULL);               /* no leaf yet, no create  */
    pte_t *a = pt_get(p, 5, true);
    CHECK(a != NULL);
    CHECK_EQ(p->pt_leaves, 1);
    pt_get(p, 7, true);                               /* same leaf               */
    CHECK_EQ(p->pt_leaves, 1);
    pt_get(p, 5000, true);                            /* another leaf            */
    CHECK_EQ(p->pt_leaves, 2);
    CHECK((pt_get(p, 2, true)->flags & PTE_WRITE) == 0);
    CHECK((pt_get(p, 6, true)->flags & PTE_WRITE) != 0);
    vm_halt();
}

TEST(two_level_saves_memory_for_sparse_spaces)
{
    opt_set("pt", "twolevel");
    CHECK(vm_boot() == 0);
    proc_t *p = make(MAX_VPAGES, 0);                  /* a full 4 GiB space      */
    pt_get(p, 0, true);
    pt_get(p, 300000, true);
    pt_get(p, 1000000, true);
    size_t two = pt_bytes_actual(p), flat = pt_bytes_flat_equiv(p);
    CHECK_EQ(flat, (size_t)MAX_VPAGES * sizeof(pte_t));         /* 8 MiB          */
    CHECK(two < flat / 100);                                     /* >99% smaller   */
    vm_halt();
}

int main(void)
{
    printf("page tables\n");
    RUN(flat_table);
    RUN(two_level_allocates_lazily);
    RUN(two_level_saves_memory_for_sparse_spaces);
    TEST_DONE();
}
