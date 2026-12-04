/*
 * mmu.h - address translation, memory protection and the data access itself.
 */
#ifndef VMTC_MMU_H
#define VMTC_MMU_H

#include "common.h"
#include "proc.h"

typedef enum {
    MMU_OK,           /* access completed                                    */
    MMU_FAULT,        /* page not resident: caller must run the fault handler */
    MMU_PROTECTION,   /* write to a read-only page                           */
    MMU_SEGV          /* address outside the process's address space         */
} mmu_status_t;

typedef struct {
    uint32_t vpn;
    uint32_t frame;
    uint32_t paddr;
    bool     tlb_hit;
} mmu_result_t;

/* Translate and perform one memory reference of process p (the reference at
 * index p->pos). Takes and releases the MM lock itself.                      */
mmu_status_t mmu_access(proc_t *p, const ref_t *ref, mmu_result_t *out);
const char  *mmu_status_name(mmu_status_t s);

#endif
