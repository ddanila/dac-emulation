#ifndef ISKRA_ANALOG_H
#define ISKRA_ANALOG_H
#include "keyboard.h"

/* Logical bus levels, decimal commands. 3.048.115 ТО tables 1–2 and
 * 3.048.114 ПС tables 4–5. Time in 100 ns ticks. Use the specified
 * upper bounds as deterministic delays, with ideal integer mV levels. */
typedef struct {
  uint8_t range, first;
  int mv, target;
  uint64_t due;
} iskra_output;

typedef struct {
  uint64_t now, next;
  int mv[32];                  /* external sources, indexed from zero */
  uint8_t loop[32];            /* 0 external, 1..4 wire to address 36..39 */
  iskra_output out[4];
  unsigned installed;          /* bit 0 ADC, bits 1..4 DACs */
  uint8_t selector;
  uint16_t sample;             /* bit 9 sign, bits 8..0 magnitude */
  bool running, held;
} iskra_analog;

static inline bool iskra_connected(const iskra_analog *b, unsigned addr) {
  if (addr==32) return b->installed&1;
  return addr>=36 && addr<=39 && (b->installed&(2u<<(addr-36)));
}

static inline unsigned iskra_quantize(int mv, unsigned scale) {
  unsigned n=(mv<0 ? 0u-(unsigned)mv : (unsigned)mv);
  n=(n+scale/2)/scale;
  return (mv<0 ? 512u : 0u) | (n>511 ? 511 : n);
}

/* Complete samples before applying a change at the same instant.
 * A pending output takes effect at its deadline, even across a long idle. */
static inline void iskra_analog_advance(iskra_analog *b, uint64_t ticks) {
  b->now+=ticks;
  if (b->running && b->next<=b->now) {
    /* 3.048.115 §7.2.7: sixteen 3 us steps after acquisition. */
    uint64_t last=b->now-(b->now-b->next)%480;
    b->next=last+480;
    if (!b->held) {
      unsigned ch=b->selector&31, link=b->loop[ch];
      int mv=b->mv[ch];
      if (link && link<=4) {
        iskra_output *o=&b->out[link-1];
        mv=o->due && last>=o->due ? o->target : o->mv;
      }
      b->sample=iskra_quantize(mv,b->selector&32 ? 10 : 1);
    }
  }
  for (unsigned i=0;i<4;i++) {
    iskra_output *o=&b->out[i];
    if (o->due && o->due<=b->now) { o->mv=o->target; o->due=0; }
  }
}

static inline iskra_reply iskra_analog_io(iskra_analog *b, unsigned addr,
                                         unsigned cmd, uint8_t value) {
  iskra_reply r={.status=-1};
  if (!iskra_connected(b,addr)) return r;
  r.status=2;
  r.valid_mask=255;
  if (cmd==0 || cmd==4) return r;
  if (addr==32) {
    switch (cmd) {
    case 1:
      b->held=b->running=false;
      b->selector=0; b->sample=0;
      break;
    case 11: {
      bool change=!b->running || ((b->selector^value)&31);
      b->selector=value&63;
      b->running=true;
      b->next=b->now+(change && !(value&32) ? 1000 : 500);
      break;
    }
    case 12:
      r.data=((b->sample>>2)&128)|((b->sample>>8)&1);
      b->held=true;
      break;
    case 14:
      r.data=(uint8_t)b->sample;
      b->held=false;
      break;
    default: r.status=0;
    }
  } else {
    iskra_output *o=&b->out[addr-36];
    switch (cmd) {
    case 1: *o=(iskra_output){0}; break;
    case 11: o->range=value&32; break;
    case 8: o->first=value&129; break;
    case 10:
      o->target=((o->first&1)*256+value)*(o->range ? 10 : 1)*(o->first&128 ? -1 : 1);
      o->due=b->now+1000;
      break;
    default: r.status=0;
    }
  }
  return r;
}
#endif
