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

bool iskra_cycle_pin(uint8_t rgm) {
  /* P4 D12 + inverter. Each group is an active-low wire. */
  iskra_decode d = iskra_decode_byte(rgm);
  bool local = (d.p4_d1 & 0x0380) || (d.p4_d3 & 0x1410);
  bool group_k = d.p5_d3 & 0x0cf0;
  bool group_a = d.p5_d2 & 0x5400;
  bool group_pm = d.p5_d2 & 0x2040;
  bool group_b = !(rgm & 0x30) && (rgm & 0xc0);
  return !(local || group_k || group_a || group_pm || group_b);
}
