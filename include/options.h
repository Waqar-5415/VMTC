/*
 * options.h - self-registering configuration.
 *
 * Every module declares its own tunables with opt_register_*() from a
 * constructor. Command-line flags (--name=value), config files (name = value)
 * and the experiment runner all go through this one table, so adding a feature
 * never requires editing a central file.
 */
#ifndef VMTC_OPTIONS_H
#define VMTC_OPTIONS_H

#include "common.h"

void opt_register_int(const char *group, const char *name, int *var, int def,
                      int min, int max, const char *help);
void opt_register_double(const char *group, const char *name, double *var,
                         double def, double min, double max, const char *help);
void opt_register_bool(const char *group, const char *name, bool *var, bool def,
                       const char *help);
/* choices: "a|b|c" (validated) or NULL for free text */
void opt_register_str(const char *group, const char *name, char *buf, size_t len,
                      const char *def, const char *choices, const char *help);

/* returns false (and prints a message) on unknown name / bad value */
bool opt_set(const char *name, const char *value);
bool opt_exists(const char *name);
bool opt_was_set(const char *name);             /* explicitly set by the user? */
void opt_reset_all(void);                       /* restore every default       */
/* Parse "--name=value", "--name value", "--flag", "--no-flag". Non-option
 * arguments are copied to `rest`. Returns the number of rest args or -1.      */
int  opt_parse_args(int argc, char **argv, char **rest, int max_rest);
bool opt_load_file(const char *path);           /* "name = value" lines        */
void opt_print_help(const char *only_group);    /* NULL = all groups            */
void opt_print_current(void);

#endif
