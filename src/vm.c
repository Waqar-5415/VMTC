#include "vm.h"
#include "config.h"
#include "frame.h"
#include "klock.h"
#include "log.h"
#include "policy.h"
#include "proc.h"
#include "simclock.h"
#include "stats.h"
#include "store.h"
#include "tlb.h"
#include <stdio.h>

static bool up;

bool vm_is_up(void) { return up; }

int vm_boot(void)
{
    if (up) vm_halt();
    const policy_ops_t *pol = policy_find(g_cfg.policy);
    if (!pol) {
        fprintf(stderr, "vmtc: replacement policy '%s' is not available in this build\n", g_cfg.policy);
        return -1;
    }
    sim_clock_reset();
    stats_reset();
    klock_reset_stats();
    klock_set_strict(g_cfg.strict_locks);
    proc_table_reset();
    frames_init(g_cfg.frames);
    tlb_init(g_cfg.tlb_size);
    store_init();
    g_policy = pol;
    if (pol->reset) pol->reset();
    log_open();
    up = true;
    return 0;
}

void vm_halt(void)
{
    if (!up) return;
    proc_table_reset();
    frames_destroy();
    tlb_destroy();
    store_destroy();
    log_close();
    g_policy = NULL;
    up = false;
}
