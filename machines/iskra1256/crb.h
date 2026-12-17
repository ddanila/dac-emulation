#ifndef ISKRA_CRB_H
#define ISKRA_CRB_H

#include <stdint.h>
#include <stdbool.h>

/* 3.060.048 ТО table 3, §3.21.1. Set bits mean asserted (low) wires.
 * 1 = track one, 2 = track two, 3 = separator, 0 = idle.
 * Nine slots follow P in the drawing. Order and parity are hypotheses. */
typedef struct { bool lsb_first, odd; } iskra_crb_format;
enum { ISKRA_CRB_CELL_US=500, ISKRA_CRB_READ_US=210, ISKRA_CRB_WRITE_US=110,
       ISKRA_CRB_SKEW_US=120, ISKRA_CRB_SLOTS=10 };

static inline void iskra_crb_encode(iskra_crb_format fmt, uint8_t byte, uint8_t cells[10]) {
  unsigned parity=fmt.odd;
  cells[0]=3;
  for(unsigned i=0;i<8;i++) {
    unsigned bit=(byte>>(fmt.lsb_first ? i : 7-i))&1;
    cells[i+1]=bit ? 1 : 2;
    parity^=bit;
  }
  cells[9]=parity ? 1 : 2;
}

/* Return false without providing a guessed byte. */
static inline bool iskra_crb_decode(iskra_crb_format fmt, const uint8_t cells[10], uint8_t *byte) {
  if(cells[0]!=3) return false;
  unsigned parity=0, value=0;
  for(unsigned i=1;i<=9;i++) {
    if(cells[i]!=1 && cells[i]!=2) return false;
    unsigned bit=cells[i]==1;
    parity^=bit;
    if(i<9) value|=bit<<(fmt.lsb_first ? i-1 : 8-i);
  }
  if(parity!=fmt.odd) return false;
  *byte=(uint8_t)value;
  return true;
}
#endif
