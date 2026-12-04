#include "log.h"
#include "klock.h"
#include "options.h"
#include "simclock.h"
#include "ui.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static int  g_level;
static char g_path[256];
static FILE *g_file;
static klock_t g_log_lock = KLOCK_INIT(LK_LOG, "log");

__attribute__((constructor)) static void log_register(void)
{
    opt_register_int("Output", "verbose", &g_level, 0, 0, 3,
                     "event detail: 0 off, 1 summary, 2 faults/evictions, 3 every reference");
    opt_register_str("Output", "log", g_path, sizeof g_path, "", NULL,
                     "also write the event log to this file");
}

static const struct { const char *tag; ui_color_t color; } cats[] = {
    [EV_SYS]   = {"SYS  ", UC_GREY},   [EV_MMU]   = {"MMU  ", UC_BLUE},
    [EV_FAULT] = {"FAULT", UC_AMBER},  [EV_EVICT] = {"EVICT", UC_VIOLET},
    [EV_IO]    = {"IO   ", UC_ACCENT}, [EV_SCHED] = {"SCHED", UC_GREEN},
    [EV_LOAD]  = {"LOAD ", UC_RED},    [EV_MON]   = {"MON  ", UC_AMBER},
};

void log_open(void)
{
    log_close();
    if (g_path[0]) {
        g_file = fopen(g_path, "w");
        if (!g_file) fprintf(stderr, "vmtc: cannot write log file '%s'\n", g_path);
    }
}

void log_close(void)
{
    if (g_file) { fclose(g_file); g_file = NULL; }
}

bool log_enabled(int level) { return g_level >= level || (g_file && level <= 3); }

void log_event(int level, ev_cat_t cat, const char *fmt, ...)
{
    bool to_screen = g_level >= level;
    if (!to_screen && !g_file) return;

    char msg[384];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);

    klock_lock(&g_log_lock);
    unsigned long long t = (unsigned long long)sim_now();
    if (to_screen)
        printf("  %s%8llu%s %s%s%s  %s\n", ui_c(UC_GREY), t, ui_c(UC_RESET),
               ui_c(cats[cat].color), cats[cat].tag, ui_c(UC_RESET), msg);
    if (g_file) fprintf(g_file, "%llu %s %s\n", t, cats[cat].tag, msg);
    klock_unlock(&g_log_lock);
}
