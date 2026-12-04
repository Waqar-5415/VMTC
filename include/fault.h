/*
 * fault.h - the page fault handler, split in two halves so that a process can
 * sleep while the paging device works:
 *
 *   fault_begin()   pick a frame (evicting a victim if needed), write a dirty
 *                   victim back, and describe the I/O that must happen
 *   fault_finish()  called when the I/O is complete: map the page
 */
#ifndef VMTC_FAULT_H
#define VMTC_FAULT_H

#include "common.h"

struct proc;

typedef struct fault_req {
    struct proc *proc;
    uint32_t vpn;
    bool     write;
    int      frame;          /* frame reserved for the incoming page          */
    int      victim_pid;     /* -1 when a free frame was used                 */
    uint32_t victim_vpn;
    bool     victim_dirty;
    tick_t   service;        /* disk ticks needed (write-back + read)         */
    tick_t   submitted, done;
} fault_req_t;

typedef enum { FAULT_PENDING, FAULT_NO_FRAME } fault_status_t;

fault_status_t fault_begin(struct proc *p, uint32_t vpn, bool write, fault_req_t *req);
void           fault_finish(fault_req_t *req);

#endif
