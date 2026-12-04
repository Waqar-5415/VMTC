/*
 * common.h - project-wide types, constants and small helpers.
 */
#ifndef VMTC_COMMON_H
#define VMTC_COMMON_H

#include <pthread.h>
#include <semaphore.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#define VMTC_VERSION "1.0.0"

/* ---- address space geometry (32-bit virtual addresses, 4 KiB pages) ---- */
#define PAGE_SHIFT 12
#define PAGE_SIZE  (1u << PAGE_SHIFT)
#define PAGE_MASK  (PAGE_SIZE - 1u)
#define LEAF_BITS  10                      /* two-level table: 10 + 10 + 12 */
#define LEAF_SIZE  (1u << LEAF_BITS)
#define MAX_VPAGES (1u << 20)              /* 2^32 / 4 KiB                  */

/* ---- hard limits of the simulator -------------------------------------- */
#define MAX_PROCS  64
#define MAX_FRAMES 4096

/* Simulated time is measured in ticks. One tick = one CPU reference. */
typedef uint64_t tick_t;
#define TICK_NEVER UINT64_MAX

typedef enum { ACC_READ = 0, ACC_WRITE = 1 } access_t;

/* ---- tiny deterministic PRNG (xorshift64*) ------------------------------ */
typedef struct { uint64_t s; } rng_t;

static inline void rng_seed(rng_t *r, uint64_t seed)
{
    r->s = seed * 0x9E3779B97F4A7C15ull + 0x1234567ull;
    if (!r->s) r->s = 88172645463325252ull;
}
static inline uint64_t rng_next(rng_t *r)
{
    uint64_t x = r->s;
    x ^= x >> 12; x ^= x << 25; x ^= x >> 27;
    r->s = x;
    return x * 2685821657736338717ull;
}
static inline uint32_t rng_range(rng_t *r, uint32_t n)   /* [0, n) */
{
    return n ? (uint32_t)((rng_next(r) >> 11) % n) : 0;
}
static inline double rng_double(rng_t *r)                 /* [0, 1) */
{
    return (double)(rng_next(r) >> 11) / 9007199254740992.0;
}

/* ---- allocation helpers that never return NULL -------------------------- */
void *xcalloc(size_t n, size_t sz);
void *xmalloc(size_t sz);
void *xrealloc(void *p, size_t sz);
char *xstrdup(const char *s);
void  die(const char *fmt, ...) __attribute__((noreturn, format(printf, 1, 2)));

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define ARRAY_LEN(a) (sizeof(a) / sizeof((a)[0]))

#endif
