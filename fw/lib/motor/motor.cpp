#include "motor.h"
#include "geometry.h"
#include "board_pins.h"
#include "hal.h"
#include <TMCStepper.h>

#define R_SENSE        0.11f
#define DRIVER_ADDRESS 0b00
#define UART_BAUD      9600

// Single-wire UART on PB1 (schematic net "UATR").
static TMC2209Stepper drv(PB1, PB1, R_SENSE, DRIVER_ADDRESS);

static MotorDir s_dir      = MOTOR_STOP;
static bool     s_boosted  = false;
static float    s_speed    = 0.0f;   // mm/s currently commanded
static float    s_travel   = 0.0f;   // mm since last stop/direction change
static uint32_t s_last_ms  = 0;

// Stock firmware polls IFCNT and resends, because the bit-banged UART drops
// writes. Keep that.
static void write_verified(void (*apply)()) {
    uint8_t before = drv.IFCNT();
    apply();
    for (uint8_t retry = 0; retry < 3 && drv.IFCNT() == before; ++retry) apply();
}

static int32_t s_pending_vactual = 0;
static void    apply_vactual()  { drv.VACTUAL(s_pending_vactual); }

static void set_vactual(int32_t v) {
    s_pending_vactual = v;
    write_verified(apply_vactual);
}

void motor_init(const BufferConfig& cfg) {
    hal_pin_mode(LP_TMC_EN, HAL_OUT);
    hal_write(LP_TMC_EN, true);            // active low: start disabled

    drv.begin();
    drv.beginSerial(UART_BAUD);
    drv.I_scale_analog(false);
    drv.toff(5);
    drv.pwm_autoscale(true);
    motor_apply(cfg);
    set_vactual(0);
}

void motor_apply(const BufferConfig& cfg) {
    drv.microsteps(cfg.microsteps);
    drv.rms_current(cfg.current_ma);
    drv.en_spreadCycle(true);              // normal state
    s_boosted = false;
    s_travel  = 0.0f;
    // Force the direction-change path so a boosted s_speed can never be
    // re-applied as if it were the configured speed (and then boosted again).
    if (s_dir != MOTOR_STOP) {
        MotorDir d = s_dir; s_dir = MOTOR_STOP; motor_set(d, cfg);
    }
}

void motor_set(MotorDir dir, const BufferConfig& cfg, float speed_override) {
    float spd = (speed_override > 0.0f) ? speed_override : cfg.speed_mm_s;

    if (dir != s_dir) {
        // Direction changes go through a stop, and reset the boost window:
        // 100mm of feeding shouldn't leave retract starting boosted.
        set_vactual(0);
        s_travel  = 0.0f;
        if (s_boosted) {
            drv.rms_current(cfg.current_ma);
            drv.en_spreadCycle(true);
            s_boosted = false;          // s_speed is reassigned below
        }
    }

    s_dir   = dir;
    s_speed = spd;

    if (dir == MOTOR_STOP) {
        set_vactual(0);
        hal_write(LP_TMC_EN, true);        // disable
        return;
    }

    hal_write(LP_TMC_EN, false);           // enable
    // Stock: feed = shaft(1), retract = shaft(0). dir_invert swaps both.
    bool fwd = (dir == MOTOR_FEED);
    drv.shaft(cfg.dir_invert ? !fwd : fwd);
    set_vactual(geom_vactual(spd, cfg.microsteps));
    s_last_ms = hal_millis();
}

MotorDir motor_dir()      { return s_dir; }
bool     motor_boosted()  { return s_boosted; }
float    motor_travel_mm(){ return s_travel; }

void motor_reset_travel() { s_travel = 0.0f; s_last_ms = hal_millis(); }

bool motor_tick(const BufferConfig& cfg) {
    uint32_t now = hal_millis();

    if (s_dir == MOTOR_STOP) { s_last_ms = now; return false; }

    uint32_t dt = now - s_last_ms;
    if (dt == 0) return false;
    s_last_ms = now;
    s_travel += s_speed * (float)dt / 1000.0f;

    if (cfg.boost_factor <= 0.0f) return false;       // boost disabled
    if (s_boosted) return false;
    if (s_travel < cfg.boost_after_mm) return false;

    // Boost raises BOTH current and speed. v2.0.1 only raised current and
    // switched to StealthChop; current alone cannot make the motor turn
    // faster, so the speed multiplier is the part that actually matters.
    //
    // We deliberately stay in SpreadCycle here, unlike v2.0.1. StealthChop is
    // quieter but loses torque as RPM climbs, which is the wrong trade when
    // the whole point is to run faster.
    uint32_t boosted_ma = (uint32_t)(cfg.current_ma * cfg.boost_factor + 0.5f);
    if (boosted_ma > 3000) boosted_ma = 3000;
    drv.rms_current((uint16_t)boosted_ma);

    float sb = (cfg.speed_boost >= 1.0f) ? cfg.speed_boost : 1.0f;
    s_speed = s_speed * sb;
    set_vactual(geom_vactual(s_speed, cfg.microsteps));

    s_boosted = true;
    return true;
}
