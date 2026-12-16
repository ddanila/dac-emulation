#include "p6.h"

bool iskra_p6_step(iskra_p6 *state, iskra_p6_inputs in) {
  if (in.clear) {
    state->low = 0;
  } else if (!in.load_n) {
    /* D1..D8 pin 6 drives the parallel inputs of D11 and D12. */
    switch (in.select) {
    case 0:
      state->low = (uint8_t)~in.m2;
      break;
    case 1:
      state->low = (uint8_t)~in.stack;
      break;
    case 2:
      state->low = (uint8_t)~in.rom_n;
      break;
    case 3:
      /* feedback via inverted address outputs */
      break;
    default:
      return false;
    }
  } else if (in.increment) {
    ++state->low;
  }
  return true;
}
