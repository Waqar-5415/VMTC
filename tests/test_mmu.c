#include "testlib.h"
#include "config.h"
#include "fault.h"
#include "mmu.h"
#include "options.h"
#include "proc.h"
#include "simclock.h"
#include "stats.h"
#include "vm.h"

/* Make a process whose reference i touches page pages[i]. */
static proc_t *mk(const uint32_t *pages, const uint8_t *wr, size_t n, uint32_t vpages, uint32_t ro)
{
    ref_t *refs = calloc(n, sizeof(ref_t));
    for (size_t i = 0; i < n; i++) { refs[i].vaddr = (pages[i] << PAGE_SHIFT) | 0x40; refs[i].write = wr ? wr[i] : 0; }
    proc_spec_t s = { .name = "t", .vpages = vpages, .ro_pages = ro, .refs = refs, .nrefs = n };
    return proc_create(&s);
}

static mmu_status_t do_ref(proc_t *p, size_t i)
{
    p->pos = i;
    mmu_status_t st = mmu_access(p, &p->refs[i], NULL);
    if (st == MMU_FAULT) {
        fault_req_t rq;
        CHECK(fault_begin(p, p->refs[i].vaddr >> PAGE_SHIFT, p->refs[i].write, &rq) == FAULT_PENDING);
        fault_finish(&rq);
        st = mmu_access(p, &p->refs[i], NULL);
    }
    return st;
}

TEST(demand_paging_and_tlb)
{
    opt_reset_all(); opt_set("frames", "4"); opt_set("tlb", "4");
    CHECK(vm_boot() == 0);
    uint32_t pg[] = {1, 1, 1, 2};
    proc_t *p = mk(pg, NULL, 4, 16, 0);
    CHECK_EQ(do_ref(p, 0), MMU_OK);           /* page fault, then success       */
    CHECK_EQ(p->faults, 1);
    CHECK_EQ(do_ref(p, 1), MMU_OK);           /* TLB miss on first real lookup? */
    CHECK_EQ(do_ref(p, 2), MMU_OK);
    CHECK_EQ(p->faults, 1);                   /* still just the one fault       */
    CHECK(p->tlb_hits >= 1);                  /* repeated page hits the TLB     */
    CHECK_EQ(do_ref(p, 3), MMU_OK);
    CHECK_EQ(p->faults, 2);
    CHECK_EQ(p->accesses, 4);
    CHECK_EQ(STAT_GET(integrity_errors), 0);
    vm_halt();
}

TEST(write_to_read_only_page_is_rejected)
{
    opt_reset_all(); opt_set("frames", "4");
    CHECK(vm_boot() == 0);
    uint32_t pg[] = {0, 0, 5};
    uint8_t  wr[] = {0, 1, 1};
    proc_t *p = mk(pg, wr, 3, 16, 2);         /* pages 0 and 1 are read-only    */
    CHECK_EQ(do_ref(p, 0), MMU_OK);           /* reading is fine                */
    CHECK_EQ(do_ref(p, 1), MMU_PROTECTION);   /* writing is not                 */
    CHECK_EQ(do_ref(p, 2), MMU_OK);           /* page 5 is writable             */
    CHECK_EQ(STAT_GET(prot_violations), 1);
    vm_halt();
}

TEST(protection_is_enforced_even_through_the_tlb)
{
    opt_reset_all(); opt_set("frames", "4"); opt_set("tlb", "8");
    CHECK(vm_boot() == 0);
    uint32_t pg[] = {0, 0};
    uint8_t  wr[] = {0, 1};
    proc_t *p = mk(pg, wr, 2, 8, 1);
    CHECK_EQ(do_ref(p, 0), MMU_OK);           /* translation is now cached      */
    CHECK_EQ(do_ref(p, 1), MMU_PROTECTION);   /* TLB hit must still check R/W   */
    vm_halt();
}

TEST(address_outside_space_is_segv)
{
    opt_reset_all(); opt_set("frames", "4");
    CHECK(vm_boot() == 0);
    uint32_t pg[] = {99};
    proc_t *p = mk(pg, NULL, 1, 16, 0);
    CHECK_EQ(do_ref(p, 0), MMU_SEGV);
    CHECK_EQ(STAT_GET(segv), 1);
    vm_halt();
}

TEST(address_split_into_page_and_offset)
{
    opt_reset_all(); opt_set("frames", "4");
    CHECK(vm_boot() == 0);
    uint32_t pg[] = {3};
    proc_t *p = mk(pg, NULL, 1, 8, 0);
    p->refs[0].vaddr = (3u << PAGE_SHIFT) | 0x123;
    mmu_result_t r;
    p->pos = 0;
    CHECK_EQ(mmu_access(p, &p->refs[0], &r), MMU_FAULT);
    fault_req_t rq;
    fault_begin(p, r.vpn, false, &rq);
    fault_finish(&rq);
    CHECK_EQ(mmu_access(p, &p->refs[0], &r), MMU_OK);
    CHECK_EQ(r.vpn, 3);
    CHECK_EQ(r.paddr & PAGE_MASK, 0x123);     /* offset preserved               */
    CHECK_EQ(r.paddr >> PAGE_SHIFT, r.frame);
    vm_halt();
}

int main(void)
{
    printf("MMU, protection and demand paging\n");
    RUN(demand_paging_and_tlb);
    RUN(write_to_read_only_page_is_rejected);
    RUN(protection_is_enforced_even_through_the_tlb);
    RUN(address_outside_space_is_segv);
    RUN(address_split_into_page_and_offset);
    TEST_DONE();
}
