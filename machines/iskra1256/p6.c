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

uint8_t iskra_p6_strobes(uint8_t byte) {
  unsigned group = byte >> 4;
  if (group == 2)
    return 1;
  if (group == 3)
    return 2;
  if (!(group & 3))
    return 0;
  if (group & 8)
    return 4;
  return (group & 4) ? 8 : 0;
}

uint16_t iskra_p6_offset(const iskra_p6 *state, uint8_t page, bool x1_30_low) {
  return (uint16_t)((x1_30_low ? 0x4000 : 0) | ((page & 63) << 8) | state->low);
}
