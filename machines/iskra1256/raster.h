#ifndef ISKRA_RASTER_H
#define ISKRA_RASTER_H
#include "screen.h"
#include <stdbool.h>

/* Isolated timing hypotheses for 5.104.144 and album 932 5.104.068.
 * 80 groups of 8 clocks, external 50 Hz reference sampled at line ends.
 * The beam origin, porches and divider interpretation are experimental. */
typedef enum { ISKRA_BOSGI_144, ISKRA_BOSI_068 } iskra_crt_variant;
typedef struct {
  unsigned dot, line, residue;
  iskra_crt_variant variant;
  bool enlarged;
} iskra_beam;

typedef struct {
  unsigned address, scan, column;
  bool visible, fetch, pixel;
} iskra_video;

static inline unsigned iskra_crt_hz(iskra_crt_variant variant) {
  return variant==ISKRA_BOSI_068 ? 10000000u : 9000000u;
}

static inline bool iskra_beam_tick(iskra_beam *b) {
  if(++b->dot!=640) return false;
  b->dot=0;
  ++b->line;
  b->residue+=640;
  unsigned period=iskra_crt_hz(b->variant)/50;
  if(b->residue<period) return false;
  b->residue-=period;
  b->line=0;
  return true;
}

/* Mode is latched at frame start by the caller. Active window first.
 * Fixed RAM stride, double both dimensions on a 32-column screen. */
static inline iskra_video iskra_video_at(const iskra_beam *b,const iskra_screen *s,bool cursor) {
  iskra_video v={0};
  if(b->dot>=512 || b->line>=256) return v;
  unsigned x=b->dot>>b->enlarged, y=b->line>>b->enlarged;
  unsigned row=y/16,col=x/8;
  v.visible=true;
  v.address=row*64+col;
  v.scan=y%16;
  v.column=x%8;
  v.fetch=b->dot%(8u<<b->enlarged)==0;
  if(v.column<5) {
    unsigned dots=iskra_bosgi_dots(s->cells[row][col],v.scan ? v.scan-1 : 0);
    v.pixel=(cursor && v.scan==10 && row==s->y && col==s->x) ||
            (dots & (16u>>v.column));
  }
  return v;
}
#endif
