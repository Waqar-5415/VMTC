#include "options.h"
#include "ui.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

typedef enum { T_INT, T_DOUBLE, T_BOOL, T_STR } otype_t;

typedef struct {
    const char *group, *name, *help, *choices;
    otype_t type;
    void   *var;
    size_t  len;
    int     idef, imin, imax;
    double  ddef, dmin, dmax;
    const char *sdef;
    bool    touched;
} option_t;

#define MAX_OPTS 160
static option_t opts[MAX_OPTS];
static int nopts;

static option_t *add(const char *group, const char *name, otype_t t, void *var)
{
    if (nopts >= MAX_OPTS) die("too many options");
    option_t *o = &opts[nopts++];
    memset(o, 0, sizeof *o);
    o->group = group; o->name = name; o->type = t; o->var = var;
    return o;
}

static void apply_default(const option_t *o)
{
    switch (o->type) {
    case T_INT:    *(int *)o->var = o->idef; break;
    case T_DOUBLE: *(double *)o->var = o->ddef; break;
    case T_BOOL:   *(bool *)o->var = o->idef != 0; break;
    case T_STR:    snprintf((char *)o->var, o->len, "%s", o->sdef); break;
    }
}

void opt_register_int(const char *g, const char *n, int *v, int def, int mn, int mx, const char *h)
{
    option_t *o = add(g, n, T_INT, v);
    o->idef = def; o->imin = mn; o->imax = mx; o->help = h;
    apply_default(o);
}
void opt_register_double(const char *g, const char *n, double *v, double def, double mn, double mx, const char *h)
{
    option_t *o = add(g, n, T_DOUBLE, v);
    o->ddef = def; o->dmin = mn; o->dmax = mx; o->help = h;
    apply_default(o);
}
void opt_register_bool(const char *g, const char *n, bool *v, bool def, const char *h)
{
    option_t *o = add(g, n, T_BOOL, v);
    o->idef = def; o->help = h;
    apply_default(o);
}
void opt_register_str(const char *g, const char *n, char *buf, size_t len, const char *def,
                      const char *choices, const char *h)
{
    option_t *o = add(g, n, T_STR, buf);
    o->len = len; o->sdef = def; o->choices = choices; o->help = h;
    apply_default(o);
}

static option_t *find(const char *name)
{
    for (int i = 0; i < nopts; i++)
        if (!strcmp(opts[i].name, name)) return &opts[i];
    return NULL;
}

bool opt_exists(const char *name) { return find(name) != NULL; }
bool opt_was_set(const char *name) { option_t *o = find(name); return o && o->touched; }

static bool in_choices(const char *choices, const char *v)
{
    size_t n = strlen(v);
    for (const char *p = choices; *p;) {
        const char *e = strchr(p, '|');
        size_t l = e ? (size_t)(e - p) : strlen(p);
        if (l == n && !strncmp(p, v, n)) return true;
        p += l + (e ? 1 : 0);
    }
    return false;
}

static bool parse_bool(const char *v, bool *out)
{
    if (!strcasecmp(v, "1") || !strcasecmp(v, "true") || !strcasecmp(v, "on") || !strcasecmp(v, "yes")) {
        *out = true; return true;
    }
    if (!strcasecmp(v, "0") || !strcasecmp(v, "false") || !strcasecmp(v, "off") || !strcasecmp(v, "no")) {
        *out = false; return true;
    }
    return false;
}

static bool opt_set_inner(const char *name, const char *value);
bool opt_set(const char *name, const char *value)
{
    bool ok = opt_set_inner(name, value);
    option_t *o = find(name);
    if (ok && o) o->touched = true;
    return ok;
}

static bool opt_set_inner(const char *name, const char *value)
{
    option_t *o = find(name);
    if (!o) { fprintf(stderr, "vmtc: unknown option '%s' (try 'vmtc help')\n", name); return false; }
    char *end = NULL;
    switch (o->type) {
    case T_INT: {
        long v = strtol(value, &end, 10);
        if (*value == '\0' || *end || v < o->imin || v > o->imax) {
            fprintf(stderr, "vmtc: --%s expects an integer in [%d, %d], got '%s'\n", name, o->imin, o->imax, value);
            return false;
        }
        *(int *)o->var = (int)v;
        return true;
    }
    case T_DOUBLE: {
        double v = strtod(value, &end);
        if (*value == '\0' || *end || v < o->dmin || v > o->dmax) {
            fprintf(stderr, "vmtc: --%s expects a number in [%g, %g], got '%s'\n", name, o->dmin, o->dmax, value);
            return false;
        }
        *(double *)o->var = v;
        return true;
    }
    case T_BOOL: {
        bool b;
        if (!parse_bool(value, &b)) {
            fprintf(stderr, "vmtc: --%s expects on/off, got '%s'\n", name, value);
            return false;
        }
        *(bool *)o->var = b;
        return true;
    }
    case T_STR:
        if (o->choices && !in_choices(o->choices, value)) {
            fprintf(stderr, "vmtc: --%s must be one of {%s}, got '%s'\n", name, o->choices, value);
            return false;
        }
        if (strlen(value) >= o->len) {
            fprintf(stderr, "vmtc: --%s value is too long (max %zu)\n", name, o->len - 1);
            return false;
        }
        snprintf((char *)o->var, o->len, "%s", value);
        return true;
    }
    return false;
}

void opt_reset_all(void)
{
    for (int i = 0; i < nopts; i++) { apply_default(&opts[i]); opts[i].touched = false; }
}

int opt_parse_args(int argc, char **argv, char **rest, int max_rest)
{
    int nrest = 0;
    for (int i = 0; i < argc; i++) {
        const char *a = argv[i];
        if (strncmp(a, "--", 2) != 0 || a[2] == '\0') {
            if (nrest < max_rest) rest[nrest++] = argv[i];
            continue;
        }
        char name[64];
        const char *eq = strchr(a + 2, '=');
        const char *val = NULL;
        size_t nl = eq ? (size_t)(eq - (a + 2)) : strlen(a + 2);
        if (nl >= sizeof name) { fprintf(stderr, "vmtc: option name too long: %s\n", a); return -1; }
        memcpy(name, a + 2, nl); name[nl] = '\0';
        if (eq) val = eq + 1;

        option_t *o = find(name);
        if (!o && !strncmp(name, "no-", 3) && (o = find(name + 3)) && o->type == T_BOOL) {
            *(bool *)o->var = false;
            o->touched = true;
            continue;
        }
        if (!o) { fprintf(stderr, "vmtc: unknown option '--%s' (try 'vmtc help')\n", name); return -1; }
        if (!val) {
            if (o->type == T_BOOL) { *(bool *)o->var = true; o->touched = true; continue; }
            if (i + 1 >= argc) { fprintf(stderr, "vmtc: --%s needs a value\n", name); return -1; }
            val = argv[++i];
        }
        if (!opt_set(name, val)) return -1;
    }
    return nrest;
}

bool opt_load_file(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) { fprintf(stderr, "vmtc: cannot open config file '%s'\n", path); return false; }
    char line[512];
    int ln = 0;
    bool ok = true;
    while (fgets(line, sizeof line, f)) {
        ln++;
        char *s = line;
        while (isspace((unsigned char)*s)) s++;
        if (*s == '#' || *s == ';' || *s == '\0') continue;
        char *eq = strchr(s, '=');
        if (!eq) { fprintf(stderr, "%s:%d: expected 'name = value'\n", path, ln); ok = false; continue; }
        *eq = '\0';
        char *k = s, *v = eq + 1;
        for (char *e = k + strlen(k); e > k && isspace((unsigned char)e[-1]); ) *--e = '\0';
        while (isspace((unsigned char)*v)) v++;
        for (char *e = v + strlen(v); e > v && isspace((unsigned char)e[-1]); ) *--e = '\0';
        if (!opt_set(k, v)) ok = false;
    }
    fclose(f);
    return ok;
}

static void fmt_value(const option_t *o, char *buf, size_t n)
{
    switch (o->type) {
    case T_INT:    snprintf(buf, n, "%d", *(int *)o->var); break;
    case T_DOUBLE: snprintf(buf, n, "%g", *(double *)o->var); break;
    case T_BOOL:   snprintf(buf, n, "%s", *(bool *)o->var ? "on" : "off"); break;
    case T_STR:    snprintf(buf, n, "%s", (char *)o->var); break;
    }
}

void opt_print_help(const char *only_group)
{
    const char *groups[16];
    int ng = 0;
    for (int i = 0; i < nopts; i++) {
        int seen = 0;
        for (int g = 0; g < ng; g++) if (!strcmp(groups[g], opts[i].group)) seen = 1;
        if (!seen && ng < 16) groups[ng++] = opts[i].group;
    }
    for (int g = 0; g < ng; g++) {
        if (only_group && strcmp(only_group, groups[g])) continue;
        printf("\n  %s%s%s\n", ui_c(UC_VIOLET), groups[g], ui_c(UC_RESET));
        for (int i = 0; i < nopts; i++) {
            const option_t *o = &opts[i];
            if (strcmp(o->group, groups[g])) continue;
            char def[96];
            switch (o->type) {
            case T_INT:    snprintf(def, sizeof def, "%d", o->idef); break;
            case T_DOUBLE: snprintf(def, sizeof def, "%g", o->ddef); break;
            case T_BOOL:   snprintf(def, sizeof def, "%s", o->idef ? "on" : "off"); break;
            default:       snprintf(def, sizeof def, "%s", o->sdef); break;
            }
            char head[96];
            if (o->choices) snprintf(head, sizeof head, "--%s={%s}", o->name, o->choices);
            else            snprintf(head, sizeof head, "--%s", o->name);
            printf("    %s%-34s%s %s %s(default %s)%s\n", ui_c(UC_ACCENT), head, ui_c(UC_RESET),
                   o->help, ui_c(UC_DIM), def, ui_c(UC_RESET));
        }
    }
}

void opt_print_current(void)
{
    char v[128];
    for (int i = 0; i < nopts; i++) {
        fmt_value(&opts[i], v, sizeof v);
        printf("%s = %s\n", opts[i].name, v);
    }
}
