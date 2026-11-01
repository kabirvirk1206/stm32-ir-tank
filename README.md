# STM32 IR-Controlled Tank

An Elegoo Conqueror tank with an STM32 Nucleo-F401RE added as a co-processor. The Nucleo decodes infrared commands from a Flipper Zero, fires a laser, and sends drive commands over UART to the tank's Arduino Uno, which keeps driving the tracks. If the commands stop, the Uno stops the motors by itself.

<!-- photo:start -->
![Tank with the Nucleo, IR receiver and laser added, Flipper Zero beside it](docs/img/tank-after.jpg)
<!-- photo:end -->

<!-- results:start -->
## Results

| Metric | Result | How it was measured |
|---|---|---|
| Button-to-motion latency | 108 ms | average of 20 trials, Flipper button press to the tracks moving |
| IR commands decoded | 46 of 50 | 50 button presses on the Flipper |
| Failsafe stop | 523 ms | time from signal loss to the motors stopped |
<!-- results:end -->

## How it works

```
Flipper Zero --NEC IR--> VS1838B --> STM32 TIM2 input capture (PA0) --> NEC decoder (ISR)
                                                                           |
                                                       queue --> main loop: keymap, laser (PA8)
                                                                           |
                                             USART1 9600, Elegoo JSON {"N":3,"D1":3,"D2":150}
                                                                           v
                                         Arduino Uno (stock Elegoo firmware + 3 edits) --> TB6612 --> tracks
```

- **IR decode** (`stm32/Core/Src/ir_nec.c`). TIM2 runs at a 1 µs tick and captures both edges of the VS1838B output. The capture interrupt measures how long the line sat at its old level and feeds that into a 4-state NEC decoder: leader space, bit mark, bit space. It accepts ±25 % on every timing, checks the command against its inverse, and handles repeat frames. Decoded frames go into a small queue, so the main loop's blocking UART sends can't drop IR edges.
- **Keymap and timing** (`stm32/Core/Src/app.c`). Flipper remote at NEC address 0x10, so the kit's own remote (address 0x00) can't interfere. While a button is held, the drive command is resent every 100 ms, which gives 5 sends inside the Uno's 500 ms failsafe window. If no frame or repeat arrives for 200 ms, the button counts as released and one stop is sent. FIRE toggles the laser on PA8. The blue user button drives forward, which made it possible to test the link without IR.
- **Link** (`stm32/Core/Src/tank_link.c`). Drive commands use Elegoo's own JSON format, so the stock Uno parser reads them unchanged: `{"N":3,"D1":dir,"D2":speed}` to drive and `{"N":4,"D1":0,"D2":0}` to stop. The protocol is in [docs/protocol.md](docs/protocol.md).
- **Uno side.** Elegoo's firmware is committed untouched first, then three small edits, all marked `// KV:` (full diff in [`arduino/conqueror_changes.patch`](arduino/conqueror_changes.patch)):
  - **Serial failsafe:** in the serial drive modes, the motors stop if no valid JSON frame arrives for 500 ms. The board that drives the motors owns the stop, so it still works if the STM32 resets or a wire falls out.
  - **Follow-mode fix:** `pulseIn` gets a 30 ms timeout instead of the 1 s default. 0 cm now counts as "no echo", where before it fell inside follow mode's "hand in front" range.
  - **Follow search:** the follow search restarts after 4.5 s instead of sitting still.
- Most of the latency is protocol time: a full NEC frame is about 68 ms, and the ~24-byte JSON line takes about 25 ms at 9600 baud.

## Hardware

- Elegoo Conqueror kit (Arduino Uno, TB6612 motor shield, motors, battery pack)
- Nucleo-F401RE
- Flipper Zero
- VS1838B infrared receiver
- KY-008 laser
- 1 kΩ and 2 kΩ resistors
- breadboard, jumper wires

### Wiring

| From | To | Purpose |
|---|---|---|
| Nucleo PA9 (D8) | Uno D0 (RX) | drive commands, 9600 baud |
| Uno D1 (TX) | 1 kΩ to Nucleo PA10 (D2), then 2 kΩ to GND | divides 5 V down to 3.3 V |
| Nucleo GND | Uno GND | common ground |
| IR receiver OUT | Nucleo PA0 (A0) | infrared signal |
| IR receiver VCC / GND | Nucleo 3V3 / GND | power |
| Laser S | Nucleo PA8 (D7) | laser on and off |
| Laser − | Nucleo GND | ground |

Unplug the PA9 → D0 wire before uploading to the Uno, because uploads use the same pin.

### STM32CubeMX settings

| Peripheral | Settings |
|---|---|
| TIM2 (infrared, PA0) | channel 1 input capture, prescaler 83, period 4294967295, both edges, filter 4, interrupt on, PA0 pull-up, label `IR_IN` |
| USART1 (to Uno) | 9600 baud, PA9 / PA10 |
| USART2 (to PC) | 115200 baud |
| PA8 | output, label `LASER` |

### Flipper Zero remote

Protocol NEC, address 0x10 (set up in the Flipper's Infrared app).

| Button | Command | Action |
|---|---|---|
| FWD | 0x01 | forward |
| BACK | 0x02 | backward |
| LEFT | 0x03 | spin left |
| RIGHT | 0x04 | spin right |
| STOP | 0x05 | stop |
| FIRE | 0x06 | laser on or off |

## Build and run

**STM32.**
1. Create a Nucleo-F401RE project in STM32CubeIDE and apply the CubeMX settings above.
2. Add the files in `stm32/Core/Inc` and `stm32/Core/Src` to the project's `Core/`.
3. In `main.c`, call `app_init()` before the `while (1)` loop and `app_loop()` inside it.
4. Build and flash over the ST-LINK. Debug prints come out on USART2 at 115200 baud (PuTTY): a boot message, then one line per decoded frame.

**Uno.** Open `arduino/ConquerorCar_TB6612_20220323/` in the Arduino IDE and upload it with the PA9 wire unplugged.

## Verification

1. Link test with no IR: hold the blue button and the tank drives forward.
2. Failsafe: drive forward, then pull the STM32's TX wire. The motors stop.
3. IR: each press prints its decode number and command on USART2, which is how the 50-press decode test was counted.
4. Full chain: Flipper → tank, laser on FIRE.

## Photos

### Before

![The stock Conqueror tank](docs/img/tank-before.jpg)

### After

![With the Nucleo, IR receiver, laser and wiring added](docs/img/tank-after.jpg)

## Credits

Uno firmware: Elegoo's Conqueror tank code (`ConquerorCar_TB6612_20220323`), with my changes marked `// KV:`.

## Repo layout

```
stm32/Core/   ir_nec (NEC decoder), tank_link (Elegoo JSON over USART1), app (keymap, timing, laser)
arduino/      Elegoo's firmware with the // KV: edits + conqueror_changes.patch (diff vs stock)
docs/         protocol, photos
```
