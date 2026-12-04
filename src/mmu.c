#include "mmu.h"
#include "config.h"
#include "frame.h"
#include "log.h"
#include "simclock.h"
#include "stats.h"
#include "store.h"
#include "tlb.h"

const char *mmu_status_name(mmu_status_t s)
{
    switch (s) {
    case MMU_OK: return "ok";
    case MMU_FAULT: return "page fault";
    case MMU_PROTECTION: return "protection violation";
    case MMU_SEGV: return "segmentation fault";
    }
    return "?";
}

/* MM lock held. */
static mmu_status_t translate(proc_t *p, uint32_t vaddr, bool write, mmu_result_t *out)
{
    uint32_t vpn = vaddr >> PAGE_SHIFT, off = vaddr & PAGE_MASK;
    out->vpn = vpn;
    out->tlb_hit = false;

    /* 1. bounds check */
    if (vpn >= p->vpages) return MMU_SEGV;

    /* 2. TLB (a restarted instruction does not count as a second lookup) */
    pte_t *pte = NULL;
    uint32_t frame = 0;
    tlb_entry_t e;
    if (tlb_lookup(p->pid, vpn, &e)) {
        if (!p->restart) { p->tlb_hits++; STAT_INC(tlb_hits); }
        if (write && !e.writable) return MMU_PROTECTION;
        pte = e.pte;
        frame = e.frame;
        out->tlb_hit = true;
    } else {
        if (!p->restart && tlb_size() > 0) { p->tlb_misses++; STAT_INC(tlb_misses); }
        /* 3. page table walk */
        pte = pt_get(p, vpn, true);
        if (write && !(pte->flags & PTE_WRITE)) return MMU_PROTECTION;
        if (!(pte->flags & PTE_VALID)) return MMU_FAULT;
        frame = pte->frame;
        tlb_insert(p->pid, vpn, frame, (pte->flags & PTE_WRITE) != 0, pte);
    }

    /* hardware sets the reference / dirty bits */
    pte->flags |= PTE_REF | (write ? PTE_DIRTY : 0);
    out->frame = frame;
    out->paddr = (frame << PAGE_SHIFT) | off;
    return MMU_OK;
}

/* Touch the page and check that it really is the page we think it is. */
static void touch(proc_t *p, int frame, uint32_t vpn, uint32_t off, bool write)
{
    uint8_t *data = frame_data(frame);
    page_hdr_t *h = (page_hdr_t *)data;

    if (g_cfg.verify) {
        if (h->magic != PAGE_MAGIC || h->pid != (uint32_t)p->pid || h->vpn != vpn ||
            h->version != p->expect_ver[vpn]) {
            STAT_INC(integrity_errors);
            p->integrity_errors++;
            log_event(1, EV_MMU, "INTEGRITY ERROR pid %d page %u (frame %d): header pid=%u vpn=%u ver=%u, expected ver=%u",
                      p->pid, vpn, frame, h->pid, h->vpn, h->version, p->expect_ver[vpn]);
            h->magic = PAGE_MAGIC; h->pid = (uint32_t)p->pid; h->vpn = vpn;   /* resync */
            h->version = p->expect_ver[vpn];
        }
    }
    if (write) {
        h->version++;
        p->expect_ver[vpn]++;
        if (off >= sizeof(page_hdr_t)) data[off] = (uint8_t)h->version;
    } else if (off >= sizeof(page_hdr_t)) {
        (void)*(volatile uint8_t *)&data[off];
    }
}

mmu_status_t mmu_access(proc_t *p, const ref_t *ref, mmu_result_t *out)
{
    mmu_result_t local;
    if (!out) out = &local;
    bool write = ref->write != 0;

    MM_LOCK();
    mmu_status_t st = translate(p, ref->vaddr, write, out);
    switch (st) {
    case MMU_OK: {
        frame_t *fr = &g_frames[out->frame];
        fr->last_use = sim_next_seq();
        fr->next_use = (p->next_use && p->pos < p->nrefs) ? p->next_use[p->pos] : UINT32_MAX;
        touch(p, (int)out->frame, out->vpn, ref->vaddr & PAGE_MASK, write);
        if (p->restart) fr->pinned = false;      /* the faulting instruction has completed */
        p->restart = false;
        p->accesses++;
        STAT_INC(accesses);
        if (log_enabled(3))
            log_event(3, EV_MMU, "pid %d %c vaddr 0x%08x -> page %u frame %u paddr 0x%08x %s",
                      p->pid, write ? 'W' : 'R', ref->vaddr, out->vpn, out->frame, out->paddr,
                      out->tlb_hit ? "[TLB hit]" : "[TLB miss]");
        break;
    }
    case MMU_PROTECTION:
        p->violations++;
        STAT_INC(prot_violations);
        log_event(1, EV_MMU, "pid %d PROTECTION VIOLATION: write to read-only page %u (vaddr 0x%08x)",
                  p->pid, out->vpn, ref->vaddr);
        break;
    case MMU_SEGV:
        p->violations++;
        STAT_INC(segv);
        log_event(1, EV_MMU, "pid %d SEGMENTATION FAULT: page %u is outside the %u-page address space (vaddr 0x%08x)",
                  p->pid, out->vpn, p->vpages, ref->vaddr);
        break;
    case MMU_FAULT:
        break;
    }
    MM_UNLOCK();
    return st;
}
