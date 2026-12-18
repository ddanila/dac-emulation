#include "datapath.h"
#include "alu.h"

unsigned iskra_direct_commands(bool pk, bool tab, unsigned lines) {
  unsigned active = 0;
  if ((tab && (lines & 2)) || (pk && (lines & 16))) active |= ISKRA_RGCM_N;
  if ((tab && (lines & 4)) || (pk && (lines & 16))) active |= ISKRA_RIO_N;
  return 0x1ff ^ active;
}

iskra_route iskra_route_bus(unsigned commands_n, iskra_sources b) {
  unsigned active = ~commands_n;
  unsigned io = (active & ISKRA_IO_B_N) ? 3 :
                !!(active & ISKRA_IO_A_N) + 2 * !!(active & ISKRA_IO_C_N);
  iskra_route r = {.m4 = io ? b.io[io - 1] : b.m3};
  r.m1 = r.m4;
  if (active & (ISKRA_RIO_N | ISKRA_RIOM_N)) r.m1 = b.rio;
  if (active & (ISKRA_RSO_N | ISKRA_RIOM_N)) {
    if (!(active & (ISKRA_RIO_N | ISKRA_RIOM_N))) r.m1 = b.rso;
    /* P2 D3/D4 inputs 2 and 3 have no drawn source. */
    r.m1.known &= 15;
    r.m1.value &= r.m1.known;
  }
  r.p3_select = (active & ISKRA_SHIFT_N) ? 3 :
                ((active & ISKRA_RGCM_N) ? 2 : 0) | (active & ISKRA_CORR_N);
  return r;
}

static iskra_level level(bool bit) { return bit ? ISKRA_HIGH : ISKRA_LOW; }

/* All possible levels at each bit, carrying both possibilities forward.
 * Replicate the bit across a slice: the identical carry transform is
 * either constant or the identity, so C4 equals C1. */
static void partial(iskra_datapath *d, iskra_registers regs) {
  unsigned carries = regs.w0 ? (unsigned)regs.w0 : 3;
  for (unsigned bit = 1; bit <= 128; bit <<= 1) {
    unsigned next = 0, outputs = 0;
    for (unsigned v = 0; v < 8; ++v) {
      bool a = v & 1, b = v & 2, cn = v & 4;
      if (!(carries & level(cn)) ||
          ((regs.rgcm.known & bit) && a != !!(regs.rgcm.value & bit)) ||
          ((d->m2.known & bit) && b != !!(d->m2.value & bit))) continue;
      iskra_alu_output y = iskra_alu(a ? 15 : 0, b ? 15 : 0, d->select, d->logic, cn);
      next |= level(y.carry4_n);
      outputs |= level(y.f & 1);
    }
    if (outputs != 3) d->f.known |= bit;
    if (outputs == ISKRA_HIGH) d->f.value |= bit;
    carries = next;
    if (bit == 8 && next != 3) d->c4_n = (iskra_level)next;
    if (bit == 128 && next != 3) d->c8_n = (iskra_level)next;
  }
}

iskra_datapath iskra_p3(iskra_registers r, unsigned pins, unsigned mux,
                        iskra_byte m1, iskra_byte correction) {
  bool minus_n = pins & ISKRA_MINUS_N, plus_n = pins & ISKRA_PLUS_N;
  unsigned code = (pins >> 2) & 7;
  bool enabled = !(pins & ISKRA_II_T1_N);
  /* ID4 section 2 output 3, section 1 outputs 1 and 2. Q7 (pin 5) fans out to both NANDs. */
  bool s0 = !plus_n || (enabled && (code == 6 || code == 5));
  bool s1 = !minus_n || (enabled && (code == 5 || code == 3));
  iskra_datapath d = {
    .select = (minus_n << 3) | (!s0 << 2) | (s1 << 1) | s0,
    .logic = minus_n && plus_n,
    .m2 = mux == 0 ? m1 : mux == 1 ? correction : mux == 2 ? r.rgcm : (iskra_byte){0}
  };
  d.m2.value &= d.m2.known;
  if (r.rgcm.known == 255 && d.m2.known == 255 && r.w0) {
    iskra_alu_output y = iskra_alu(r.rgcm.value, d.m2.value, d.select, d.logic, r.w0 == ISKRA_HIGH);
    d.f = (iskra_byte){y.f, 255};
    d.c4_n = level(y.carry4_n);
    d.c8_n = level(y.carry8_n);
  } else partial(&d, r);
  if (d.f.known & ~d.f.value) d.equal = ISKRA_LOW;
  else if (d.f.known == 255) d.equal = ISKRA_HIGH;
  return d;
}

void iskra_p3_write(iskra_registers *r, iskra_datapath bus, bool write_rgcm,
                    bool write_w, bool avdc) {
  if (write_rgcm) r->rgcm = bus.f;
  if (write_w) {
    /* At f0 D14.1 is high. With IV.t2 low, D6/D11.1 pass
     * the qualified comparator and D3.3 passes net 04. */
    r->w1 = avdc ? bus.equal : ISKRA_LOW;
    r->w2 = bus.c8_n;
  }
}

iskra_level iskra_p4_condition(iskra_registers r, uint8_t rgm) {
  switch (rgm) {
  case 0x2c: return r.w1 ? level(r.w1 == ISKRA_LOW) : ISKRA_X;
  case 0x2d: return r.w1;
  case 0x2e: return r.w2;
  case 0x2f: return ISKRA_HIGH;
  default: return ISKRA_LOW;
  }
}
