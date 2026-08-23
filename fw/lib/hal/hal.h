// Thin Arduino/STM32 glue. The only module allowed to touch Arduino APIs,
// so everything above it stays host-testable.
#pragma once
#include <stdint.h>
#include "board_pins.h"

enum PinMode_ : uint8_t { HAL_IN, HAL_IN_PULLUP, HAL_OUT };

void     hal_init();
void     hal_pin_mode(LogicalPin p, PinMode_ m);
bool     hal_read(LogicalPin p);
void     hal_write(LogicalPin p, bool level);
uint32_t hal_millis();

// EEPROM-emulation blob. Returns false if nothing valid was stored.
bool hal_store_load(uint8_t* buf, uint16_t len);
void hal_store_save(const uint8_t* buf, uint16_t len);

// USB CDC console
void hal_serial_begin();
int  hal_serial_read();          // -1 when empty
void hal_serial_write(const char* s);

// Independent watchdog
void hal_iwdg_init();
void hal_iwdg_feed();
