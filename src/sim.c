#include "sim.h"
#include "config.h"
#include "events.h"
#include "frame.h"
#include "klock.h"
#include "paging_device.h"
#include "policy.h"
#include "proc.h"
#include "scheduler.h"
#include "simclock.h"
#include "stats.h"
#include "store.h"
#include "ui.h"
#include "vm.h"
#include <stdio.h>
#include <string.h>

extern char g_workload_name[128];
extern char g_workload_file[256];

static void collect(sim_result_t *r)
{
    memset(r, 0, sizeof *r);
    r->nprocs = g_nprocs;
    r->total = sim_now(); r->busy = sim_busy_ticks(); r->idle = sim_idle_ticks(); r->disk_busy = pd_busy_ticks();
    r->cpu_util = r->total ? (double)r->busy / (double)r->total : 0;
    r->disk_util = r->total ? MIN(1.0, (double)r->disk_busy / (double)r->total) : 0;
    r->accesses = STAT_GET(accesses); r->faults = STAT_GET(page_faults);
    r->tlb_hits = STAT_GET(tlb_hits); r->tlb_misses = STAT_GET(tlb_misses);
    r->evictions = STAT_GET(evictions); r->page_outs = STAT_GET(page_outs);
    r->prot_violations = STAT_GET(prot_violations); r->segv = STAT_GET(segv);
    r->integrity_errors = STAT_GET(integrity_errors); r->lock_violations = klock_violations();
    r->no_frame_stalls = STAT_GET(no_frame_stalls);
    r->fault_rate = r->accesses ? (double)r->faults / (double)r->accesses : 0;
    r->tlb_ratio = (r->tlb_hits + r->tlb_misses) ? (double)r->tlb_hits / (double)(r->tlb_hits + r->tlb_misses) : 0;
    r->frame_util = sched_frame_util();
    r->throughput = r->total ? 1000.0 * (double)r->accesses / (double)r->total : 0;
    int done = 0;
    for (int i = 0; i < g_nprocs; i++) {
        proc_t *p = g_procs[i];
        if (!p) continue;
        r->suspensions += (int)p->suspensions;
        r->pt_bytes += pt_bytes_actual(p);
        r->pt_flat_bytes += pt_bytes_flat_equiv(p);
        if (p->killed) { r->killed++; continue; }
        done++;
        r->avg_turnaround += (double)(p->finish - p->arrival);
        r->avg_wait += (double)p->ready_wait;
        r->avg_io_wait += (double)p->io_wait;
        r->avg_response += (double)((p->first_run == TICK_NEVER ? p->finish : p->first_run) - p->arrival);
    }
    if (done) { r->avg_turnaround /= done; r->avg_wait /= done; r->avg_response /= done; r->avg_io_wait /= done; }
}

static void print_procs(void)
{
    ui_table_t t = { .ncols = 10 };
    const char *h[] = {"pid", "name", "refs", "faults", "fault%", "TLB%", "wait", "I/O wait", "turnaround", "end"};
    int w[] = {3, 13, 6, 6, 6, 5, 7, 8, 10, 8};
    for (int i = 0; i < 10; i++) { t.width[i] = w[i]; t.head[i] = h[i]; t.align[i] = i == 1 || i == 9 ? 'l' : 'r'; }
    ui_table_top(&t); ui_table_head(&t); ui_table_sep(&t);
    for (int i = 0; i < g_nprocs; i++) {
        proc_t *p = g_procs[i];
        char c[10][32];
        snprintf(c[0], 32, "%d", p->pid); snprintf(c[1], 32, "%s", p->name);
        snprintf(c[2], 32, "%llu", (unsigned long long)p->accesses);
        snprintf(c[3], 32, "%llu", (unsigned long long)p->faults);
        snprintf(c[4], 32, "%.1f", p->accesses ? 100.0 * (double)p->faults / (double)p->accesses : 0.0);
        snprintf(c[5], 32, "%.0f", (p->tlb_hits + p->tlb_misses) ? 100.0 * (double)p->tlb_hits / (double)(p->tlb_hits + p->tlb_misses) : 0.0);
        snprintf(c[6], 32, "%llu", (unsigned long long)p->ready_wait);
        snprintf(c[7], 32, "%llu", (unsigned long long)p->io_wait);
        snprintf(c[8], 32, "%llu", (unsigned long long)(p->finish - p->arrival));
        snprintf(c[9], 32, "%s", p->killed ? "KILLED" : "done");
        const char *cells[10];
        for (int k = 0; k < 10; k++) cells[k] = c[k];
        ui_table_row(&t, cells, p->killed ? UC_RED : UC_RESET);
    }
    ui_table_bottom(&t);
}

void sim_print_result(const sim_result_t *r)
{
    ui_title("System summary");
    ui_kv("simulated time", "%llu ticks   (CPU busy %llu · idle %llu)", (unsigned long long)r->total,
          (unsigned long long)r->busy, (unsigned long long)r->idle);
    printf("  %-26s ", "CPU utilisation");
    ui_bar(r->cpu_util, 24, r->cpu_util > 0.6 ? UC_GREEN : r->cpu_util > 0.35 ? UC_AMBER : UC_RED);
    printf(" %.1f%%\n", r->cpu_util * 100);
    printf("  %-26s ", "disk utilisation");
    ui_bar(r->disk_util, 24, UC_BLUE);
    printf(" %.1f%%\n", r->disk_util * 100);
    ui_kv("references", "%llu", (unsigned long long)r->accesses);
    ui_kv("page faults", "%s%llu%s  (%.2f%% of references)", ui_c(UC_AMBER), (unsigned long long)r->faults, ui_c(UC_RESET), r->fault_rate * 100);
    ui_kv("evictions / write-backs", "%llu / %llu", (unsigned long long)r->evictions, (unsigned long long)r->page_outs);
    if (r->tlb_hits + r->tlb_misses) ui_kv("TLB hit ratio", "%.1f%%", r->tlb_ratio * 100);
    ui_kv("frame utilisation", "%.1f%%", r->frame_util * 100);
    ui_kv("throughput", "%.1f references / 1000 ticks", r->throughput);
    ui_kv("avg turnaround / wait", "%.0f / %.0f ticks   (response %.0f)", r->avg_turnaround, r->avg_wait, r->avg_response);
    if (r->suspensions) ui_kv("load-control suspensions", "%d", r->suspensions);
    if (r->prot_violations || r->segv)
        ui_kv("protection events", "%llu protection violations, %llu segmentation faults, %d process(es) killed",
              (unsigned long long)r->prot_violations, (unsigned long long)r->segv, r->killed);
    ui_kv("page-table memory", "%zu bytes  (flat table would need %zu)", r->pt_bytes, r->pt_flat_bytes);
    ui_kv("integrity errors", "%s%llu%s", r->integrity_errors ? ui_c(UC_RED) : ui_c(UC_GREEN),
          (unsigned long long)r->integrity_errors, ui_c(UC_RESET));
    ui_kv("lock-order violations", "%s%llu%s", r->lock_violations ? ui_c(UC_RED) : ui_c(UC_GREEN),
          (unsigned long long)r->lock_violations, ui_c(UC_RESET));
}

int sim_run(const workload_t *wl, sim_result_t *out, bool print)
{
    if (vm_boot() != 0) return -1;
    sched_reset();
    pd_start();
    if (workload_instantiate(wl, (uint64_t)g_cfg.seed) < 0) { pd_stop(); vm_halt(); return -1; }
    sched_rebalance();
    ev_sim_begin();
    sched_run();
    ev_sim_end();
    sim_result_t r;
    collect(&r);
    if (print) { print_procs(); sim_print_result(&r); }
    if (out) *out = r;
    pd_stop();
    vm_halt();
    return 0;
}

bool sim_select_workload(workload_t *wl)
{
    if (g_workload_file[0]) return workload_load(g_workload_file, wl);
    if (!workload_preset(g_workload_name, 0, wl)) {
        fprintf(stderr, "vmtc: unknown workload '%s'. Presets:", g_workload_name);
        for (const char *const *n = workload_preset_names; *n; n++) fprintf(stderr, " %s", *n);
        fprintf(stderr, "\n");
        return false;
    }
    return true;
}
