/*
 * events.h - observers. Modules that watch or steer the simulation (the
 * thrashing monitor, the load controller ...) register an observer instead of
 * being called by name, so the scheduler does not depend on them.
 * Any callback may be NULL.
 */
#ifndef VMTC_EVENTS_H
#define VMTC_EVENTS_H

#include "common.h"
#include "proc.h"

typedef struct {
    const char *name;
    void   (*sim_begin)(void);                    /* processes exist, run starting   */
    void   (*sim_end)(void);
    void   (*on_ref)(proc_t *p, uint32_t vpn);    /* a reference completed           */
    void   (*on_fault)(proc_t *p, uint32_t vpn);  /* a page fault was raised         */
    void   (*on_tick)(tick_t now);                /* between CPU bursts              */
    tick_t (*next_wakeup)(tick_t now);            /* when to wake an idle CPU        */
    bool   (*admit)(proc_t *p);                   /* false = keep the process waiting */
    bool   (*set_quotas)(void);                   /* true = quotas handled           */
    void   (*on_exit)(proc_t *p);
} observer_t;

void   observer_register(const observer_t *o);
void   ev_sim_begin(void);
void   ev_sim_end(void);
void   ev_on_ref(proc_t *p, uint32_t vpn);
void   ev_on_fault(proc_t *p, uint32_t vpn);
void   ev_on_tick(tick_t now);
tick_t ev_next_wakeup(tick_t now);
bool   ev_admit(proc_t *p);
bool   ev_set_quotas(void);
void   ev_on_exit(proc_t *p);

#endif
