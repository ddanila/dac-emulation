#ifndef ISKRA1256_KEYBOARD_H
#define ISKRA1256_KEYBOARD_H

#include <stdbool.h>
#include <stdint.h>

/* 007-30 execution 1. S numbers from 3.040.259 ТО, appendix 1.
 * All zeroes is the power-on state. The Reset switch has its own output. */
enum {
  ISKRA_RESET = 108, ISKRA_SHIFT = 109, ISKRA_LOCK = 110, ISKRA_LAT = 111
};
typedef struct {
  bool selected, armed, ready, irq_enable, request, locked;
  uint8_t code;
  uint8_t contacts[14];
} iskra_keyboard;

typedef struct {
  int status; /* -1 disconnected, 0 fault, 1 busy, 2 done, 6 done with IRQ */
  uint8_t data, valid_mask;
} iskra_reply;

bool iskra_contact(iskra_keyboard *k, unsigned sw, bool down);
bool iskra_reset_pressed(const iskra_keyboard *k);
iskra_reply iskra_keyboard_command(iskra_keyboard *k, uint8_t command, uint8_t data);
#endif
