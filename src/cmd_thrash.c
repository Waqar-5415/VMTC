/*
 * vmtc thrash  - the thrashing demonstration: the same over-committed
 *                workload with and without load control.
 * vmtc belady  - Belady's anomaly: more frames, more faults.
 */
#include "command.h"
#include "config.h"
#include "monitor.h"
#include "options.h"
#include "policy.h"
#include "sim.h"
#include "trace.h"
#include "ui.h"
#include <stdio.h>
#include <string.h>

/* shrink a series to `w` points (mean per bucket) */
static void resample(const double *v, int n, double *out, int w)
{
    for (int i = 0; i < w; i++) {
        int a = (int)((long)i * n / w), b = (int)((long)(i + 1) * n / w);
        if (b <= a) b = a + 1;
        if (b > n) b = n;
        double s = 0;
        for (int k = a; k < b && k < n; k++) s += v[k];
        out[i] = n ? s / (b - a) : 0;
    }
}

static void print_timeline(const char *label, bool show_events)
{
    int n, ne;
    const tl_sample_t *tl = monitor_timeline(&n);
    const mon_event_t *ev = monitor_events(&ne);
    if (n < 2) return;
    enum { W = 64 };
    double util[4096], act[4096], pff[4096], u[W], a[W], f[W];
    int m = n > 4096 ? 4096 : n;
    for (int i = 0; i < m; i++) { util[i] = tl[i].util; act[i] = tl[i].active; pff[i] = tl[i].pff; }
    resample(util, m, u, W); resample(act, m, a, W); resample(pff, m, f, W);
    double amax = 1;
    for (int i = 0; i < m; i++) if (act[i] > amax) amax = act[i];
    printf("  %s%-22s%s\n", ui_c(UC_BOLD), label, ui_c(UC_RESET));
    printf("    CPU utilisation  "); ui_spark(u, W, 0, 1, UC_GREEN);  printf("  0-100%%\n");
    printf("    fault frequency  "); ui_spark(f, W, 0, 0.5, UC_AMBER); printf("  0-50%%\n");
    printf("    active processes "); ui_spark(a, W, 0, amax, UC_BLUE); printf("  0-%.0f\n", amax);
    if (show_events) {
        char line[W + 1];
        memset(line, ' ', W); line[W] = '\0';
        tick_t end = tl[n - 1].t ? tl[n - 1].t : 1;
        for (int i = 0; i < ne; i++) {
            int x = (int)((double)ev[i].t / (double)end * (W - 1));
            if (x >= 0 && x < W) line[x] = ev[i].action == MON_SUSPEND ? 'v' : '^';
        }
        printf("    control actions  %s%s%s  %sv suspend  ^ resume%s\n", ui_c(UC_RED), line, ui_c(UC_RESET),
               ui_c(UC_GREY), ui_c(UC_RESET));
    }
}

static int cmd_thrash(int argc, char **argv)
{
    (void)argc; (void)argv;
    ui_banner("thrashing, with and without load control");
    workload_t wl;
    int procs = 8;
    if (!workload_preset("thrash", procs, &wl)) return 1;
    ui_title("Workload: %d processes, over-committed memory", procs);
    workload_print(&wl);

    sim_result_t off, on;
    opt_set("control", "off");
    if (sim_run(&wl, &off, false) != 0) return 1;
    ui_title("Without control");
    print_timeline("timeline (left = start)", false);
    opt_set("control", "on");
    if (sim_run(&wl, &on, false) != 0) return 1;
    ui_title("With working-set load control");
    print_timeline("timeline (left = start)", true);

    ui_title("Comparison");
    ui_table_t t = { .ncols = 4 };
    const char *h[] = {"metric", "no control", "control", "change"};
    int w[] = {26, 12, 12, 10};
    for (int i = 0; i < 4; i++) { t.width[i] = w[i]; t.head[i] = h[i]; t.align[i] = i ? 'r' : 'l'; }
    ui_table_top(&t); ui_table_head(&t); ui_table_sep(&t);
    #define ROW(label, fmt, a, b, better_lower) do { \
        char c0[48], c1[32], c2[32], c3[32]; \
        snprintf(c0, sizeof c0, "%s", label); snprintf(c1, sizeof c1, fmt, a); snprintf(c2, sizeof c2, fmt, b); \
        snprintf(c3, sizeof c3, "%+.0f%%", ((a) != 0) ? ((double)(b) - (double)(a)) / (double)(a) * 100.0 : 0.0); \
        const char *cells[] = {c0, c1, c2, c3}; \
        bool good = better_lower ? (b) < (a) : (b) > (a); \
        ui_table_row(&t, cells, good ? UC_GREEN : UC_AMBER); } while (0)
    ROW("CPU utilisation (%)", "%.1f", off.cpu_util * 100, on.cpu_util * 100, 0);
    ROW("total time (ticks)", "%.0f", (double)off.total, (double)on.total, 1);
    ROW("page faults", "%.0f", (double)off.faults, (double)on.faults, 1);
    ROW("fault rate (%)", "%.2f", off.fault_rate * 100, on.fault_rate * 100, 1);
    ROW("avg turnaround (ticks)", "%.0f", off.avg_turnaround, on.avg_turnaround, 1);
    ROW("throughput (refs/1000 t)", "%.1f", off.throughput, on.throughput, 0);
    ui_table_bottom(&t);
    printf("\n");
    return (off.integrity_errors || on.integrity_errors) ? 2 : 0;
}

/* ---- Belady ----------------------------------------------------------------- */
static char opt_belady_refs[512];
static int  opt_belady_max;

__attribute__((constructor)) static void reg_opts(void)
{
    opt_register_str("belady", "belady-refs", opt_belady_refs, sizeof opt_belady_refs, "1 2 3 4 1 2 5 1 2 3 4 5", NULL,
                     "reference string for the Belady demonstration");
    opt_register_int("belady", "belady-max", &opt_belady_max, 7, 3, 12, "largest number of frames to try");
}

static int cmd_belady(int argc, char **argv)
{
    (void)argc; (void)argv;
    ui_banner("Belady's anomaly");
    uint32_t *pg; uint8_t *wr;
    long n = trace_parse(opt_belady_refs, &pg, &wr);
    if (n <= 0) { fprintf(stderr, "vmtc: bad reference string\n"); return 1; }
    ui_kv("reference string", "%s", opt_belady_refs);
    ui_note("FIFO can fault MORE when it is given MORE frames. Stack algorithms (LRU, OPT) never do.");
    printf("\n");

    const char *pols[] = {"fifo", "lru", "clock", "opt"};
    int np = 0;
    const char *use[4];
    for (int i = 0; i < 4; i++) if (policy_find(pols[i])) use[np++] = pols[i];
    ui_table_t t = { .ncols = 1 + np };
    t.width[0] = 7; t.head[0] = "frames"; t.align[0] = 'r';
    for (int i = 0; i < np; i++) { t.width[1 + i] = 26; t.head[1 + i] = use[i]; t.align[1 + i] = 'l'; }
    ui_table_top(&t); ui_table_head(&t); ui_table_sep(&t);
    long prev[4] = {-1, -1, -1, -1};
    int anomalies = 0;
    char saved[16];
    snprintf(saved, sizeof saved, "%s", g_cfg.policy);
    for (int f = 1; f <= opt_belady_max; f++) {
        char cell[4][128], c0[16];
        snprintf(c0, sizeof c0, "%d", f);
        const char *cells[5] = {c0};
        for (int i = 0; i < np; i++) {
            g_cfg.frames = f;
            snprintf(g_cfg.policy, sizeof g_cfg.policy, "%s", use[i]);
            trace_result_t r;
            trace_run(pg, wr, (size_t)n, false, &r);
            int bar = (int)(r.fault_rate * 10 + 0.5);
            char b[64] = "";
            for (int k = 0; k < 10; k++) strcat(b, k < bar ? "█" : "░");
            bool up = prev[i] >= 0 && (long)r.faults > prev[i];
            if (up) anomalies++;
            snprintf(cell[i], sizeof cell[i], "%2llu %s%s", (unsigned long long)r.faults, b, up ? " ▲ anomaly" : "");
            cells[1 + i] = cell[i];
            prev[i] = (long)r.faults;
        }
        ui_table_row(&t, cells, UC_RESET);
    }
    ui_table_bottom(&t);
    snprintf(g_cfg.policy, sizeof g_cfg.policy, "%s", saved);
    printf("\n");
    if (anomalies) ui_warn("%d anomalous step(s) found: more frames produced more page faults.", anomalies);
    else ui_ok("no anomaly for this string.");
    printf("\n");
    free(pg); free(wr);
    return 0;
}

__attribute__((constructor)) static void reg_cmds(void)
{
    command_register("thrash", "[--policy=lru] [--frames=64] [--victim=largest-ws]",
                     "demonstrate thrashing and its automatic recovery (control off vs on)", 30, cmd_thrash);
    command_register("belady", "[--belady-refs=\"1 2 3 ...\"]",
                     "demonstrate Belady's anomaly for every policy", 31, cmd_belady);
}
