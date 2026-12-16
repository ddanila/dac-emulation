#ifndef ISKRA1256_P6_H
#define ISKRA1256_P6_H

#include <stdbool.h>
#include <stdint.h>

/* Internal logic levels on 3.055.150 drawing (1), low СчАП byte only.
 * Inputs are wire levels, including the active-low ROM bus. Each call
 * represents a settled control interval with at most one count edge.
 * An untraced parallel source leaves the state untouched and returns false. */
typedef struct {
  uint8_t low;
} iskra_p6;

typedef struct {
  uint8_t m2, stack, rom_n, select;
  bool clear, load_n, increment;
} iskra_p6_inputs;

bool iskra_p6_step(iskra_p6 *state, iskra_p6_inputs in);

/* Asserted decoder strobes 1..4 as bits 0..3, given a logical ROM
 * byte already clocked into RgM. This does not classify operands. */
uint8_t iskra_p6_strobes(uint8_t byte);

/* Project onto the ROM reader. Page and X1:30 are external inputs. */
uint16_t iskra_p6_offset(const iskra_p6 *state, uint8_t page, bool x1_30_low);

#endif
