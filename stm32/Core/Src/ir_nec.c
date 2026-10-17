// ir_nec.c : NEC decoder state machine.
// Frame = 9 ms mark + 4.5 ms space (leader), then 32 bits sent LSB first:
//   address, ~address, command, ~command.
// Each bit = 562 us mark, then a 562 us space (0) or a 1687 us space (1).
// Holding a button sends a repeat frame every ~108 ms: 9 ms mark + 2.25 ms space.
#include "ir_nec.h"

// Accept +/-25% on every timing (receivers stretch marks a little).
#define IN_RANGE(x, nominal) ((x) >= (nominal) * 3 / 4 && (x) <= (nominal) * 5 / 4)

#define LEAD_MARK_US     9000
#define LEAD_SPACE_US    4500
#define REPEAT_SPACE_US  2250
#define BIT_MARK_US       562
#define ZERO_SPACE_US     562
#define ONE_SPACE_US     1687

typedef enum { ST_IDLE, ST_LEAD_SPACE, ST_BIT_MARK, ST_BIT_SPACE } st_t;

static st_t     state = ST_IDLE;
static uint32_t bits;      // shift register for the 32 data bits
static uint8_t  nbits;     // how many bits received so far

// Small queue from the ISR (producer) to the main loop (consumer).
#define QSIZE 8
static volatile ir_event_t q[QSIZE];
static volatile uint8_t q_head, q_tail;

static void push(uint16_t addr, uint8_t cmd, bool repeat)
{
    uint8_t next = (uint8_t)((q_head + 1) % QSIZE);
    if (next == q_tail) return;          // queue full: drop the event
    q[q_head].address = addr;
    q[q_head].command = cmd;
    q[q_head].repeat  = repeat;
    q_head = next;                       // publish only after the data is written
}

void ir_nec_reset(void)
{
    state = ST_IDLE;
    nbits = 0;
    bits  = 0;
}

void ir_nec_feed(bool was_mark, uint32_t d)
{
    // A 9 ms mark always starts a new frame, whatever state we were in.
    if (was_mark && IN_RANGE(d, LEAD_MARK_US)) {
        state = ST_LEAD_SPACE;
        return;
    }

    switch (state) {
    case ST_LEAD_SPACE:
        if (!was_mark && IN_RANGE(d, LEAD_SPACE_US)) {        // full frame follows
            bits  = 0;
            nbits = 0;
            state = ST_BIT_MARK;
        } else if (!was_mark && IN_RANGE(d, REPEAT_SPACE_US)) { // repeat frame
            push(0, 0, true);
            state = ST_IDLE;
        } else {
            state = ST_IDLE;
        }
        break;

    case ST_BIT_MARK:
        state = (was_mark && IN_RANGE(d, BIT_MARK_US)) ? ST_BIT_SPACE : ST_IDLE;
        break;

    case ST_BIT_SPACE:
        if (!was_mark && IN_RANGE(d, ZERO_SPACE_US)) {
            nbits++;                                    // a 0: nothing to set
        } else if (!was_mark && IN_RANGE(d, ONE_SPACE_US)) {
            bits |= (1UL << nbits);                     // LSB first: bit n lands at position n
            nbits++;
        } else {
            state = ST_IDLE;
            break;
        }
        if (nbits == 32) {
            uint8_t a  = (uint8_t)(bits);
            uint8_t an = (uint8_t)(bits >> 8);
            uint8_t c  = (uint8_t)(bits >> 16);
            uint8_t cn = (uint8_t)(bits >> 24);
            if ((uint8_t)(c ^ cn) == 0xFF) {            // command must match its inverse
                uint16_t addr = ((uint8_t)(a ^ an) == 0xFF) ? a              // standard NEC
                                                          : (uint16_t)(bits & 0xFFFF); // extended
                push(addr, c, false);
            }
            state = ST_IDLE;                            // the trailing 562 us mark is ignored
        } else {
            state = ST_BIT_MARK;
        }
        break;

    default:
        break;                                          // ST_IDLE: wait for a leader mark
    }
}

bool ir_nec_get(ir_event_t *ev)
{
    if (q_tail == q_head) return false;                 // nothing new
    ev->address = q[q_tail].address;
    ev->command = q[q_tail].command;
    ev->repeat  = q[q_tail].repeat;
    q_tail = (uint8_t)((q_tail + 1) % QSIZE);
    return true;
}
