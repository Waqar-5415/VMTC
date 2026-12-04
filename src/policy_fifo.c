/*
 * FIFO - evict the page that has been in memory the longest.
 * Simple, but ignores how often a page is used and suffers from Belady's
 * anomaly: more frames can produce MORE faults.
 */
#include "frame.h"
#include "policy.h"

static int fifo_select(int scope)
{
    int best = -1;
    for (int f = 0; f < g_nframes; f++) {
        if (!frame_evictable(f, scope)) continue;
        if (best < 0 || g_frames[f].load_seq < g_frames[best].load_seq) best = f;
    }
    return best;
}

static const policy_ops_t ops = {
    .name = "fifo", .title = "First-In First-Out", .order = 10,
    .desc = "evicts the oldest resident page; simple, but shows Belady's anomaly",
    .select_victim = fifo_select,
};

__attribute__((constructor)) static void reg(void) { policy_register(&ops); }
