// Event -> output pin mapping. The buffer state machine emits named events;
// this decides which physical pin moves. Output and clock are injected so
// the module stays host-testable.
#pragma once
#include <stdint.h>
#include "config.h"
#include "board_pins.h"

typedef void     (*IoWriteFn)(LogicalPin, bool);
typedef uint32_t (*IoClockFn)();

void iomap_init(BufferConfig* cfg, IoWriteFn w, IoClockFn clk);

// LEVEL entries follow `state`; PULSE entries fire on a rising edge only.
void iomap_emit(uint8_t event, bool state);

// Drives pulse timeouts. Call every loop.
void iomap_tick();

// Re-drive every LEVEL output to its inactive state and configure pins.
void iomap_reset_outputs();

bool iomap_set(uint8_t slot, uint8_t event, uint8_t pin,
               uint8_t mode, uint8_t active_low, uint16_t pulse_ms);
bool iomap_clear(uint8_t slot);

// True if the pin is one the map is permitted to drive.
bool iomap_pin_allowed(uint8_t pin);
