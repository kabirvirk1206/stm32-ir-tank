# UART protocol (STM32 -> Uno)

The STM32 speaks the Elegoo Conqueror's own JSON format, so the Uno's stock serial parser handles it with no new parsing code. The parser reads bytes until `}` and then runs the command.

| Command | Meaning |
|---|---|
| `{"N":3,"D1":dir,"D2":speed}` | drive: dir 1 = left, 2 = right, 3 = forward, 4 = backward; speed 0..255 PWM |
| `{"N":4,"D1":0,"D2":0}` | both motors to speed 0 = stop |

Example: `{"N":3,"D1":3,"D2":150}` drives forward at 150.

## Link

- STM32 PA9 (USART1 TX) -> Uno D0 (RX), 9600 baud. 3.3 V reads as high on the 5 V Uno.
- Uno D1 (TX) -> 1 kΩ -> STM32 PA10, with 2 kΩ from PA10 to GND (5 V × 2/3 = 3.3 V).
- Grounds joined.
- The Uno's D0/D1 are also its USB upload port: unplug PA9 before uploading.

## Timing and failsafe

- While a button is held, the STM32 resends the command every 100 ms; on release it sends one stop.
- The Uno stops the motors if no valid frame arrives for 500 ms in the serial drive modes (the `// KV:` failsafe), so one lost line never trips it.
