#ifndef ISKRA1256_SEQUENCER_H
#define ISKRA1256_SEQUENCER_H

#include "decode.h"
#include "p6.h"

enum { ISKRA_ROM_SIZE = 32768 };
typedef struct {
  iskra_p6 ap;
  uint8_t page, rgm, sp;
  bool usp, usp_valid, rgm_valid, x1_30_low;
  uint16_t stack[16], written;
} iskra_sequencer;

/* Settled pulses, one at a time. The direction of SP movement and the
 * order of stack write and movement are explicit at this interface. */
typedef enum {
  ISKRA_LATCH, ISKRA_INCREMENT, ISKRA_LOAD_AP, ISKRA_LOAD_PAGE,
  ISKRA_STACK_WRITE, ISKRA_SP_UP, ISKRA_SP_DOWN, ISKRA_USP_SET, ISKRA_USP_CLEAR
} iskra_pulse;

typedef struct {
  iskra_pulse pulse;
  uint8_t select, m2;
  bool t3; /* P6 net 35, selects stack page instead of stack AP */
} iskra_control;

typedef struct {
  uint16_t address;
  uint8_t data, strobes;
  iskra_decode lines;
  bool decoded;
} iskra_bus;

/* Manual entry hypotheses. SP zero is a relative origin for the ring.
 * This initializes a new experiment, including invalidating stack data. */
void iskra_start(iskra_sequencer *s, bool reset_key, bool x1_30_low);
iskra_bus iskra_observe(const iskra_sequencer *s, const uint8_t rom[ISKRA_ROM_SIZE]);
/* False leaves state untouched for unresolved input or unknown stack data. */
bool iskra_apply(iskra_sequencer *s, const uint8_t rom[ISKRA_ROM_SIZE], iskra_control c);
#endif
