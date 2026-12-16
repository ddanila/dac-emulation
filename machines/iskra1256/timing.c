#include "timing.h"

bool iskra_half_cycle(iskra_timing *t, iskra_period_drive d) {
  /* D20.2 toggles on the rising edge, D20.1 follows on the falling edge.
   * D22.3 falls on entry into 00, advancing D7. */
  if (!t->clk) {
    t->q1 = !t->q1;
  } else {
    if (!t->q1 && t->q2) {
      if (t->phase == 2) {
        /* Falling QC clocks both period flip-flops from the old state. */
        unsigned p = t->period;
        if (((~p & ~d.known_j) | (p & ~d.known_k)) & 3)
          return false;
        t->period = ((~p & d.j) | (p & ~d.k)) & 3;
        t->phase = 0;
      } else {
        ++t->phase;
      }
    }
    t->q2 = t->q1;
  }
  t->clk = !t->clk;
  return true;
}

uint16_t iskra_timing_lines(const iskra_timing *t) {
  if (!t->q1 && !t->q2) /* D19.3 disables both ID3s */
    return 0;
  return (uint16_t)(1u << (4 * t->period + t->phase));
}

iskra_period_drive iskra_period_pins(const iskra_timing *t, unsigned pins, unsigned known) {
  /* Evaluate every completion of the four connector levels. Only keep
   * inputs which agree across all completions. */
  unsigned all_j = 3, all_k = 3, any_j = 0, any_k = 0;
  unsigned p = t->period;
  for (unsigned v = 0; v < 16; ++v) {
    if ((v ^ pins) & known & 15)
      continue;
    bool n231 = v & ISKRA_P3_231;
    bool enable = (p < 2 || n231) && !(p == 3 && (v & ISKRA_P3_234));
    unsigned j = (enable && (v & ISKRA_P3_105)) |
                 (((p & 1) && (n231 || !(v & ISKRA_P3_221))) << 1);
    unsigned k = enable | ((!n231 || (p & 1)) << 1);
    all_j &= j;
    all_k &= k;
    any_j |= j;
    any_k |= k;
  }
  return (iskra_period_drive){all_j, all_k, 3 ^ (all_j ^ any_j), 3 ^ (all_k ^ any_k)};
}
