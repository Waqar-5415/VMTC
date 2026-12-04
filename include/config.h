/*
 * config.h - core simulator parameters (all adjustable with --name=value).
 */
#ifndef VMTC_CONFIG_H
#define VMTC_CONFIG_H

#include "common.h"

typedef struct {
    int  frames;          /* physical frames                                  */
    int  tlb_size;        /* TLB entries (0 disables the TLB)                 */
    char policy[16];      /* fifo | lru | clock | opt                         */
    char alloc[12];       /* global | local frame allocation                  */
    char pt[12];          /* flat | twolevel page tables                      */
    int  disk_read;       /* ticks to read one page from the backing store    */
    int  disk_write;      /* ticks to write one dirty page back               */
    int  fault_cost;      /* CPU ticks spent inside the fault handler         */
    int  seed;            /* workload / experiment seed                       */
    char violation[8];    /* kill | skip : action on a protection violation   */
    bool verify;          /* verify page contents on every access             */
    bool strict_locks;    /* abort on a lock-order violation                  */
} vm_config_t;

extern vm_config_t g_cfg;

#endif
