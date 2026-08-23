#include "hal.h"
#include <Arduino.h>
#include <EEPROM.h>

// LogicalPin -> STM32duino pin. Order MUST match the LogicalPin enum.
// Values come from hardware/PINOUT.md (read off the schematic).
static const uint32_t ARDUINO_PIN[LP_COUNT] = {
    PB2,  PB3,  PB4,            // HALL1..3
    PB5,  PB6,  PB7,            // ENDSTOP-1..3
    PB13, PB12,                 // KEY1, KEY2
    PA4,  PA5,  PB10, PB11,     // Extension interface
    PA2,  PA3,                  // FEED, RETURN
    PB14, PB15,                 // FIL-MOTION, FIL-SWITCH
    PA15, PA8,                  // ERR_LED, STATE_LED
    PA6,  PA7,  PC13, PB1, PB0, // EN, DIR, STEP, UART, DIAG
    PB8,  PB9,                  // ENCODE-1/2
    PA0,  PA1,                  // ADC_VIN, ADC_TEMP
};

void hal_init() {}

void hal_pin_mode(LogicalPin p, PinMode_ m) {
    if (p >= LP_COUNT) return;
    switch (m) {
        case HAL_IN:        pinMode(ARDUINO_PIN[p], INPUT); break;
        case HAL_IN_PULLUP: pinMode(ARDUINO_PIN[p], INPUT_PULLUP); break;
        case HAL_OUT:       pinMode(ARDUINO_PIN[p], OUTPUT); break;
    }
}

bool hal_read(LogicalPin p) {
    if (p >= LP_COUNT) return false;
    return digitalRead(ARDUINO_PIN[p]) != 0;
}

void hal_write(LogicalPin p, bool level) {
    if (p >= LP_COUNT) return;
    digitalWrite(ARDUINO_PIN[p], level ? HIGH : LOW);
}

uint32_t hal_millis() { return millis(); }

// --- persistence -------------------------------------------------------
// STM32duino emulates EEPROM in a flash page. Reads are cheap; the whole
// page is only erased/written on commit.

#define STORE_BASE 0

bool hal_store_load(uint8_t* buf, uint16_t len) {
    for (uint16_t i = 0; i < len; ++i) buf[i] = EEPROM.read(STORE_BASE + i);
    return true;              // validity is decided by cfg_deserialize
}

void hal_store_save(const uint8_t* buf, uint16_t len) {
    for (uint16_t i = 0; i < len; ++i) EEPROM.update(STORE_BASE + i, buf[i]);
}

// --- console -----------------------------------------------------------

void hal_serial_begin() { Serial.begin(115200); }

int hal_serial_read() { return Serial.available() ? Serial.read() : -1; }

void hal_serial_write(const char* s) { Serial.print(s); }

// --- watchdog ----------------------------------------------------------
// 2 s timeout, matching stock. Fed from the main loop.

void hal_iwdg_init() {
    IWDG->KR  = 0x5555;
    IWDG->PR  = 6;               // prescaler /256, same as stock
    IWDG->RLR = 125 * 10 - 1;
    IWDG->KR  = 0xCCCC;
}

void hal_iwdg_feed() { IWDG->KR = 0xAAAA; }
