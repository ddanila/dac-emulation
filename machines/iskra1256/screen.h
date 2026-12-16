#ifndef ISKRA_SCREEN_H
#define ISKRA_SCREEN_H

#include <stdint.h>

/* Logical device 5 screen. Rows keep a fixed stride in both modes.
 * x == width denotes a pending wrap. Glyph bytes stay in machine encoding. */
typedef struct {
  uint8_t cells[16][64], x, y, width, height;
  unsigned bells;
} iskra_screen;

void iskra_screen_init(iskra_screen *);
void iskra_screen_write(iskra_screen *, uint8_t byte);

#endif
