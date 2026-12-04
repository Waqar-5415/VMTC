#include "tlb.h"
#include "klock.h"
#include "simclock.h"

static klock_t g_tlb_lock = KLOCK_INIT(LK_TLB, "tlb");
static tlb_entry_t *tab;
static int ntab;

void tlb_init(int size)
{
    tlb_destroy();
    ntab = size;
    tab = size ? xcalloc(size, sizeof(tlb_entry_t)) : NULL;
}

void tlb_destroy(void)
{
    free(tab);
    tab = NULL;
    ntab = 0;
}

int tlb_size(void) { return ntab; }

bool tlb_lookup(int pid, uint32_t vpn, tlb_entry_t *out)
{
    if (!ntab) return false;
    bool hit = false;
    klock_lock(&g_tlb_lock);
    for (int i = 0; i < ntab; i++) {
        if (tab[i].valid && tab[i].pid == pid && tab[i].vpn == vpn) {
            tab[i].stamp = sim_next_seq();
            *out = tab[i];
            hit = true;
            break;
        }
    }
    klock_unlock(&g_tlb_lock);
    return hit;
}

void tlb_insert(int pid, uint32_t vpn, uint32_t frame, bool writable, pte_t *pte)
{
    if (!ntab) return;
    klock_lock(&g_tlb_lock);
    int victim = 0;
    uint64_t oldest = UINT64_MAX;
    for (int i = 0; i < ntab; i++) {
        if (tab[i].valid && tab[i].pid == pid && tab[i].vpn == vpn) { victim = i; break; }
        if (!tab[i].valid) { victim = i; oldest = 0; break; }
        if (tab[i].stamp < oldest) { oldest = tab[i].stamp; victim = i; }
    }
    tab[victim] = (tlb_entry_t){ true, pid, vpn, frame, writable, pte, sim_next_seq() };
    klock_unlock(&g_tlb_lock);
}

void tlb_invalidate(int pid, uint32_t vpn)
{
    if (!ntab) return;
    klock_lock(&g_tlb_lock);
    for (int i = 0; i < ntab; i++)
        if (tab[i].valid && tab[i].pid == pid && tab[i].vpn == vpn) tab[i].valid = false;
    klock_unlock(&g_tlb_lock);
}

void tlb_flush_pid(int pid)
{
    if (!ntab) return;
    klock_lock(&g_tlb_lock);
    for (int i = 0; i < ntab; i++)
        if (tab[i].valid && tab[i].pid == pid) tab[i].valid = false;
    klock_unlock(&g_tlb_lock);
}

void tlb_flush_all(void)
{
    if (!ntab) return;
    klock_lock(&g_tlb_lock);
    for (int i = 0; i < ntab; i++) tab[i].valid = false;
    klock_unlock(&g_tlb_lock);
}

int tlb_valid_entries(void)
{
    int n = 0;
    klock_lock(&g_tlb_lock);
    for (int i = 0; i < ntab; i++) n += tab[i].valid;
    klock_unlock(&g_tlb_lock);
    return n;
}
