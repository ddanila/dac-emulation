#include "machines/iskra1256/fetch.h"
#include <assert.h>

static const uint8_t rom[ISKRA_ROM_SIZE] = {[0x4100] = 0x23, [0x4101] = 0xfe};

int main(void) {
  iskra_timing t = {0};
  for (int i = 0; i < 12; ++i) {
    assert(iskra_timing_lines(&t) == (i % 4 ? 1u << (i / 4) : 0));
    assert(iskra_half_cycle(&t, (iskra_period_drive){0}) == (i < 11));
  }
  assert(t.phase == 2 && t.clk && t.q2);
  assert(iskra_half_cycle(&t, (iskra_period_drive){.known_j = 3, .j = 2}));
  assert(t.phase == 0 && t.period == 2);

  /* At II the high period bit depends on 221 or 231. A known high
   * on 231 makes 221 irrelevant, even with no other inputs driven. */
  t = (iskra_timing){.period = 1, .phase = 2, .clk = true, .q2 = true};
  assert(!iskra_half_cycle(&t, iskra_period_pins(&t, 0, 0)));
  assert(iskra_half_cycle(&t, iskra_period_pins(&t, ISKRA_P3_231, ISKRA_P3_231)));
  assert(t.period == 2);

  iskra_sequencer s;
  iskra_start(&s, true, true);
  assert(!iskra_observe(&s, rom).decoded);
#define PULSE(...) iskra_apply(&s, rom, (iskra_control){__VA_ARGS__})
  assert(!PULSE(ISKRA_LOAD_AP, .select = 1));
  assert(PULSE(ISKRA_LATCH));
  assert(PULSE(ISKRA_INCREMENT));
  iskra_bus b = iskra_observe(&s, rom);
  assert(b.data == 0xfe && b.decoded && b.lines.p4_d1 == 8);
  assert(PULSE(ISKRA_SP_DOWN) && s.sp == 15);
  assert(PULSE(ISKRA_STACK_WRITE));
  assert(PULSE(ISKRA_SP_UP) && s.sp == 0);
  assert(!PULSE(ISKRA_LOAD_PAGE, .select = 7));
  assert(PULSE(ISKRA_USP_CLEAR));
  assert(PULSE(ISKRA_LOAD_PAGE, .select = 7) && s.page == 3);
  assert(PULSE(ISKRA_USP_SET));
  assert(PULSE(ISKRA_LOAD_PAGE, .select = 7) && s.page == 35);
  assert(PULSE(ISKRA_INCREMENT));
  assert(PULSE(ISKRA_SP_DOWN));
  assert(!PULSE(ISKRA_LOAD_AP, .select = 1, .t3 = true));
  assert(PULSE(ISKRA_LOAD_PAGE, .select = 1, .t3 = true));
  assert(PULSE(ISKRA_LOAD_AP, .select = 1));
  assert(iskra_observe(&s, rom).address == 0x4101);
  assert(PULSE(ISKRA_LOAD_AP, .select = 2) && s.ap.low == 0xfe);
  assert(PULSE(ISKRA_INCREMENT) && PULSE(ISKRA_INCREMENT));
  assert(iskra_observe(&s, rom).address == 0x4100);
  iskra_fetch f;
  iskra_fetch_start(&f, true, true);
  assert(iskra_fetch_step(&f, rom) == ISKRA_CAPTURE);
  assert(f.seq.rgm == 0x23 && f.request);
  assert(iskra_fetch_step(&f, rom) == ISKRA_COUNT);
  assert(!f.request && iskra_observe(&f.seq, rom).data == 0xfe);
  for (int i = 2; i < 11; ++i)
    assert(iskra_fetch_step(&f, rom) == ISKRA_WAIT);
  assert(iskra_fetch_step(&f, rom) == ISKRA_PERIOD_EDGE);
  assert(f.timer.period == 1 && iskra_fetch_step(&f, rom) == ISKRA_STOP);
  assert(!iskra_cycle_pin(0xf0) && !iskra_cycle_pin(0xc0));
  assert(iskra_cycle_pin(0x23) && iskra_cycle_pin(0x30));
  assert(f.seq.rgm == 0x23 && f.seq.ap.low == 1 && f.timer.phase == 0);
  return 0;
}
