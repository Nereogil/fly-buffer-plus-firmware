#include "iomap.h"

static BufferConfig* s_cfg = nullptr;
static IoWriteFn     s_write = nullptr;
static IoClockFn     s_clock = nullptr;

static uint32_t s_pulse_until[IOMAP_SLOTS];   // 0 = not pulsing
static bool     s_last_state[EV_COUNT];

void iomap_init(BufferConfig* cfg, IoWriteFn w, IoClockFn clk) {
    s_cfg = cfg; s_write = w; s_clock = clk;
    for (uint8_t i = 0; i < IOMAP_SLOTS; ++i) s_pulse_until[i] = 0;
    for (uint8_t i = 0; i < EV_COUNT; ++i)    s_last_state[i]  = false;
}

bool iomap_pin_allowed(uint8_t pin) {
    for (uint8_t i = 0; i < ASSIGNABLE_OUTPUT_COUNT; ++i)
        if ((uint8_t)ASSIGNABLE_OUTPUTS[i] == pin) return true;
    return false;
}

static void drive(const IoMapEntry& e, bool active) {
    if (!s_write) return;
    s_write((LogicalPin)e.pin, e.active_low ? !active : active);
}

void iomap_reset_outputs() {
    if (!s_cfg) return;
    for (uint8_t i = 0; i < IOMAP_SLOTS; ++i) {
        const IoMapEntry& e = s_cfg->iomap[i];
        if (e.event == IOMAP_UNUSED) continue;
        if (!iomap_pin_allowed(e.pin)) continue;
        drive(e, false);
        s_pulse_until[i] = 0;
    }
}

void iomap_emit(uint8_t event, bool state) {
    if (!s_cfg || event >= EV_COUNT) return;

    bool rising = state && !s_last_state[event];
    s_last_state[event] = state;

    for (uint8_t i = 0; i < IOMAP_SLOTS; ++i) {
        IoMapEntry& e = s_cfg->iomap[i];
        if (e.event != event) continue;
        // A slot pointing at a non-assignable pin is ignored rather than
        // driven: a stale blob must never poke TEMP1 or a hall input.
        if (!iomap_pin_allowed(e.pin)) continue;

        if (e.mode == IO_LEVEL) {
            drive(e, state);
        } else if (rising) {
            drive(e, true);
            uint32_t now = s_clock ? s_clock() : 0;
            uint32_t ms  = e.pulse_ms ? e.pulse_ms : 100;
            s_pulse_until[i] = now + ms;
            if (s_pulse_until[i] == 0) s_pulse_until[i] = 1;   // avoid the sentinel
        }
    }
}

void iomap_tick() {
    if (!s_cfg || !s_clock) return;
    uint32_t now = s_clock();
    for (uint8_t i = 0; i < IOMAP_SLOTS; ++i) {
        if (s_pulse_until[i] == 0) continue;
        // Wrap-safe: compare the signed difference, not the raw values.
        if ((int32_t)(now - s_pulse_until[i]) >= 0) {
            drive(s_cfg->iomap[i], false);
            s_pulse_until[i] = 0;
        }
    }
}

bool iomap_set(uint8_t slot, uint8_t event, uint8_t pin,
               uint8_t mode, uint8_t active_low, uint16_t pulse_ms) {
    if (!s_cfg || slot >= IOMAP_SLOTS) return false;
    if (event >= EV_COUNT) return false;
    if (!iomap_pin_allowed(pin)) return false;
    if (mode > IO_PULSE) return false;

    s_cfg->iomap[slot] = {event, pin, mode, (uint8_t)(active_low ? 1 : 0), pulse_ms};
    s_pulse_until[slot] = 0;
    drive(s_cfg->iomap[slot], false);
    return true;
}

bool iomap_clear(uint8_t slot) {
    if (!s_cfg || slot >= IOMAP_SLOTS) return false;
    if (s_cfg->iomap[slot].event != IOMAP_UNUSED &&
        iomap_pin_allowed(s_cfg->iomap[slot].pin))
        drive(s_cfg->iomap[slot], false);
    s_cfg->iomap[slot].event = IOMAP_UNUSED;
    s_pulse_until[slot] = 0;
    return true;
}
