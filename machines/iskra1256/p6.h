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

#endif
