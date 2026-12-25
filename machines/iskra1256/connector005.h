#ifndef ISKRA_CONNECTOR005_H
#define ISKRA_CONNECTOR005_H
#include "drive005.h"

/* 3.060.048 ИЭ §3.11. Nominal 200 mm/s. These are positions on
 * whole cassettes only, never inferred from clipped recordings. */
static inline bool iskra_005_markers(iskra_drive005 *d,unsigned lead_mm,unsigned tail_mm) {
  if(lead_mm<400 || lead_mm>460 || tail_mm<400 || tail_mm>460 ||
     d->end<=(lead_mm+tail_mm+33)*5*P12_MS || d->motion) return false;
  d->bot=lead_mm*5*P12_MS;
  d->eot=d->end-tail_mm*5*P12_MS;
  return true;
}
static inline bool iskra_005_first_block(const iskra_drive005 *d,uint64_t position) {
  return d->bot && position>=d->bot+165*P12_MS && position<d->eot;
}

/* 5.282.310 Э3, 005-33 scan 4 and 005-36-01 scan 3. Harness-level
 * asserted signals. No 015-22 protocol or П12 command decoder here.
 * Edges on X1:6/8 are individual write strobes. Motion timings use
 * the configurable 005 transport estimates, pending external traces. */
typedef struct {
  bool select,forward,reverse,wind_forward,wind_reverse,record,play;
  unsigned strobes;
} iskra_036_pins;
typedef struct {
  bool ready,protected_media,begin,end,conflict;
  unsigned tracks,sensors;
} iskra_036_reply;

static inline iskra_036_reply iskra_036_cycle(iskra_drive005 *d,uint64_t now,iskra_036_pins p) {
  iskra_036_reply r={0};
  if(now<d->time) {r.conflict=true; return r;}
  d->time=now;
  iskra_drive_advance(d,now);
  unsigned modes=p.forward+p.reverse+p.wind_forward+p.wind_reverse;
  r.conflict=p.select && (modes>1 || p.strobes>3 ||
        (p.record && (!p.forward || p.play)) ||
        (p.play && !p.forward && !p.reverse) || (p.strobes && !p.record));
  unsigned m=0;
  if(p.select && !r.conflict) {
    if(p.wind_forward) m=14;
    if(p.wind_reverse) m=15;
    if(p.forward) m=p.record ? 4 : 12;
    if(p.reverse) m=13;
  }
  /* A held level must not restart after a limit has stopped the motor. */
  if (m && (d->markers&(iskra_back(m) ? P12_BOT : P12_EOT))) m=0;
  iskra_drive_motion(d,m);
  if(!p.select) return r;
  r.ready=(d->board.sense&P12_READY)!=0;
  r.protected_media=d->protect;
  r.begin=(d->markers&(P12_BOT|P12_START))!=0;
  r.end=(d->markers&(P12_EOT|P12_END))!=0;
  r.sensors=iskra_drive_sensors(d);
  if(!r.conflict && r.ready && !d->braking && d->motion==m && m) {
    if(p.play) r.tracks=(!!d->release[0])|(!!d->release[1]<<1);
    if(p.record && p.strobes && !d->protect) {
      d->board.write_n=3^p.strobes;
      iskra_drive_write(d);
      d->board.write_n=3;
    }
  }
  return r;
}
#endif
