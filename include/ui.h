/*
 * ui.h - terminal look & feel: 24-bit colour palette, banner, rules, tables,
 * bars and sparklines. Colour is switched off automatically when stdout is not
 * a terminal (or with --no-color) so logs stay clean.
 */
#ifndef VMTC_UI_H
#define VMTC_UI_H

#include "common.h"

typedef enum {
    UC_RESET, UC_BOLD, UC_DIM,
    UC_ACCENT,   /* teal    - primary accent                */
    UC_VIOLET,   /* violet  - headings                      */
    UC_AMBER,    /* amber   - warnings / faults             */
    UC_GREEN,    /* green   - success / hits                */
    UC_RED,      /* red     - errors / thrashing            */
    UC_BLUE,     /* blue    - information                   */
    UC_GREY,
    UC_COUNT
} ui_color_t;

extern bool g_ui_color;
extern bool g_ui_quiet;

const char *ui_c(ui_color_t c);
void ui_init(void);                         /* decide colour from isatty()   */
void ui_banner(const char *subtitle);
void ui_title(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void ui_kv(const char *key, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
void ui_note(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void ui_ok(const char *fmt, ...)   __attribute__((format(printf, 1, 2)));
void ui_warn(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void ui_rule(int width);
/* horizontal bar: frac in [0,1] */
void ui_bar(double frac, int width, ui_color_t color);
/* sparkline of values scaled to [lo, hi]; prints n glyphs                   */
void ui_spark(const double *v, int n, double lo, double hi, ui_color_t color);

/* simple boxed table */
#define UI_MAX_COLS 12
typedef struct {
    int ncols;
    int width[UI_MAX_COLS];
    char align[UI_MAX_COLS];                /* 'l' or 'r'                    */
    const char *head[UI_MAX_COLS];
} ui_table_t;

void ui_table_top(const ui_table_t *t);
void ui_table_head(const ui_table_t *t);
void ui_table_row(const ui_table_t *t, const char *const *cells, ui_color_t color);
void ui_table_sep(const ui_table_t *t);
void ui_table_bottom(const ui_table_t *t);

#endif
