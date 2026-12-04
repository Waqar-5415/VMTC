/*
 * pagetable.h - page table entries and the two page table organisations.
 *
 *   flat      one array with an entry for every virtual page
 *   twolevel  a 1024-entry directory pointing to 1024-entry leaves that are
 *             allocated only when a page in their 4 MiB region is touched
 *
 * Virtual address (32 bit):   | dir (10) | leaf (10) | offset (12) |
 */
#ifndef VMTC_PAGETABLE_H
#define VMTC_PAGETABLE_H

#include "common.h"

#define PTE_VALID    0x01u   /* page is resident in a frame                  */
#define PTE_WRITE    0x02u   /* writes are permitted (protection bit)        */
#define PTE_DIRTY    0x04u   /* modified since it was loaded                 */
#define PTE_REF      0x08u   /* referenced recently (used by Clock)          */
#define PTE_INFLIGHT 0x10u   /* page-in in progress                          */

typedef struct {
    uint32_t flags;
    uint32_t frame;
} pte_t;

struct proc;

int     pt_init(struct proc *p);                        /* 0 on success      */
void    pt_free(struct proc *p);
pte_t  *pt_get(struct proc *p, uint32_t vpn, bool create);
/* memory the page table occupies now, and what a flat table would need     */
size_t  pt_bytes_actual(const struct proc *p);
size_t  pt_bytes_flat_equiv(const struct proc *p);

#endif
