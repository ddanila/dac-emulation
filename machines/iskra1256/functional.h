#ifndef ISKRA_FUNCTIONAL_H
#define ISKRA_FUNCTIONAL_H

#include "keyboard.h"
#include "unharvard.h"
#include "analog.h"
#include <stddef.h>

#include "cassette.h"

/* Optional two-channel capture replay, 512 bytes per channel. */
typedef struct {
  uint8_t bytes[2][512];
  unsigned channel, offset;
  bool active;
} iskra_adc;

/* Optional device 12 handshake for Искра 015-30. Durations count
 * status requests returning "in progress", not elapsed time. */
typedef struct {
  unsigned reset_polls, byte_polls, remaining;
  bool paper_out;
} iskra_daro;

/* Optional per-step logical accesses in execution order. The largest
 * operation is a decimal instruction with 8 pairs of reads and 8 writes. */
typedef enum { ISKRA_FETCH_OP, ISKRA_FETCH_ARG, ISKRA_LOOKUP,
               ISKRA_RAM_READ, ISKRA_RAM_WRITE } iskra_access_kind;
typedef struct {
  uint16_t address;
  uint8_t value, mask;
  bool present;
  iskra_access_kind kind;
} iskra_access;
typedef struct {
  unsigned count;
  iskra_access access[25];
} iskra_observation;

/* Instruction-level П7 experiment. Image and optional byte-validity map
 * are supplied by the caller and must each cover 0x4000 reader bytes. */
typedef struct {
  const uint8_t *image, *valid;
  iskra_unharvard *card;
  /* Optional caller-owned 0x4000-byte read map. Set after init.
   * Each successful opcode, operand or table read marks its byte. */
  uint8_t *reads;
  iskra_observation *observe;
  iskra_tape *tape;
  iskra_adc *adc;
  iskra_analog *analog; /* timed converters, caller-owned */
  iskra_daro *daro; /* caller-owned, used when printer is attached */
  uint32_t ram_size;
  uint8_t ram[65536], acc, page, sp, device, output, input;
  uint16_t pc, bank, address, stack[16], written, fault;
  bool w1, w2, polled, printer;
  iskra_keyboard keys;
  uint64_t instructions;
  /* Opt in after scripted startup. Only continuous retirements count. */
  bool continuous;
  uint64_t ticks; /* nominal 0.1 microseconds */
} iskra_functional;

typedef enum {
  ISKRA_F_STEP, ISKRA_F_WAIT, ISKRA_F_DISPLAY, ISKRA_F_HOLE,
  ISKRA_F_OPCODE, ISKRA_F_STACK, ISKRA_F_LIMIT, ISKRA_F_PRINT,
  ISKRA_F_ALIAS_PAGE, ISKRA_F_ALIAS_DIGIT
} iskra_functional_result;

bool iskra_program_present(const iskra_functional *, unsigned);
uint8_t iskra_program_byte(const iskra_functional *, unsigned);
void iskra_functional_init(iskra_functional *, const uint8_t *image, const uint8_t *valid);
iskra_functional_result iskra_functional_step(iskra_functional *);
/* Stop on a display or printer byte (output), keyboard wait, fault or budget. */
iskra_functional_result iskra_functional_run(iskra_functional *, size_t budget);

/* Run to the first instruction boundary at or past an absolute deadline.
 * Resume with the SAME deadline after draining display or printer output.
 * Returns LIMIT on reaching it. Also use a deadline for each scheduled
 * contact, then tap at that boundary. No host input queue or auto-repeat. */
iskra_functional_result iskra_run_until(iskra_functional *, uint64_t deadline);
/* Firmware scan code, including optional shift bit. False if not armed. */
bool iskra_tap(iskra_functional *, unsigned code);
#endif
