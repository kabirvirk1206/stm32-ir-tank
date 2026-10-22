// tank_link.h : drive commands to the kit's Arduino Uno, in Elegoo's own JSON format.
#ifndef TANK_LINK_H
#define TANK_LINK_H

#include "stm32f4xx_hal.h"

typedef enum { DRIVE_STOP, DRIVE_FWD, DRIVE_BACK, DRIVE_LEFT, DRIVE_RIGHT } drive_t;

void        tank_link_init(UART_HandleTypeDef *uart);
void        tank_link_send(drive_t d, uint8_t speed);
const char *tank_link_last(void);   // the last line sent, for debug prints

#endif
