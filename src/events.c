#include "events.h"

#define MAX_OBS 8
static const observer_t *obs[MAX_OBS];
static int nobs;

void observer_register(const observer_t *o)
{
    if (nobs >= MAX_OBS) die("too many observers");
    obs[nobs++] = o;
}

void ev_sim_begin(void) { for (int i = 0; i < nobs; i++) if (obs[i]->sim_begin) obs[i]->sim_begin(); }
void ev_sim_end(void)   { for (int i = 0; i < nobs; i++) if (obs[i]->sim_end) obs[i]->sim_end(); }
void ev_on_ref(proc_t *p, uint32_t vpn)   { for (int i = 0; i < nobs; i++) if (obs[i]->on_ref) obs[i]->on_ref(p, vpn); }
void ev_on_fault(proc_t *p, uint32_t vpn) { for (int i = 0; i < nobs; i++) if (obs[i]->on_fault) obs[i]->on_fault(p, vpn); }
void ev_on_tick(tick_t now) { for (int i = 0; i < nobs; i++) if (obs[i]->on_tick) obs[i]->on_tick(now); }
void ev_on_exit(proc_t *p)  { for (int i = 0; i < nobs; i++) if (obs[i]->on_exit) obs[i]->on_exit(p); }

tick_t ev_next_wakeup(tick_t now)
{
    tick_t best = TICK_NEVER;
    for (int i = 0; i < nobs; i++)
        if (obs[i]->next_wakeup) { tick_t t = obs[i]->next_wakeup(now); if (t < best) best = t; }
    return best;
}

bool ev_admit(proc_t *p)
{
    for (int i = 0; i < nobs; i++) if (obs[i]->admit && !obs[i]->admit(p)) return false;
    return true;
}

bool ev_set_quotas(void)
{
    bool handled = false;
    for (int i = 0; i < nobs; i++) if (obs[i]->set_quotas && obs[i]->set_quotas()) handled = true;
    return handled;
}
