#include "stats.h"
#include <string.h>

vm_stats_t g_stats;

void stats_reset(void)
{
    memset((void *)&g_stats, 0, sizeof g_stats);
}
