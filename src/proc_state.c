/*
 * The process state machine.
 *
 *   New ──admit──▶ Ready ◀──dispatch──▶ Running ──page fault──▶ Waiting
 *                    ▲  │                  │                        │
 *                    │  └──suspend──┐      └──exit──▶ Terminated    │ I/O done
 *                    └───resume─── Suspended ◀────suspend (deferred)┘
 */
#include "log.h"
#include "proc.h"
#include "simclock.h"

bool proc_transition_ok(proc_state_t from, proc_state_t to)
{
    switch (from) {
    case PS_NEW:        return to == PS_READY;
    case PS_READY:      return to == PS_RUNNING || to == PS_SUSPENDED;
    case PS_RUNNING:    return to == PS_READY || to == PS_WAITING || to == PS_TERMINATED;
    case PS_WAITING:    return to == PS_READY || to == PS_SUSPENDED;
    case PS_SUSPENDED:  return to == PS_READY;
    default:            return false;
    }
}

void proc_set_state(proc_t *p, proc_state_t to)
{
    if (!proc_transition_ok(p->state, to))
        die("illegal process state transition %s -> %s (pid %d)", proc_state_name(p->state), proc_state_name(to), p->pid);
    tick_t now = sim_now(), dt = now - p->state_since;
    switch (p->state) {
    case PS_READY:     p->ready_wait += dt; break;
    case PS_WAITING:   p->io_wait += dt; break;
    case PS_SUSPENDED: p->suspended_ticks += dt; break;
    default: break;
    }
    log_event(3, EV_SCHED, "pid %d %s -> %s", p->pid, proc_state_name(p->state), proc_state_name(to));
    p->state = to;
    p->state_since = now;
}
