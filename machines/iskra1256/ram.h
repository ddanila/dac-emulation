#ifndef ISKRA1256_RAM_H
#define ISKRA1256_RAM_H
#include <stdbool.h>
#include <stdint.h>

/* P1 K507RU1 array. Values are logical, after DI/DO inversion.
 * Initialize to {0} for unknown contents. */
typedef struct { uint16_t data, known; } iskra_word;
typedef struct { iskra_word cells[2][1024]; } iskra_ram;

/* CS1 and CS2 are bits 0 and 1. WR1..4 are bits 0..3, active low.
 * xy packs X1..5 in bits 0..4 and Y1..5 in bits 5..9.
 * Reject ambiguous bank selection. Only read lanes drive the result. */
bool iskra_ram_cycle(iskra_ram *ram, unsigned xy, unsigned cs_n, unsigned wr_n,
                     iskra_word input, iskra_word *output);
#endif
