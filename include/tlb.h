/*
 * tlb.h - software TLB: fully associative, tagged with the process id (so no
 * flush is needed on a context switch), true-LRU replacement.
 */
#ifndef VMTC_TLB_H
#define VMTC_TLB_H

#include "common.h"
#include "pagetable.h"

typedef struct {
    bool     valid;
    int      pid;
    uint32_t vpn;
    uint32_t frame;
    bool     writable;
    pte_t   *pte;
    uint64_t stamp;
} tlb_entry_t;

void tlb_init(int size);
void tlb_destroy(void);
int  tlb_size(void);
bool tlb_lookup(int pid, uint32_t vpn, tlb_entry_t *out);
void tlb_insert(int pid, uint32_t vpn, uint32_t frame, bool writable, pte_t *pte);
void tlb_invalidate(int pid, uint32_t vpn);     /* a "TLB shootdown" of one page */
void tlb_flush_pid(int pid);
void tlb_flush_all(void);
int  tlb_valid_entries(void);

#endif
