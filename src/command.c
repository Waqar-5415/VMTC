#include "command.h"
#include "common.h"
#include "ui.h"
#include <stdio.h>
#include <string.h>

typedef struct { const char *name, *usage, *help; int order; cmd_fn fn; } cmd_t;
static cmd_t cmds[32];
static int ncmds;

void command_register(const char *name, const char *usage, const char *help, int order, cmd_fn fn)
{
    if (ncmds >= 32) die("too many commands");
    int i = ncmds++;
    while (i > 0 && cmds[i - 1].order > order) { cmds[i] = cmds[i - 1]; i--; }
    cmds[i] = (cmd_t){ name, usage, help, order, fn };
}

int command_dispatch(const char *name, int argc, char **argv)
{
    for (int i = 0; i < ncmds; i++)
        if (!strcmp(cmds[i].name, name)) return cmds[i].fn(argc, argv);
    return -1;
}

void command_print_all(void)
{
    printf("\n  %sCommands%s\n", ui_c(UC_VIOLET), ui_c(UC_RESET));
    for (int i = 0; i < ncmds; i++)
        printf("    %svmtc %-10s%s %s%s%s\n      %s\n", ui_c(UC_ACCENT), cmds[i].name, ui_c(UC_RESET),
               ui_c(UC_GREY), cmds[i].usage, ui_c(UC_RESET), cmds[i].help);
}
