#include "machines/iskra1256/machine.h"
#include "machines/iskra1256/alu.h"
#include "machines/iskra1256/ram.h"
#include <assert.h>

static uint8_t rom[ISKRA_ROM_SIZE];

int main(void) {
  for (unsigned a = 0; a < 256; ++a) {
    for (unsigned b = 0; b < 256; ++b) {
      iskra_alu_output add = iskra_alu(a, b, 9, false, true);
      assert(add.f == (uint8_t)(a + b) && add.carry8_n == (a + b < 256));
      assert(add.carry4_n == ((a & 15) + (b & 15) < 16));
      iskra_alu_output sub = iskra_alu(a, b, 6, false, false);
      assert(sub.f == (uint8_t)(a - b) && sub.carry8_n == (a < b));
      assert(iskra_alu(a, b, 6, true, true).f == (a ^ b));
    }
  }
  iskra_ram ram = {0};
  iskra_word in = {0xabcd, 0xffff}, out;
  assert(iskra_ram_cycle(&ram, 1023, 2, 5, in, &out) && !out.known);
  assert(!iskra_ram_cycle(&ram, 1023, 0, 0, in, &out));
  assert(!iskra_ram_cycle(&ram, 1024, 2, 0, in, &out));
  assert(iskra_ram_cycle(&ram, 1023, 1, 15, in, &out) && !out.known);
  assert(iskra_ram_cycle(&ram, 1023, 2, 15, in, &out));
  assert(out.known == 0xf0f0 && out.data == 0xa0c0);
  iskra_machine m;
  iskra_profile p = {0};
  assert(!iskra_machine_init(&m, rom, sizeof rom - 1, p));
  assert(iskra_machine_init(&m, rom, sizeof rom, p));
  assert(iskra_machine_run(&m, 1, 0) == ISKRA_BREAK);
  m.state.ready = false;
  assert(iskra_machine_tick(&m) == ISKRA_ROM_WAIT && !m.state.edges);
  m.state.ready = true;
  assert(iskra_machine_contact(&m, ISKRA_RESET, true));
  assert(iskra_machine_tick(&m) == ISKRA_HELD_RESET);
  assert(iskra_machine_contact(&m, ISKRA_RESET, false));
  assert(iskra_machine_observe(&m).address == 0x100);
  rom[0x100] = 0x23;
  rom[0x101] = 0x3b;
  rom[0x102] = 0x25;
  assert(iskra_machine_run(&m, 25, 0x102) == ISKRA_BREAK);
  assert(m.state.edges == 24 && m.state.seq.rgm == 0x23);
  rom[0x104] = 0x2e;
  assert(iskra_machine_run(&m, 100, 0x104) == ISKRA_BREAK);
  assert(iskra_machine_run(&m, 100, ISKRA_ROM_SIZE) == ISKRA_NEED_CONDITION);
  uint64_t stopped = m.state.edges;
  assert(iskra_machine_tick(&m) == ISKRA_NEED_CONDITION && m.state.edges == stopped);

  /* Nested calls, page carry and return, including saved operand address. */
  rom[0] = 0x31;
  rom[1] = 0x03;
  rom[2] = 0x55;
  rom[0x2355] = 0x04;
  rom[0x2356] = 0x10;
  rom[0x2410] = 0x3b;
  rom[0x2357] = 0x3b;
  rom[3] = 0x33;
  iskra_machine_power(&m);
  assert(iskra_machine_run(&m, 100, 0x2410) == ISKRA_BREAK);
  assert(m.state.seq.sp == 2 && m.state.seq.stack[2] == 0x2356);
  iskra_state saved = iskra_machine_save(&m);
  for (int i = 0; i < 2; ++i) {
    assert(iskra_machine_run(&m, 100, 3) == ISKRA_BREAK);
    assert(m.state.seq.sp == 0 && !m.state.seq.usp);
    assert(iskra_machine_run(&m, 100, ISKRA_ROM_SIZE) == ISKRA_NEED_STACK);
    assert(iskra_machine_load(&m, &saved));
  }
  saved.seq.sp = 16;
  assert(!iskra_machine_load(&m, &saved));
  rom[0] = 0x2e;
  iskra_machine_power(&m);
  assert(iskra_machine_run(&m, 12, ISKRA_ROM_SIZE) == ISKRA_BUDGET);
  assert(iskra_machine_tick(&m) == ISKRA_NEED_CONDITION);
  return 0;
}
