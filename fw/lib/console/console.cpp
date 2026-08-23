#include "console.h"
#include "board_pins.h"
#include "geometry.h"
#include "iomap.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>

#define FW_VERSION "1.0.0-dev"

static void p(ConsoleCtx& c, const char* s) { if (c.out) c.out(s); }

static void pf(ConsoleCtx& c, const char* fmt, ...) {
    char buf[128];
    va_list ap; va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    p(c, buf);
}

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

// ------------------------------------------------------------- commands ---

static void cmd_help(ConsoleCtx& c) {
    p(c, "+---------------------------------------------------------+\r\n");
    p(c, "|  FLY Buffer PLUS - custom firmware                      |\r\n");
    p(c, "|  bare name = query, name + value = set                  |\r\n");
    p(c, "+---------------------------------------------------------+\r\n");
    for (uint8_t i = 0; i < PARAM_COUNT; ++i)
        pf(c, "  %-12s %s  (%g..%g, default %g)\r\n",
           PARAMS[i].name, PARAMS[i].unit,
           (double)PARAMS[i].min, (double)PARAMS[i].max, (double)PARAMS[i].def);
    p(c, "  info         show all parameters and state\r\n");
    p(c, "  save         persist to EEPROM\r\n");
    p(c, "  defaults     restore factory defaults (not saved until 'save')\r\n");
    p(c, "  pins         list pin names\r\n");
    p(c, "  version      firmware version\r\n");
    p(c, "  flyboot      reboot into the bootloader for flashing\r\n");
    p(c, "  help         this text\r\n");
}

static void cmd_info(ConsoleCtx& c) {
    for (uint8_t i = 0; i < PARAM_COUNT; ++i) {
        float v = cfg_get(*c.cfg, PARAMS[i]);
        pf(c, "%s=%g %s\r\n", PARAMS[i].name, (double)v, PARAMS[i].unit);
    }
    // derived, so a wrong unit assumption is visible rather than implied
    pf(c, "steps_per_mm=%.2f\r\n", (double)geom_steps_per_mm(c.cfg->microsteps));
    pf(c, "speed_rpm=%.1f\r\n",    (double)geom_mm_s_to_rpm(c.cfg->speed_mm_s));
    pf(c, "allow_error=%.2f mm\r\n",
       (double)(c.cfg->encoder_mm * c.cfg->allow_error_scale));
    p(c, c.dirty ? "[unsaved changes]\r\n" : "[saved]\r\n");
}

static void cmd_pins(ConsoleCtx& c) {
    p(c, "assignable outputs:\r\n");
    for (uint8_t i = 0; i < ASSIGNABLE_OUTPUT_COUNT; ++i) {
        const PinDef& d = BOARD_PINS[ASSIGNABLE_OUTPUTS[i]];
        pf(c, "  %-10s P%c%u\r\n", d.name, d.port, d.num);
    }
}

// --------------------------------------------------------------- parser ---

void console_exec(const char* line, ConsoleCtx& ctx) {
    if (!line || !ctx.cfg) return;

    char buf[CONSOLE_LINE_MAX];
    strncpy(buf, line, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = 0;

    // tokenise on whitespace
    char* argv[8] = {};
    int argc = 0;
    char* s = buf;
    while (*s && argc < 8) {
        while (*s == ' ' || *s == '\t') ++s;
        if (!*s) break;
        argv[argc++] = s;
        while (*s && *s != ' ' && *s != '\t') ++s;
        if (*s) *s++ = 0;
    }
    if (argc == 0) return;                       // blank line: no error

    const char* cmd = argv[0];

    if (streq_ci(cmd, "help"))    { cmd_help(ctx); return; }
    if (streq_ci(cmd, "info"))    { cmd_info(ctx); return; }
    if (streq_ci(cmd, "pins"))    { cmd_pins(ctx); return; }
    if (streq_ci(cmd, "version")) { pf(ctx, "version: %s\r\n", FW_VERSION); return; }

    if (streq_ci(cmd, "save")) {
        ctx.save_requested = true;
        return;                                   // the caller reports success
    }

    if (streq_ci(cmd, "defaults")) {
        cfg_defaults(*ctx.cfg);
        ctx.dirty = true;
        ctx.apply_requested = true;
        p(ctx, "factory defaults loaded (use 'save' to persist)\r\n");
        return;
    }

    if (streq_ci(cmd, "flyboot")) {
        if (ctx.dirty) p(ctx, "warning: unsaved changes will be lost\r\n");
        p(ctx, "entering bootloader\r\n");
        if (!ctx.enter_bootloader) { p(ctx, "error: not supported\r\n"); return; }
        if (!ctx.enter_bootloader())
            p(ctx, "error: FlyBoot signature not found - use BOOT+RESET\r\n");
        return;                                   // on success we never get here
    }

    if (streq_ci(cmd, "iolist")) {
        for (uint8_t i = 0; i < IOMAP_SLOTS; ++i) {
            const IoMapEntry& e = ctx.cfg->iomap[i];
            if (e.event == IOMAP_UNUSED) { pf(ctx, "%u: -\r\n", i); continue; }
            pf(ctx, "%u: %s -> %s %s %s %u\r\n", i,
               event_name(e.event),
               (e.pin < LP_COUNT) ? BOARD_PINS[e.pin].name : "?",
               e.mode == IO_PULSE ? "PULSE" : "LEVEL",
               e.active_low ? "LOW" : "HIGH",
               (unsigned)e.pulse_ms);
        }
        return;
    }

    if (streq_ci(cmd, "ioclear")) {
        if (argc < 2) { p(ctx, "usage: ioclear <slot>\r\n"); return; }
        uint8_t slot = (uint8_t)atoi(argv[1]);
        if (!iomap_clear(slot)) { p(ctx, "error: bad slot\r\n"); return; }
        ctx.dirty = true;
        pf(ctx, "slot %u cleared\r\n", slot);
        return;
    }

    if (streq_ci(cmd, "iotest")) {
        if (argc < 3) { p(ctx, "usage: iotest <pin> <0|1>\r\n"); return; }
        LogicalPin lp = pin_by_name(argv[1]);
        if (lp == LP_COUNT || !iomap_pin_allowed((uint8_t)lp)) {
            p(ctx, "error: not an assignable pin (see 'pins')\r\n"); return;
        }
        bool lvl = atoi(argv[2]) != 0;
        if (ctx.pin_write) ctx.pin_write(lp, lvl);
        pf(ctx, "%s=%d\r\n", BOARD_PINS[lp].name, lvl ? 1 : 0);
        return;
    }

    if (streq_ci(cmd, "ioset")) {
        // ioset <slot> <event> <pin> <LEVEL|PULSE> <HIGH|LOW> [pulse_ms]
        if (argc < 4) {
            p(ctx, "usage: ioset <slot> <event> <pin> [LEVEL|PULSE] [HIGH|LOW] [ms]\r\n");
            p(ctx, "events: ");
            for (uint8_t i = 0; i < EV_COUNT; ++i) pf(ctx, "%s ", event_name(i));
            p(ctx, "\r\n");
            return;
        }
        uint8_t slot = (uint8_t)atoi(argv[1]);
        uint8_t ev   = event_by_name(argv[2]);
        LogicalPin lp = pin_by_name(argv[3]);
        if (ev >= EV_COUNT)   { p(ctx, "error: unknown event\r\n"); return; }
        if (lp == LP_COUNT)   { p(ctx, "error: unknown pin\r\n"); return; }
        uint8_t  mode = IO_LEVEL;
        uint8_t  alow = 0;
        uint16_t ms   = 0;
        if (argc > 4 && streq_ci(argv[4], "PULSE")) { mode = IO_PULSE; ms = 500; }
        if (argc > 5 && streq_ci(argv[5], "LOW"))   alow = 1;
        if (argc > 6) { int v = atoi(argv[6]); if (v > 0 && v <= 60000) ms = (uint16_t)v; }
        if (!iomap_set(slot, ev, (uint8_t)lp, mode, alow, ms)) {
            p(ctx, "error: bad slot, or pin is not assignable (see 'pins')\r\n");
            return;
        }
        ctx.dirty = true;
        pf(ctx, "slot %u: %s -> %s %s\r\n", slot, event_name(ev),
           BOARD_PINS[lp].name, mode == IO_PULSE ? "PULSE" : "LEVEL");
        return;
    }

    const ParamDef* prm = cfg_find(cmd);
    if (!prm) {
        pf(ctx, "unknown command: %s (try 'help')\r\n", cmd);
        return;
    }

    if (argc == 1) {                              // query
        pf(ctx, "%s=%g %s\r\n", prm->name,
           (double)cfg_get(*ctx.cfg, *prm), prm->unit);
        return;
    }

    // set
    char* end = nullptr;
    float v = strtof(argv[1], &end);
    if (end == argv[1] || (end && *end != 0)) {
        pf(ctx, "error: '%s' is not a number\r\n", argv[1]);
        return;
    }
    if (!cfg_validate(*prm, v)) {
        pf(ctx, "error: %s out of range (%g..%g)\r\n",
           prm->name, (double)prm->min, (double)prm->max);
        return;
    }
    cfg_set(*ctx.cfg, *prm, v);
    ctx.dirty = true;
    ctx.apply_requested = true;
    pf(ctx, "%s=%g %s\r\n", prm->name, (double)cfg_get(*ctx.cfg, *prm), prm->unit);
}

void console_rx(char c, ConsoleCtx& ctx) {
    static char line[CONSOLE_LINE_MAX];
    static uint8_t len = 0;

    if (c == '\r' || c == '\n') {
        if (len > 0) { line[len] = 0; console_exec(line, ctx); len = 0; }
        return;                                   // swallow the CRLF pair
    }
    if (len < CONSOLE_LINE_MAX - 1) line[len++] = c;
}
