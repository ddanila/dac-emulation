#include "machines/iskra1256/decode.h"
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
  assert(iskra_decode_byte(0x23).p4_d1 == (1u << 3));
  assert(iskra_decode_byte(0x23).p5_d1 == (1u << 3));
  assert(iskra_decode_byte(0x3f).p4_d3 == (1u << 4));
  assert(iskra_decode_byte(0x30).p4_d3 == (1u << 9));
  assert(iskra_decode_byte(0xf0).p5_d2 == (1u << 14));
  assert(iskra_decode_byte(0x58).p5_d3 == (1u << 6));
  return 0;
}
