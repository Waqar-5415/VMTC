#include "testlib.h"
#include "config.h"
#include "options.h"

TEST(set_and_validate)
{
    opt_reset_all();
    CHECK(opt_set("frames", "128"));
    CHECK_EQ(g_cfg.frames, 128);
    CHECK(!opt_set("frames", "0"));           /* below minimum                 */
    CHECK(!opt_set("frames", "abc"));
    CHECK(!opt_set("policy", "random"));      /* not an allowed choice          */
    CHECK(opt_set("policy", "fifo"));
    CHECK(!opt_set("no-such-option", "1"));
    CHECK(opt_set("verify", "off"));
    CHECK(!g_cfg.verify);
}

TEST(command_line_parsing)
{
    opt_reset_all();
    char *argv[] = {"--frames=9", "trace", "--policy", "fifo", "--no-verify", "extra"};
    char *rest[8];
    int n = opt_parse_args(6, argv, rest, 8);
    CHECK_EQ(n, 2);
    CHECK_EQ(g_cfg.frames, 9);
    CHECK(!strcmp(g_cfg.policy, "fifo"));
    CHECK(!g_cfg.verify);
    CHECK(opt_was_set("frames"));
    CHECK(!opt_was_set("tlb"));
}

TEST(reset_restores_defaults)
{
    opt_set("frames", "7");
    opt_reset_all();
    CHECK_EQ(g_cfg.frames, 64);
    CHECK(!opt_was_set("frames"));
}

int main(void)
{
    printf("option registry\n");
    RUN(set_and_validate);
    RUN(command_line_parsing);
    RUN(reset_restores_defaults);
    TEST_DONE();
}
