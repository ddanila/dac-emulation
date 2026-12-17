#include "screen.h"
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

/* Control assignments inferred from editor sequences and Д15 test 6. */
void iskra_screen_write(iskra_screen *s, uint8_t byte) {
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
