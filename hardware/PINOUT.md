# FLY Buffer PLUS — authoritative pinout

Read directly from the official schematic (`Fly_buffer-puls原理图.pdf`, sheet "缓冲器v2.SchDoc",
dated 5/10/2025). **MCU is `APM32F072C8` (Geehy), not a genuine ST STM32F072.**

| MCU | Net (schematic) | buffer.h calls it | Connector / notes |
|---|---|---|---|
| PA0  | ADC_VIN    | *(unused)* | supply voltage sense, 82K/10K divider |
| PA1  | ADC_TEMP   | *(unused)* | NTC100K via 4.7K |
| PA2  | **TEMP1**  | `EXTENSION_PIN1` | JP5 temp connector — firmware misuses as "inform" out |
| PA3  | **HEAT1**  | `EXTENSION_PIN2` | heater out — firmware misuses as "inform" out |
| PA4  | **IO1**    | `EXTENSION_PIN6` / `MDM_DPIN` | JP7 expansion |
| PA5  | **IO2**    | `EXTENSION_PIN5` / `PULSE1_PIN` | JP7 expansion |
| PA6  | EN         | `EN_PIN` | TMC enable (active low) |
| PA7  | DIR        | `DIR_PIN` (1st def) | TMC direction |
| PA8  | STATE_LED  | `START_LED` | blue LED |
| PA9  | D_TX       | *(unused)* | debug UART TX, test point |
| PA10 | D_RX       | *(unused)* | debug UART RX, test point |
| PA11 | USB_N      | — | USB-C |
| PA12 | USB_P      | — | USB-C |
| PA13 | SWDIO      | — | SWD |
| PA14 | SWCLK      | — | SWD |
| PA15 | ERR_LED    | `ERR_LED` | red LED |
| PB0  | **DIAG**   | *(unused)* | TMC2225 DIAG / StallGuard |
| PB1  | UATR       | `UART` | TMC single-wire UART |
| PB2  | HALL1      | `HALL1` | buffer arm pos3 |
| PB3  | HALL2      | `HALL2` | buffer arm pos2 |
| PB4  | HALL3      | `HALL3` | buffer arm pos1 |
| PB5  | **ENDSTOP1** | `FRONT_SIGNAL_PIN` | JP3 |
| PB6  | **ENDSTOP2** | `BACK_SIGNAL_PIN` | JP4 |
| PB7  | ENDSTOP3   | `ENDSTOP_3` | JP6 — filament entrance switch |
| PB8  | **ENDCODE1** | *(unused)* | JP8 encoder A |
| PB9  | **ENDCODE2** | *(unused)* | JP9 encoder B |
| PB10 | **IO4**    | `EXTENSION_PIN4` / `PULSE2_PIN` | JP7 expansion |
| PB11 | **IO3**    | `EXTENSION_PIN3` / `DIR_PIN` (2nd def) | JP7 expansion |
| PB12 | KEY2       | `KEY2` | feed button |
| PB13 | KEY1       | `KEY1` | retract button |
| PB14 | **DULIAO** (堵料, jam) | `EXTENSION_PIN7` | **see bug below** |
| PB15 | DUANLIAO (断料, runout) | `DUANLIAO` + `DULIAO` | JP7 |
| PC13 | STEP       | `STEP_PIN` | TMC step |

## Bugs in Fly's buffer.h, confirmed against hardware

1. **`DULIAO` is defined as PB15, but the hardware net is PB14.**
   `#define DUANLIAO PB15` and `#define DULIAO PB15` — both the same pin. On the board,
   runout (DUANLIAO) is PB15 and jam (DULIAO) is PB14. The firmware therefore drives jam
   and runout onto one pin and never uses the dedicated jam output at all.

2. **`DIR_PIN` defined twice** — line 44 `PA7` (motor direction), line 63 `EXTENSION_PIN3`
   (PB11/IO3). The second wins, so PA7 is never configured as an output. Benign only
   because the motor is driven by TMC `VACTUAL`, which ignores STEP/DIR.

3. The "EXTENSION_PIN" names are misleading: PA2/PA3 are the TEMP1/HEAT1 nets, not generic
   expansion. The real expansion header (JP7) is IO1-IO4 = PA4/PA5/PB11/PB10.

## Hardware capabilities the firmware never uses

ADC_VIN (PA0), ADC_TEMP (PA1), TEMP1 (PA2), HEAT1 (PA3), DIAG/StallGuard (PB0),
ENDCODE1/2 (PB8/PB9 — quadrature encoder), ENDSTOP1/2 (PB5/PB6, used only as
"front/back signal"), debug UART (PA9/PA10).


---

## Official connector names (Mellow product diagram)

The firmware and the config UI use THESE names, so what the console prints
matches the board and the published diagram.

| Connector | Pins | Firmware name |
|---|---|---|
| Main | 12-24V, GND, PB15, PB14 | `FIL-SWITCH` (PB15), `FIL-MOTION` (PB14) |
| Extension interface | 5V, GND, PA4, PA5, PB10, PB11 | `PA4` `PA5` `PB10` `PB11` |
| Extension interface | GND, PA2, PA3 | `FEED` (PA2, 进料), `RETURN` (PA3, 退料) |
| ENDSTOP-2 | GND, PB6 | `ENDSTOP-2` |
| ENDSTOP-3 | GND, PB7 | `ENDSTOP-3` |
| ENCODE-2 | GND, 5V, PB9 | `ENCODE-2` |
| Drive | EN PA6, DIR PA7, STEP PC13, DIAG PB0, UART PB1 | same |
| Buttons | PB12, PB13 | `KEY2` (PB12), `KEY1` (PB13) |

Old schematic names remain accepted as aliases: `DUANLIAO`->`FIL-SWITCH`,
`DULIAO`->`FIL-MOTION`, `IO1`->`PA4`, `IO2`->`PA5`, `IO3`->`PB11`, `IO4`->`PB10`,
`TEMP1`->`FEED`, `HEAT1`->`RETURN`.

### Two discrepancies between the diagram and the schematic

1. **PB5 is labelled `ENDSTOP-3` on the product diagram**, the same as PB7.
   The schematic net is `ENDSTOP1`, and PB5/PB6/PB7 run in order as
   ENDSTOP1/2/3. Treated as a diagram typo; the firmware calls PB5
   `ENDSTOP-1`.

2. **PA2/PA3 are `TEMP1`/`HEAT1` on the schematic but Feed/Return on the
   product diagram.** The product uses them as signalling outputs and stock
   firmware drives them that way (v1.1's `EXTENSION_PIN1/2` "inform" pins), so
   they ARE assignable outputs. An earlier revision of this document wrongly
   excluded them on the grounds that PA2 sits behind a 4.7K NTC pull-up and PA3
   behind 100R series resistors — true, but they are still fine as signals.

Assignable outputs are therefore: `FEED`, `RETURN`, `PA4`, `PA5`, `PB10`,
`PB11`, `FIL-MOTION`, `FIL-SWITCH` — eight, up from six.
