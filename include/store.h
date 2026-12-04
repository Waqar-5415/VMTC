/*
 * store.h - the backing store (swap device).
 *
 * Holds the copy of every page that has been written back. A page that was
 * never written back is created "fresh" (zero-filled with a header) on first
 * use, like an anonymous page. Latency is expressed in ticks and is charged by
 * the caller (fault handler / paging device).
 */
#ifndef VMTC_STORE_H
#define VMTC_STORE_H

#include "common.h"

struct proc;

#define PAGE_MAGIC 0x564D5443u        /* "VMTC" */

/* Every page starts with this header. It lets the simulator prove that the
 * right page, with the right contents, is in the right frame.             */
typedef struct {
    uint32_t magic;
    uint32_t pid;
    uint32_t vpn;
    uint32_t version;                 /* incremented on every write          */
} page_hdr_t;

void     store_init(void);
void     store_destroy(void);
void     store_attach(struct proc *p);
void     store_detach(int pid);
void     store_read(int pid, uint32_t vpn, uint8_t *dst);
void     store_write(int pid, uint32_t vpn, const uint8_t *src);
tick_t   store_read_latency(void);
tick_t   store_write_latency(void);
uint64_t store_reads(void);
uint64_t store_writes(void);
size_t   store_pages_held(void);

#endif
