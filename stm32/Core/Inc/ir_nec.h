// ir_nec.h : NEC infrared decoder, fed one pulse at a time from the timer capture interrupt.
// The VS1838B output is LOW while it sees 38 kHz light (a "mark") and HIGH otherwise (a "space").
#ifndef IR_NEC_H
#define IR_NEC_H

#include <stdint.h>
#include <stdbool.h>

typedef struct {
    uint16_t address;   // 8-bit address (or 16-bit for extended NEC)
    uint8_t  command;   // 8-bit command, already checked against its inverse
    bool     repeat;    // true = "button still held" frame, address/command not sent
} ir_event_t;

void ir_nec_reset(void);
void ir_nec_feed(bool was_mark, uint32_t duration_us);  // call from the capture ISR
bool ir_nec_get(ir_event_t *ev);                         // call from the main loop

#endif
