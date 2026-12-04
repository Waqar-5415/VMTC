#include "store.h"
#include "config.h"
#include "klock.h"
#include "proc.h"
#include <string.h>

static klock_t g_store_lock = KLOCK_INIT(LK_STORE, "store");

/* per process: directory of leaves of page pointers (lazily allocated) */
typedef struct { uint8_t ***dir; uint32_t dir_len; } swap_t;
static swap_t swap[MAX_PROCS];
static uint64_t n_reads, n_writes;
static size_t   n_held;

void store_init(void)
{
    store_destroy();
    n_reads = n_writes = n_held = 0;
}

static void free_swap(swap_t *s)
{
    if (!s->dir) return;
    for (uint32_t i = 0; i < s->dir_len; i++) {
        if (!s->dir[i]) continue;
        for (uint32_t j = 0; j < LEAF_SIZE; j++) {
            if (s->dir[i][j]) { free(s->dir[i][j]); n_held--; }
        }
        free(s->dir[i]);
    }
    free(s->dir);
    s->dir = NULL;
    s->dir_len = 0;
}

void store_destroy(void)
{
    for (int i = 0; i < MAX_PROCS; i++) free_swap(&swap[i]);
}

void store_attach(struct proc *p)
{
    klock_lock(&g_store_lock);
    free_swap(&swap[p->pid]);
    swap[p->pid].dir_len = (p->vpages + LEAF_SIZE - 1) / LEAF_SIZE;
    swap[p->pid].dir = xcalloc(swap[p->pid].dir_len, sizeof(uint8_t **));
    klock_unlock(&g_store_lock);
}

void store_detach(int pid)
{
    klock_lock(&g_store_lock);
    free_swap(&swap[pid]);
    klock_unlock(&g_store_lock);
}

static uint8_t **slot(int pid, uint32_t vpn, bool create)
{
    swap_t *s = &swap[pid];
    uint32_t d = vpn >> LEAF_BITS;
    if (!s->dir || d >= s->dir_len) return NULL;
    if (!s->dir[d]) {
        if (!create) return NULL;
        s->dir[d] = xcalloc(LEAF_SIZE, sizeof(uint8_t *));
    }
    return &s->dir[d][vpn & (LEAF_SIZE - 1)];
}

void store_read(int pid, uint32_t vpn, uint8_t *dst)
{
    klock_lock(&g_store_lock);
    n_reads++;
    uint8_t **sl = slot(pid, vpn, false);
    if (sl && *sl) {
        memcpy(dst, *sl, PAGE_SIZE);
    } else {                                   /* first touch: a fresh page */
        memset(dst, 0, PAGE_SIZE);
        page_hdr_t *h = (page_hdr_t *)dst;
        h->magic = PAGE_MAGIC;
        h->pid = (uint32_t)pid;
        h->vpn = vpn;
        h->version = 0;
    }
    klock_unlock(&g_store_lock);
}

void store_write(int pid, uint32_t vpn, const uint8_t *src)
{
    klock_lock(&g_store_lock);
    n_writes++;
    uint8_t **sl = slot(pid, vpn, true);
    if (sl) {
        if (!*sl) { *sl = xmalloc(PAGE_SIZE); n_held++; }
        memcpy(*sl, src, PAGE_SIZE);
    }
    klock_unlock(&g_store_lock);
}

tick_t   store_read_latency(void)  { return (tick_t)g_cfg.disk_read; }
tick_t   store_write_latency(void) { return (tick_t)g_cfg.disk_write; }
uint64_t store_reads(void)         { return n_reads; }
uint64_t store_writes(void)        { return n_writes; }
size_t   store_pages_held(void)    { return n_held; }
