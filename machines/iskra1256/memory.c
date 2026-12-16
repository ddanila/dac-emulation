#include "memory.h"

static unsigned reverse_lane_bits(unsigned x) {
  x = ((x & 0x5555) << 1) | ((x >> 1) & 0x5555);
  x = ((x & 0x3333) << 2) | ((x >> 2) & 0x3333);
  return ((x & 0x0f0f) << 4) | ((x >> 4) & 0x0f0f);
}

bool iskra_memory_begin(iskra_memory_bus *bus, iskra_memory_request r) {
  if (bus->pending || r.address >= 2048) return false;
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
