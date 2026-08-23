// Drive geometry and TMC VACTUAL conversion. Pure maths, no hardware.
//
// Constants recovered from FLY-LLL-PLUS-V2.0.1's literal pool:
//   0x41B770A4 = 22.93  = pi * 7.3mm   BMG hobb circumference
//   0x40400000 = 3.0                   BMG gear reduction
//   0x43480000 = 200.0                 full steps per motor revolution
// At 16 microsteps these reproduce v2.0.1's reported 418.67 steps/mm exactly.
#pragma once
#include <stdint.h>

#define HOBB_CIRCUM_MM      22.93f
#define GEAR_RATIO          3.0f
#define FULL_STEPS_PER_REV  200.0f

// TMC2208/2209 internal ramp: step frequency = VACTUAL * fCLK / 2^24.
// fCLK is the 12 MHz internal oscillator, so the factor is 0.71526.
// Fly's own firmware writes this as the constant 0.715.
#define TMC_VACTUAL_HZ_PER_LSB  0.7152557f

// Microsteps -> steps per mm of filament.
float geom_steps_per_mm(uint16_t microsteps);

// mm/s -> the value to write to the TMC VACTUAL register (magnitude only;
// direction is handled by the shaft bit). Result is clamped to the 24-bit
// signed range the register accepts.
int32_t geom_vactual(float speed_mm_s, uint16_t microsteps);

// mm -> microsteps, for the boost distance counter.
uint32_t geom_mm_to_steps(float mm, uint16_t microsteps);

// Convenience for humans used to the v1.x r/min units.
float geom_mm_s_to_rpm(float speed_mm_s);
float geom_rpm_to_mm_s(float rpm);
