/*
 * command.h - sub-command registry. Each feature registers its own command
 * (vmtc trace, vmtc run, ...) so main() never has to change.
 */
#ifndef VMTC_COMMAND_H
#define VMTC_COMMAND_H

typedef int (*cmd_fn)(int argc, char **argv);

void command_register(const char *name, const char *usage, const char *help, int order, cmd_fn fn);
int  command_dispatch(const char *name, int argc, char **argv);   /* -1 if unknown */
void command_print_all(void);

#endif
