/*
 * vm.h - bring the virtual memory system up and down.
 */
#ifndef VMTC_VM_H
#define VMTC_VM_H

#include "common.h"

/* Build frame table, TLB, backing store and the chosen policy from g_cfg.
 * Returns 0, or -1 after printing the reason.                              */
int  vm_boot(void);
void vm_halt(void);
bool vm_is_up(void);

#endif
