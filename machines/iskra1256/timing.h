#ifndef ISKRA1256_TIMING_H
#define ISKRA1256_TIMING_H

#include <stdbool.h>
#include <stdint.h>

/* Zero initializes the cleared P3 dividers with net 208 low.
 * Each call supplies the next half cycle. D15 inhibition is excluded. */
typedef struct {
  bool clk, q1, q2;
  uint8_t phase, period; /* zero-based, 0..2 and 0..3 */
} iskra_timing;

/* Effective AND of each group of J or K inputs, D31 bit 0, D30 bit 1.
 * known masks let a caller omit irrelevant or unresolved inputs. */
typedef struct {
  uint8_t j, k, known_j, known_k;
} iskra_period_drive;

/* Returns false before changing any state if this edge needs unknown pins. */
bool iskra_half_cycle(iskra_timing *t, iskra_period_drive drive);

/* Asserted outputs on P4 D2 and P5 D4. */
uint16_t iskra_timing_lines(const iskra_timing *t);

enum {
  ISKRA_P3_105 = 1, ISKRA_P3_221 = 2, ISKRA_P3_231 = 4, ISKRA_P3_234 = 8
};
/* Raw connector levels, set a bit in known for each driven input. */
iskra_period_drive iskra_period_pins(const iskra_timing *t, unsigned pins, unsigned known);
#endif
