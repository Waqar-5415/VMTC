/*
 * vmtc trace - replay one reference string and show every step.
 */
#include "command.h"
#include "config.h"
#include "options.h"
#include "policy.h"
#include "trace.h"
#include "ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char  opt_refs[4096];
static char  opt_refs_file[256];
static bool  opt_table = true;
static bool  opt_compare = false;

/* the classic textbook string: FIFO 15 faults, LRU 12, OPT 9 with 3 frames */
#define TEXTBOOK "7 0 1 2 0 3 0 4 2 3 0 3 2 1 2 0 1 7 0 1"

__attribute__((constructor)) static void reg_opts(void)
{
    opt_register_str("trace", "refs", opt_refs, sizeof opt_refs, "", NULL,
                     "page reference string, e.g. \"7 0 1 2w 0\" (w = write)");
    opt_register_str("trace", "refs-file", opt_refs_file, sizeof opt_refs_file, "", NULL,
                     "read the reference string from a file");
    opt_register_bool("trace", "table", &opt_table, true, "print the step-by-step table");
    opt_register_bool("trace", "compare", &opt_compare, false, "run every available policy and compare them");
}

static char *slurp(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *b = xmalloc((size_t)n + 1);
    size_t got = fread(b, 1, (size_t)n, f);
    b[got] = '\0';
    fclose(f);
    return b;
}

static void print_summary(const char *label, const trace_result_t *r)
{
    ui_title("Result · %s · %d frames", label, g_cfg.frames);
    ui_kv("references", "%llu", (unsigned long long)r->refs);
    ui_kv("page faults", "%s%llu%s", ui_c(UC_AMBER), (unsigned long long)r->faults, ui_c(UC_RESET));
    ui_kv("hits", "%s%llu%s", ui_c(UC_GREEN), (unsigned long long)r->hits, ui_c(UC_RESET));
    printf("  %-26s ", "fault rate");
    ui_bar(r->fault_rate, 24, UC_AMBER);
    printf(" %.1f%%\n", r->fault_rate * 100);
    ui_kv("evictions / write-backs", "%llu / %llu", (unsigned long long)r->evictions, (unsigned long long)r->writebacks);
    if (r->tlb_hits + r->tlb_misses)
        ui_kv("TLB hit ratio", "%.1f%%  (%llu hits, %llu misses)", r->tlb_hit_ratio * 100,
              (unsigned long long)r->tlb_hits, (unsigned long long)r->tlb_misses);
    ui_kv("effective access time", "%.2f ticks / reference", r->eat);
    ui_kv("integrity errors", "%s%llu%s", r->integrity_errors ? ui_c(UC_RED) : ui_c(UC_GREEN),
          (unsigned long long)r->integrity_errors, ui_c(UC_RESET));
}

static int cmd_trace(int argc, char **argv)
{
    (void)argc; (void)argv;
    ui_banner("reference string trace");

    char *text = NULL;
    if (opt_refs_file[0]) {
        text = slurp(opt_refs_file);
        if (!text) { fprintf(stderr, "vmtc: cannot read '%s'\n", opt_refs_file); return 1; }
    } else {
        text = xstrdup(opt_refs[0] ? opt_refs : TEXTBOOK);
    }
    if (!opt_was_set("frames")) g_cfg.frames = 3;        /* classic teaching setup */

    uint32_t *pages; uint8_t *writes;
    long n = trace_parse(text, &pages, &writes);
    if (n <= 0) { fprintf(stderr, "vmtc: could not parse the reference string\n"); free(text); return 1; }
    ui_kv("reference string", "%ld references%s", n, opt_refs[0] || opt_refs_file[0] ? "" : "  (textbook example)");

    if (!opt_compare) {
        ui_kv("policy", "%s", g_cfg.policy);
        printf("\n");
        trace_result_t r;
        if (trace_run(pages, writes, (size_t)n, opt_table && g_cfg.frames <= 8, &r) != 0) { free(text); return 1; }
        print_summary(g_cfg.policy, &r);
        printf("\n");
    } else {
        char saved[16];
        snprintf(saved, sizeof saved, "%s", g_cfg.policy);
        ui_title("Policy comparison · %d frames · %ld references", g_cfg.frames, n);
        trace_result_t res[16];
        const policy_ops_t *pol[16];
        int np = 0;
        uint64_t best = UINT64_MAX;
        for (int i = 0; i < policy_count() && np < 16; i++) {
            pol[np] = policy_at(i);
            snprintf(g_cfg.policy, sizeof g_cfg.policy, "%s", pol[np]->name);
            if (trace_run(pages, writes, (size_t)n, false, &res[np]) != 0) continue;
            if (res[np].faults < best) best = res[np].faults;
            np++;
        }
        snprintf(g_cfg.policy, sizeof g_cfg.policy, "%s", saved);
        ui_table_t t = { .ncols = 5 };
        const char *h[] = {"policy", "faults", "fault rate", "write-backs", "EAT"};
        int w[] = {20, 6, 28, 11, 8};
        for (int i = 0; i < 5; i++) { t.width[i] = w[i]; t.head[i] = h[i]; t.align[i] = i == 0 || i == 2 ? 'l' : 'r'; }
        ui_table_top(&t); ui_table_head(&t); ui_table_sep(&t);
        for (int i = 0; i < np; i++) {
            char c0[48], c1[16], c2[160], c3[16], c4[16];
            snprintf(c0, sizeof c0, "%s %s", pol[i]->name, res[i].faults == best ? "★" : " ");
            snprintf(c1, sizeof c1, "%llu", (unsigned long long)res[i].faults);
            int full = (int)(res[i].fault_rate * 20 + 0.5);
            char bar[96] = "";
            for (int k = 0; k < 20; k++) strcat(bar, k < full ? "█" : "░");
            snprintf(c2, sizeof c2, "%s %4.1f%%", bar, res[i].fault_rate * 100);
            snprintf(c3, sizeof c3, "%llu", (unsigned long long)res[i].writebacks);
            snprintf(c4, sizeof c4, "%.2f", res[i].eat);
            const char *cells[] = {c0, c1, c2, c3, c4};
            ui_table_row(&t, cells, res[i].faults == best ? UC_GREEN : UC_RESET);
        }
        ui_table_bottom(&t);
        printf("\n  %s★ fewest faults%s\n\n", ui_c(UC_GREY), ui_c(UC_RESET));
    }
    free(pages); free(writes); free(text);
    return 0;
}

__attribute__((constructor)) static void reg_cmd(void)
{
    command_register("trace", "[--refs=\"7 0 1 2\"] [--frames=3] [--policy=lru] [--compare]",
                     "replay a reference string through the MMU, step by step", 10, cmd_trace);
}
