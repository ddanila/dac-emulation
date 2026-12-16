#include "ram.h"

bool iskra_ram_cycle(iskra_ram *ram, unsigned xy, unsigned cs_n, unsigned wr_n,
                     iskra_word input, iskra_word *output) {
  if (xy >= 1024 || !cs_n || cs_n > 3 || wr_n > 15)
    return false;
  *output = (iskra_word){0};
  if (cs_n == 3) return true;
  iskra_word *cell = &ram->cells[cs_n == 1][xy];
  uint16_t read = 0;
  for (unsigned i = 0; i < 4; ++i)
    if (wr_n & (1u << i)) read |= 15u << (4 * i);
  output->known = cell->known & read;
  output->data = cell->data & output->known;
  cell->known = output->known | (input.known & ~read);
  cell->data = output->data | (input.data & input.known & ~read);
  return true;
}
