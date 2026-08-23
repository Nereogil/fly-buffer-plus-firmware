// Host unit tests for the serial console.
#include <unity.h>
#include <string.h>
#include <stdio.h>

#include "config.h"
#include "console.h"

static char        g_out[4096];
static size_t      g_len;
static BufferConfig g_cfg;
static ConsoleCtx   g_ctx;

static void capture(const char* s) {
    size_t n = strlen(s);
    if (g_len + n < sizeof(g_out) - 1) { memcpy(g_out + g_len, s, n); g_len += n; }
    g_out[g_len] = 0;
}

static void reset(void) {
    g_len = 0; g_out[0] = 0;
    cfg_defaults(g_cfg);
    g_ctx = ConsoleCtx{&g_cfg, capture, false, false, false};
}

static bool said(const char* needle) { return strstr(g_out, needle) != nullptr; }

static void run(const char* line) { console_exec(line, g_ctx); }

// ------------------------------------------------------------------------

static void test_query_returns_value(void) {
    reset();
    run("speed");
    TEST_ASSERT_TRUE(said("speed=30"));
    TEST_ASSERT_FALSE(g_ctx.dirty);       // a query must not dirty the config
}

static void test_set_changes_value_and_marks_dirty(void) {
    reset();
    run("speed 45");
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 45.0f, g_cfg.speed_mm_s);
    TEST_ASSERT_TRUE(g_ctx.dirty);
    TEST_ASSERT_TRUE(g_ctx.apply_requested);
}

// The exact input that broke the real buffer. Stock firmware accepts it.
static void test_set_speed_100_is_rejected_out_of_range(void) {
    reset();
    run("speed 250");
    TEST_ASSERT_TRUE(said("out of range"));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 30.0f, g_cfg.speed_mm_s);   // unchanged
    TEST_ASSERT_FALSE(g_ctx.dirty);
}

static void test_set_rejects_non_numeric(void) {
    reset();
    run("speed banana");
    TEST_ASSERT_TRUE(said("not a number"));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 30.0f, g_cfg.speed_mm_s);
    TEST_ASSERT_FALSE(g_ctx.dirty);
}

static void test_set_rejects_trailing_garbage(void) {
    reset();
    run("speed 45x");
    TEST_ASSERT_TRUE(said("not a number"));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 30.0f, g_cfg.speed_mm_s);
}

static void test_unknown_command(void) {
    reset();
    run("xyzzy");
    TEST_ASSERT_TRUE(said("unknown command"));
}

static void test_blank_line_is_silent(void) {
    reset();
    run("");
    run("   ");
    TEST_ASSERT_EQUAL_size_t(0, g_len);
}

static void test_case_insensitive(void) {
    reset();
    run("SPEED 45");
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 45.0f, g_cfg.speed_mm_s);
}

static void test_extra_whitespace_tolerated(void) {
    reset();
    run("   speed    45   ");
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 45.0f, g_cfg.speed_mm_s);
}

static void test_info_lists_every_parameter(void) {
    reset();
    run("info");
    for (uint8_t i = 0; i < PARAM_COUNT; ++i) TEST_ASSERT_TRUE(said(PARAMS[i].name));
}

// info must show the derived rpm, so a mm/s-vs-r/min mix-up is visible
// rather than silently wrong - the failure mode that started all this.
static void test_info_shows_derived_rpm_and_steps_per_mm(void) {
    reset();
    run("info");
    TEST_ASSERT_TRUE(said("speed_rpm="));
    TEST_ASSERT_TRUE(said("steps_per_mm="));
}

static void test_info_reports_unsaved_state(void) {
    reset();
    run("info");
    TEST_ASSERT_TRUE(said("[saved]"));
    reset();
    run("speed 45");
    run("info");
    TEST_ASSERT_TRUE(said("[unsaved changes]"));
}

static void test_defaults_restores_but_does_not_save(void) {
    reset();
    run("speed 45");
    run("defaults");
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 30.0f, g_cfg.speed_mm_s);
    TEST_ASSERT_TRUE(g_ctx.dirty);              // still needs an explicit save
    TEST_ASSERT_FALSE(g_ctx.save_requested);
}

static void test_save_sets_request_flag(void) {
    reset();
    run("save");
    TEST_ASSERT_TRUE(g_ctx.save_requested);
}

// 'pins' must print the names from Mellow's connector diagram, so what the
// console says matches the board.
static void test_pins_lists_official_names(void) {
    reset();
    run("pins");
    TEST_ASSERT_TRUE(said("FEED"));
    TEST_ASSERT_TRUE(said("RETURN"));
    TEST_ASSERT_TRUE(said("PA4"));
    TEST_ASSERT_TRUE(said("FIL-MOTION"));
    TEST_ASSERT_TRUE(said("FIL-SWITCH"));
}

static void test_version(void) {
    reset();
    run("version");
    TEST_ASSERT_TRUE(said("version:"));
}

static void test_boost_can_be_disabled_with_zero(void) {
    reset();
    run("boost 0");
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, g_cfg.boost_factor);
    reset();
    run("boost 0.5");
    TEST_ASSERT_TRUE(said("out of range"));
}

static void test_line_assembly_handles_crlf(void) {
    reset();
    const char* s = "speed 45\r\n";
    for (const char* q = s; *q; ++q) console_rx(*q, g_ctx);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 45.0f, g_cfg.speed_mm_s);
}

static void test_overlong_line_does_not_overflow(void) {
    reset();
    char big[CONSOLE_LINE_MAX * 3];
    memset(big, 'a', sizeof(big) - 1);
    big[sizeof(big) - 1] = 0;
    run(big);                                   // must not crash
    TEST_ASSERT_TRUE(said("unknown command"));
}

void setUp(void) {}
void tearDown(void) {}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_query_returns_value);
    RUN_TEST(test_set_changes_value_and_marks_dirty);
    RUN_TEST(test_set_speed_100_is_rejected_out_of_range);
    RUN_TEST(test_set_rejects_non_numeric);
    RUN_TEST(test_set_rejects_trailing_garbage);
    RUN_TEST(test_unknown_command);
    RUN_TEST(test_blank_line_is_silent);
    RUN_TEST(test_case_insensitive);
    RUN_TEST(test_extra_whitespace_tolerated);
    RUN_TEST(test_info_lists_every_parameter);
    RUN_TEST(test_info_shows_derived_rpm_and_steps_per_mm);
    RUN_TEST(test_info_reports_unsaved_state);
    RUN_TEST(test_defaults_restores_but_does_not_save);
    RUN_TEST(test_save_sets_request_flag);
    RUN_TEST(test_pins_lists_official_names);
    RUN_TEST(test_version);
    RUN_TEST(test_boost_can_be_disabled_with_zero);
    RUN_TEST(test_line_assembly_handles_crlf);
    RUN_TEST(test_overlong_line_does_not_overflow);
    return UNITY_END();
}
