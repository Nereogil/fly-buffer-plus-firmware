// Sole owner of the TMC2225. Nothing else touches the driver.
#pragma once
#include <stdint.h>
#include "config.h"

enum MotorDir : uint8_t { MOTOR_STOP, MOTOR_FEED, MOTOR_RETRACT };

void motor_init(const BufferConfig& cfg);

// Re-apply speed / current / microsteps after a config change.
void motor_apply(const BufferConfig& cfg);

// Drive at the configured speed, or at an override (0 = use cfg.speed).
void motor_set(MotorDir dir, const BufferConfig& cfg, float speed_override = 0.0f);

MotorDir motor_dir();

// Call every loop. Accumulates fed distance and performs the boost
// transition (higher current + StealthChop) once boost_after_mm is passed,
// in whichever direction is running. Returns true on the tick where boost
// engaged, so the caller can emit an event.
bool motor_tick(const BufferConfig& cfg);

bool  motor_boosted();
float motor_travel_mm();     // distance since the last direction change/stop
void  motor_reset_travel();
