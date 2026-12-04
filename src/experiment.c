/*
 * vmtc experiment - run the performance studies planned in the proposal and
 * write their results as CSV files (graphs are drawn by tools/report.py).
 *
 *   policies          fault rate of each replacement policy on each workload
 *   tlb               TLB hit ratio versus TLB size
 *   multiprogramming  CPU utilisation versus degree of multiprogramming,
 *                     with and without thrashing control (+ waiting/turnaround)
 *   allocation        global versus local frame allocation
 *   belady            FIFO / LRU / Clock / OPT fault counts for 1..N frames
 *   timeline          thrashing timeline: detection, control action, recovery
 *   pagetables        single-level versus two-level page table memory
 */
#include "command.h"
#include "config.h"
#include "monitor.h"
#include "options.h"
#include "policy.h"
#include "sim.h"
#include "trace.h"
#include "ui.h"
#include "vm.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

static char opt_out[200];
static int  opt_reps, opt_maxn;
static vm_config_t base;

__attribute__((constructor)) static void reg_opts(void)
{
    opt_register_str("Experiments", "out", opt_out, sizeof opt_out, "results", NULL, "directory for CSV files");
    opt_register_int("Experiments", "reps", &opt_reps, 3, 1, 50, "repetitions (different seeds) averaged per data point");
    opt_register_int("Experiments", "max-procs", &opt_maxn, 14, 2, 60, "largest degree of multiprogramming to test");
}

static FILE *open_csv(const char *name, const char *header)
{
    char path[320];
    mkdir(opt_out, 0755);
    snprintf(path, sizeof path, "%s/%s.csv", opt_out, name);
    FILE *f = fopen(path, "w");
    if (!f) { fprintf(stderr, "vmtc: cannot write %s: %s\n", path, strerror(errno)); return NULL; }
    fprintf(f, "%s\n", header);
    ui_ok("writing %s", path);
    return f;
}

typedef struct { const char *wl; int procs, frames, tlb; const char *policy, *alloc, *pt; bool control; int seed; } scenario_t;

static bool run_one(const scenario_t *s, sim_result_t *r)
{
    g_cfg = base;
    g_cfg.seed = s->seed;
    if (s->frames) g_cfg.frames = s->frames;
    if (s->tlb >= 0) g_cfg.tlb_size = s->tlb;
    if (s->policy) snprintf(g_cfg.policy, sizeof g_cfg.policy, "%s", s->policy);
    if (s->alloc) snprintf(g_cfg.alloc, sizeof g_cfg.alloc, "%s", s->alloc);
    if (s->pt) snprintf(g_cfg.pt, sizeof g_cfg.pt, "%s", s->pt);
    opt_set("control", s->control ? "on" : "off");
    workload_t wl;
    if (!workload_preset(s->wl, s->procs, &wl)) return false;
    return sim_run(&wl, r, false) == 0;
}

/* average over `opt_reps` seeds */
static bool run_avg(scenario_t s, sim_result_t *avg)
{
    memset(avg, 0, sizeof *avg);
    for (int i = 0; i < opt_reps; i++) {
        s.seed = base.seed + i;
        sim_result_t r;
        if (!run_one(&s, &r)) return false;
        avg->cpu_util += r.cpu_util; avg->fault_rate += r.fault_rate; avg->tlb_ratio += r.tlb_ratio;
        avg->avg_turnaround += r.avg_turnaround; avg->avg_wait += r.avg_wait; avg->avg_response += r.avg_response;
        avg->frame_util += r.frame_util; avg->throughput += r.throughput;
        avg->faults += r.faults; avg->page_outs += r.page_outs; avg->suspensions += r.suspensions;
        avg->integrity_errors += r.integrity_errors; avg->lock_violations += r.lock_violations;
        avg->total += r.total; avg->disk_util += r.disk_util;
    }
    double k = opt_reps;
    avg->cpu_util /= k; avg->fault_rate /= k; avg->tlb_ratio /= k; avg->avg_turnaround /= k; avg->avg_wait /= k;
    avg->avg_response /= k; avg->frame_util /= k; avg->throughput /= k; avg->faults /= (uint64_t)opt_reps;
    avg->page_outs /= (uint64_t)opt_reps; avg->total /= (uint64_t)opt_reps; avg->disk_util /= k;
    return true;
}

static int g_errors;
static void check_clean(const sim_result_t *r)
{
    if (r->integrity_errors || r->lock_violations) g_errors++;
}

/* ---- the studies ---------------------------------------------------------- */
static void exp_policies(void)
{
    ui_title("policies · fault rate by replacement policy");
    FILE *f = open_csv("policies", "workload,policy,faults,fault_rate,cpu_util,avg_turnaround,page_outs");
    if (!f) return;
    const char *wls[] = {"locality", "loops", "mixed", "interactive", "batch"};
    for (size_t w = 0; w < ARRAY_LEN(wls); w++)
        for (int i = 0; i < policy_count(); i++) {
            sim_result_t r;
            scenario_t s = { wls[w], 6, 48, -1, policy_at(i)->name, "global", NULL, false, base.seed };
            if (!run_avg(s, &r)) continue;
            check_clean(&r);
            fprintf(f, "%s,%s,%llu,%.5f,%.4f,%.1f,%llu\n", wls[w], policy_at(i)->name, (unsigned long long)r.faults,
                    r.fault_rate, r.cpu_util, r.avg_turnaround, (unsigned long long)r.page_outs);
        }
    fclose(f);
}

static void exp_tlb(void)
{
    ui_title("tlb · hit ratio versus TLB size");
    FILE *f = open_csv("tlb", "workload,tlb_size,tlb_hit_ratio,cpu_util");
    if (!f) return;
    const int sizes[] = {0, 1, 2, 4, 8, 16, 32, 64, 128};
    const char *wls[] = {"locality", "mixed", "interactive"};
    for (size_t w = 0; w < ARRAY_LEN(wls); w++)
        for (size_t k = 0; k < ARRAY_LEN(sizes); k++) {
            sim_result_t r;
            scenario_t s = { wls[w], 6, 64, sizes[k], "lru", "global", NULL, false, base.seed };
            if (!run_avg(s, &r)) continue;
            check_clean(&r);
            fprintf(f, "%s,%d,%.4f,%.4f\n", wls[w], sizes[k], r.tlb_ratio, r.cpu_util);
        }
    fclose(f);
}

static void exp_multiprogramming(void)
{
    ui_title("multiprogramming · CPU utilisation versus degree of multiprogramming");
    FILE *f = open_csv("multiprog", "nprocs,control,cpu_util,throughput,fault_rate,avg_turnaround,avg_wait,suspensions,frame_util");
    if (!f) return;
    for (int n = 1; n <= opt_maxn; n++)
        for (int c = 0; c < 2; c++) {
            sim_result_t r;
            scenario_t s = { "scale", n, 64, -1, "lru", "global", NULL, c == 1, base.seed };
            if (!run_avg(s, &r)) continue;
            check_clean(&r);
            fprintf(f, "%d,%s,%.4f,%.2f,%.5f,%.1f,%.1f,%llu,%.4f\n", n, c ? "on" : "off", r.cpu_util, r.throughput,
                    r.fault_rate, r.avg_turnaround, r.avg_wait, (unsigned long long)r.suspensions, r.frame_util);
        }
    fclose(f);
}

static void exp_allocation(void)
{
    ui_title("allocation · global versus local frame allocation");
    FILE *f = open_csv("alloc", "workload,alloc,policy,faults,fault_rate,cpu_util,frame_util,avg_turnaround");
    if (!f) return;
    const char *wls[] = {"locality", "mixed", "interactive"};
    const char *pols[] = {"fifo", "lru", "clock"};
    for (size_t w = 0; w < ARRAY_LEN(wls); w++)
        for (int a = 0; a < 2; a++)
            for (size_t p = 0; p < ARRAY_LEN(pols); p++) {
                sim_result_t r;
                scenario_t s = { wls[w], 6, 48, -1, pols[p], a ? "local" : "global", NULL, false, base.seed };
                if (!run_avg(s, &r)) continue;
                check_clean(&r);
                fprintf(f, "%s,%s,%s,%llu,%.5f,%.4f,%.4f,%.1f\n", wls[w], a ? "local" : "global", pols[p],
                        (unsigned long long)r.faults, r.fault_rate, r.cpu_util, r.frame_util, r.avg_turnaround);
            }
    fclose(f);
}

static void exp_belady(void)
{
    ui_title("belady · anomaly demonstration");
    FILE *f = open_csv("belady", "frames,fifo,lru,clock,opt");
    if (!f) return;
    uint32_t *pg; uint8_t *wr;
    long n = trace_parse("1 2 3 4 1 2 5 1 2 3 4 5", &pg, &wr);
    const char *pols[] = {"fifo", "lru", "clock", "opt"};
    for (int fr = 1; fr <= 8; fr++) {
        fprintf(f, "%d", fr);
        for (int p = 0; p < 4; p++) {
            g_cfg = base;
            g_cfg.frames = fr;
            snprintf(g_cfg.policy, sizeof g_cfg.policy, "%s", pols[p]);
            trace_result_t r = {0};
            trace_run(pg, wr, (size_t)n, false, &r);
            fprintf(f, ",%llu", (unsigned long long)r.faults);
        }
        fprintf(f, "\n");
    }
    free(pg); free(wr);
    fclose(f);
}

static void exp_timeline(void)
{
    ui_title("timeline · thrashing detection and recovery");
    for (int c = 0; c < 2; c++) {
        char name[32], ename[32];
        snprintf(name, sizeof name, "timeline_%s", c ? "on" : "off");
        snprintf(ename, sizeof ename, "events_%s", c ? "on" : "off");
        sim_result_t r;
        scenario_t s = { "thrash", 8, 64, -1, "lru", "global", NULL, c == 1, base.seed };
        if (!run_one(&s, &r)) continue;
        check_clean(&r);
        FILE *f = open_csv(name, "tick,util,pff,demand,active,suspended,frames_used");
        if (f) {
            int n; const tl_sample_t *tl = monitor_timeline(&n);
            for (int i = 0; i < n; i++)
                fprintf(f, "%llu,%.4f,%.5f,%.0f,%d,%d,%d\n", (unsigned long long)tl[i].t, tl[i].util, tl[i].pff,
                        tl[i].demand, tl[i].active, tl[i].suspended, tl[i].frames_used);
            fclose(f);
        }
        f = open_csv(ename, "tick,action,pid");
        if (f) {
            int n; const mon_event_t *ev = monitor_events(&n);
            for (int i = 0; i < n; i++)
                fprintf(f, "%llu,%s,%d\n", (unsigned long long)ev[i].t, ev[i].action == MON_SUSPEND ? "suspend" : "resume", ev[i].pid);
            fclose(f);
        }
    }
}

static void exp_pagetables(void)
{
    ui_title("pagetables · single-level versus two-level memory");
    FILE *f = open_csv("pagetables", "workload,pt,bytes,flat_bytes");
    if (!f) return;
    const char *wls[] = {"mixed", "interactive", "sparse"};
    for (size_t w = 0; w < ARRAY_LEN(wls); w++)
        for (int p = 0; p < 2; p++) {
            sim_result_t r;
            scenario_t s = { wls[w], 6, 64, -1, "lru", "global", p ? "twolevel" : "flat", false, base.seed };
            if (!run_one(&s, &r)) continue;
            check_clean(&r);
            fprintf(f, "%s,%s,%zu,%zu\n", wls[w], p ? "twolevel" : "flat", r.pt_bytes, r.pt_flat_bytes);
        }
    fclose(f);
}

static const struct { const char *name; void (*fn)(void); } studies[] = {
    {"policies", exp_policies}, {"tlb", exp_tlb}, {"multiprogramming", exp_multiprogramming},
    {"allocation", exp_allocation}, {"belady", exp_belady}, {"timeline", exp_timeline},
    {"pagetables", exp_pagetables},
};

static int cmd_experiment(int argc, char **argv)
{
    ui_banner("performance experiments");
    base = g_cfg;
    const char *which = argc > 0 ? argv[0] : "all";
    bool any = false;
    for (size_t i = 0; i < ARRAY_LEN(studies); i++) {
        if (strcmp(which, "all") && strcmp(which, studies[i].name)) continue;
        studies[i].fn();
        any = true;
    }
    if (!any) {
        fprintf(stderr, "vmtc: unknown experiment '%s'. Available: all", which);
        for (size_t i = 0; i < ARRAY_LEN(studies); i++) fprintf(stderr, " %s", studies[i].name);
        fprintf(stderr, "\n");
        return 1;
    }
    g_cfg = base;
    printf("\n");
    if (g_errors) { ui_warn("%d run(s) reported integrity or lock-order errors!", g_errors); return 2; }
    ui_ok("all runs clean: 0 integrity errors, 0 lock-order violations");
    ui_note("draw the graphs with:  python3 tools/report.py %s", opt_out);
    printf("\n");
    return 0;
}

__attribute__((constructor)) static void reg(void)
{
    command_register("experiment", "[all|policies|tlb|multiprogramming|allocation|belady|timeline|pagetables]",
                     "run the planned performance studies and write CSV results", 40, cmd_experiment);
}
