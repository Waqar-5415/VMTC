#include "paging_device.h"
#include "config.h"
#include "fault.h"
#include "klock.h"
#include "log.h"
#include "simclock.h"
#include "store.h"

static klock_t pd_lock = KLOCK_INIT(LK_STORE, "pdev");   /* same rank as the store: never nested */
static proc_t *qhead, *qtail;
static tick_t  disk_free_at, busy;
static uint64_t nreq;

static pthread_t dev_thread;
static bool      running;
static sem_t     go, done;
static fault_req_t *work;
static bool      stop;

static void *device_main(void *arg)
{
    (void)arg;
    for (;;) {
        sem_wait(&go);
        if (stop) break;
        fault_finish(work);          /* map the page: takes the MM lock       */
        sem_post(&done);
    }
    return NULL;
}

void pd_reset(void)
{
    qhead = qtail = NULL;
    disk_free_at = busy = 0;
    nreq = 0;
}

void pd_start(void)
{
    pd_reset();
    stop = false;
    sem_init(&go, 0, 0);
    sem_init(&done, 0, 0);
    pthread_create(&dev_thread, NULL, device_main, NULL);
    running = true;
}

void pd_stop(void)
{
    if (!running) return;
    stop = true;
    sem_post(&go);
    pthread_join(dev_thread, NULL);
    sem_destroy(&go);
    sem_destroy(&done);
    running = false;
}

void pd_submit(proc_t *p)
{
    klock_lock(&pd_lock);
    tick_t now = sim_now();
    tick_t start = disk_free_at > now ? disk_free_at : now;
    p->req.done = start + p->req.service;
    disk_free_at = p->req.done;
    busy += p->req.service;
    nreq++;
    p->next = NULL;
    if (qtail) qtail->next = p; else qhead = p;
    qtail = p;
    log_event(2, EV_IO, "pid %d page %u queued on disk, completes at tick %llu", p->pid, p->req.vpn,
              (unsigned long long)p->req.done);
    klock_unlock(&pd_lock);
}

void pd_charge_writes(int pages)
{
    if (pages <= 0) return;
    klock_lock(&pd_lock);
    tick_t now = sim_now();
    tick_t start = disk_free_at > now ? disk_free_at : now;
    tick_t cost = (tick_t)pages * store_write_latency();
    disk_free_at = start + cost;
    busy += cost;
    klock_unlock(&pd_lock);
}

proc_t *pd_pop_completion(tick_t now)
{
    klock_lock(&pd_lock);
    proc_t *p = qhead;
    if (!p || p->req.done > now) { klock_unlock(&pd_lock); return NULL; }
    qhead = p->next;
    if (!qhead) qtail = NULL;
    p->next = NULL;
    klock_unlock(&pd_lock);

    work = &p->req;                  /* hand the request to the device thread */
    sem_post(&go);
    sem_wait(&done);                 /* ... and wait until it is installed     */
    return p;
}

tick_t pd_next_completion(void)
{
    klock_lock(&pd_lock);
    tick_t t = qhead ? qhead->req.done : TICK_NEVER;
    klock_unlock(&pd_lock);
    return t;
}

tick_t   pd_busy_ticks(void) { return busy; }
uint64_t pd_requests(void)   { return nreq; }
