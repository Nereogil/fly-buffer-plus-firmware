#include "config.h"
#include "board_pins.h"
#include <string.h>

#define OFF(f) ((uint16_t)offsetof(BufferConfig, f))

// name          type   offset                min     max      default  unit
const ParamDef PARAMS[] = {
    {"speed",      P_F32, OFF(speed_mm_s),        1.0f,   200.0f,    30.0f, "mm/s"},
    {"accel",      P_F32, OFF(accel_mm_s2),       1.0f, 10000.0f,   500.0f, "mm/s^2"},
    {"current",    P_U16, OFF(current_ma),      100.0f,  3000.0f,   500.0f, "mA"},
    {"boost",      P_F32, OFF(boost_factor),      0.0f,     2.0f,     1.5f, "x current"},
    {"speedboost", P_F32, OFF(speed_boost),       1.0f,     3.0f,     1.5f, "x speed"},
    {"boostafter", P_F32, OFF(boost_after_mm),    1.0f,  1000.0f,   100.0f, "mm"},
    {"microsteps", P_U16, OFF(microsteps),       16.0f,   256.0f,    16.0f, ""},
    {"dirinvert",  P_U16, OFF(dir_invert),        0.0f,     1.0f,     0.0f, "0|1"},
    {"arspeed",    P_F32, OFF(arspeed_mm_s),      1.0f,   200.0f,    30.0f, "mm/s"},
    {"retractmm",  P_F32, OFF(retract_clear_mm),  0.0f,   500.0f,    50.0f, "mm"},
    {"loadmm",     P_F32, OFF(load_lead_mm),      0.0f,   500.0f,    50.0f, "mm"},
    {"autotimeout",P_U32, OFF(auto_timeout_ms),1000.0f,300000.0f, 60000.0f, "ms"},
    {"timeout",    P_U32, OFF(timeout_ms),     1000.0f,300000.0f, 60000.0f, "ms"},
    {"steps",      P_U32, OFF(signal_steps),      1.0f, 51200.0f,   916.0f, "pulses/mm"},
    {"encoder",    P_F32, OFF(encoder_mm),        0.01f,  100.0f,    1.73f, "mm"},
    {"scale",      P_F32, OFF(allow_error_scale), 0.1f,    20.0f,     2.0f, ""},
};
const uint8_t PARAM_COUNT = sizeof(PARAMS) / sizeof(PARAMS[0]);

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

const ParamDef* cfg_find(const char* name) {
    if (!name) return nullptr;
    for (uint8_t i = 0; i < PARAM_COUNT; ++i)
        if (streq_ci(name, PARAMS[i].name)) return &PARAMS[i];
    return nullptr;
}

void cfg_set(BufferConfig& cfg, const ParamDef& p, float v) {
    uint8_t* base = reinterpret_cast<uint8_t*>(&cfg) + p.offset;
    switch (p.type) {
        case P_F32: *reinterpret_cast<float*>(base)    = v; break;
        case P_U16: *reinterpret_cast<uint16_t*>(base) = (uint16_t)(v + 0.5f); break;
        case P_U32: *reinterpret_cast<uint32_t*>(base) = (uint32_t)(v + 0.5f); break;
    }
}

float cfg_get(const BufferConfig& cfg, const ParamDef& p) {
    const uint8_t* base = reinterpret_cast<const uint8_t*>(&cfg) + p.offset;
    switch (p.type) {
        case P_F32: return *reinterpret_cast<const float*>(base);
        case P_U16: return (float)*reinterpret_cast<const uint16_t*>(base);
        case P_U32: return (float)*reinterpret_cast<const uint32_t*>(base);
    }
    return 0.0f;
}

static const char* EVENT_NAMES[EV_COUNT] = {
    "FILAMENT_INSERTED", "FILAMENT_REMOVED", "RUNOUT", "JAM",
    "BUFFER_EMPTY", "BUFFER_MID", "BUFFER_FULL",
    "FEEDING", "RETRACTING", "BOOST_ACTIVE",
    "FULL_RETRACT_DONE", "FULL_LOAD_DONE",
    "ERROR", "KEY1_TAP", "KEY2_TAP",
};

const char* event_name(uint8_t e) {
    return (e < EV_COUNT) ? EVENT_NAMES[e] : "?";
}

uint8_t event_by_name(const char* n) {
    if (!n) return EV_COUNT;
    for (uint8_t i = 0; i < EV_COUNT; ++i)
        if (streq_ci(n, EVENT_NAMES[i])) return i;
    return EV_COUNT;
}

void cfg_defaults(BufferConfig& cfg) {
    memset(&cfg, 0, sizeof(cfg));
    for (uint8_t i = 0; i < PARAM_COUNT; ++i) cfg_set(cfg, PARAMS[i], PARAMS[i].def);

    for (uint8_t i = 0; i < IOMAP_SLOTS; ++i) cfg.iomap[i].event = IOMAP_UNUSED;

    // Reproduce stock signalling, but on the correct pins. Stock drives both
    // jam and runout onto PB15 because buffer.h defines DULIAO as PB15;
    // the hardware has jam on PB14.
    cfg.iomap[0] = {EV_RUNOUT, (uint8_t)LP_FIL_SWITCH, IO_LEVEL, 0, 0};
    cfg.iomap[1] = {EV_JAM,    (uint8_t)LP_FIL_MOTION, IO_LEVEL, 0, 0};
}

bool cfg_validate(const ParamDef& p, float v) {
    // boost is the one parameter with a legal hole: 0 disables it, otherwise
    // it must be a sane multiplier. 0.5x current would stall the motor.
    if (streq_ci(p.name, "boost"))
        return v == 0.0f || (v >= 1.0f && v <= 2.0f);

    if (v < p.min || v > p.max) return false;

    if (streq_ci(p.name, "microsteps")) {
        uint32_t m = (uint32_t)(v + 0.5f);
        return m == 16 || m == 32 || m == 64 || m == 128 || m == 256;
    }
    return true;
}

// --- persistence -------------------------------------------------------

uint16_t crc16_ccitt(const uint8_t* data, size_t len) {
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < len; ++i) {
        crc ^= (uint16_t)data[i] << 8;
        for (uint8_t b = 0; b < 8; ++b)
            crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021) : (uint16_t)(crc << 1);
    }
    return crc;
}

struct BlobHeader {
    uint32_t magic;
    uint16_t version;
    uint16_t payload_len;
};

size_t cfg_blob_size() {
    return sizeof(BlobHeader) + sizeof(BufferConfig) + sizeof(uint16_t);
}

void cfg_serialize(const BufferConfig& cfg, uint8_t* out) {
    BlobHeader h{CFG_MAGIC, CFG_VERSION, (uint16_t)sizeof(BufferConfig)};
    memcpy(out, &h, sizeof(h));
    memcpy(out + sizeof(h), &cfg, sizeof(cfg));
    uint16_t crc = crc16_ccitt(out, sizeof(h) + sizeof(cfg));
    memcpy(out + sizeof(h) + sizeof(cfg), &crc, sizeof(crc));
}

bool cfg_deserialize(const uint8_t* in, size_t len, BufferConfig& cfg) {
    if (len < cfg_blob_size()) { cfg_defaults(cfg); return false; }

    BlobHeader h;
    memcpy(&h, in, sizeof(h));
    if (h.magic != CFG_MAGIC ||
        h.version != CFG_VERSION ||
        h.payload_len != sizeof(BufferConfig)) { cfg_defaults(cfg); return false; }

    uint16_t stored;
    memcpy(&stored, in + sizeof(h) + sizeof(BufferConfig), sizeof(stored));
    if (stored != crc16_ccitt(in, sizeof(h) + sizeof(BufferConfig))) {
        cfg_defaults(cfg); return false;
    }

    memcpy(&cfg, in + sizeof(h), sizeof(cfg));

    // A blob can be structurally valid but hold an out-of-range value (an
    // older build with wider limits, or a corrupted-but-CRC-valid write).
    // Clamp rather than reject so one bad field cannot wipe every setting.
    for (uint8_t i = 0; i < PARAM_COUNT; ++i)
        if (!cfg_validate(PARAMS[i], cfg_get(cfg, PARAMS[i])))
            cfg_set(cfg, PARAMS[i], PARAMS[i].def);

    return true;
}
