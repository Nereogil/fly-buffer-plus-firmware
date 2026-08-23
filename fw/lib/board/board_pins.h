// Board pin map for the FLY Buffer PLUS (APM32F072C8).
//
// Names follow Mellow's OFFICIAL connector diagram, so what the console prints
// matches what is silkscreened on the board and drawn in the product docs.
// Where the schematic net name differs it is noted; see hardware/PINOUT.md.
//
// Deliberately free of Arduino headers so it compiles on the host for tests.
#pragma once
#include <stdint.h>

enum LogicalPin : uint8_t {
    // buffer arm hall sensors
    LP_HALL1, LP_HALL2, LP_HALL3,
    // endstop connectors
    LP_ENDSTOP1, LP_ENDSTOP2, LP_ENDSTOP3,
    // buttons
    LP_KEY1, LP_KEY2,
    // "Extension interface" connector — generic, no functional name in the docs
    LP_EXT_PA4, LP_EXT_PA5, LP_EXT_PB10, LP_EXT_PB11,
    // the same connector's signalling pair: 进料 / 退料
    LP_FEED, LP_RETURN,
    // "Main" connector, alongside 12-24V and GND — these go to the printer
    LP_FIL_MOTION,    // PB14, schematic net DULIAO  (堵料, jam)
    LP_FIL_SWITCH,    // PB15, schematic net DUANLIAO (断料, runout)
    // indicators
    LP_ERR_LED, LP_STATE_LED,
    // stepper driver
    LP_TMC_EN, LP_TMC_DIR, LP_TMC_STEP, LP_TMC_UART, LP_TMC_DIAG,
    // encoder connectors
    LP_ENCODE1, LP_ENCODE2,
    // analog sense (not exposed as GPIO)
    LP_ADC_VIN, LP_ADC_TEMP,
    LP_COUNT
};

struct PinDef {
    char        port;   // 'A' | 'B' | 'C'
    uint8_t     num;    // 0..15
    const char* name;   // official connector name, used by the console
};

extern const PinDef BOARD_PINS[LP_COUNT];

// Pins the iomap layer may drive as outputs.
extern const LogicalPin ASSIGNABLE_OUTPUTS[];
extern const uint8_t    ASSIGNABLE_OUTPUT_COUNT;

// Resolve a name to a logical pin, accepting the official name, the raw MCU
// pin (e.g. "PA4") and the older schematic names. LP_COUNT if unknown.
LogicalPin pin_by_name(const char* name);
