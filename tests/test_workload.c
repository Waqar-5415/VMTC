#include "testlib.h"
#include "config.h"
#include "options.h"
#include "proc.h"
#include "vm.h"
#include "workload.h"
#include <unistd.h>

static void build(const char *preset, int n, int seed, workload_t *wl)
{
    opt_reset_all();
    char b[16]; snprintf(b, sizeof b, "%d", seed); opt_set("seed", b);
    CHECK(workload_preset(preset, n, wl));
}

TEST(all_presets_exist)
{
    workload_t wl;
    opt_reset_all();
    for (const char *const *n = workload_preset_names; *n; n++) {
        CHECK(workload_preset(*n, 4, &wl));
        CHECK_EQ(wl.n, 4);
    }
    CHECK(!workload_preset("bogus", 4, &wl));
}

TEST(same_seed_same_reference_string)
{
    workload_t wl; build("mixed", 3, 11, &wl);
    CHECK(vm_boot() == 0);
    workload_instantiate(&wl, 11);
    workload_instantiate(&wl, 11);               /* second copy: pids 3..5 */
    CHECK_EQ(g_nprocs, 6);
    int same = 1;
    for (int k = 0; k < 3; k++) {
        proc_t *a = g_procs[k], *b = g_procs[k + 3];
        for (size_t i = 0; i < a->nrefs; i++)
            if (a->refs[i].vaddr != b->refs[i].vaddr || a->refs[i].write != b->refs[i].write) same = 0;
    }
    CHECK(same);
    vm_halt();
}

TEST(different_seed_different_string)
{
    workload_t wl; build("locality", 1, 1, &wl);
    CHECK(vm_boot() == 0);
    workload_instantiate(&wl, 1);
    workload_instantiate(&wl, 2);
    int diff = 0;
    for (size_t i = 0; i < g_procs[0]->nrefs; i++) diff += g_procs[0]->refs[i].vaddr != g_procs[1]->refs[i].vaddr;
    CHECK(diff > 100);
    vm_halt();
}

TEST(references_respect_address_space_and_read_only_code)
{
    workload_t wl; build("mixed", 6, 3, &wl);
    CHECK(vm_boot() == 0);
    workload_instantiate(&wl, 3);
    int bad = 0;
    for (int k = 0; k < g_nprocs; k++) {
        proc_t *p = g_procs[k];
        for (size_t i = 0; i < p->nrefs; i++) {
            uint32_t vpn = p->refs[i].vaddr >> PAGE_SHIFT;
            if (vpn >= p->vpages) bad++;
            if (vpn < p->ro_pages && p->refs[i].write) bad++;
        }
    }
    CHECK_EQ(bad, 0);
    vm_halt();
}

TEST(patterns_have_the_expected_shape)
{
    workload_t wl; memset(&wl, 0, sizeof wl);
    wl.n = 2;
    snprintf(wl.p[0].name, 32, "loop"); snprintf(wl.p[0].pattern, 16, "loop");
    wl.p[0].vpages = 64; wl.p[0].ws = 5; wl.p[0].refs = 50;
    snprintf(wl.p[1].name, 32, "seq"); snprintf(wl.p[1].pattern, 16, "sequential");
    wl.p[1].vpages = 20; wl.p[1].ws = 5; wl.p[1].refs = 50;
    CHECK(vm_boot() == 0);
    workload_instantiate(&wl, 1);
    int ok = 1;
    for (int i = 0; i < 50; i++) {
        if ((g_procs[0]->refs[i].vaddr >> PAGE_SHIFT) != (uint32_t)(i % 5)) ok = 0;
        if ((g_procs[1]->refs[i].vaddr >> PAGE_SHIFT) != (uint32_t)(i % 20)) ok = 0;
    }
    CHECK(ok);
    vm_halt();
}

TEST(workload_file_parsing)
{
    char path[] = "/tmp/vmtc_wl_XXXXXX";
    int fd = mkstemp(path);
    FILE *f = fdopen(fd, "w");
    fputs("# test\n[process]\nname = editor\npattern = zipf\nvpages = 200\nws = 12\nrefs = 777\ncount = 3\n"
          "[process]\nname = job\npattern = loop\nrefs = 100\n", f);
    fclose(f);
    workload_t wl;
    CHECK(workload_load(path, &wl));
    CHECK_EQ(wl.n, 4);                           /* 3 copies + 1 */
    CHECK(!strcmp(wl.p[0].pattern, "zipf"));
    CHECK_EQ(wl.p[0].refs, 777);
    CHECK_EQ(wl.p[2].ws, 12);
    CHECK(!strcmp(wl.p[3].name, "job"));
    unlink(path);
    CHECK(!workload_load("/nonexistent/file.wl", &wl));
}

int main(void)
{
    printf("workload generator\n");
    RUN(all_presets_exist);
    RUN(same_seed_same_reference_string);
    RUN(different_seed_different_string);
    RUN(references_respect_address_space_and_read_only_code);
    RUN(patterns_have_the_expected_shape);
    RUN(workload_file_parsing);
    TEST_DONE();
}
