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

/* Zero keeps the original completion-time model. The tolerance experiment
 * lowers each magnitude threshold by half a step (not a calibration). */
enum iskra_adc_model { ISKRA_ADC_IDEAL, ISKRA_ADC_SAR, ISKRA_ADC_SAR_TOLERANCE };
typedef int (*iskra_voltage_fn)(void *context, unsigned channel, uint64_t tick);

typedef struct {
  uint64_t now, next;
  int mv[32];                  /* external sources, indexed from zero */
  uint8_t loop[32];            /* 0 external, 1..4 wire to address 36..39 */
  iskra_output out[4];
  unsigned installed;          /* bit 0 ADC, bits 1..4 DACs */
  uint8_t selector;
  uint16_t sample;             /* bit 9 sign, bits 8..0 magnitude */
  bool running, held;
  enum iskra_adc_model model;
  uint8_t phase, active;
  uint16_t partial, trial;
  iskra_voltage_fn voltage;
  void *context;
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

static inline int iskra_analog_level(const iskra_analog *b, unsigned ch, uint64_t at) {
  unsigned link=b->loop[ch];
  if (link && link<=4) {
    const iskra_output *o=&b->out[link-1];
    return o->due && at>=o->due ? o->target : o->mv;
  }
  return b->voltage ? b->voltage(b->context,ch,at) : b->mv[ch];
}

/* 3.048.115 ТО §§7.2.3–7.2.7, fig. 7. Events at phase ends.
 * Equality retains the bit. Phase 14 leaves the finished code stable. */
static inline void iskra_sar_step(iskra_analog *b) {
  unsigned p=b->phase;
  if (!p) {
    b->active=b->selector;
    b->partial=b->trial=0;
  } else if (p==2 || (p>=5 && p<=13)) {
    int mv=iskra_analog_level(b,b->active&31,b->next);
    if (p==2) {
      b->partial=mv<0 ? 512 : 0;
      b->trial=256;
    } else {
      unsigned magnitude=mv<0 ? 0u-(unsigned)mv : (unsigned)mv;
      unsigned scale=b->active&32 ? 10 : 1;
      unsigned threshold=b->trial*scale;
      if (b->model==ISKRA_ADC_SAR_TOLERANCE) threshold-=scale/2;
      if (magnitude>=threshold) b->partial=(b->partial&512)|b->trial;
      b->trial=p==13 ? 0 : (b->partial&511)|(4096u>>p);
    }
  } else if (p==15 && !b->held) b->sample=b->partial;
  b->phase=(p+1)&15;
  b->next+=30;
}

/* Complete samples before applying a change at the same instant.
 * A pending output takes effect at its deadline, even across a long idle. */
static inline void iskra_analog_advance(iskra_analog *b, uint64_t ticks) {
  b->now+=ticks;
  if (b->running && b->model!=ISKRA_ADC_IDEAL) {
    while (b->next<=b->now) iskra_sar_step(b);
  } else if (b->running && b->next<=b->now) {
    /* 3.048.115 §7.2.7: sixteen 3 us steps after acquisition. */
    uint64_t last=b->now-(b->now-b->next)%480;
    b->next=last+480;
    if (!b->held) {
      b->sample=iskra_quantize(iskra_analog_level(b,b->selector&31,last),b->selector&32 ? 10 : 1);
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
      b->phase=b->active=0;
      b->trial=b->partial=0;
      b->next=0;
      break;
    case 11: {
      bool change=!b->running || ((b->selector^value)&31);
      b->selector=value&63;
      /* A running SAR accepts a new selector at the next phase zero. */
      if (b->running && b->model!=ISKRA_ADC_IDEAL) break;
      b->running=true;
      b->next=b->now+(change && !(value&32) ? 1000 : 500);
      if (b->model!=ISKRA_ADC_IDEAL) b->next-=450;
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
