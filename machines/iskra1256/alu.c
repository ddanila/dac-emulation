#include "alu.h"

/* Active-high 74181 function table. Keep the ninth bit for pin 16.
 * In logic mode the carry network still sees S and Cn. */
static unsigned sum(unsigned a, unsigned b, unsigned s, unsigned mask) {
  unsigned nb = mask ^ b;
  switch (s) {
  case 0: return a;
  case 1: return a | b;
  case 2: return a | nb;
  case 3: return mask;
  case 4: return a + (a & nb);
  case 5: return (a | b) + (a & nb);
  case 6: return a + nb;
  case 7: return (a & nb) + mask;
  case 8: return a + (a & b);
  case 9: return a + b;
  case 10: return (a | nb) + (a & b);
  case 11: return (a & b) + mask;
  case 12: return a + a;
  case 13: return (a | b) + a;
  case 14: return (a | nb) + a;
  default: return mask + a;
  }
}

static uint8_t logic(unsigned a, unsigned b, unsigned s) {
  switch (s) {
  case 0: return ~a;
  case 1: return ~(a | b);
  case 2: return ~a & b;
  case 3: return 0;
  case 4: return ~(a & b);
  case 5: return ~b;
  case 6: return a ^ b;
  case 7: return a & ~b;
  case 8: return ~a | b;
  case 9: return ~(a ^ b);
  case 10: return b;
  case 11: return a & b;
  case 12: return 255;
  case 13: return a | ~b;
  case 14: return a | b;
  default: return a;
  }
}

iskra_alu_output iskra_alu(uint8_t a, uint8_t b, uint8_t s, bool m, bool cn) {
  s &= 15;
  unsigned low = sum(a & 15, b & 15, s, 15) + !cn;
  unsigned full = sum(a, b, s, 255) + !cn;
  return (iskra_alu_output){.f = m ? logic(a, b, s) : (uint8_t)full,
                            .carry4_n = low < 16, .carry8_n = full < 256};
}
