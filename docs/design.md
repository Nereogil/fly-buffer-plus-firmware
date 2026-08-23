# FLY Buffer PLUS — custom firmware design

**Date:** 2026-08-22
**Status:** approved design, pending implementation plan
**Target hardware:** FLY LLL Buffer PLUS, `APM32F072C8` (Geehy), TMC2225, 128 KB flash

## 1. Context

The stock firmware line splits into two generations:

| Version | Source | Notes |
|---|---|---|
| v1.1.5 | **public**, GPL-3.0, tag `buffer_v1.1.5` (`d388401b`) | not on the default branch |
| v2.0.0 | none | = v1.1.5 + FlyBoot/Katapult bootloader, no feature changes |
| v2.0.1 | none | adds mm/s speed, `accel`, boost current, `bmg_motor_steps_per_mm` |

Because v2.0.0 is feature-equivalent to v1.1.5, the only code without public source is the
small v2.0.0 → v2.0.1 delta, which has been reverse-engineered from the binary (§6).

**Base revision: the `buffer_v1.1.5` tag, not the default branch.** The tag is a separate
line of development and already contains `I_CURRENT`, `out`/`DUANLIAO_OUT_STATE`, `version`
and a `buffer_para` config struct. The default branch has none of these.

## 2. Goals

1. Staged boost (current + chopper mode) on **both** feed and retract — v2 does feed only.
2. Double-tap full retract, with configurable speed and distance-based clearance.
3. Runtime motor current control, including boost factor.
4. mm/s speed semantics with acceleration, derived from real drive geometry.
5. A configurable event → output I/O mapping layer.
6. Fix the three hardware/firmware defects found in §4.

### Non-goals

- Klipper MCU integration. A clean-sheet serial command set was chosen instead; the two
  pull in opposite directions. Revisit separately if wanted.
- Compatibility with Mellow's web **config** tool. The web **flash** tool is unaffected —
  it speaks Katapult to the bootloader, not to the application.
- Use of TEMP1, HEAT1, ADC_VIN, ADC_TEMP, StallGuard or the quadrature encoder. Documented
  in `hardware/PINOUT.md`, deliberately out of scope for this iteration.

## 3. Pin authority

`hardware/PINOUT.md` is the single source of truth, read from the official schematic
(`缓冲器v2.SchDoc`, 2025-05-10). `lib/board/board_pins.h` is generated to match it, and
uses **schematic net names** (`IO1`, `DULIAO`, `ENDSTOP1`) rather than the firmware's
misleading `EXTENSION_PIN*` labels.

## 4. Defects fixed

1. **`DULIAO` on the wrong pin.** `buffer.h` defines `DUANLIAO` and `DULIAO` both as `PB15`.
   Hardware has runout on `PB15` and jam on `PB14`. Stock firmware therefore drives both
   signals onto one pin and never uses the dedicated jam output. Fixed by construction in
   `board_pins.h`; jam and runout become independent signals.
2. **`DIR_PIN` defined twice** — `PA7` (motor) then `EXTENSION_PIN3`/`PB11`. The second wins,
   so `PA7` is never configured as an output. Benign today only because the motor is driven
   by TMC `VACTUAL`, which ignores STEP/DIR. Fixed.
3. **No factory reset.** v2.0.1 has no such command, which is why a bad `speed` value
   survived a reflash and the web tool's "reset to default". Added as `defaults`.

## 5. Architecture

```
src/main.cpp            setup() / loop() only

lib/board/board_pins.h  schematic-accurate pin names, single source of truth
lib/config/config.*     parameter struct, validation, versioned EEPROM load/save
lib/console/console.*   line parser + command table { name, handler, range, help }
lib/motor/motor.*       sole owner of the TMC2225: current, chopper, VACTUAL,
                        fed-distance counter, boost transition
lib/iomap/iomap.*       event -> output mapping table
lib/buffer/buffer.*     state machine: halls, buttons, timeouts. Emits events;
                        never writes an output pin directly
```

Target ~6 files of 100–250 lines, replacing one file of 1187. The invariant that makes the
I/O layer possible: **`buffer` emits events, `iomap` decides which pin moves.**

## 6. Motor and boost

### Geometry

Derived from quantities, not a baked-in expression. Constants taken from v2.0.1's literal
pool and verified to reproduce its reported `418.67` at 16 microsteps:

```c
steps_per_mm = microsteps * 200 * GEAR_RATIO / HOBB_CIRCUM;   // 3.0, 22.93 mm (= pi * 7.3)
steps_per_s  = speed_mm_s * steps_per_mm;
VACTUAL      = steps_per_s / 0.7153;                          // fCLK / 2^24 at 12 MHz
```

`microsteps` is configurable, default **16** (v2.0.1 parity; v1.1 used 64, smoother but
different). All user-facing speeds are **mm/s**; no r/min anywhere.

### Boost

Reverse-engineered from v2.0.1 (`0x08008B70` / `0x08008B94`, trigger at `0x08008E00`):

```c
if (!boosted && fed_mm > boost_after_mm) {
    tmc.rms_current(current_mA * boost_factor);
    tmc.en_spreadCycle(false);              // -> StealthChop
    boosted = true;  emit(BOOST_ACTIVE);
}
// on stop or direction change: fed_mm = 0; restore current; en_spreadCycle(true)
```

Defaults `boost_after_mm = 100`, `boost_factor = 1.2` reproduce v2.0.1 exactly: its
threshold constant is 41,866 steps, and 41866 / 418.67 = 100.0 mm; current 500 → 600 mA.
`boost 0` disables. **Applied to retract as well as feed** (v2 does feed only).

Note: v2's transition is a *current and chopper-mode* change, not a speed change. The
apparent "speed change after ~3 s" is 100 mm at the 30 mm/s default, and the audible
difference is SpreadCycle → StealthChop.

## 7. I/O event model

**Events:** `FILAMENT_INSERTED`, `FILAMENT_REMOVED`, `RUNOUT`, `JAM`, `BUFFER_EMPTY`,
`BUFFER_MID`, `BUFFER_FULL`, `FEEDING`, `RETRACTING`, `BOOST_ACTIVE`, `FULL_RETRACT_DONE`,
`FULL_LOAD_DONE`, `ERROR`, `KEY1_TAP`, `KEY2_TAP`.

**Assignable outputs:** `IO1` (PA4), `IO2` (PA5), `IO3` (PB11), `IO4` (PB10),
`DULIAO` (PB14), `DUANLIAO` (PB15). TEMP1/HEAT1 excluded — PA2 sits behind a 4.7 K pull-up
in an NTC divider and PA3 behind 100 R series resistors; usable but not clean GPIO.

```c
struct IoMapEntry {
    uint8_t  event;
    uint8_t  pin;
    uint8_t  mode;        // LEVEL (follows state) | PULSE
    uint8_t  active_low;
    uint16_t pulse_ms;
};
```

Eight slots, persisted. Default map reproduces stock behaviour plus the §4.1 fix:

```
RUNOUT -> DUANLIAO LEVEL
JAM    -> DULIAO   LEVEL      # PB14, a signal stock firmware cannot produce
```

## 8. Command set

Fly's terse convention retained: bare name queries, name + value sets.

```
help  info  version  save  defaults  clear
speed [mm/s]      accel [mm/s^2]   current [mA]      boost [factor]
boostafter [mm]   arspeed [mm/s]   microsteps [n]    timeout [ms]
steps [n]         encoder [mm]     scale [n]
iolist  ioset <slot> <event> <pin> <mode> <pol> [ms]  ioclear <slot>  iotest <pin> <0|1>
```

Defaults and accepted ranges. Every setter validates and rejects out-of-range values with a
message; stock firmware accepts any positive `speed`, which is the direct cause of the
original 100 mm/s fault:

| Command | Default | Range | Note |
|---|---|---|---|
| `speed` | 30 mm/s | 1–200 | v2.0.1 default; **stock has no upper bound** |
| `accel` | 500 mm/s² | 1–10000 | |
| `current` | 500 mA | 100–3000 | matches v2.0.1's enforced range |
| `boost` | 1.2 | 0, or 1.0–2.0 | `0` disables boost entirely |
| `boostafter` | 100 mm | 1–1000 | v2.0.1 equivalent is 41,866 steps |
| `microsteps` | 16 | 16/32/64/128/256 | |
| `timeout` | 60000 ms | 1000–300000 | feed/jam timeout |
| `steps` | 916 | 1–51200 | mainboard pulses per mm — must match the printer |
| `encoder` | 1.73 mm | 0.01–100 | |
| `scale` | 2.0 | 0.1–20 | `allow_error = encoder × scale` |

**Persistence differs deliberately from stock.** Fly writes EEPROM on every set, causing
flash wear during tuning. Here sets apply live in RAM; `save` persists; `info` shows an
`[unsaved]` marker.

`iotest` exists so wiring to the printer can be verified before mapping an event to it.

## 9. Buttons and state machine

Blocking `while (key_held)` loops are removed in favour of a non-blocking motion state
polled from the main loop. Consequence: the loop always turns, so the TIM6 stall detector
(which force-resets the MCU if `g_run_cnt` stops advancing over 5 s) is satisfied naturally
and no feature needs to pump it manually.

| Input | Stock | This firmware |
|---|---|---|
| Hold ≥500 ms | jog while held (blocking) | jog while held (non-blocking) |
| Single tap | toggles a hardcoded pin, clears `is_error` | emits `KEY1_TAP`/`KEY2_TAP` |
| Double-tap KEY1 | sets `is_error` | **full retract** |
| Double-tap KEY2 | sets `is_error` | **full load** |

**Full retract:** run BACK at `arspeed` until `ENDSTOP3` reads clear, then a further
`retract_clear_mm` (default 50 mm, distance-based so it is speed-independent). Aborts on any
button press or after `auto_timeout_ms`. Emits `FULL_RETRACT_DONE`.

**Full load:** the mirror. Run FORWARD at `arspeed` until `ENDSTOP3` reads present, then a
further `load_lead_mm` (default 50 mm) to seat filament in the drive gears. Same abort and
timeout rules. Emits `FULL_LOAD_DONE`. Auto-feed resumes normally afterwards; full load does
not drive filament to the printer, only into the buffer.

Parameter defaults and ranges for these two operations:

| Parameter | Default | Range | Notes |
|---|---|---|---|
| `arspeed` | 30 mm/s | 1–200 mm/s | speed for both full retract and full load |
| `retract_clear_mm` | 50 mm | 0–500 mm | extra travel after the switch clears |
| `load_lead_mm` | 50 mm | 0–500 mm | extra travel after the switch reads present |
| `auto_timeout_ms` | 60000 | 1000–300000 | safety stop for both operations |

**`is_error` no longer set by manual moves.** Stock sets it after every hold-to-retract,
silently disabling auto-feed until a tap clears it.

## 10. Persistence

Single versioned struct with a magic number and CRC. A version or CRC mismatch loads
factory defaults rather than interpreting stale bytes — the stock firmware's per-field
sentinel checks (`if (steps > 51200 || timeout == 0)`) cannot detect a layout change.

## 11. Build and flash

Two PlatformIO environments:

| Env | Link address | Flash route |
|---|---|---|
| `katapult` (default) | `0x08002000` | web flash tool or `flashtool.py`; **bootloader preserved** |
| `dfu` | `0x08000000` | DFU recovery only |

`board_build.flash_offset = 0x2000` sets both `VECT_TAB_OFFSET` and `LD_FLASH_OFFSET`.
`board_upload.maximum_size = 131072` — the stock board file's 65536 is wrong; the bootloader
reports the MCU as `stm32f072xb` and the current stock image is 70,636 bytes.

**Every build must have its link address verified from the produced image** (string-pointer
resolution), not inferred from build flags.

Revert path: flash `firmware/FLY-LLL-PLUS-V2.0.1.bin` via the web tool. Fallback:
`FLY-LLL-PLUS-V2.0.1-mergedBL.bin` at `0x08000000` over DFU.

## 12. Testing

Hardware-in-the-loop; there is no emulator.

1. **Bench, no filament** — every command parses, ranges enforced, `save`/`defaults`
   round-trip, `iotest` drives each of the six pins.
2. **Bench, filament, printer idle** — hold jog both directions; double-tap full retract
   and full load, each including button-abort and timeout; auto-feed via the halls; runout
   and jam signals on their now-separate pins.
3. **Boost** — confirm the transition at 100 mm by audible chopper change, and that it
   resets on stop and occurs in both directions.
4. **Integration** — `FILAMENT_INSERTED → IO1 PULSE` triggers the Klipper load macro.
5. **Only then** a real print.

Regression baseline: `captures/faulty-AFTER-defaults-208532565346.txt`.

## 13. Risks

- **Unverified hardware behaviour.** The design is grounded in the schematic and
  disassembly, but nothing is proven on the board until flashed. Every step must be
  reversible; keep DFU access available.
- **APM32, not STM32.** `U1` is a Geehy `APM32F072C8`. Register-compatible in the main, but
  differences in flash timing, USB or clock behaviour are possible. The stock Arduino
  STM32F072 target is known to work on it, since that is what Fly ships.
- **Part marking vs capacity.** The schematic says `C8` (64 KB) but the bootloader reports
  `stm32f072xb` and a 70,636-byte image runs. Treated as 128 KB on that evidence; if a build
  misbehaves near the 64 KB boundary, revisit this first.
- **Scope.** The I/O layer is the largest new subsystem and the least constrained by
  precedent. If it grows, split it into its own iteration.
