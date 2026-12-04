#include "config.h"
#include "klock.h"
#include "options.h"

vm_config_t g_cfg;

__attribute__((constructor)) static void config_register(void)
{
    opt_register_int("Memory", "frames", &g_cfg.frames, 64, 1, 4096, "number of physical frames");
    opt_register_int("Memory", "tlb", &g_cfg.tlb_size, 16, 0, 1024, "TLB entries (0 = no TLB)");
    opt_register_str("Memory", "policy", g_cfg.policy, sizeof g_cfg.policy, "lru", "fifo|lru|clock|opt",
                     "page replacement policy");
    opt_register_str("Memory", "alloc", g_cfg.alloc, sizeof g_cfg.alloc, "global", "global|local",
                     "frame allocation: replace anywhere, or only inside the process's own frames");
    opt_register_str("Memory", "pt", g_cfg.pt, sizeof g_cfg.pt, "twolevel", "flat|twolevel",
                     "page table organisation");
    opt_register_int("Paging device", "disk-read", &g_cfg.disk_read, 30, 0, 100000,
                     "ticks to read one page from the backing store");
    opt_register_int("Paging device", "disk-write", &g_cfg.disk_write, 30, 0, 100000,
                     "ticks to write one dirty page to the backing store");
    opt_register_int("Paging device", "fault-cost", &g_cfg.fault_cost, 2, 0, 1000,
                     "CPU ticks used by the page fault handler itself");
    opt_register_int("General", "seed", &g_cfg.seed, 42, 0, 1 << 30, "seed for workloads (runs are reproducible)");
    opt_register_str("General", "violation", g_cfg.violation, sizeof g_cfg.violation, "kill", "kill|skip",
                     "on a protection violation: kill the process, or skip the access");
    opt_register_bool("General", "verify", &g_cfg.verify, true,
                      "verify page contents on every access (detects swap bugs)");
    opt_register_bool("General", "strict-locks", &g_cfg.strict_locks, false,
                      "abort immediately on a lock-order violation");
}
