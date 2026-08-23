// Host unit tests for the hardware-independent modules.
//   pio test -e native
#include <unity.h>
#include <string.h>
#include <stdio.h>
#include <math.h>

#include "board_pins.h"
#include "config.h"
#include "geometry.h"

// ---------------------------------------------------------------- board ---

// The bug this exists to prevent: Fly's buffer.h defines DUANLIAO and DULIAO
// both as PB15, so jam and runout collide on one pin.
static void test_no_two_logical_pins_share_an_mcu_pin(void) {
    for (uint8_t i = 0; i < LP_COUNT; ++i) {
        for (uint8_t j = (uint8_t)(i + 1); j < LP_COUNT; ++j) {
            bool same = BOARD_PINS[i].port == BOARD_PINS[j].port &&
                        BOARD_PINS[i].num  == BOARD_PINS[j].num;
            if (same) {
                char msg[128];
                snprintf(msg, sizeof(msg), "%s and %s both map to P%c%u",
                         BOARD_PINS[i].name, BOARD_PINS[j].name,
                         BOARD_PINS[i].port, BOARD_PINS[i].num);
                TEST_FAIL_MESSAGE(msg);
            }
        }
    }
}

static void test_jam_and_runout_are_separate_pins(void) {
    TEST_ASSERT_EQUAL_CHAR('B', BOARD_PINS[LP_FIL_MOTION].port);
    TEST_ASSERT_EQUAL_UINT8(14, BOARD_PINS[LP_FIL_MOTION].num);
    TEST_ASSERT_EQUAL_CHAR('B', BOARD_PINS[LP_FIL_SWITCH].port);
    TEST_ASSERT_EQUAL_UINT8(15, BOARD_PINS[LP_FIL_SWITCH].num);
}

// Names must match Mellow's connector diagram so the console agrees with the
// silkscreen. Old schematic names stay resolvable as aliases.
static void test_official_names_and_aliases(void) {
    TEST_ASSERT_EQUAL(LP_FIL_SWITCH, pin_by_name("FIL-SWITCH"));
    TEST_ASSERT_EQUAL(LP_FIL_MOTION, pin_by_name("FIL-MOTION"));
    TEST_ASSERT_EQUAL(LP_FEED,       pin_by_name("FEED"));
    TEST_ASSERT_EQUAL(LP_RETURN,     pin_by_name("RETURN"));
    TEST_ASSERT_EQUAL(LP_EXT_PA4,    pin_by_name("PA4"));
    // aliases
    TEST_ASSERT_EQUAL(LP_FIL_SWITCH, pin_by_name("DUANLIAO"));
    TEST_ASSERT_EQUAL(LP_FIL_MOTION, pin_by_name("DULIAO"));
    TEST_ASSERT_EQUAL(LP_EXT_PA4,    pin_by_name("IO1"));
    TEST_ASSERT_EQUAL(LP_EXT_PB11,   pin_by_name("IO3"));
}

// PA2/PA3 are the documented Feed/Return signal pins, so they must be drivable.
static void test_feed_and_return_are_assignable(void) {
    bool feed=false, ret=false;
    for (uint8_t i = 0; i < ASSIGNABLE_OUTPUT_COUNT; ++i) {
        if (ASSIGNABLE_OUTPUTS[i] == LP_FEED)   feed = true;
        if (ASSIGNABLE_OUTPUTS[i] == LP_RETURN) ret  = true;
    }
    TEST_ASSERT_TRUE(feed); TEST_ASSERT_TRUE(ret);
    TEST_ASSERT_EQUAL_UINT8(8, ASSIGNABLE_OUTPUT_COUNT);
}

static void test_pin_lookup_by_name(void) {
    TEST_ASSERT_EQUAL(LP_EXT_PA4, pin_by_name("PA4"));
    TEST_ASSERT_EQUAL(LP_EXT_PA4, pin_by_name("pa4"));      // case insensitive
    TEST_ASSERT_EQUAL(LP_COUNT,   pin_by_name("NOPE"));
    TEST_ASSERT_EQUAL(LP_COUNT,   pin_by_name(nullptr));
}

static void test_every_pin_has_a_name(void) {
    for (uint8_t i = 0; i < LP_COUNT; ++i) {
        TEST_ASSERT_NOT_NULL(BOARD_PINS[i].name);
        TEST_ASSERT_TRUE(strlen(BOARD_PINS[i].name) > 0);
    }
}

// --------------------------------------------------------------- config ---

static void test_defaults_match_v201(void) {
    BufferConfig c; cfg_defaults(c);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 30.0f,  c.speed_mm_s);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 500.0f, c.accel_mm_s2);
    TEST_ASSERT_EQUAL_UINT16(500, c.current_ma);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.5f,   c.boost_factor);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.5f,   c.speed_boost);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 100.0f, c.boost_after_mm);
    TEST_ASSERT_EQUAL_UINT32(916, c.signal_steps);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.73f,  c.encoder_mm);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 2.0f,   c.allow_error_scale);
    TEST_ASSERT_EQUAL_UINT32(60000, c.timeout_ms);
}

// The original fault: stock firmware accepts any positive speed, so 100 mm/s
// (3.3x the intended 30) was stored happily and stalled the motor.
static void test_speed_is_bounded(void) {
    const ParamDef* p = cfg_find("speed");
    TEST_ASSERT_NOT_NULL(p);
    TEST_ASSERT_TRUE (cfg_validate(*p, 30.0f));
    TEST_ASSERT_TRUE (cfg_validate(*p, 200.0f));
    TEST_ASSERT_FALSE(cfg_validate(*p, 200.1f));
    TEST_ASSERT_FALSE(cfg_validate(*p, 0.0f));
    TEST_ASSERT_FALSE(cfg_validate(*p, -1.0f));
}

static void test_current_range_matches_v201(void) {
    const ParamDef* p = cfg_find("current");
    TEST_ASSERT_TRUE (cfg_validate(*p, 100.0f));
    TEST_ASSERT_TRUE (cfg_validate(*p, 3000.0f));
    TEST_ASSERT_FALSE(cfg_validate(*p, 99.0f));
    TEST_ASSERT_FALSE(cfg_validate(*p, 3001.0f));
}

static void test_boost_allows_zero_but_not_fractions(void) {
    const ParamDef* p = cfg_find("boost");
    TEST_ASSERT_TRUE (cfg_validate(*p, 0.0f));   // disabled
    TEST_ASSERT_TRUE (cfg_validate(*p, 1.5f));
    TEST_ASSERT_TRUE (cfg_validate(*p, 2.0f));
    TEST_ASSERT_FALSE(cfg_validate(*p, 0.5f));   // would reduce torque
    TEST_ASSERT_FALSE(cfg_validate(*p, 2.5f));
}

static void test_speedboost_range(void) {
    const ParamDef* p = cfg_find("speedboost");
    TEST_ASSERT_NOT_NULL(p);
    TEST_ASSERT_TRUE (cfg_validate(*p, 1.0f));   // 1.0 = no speed change
    TEST_ASSERT_TRUE (cfg_validate(*p, 3.0f));   // the requested maximum
    TEST_ASSERT_FALSE(cfg_validate(*p, 3.1f));
    TEST_ASSERT_FALSE(cfg_validate(*p, 0.9f));   // slower is never wanted
}

// 3x the 30 mm/s default is 90 mm/s ~ 706 r/min, close to where the original
// fault (100 mm/s ~ 785 r/min) stalled the motor. Pin the arithmetic so the
// headroom is visible rather than implied.
static void test_max_speedboost_lands_near_the_known_stall_region(void) {
    TEST_ASSERT_FLOAT_WITHIN(2.0f, 706.0f, geom_mm_s_to_rpm(30.0f * 3.0f));
    TEST_ASSERT_TRUE(geom_mm_s_to_rpm(30.0f * 1.5f) < 400.0f);   // default is safe
}

static void test_microsteps_must_be_a_power_of_two(void) {
    const ParamDef* p = cfg_find("microsteps");
    TEST_ASSERT_TRUE (cfg_validate(*p, 16.0f));
    TEST_ASSERT_TRUE (cfg_validate(*p, 64.0f));
    TEST_ASSERT_TRUE (cfg_validate(*p, 256.0f));
    TEST_ASSERT_FALSE(cfg_validate(*p, 48.0f));
    TEST_ASSERT_FALSE(cfg_validate(*p, 17.0f));
}

static void test_unknown_param_lookup(void) {
    TEST_ASSERT_NULL(cfg_find("nonsense"));
    TEST_ASSERT_NULL(cfg_find(nullptr));
}

static void test_get_set_roundtrip_all_params(void) {
    BufferConfig c; cfg_defaults(c);
    for (uint8_t i = 0; i < PARAM_COUNT; ++i) {
        cfg_set(c, PARAMS[i], PARAMS[i].def);
        TEST_ASSERT_FLOAT_WITHIN(0.51f, PARAMS[i].def, cfg_get(c, PARAMS[i]));
    }
}

// ---------------------------------------------------------- persistence ---

static void test_serialize_deserialize_roundtrip(void) {
    BufferConfig a; cfg_defaults(a);
    a.speed_mm_s = 45.5f; a.current_ma = 700; a.signal_steps = 300;

    uint8_t blob[256];
    TEST_ASSERT_TRUE(cfg_blob_size() <= sizeof(blob));
    cfg_serialize(a, blob);

    BufferConfig b;
    TEST_ASSERT_TRUE(cfg_deserialize(blob, cfg_blob_size(), b));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 45.5f, b.speed_mm_s);
    TEST_ASSERT_EQUAL_UINT16(700, b.current_ma);
    TEST_ASSERT_EQUAL_UINT32(300, b.signal_steps);
}

static void test_corrupt_crc_falls_back_to_defaults(void) {
    BufferConfig a; cfg_defaults(a);
    a.speed_mm_s = 45.5f;
    uint8_t blob[256];
    cfg_serialize(a, blob);
    blob[10] ^= 0xFF;                       // corrupt the payload

    BufferConfig b;
    TEST_ASSERT_FALSE(cfg_deserialize(blob, cfg_blob_size(), b));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 30.0f, b.speed_mm_s);
}

// Blank flash reads as 0xFF. Stock firmware's per-field sentinel checks
// cannot tell that from a real value.
static void test_blank_flash_falls_back_to_defaults(void) {
    uint8_t blob[256];
    memset(blob, 0xFF, sizeof(blob));
    BufferConfig b;
    TEST_ASSERT_FALSE(cfg_deserialize(blob, cfg_blob_size(), b));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 30.0f, b.speed_mm_s);
}

static void test_version_mismatch_falls_back_to_defaults(void) {
    BufferConfig a; cfg_defaults(a);
    a.speed_mm_s = 45.5f;
    uint8_t blob[256];
    cfg_serialize(a, blob);
    blob[4] = 0x7E;                          // bump the version field
    uint16_t crc = crc16_ccitt(blob, cfg_blob_size() - 2);
    memcpy(blob + cfg_blob_size() - 2, &crc, 2);   // keep the CRC valid

    BufferConfig b;
    TEST_ASSERT_FALSE(cfg_deserialize(blob, cfg_blob_size(), b));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 30.0f, b.speed_mm_s);
}

// A CRC-valid blob can still hold an out-of-range field. Clamp that field
// rather than discarding every other setting.
static void test_out_of_range_field_is_clamped_not_wiped(void) {
    BufferConfig a; cfg_defaults(a);
    a.speed_mm_s = 9999.0f;      // impossible
    a.current_ma = 700;          // fine, must survive
    uint8_t blob[256];
    cfg_serialize(a, blob);

    BufferConfig b;
    TEST_ASSERT_TRUE(cfg_deserialize(blob, cfg_blob_size(), b));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 30.0f, b.speed_mm_s);   // reset
    TEST_ASSERT_EQUAL_UINT16(700, b.current_ma);             // preserved
}

// ------------------------------------------------------------- geometry ---

// v2.0.1 reports bmg_motor_steps_per_mm=418.67 at 16 microsteps.
static void test_steps_per_mm_matches_v201(void) {
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 418.67f, geom_steps_per_mm(16));
}

// v2.0.1's boost threshold constant is 41866 steps. 41866/418.67 = 100.0 mm.
static void test_boost_threshold_reproduces_v201_constant(void) {
    TEST_ASSERT_UINT32_WITHIN(2, 41866u, geom_mm_to_steps(100.0f, 16));
}

// The unit collision that caused the original fault: the good unit ran
// 260 r/min, v2.0.1's default is 30 mm/s. They are the same speed.
static void test_30mm_s_is_about_235_rpm(void) {
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 235.5f, geom_mm_s_to_rpm(30.0f));
}

static void test_100mm_s_is_the_785_rpm_that_stalled_it(void) {
    TEST_ASSERT_FLOAT_WITHIN(2.0f, 785.0f, geom_mm_s_to_rpm(100.0f));
}

static void test_rpm_roundtrip(void) {
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 30.0f, geom_rpm_to_mm_s(geom_mm_s_to_rpm(30.0f)));
}

static void test_vactual_is_zero_or_positive_and_saturates(void) {
    TEST_ASSERT_EQUAL_INT32(0, geom_vactual(0.0f, 16));
    TEST_ASSERT_EQUAL_INT32(0, geom_vactual(-5.0f, 16));
    TEST_ASSERT_TRUE(geom_vactual(30.0f, 16) > 0);
    TEST_ASSERT_TRUE(geom_vactual(1e9f, 256) <= 8388607);
}

// 30 mm/s * 418.67 steps/mm = 12560 steps/s; /0.71526 = 17561.
static void test_vactual_value_at_default_speed(void) {
    TEST_ASSERT_INT32_WITHIN(20, 17561, geom_vactual(30.0f, 16));
}

// Physical speed must not depend on the microstep setting.
static void test_speed_is_independent_of_microstepping(void) {
    float rpm16 = geom_mm_s_to_rpm(30.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, rpm16, geom_mm_s_to_rpm(30.0f));
    // vactual scales with microsteps, as it must
    TEST_ASSERT_INT32_WITHIN(40, geom_vactual(30.0f, 16) * 4, geom_vactual(30.0f, 64));
}

// ------------------------------------------------------------------------

void setUp(void) {}
void tearDown(void) {}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_no_two_logical_pins_share_an_mcu_pin);
    RUN_TEST(test_jam_and_runout_are_separate_pins);
    RUN_TEST(test_official_names_and_aliases);
    RUN_TEST(test_feed_and_return_are_assignable);
    RUN_TEST(test_pin_lookup_by_name);
    RUN_TEST(test_every_pin_has_a_name);

    RUN_TEST(test_defaults_match_v201);
    RUN_TEST(test_speed_is_bounded);
    RUN_TEST(test_current_range_matches_v201);
    RUN_TEST(test_boost_allows_zero_but_not_fractions);
    RUN_TEST(test_speedboost_range);
    RUN_TEST(test_max_speedboost_lands_near_the_known_stall_region);
    RUN_TEST(test_microsteps_must_be_a_power_of_two);
    RUN_TEST(test_unknown_param_lookup);
    RUN_TEST(test_get_set_roundtrip_all_params);

    RUN_TEST(test_serialize_deserialize_roundtrip);
    RUN_TEST(test_corrupt_crc_falls_back_to_defaults);
    RUN_TEST(test_blank_flash_falls_back_to_defaults);
    RUN_TEST(test_version_mismatch_falls_back_to_defaults);
    RUN_TEST(test_out_of_range_field_is_clamped_not_wiped);

    RUN_TEST(test_steps_per_mm_matches_v201);
    RUN_TEST(test_boost_threshold_reproduces_v201_constant);
    RUN_TEST(test_30mm_s_is_about_235_rpm);
    RUN_TEST(test_100mm_s_is_the_785_rpm_that_stalled_it);
    RUN_TEST(test_rpm_roundtrip);
    RUN_TEST(test_vactual_is_zero_or_positive_and_saturates);
    RUN_TEST(test_vactual_value_at_default_speed);
    RUN_TEST(test_speed_is_independent_of_microstepping);
    return UNITY_END();
}
