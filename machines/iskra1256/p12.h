#ifndef ISKRA_P12_H
#define ISKRA_P12_H

#include <stdint.h>
#include <stdbool.h>

/* 3.055.146. Pin masks are in X1 order (bit 0 = bus 1).
 * Inputs 0..15 are processor calls. Other events are electrical changes.
 * Internally use positive logic for the registers, including the marker. */
enum { P12_READ=16, P12_CLOCK, P12_SENSE, P12_RESET };
enum { P12_READY=1, P12_BOT=2, P12_EOT=4, P12_MOVING=8, P12_PROTECT=16,
       P12_MARK=32, P12_START=64, P12_END=128 };
typedef struct iskra_p12_board {
  unsigned motion, request, status, sense;
  uint8_t rg1, rg2, divider, count, tracks, read_n, write_n;
  bool d6_1, d6_2, first, active;
  /* Research strap on the undriven D42.1. Logical polarity after
   * inversion. A bus reset leaves the external connection unchanged. */
  bool serial_fill;
  uint64_t now;
  void (*trace)(const struct iskra_p12_board *, unsigned, unsigned, unsigned, void *);
  void *context;
} iskra_p12_board;

static inline void iskra_p12_reset(iskra_p12_board *b) {
  b->motion=b->request=b->divider=b->count=b->tracks=0;
  b->rg1=b->rg2=0;
  b->first=b->d6_1=b->d6_2=b->active=false;
  b->status=2;
  b->write_n=b->read_n=3;
}

/* D3.4 detects overlap. D5.3 and D4.4 delimit a pulse group.
 * Shift at release, retaining a separator even if one line released early. */
static inline void iskra_p12_lines(iskra_p12_board *b, unsigned pins) {
  b->read_n=pins;
  if(b->request!=12 && b->request!=13) return;
  if(pins!=3) {
    if(b->tracks!=3) b->tracks=3 ^ pins;
    return;
  }
  if(!b->tracks) return;
  bool separator=b->tracks==3, bit=b->tracks==1;
  b->tracks=0;
  if(b->request==13 && !separator && b->count<9) {
    /* Nine serial stages. The direction mux selects a different end
     * for the service bit, without reversing the shift clock. */
    b->d6_1=b->rg1>>7; /* D41.10, net 33 */
    b->rg1=(b->rg1<<1)|bit;
    ++b->count;
    return;
  }
  b->status=separator && (b->request==12 || b->count==9) ? 2 : 3;
  if(b->request==13 && b->status==2) {
    b->rg2=b->rg1;
    b->d6_2=b->d6_1;
  }
  b->request=b->count=0;
}

/* D27 divides 10 kHz by five. First pulse at the 08 call, ten
 * empty periods, then a holding register transfer every ten periods.
 * Queue empty at handoff leaves the drive erasing until a new request. */
static inline void iskra_p12_clock(iskra_p12_board *b) {
  b->write_n=3;
  if(!b->active || ++b->divider<5) return;
  b->divider=0;
  if(b->first && b->count<10) { ++b->count; return; }
  if(b->first || b->count==10) {
    b->first=false;
    b->count=0;
    if(!b->request) { b->active=false; return; }
    b->rg2=b->rg1;
    b->request=0;
    b->status=2;
  }
  if(b->count==9) {
    b->write_n=0;
  } else {
    b->write_n=(b->rg2&1) ? 2 : 1;
    b->rg2=(b->rg2>>1) | (b->serial_fill ? 128 : 0);
  }
  ++b->count;
}

/* Table 10 motion decode. Asserted connector functions, grouped in
 * X1:1,2,7,9 then X3:4,5 order. X1:3 is selected by the CPU adapter. */
enum { P12_FWD=1, P12_REV=2, P12_ERASE=4, P12_PLAY=8, P12_FF=16, P12_RW=32 };
static inline unsigned iskra_p12_controls(unsigned motion) {
  switch(motion) {
  case 4: return P12_FWD|P12_ERASE;
  case 12: return P12_FWD|P12_PLAY;
  case 13: return P12_REV|P12_PLAY;
  case 14: return P12_FF;
  case 15: return P12_RW;
  default: return 0;
  }
}

/* D23..26. Table 11 counts from one. The ninth parallel input is
 * D6.2. Net 31 goes to bit one in reverse, bit six of F in forward. */
static inline bool iskra_p12_marker(const iskra_p12_board *b) {
  return b->motion==13 ? b->d6_2 : (b->rg2&1);
}
static inline uint8_t iskra_p12_data(const iskra_p12_board *b) {
  if(b->motion!=12) return b->rg2;
  uint8_t out=b->d6_2;
  for(unsigned i=1;i<8;i++) out|=((b->rg2>>i)&1)<<(8-i);
  return out;
}

/* Return processor MS and drive IM separately. */
static inline unsigned iskra_p12_event(iskra_p12_board *b, unsigned event, unsigned value, uint8_t *input) {
  unsigned reply=2;
  *input=0;
  switch(event) {
  case P12_RESET: case 1: iskra_p12_reset(b); break;
  case P12_SENSE:
    b->sense=value & ~P12_MARK;
    if(!(value&P12_READY) || ((value&P12_PROTECT) && b->motion==4)) {
      b->active=b->first=false;
      b->request=0;
      b->write_n=3;
      b->tracks=0;
    }
    break;
  case P12_CLOCK: iskra_p12_clock(b); break;
  case P12_READ: iskra_p12_lines(b,value); break;
  case 0: reply=(value&127)==8 ? 2 : 0; break;
  case 11:
    if(value!=b->motion || value==0 || value==8) {
      iskra_p12_reset(b);
      b->motion=value;
    }
    break;
  case 15:
    *input=b->sense | (iskra_p12_marker(b) ? P12_MARK : 0);
    break;
  case 4:
    reply=b->status;
    *input=iskra_p12_data(b);
    break;
  case 8: case 9:
    reply=1;
    if(b->request || (event==8 && b->active)) break;
    b->status=1;
    if(b->motion!=4 || (b->sense&(P12_READY|P12_PROTECT))!=P12_READY) break;
    b->rg1=value;
    b->request=event;
    if(event==8 || !b->active) {
      b->active=true;
      b->first=event==8;
      b->write_n=b->first ? 0 : 3;
      b->divider=0;
      b->count=b->first ? 0 : 10;
    }
    break;
  case 12: case 13:
    reply=1;
    if(b->request) break;
    b->status=1;
    if((b->motion!=12 && b->motion!=13) || !(b->sense&P12_READY)) break;
    b->request=event;
    b->count=b->tracks=0;
    break;
  default: reply=0;
  }
  if(b->trace) b->trace(b,event,value,(reply<<8)|*input,b->context);
  return reply;
}
#endif
