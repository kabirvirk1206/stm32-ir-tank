// tank_link.c : builds Elegoo JSON lines and sends them on USART1 (PA9 -> Uno D0, 9600 baud).
// The stock Uno parser reads bytes until '}' and then runs:
//   {"N":3,"D1":dir,"D2":speed}  dir: 1 = left, 2 = right, 3 = forward, 4 = backward
//   {"N":4,"D1":0,"D2":0}        both motors speed 0 = stop
#include "tank_link.h"
#include <stdio.h>
#include <string.h>

static UART_HandleTypeDef *link_uart;
static char line[40];

void tank_link_init(UART_HandleTypeDef *uart)
{
    link_uart = uart;
    line[0] = '\0';
}

void tank_link_send(drive_t d, uint8_t speed)
{
    int n;
    switch (d) {
    case DRIVE_FWD:   n = snprintf(line, sizeof line, "{\"N\":3,\"D1\":3,\"D2\":%u}", speed); break;
    case DRIVE_BACK:  n = snprintf(line, sizeof line, "{\"N\":3,\"D1\":4,\"D2\":%u}", speed); break;
    case DRIVE_LEFT:  n = snprintf(line, sizeof line, "{\"N\":3,\"D1\":1,\"D2\":%u}", speed); break;
    case DRIVE_RIGHT: n = snprintf(line, sizeof line, "{\"N\":3,\"D1\":2,\"D2\":%u}", speed); break;
    default:          n = snprintf(line, sizeof line, "{\"N\":4,\"D1\":0,\"D2\":0}");          break;
    }
    // Blocking send: ~24 bytes at 9600 baud takes ~25 ms. Fine here, because IR decoding
    // runs in the timer interrupt and keeps working while this waits.
    HAL_UART_Transmit(link_uart, (uint8_t *)line, (uint16_t)n, 50);
}

const char *tank_link_last(void)
{
    return line;
}
