/*
 * main.c - entry point. Parses options, then hands over to the sub-command.
 * Features register their own commands and options, so this file is stable.
 */
#include "command.h"
#include "options.h"
#include "ui.h"
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    /* --config=FILE is applied first so command-line flags can override it */
    for (int i = 1; i < argc; i++) {
        const char *path = NULL;
        if (!strncmp(argv[i], "--config=", 9)) path = argv[i] + 9;
        else if (!strcmp(argv[i], "--config") && i + 1 < argc) path = argv[i + 1];
        if (path && !opt_load_file(path)) return 1;
    }
    char *rest[64];
    char **args = argv + 1;
    int nargs = argc - 1, k = 0;
    /* drop the --config pair so the option parser does not see it */
    static char *filtered[512];
    for (int i = 0; i < nargs && k < 512; i++) {
        if (!strncmp(args[i], "--config=", 9)) continue;
        if (!strcmp(args[i], "--config")) { i++; continue; }
        filtered[k++] = args[i];
    }
    int n = opt_parse_args(k, filtered, rest, 64);
    ui_init();
    if (n < 0) return 1;
    if (n == 0) return command_dispatch("help", 0, NULL);
    int rc = command_dispatch(rest[0], n - 1, rest + 1);
    if (rc == -1 && !strcmp(rest[0], "--help")) return command_dispatch("help", 0, NULL);
    if (rc == -1) {
        fprintf(stderr, "vmtc: unknown command '%s'\n", rest[0]);
        command_dispatch("help", 0, NULL);
        return 1;
    }
    return rc;
}
