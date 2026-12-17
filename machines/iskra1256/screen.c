#include "screen.h"
#include "bosgi.h"
#include <string.h>

static void clear(iskra_screen *s) {
  memset(s->cells, ' ', sizeof s->cells);
  s->x = s->y = 0;
}

void iskra_screen_init(iskra_screen *s) {
  *s = (iskra_screen){.width=64, .height=16};
  clear(s);
}

static void down(iskra_screen *s) {
  if (++s->y < s->height) return;
  --s->y;
  memmove(s->cells, s->cells[1], s->y * sizeof s->cells[0]);
  memset(s->cells[s->y], ' ', sizeof s->cells[0]);
}

/* Programming appendix table 19, p. 158. Bit 7 is ignored even on commands. */
void iskra_screen_write(iskra_screen *s, uint8_t byte) {
  byte &= 0x7f;
  switch (byte) {
    case 1: s->x = s->y = 0; break;
    case 3: clear(s); break;
    case 7: ++s->bells; break;
    case 8:
      if (s->x) --s->x;
      else if (s->y) { --s->y; s->x = s->width - 1; }
      break;
    case 9:
      if (s->x == s->width) { s->x = 0; down(s); }
      ++s->x;
      break;
    case 10:
      if (s->x == s->width) s->x = 0;
      down(s);
      break;
    case 12: if (s->y) --s->y; break;
    case 13: s->x = 0; break;
    case 14: case 15:
      s->width = byte == 14 ? 32 : 64;
      s->height = s->width / 4;
      clear(s);
      break;
    default:
      if (byte >= 32 || byte == 0x19) {
        /* Firmware also sends LF/CR after a full row. Defer wrapping
         * until another character arrives to avoid a second advance. */
        if (s->x == s->width) { s->x = 0; down(s); }
        s->cells[s->y][s->x++] = byte;
      }
  }
}

uint8_t iskra_bosgi_dots(uint8_t code, unsigned line) {
  code &= 127;
  if (line == 0 || line > 7) return 0;
  if (code < 32) {
    /* Approximation for the service code used by Остров сокровищ. */
    static const uint8_t marker[8] = {0,0,4,14,31,14,4,0};
    return code == 0x19 ? marker[line] : 0;
  }
  unsigned bank = (code >> 5) - 1;
  unsigned address = (code & 31) * 8 + line;
  unsigned pins = bosgi_mask[bank][address];
  unsigned fifth = (bosgi_mask[3][address] >> bank) & 1;
  return 31 ^ (((pins & 1) << 4) | ((pins & 2) << 2) |
               (pins & 4) | ((pins & 8) >> 2) | fifth);
}

void iskra_screen_render(const iskra_screen *s, int cursor, uint8_t *raster) {
  memset(raster, 0, s->width * s->height * ISKRA_CELL_LINES);
  for (unsigned y = 0; y < s->height; ++y) {
    uint8_t *row = raster + y * s->width * ISKRA_CELL_LINES;
    for (unsigned x = 0; x < s->width; ++x) {
      uint8_t code = s->cells[y][x];
      if (code == 32) continue;
      for (unsigned b = 1; b <= 7; ++b)
        row[(b+1)*s->width + x] = iskra_bosgi_dots(code, b);
    }
    /* Underline position is provisional. Pending wrap has no visible cell. */
    if (cursor && s->y == y && s->x < s->width)
      row[10*s->width + s->x] = 31;
  }
}
