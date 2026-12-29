#ifndef ISKRA_UNHARVARD_H
#define ISKRA_UNHARVARD_H

#include <stdbool.h>
#include <stdint.h>

/* Program RAM fills $2000-3FFF. */
enum { ISKRA_CARD_BASE=8192, ISKRA_CARD_SIZE=8192 };

/* Caller-owned card. Zero initialization selects the monitor and locks
 * writes. The CPU image holds the monitor. Firmware is optional. */
typedef struct {
  uint8_t bytes[ISKRA_CARD_SIZE], valid[ISKRA_CARD_SIZE], low, response;
  uint16_t cursor;
  enum { UH_LOCK, UH_KEY, UH_OPEN, UH_HALF, UH_ADDR1, UH_ADDR2, UH_EXIT } state;
  bool prefix, returning, stock;
  const uint8_t *firmware, *present;
} iskra_unharvard;

/* One qualified program read. Peeking from a debugger must never clock it. */
static inline bool iskra_unharvard_call(iskra_unharvard *s, unsigned address) {
  if (s->stock) return true;
  bool pair=s->prefix;
  s->prefix=address==0x700;
  if (!address || address==0x100) {
    s->stock=!address && s->returning;
    s->returning=false;
    s->state=UH_LOCK;
  } else if (pair) {
    unsigned t=address & 255, old=s->state;
    s->state=UH_LOCK;
    s->returning=false;
    s->response=0;
    if ((address>>7)!=15) return true;
    if (t==0xf1) s->state=UH_KEY;
    else if (old==UH_KEY && t==0xf2) { s->cursor=0; s->state=UH_OPEN; }
    else if (old==UH_LOCK && t==0xf6) s->state=UH_EXIT;
    else if (old==UH_EXIT && t==0xf7) s->returning=true;
    else if (old==UH_OPEN && t>>4==8) { s->low=t&15; s->state=UH_HALF; }
    else if (old==UH_HALF && t>>4==9) {
      s->bytes[s->cursor]=(t<<4)|s->low;
      s->valid[s->cursor]=1;
      s->cursor=(s->cursor+1)&(ISKRA_CARD_SIZE-1);
      s->state=UH_OPEN;
    } else if (old==UH_OPEN && t>>4==10) { s->cursor=t&15; s->state=UH_ADDR1; }
    else if (old==UH_ADDR1 && t>>4==11) { s->cursor|=(t&15)<<4; s->state=UH_ADDR2; }
    /* Cz addresses the lower 4 KiB and Dz the upper. */
    else if (old==UH_ADDR2 && t>>5==6) { s->cursor|=(t&31)<<8; s->state=UH_OPEN; }
    else if (old==UH_OPEN && (t==0xf4 || t==0xf5)) {
      unsigned i=(s->cursor-(t==0xf5))&(ISKRA_CARD_SIZE-1);
      s->state=UH_OPEN;
      s->response=s->bytes[i];
      return s->valid[i]!=0;
    }
  } else s->response=0;
  return true;
}
#endif
