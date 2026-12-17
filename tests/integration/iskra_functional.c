#include "machines/iskra1256/functional.h"
#include "machines/iskra1256/screen.h"
#include <assert.h>

static void guarded_reads(void) {
  uint8_t rom[16384] = {0x23, 5, 0x30, 0x20, [9]=0x42, [0x2042]=0x26};
  uint8_t valid[16384] = {1};
  iskra_functional m;
  iskra_functional_init(&m, rom, valid);
  uint8_t reads[16384] = {0};
  m.reads = reads;
  assert(iskra_functional_step(&m)==ISKRA_F_HOLE && m.fault==1 && !m.instructions);
  assert(reads[0] && !reads[1]);
  valid[1]=valid[2]=1;
  assert(iskra_functional_run(&m, 4)==ISKRA_F_HOLE && m.fault==3);
  valid[3]=1;
  assert(iskra_functional_step(&m)==ISKRA_F_HOLE && m.fault==9 && m.acc==5);
  valid[9]=2;
  assert(iskra_functional_run(&m, 4)==ISKRA_F_HOLE && m.fault==0x2042);
  valid[0x2042]=1;
  assert(iskra_functional_step(&m)==ISKRA_F_HOLE && m.fault==0x2000);
  assert(reads[1] && reads[2] && reads[3] && reads[9] && reads[0x2042]);
  assert(!reads[4] && !reads[0x2000]);
}

static void decimal_call(void) {
  uint8_t rom[16384] = {0x31, 0, 7, 0x36, 0x3b, [0x2007]=0x35, 0x3b};
  iskra_functional m;
  iskra_functional_init(&m, rom, NULL);
  m.ram[0]=0x99;
  m.ram[16]=1;
  assert(iskra_functional_run(&m, 4)==ISKRA_F_LIMIT);
  assert(m.pc==3 && !m.sp && !m.ram[0] && m.ram[1]==1);
  assert(iskra_functional_step(&m)==ISKRA_F_STEP);
  assert(m.ram[0]==0x99 && !m.ram[1] && m.w2);
  assert(iskra_functional_step(&m)==ISKRA_F_STACK);
}

static void display(void) {
  iskra_screen s;
  iskra_screen_init(&s);
  assert(s.width==64 && s.height==16 && !s.x && !s.y);
  iskra_screen_write(&s, 14);
  for (int i=0; i<256; ++i) iskra_screen_write(&s, 'A'+i/32);
  assert(s.x==32 && s.y==7);
  iskra_screen_write(&s, 10);
  assert(s.cells[0][0]=='B' && s.cells[6][31]=='H' && s.cells[7][0]==' ');
  iskra_screen_write(&s, 8);
  iskra_screen_write(&s, 'X');
  assert(s.cells[6][31]=='X' && s.y==6 && s.x==32);
  iskra_screen_write(&s, 10);
  iskra_screen_write(&s, 12);
  iskra_screen_write(&s, 9);
  assert(s.y==6 && s.x==1);
  iskra_screen_write(&s, 3);
  assert(!s.y && !s.x && s.cells[6][31]==' ' && s.width==32);
  iskra_screen_write(&s, 15);
  assert(s.width==64 && s.height==16);
}

static unsigned bus(iskra_functional *m, unsigned cmd, unsigned data) {
  m->pc = 0;
  m->acc = cmd;
  m->output = data;
  assert(iskra_functional_step(m) == ISKRA_F_STEP);
  return m->acc;
}

static void acquisition(void) {
  uint8_t rom[16384] = {0x29};
  iskra_functional m;
  iskra_functional_init(&m, rom, NULL);
  assert(!bus(&m, 0, 32));
  iskra_adc a = {0};
  m.adc = &a;
  assert(bus(&m, 0, 32) == 2);
  assert(!bus(&m, 12, 0));
  for (unsigned c = 0; c < 2; ++c) {
    assert(bus(&m, 11, 32+c) == 2);
    assert(bus(&m, 0, 32) == 2);
    for (unsigned i = 0; i < 512; ++i) {
      a.bytes[c][i] = (uint8_t)(i+c);
      assert(bus(&m, i%2 ? 14 : 12, 0) == 2);
      assert(m.input == (uint8_t)(i+c));
    }
    assert(!bus(&m, 12, 0));
  }
  assert(bus(&m, 11, 32) == 2 && bus(&m, 12, 0) == 2 && m.input == 0);
  assert(!bus(&m, 11, 34) && !bus(&m, 14, 0));
}

int main(void) {
  acquisition();
  display();
  guarded_reads();
  decimal_call();
  return 0;
}
