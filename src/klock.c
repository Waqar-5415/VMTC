#include "klock.h"
#include <stdio.h>
#include <stdlib.h>

#define MAX_HELD 8

static _Thread_local struct { lock_rank_t rank[MAX_HELD]; klock_t *lk[MAX_HELD]; int n; } held;
static _Atomic uint64_t g_violations;
static _Atomic bool     g_strict;

/* every klock ever used, so that klock_report() can list contention */
static klock_t *registry[16];
static int      nregistry;
static pthread_mutex_t registry_mu = PTHREAD_MUTEX_INITIALIZER;

static void remember(klock_t *k)
{
    pthread_mutex_lock(&registry_mu);
    for (int i = 0; i < nregistry; i++)
        if (registry[i] == k) { pthread_mutex_unlock(&registry_mu); return; }
    if (nregistry < 16) registry[nregistry++] = k;
    pthread_mutex_unlock(&registry_mu);
}

bool klock_would_violate(lock_rank_t rank)
{
    return held.n > 0 && held.rank[held.n - 1] >= rank;
}

void klock_lock(klock_t *k)
{
    if (klock_would_violate(k->rank)) {
        atomic_fetch_add(&g_violations, 1);
        fprintf(stderr, "vmtc: LOCK ORDER VIOLATION: acquiring %s (rank %d) while holding %s (rank %d)\n",
                k->name, k->rank, held.lk[held.n - 1]->name, held.rank[held.n - 1]);
        if (atomic_load(&g_strict)) abort();
    }
    if (pthread_mutex_trylock(&k->m) != 0) {
        atomic_fetch_add(&k->contended, 1);
        pthread_mutex_lock(&k->m);
    }
    atomic_fetch_add(&k->acquisitions, 1);
    if (atomic_load(&k->acquisitions) == 1) remember(k);
    if (held.n < MAX_HELD) {
        held.rank[held.n] = k->rank;
        held.lk[held.n]   = k;
        held.n++;
    }
}

void klock_unlock(klock_t *k)
{
    /* locks are released in any order, so remove this one from the stack */
    for (int i = held.n - 1; i >= 0; i--) {
        if (held.lk[i] == k) {
            for (int j = i; j < held.n - 1; j++) {
                held.rank[j] = held.rank[j + 1];
                held.lk[j]   = held.lk[j + 1];
            }
            held.n--;
            break;
        }
    }
    pthread_mutex_unlock(&k->m);
}

void klock_set_strict(bool strict) { atomic_store(&g_strict, strict); }
uint64_t klock_violations(void)    { return atomic_load(&g_violations); }

void klock_reset_stats(void)
{
    atomic_store(&g_violations, 0);
    pthread_mutex_lock(&registry_mu);
    for (int i = 0; i < nregistry; i++) {
        atomic_store(&registry[i]->acquisitions, 0);
        atomic_store(&registry[i]->contended, 0);
    }
    pthread_mutex_unlock(&registry_mu);
}

void klock_report(void)
{
    pthread_mutex_lock(&registry_mu);
    for (int i = 0; i < nregistry; i++)
        printf("    lock %-8s rank %d  acquisitions %-10llu contended %llu\n",
               registry[i]->name, registry[i]->rank,
               (unsigned long long)atomic_load(&registry[i]->acquisitions),
               (unsigned long long)atomic_load(&registry[i]->contended));
    pthread_mutex_unlock(&registry_mu);
}
