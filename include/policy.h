/*
 * policy.h - the page replacement policy interface.
 *
 * Policies are interchangeable plug-ins: each one lives in its own file and
 * registers itself from a constructor. select_victim() is always called with
 * the MM lock held and must only return a frame for which
 * frame_evictable(f, scope) is true (scope = pid for local replacement, or -1
 * for global replacement), or -1 if there is none.
 */
#ifndef VMTC_POLICY_H
#define VMTC_POLICY_H

#include "common.h"

typedef struct policy_ops {
    const char *name;                 /* "fifo"                              */
    const char *title;                /* "First-In First-Out"                */
    const char *desc;                 /* one-line description                */
    int         order;                /* display order                       */
    void (*reset)(void);              /* called when the system boots        */
    void (*on_load)(int frame);       /* a page was just mapped into frame   */
    int  (*select_victim)(int scope);
} policy_ops_t;

void                  policy_register(const policy_ops_t *ops);
const policy_ops_t   *policy_find(const char *name);
int                   policy_count(void);
const policy_ops_t   *policy_at(int i);       /* sorted by `order`           */

extern const policy_ops_t *g_policy;          /* the active policy           */

#endif
