#include "machines/iskra1256/functional.h"
#include <assert.h>

static void guarded_reads(void) {
  uint8_t rom[16384] = {0x23, 5, 0x30, 0x20, [9]=0x42, [0x2042]=0x26};
  uint8_t valid[16384] = {1};
  iskra_functional m;
  iskra_functional_init(&m, rom, valid);
  assert(iskra_functional_step(&m)==ISKRA_F_HOLE && m.fault==1 && !m.instructions);
  valid[1]=valid[2]=1;
  assert(iskra_functional_run(&m, 4)==ISKRA_F_HOLE && m.fault==3);
  valid[3]=1;
  assert(iskra_functional_step(&m)==ISKRA_F_HOLE && m.fault==9 && m.acc==5);
  valid[9]=2;
  assert(iskra_functional_run(&m, 4)==ISKRA_F_HOLE && m.fault==0x2042);
  valid[0x2042]=1;
  assert(iskra_functional_step(&m)==ISKRA_F_HOLE && m.fault==0x2000);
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

int main(void) {
  guarded_reads();
  decimal_call();
  return 0;
}
