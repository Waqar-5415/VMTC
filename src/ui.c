#include "ui.h"
#include "options.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

bool g_ui_color = false;
bool g_ui_quiet = false;
static bool opt_color = true;

static const char *codes[UC_COUNT] = {
    [UC_RESET]  = "\x1b[0m",
    [UC_BOLD]   = "\x1b[1m",
    [UC_DIM]    = "\x1b[2m",
    [UC_ACCENT] = "\x1b[38;2;45;212;191m",
    [UC_VIOLET] = "\x1b[38;2;167;139;250m",
    [UC_AMBER]  = "\x1b[38;2;251;191;36m",
    [UC_GREEN]  = "\x1b[38;2;74;222;128m",
    [UC_RED]    = "\x1b[38;2;248;113;113m",
    [UC_BLUE]   = "\x1b[38;2;96;165;250m",
    [UC_GREY]   = "\x1b[38;2;148;163;184m",
};

const char *ui_c(ui_color_t c) { return g_ui_color ? codes[c] : ""; }

__attribute__((constructor)) static void ui_register(void)
{
    opt_register_bool("Output", "color", &opt_color, true, "use colours when writing to a terminal");
    opt_register_bool("Output", "quiet", &g_ui_quiet, false, "suppress banner and decorative output");
}

void ui_init(void)
{
    const char *nc = getenv("NO_COLOR");
    g_ui_color = opt_color && isatty(STDOUT_FILENO) && !(nc && *nc);
}

void ui_banner(const char *subtitle)
{
    if (g_ui_quiet) return;
    static const char *art[] = {
        " ██╗   ██╗███╗   ███╗████████╗ ██████╗",
        " ██║   ██║████╗ ████║╚══██╔══╝██╔════╝",
        " ██║   ██║██╔████╔██║   ██║   ██║     ",
        " ╚██╗ ██╔╝██║╚██╔╝██║   ██║   ██║     ",
        "  ╚████╔╝ ██║ ╚═╝ ██║   ██║   ╚██████╗",
        "   ╚═══╝  ╚═╝     ╚═╝   ╚═╝    ╚═════╝",
    };
    /* teal -> violet gradient, one step per line */
    static const int rgb[6][3] = {
        {45, 212, 191}, {64, 196, 205}, {84, 180, 219},
        {110, 168, 235}, {138, 154, 245}, {167, 139, 250},
    };
    putchar('\n');
    for (int i = 0; i < 6; i++) {
        if (g_ui_color) printf("\x1b[38;2;%d;%d;%dm%s\x1b[0m\n", rgb[i][0], rgb[i][1], rgb[i][2], art[i]);
        else printf("%s\n", art[i]);
    }
    printf("\n %sVirtual Memory Manager with Thrashing Control%s %s· v%s%s\n",
           ui_c(UC_BOLD), ui_c(UC_RESET), ui_c(UC_GREY), VMTC_VERSION, ui_c(UC_RESET));
    printf(" %sdemand paging · TLB · FIFO/LRU/Clock/Optimal · working-set model%s\n",
           ui_c(UC_GREY), ui_c(UC_RESET));
    if (subtitle && *subtitle) printf("\n %s▍%s %s\n", ui_c(UC_ACCENT), ui_c(UC_RESET), subtitle);
    putchar('\n');
}

void ui_rule(int width)
{
    printf("%s", ui_c(UC_GREY));
    for (int i = 0; i < width; i++) fputs("─", stdout);
    printf("%s\n", ui_c(UC_RESET));
}

void ui_title(const char *fmt, ...)
{
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    printf("\n%s%s▌ %s%s\n", ui_c(UC_BOLD), ui_c(UC_VIOLET), buf, ui_c(UC_RESET));
    ui_rule(64);
}

void ui_kv(const char *key, const char *fmt, ...)
{
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    printf("  %s%-26s%s %s\n", ui_c(UC_GREY), key, ui_c(UC_RESET), buf);
}

static void say(ui_color_t c, const char *glyph, const char *fmt, va_list ap)
{
    char buf[512];
    vsnprintf(buf, sizeof buf, fmt, ap);
    printf("  %s%s%s %s\n", ui_c(c), glyph, ui_c(UC_RESET), buf);
}
void ui_note(const char *fmt, ...) { va_list ap; va_start(ap, fmt); say(UC_BLUE,  "●", fmt, ap); va_end(ap); }
void ui_ok(const char *fmt, ...)   { va_list ap; va_start(ap, fmt); say(UC_GREEN, "✔", fmt, ap); va_end(ap); }
void ui_warn(const char *fmt, ...) { va_list ap; va_start(ap, fmt); say(UC_AMBER, "▲", fmt, ap); va_end(ap); }

void ui_bar(double frac, int width, ui_color_t color)
{
    if (frac < 0) frac = 0;
    if (frac > 1) frac = 1;
    int full = (int)(frac * width + 0.5);
    printf("%s", ui_c(color));
    for (int i = 0; i < full; i++) fputs("█", stdout);
    printf("%s", ui_c(UC_GREY));
    for (int i = full; i < width; i++) fputs("░", stdout);
    printf("%s", ui_c(UC_RESET));
}

void ui_spark(const double *v, int n, double lo, double hi, ui_color_t color)
{
    static const char *g[8] = {"▁", "▂", "▃", "▄", "▅", "▆", "▇", "█"};
    printf("%s", ui_c(color));
    for (int i = 0; i < n; i++) {
        double f = hi > lo ? (v[i] - lo) / (hi - lo) : 0;
        int k = (int)(f * 7 + 0.5);
        if (k < 0) k = 0;
        if (k > 7) k = 7;
        fputs(g[k], stdout);
    }
    printf("%s", ui_c(UC_RESET));
}

/* ---- table ------------------------------------------------------------- */
static void hline(const ui_table_t *t, const char *l, const char *m, const char *r)
{
    printf("  %s%s", ui_c(UC_GREY), l);
    for (int c = 0; c < t->ncols; c++) {
        for (int i = 0; i < t->width[c] + 2; i++) fputs("─", stdout);
        fputs(c + 1 < t->ncols ? m : r, stdout);
    }
    printf("%s\n", ui_c(UC_RESET));
}

/* display width of a UTF-8 string (counts code points) */
static int dwidth(const char *s)
{
    int n = 0;
    for (; *s; s++) if (((unsigned char)*s & 0xC0) != 0x80) n++;
    return n;
}

static void cell(const ui_table_t *t, int c, const char *s, ui_color_t color)
{
    int pad = t->width[c] - dwidth(s);
    if (pad < 0) pad = 0;
    printf(" ");
    if (t->align[c] == 'r') printf("%*s", pad, "");
    printf("%s%s%s", ui_c(color), s, ui_c(UC_RESET));
    if (t->align[c] != 'r') printf("%*s", pad, "");
    printf(" ");
}

void ui_table_top(const ui_table_t *t)    { hline(t, "┌", "┬", "┐"); }
void ui_table_sep(const ui_table_t *t)    { hline(t, "├", "┼", "┤"); }
void ui_table_bottom(const ui_table_t *t) { hline(t, "└", "┴", "┘"); }

void ui_table_head(const ui_table_t *t)
{
    printf("  %s│%s", ui_c(UC_GREY), ui_c(UC_RESET));
    for (int c = 0; c < t->ncols; c++) {
        cell(t, c, t->head[c], UC_ACCENT);
        printf("%s│%s", ui_c(UC_GREY), ui_c(UC_RESET));
    }
    putchar('\n');
}

void ui_table_row(const ui_table_t *t, const char *const *cells, ui_color_t color)
{
    printf("  %s│%s", ui_c(UC_GREY), ui_c(UC_RESET));
    for (int c = 0; c < t->ncols; c++) {
        cell(t, c, cells[c], color);
        printf("%s│%s", ui_c(UC_GREY), ui_c(UC_RESET));
    }
    putchar('\n');
}
