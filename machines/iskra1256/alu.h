#ifndef ISKRA1256_ALU_H
#define ISKRA1256_ALU_H
#include <stdbool.h>
#include <stdint.h>

typedef struct {
  uint8_t f;
  bool carry4_n, carry8_n;
} iskra_alu_output;

/* P3 D12/D13 pin levels. S0 is bit 0, M high selects logic.
 * Carry pins are active low, including the link between slices. */
iskra_alu_output iskra_alu(uint8_t a, uint8_t b, uint8_t s, bool m, bool cn);
#endif
