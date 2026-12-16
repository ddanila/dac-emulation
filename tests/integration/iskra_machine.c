#include "machines/iskra1256/machine.h"
#include "machines/iskra1256/alu.h"
#include "machines/iskra1256/ram.h"
#include <assert.h>

static uint8_t rom[ISKRA_ROM_SIZE];

static void memory_test(iskra_machine *m) {
  iskra_memory_bus *bus = &m->state.memory;
  iskra_memory_request req = {.address=0x420, .wide=true, .write=true,
                              .data={0x0180,0xffff}};
  assert(!iskra_memory_begin(bus,(iskra_memory_request){.address=2048}));
  assert(iskra_memory_begin(bus,req));
  assert(!iskra_memory_release(bus) && !iskra_memory_begin(bus,req));
  assert(iskra_machine_tick(m)==ISKRA_MEMORY_WAIT && m->state.edges==0);
  iskra_state pending = iskra_machine_save(m);
  assert(iskra_memory_answer(bus,&m->state.ram));
  assert(!iskra_memory_answer(bus,&m->state.ram));
  assert(m->state.ram.cells[1][128].data==0x8001);
  assert(iskra_machine_load(m,&pending));
  assert(!m->state.ram.cells[1][128].known);
  assert(iskra_memory_answer(bus,&m->state.ram) && iskra_memory_release(bus));
  req.upper=true;
  req.wide=false;
  req.data=(iskra_word){0x47,0xff};
  assert(iskra_memory_begin(bus,req) && iskra_memory_answer(bus,&m->state.ram));
  iskra_machine_reset(m,true);
  assert(!bus->pending);
  iskra_machine_reset(m,false);
  req.wide=true;
  req.write=false;
  assert(iskra_memory_begin(bus,req) && iskra_memory_answer(bus,&m->state.ram));
  assert(bus->response.known==0xffff && bus->response.data==0x4780);
  iskra_machine_power(m);
  assert(!m->state.ram.cells[1][128].known);
}

static void datapath_test(void) {
  iskra_registers r = {.rgcm={0xfe,255}, .w0=ISKRA_HIGH};
  iskra_byte unknown = {0};
  iskra_datapath bus = iskra_p3(r, 0x3d, 0, (iskra_byte){1,255}, unknown);
  assert(bus.f.value==255 && bus.equal==ISKRA_HIGH);
  iskra_p3_write(&r,bus,false,true,true);
  assert(r.rgcm.value==0xfe && r.w1==ISKRA_HIGH && r.w2==ISKRA_HIGH);
  assert(iskra_p4_condition(r,0x2d)==ISKRA_HIGH);
  bus = iskra_p3(r, 0x3d, 0, (iskra_byte){2,255}, unknown);
  iskra_p3_write(&r,bus,true,true,true);
  assert(!r.rgcm.value && r.w1==ISKRA_LOW && r.w2==ISKRA_LOW);
  assert(iskra_p4_condition(r,0x2c)==ISKRA_HIGH);
  bus = iskra_p3((iskra_registers){0},0x3d,0,unknown,unknown);
  assert(!bus.f.known && !bus.c8_n && !bus.equal);
  /* A masked-off bit must not become a known zero on the shift path. */
  iskra_route route = iskra_route_bus(0x1ff ^ ISKRA_SHIFT_N, (iskra_sources){0});
  assert(route.p3_select==3);
}

static void control_test(iskra_machine *m) {
  for (int branch=0x2c; branch<=0x2f; ++branch) {
    for (int high=0; high<=1; ++high) {
      iskra_machine_power(m);
      m->state.regs.w1=m->state.regs.w2=high ? ISKRA_HIGH : ISKRA_LOW;
      rom[0]=branch;
      rom[1]=0x72;
      bool take=branch==0x2f || (branch==0x2c ? !high : high);
      assert(iskra_machine_run(m,25,take ? 0x72 : 2)==ISKRA_BREAK);
      assert(m->state.edges==24 && !m->state.seq.written);
    }
  }
  rom[0]=0x30;
  iskra_machine_power(m);
  assert(iskra_machine_run(m,30,ISKRA_ROM_SIZE)==ISKRA_NEED_M2);
  assert(m->state.edges==5);
  rom[0]=0x21;
  rom[1]=1;
  iskra_machine_power(m);
  m->profile.strict_data=true;
  assert(iskra_machine_run(m,30,ISKRA_ROM_SIZE)==ISKRA_NEED_BUS);
  assert(m->state.edges==13 && !m->state.sampled);
  m->profile.strict_data=false;
  assert(iskra_machine_tick(m)==ISKRA_PROGRESS);
  assert(m->state.sampled && m->state.sample.m2.value==0xfe);
  assert(m->state.sample.f.known==1 && !m->state.sample.f.value);
  assert(iskra_machine_run(m,20,2)==ISKRA_BREAK);
  iskra_machine_power(m);
}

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
  datapath_test();
  memory_test(&m);
  control_test(&m);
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
