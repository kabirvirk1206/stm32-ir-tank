// app.c : Flipper IR (or the blue user button) -> drive command -> JSON to the Uno.
// While a button is held, the command is resent every 100 ms; on release, one stop is sent.
// The Uno stops by itself if 500 ms pass with no command (failsafe in the Uno code).
#include "main.h"
#include "app.h"
#include "ir_nec.h"
#include "tank_link.h"
#include <stdio.h>
#include <stdarg.h>
#include <stdbool.h>

extern UART_HandleTypeDef huart1;   // to the Uno, 9600 baud
extern UART_HandleTypeDef huart2;   // to the PC (ST-LINK virtual COM port), 115200 baud
extern TIM_HandleTypeDef  htim2;    // IR input capture, 1 MHz tick, both edges

#define SEND_PERIOD_MS  100   // 5 sends inside the Uno's 500 ms failsafe window
#define IR_RELEASE_MS   200   // no frame or repeat this long = button released (repeats come every ~108 ms)
#define DRIVE_SPEED     150   // 0..255 PWM duty on the Uno

// Your Flipper remote: NEC protocol, address 0x10, commands below (set up in the Flipper's Infrared app).
#define MY_ADDR  0x10
#define CMD_FIRE 0x06         // toggles the laser instead of driving

static const struct { uint8_t cmd; drive_t drive; const char *name; } keymap[] = {
    {0x01, DRIVE_FWD,   "FWD"},
    {0x02, DRIVE_BACK,  "BACK"},
    {0x03, DRIVE_LEFT,  "LEFT"},
    {0x04, DRIVE_RIGHT, "RIGHT"},
    {0x05, DRIVE_STOP,  "STOP"},
};

static drive_t  ir_drive  = DRIVE_STOP;   // what the IR remote is asking for
static drive_t  sent      = DRIVE_STOP;   // what we last told the Uno
static uint32_t last_ir_ms, last_send_ms;
static unsigned decodes;                  // counts good frames, for the 50-press test

// Timer capture bookkeeping (written in the interrupt).
static volatile uint32_t last_edge;

// printf-style debug line to the PC on USART2.
static void dbg(const char *fmt, ...)
{
    char buf[80];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n > (int)sizeof buf - 1) n = sizeof buf - 1;
    HAL_UART_Transmit(&huart2, (uint8_t *)buf, (uint16_t)n, 20);
}

void app_init(void)
{
    tank_link_init(&huart1);
    ir_nec_reset();
    HAL_TIM_IC_Start_IT(&htim2, TIM_CHANNEL_1);   // start capturing IR edges
    dbg("\r\ntank co-processor ready\r\n");
}

// Runs on every IR edge (rising or falling). Measures how long the line sat at its old level.
void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *htim)
{
    if (htim->Instance != TIM2) return;
    uint32_t now = HAL_TIM_ReadCapturedValue(htim, TIM_CHANNEL_1);
    uint32_t dur = now - last_edge;               // 32-bit timer: wraps cleanly after ~71 min
    last_edge = now;
    // The pin is read just after the edge. HIGH now = it just rose = the part that ended was LOW (a mark).
    bool was_mark = (HAL_GPIO_ReadPin(IR_IN_GPIO_Port, IR_IN_Pin) == GPIO_PIN_SET);
    ir_nec_feed(was_mark, dur);
}

void app_loop(void)
{
    uint32_t now = HAL_GetTick();
    ir_event_t ev;

    // 1. Handle decoded IR frames.
    while (ir_nec_get(&ev)) {
        if (ev.repeat) {
            if (ir_drive != DRIVE_STOP) last_ir_ms = now;   // still held: keep driving
            continue;
        }
        decodes++;
        HAL_GPIO_TogglePin(LD2_GPIO_Port, LD2_Pin);         // blink on every good frame
        if (ev.address != MY_ADDR) {
            dbg("IR %u addr 0x%02X cmd 0x%02X (not mine)\r\n", decodes, ev.address, ev.command);
            continue;
        }
        if (ev.command == CMD_FIRE) {
            HAL_GPIO_TogglePin(LASER_GPIO_Port, LASER_Pin);
            dbg("IR %u 0x%02X FIRE\r\n", decodes, ev.command);
            continue;
        }
        const char *name = "?";
        for (unsigned i = 0; i < sizeof keymap / sizeof keymap[0]; i++) {
            if (keymap[i].cmd == ev.command) {
                ir_drive = keymap[i].drive;
                name = keymap[i].name;
                last_ir_ms = now;
            }
        }
        dbg("IR %u 0x%02X %s\r\n", decodes, ev.command, name);
    }

    // 2. No frame or repeat for a while: the IR button was released.
    if (ir_drive != DRIVE_STOP && now - last_ir_ms > IR_RELEASE_MS) ir_drive = DRIVE_STOP;

    // 3. The blue user button (active low) drives forward: the Step 2 link test, no IR needed.
    bool button = (HAL_GPIO_ReadPin(B1_GPIO_Port, B1_Pin) == GPIO_PIN_RESET);
    drive_t want = button ? DRIVE_FWD : ir_drive;

    // 4. Send: on every change, and every 100 ms while driving.
    if (want != DRIVE_STOP) {
        if (want != sent || now - last_send_ms >= SEND_PERIOD_MS) {
            tank_link_send(want, DRIVE_SPEED);
            sent = want;
            last_send_ms = now;
        }
    } else if (sent != DRIVE_STOP) {
        tank_link_send(DRIVE_STOP, 0);                       // one stop on release
        sent = DRIVE_STOP;
        dbg("-> %s\r\n", tank_link_last());
    }
}
