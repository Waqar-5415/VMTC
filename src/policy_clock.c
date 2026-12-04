/*
 * Clock (Second Chance) - an inexpensive approximation of LRU.
 * A hand sweeps over the frames. A page whose reference bit is set gets a
 * second chance (the bit is cleared); the first page found with the bit clear
 * is evicted. The reference bit is set by the (simulated) MMU on every access.
 */
#include "frame.h"
#include "policy.h"

static int hand;

static void clock_reset(void) { hand = 0; }

static int clock_select(int scope)
{
    int n = g_nframes;
    for (int i = 0; i < 2 * n + 1; i++) {
        int f = hand;
        hand = (hand + 1) % n;
        if (!frame_evictable(f, scope)) continue;
        pte_t *pte = g_frames[f].pte;
        if (pte->flags & PTE_REF) { pte->flags &= ~PTE_REF; continue; }   /* second chance */
        return f;
    }
    return -1;
}

static const policy_ops_t ops = {
    .name = "clock", .title = "Clock (Second Chance)", .order = 30,
    .desc = "sweeping hand + reference bit; cheap approximation of LRU",
    .reset = clock_reset, .select_victim = clock_select,
};

__attribute__((constructor)) static void reg(void) { policy_register(&ops); }
