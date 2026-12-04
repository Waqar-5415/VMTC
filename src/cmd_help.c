/* help and info commands */
#include "command.h"
#include "config.h"
#include "klock.h"
#include "options.h"
#include "policy.h"
#include "ui.h"
#include <stdio.h>
#include <string.h>

static int cmd_help(int argc, char **argv)
{
    ui_banner(NULL);
    printf("  %susage:%s vmtc [options] <command> [arguments]\n", ui_c(UC_GREY), ui_c(UC_RESET));
    command_print_all();
    if (argc > 0)
    {
        opt_print_help(argv[0]);
    }
    else
    {
        printf("\n  %sOptions%s  (any option can also be set in a --config=FILE as 'name = value')\n",
               ui_c(UC_VIOLET), ui_c(UC_RESET));
        opt_print_help(NULL);
    }
    putchar('\n');
    return 0;
}

static int cmd_info(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    ui_banner("system information");
    ui_title("Address space");
    ui_kv("virtual address", "32 bit  =  %s| dir 10 | leaf 10 | offset 12 |%s", ui_c(UC_ACCENT), ui_c(UC_RESET));
    ui_kv("page size", "%u bytes", PAGE_SIZE);
    ui_kv("max pages / process", "%u (%u MiB)", MAX_VPAGES, (unsigned)((unsigned long long)MAX_VPAGES * PAGE_SIZE / (1024 * 1024)));
    ui_kv("page table", "%s", g_cfg.pt);
    ui_title("Physical memory");
    ui_kv("frames", "%d  (%d KiB)", g_cfg.frames, g_cfg.frames * (int)(PAGE_SIZE / 1024));
    ui_kv("TLB entries", "%d", g_cfg.tlb_size);
    ui_kv("disk read / write", "%d / %d ticks", g_cfg.disk_read, g_cfg.disk_write);
    ui_kv("frame allocation", "%s", g_cfg.alloc);
    ui_title("Replacement policies available");
    for (int i = 0; i < policy_count(); i++)
    {
        const policy_ops_t *p = policy_at(i);
        printf("  %s%-6s%s %-22s %s%s%s\n", ui_c(UC_ACCENT), p->name, ui_c(UC_RESET), p->title,
               ui_c(UC_GREY), p->desc, ui_c(UC_RESET));
    }
    ui_title("Kernel lock order (acquire strictly upwards)");
    printf("  %sproc%s ─▶ %smm%s ─▶ %stlb%s ─▶ %sstore%s ─▶ %sstats%s ─▶ %slog%s\n\n",
           ui_c(UC_ACCENT), ui_c(UC_RESET), ui_c(UC_ACCENT), ui_c(UC_RESET), ui_c(UC_ACCENT), ui_c(UC_RESET),
           ui_c(UC_ACCENT), ui_c(UC_RESET), ui_c(UC_ACCENT), ui_c(UC_RESET), ui_c(UC_ACCENT), ui_c(UC_RESET));
    return 0;
}

__attribute__((constructor)) static void reg(void)
{
    command_register("help", "[group]", "show commands and every configurable option", 0, cmd_help);
    command_register("info", "", "show the memory geometry, policies and lock order", 5, cmd_info);
}
