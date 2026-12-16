#ifndef ISKRA1256_DECODE_H
#define ISKRA1256_DECODE_H

#include <stdint.h>
#include <stdbool.h>

/* Asserted outputs of the first decoder stage. Zero means no line on
 * that package is asserted. D3 on P4 uses physical pin numbers as the
 * two sections have opposite enable polarities. */
typedef struct {
  uint16_t p4_d1, p4_d3, p5_d1, p5_d2, p5_d3;
} iskra_decode;

iskra_decode iskra_decode_byte(uint8_t rgm);

/* P4 net 109 to P3 net 105, raw level. */
bool iskra_cycle_pin(uint8_t rgm);
#endif
