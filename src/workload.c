#include "workload.h"
#include "config.h"
#include "options.h"
#include "proc.h"
#include "ui.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int  opt_procs;
static int  opt_refs;
static int  opt_write_pct;
static int  opt_locality;
static int  opt_phase;
char g_workload_name[128];
char g_workload_file[256];

__attribute__((constructor)) static void reg(void)
{
    opt_register_str("Workload", "workload", g_workload_name, sizeof g_workload_name, "mixed", NULL,
                     "preset: mixed|locality|thrash|scale|interactive|batch|sparse|protection|loops");
    opt_register_str("Workload", "workload-file", g_workload_file, sizeof g_workload_file, "", NULL,
                     "load processes from a workload file (see workloads/*.wl)");
    opt_register_int("Workload", "procs", &opt_procs, 6, 1, MAX_PROCS, "number of processes in a preset");
    opt_register_int("Workload", "refs-per-proc", &opt_refs, 6000, 10, 5000000, "references per process (presets)");
    opt_register_int("Workload", "write-pct", &opt_write_pct, 25, 0, 100, "percentage of writes (presets)");
    opt_register_int("Workload", "locality-pct", &opt_locality, 92, 0, 100, "% of references inside the locality window");
    opt_register_int("Workload", "phase", &opt_phase, 800, 10, 1000000, "references per locality phase");
}

const char *const workload_preset_names[] = {"mixed", "locality", "thrash", "interactive", "batch", "sparse",
                                             "protection", "loops", "scale", NULL};

static wl_proc_t *add(workload_t *wl, const char *name, const char *pattern)
{
    wl_proc_t *p = &wl->p[wl->n++];
    memset(p, 0, sizeof *p);
    snprintf(p->name, sizeof p->name, "%.20s%d", name, wl->n);
    snprintf(p->pattern, sizeof p->pattern, "%s", pattern);
    p->vpages = 512; p->ws = 16; p->refs = (uint32_t)opt_refs; p->write_pct = (uint32_t)opt_write_pct;
    p->phase = (uint32_t)opt_phase; p->locality_pct = (uint32_t)opt_locality;
    return p;
}

bool workload_preset(const char *name, int n, workload_t *wl)
{
    memset(wl, 0, sizeof *wl);
    if (n <= 0) n = opt_procs;
    if (n > MAX_PROCS) n = MAX_PROCS;
    snprintf(wl->title, sizeof wl->title, "%s", name);
    int frames = g_cfg.frames;

    if (!strcmp(name, "locality")) {
        for (int i = 0; i < n; i++) {
            wl_proc_t *p = add(wl, "loc", "locality");
            p->ws = (uint32_t)MAX(4, frames / (n + 1));
            p->vpages = p->ws * 12;
            p->ro_pages = p->ws / 4;
        }
    } else if (!strcmp(name, "thrash")) {
        /* total working set is about 1.8x physical memory: classic thrashing */
        for (int i = 0; i < n; i++) {
            wl_proc_t *p = add(wl, "job", "locality");
            p->ws = (uint32_t)MAX(4, (frames * 9 / 5) / n);
            p->vpages = p->ws * 10;
            p->ro_pages = p->ws / 5;
            p->locality_pct = 97;
            p->arrival = (uint32_t)(i * 20);
        }
    } else if (!strcmp(name, "scale")) {
        /* n identical processes with a FIXED working set: used to measure CPU
         * utilisation against the degree of multiprogramming */
        for (int i = 0; i < n; i++) {
            wl_proc_t *p = add(wl, "p", "locality");
            p->ws = (uint32_t)MAX(4, frames / 6);
            p->vpages = p->ws * 10;
            p->ro_pages = p->ws / 5;
            p->locality_pct = 97;
            p->arrival = 0;
        }
    } else if (!strcmp(name, "interactive")) {
        for (int i = 0; i < n; i++) {
            wl_proc_t *p = add(wl, "ui", i % 3 == 2 ? "zipf" : "locality");
            p->ws = (uint32_t)MAX(3, frames / (2 * n) + 2);
            p->vpages = 256;
            p->ro_pages = 16;
            p->refs = (uint32_t)(opt_refs / 2);
            p->arrival = (uint32_t)(i * 400);
            p->write_pct = 15;
        }
    } else if (!strcmp(name, "batch")) {
        for (int i = 0; i < n; i++) {
            wl_proc_t *p = add(wl, "batch", i % 2 ? "sequential" : "loop");
            p->vpages = (uint32_t)MAX(64, frames);
            p->ws = (uint32_t)MAX(8, frames / 3);
            p->ro_pages = 8;
            p->write_pct = 10;
        }
    } else if (!strcmp(name, "sparse")) {
        /* huge, mostly empty address spaces: shows why two-level tables exist */
        for (int i = 0; i < n; i++) {
            wl_proc_t *p = add(wl, "sparse", "locality");
            p->vpages = 400000;
            p->ws = (uint32_t)MAX(4, frames / (n + 1));
            p->ro_pages = 64;
            p->phase = 1500;
            p->locality_pct = 100;            /* touches only a few 4 MiB regions */
        }
    } else if (!strcmp(name, "protection")) {
        for (int i = 0; i < n; i++) {
            wl_proc_t *p = add(wl, i == 0 ? "rogue" : "good", "locality");
            p->ws = 8; p->vpages = 128; p->ro_pages = 16;
            p->refs = (uint32_t)MIN(opt_refs, 3000);
            p->bad_pct = (i == 0) ? 1 : 0;
        }
    } else if (!strcmp(name, "loops")) {
        for (int i = 0; i < n; i++) {
            wl_proc_t *p = add(wl, "loop", "loop");
            p->ws = (uint32_t)MAX(4, frames / n + 1 + i);
            p->vpages = p->ws * 2;
            p->ro_pages = 2;
        }
    } else if (!strcmp(name, "mixed")) {
        static const char *pat[] = {"locality", "loop", "random", "zipf", "sequential", "locality"};
        for (int i = 0; i < n; i++) {
            wl_proc_t *p = add(wl, pat[i % 6], pat[i % 6]);
            p->ws = (uint32_t)MAX(4, (frames * 3 / 4) / n + (i % 3) * 2);
            p->vpages = MAX(p->ws * 8, 128u);
            if (!strcmp(pat[i % 6], "sequential")) p->vpages = p->ws + p->ws / 2;   /* a sweep that nearly fits */
            p->ro_pages = p->ws / 4;
            p->arrival = (uint32_t)(i * 150);
        }
    } else {
        return false;
    }
    for (int i = 0; i < wl->n; i++) if (wl->p[i].ws > wl->p[i].vpages) wl->p[i].vpages = wl->p[i].ws;
    return true;
}

/* ---- workload files ---------------------------------------------------- */
static void set_field(wl_proc_t *p, int *count, const char *k, const char *v)
{
    uint32_t n = (uint32_t)strtoul(v, NULL, 10);
    if (!strcmp(k, "name")) snprintf(p->name, sizeof p->name, "%s", v);
    else if (!strcmp(k, "pattern")) snprintf(p->pattern, sizeof p->pattern, "%s", v);
    else if (!strcmp(k, "vpages")) p->vpages = n;
    else if (!strcmp(k, "ro_pages")) p->ro_pages = n;
    else if (!strcmp(k, "ws")) p->ws = n;
    else if (!strcmp(k, "refs")) p->refs = n;
    else if (!strcmp(k, "arrival")) p->arrival = n;
    else if (!strcmp(k, "write_pct")) p->write_pct = n;
    else if (!strcmp(k, "phase")) p->phase = n;
    else if (!strcmp(k, "locality_pct")) p->locality_pct = n;
    else if (!strcmp(k, "bad_pct")) p->bad_pct = n;
    else if (!strcmp(k, "count")) *count = (int)n;
    else fprintf(stderr, "vmtc: workload file: unknown key '%s'\n", k);
}

bool workload_load(const char *path, workload_t *wl)
{
    FILE *f = fopen(path, "r");
    if (!f) { fprintf(stderr, "vmtc: cannot open workload file '%s'\n", path); return false; }
    memset(wl, 0, sizeof *wl);
    snprintf(wl->title, sizeof wl->title, "%s", path);
    char line[256];
    wl_proc_t *cur = NULL;
    int count = 1;
    bool ok = true;

    #define FLUSH() do { \
        if (cur) { \
            for (int c = 1; c < count && wl->n < MAX_PROCS; c++) { \
                wl->p[wl->n] = *cur; \
                snprintf(wl->p[wl->n].name, sizeof wl->p[wl->n].name, "%.20s.%d", cur->name, c + 1); \
                wl->p[wl->n].arrival += (uint32_t)(c * 0); \
                wl->n++; \
            } \
        } } while (0)

    while (fgets(line, sizeof line, f)) {
        char *s = line;
        while (isspace((unsigned char)*s)) s++;
        if (*s == '#' || *s == ';' || !*s) continue;
        if (*s == '[') {
            FLUSH();
            if (wl->n >= MAX_PROCS) { ok = false; break; }
            cur = &wl->p[wl->n++];
            memset(cur, 0, sizeof *cur);
            snprintf(cur->name, sizeof cur->name, "proc%d", wl->n);
            snprintf(cur->pattern, sizeof cur->pattern, "locality");
            cur->vpages = 256; cur->ws = 16; cur->refs = 5000; cur->write_pct = 25;
            cur->phase = 800; cur->locality_pct = 92;
            count = 1;
            continue;
        }
        char *eq = strchr(s, '=');
        if (!eq || !cur) { fprintf(stderr, "vmtc: %s: bad line: %s", path, line); ok = false; continue; }
        *eq = '\0';
        char *k = s, *v = eq + 1;
        for (char *e = k + strlen(k); e > k && isspace((unsigned char)e[-1]);) *--e = '\0';
        while (isspace((unsigned char)*v)) v++;
        for (char *e = v + strlen(v); e > v && isspace((unsigned char)e[-1]);) *--e = '\0';
        set_field(cur, &count, k, v);
    }
    FLUSH();
    #undef FLUSH
    fclose(f);
    if (wl->n == 0) { fprintf(stderr, "vmtc: workload file '%s' defines no [process]\n", path); return false; }
    for (int i = 0; i < wl->n; i++) if (wl->p[i].ws > wl->p[i].vpages) wl->p[i].vpages = wl->p[i].ws;
    return ok;
}

/* ---- reference string generation --------------------------------------- */
static uint32_t gen_page(const wl_proc_t *w, rng_t *r, uint32_t i, uint32_t *base)
{
    uint32_t ws = w->ws ? w->ws : 1;
    if (ws > w->vpages) ws = w->vpages;
    if (!strcmp(w->pattern, "sequential")) return i % w->vpages;
    if (!strcmp(w->pattern, "loop"))       return i % ws;
    if (!strcmp(w->pattern, "random"))     return rng_range(r, ws);
    if (!strcmp(w->pattern, "zipf")) {
        double u = rng_double(r);
        uint32_t k = (uint32_t)(ws * u * u * u);
        return k >= ws ? ws - 1 : k;
    }
    /* locality (default) */
    uint32_t phase = w->phase ? w->phase : 1;
    if (i % phase == 0) *base = w->vpages > ws ? rng_range(r, w->vpages - ws + 1) : 0;
    if (rng_range(r, 100) < w->locality_pct) return *base + rng_range(r, ws);
    return rng_range(r, w->vpages);
}

int workload_instantiate(const workload_t *wl, uint64_t seed)
{
    for (int k = 0; k < wl->n; k++) {
        const wl_proc_t *w = &wl->p[k];
        rng_t r;
        rng_seed(&r, seed * 1000003ull + (uint64_t)k * 7919ull + 1);
        ref_t *refs = xmalloc(sizeof(ref_t) * (w->refs ? w->refs : 1));
        uint32_t base = 0;
        for (uint32_t i = 0; i < w->refs; i++) {
            uint32_t page = gen_page(w, &r, i, &base);
            bool write = rng_range(&r, 100) < w->write_pct;
            if (page < w->ro_pages) write = false;                 /* legal programs never write to code */
            uint32_t off = rng_range(&r, PAGE_SIZE);
            if (w->bad_pct && rng_range(&r, 1000) < w->bad_pct * 10) {   /* inject an illegal access */
                if (w->ro_pages && (rng_next(&r) & 1)) { page = rng_range(&r, w->ro_pages); write = true; }
                else page = w->vpages + rng_range(&r, 64);
            }
            refs[i].vaddr = (page << PAGE_SHIFT) | off;
            refs[i].write = write;
        }
        proc_spec_t spec = { .name = w->name, .vpages = w->vpages, .ro_pages = w->ro_pages, .demand = w->ws,
                             .arrival = w->arrival, .refs = refs, .nrefs = w->refs };
        if (!proc_create(&spec)) { free(refs); return -1; }
    }
    return wl->n;
}

void workload_print(const workload_t *wl)
{
    ui_table_t t = { .ncols = 8 };
    const char *h[] = {"pid", "name", "pattern", "pages", "demand", "refs", "arrival", "writes"};
    int w[] = {3, 14, 10, 7, 6, 7, 7, 6};
    for (int i = 0; i < 8; i++) { t.width[i] = w[i]; t.head[i] = h[i]; t.align[i] = (i == 1 || i == 2) ? 'l' : 'r'; }
    ui_table_top(&t); ui_table_head(&t); ui_table_sep(&t);
    long total_demand = 0;
    for (int i = 0; i < wl->n; i++) {
        const wl_proc_t *p = &wl->p[i];
        char c[8][32];
        snprintf(c[0], 32, "%d", i); snprintf(c[1], 32, "%s", p->name); snprintf(c[2], 32, "%s", p->pattern);
        snprintf(c[3], 32, "%u", p->vpages); snprintf(c[4], 32, "%u", p->ws); snprintf(c[5], 32, "%u", p->refs);
        snprintf(c[6], 32, "%u", p->arrival); snprintf(c[7], 32, "%u%%", p->write_pct);
        const char *cells[8] = {c[0], c[1], c[2], c[3], c[4], c[5], c[6], c[7]};
        ui_table_row(&t, cells, UC_RESET);
        total_demand += p->ws;
    }
    ui_table_bottom(&t);
    printf("  %stotal declared demand %ld pages  vs  %d frames%s  %s\n", ui_c(UC_GREY), total_demand, g_cfg.frames,
           ui_c(UC_RESET), total_demand > g_cfg.frames ? "(memory is over-committed)" : "(memory is sufficient)");
}
