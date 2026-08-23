// FLY Buffer PLUS - custom firmware entry point.
#include <Arduino.h>
#include "hal.h"
#include "config.h"
#include "console.h"
#include "buffer.h"
#include "motor.h"
#include "iomap.h"

static BufferConfig g_cfg;
static ConsoleCtx   g_ctx;
static uint8_t      g_blob[sizeof(BufferConfig) + 16];

static void out(const char* s) { hal_serial_write(s); }

extern "C" bool fly_enter_bootloader(void);

// Let the USB CDC actually transmit the acknowledgement before we reset,
// otherwise the host sees the port vanish with no reply.
static bool boot_hook() {
    hal_serial_write("");
    for (volatile uint32_t i = 0; i < 800000; ++i) { __asm__ volatile("nop"); }
    return fly_enter_bootloader();
}

static void save_config() {
    cfg_serialize(g_cfg, g_blob);
    hal_store_save(g_blob, (uint16_t)cfg_blob_size());
    g_ctx.dirty = false;
    out("saved\r\n");
}

void setup() {
    hal_init();
    hal_serial_begin();

    hal_store_load(g_blob, (uint16_t)cfg_blob_size());
    bool ok = cfg_deserialize(g_blob, cfg_blob_size(), g_cfg);

    g_ctx = ConsoleCtx{&g_cfg, out, false, false, false, hal_write, boot_hook};

    iomap_init(&g_cfg, hal_write, hal_millis);
    buffer_init(&g_cfg);

    if (!ok) out("config invalid or blank - factory defaults loaded\r\n");
    out("FLY Buffer PLUS ready. Type 'help'.\r\n");

    hal_iwdg_init();
}

void loop() {
    int c;
    while ((c = hal_serial_read()) >= 0) console_rx((char)c, g_ctx);

    if (g_ctx.save_requested) { g_ctx.save_requested = false; save_config(); }
    if (g_ctx.apply_requested) {
        g_ctx.apply_requested = false;
        buffer_on_config_changed();
    }

    buffer_tick();

    // The loop never blocks, so this is always reached; no feature has to
    // pump a stall counter the way stock firmware required.
    hal_iwdg_feed();
}
