#ifndef ISKRA_SCREEN_H
#define ISKRA_SCREEN_H

#include <stdint.h>

/* Logical device 5 screen. Rows keep a fixed stride in both modes.
 * x == width denotes a pending wrap. Cells hold seven-bit БОСГИ codes. */
typedef struct {
  uint8_t cells[16][64], x, y, width, height;
  unsigned bells;
} iskra_screen;

void iskra_screen_init(iskra_screen *);
void iskra_screen_write(iskra_screen *, uint8_t byte);

/* Each scanline packs one cell per byte, low five bits, bit 4 left.
 * Rows are contiguous at the active width. 12 lines is the nominal pitch. */
enum { ISKRA_CELL_LINES = 12, ISKRA_RASTER_BYTES = 64 * 16 * ISKRA_CELL_LINES };
uint8_t iskra_bosgi_dots(uint8_t code, unsigned line);
void iskra_screen_render(const iskra_screen *, int cursor, uint8_t *raster);

#endif
