#include "fetch.h"

void iskra_fetch_start(iskra_fetch *f, bool reset_key, bool x1_30_low) {
  *f = (iskra_fetch){.request = true};
  iskra_start(&f->seq, reset_key, x1_30_low);
}

static bool count_line(const iskra_timing *t) {
  /* P4 D25.3 and D23.2. The remaining NAND inputs are held high. */
  return (iskra_timing_lines(t) & 1) && t->q1 && t->q2;
}

iskra_event iskra_fetch_step(iskra_fetch *f, const uint8_t rom[ISKRA_ROM_SIZE]) {
  const iskra_timing prev = f->timer;
  if (f->complete)
    return ISKRA_STOP;
  unsigned known = f->seq.rgm_valid ? ISKRA_P3_105 : 0;
  unsigned pins = iskra_cycle_pin(f->seq.rgm) ? ISKRA_P3_105 : 0;
  if (!iskra_half_cycle(&f->timer, iskra_period_pins(&prev, pins, known)))
    return ISKRA_STOP;
  if (prev.phase == 2 && f->timer.phase == 0) {
    /* End of t3 raises net 130 and clocks D16.2. */
    f->request = true;
    f->complete = true;
    return ISKRA_PERIOD_EDGE;
  }
  if (!count_line(&prev) && count_line(&f->timer)) {
    /* P6 D28.3 clears D16.2. The latch closes on the old byte.
     * Ordering here assumes the address change settles afterwards. */
    f->request = false;
    iskra_apply(&f->seq, rom, (iskra_control){.pulse = ISKRA_INCREMENT});
    return ISKRA_COUNT;
  }
  if (f->request && (iskra_timing_lines(&f->timer) & 1)) {
    /* D28.1 and D28.2 open D9 and D10 during I.t1. */
    iskra_apply(&f->seq, rom, (iskra_control){.pulse = ISKRA_LATCH});
    return ISKRA_CAPTURE;
  }
  return ISKRA_WAIT;
}
