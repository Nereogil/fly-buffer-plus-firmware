// Configuration store: parameter table, validation, versioned persistence.
// Host-compilable (no Arduino headers) so it can be unit tested natively.
#pragma once
#include <stdint.h>
#include <stddef.h>

#define CFG_MAGIC    0x464C5942u   // "FLYB"
#define CFG_VERSION  4

// --- I/O mapping ---------------------------------------------------------
// Kept in config.h (rather than iomap.h) so the whole thing persists as one
// versioned blob and there is no circular include.

enum BufEvent : uint8_t {
    EV_FILAMENT_INSERTED, EV_FILAMENT_REMOVED, EV_RUNOUT, EV_JAM,
    EV_BUFFER_EMPTY, EV_BUFFER_MID, EV_BUFFER_FULL,
    EV_FEEDING, EV_RETRACTING, EV_BOOST_ACTIVE,
    EV_FULL_RETRACT_DONE, EV_FULL_LOAD_DONE,
    EV_ERROR, EV_KEY1_TAP, EV_KEY2_TAP,
    EV_COUNT
};

enum IoMode : uint8_t { IO_LEVEL, IO_PULSE };

#define IOMAP_SLOTS 8
#define IOMAP_UNUSED 0xFF

struct IoMapEntry {
    uint8_t  event;       // BufEvent, or IOMAP_UNUSED for a free slot
    uint8_t  pin;         // LogicalPin
    uint8_t  mode;        // IoMode
    uint8_t  active_low;
    uint16_t pulse_ms;
};

const char* event_name(uint8_t e);
uint8_t     event_by_name(const char* n);   // EV_COUNT if unknown

struct BufferConfig {
    // --- motion ---
    float    speed_mm_s;         // feed/retract speed
    float    accel_mm_s2;        // acceleration
    uint16_t current_ma;         // TMC run current
    float    boost_factor;       // 0 = boost off, else CURRENT multiplier
    float    speed_boost;        // SPEED multiplier while boosted
    float    boost_after_mm;     // distance before boost engages
    uint16_t microsteps;         // 16/32/64/128/256
    uint16_t dir_invert;         // 1 = swap feed/retract direction

    // --- auto retract / load ---
    float    arspeed_mm_s;       // speed for full retract and full load
    float    retract_clear_mm;   // extra travel after switch clears
    float    load_lead_mm;       // extra travel after switch reads present
    uint32_t auto_timeout_ms;    // safety stop for both

    // --- buffer behaviour ---
    uint32_t timeout_ms;         // continuous-feed jam timeout
    uint32_t signal_steps;       // mainboard pulses per mm
    float    encoder_mm;         // encoder length
    float    allow_error_scale;  // allow_error = encoder_mm * this

    // --- I/O map ---
    IoMapEntry iomap[IOMAP_SLOTS];
};

enum ParamType : uint8_t { P_F32, P_U16, P_U32 };

struct ParamDef {
    const char* name;
    ParamType   type;
    uint16_t    offset;     // byte offset into BufferConfig
    float       min, max, def;
    const char* unit;
};

extern const ParamDef PARAMS[];
extern const uint8_t  PARAM_COUNT;

// Populate cfg with factory defaults (the PARAMS table's def column).
void cfg_defaults(BufferConfig& cfg);

// Look up a parameter by name. Returns nullptr if unknown.
const ParamDef* cfg_find(const char* name);

// Range-check a value for a parameter. microsteps additionally must be one
// of 16/32/64/128/256.
bool cfg_validate(const ParamDef& p, float value);

// Read/write a parameter through the table (handles the type conversion).
float cfg_get(const BufferConfig& cfg, const ParamDef& p);
void  cfg_set(BufferConfig& cfg, const ParamDef& p, float value);

// --- persistence -------------------------------------------------------
// Blob layout: magic | version | payload | crc16-ccitt(magic..payload)
size_t cfg_blob_size();

// Serialize cfg into out (must be >= cfg_blob_size()).
void cfg_serialize(const BufferConfig& cfg, uint8_t* out);

// Deserialize. Returns true on success. On magic/version/CRC mismatch,
// fills cfg with factory defaults and returns false — never leaves the
// caller holding reinterpreted stale bytes.
bool cfg_deserialize(const uint8_t* in, size_t len, BufferConfig& cfg);

uint16_t crc16_ccitt(const uint8_t* data, size_t len);
