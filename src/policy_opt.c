/*
 * Optimal (Belady's MIN) - evict the page whose next use is furthest in the
 * future. It needs the complete reference string, so it cannot be built in a
 * real system; here it is the baseline every other policy is measured against.
 *
 * With several processes "furthest" is measured in each owner's own reference
 * count, which keeps it a well-defined (and still very strong) baseline.
 */
#include "frame.h"
#include "policy.h"
#include "proc.h"

static int opt_select(int scope)
{
    int best = -1;
    uint64_t best_dist = 0;
    for (int f = 0; f < g_nframes; f++) {
        if (!frame_evictable(f, scope)) continue;
        const frame_t *fr = &g_frames[f];
        const proc_t *o = proc_get(fr->owner);
        uint64_t dist = UINT64_MAX;                       /* never used again */
        if (fr->next_use != UINT32_MAX && o)
            dist = fr->next_use > o->pos ? fr->next_use - o->pos : 0;
        if (best < 0 || dist > best_dist ||
            (dist == best_dist && fr->load_seq < g_frames[best].load_seq)) {
            best = f;
            best_dist = dist;
        }
    }
    return best;
}

static const policy_ops_t ops = {
    .name = "opt", .title = "Optimal (Belady MIN)", .order = 40,
    .desc = "evicts the page used furthest in the future; unrealisable baseline",
    .select_victim = opt_select,
};

__attribute__((constructor)) static void reg(void) { policy_register(&ops); }
