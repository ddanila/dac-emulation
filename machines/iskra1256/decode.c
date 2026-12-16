#include "decode.h"
#include "p6.h"

iskra_decode iskra_decode_byte(uint8_t rgm) {
  iskra_decode out = {0};
  switch (iskra_p6_strobes(rgm)) {
  case 1:
    out.p4_d1 = out.p5_d1 = 1u << (rgm & 15);
    break;
  case 2: {
    unsigned address = rgm & 3;
    unsigned pin = (rgm & 4) ? 7 - address : 9 + address;
    out.p4_d3 = 1u << pin;
    break;
  }
  case 4:
    out.p5_d2 = 1u << ((rgm >> 3) & 15);
    break;
  case 8:
    out.p5_d3 = 1u << ((rgm >> 2) & 15);
    break;
  }
  return out;
}
