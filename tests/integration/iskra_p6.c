#include "machines/iskra1256/p6.h"
#include <assert.h>

int main(void) {
  iskra_p6 p = {0};
  iskra_p6_inputs in = {.load_n = true, .increment = true};
  for (unsigned i = 1; i <= 256; i++) {
    assert(iskra_p6_step(&p, in));
    assert(p.low == (i & 255));
  }
  in.load_n = false;
  in.select = 2;
  in.rom_n = 0x5a;
  assert(iskra_p6_step(&p, in) && p.low == 0xa5);
  in.select = 7;
  assert(!iskra_p6_step(&p, in) && p.low == 0xa5);
  in.clear = true;
  assert(iskra_p6_step(&p, in) && p.low == 0);
  assert(iskra_p6_strobes(0x23) == 1);
  assert(iskra_p6_strobes(0x3f) == 2);
  assert(iskra_p6_strobes(0xf0) == 4);
  assert(iskra_p6_strobes(0x58) == 8);
  assert(iskra_p6_strobes(0x80) == 0);
  p.low = 1;
  assert(iskra_p6_offset(&p, 1, false) == 0x101);
  assert(iskra_p6_offset(&p, 63, true) == 0x7f01);
  return 0;
}
