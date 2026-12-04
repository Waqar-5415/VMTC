/*
 * vmtc run - run a multiprogrammed workload to completion.
 */
#include "command.h"
#include "config.h"
#include "policy.h"
#include "scheduler.h"
#include "sim.h"
#include "ui.h"
#include <stdio.h>
#include <string.h>

static int cmd_run(int argc, char **argv)
{
    (void)argc; (void)argv;
    ui_banner("multiprogramming simulation");
    workload_t wl;
    if (!sim_select_workload(&wl)) return 1;

    ui_title("Configuration");
    ui_kv("workload", "%s  (%d processes)", wl.title, wl.n);
    ui_kv("policy", "%s  ·  %s allocation", g_cfg.policy, g_cfg.alloc);
    ui_kv("memory", "%d frames  ·  TLB %d  ·  %s page tables", g_cfg.frames, g_cfg.tlb_size, g_cfg.pt);
    ui_kv("scheduler", "round robin, quantum %d", sched_quantum());
    ui_kv("disk", "read %d / write %d ticks", g_cfg.disk_read, g_cfg.disk_write);
    printf("\n");
    workload_print(&wl);
    ui_title("Processes");
    sim_result_t r;
    if (sim_run(&wl, &r, true) != 0) return 1;
    printf("\n");
    return r.integrity_errors || r.lock_violations ? 2 : 0;
}

__attribute__((constructor)) static void reg(void)
{
    command_register("run", "[--workload=mixed] [--procs=6] [--policy=clock] [--alloc=local]",
                     "run several processes under the paging system and report per-process results", 20, cmd_run);
}
