#ifndef ISKRA_DRIVE005_H
#define ISKRA_DRIVE005_H
#include "p12.h"
#include <stddef.h>
#include <string.h>

/* Distance is expressed in ns of nominal travel at 200 mm/s.
 * A point is a flux event, never a byte. mask 1/2 = track 1/2.
 * Caller owns sorted medium storage including spare recording capacity. */
typedef struct { uint64_t position; unsigned mask; } iskra_flux;
typedef struct {
  iskra_p12_board board;
  iskra_flux *points;
  size_t count,capacity,cursor;
  uint64_t time,origin,started,end,settle,clock,release[2],pulse_ns;
  unsigned motion, wind_speed, reel_radius_um[2];
  bool inserted,protect,overflow,braking;
  unsigned markers;
  uint64_t bot,eot; /* optional internal optical markers, zero disables */
  size_t tail;
  bool erasing;
} iskra_drive005;

#define P12_MS UINT64_C(1000000)
static inline void iskra_drive_init(iskra_drive005 *d, iskra_flux *points,size_t capacity,uint64_t end) {
  *d=(iskra_drive005){.inserted=true,.points=points,.capacity=capacity,.end=end,
    .pulse_ns=105000,.wind_speed=10,.reel_radius_um={15000,15000}};
  iskra_p12_reset(&d->board);
  d->board.sense=P12_READY;
}
static inline bool iskra_back(unsigned m) { return m==13 || m==15; }

static inline uint64_t iskra_drive_position(const iskra_drive005 *d,uint64_t when) {
  if(!d->motion || when<=d->started) return d->origin;
  uint64_t t=when-d->started, travel;
  if(d->braking) {
    if(t>20*P12_MS) t=20*P12_MS;
    travel=t-t*t/(40*P12_MS);
  } else if(d->motion>=14) travel=t*d->wind_speed;
  else travel=t<40*P12_MS ? t*t/(80*P12_MS) : t-20*P12_MS;
  if(iskra_back(d->motion)) return travel<d->origin ? d->origin-travel : 0;
  return travel<d->end-d->origin ? d->origin+travel : d->end;
}

/* Return time at a crossed medium position, including the acceleration ramp. */
static inline uint64_t iskra_drive_cross(const iskra_drive005 *d,uint64_t pos) {
  uint64_t travel=iskra_back(d->motion) ? d->origin-pos : pos-d->origin;
  if(d->motion>=14) return d->started+(travel+d->wind_speed-1)/d->wind_speed;
  if(travel>=20*P12_MS) return d->started+travel+20*P12_MS;
  uint64_t lo=0, hi=40*P12_MS;
  while(lo<hi) {
    uint64_t mid=(lo+hi)/2;
    if(mid*mid/(80*P12_MS)<travel) lo=mid+1; else hi=mid;
  }
  return d->started+lo;
}

/* X1:10 and X3:9/10. 36 marks per revolution. Fixed effective radii
 * are configurable estimates independent of optical BOT and EOT. */
static inline unsigned iskra_drive_sensors(const iskra_drive005 *d) {
  if(!d->motion) return 0;
  uint64_t pos=iskra_drive_position(d,d->board.now);
  unsigned pins=d->motion<14 && pos%312500<2000;
  for(unsigned i=0;i<2;++i) {
    uint64_t period=(uint64_t)d->reel_radius_um[i]*314159/360;
    if(period && pos%period<190000*(d->motion>=14 ? d->wind_speed : 1)) pins|=2<<i;
  }
  return pins;
}

static inline void iskra_drive_sense(iskra_drive005 *d) {
  unsigned s=d->markers | (d->protect ? P12_PROTECT : 0);
  if(d->inserted && d->board.now>=d->settle) s|=P12_READY;
  if(d->motion || d->board.now<d->settle) s|=P12_MOVING;
  if(d->board.sense!=s) {
    uint8_t ignored;
    iskra_p12_event(&d->board,P12_SENSE,s,&ignored);
  }
}

static inline size_t iskra_flux_find(const iskra_drive005 *d,uint64_t at) {
  size_t l=0,h=d->count;
  while(l<h) {
    size_t m=(l+h)/2;
    if(d->points[m].position<at) l=m+1; else h=m;
  }
  return l;
}

/* Keep the unmodified suffix at the high end of the caller's array
 * during recording. Erase only positions actually traversed. */
static inline void iskra_drive_erase(iskra_drive005 *d,uint64_t pos,bool finish) {
  if(!d->erasing) return;
  while(d->tail<d->capacity && d->points[d->tail].position<=pos) ++d->tail;
  if(finish) {
    size_t n=d->capacity-d->tail;
    memmove(d->points+d->count,d->points+d->tail,n*sizeof(*d->points));
    d->count+=n;
    d->erasing=false;
  }
}
static inline void iskra_drive_write(iskra_drive005 *d) {
  if(!d->erasing || d->board.write_n==3) return;
  uint64_t pos=iskra_drive_position(d,d->board.now);
  iskra_drive_erase(d,pos,false);
  if(pos>=d->end) return;
  if(d->count && d->points[d->count-1].position==pos) {
    d->points[d->count-1].mask|=3^d->board.write_n;
    return;
  }
  if(d->count==d->tail) { d->overflow=true; return; }
  d->points[d->count++]=(iskra_flux){pos,3^d->board.write_n};
}

static inline void iskra_drive_motion(iskra_drive005 *d,unsigned mode) {
  uint64_t now=d->board.now;
  unsigned move=iskra_p12_controls(mode) ? mode : 0;
  if(!d->inserted || now<d->settle || (move==4 && d->protect)) move=0;
  if(!move && d->braking && d->inserted) return;
  if(move==d->motion && !d->braking) return;
  d->origin=iskra_drive_position(d,now);
  d->started=now;
  iskra_drive_erase(d,d->origin,true);
  d->release[0]=d->release[1]=0;
  d->clock=0;
  if(!move && d->motion && d->motion<14 && d->inserted) {
    d->braking=true;
    return;
  }
  d->braking=false;
  d->motion=move;
  if(move) {
    d->markers=0;
    d->cursor=iskra_flux_find(d,d->origin+(move==13));
    if(move==4) {
      size_t n=d->count-d->cursor;
      d->tail=d->capacity-n;
      memmove(d->points+d->tail,d->points+d->cursor,n*sizeof(*d->points));
      d->count=d->cursor;
      d->erasing=true;
    }
  }
  iskra_drive_sense(d);
}

/* Dispatch only meaningful edges between processor calls. */
static inline void iskra_drive_interval(iskra_drive005 *d,uint64_t until) {
  iskra_p12_board *b=&d->board;
  uint8_t ignored;
  if(until<b->now) return;
  if(d->braking && until>=d->started+20*P12_MS) {
    b->now=d->started+20*P12_MS;
    d->origin=iskra_drive_position(d,b->now);
    d->braking=false;
    d->motion=0;
    iskra_drive_sense(d);
  }
  if(!d->braking && d->motion) {
    bool back=iskra_back(d->motion);
    uint64_t limit=back ? 0 : d->end;
    if(back && d->bot && d->origin>d->bot) limit=d->bot;
    if(!back && d->eot && d->origin<d->eot) limit=d->eot;
    uint64_t stop=iskra_drive_cross(d,limit);
    uint64_t last=stop<until ? stop : until;
    if(d->motion==4) {
      while(d->clock && d->clock<=last) {
        b->now=d->clock;
        iskra_p12_event(b,P12_CLOCK,0,&ignored);
        iskra_drive_write(d);
        d->clock=b->active ? b->now+100000 : 0;
      }
    } else if(d->motion<14) {
      for(;;) {
        bool have=back ? d->cursor>0 : d->cursor<d->count;
        const iskra_flux *f=have ? &d->points[d->cursor-back] : NULL;
        uint64_t event=f ? iskra_drive_cross(d,f->position) : UINT64_MAX;
        uint64_t next=event;
        for(int i=0;i<2;i++) if(d->release[i] && d->release[i]<next) next=d->release[i];
        if(next>last) break;
        b->now=next;
        for(int i=0;i<2;i++) if(d->release[i]==next) d->release[i]=0;
        if(f && next==event) {
          for(int i=0;i<2;i++) if(f->mask&(1<<i)) d->release[i]=next+d->pulse_ns;
          if(back) --d->cursor; else ++d->cursor;
        }
        unsigned pins=(!d->release[0])|((!d->release[1])<<1);
        if(pins!=b->read_n) iskra_p12_event(b,P12_READ,pins,&ignored);
      }
    }
    if(stop<=until) {
      b->now=stop;
      iskra_drive_erase(d,limit,true);
      if(d->motion>=14) d->settle=stop+200*P12_MS;
      if(d->motion==4) iskra_p12_event(b,P12_RESET,0,&ignored);
      d->markers=back ? P12_BOT : P12_EOT;
      d->motion=0;
      d->origin=limit;
      d->clock=0;
      iskra_drive_sense(d);
    }
  }
  if(d->settle && until>=d->settle) {
    if(b->now<d->settle) b->now=d->settle;
    d->settle=0;
    iskra_drive_sense(d);
  }
  b->now=until;
}
/* The endpoints of a file need not be optical marks. Subdivide the
 * event interval when passing a mark on the way out of the leader. */
static inline void iskra_drive_advance(iskra_drive005 *d,uint64_t until) {
  if(d->motion && !d->braking) {
    bool back=iskra_back(d->motion);
    uint64_t pass=back ? d->eot : d->bot;
    if(pass && (back ? d->origin>pass : d->origin<pass)) {
      uint64_t at=iskra_drive_cross(d,pass);
      if(d->board.now<at && at<=until) {
        iskra_drive_interval(d,at);
        d->markers|=back ? P12_END : P12_START;
        iskra_drive_sense(d);
      }
    }
  }
  iskra_drive_interval(d,until);
}
static inline void iskra_drive_insert(iskra_drive005 *d,bool inserted,bool protect) {
  iskra_drive_advance(d,d->time);
  if(!inserted) d->markers=0;
  d->inserted=inserted;
  d->protect=protect;
  if(!inserted || (protect && d->motion==4)) iskra_drive_motion(d,0);
  iskra_drive_sense(d);
}

static inline unsigned iskra_drive_call(iskra_drive005 *d,unsigned cmd,unsigned out,uint8_t *input) {
  iskra_drive_advance(d,d->time);
  if(cmd==1 || cmd==11) {
    d->markers=0;
    iskra_drive_motion(d,cmd==1 ? 0 : out);
    iskra_drive_sense(d);
  }

  unsigned reply=iskra_p12_event(&d->board,cmd,out,input);
  if(cmd==8 || cmd==9) {
    if(d->erasing && !d->clock && d->board.active) {
      iskra_drive_write(d);
      d->clock=d->time+100000;
    }
  }
  return reply;
}
#endif
