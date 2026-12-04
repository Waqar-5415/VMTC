/*
 * LRU - evict the page that has not been used for the longest time.
 * Uses an exact access sequence number per frame (true LRU), which a real MMU
 * cannot provide - it is the reference that Clock tries to approximate.
 */
#include "frame.h"
#include "policy.h"

static int lru_select(int scope)
{
    int best = -1;
    for (int f = 0; f < g_nframes; f++) {
        if (!frame_evictable(f, scope)) continue;
        if (best < 0 || g_frames[f].last_use < g_frames[best].last_use) best = f;
    }
    return best;
}

static const policy_ops_t ops = {
    .name = "lru", .title = "Least Recently Used", .order = 20,
    .desc = "evicts the page unused for the longest time; no Belady anomaly",
    .select_victim = lru_select,
};

__attribute__((constructor)) static void reg(void) { policy_register(&ops); }
