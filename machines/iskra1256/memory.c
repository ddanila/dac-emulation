#include "memory.h"

static void latch(iskra_byte *lane, iskra_p2_source src, iskra_byte m4,
                  iskra_word mp_n, unsigned shift) {
  if (src == ISKRA_KEEP) return;
  *lane = src == ISKRA_FROM_M4 ? m4 :
          (iskra_byte){mp_n.data >> shift, mp_n.known >> shift};
  lane->value &= lane->known;
}

bool iskra_p2_load(iskra_p2_registers *regs, iskra_p2_source low, iskra_p2_source high,
                   iskra_byte m4, iskra_word mp_n) {
  if ((unsigned)low > ISKRA_FROM_MP || (unsigned)high > ISKRA_FROM_MP) return false;
  latch(&regs->rio, low, m4, mp_n, 0);
  latch(&regs->rso, high, m4, mp_n, 8);
  return true;
}

iskra_word iskra_p2_output(iskra_p2_registers regs) {
  unsigned known = regs.rio.known | (regs.rso.known << 8);
  return (iskra_word){(regs.rio.value | (regs.rso.value << 8)) & known, known};
}

iskra_address_pins iskra_p2_direct_address(iskra_byte ao_n, iskra_byte rso_n) {
  /* D25 M13 drives ML/ST. D25 M23 through D28 M23 drive AMP1..7.
   * D9..12 supply AMP8..15 when their third ports are enabled. */
  unsigned mask = (ao_n.known >> 1) | (rso_n.known << 7);
  unsigned raw = (ao_n.value >> 1) | (rso_n.value << 7);
  return (iskra_address_pins){
    .amp_n = {raw & mask, mask},
    .upper_n = !(ao_n.known & 1) ? ISKRA_X : (ao_n.value & 1) ? ISKRA_HIGH : ISKRA_LOW
  };
}

iskra_byte iskra_p2_address_latch(iskra_byte previous, iskra_byte ao_n,
                                  bool arithmetic, bool tgr_n) {
  unsigned data = ao_n.value, mask = ao_n.known;
  if (arithmetic && tgr_n) {
    /* D29.1 selects port 2. AO7 is also inverted into AMP4. */
    data = (data >> 4) | ((~data & 128) >> 3) | 0xe0;
    mask = (mask >> 4) | ((mask & 128) >> 3) | 0xe0;
  } else if (arithmetic) {
    data = (data & 15) | (previous.value & 240);
    mask = (mask & 15) | (previous.known & 240);
  }
  return (iskra_byte){data & mask, mask};
}

iskra_word iskra_resolve_pins(iskra_word source, uint16_t drive,
                              uint16_t pull_up, uint16_t pull_down) {
  unsigned weak = (pull_up ^ pull_down) & ~drive;
  unsigned active = source.known & drive;
  return (iskra_word){(source.data & active) | (weak & pull_up), active | weak};
}

static unsigned reverse_lane_bits(unsigned x) {
  x = ((x & 0x5555) << 1) | ((x >> 1) & 0x5555);
  x = ((x & 0x3333) << 2) | ((x >> 2) & 0x3333);
  return ((x & 0x0f0f) << 4) | ((x >> 4) & 0x0f0f);
}

bool iskra_memory_begin(iskra_memory_bus *bus, iskra_memory_request r) {
  if (bus->pending || r.address >= 2048 || r.field>2 || (r.wide && r.field)) return false;
  *bus = (iskra_memory_bus){.request = r, .pending = true};
  return true;
}

bool iskra_memory_answer(iskra_memory_bus *bus, iskra_ram *ram) {
  iskra_memory_request r = bus->request;
  if (!bus->pending || bus->answered || r.address >= 2048) return false;
  /* P1 X1..X5 = AO1..5. Y1..Y5 = AMP8,7,6,9,10.
   * Each group of eight DI/DO nets runs in reverse bit order. */
  unsigned a = r.address;
  unsigned xy = (a & 0x35f) | ((a & 128) >> 2) | ((a & 32) << 2);
  unsigned cs_n = (a & 1024) ? 1 : 2;
  unsigned shift = !r.wide && r.upper ? 8 : 0;
  unsigned mask = r.wide ? 65535 : 255;
  unsigned wr_n = !r.write ? 15 : r.wide ? 0 : r.upper ? 3 : 12;
  /* Logical low nibble drives the second physical four-bit group. */
  if (r.write && r.field) wr_n = 15 ^ ((r.field==1 ? 2 : 1) << (shift/4));
  iskra_word in = {reverse_lane_bits((r.data.data & mask) << shift),
                   reverse_lane_bits((r.data.known & mask) << shift)}, out;
  if (!iskra_ram_cycle(ram, xy, cs_n, wr_n, in, &out)) return false;
  if (!r.write) {
    bus->response.data = (reverse_lane_bits(out.data) >> shift) & mask;
    bus->response.known = (reverse_lane_bits(out.known) >> shift) & mask;
  }
  bus->answered = true;
  return true;
}

bool iskra_memory_release(iskra_memory_bus *bus) {
  if (!bus->answered) return false;
  *bus = (iskra_memory_bus){0};
  return true;
}
