#include "pagetable.h"
#include "config.h"
#include "proc.h"
#include <string.h>

static void init_perms(const proc_t *p, pte_t *base, uint32_t first_vpn, uint32_t count)
{
    for (uint32_t i = 0; i < count; i++) {
        base[i].flags = (first_vpn + i >= p->ro_pages) ? PTE_WRITE : 0;
        base[i].frame = 0;
    }
}

int pt_init(proc_t *p)
{
    if (p->vpages == 0 || p->vpages > MAX_VPAGES) return -1;
    p->pt_two_level = (strcmp(g_cfg.pt, "twolevel") == 0);
    if (p->pt_two_level) {
        uint32_t dirs = (p->vpages + LEAF_SIZE - 1) / LEAF_SIZE;
        p->pt_dir = xcalloc(dirs, sizeof(pte_t *));
        p->pt_dir_len = dirs;
        p->pt_leaves = 0;
    } else {
        p->pt_flat = xcalloc(p->vpages, sizeof(pte_t));
        init_perms(p, p->pt_flat, 0, p->vpages);
    }
    return 0;
}

void pt_free(proc_t *p)
{
    if (p->pt_dir) {
        for (uint32_t i = 0; i < p->pt_dir_len; i++) free(p->pt_dir[i]);
        free(p->pt_dir);
    }
    free(p->pt_flat);
    p->pt_dir = NULL;
    p->pt_flat = NULL;
    p->pt_dir_len = 0;
    p->pt_leaves = 0;
}

pte_t *pt_get(proc_t *p, uint32_t vpn, bool create)
{
    if (vpn >= p->vpages) return NULL;
    if (!p->pt_two_level) return &p->pt_flat[vpn];

    uint32_t dir = vpn >> LEAF_BITS, idx = vpn & (LEAF_SIZE - 1);
    pte_t *leaf = p->pt_dir[dir];
    if (!leaf) {
        if (!create) return NULL;
        leaf = xcalloc(LEAF_SIZE, sizeof(pte_t));
        init_perms(p, leaf, dir * LEAF_SIZE, LEAF_SIZE);
        p->pt_dir[dir] = leaf;
        p->pt_leaves++;
    }
    return &leaf[idx];
}

size_t pt_bytes_actual(const proc_t *p)
{
    if (!p->pt_two_level) return (size_t)p->vpages * sizeof(pte_t);
    return (size_t)p->pt_dir_len * sizeof(pte_t *) + (size_t)p->pt_leaves * LEAF_SIZE * sizeof(pte_t);
}

size_t pt_bytes_flat_equiv(const proc_t *p)
{
    return (size_t)p->vpages * sizeof(pte_t);
}
