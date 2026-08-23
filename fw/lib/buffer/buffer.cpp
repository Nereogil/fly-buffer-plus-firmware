#include "buffer.h"
#include "board_pins.h"
#include "hal.h"
#include "motor.h"
#include "iomap.h"

#define HOLD_MS      500     // press longer than this = jog, not a tap
#define TAP_WINDOW_MS 500    // second tap must arrive within this
#define DEBOUNCE_MS   20

static BufferConfig* s_cfg = nullptr;
static BufferState   s_state = BS_IDLE;
static uint32_t      s_feed_start_ms = 0;   // when continuous feeding began
static uint32_t      s_auto_start_ms = 0;   // full retract/load start
static bool          s_auto_switch_seen = false;
static float         s_auto_mark_mm = 0.0f;

struct Button {
    LogicalPin pin;
    bool     down;
    uint32_t down_ms;
    uint32_t last_change_ms;
    uint8_t  taps;
    uint32_t last_tap_ms;
    bool     hold_active;
};
static Button s_k1, s_k2;

static void bstate(BufferState s) { s_state = s; }

// --- sensors -------------------------------------------------------------

static bool filament_present() { return hal_read(LP_ENDSTOP3) == false; }
static bool hall_blocked(LogicalPin p) { return hal_read(p) != false; }

// --- buttons -------------------------------------------------------------

static void button_init(Button& b, LogicalPin p) {
    b = Button{p, false, 0, 0, 0, 0, false};
    hal_pin_mode(p, HAL_IN_PULLUP);
}

// Returns: 0 nothing, 1 tap completed, 2 double-tap completed.
// b.hold_active reflects a press held past HOLD_MS.
static uint8_t button_poll(Button& b, uint32_t now) {
    bool pressed = (hal_read(b.pin) == false);   // active low

    if (pressed != b.down && (now - b.last_change_ms) >= DEBOUNCE_MS) {
        b.last_change_ms = now;
        b.down = pressed;
        if (pressed) {
            b.down_ms = now;
        } else {
            if (b.hold_active) {
                b.hold_active = false;           // end of a jog, not a tap
            } else if ((now - b.down_ms) < HOLD_MS) {
                b.taps++;
                b.last_tap_ms = now;
                if (b.taps >= 2) { b.taps = 0; return 2; }
            }
        }
    }

    if (b.down && !b.hold_active && (now - b.down_ms) >= HOLD_MS)
        b.hold_active = true;

    // A lone tap only resolves once the double-tap window has closed.
    if (b.taps == 1 && (now - b.last_tap_ms) >= TAP_WINDOW_MS) {
        b.taps = 0;
        return 1;
    }
    return 0;
}

// --- automatic operations ------------------------------------------------

static void start_full_retract(uint32_t now) {
    bstate(BS_FULL_RETRACT);
    s_auto_start_ms = now;
    s_auto_switch_seen = false;
    motor_reset_travel();
    motor_set(MOTOR_RETRACT, *s_cfg, s_cfg->arspeed_mm_s);
}

static void start_full_load(uint32_t now) {
    bstate(BS_FULL_LOAD);
    s_auto_start_ms = now;
    s_auto_switch_seen = false;
    motor_reset_travel();
    motor_set(MOTOR_FEED, *s_cfg, s_cfg->arspeed_mm_s);
}

static void finish_auto(uint8_t done_event) {
    motor_set(MOTOR_STOP, *s_cfg);
    iomap_emit(done_event, true);
    iomap_emit(done_event, false);
    bstate(BS_IDLE);
}

// Shared body for full retract and full load: run until the filament switch
// reaches the wanted state, then a further clearance distance.
// Distance-based, so it does not change meaning when the speed changes.
static void tick_auto(uint32_t now, bool want_present, float extra_mm,
                      uint8_t done_event) {
    if (now - s_auto_start_ms > s_cfg->auto_timeout_ms) {
        finish_auto(done_event);
        return;
    }
    if (!s_auto_switch_seen) {
        if (filament_present() == want_present) {
            s_auto_switch_seen = true;
            s_auto_mark_mm = motor_travel_mm();
        }
        return;
    }
    if (motor_travel_mm() - s_auto_mark_mm >= extra_mm) finish_auto(done_event);
}

// --- init ----------------------------------------------------------------

void buffer_init(BufferConfig* cfg) {
    s_cfg = cfg;

    hal_pin_mode(LP_HALL1, HAL_IN);
    hal_pin_mode(LP_HALL2, HAL_IN);
    hal_pin_mode(LP_HALL3, HAL_IN);
    hal_pin_mode(LP_ENDSTOP3, HAL_IN);
    hal_pin_mode(LP_ERR_LED, HAL_OUT);
    hal_pin_mode(LP_STATE_LED, HAL_OUT);
    for (uint8_t i = 0; i < ASSIGNABLE_OUTPUT_COUNT; ++i)
        hal_pin_mode(ASSIGNABLE_OUTPUTS[i], HAL_OUT);

    button_init(s_k1, LP_KEY1);
    button_init(s_k2, LP_KEY2);

    iomap_reset_outputs();
    motor_init(*s_cfg);
    bstate(BS_IDLE);
}

void buffer_clear_error()      { if (s_state == BS_ERROR) bstate(BS_IDLE); }
BufferState buffer_state()     { return s_state; }
void buffer_on_config_changed(){ motor_apply(*s_cfg); }

const char* buffer_state_name() {
    switch (s_state) {
        case BS_IDLE:         return "idle";
        case BS_FEED:         return "feeding";
        case BS_RETRACT:      return "retracting";
        case BS_JOG_FEED:     return "jog-feed";
        case BS_JOG_RETRACT:  return "jog-retract";
        case BS_FULL_RETRACT: return "full-retract";
        case BS_FULL_LOAD:    return "full-load";
        case BS_NO_FILAMENT:  return "no-filament";
        case BS_ERROR:        return "error";
    }
    return "?";
}

// --- main tick -----------------------------------------------------------

void buffer_tick() {
    if (!s_cfg) return;
    uint32_t now = hal_millis();

    uint8_t e1 = button_poll(s_k1, now);   // KEY1 = retract
    uint8_t e2 = button_poll(s_k2, now);   // KEY2 = feed

    if (e1 == 1) { iomap_emit(EV_KEY1_TAP, true); iomap_emit(EV_KEY1_TAP, false);
                   buffer_clear_error(); }
    if (e2 == 1) { iomap_emit(EV_KEY2_TAP, true); iomap_emit(EV_KEY2_TAP, false);
                   buffer_clear_error(); }

    // Double-tap starts an automatic operation. Stock firmware wasted this
    // gesture on setting is_error.
    if (e1 == 2 && s_state != BS_FULL_RETRACT) { start_full_retract(now); }
    if (e2 == 2 && s_state != BS_FULL_LOAD)    { start_full_load(now); }

    if (s_state == BS_FULL_RETRACT) {
        if (s_k1.down || s_k2.down) { finish_auto(EV_FULL_RETRACT_DONE); }  // abort
        else tick_auto(now, false, s_cfg->retract_clear_mm, EV_FULL_RETRACT_DONE);
        motor_tick(*s_cfg);
        iomap_tick();
        return;
    }
    if (s_state == BS_FULL_LOAD) {
        if (s_k1.down || s_k2.down) { finish_auto(EV_FULL_LOAD_DONE); }
        else tick_auto(now, true, s_cfg->load_lead_mm, EV_FULL_LOAD_DONE);
        motor_tick(*s_cfg);
        iomap_tick();
        return;
    }

    // Held button jogs, and outranks the automatic logic.
    if (s_k1.hold_active || s_k2.hold_active) {
        MotorDir d = s_k1.hold_active ? MOTOR_RETRACT : MOTOR_FEED;
        if (motor_dir() != d) motor_set(d, *s_cfg);
        bstate(s_k1.hold_active ? BS_JOG_RETRACT : BS_JOG_FEED);
        s_feed_start_ms = 0;
        // Manual movement does NOT latch an error, unlike stock.
        motor_tick(*s_cfg);
        iomap_tick();
        return;
    }
    if (s_state == BS_JOG_FEED || s_state == BS_JOG_RETRACT) {
        motor_set(MOTOR_STOP, *s_cfg);
        bstate(BS_IDLE);
    }

    bool present = filament_present();
    iomap_emit(EV_FILAMENT_INSERTED, present);
    iomap_emit(EV_FILAMENT_REMOVED, !present);
    iomap_emit(EV_RUNOUT, !present);
    hal_write(LP_STATE_LED, present);

    if (!present) {
        motor_set(MOTOR_STOP, *s_cfg);
        bstate(BS_NO_FILAMENT);
        s_feed_start_ms = 0;
        iomap_emit(EV_FEEDING, false);
        iomap_emit(EV_RETRACTING, false);
        iomap_tick();
        return;
    }

    if (s_state == BS_ERROR) {
        motor_set(MOTOR_STOP, *s_cfg);
        hal_write(LP_ERR_LED, ((now / 250) & 1) != 0);
        iomap_emit(EV_ERROR, true);
        iomap_tick();
        return;
    }
    hal_write(LP_ERR_LED, false);
    iomap_emit(EV_ERROR, false);

    // Arm position. HALL3 = empty (feed), HALL2 = neutral (stop),
    // HALL1 = full (retract).
    bool h1 = hall_blocked(LP_HALL1);
    bool h2 = hall_blocked(LP_HALL2);
    bool h3 = hall_blocked(LP_HALL3);

    iomap_emit(EV_BUFFER_FULL,  h1);
    iomap_emit(EV_BUFFER_MID,   h2);
    iomap_emit(EV_BUFFER_EMPTY, h3);

    MotorDir want = MOTOR_STOP;
    if (h3)      want = MOTOR_FEED;
    else if (h1) want = MOTOR_RETRACT;
    else if (h2) want = MOTOR_STOP;
    else         want = motor_dir();       // between sensors: keep going

    if (want == MOTOR_FEED) {
        if (s_feed_start_ms == 0) s_feed_start_ms = now;
        if (now - s_feed_start_ms > s_cfg->timeout_ms) {
            // Fed continuously for the whole timeout without the arm ever
            // reaching neutral: jam, or the motor is stalling.
            motor_set(MOTOR_STOP, *s_cfg);
            bstate(BS_ERROR);
            s_feed_start_ms = 0;
            iomap_emit(EV_JAM, true);
            iomap_tick();
            return;
        }
    } else {
        s_feed_start_ms = 0;
        iomap_emit(EV_JAM, false);
    }

    if (motor_dir() != want) motor_set(want, *s_cfg);
    bstate(want == MOTOR_FEED ? BS_FEED : want == MOTOR_RETRACT ? BS_RETRACT : BS_IDLE);

    iomap_emit(EV_FEEDING,    want == MOTOR_FEED);
    iomap_emit(EV_RETRACTING, want == MOTOR_RETRACT);

    if (motor_tick(*s_cfg)) iomap_emit(EV_BOOST_ACTIVE, true);
    if (!motor_boosted())   iomap_emit(EV_BOOST_ACTIVE, false);

    iomap_tick();
}
