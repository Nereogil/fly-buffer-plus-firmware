#include "board_pins.h"

// Order MUST match the LogicalPin enum.
const PinDef BOARD_PINS[LP_COUNT] = {
    {'B',  2, "HALL1"},
    {'B',  3, "HALL2"},
    {'B',  4, "HALL3"},
    {'B',  5, "ENDSTOP-1"},   // Mellow's diagram prints "ENDSTOP-3" here too;
                              // the schematic net is ENDSTOP1. See PINOUT.md.
    {'B',  6, "ENDSTOP-2"},
    {'B',  7, "ENDSTOP-3"},
    {'B', 13, "KEY1"},
    {'B', 12, "KEY2"},
    {'A',  4, "PA4"},         // Extension interface — no functional name
    {'A',  5, "PA5"},
    {'B', 10, "PB10"},
    {'B', 11, "PB11"},
    {'A',  2, "FEED"},        // 进料
    {'A',  3, "RETURN"},      // 退料
    {'B', 14, "FIL-MOTION"},  // Main connector
    {'B', 15, "FIL-SWITCH"},  // Main connector
    {'A', 15, "ERR_LED"},
    {'A',  8, "STATE_LED"},
    {'A',  6, "EN"},
    {'A',  7, "DIR"},
    {'C', 13, "STEP"},
    {'B',  1, "UART"},
    {'B',  0, "DIAG"},
    {'B',  8, "ENCODE-1"},
    {'B',  9, "ENCODE-2"},
    {'A',  0, "ADC_VIN"},
    {'A',  1, "ADC_TEMP"},
};

// Everything Mellow documents as an output or a general-purpose extension pin.
// FEED/RETURN are PA2/PA3 — the schematic calls those nets TEMP1/HEAT1, but the
// product uses them as signalling outputs and stock firmware drives them.
const LogicalPin ASSIGNABLE_OUTPUTS[] = {
    LP_FEED, LP_RETURN,
    LP_EXT_PA4, LP_EXT_PA5, LP_EXT_PB10, LP_EXT_PB11,
    LP_FIL_MOTION, LP_FIL_SWITCH,
};
const uint8_t ASSIGNABLE_OUTPUT_COUNT =
    sizeof(ASSIGNABLE_OUTPUTS) / sizeof(ASSIGNABLE_OUTPUTS[0]);

// Older names kept working so existing notes and commands do not break.
struct Alias { const char* from; LogicalPin to; };
static const Alias ALIASES[] = {
    {"DUANLIAO", LP_FIL_SWITCH}, {"DULIAO", LP_FIL_MOTION},
    {"IO1", LP_EXT_PA4}, {"IO2", LP_EXT_PA5},
    {"IO3", LP_EXT_PB11}, {"IO4", LP_EXT_PB10},
    {"PA2", LP_FEED},    {"PA3", LP_RETURN},
    {"PB14", LP_FIL_MOTION}, {"PB15", LP_FIL_SWITCH},
    {"TEMP1", LP_FEED},  {"HEAT1", LP_RETURN},
};
static const uint8_t ALIAS_COUNT = sizeof(ALIASES) / sizeof(ALIASES[0]);

static bool streq_ci(const char* a, const char* b) {
    while (*a && *b) {
        char ca = *a, cb = *b;
        if (ca >= 'a' && ca <= 'z') ca -= 32;
        if (cb >= 'a' && cb <= 'z') cb -= 32;
        if (ca != cb) return false;
        ++a; ++b;
    }
    return *a == 0 && *b == 0;
}

LogicalPin pin_by_name(const char* name) {
    if (!name) return LP_COUNT;
    for (uint8_t i = 0; i < LP_COUNT; ++i)
        if (streq_ci(name, BOARD_PINS[i].name)) return (LogicalPin)i;
    for (uint8_t i = 0; i < ALIAS_COUNT; ++i)
        if (streq_ci(name, ALIASES[i].from)) return ALIASES[i].to;
    return LP_COUNT;
}
