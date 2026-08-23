// Serial console: line parsing and command dispatch.
// Host-compilable: output goes through a function pointer, so tests can
// capture it and no Arduino Serial is required.
#pragma once
#include <stdint.h>
#include "config.h"
#include "board_pins.h"

typedef void (*PrintFn)(const char* s);
typedef void (*PinWriteFn)(LogicalPin, bool);
typedef bool (*BootFn)();

struct ConsoleCtx {
    BufferConfig* cfg;
    PrintFn       out;
    bool          dirty;        // set by any change not yet saved
    bool          save_requested;
    bool          apply_requested;   // motor params changed, re-apply to TMC
    PinWriteFn    pin_write;         // for iotest; may be null on host
    BootFn        enter_bootloader; // reboot into FlyBoot; null on host
};

// Execute one complete command line. Safe to call with empty/whitespace input.
void console_exec(const char* line, ConsoleCtx& ctx);

// Feed one received character; calls console_exec when a line terminates.
// Handles CR, LF and CRLF. Over-long lines are truncated, not overflowed.
void console_rx(char c, ConsoleCtx& ctx);

#define CONSOLE_LINE_MAX 96
