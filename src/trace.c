#include "trace.h"
#include "config.h"
#include "fault.h"
#include "frame.h"
#include "mmu.h"
#include "policy.h"
#include "proc.h"
#include "simclock.h"
#include "stats.h"
#include "ui.h"
#include "vm.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

long trace_parse(const char *text, uint32_t **pages, uint8_t **writes)
{
    size_t cap = 64, n = 0;
    uint32_t *pg = xmalloc(cap * sizeof *pg);
    uint8_t *wr = xmalloc(cap);
    const char *s = text;
    while (*s) {
        while (*s && (isspace((unsigned char)*s) || *s == ',')) s++;
        if (!*s) break;
        if (!isdigit((unsigned char)*s)) { free(pg); free(wr); return -1; }
        char *end;
        unsigned long v = strtoul(s, &end, 10);
        if (v >= MAX_VPAGES) { free(pg); free(wr); return -1; }
        bool w = false;
        if (*end == 'w' || *end == 'W') { w = true; end++; }
        if (n == cap) { cap *= 2; pg = xrealloc(pg, cap * sizeof *pg); wr = xrealloc(wr, cap); }
        pg[n] = (uint32_t)v;
        wr[n] = w;
        n++;
        s = end;
    }
    *pages = pg;
    *writes = wr;
    return (long)n;
}

/* one line of the step table: which page sits in each frame */
static void frame_cells(char cells[][24], int nshow)
{
    for (int f = 0; f < nshow; f++) {
        if (g_frames[f].state == FRAME_USED) snprintf(cells[f], 24, "%u", g_frames[f].vpn);
        else snprintf(cells[f], 24, "·");
    }
}

int trace_run(const uint32_t *pages, const uint8_t *writes, size_t n, bool show_table, trace_result_t *out)
{
    if (vm_boot() != 0) return -1;

    uint32_t maxp = 0;
    for (size_t i = 0; i < n; i++) if (pages[i] > maxp) maxp = pages[i];
    ref_t *refs = xmalloc(sizeof(ref_t) * (n ? n : 1));
    for (size_t i = 0; i < n; i++) {
        refs[i].vaddr = (pages[i] << PAGE_SHIFT) | (uint32_t)((pages[i] * 37u + i * 13u + 16u) & PAGE_MASK);
        refs[i].write = writes ? writes[i] : 0;
    }
    proc_spec_t spec = { .name = "trace", .vpages = maxp + 1, .ro_pages = 0, .demand = (uint32_t)g_cfg.frames,
                         .arrival = 0, .refs = refs, .nrefs = n };
    proc_t *p = proc_create(&spec);
    if (!p) { free(refs); vm_halt(); return -1; }
    p->state = PS_RUNNING;

    int nshow = MIN(g_nframes, 8);        /* table helper supports 12 columns */
    ui_table_t t = { .ncols = 4 + nshow };
    t.width[0] = 4; t.align[0] = 'r'; t.head[0] = "#";
    t.width[1] = 5; t.align[1] = 'r'; t.head[1] = "page";
    t.width[2] = 6; t.align[2] = 'l'; t.head[2] = "result";
    static char heads[8][8];
    for (int f = 0; f < nshow; f++) {
        snprintf(heads[f], sizeof heads[f], "f%d", f);
        t.width[3 + f] = 4; t.align[3 + f] = 'r'; t.head[3 + f] = heads[f];
    }
    t.width[3 + nshow] = 22; t.align[3 + nshow] = 'l'; t.head[3 + nshow] = "eviction";
    if (show_table) { ui_table_top(&t); ui_table_head(&t); ui_table_sep(&t); }

    for (size_t i = 0; i < n; i++) {
        p->pos = i;
        mmu_result_t res;
        bool faulted = false;
        char evict[40] = "";
        mmu_status_t st = mmu_access(p, &refs[i], &res);
        if (st == MMU_FAULT) {
            faulted = true;
            fault_req_t req;
            if (fault_begin(p, res.vpn, refs[i].write, &req) != FAULT_PENDING) { die("no frame available"); }
            if (req.victim_pid >= 0)
                snprintf(evict, sizeof evict, "page %u out%s", req.victim_vpn, req.victim_dirty ? " (dirty)" : "");
            sim_advance_busy(g_cfg.fault_cost);
            sim_advance_idle_to(sim_now() + req.service);
            fault_finish(&req);
            st = mmu_access(p, &refs[i], &res);
        }
        if (st != MMU_OK) {
            if (show_table) {
                const char *cells[16] = {0};
                char num[24], pg[24];
                snprintf(num, sizeof num, "%zu", i + 1);
                snprintf(pg, sizeof pg, "%u", pages[i]);
                cells[0] = num; cells[1] = pg; cells[2] = "DENIED";
                for (int f = 0; f < nshow; f++) cells[3 + f] = "";
                cells[3 + nshow] = mmu_status_name(st);
                ui_table_row(&t, cells, UC_RED);
            }
            continue;
        }
        sim_advance_busy(1);

        if (show_table) {
            char fc[8][24], num[24], pg[24];
            frame_cells(fc, nshow);
            snprintf(num, sizeof num, "%zu", i + 1);
            snprintf(pg, sizeof pg, "%u%s", pages[i], refs[i].write ? "w" : "");
            const char *cells[16];
            cells[0] = num; cells[1] = pg; cells[2] = faulted ? "FAULT" : "hit";
            for (int f = 0; f < nshow; f++) cells[3 + f] = fc[f];
            cells[3 + nshow] = evict;
            ui_table_row(&t, cells, faulted ? UC_AMBER : UC_GREEN);
        }
    }
    if (show_table) ui_table_bottom(&t);

    if (out) {
        memset(out, 0, sizeof *out);
        out->refs = n;
        out->faults = p->faults;
        out->hits = n - p->faults;
        out->evictions = STAT_GET(evictions);
        out->writebacks = STAT_GET(page_outs);
        out->tlb_hits = p->tlb_hits;
        out->tlb_misses = p->tlb_misses;
        out->ticks = sim_now();
        out->fault_rate = n ? (double)p->faults / (double)n : 0;
        out->tlb_hit_ratio = (p->tlb_hits + p->tlb_misses) ? (double)p->tlb_hits / (double)(p->tlb_hits + p->tlb_misses) : 0;
        out->eat = n ? (double)sim_now() / (double)n : 0;
        out->integrity_errors = STAT_GET(integrity_errors);
    }
    vm_halt();                      /* also frees refs: the process owns them */
    return 0;
}
