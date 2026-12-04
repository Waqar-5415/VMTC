#include "policy.h"
#include <string.h>

#define MAX_POLICIES 16
static const policy_ops_t *table[MAX_POLICIES];
static int ntable;
const policy_ops_t *g_policy;

void policy_register(const policy_ops_t *ops)
{
    if (ntable >= MAX_POLICIES) die("too many policies");
    int i = ntable++;
    while (i > 0 && table[i - 1]->order > ops->order) { table[i] = table[i - 1]; i--; }
    table[i] = ops;
}

const policy_ops_t *policy_find(const char *name)
{
    for (int i = 0; i < ntable; i++)
        if (!strcmp(table[i]->name, name)) return table[i];
    return NULL;
}

int policy_count(void) { return ntable; }
const policy_ops_t *policy_at(int i) { return (i >= 0 && i < ntable) ? table[i] : NULL; }
