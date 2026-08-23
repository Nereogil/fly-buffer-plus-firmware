// Buffer state machine. Reads sensors and buttons, drives the motor,
// emits events. Never writes an output pin directly - that is iomap's job.
//
// Sensor conventions, taken verbatim from Fly's buffer.h:
//   hall (光感):      blocked = 1, clear = 0
//   filament switch:  present = 0, absent = 1
//   buttons:          pressed = 0, released = 1
#pragma once
#include <stdint.h>
#include "config.h"

enum BufferState : uint8_t {
    BS_IDLE,          // filament present, arm in the neutral band
    BS_FEED,          // auto-feeding
    BS_RETRACT,       // auto-retracting
    BS_JOG_FEED,      // button held
    BS_JOG_RETRACT,
    BS_FULL_RETRACT,  // double-tap KEY1
    BS_FULL_LOAD,     // double-tap KEY2
    BS_NO_FILAMENT,
    BS_ERROR,         // feed timeout
};

void        buffer_init(BufferConfig* cfg);
void        buffer_tick();          // call every loop, non-blocking
BufferState buffer_state();
const char* buffer_state_name();
void        buffer_clear_error();
void        buffer_on_config_changed();
