#include "geometry.h"

// Filament advanced per motor revolution = circumference / gear reduction.
#define MM_PER_MOTOR_REV  (HOBB_CIRCUM_MM / GEAR_RATIO)   // 7.6433 mm

float geom_steps_per_mm(uint16_t microsteps) {
    return ((float)microsteps * FULL_STEPS_PER_REV * GEAR_RATIO) / HOBB_CIRCUM_MM;
}

int32_t geom_vactual(float speed_mm_s, uint16_t microsteps) {
    if (speed_mm_s <= 0.0f) return 0;
    float steps_per_s = speed_mm_s * geom_steps_per_mm(microsteps);
    float v = steps_per_s / TMC_VACTUAL_HZ_PER_LSB;

    // VACTUAL is 24-bit signed. Saturate rather than wrap: a wrapped value
    // would reverse the motor.
    const float VMAX = 8388607.0f;
    if (v > VMAX) v = VMAX;
    return (int32_t)(v + 0.5f);
}

uint32_t geom_mm_to_steps(float mm, uint16_t microsteps) {
    if (mm <= 0.0f) return 0;
    return (uint32_t)(mm * geom_steps_per_mm(microsteps) + 0.5f);
}

float geom_mm_s_to_rpm(float speed_mm_s) {
    return speed_mm_s * 60.0f / MM_PER_MOTOR_REV;
}

float geom_rpm_to_mm_s(float rpm) {
    return rpm * MM_PER_MOTOR_REV / 60.0f;
}
