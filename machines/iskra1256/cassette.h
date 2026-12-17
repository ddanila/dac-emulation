#ifndef ISKRA_CASSETTE_H
#define ISKRA_CASSETTE_H

#include "crb.h"
#include <stddef.h>
#include <string.h>

/* Optional virtual clock. Travel is measured between recorded zone
 * boundaries, not in reel turns. There is no host clock dependency. */
typedef enum { ISKRA_STOP, ISKRA_FORWARD, ISKRA_REVERSE, ISKRA_WIND, ISKRA_REWIND } iskra_motion;
typedef struct {
  uint64_t elapsed_us, busy_us;
  iskra_motion motion;
  bool inserted, protected_media;
  unsigned starts, stops;
} iskra_transport;

static inline bool iskra_transport_ready(const iskra_transport *d) {
  return d->inserted && !d->busy_us;
}

static inline void iskra_transport_advance(iskra_transport *d, uint64_t us) {
  d->elapsed_us+=us;
  d->busy_us=us>=d->busy_us ? 0 : d->busy_us-us;
}

/* §3.5 and §3.21.5. Wind distance in zones at an assumed 10x speed.
 * Use the midpoint of the documented 100-300 ms release window. */
static inline bool iskra_transport_move(iskra_transport *d, iskra_motion motion, size_t zones) {
  if(!iskra_transport_ready(d) || motion>ISKRA_REWIND) return false;
  if(d->motion==motion && motion<ISKRA_WIND) return true;
  if(d->motion!=ISKRA_STOP) {
    d->busy_us=20000;
    d->stops++;
  }
  if(motion!=ISKRA_STOP) {
    d->starts++;
    if(motion>=ISKRA_WIND) {
      d->busy_us+=200000+(zones>468 ? 60000000 : zones*128000);
      motion=ISKRA_STOP;
      d->stops++;
    } else d->busy_us+=40000;
  }
  d->motion=motion;
  return true;
}

/* Logical 005-33 media. Caller supplies capacity bytes of storage. */
typedef struct {
  uint8_t *data;
  size_t capacity, length, position;
  unsigned offset;
  uint8_t buffer[256], status;
  bool writing, reading;
  iskra_transport *drive; /* NULL keeps instantaneous operation. */
} iskra_tape;

static inline bool iskra_tape_bot(const iskra_tape *t) { return !t->position; }
static inline bool iskra_tape_eot(const iskra_tape *t) { return t->position==t->length; }

/* Synchronous adapter. Account for the mechanical wait before replying
 * without inventing a conversion from CPU retirements to microseconds. */
static inline void iskra_tape_motion(iskra_tape *t, iskra_motion motion) {
  iskra_transport *d=t->drive;
  if(!d) return;
  size_t distance=motion==ISKRA_REWIND ? t->position : t->length-t->position;
  iskra_transport_move(d,motion,distance/256);
  iskra_transport_advance(d,d->busy_us);
}

static inline void iskra_tape_byte(iskra_tape *t) {
  if(t->drive) {
    iskra_transport_advance(t->drive,ISKRA_CRB_SLOTS*ISKRA_CRB_CELL_US);
    if(t->offset==256) {
      iskra_transport_advance(t->drive,ISKRA_CRB_CELL_US);
      iskra_tape_motion(t,ISKRA_STOP);
    }
  }
}

/* Logical bus replies inferred from ROM 320C, 3285, 3300.
 * A short write never replaces a zone. The firmware does its own file
 * framing, name search and program compilation. */
static inline uint8_t iskra_tape_command(iskra_tape *t, unsigned cmd, uint8_t out, uint8_t *in) {
  if (!t->data || t->position > t->length || t->length > t->capacity ||
      (t->position | t->length) % 256) return 0;
  if (t->drive && !iskra_transport_ready(t->drive)) return 0;
  switch (cmd) {
  case 0: break;
  case 1: iskra_tape_motion(t,ISKRA_STOP); t->writing = t->reading = false; t->status = 1; break;
  case 4: return t->reading && t->offset == 256 ? 1 : 2;
  case 11:
    switch (out) {
    case 0: case 8: iskra_tape_motion(t,ISKRA_STOP); t->writing = t->reading = false; break;
    case 4: case 12: break;
    case 14: case 15:
      t->writing = t->reading = false;
      iskra_tape_motion(t,out==15 ? ISKRA_REWIND : ISKRA_WIND);
      t->position = out == 15 ? 0 : t->length;
      break;
    default: return 0;
    }
    t->status = out == 4 ? 9 : 1;
    break;
  case 15: *in = t->status ? t->status : 1; break;
  case 8: case 9:
    if (t->drive && t->drive->protected_media) return 0;
    if (cmd == 8) {
      if (t->capacity - t->position < 256) return 0;
      iskra_tape_motion(t,ISKRA_FORWARD);
      t->reading = false;
      t->writing = true;
      t->offset = 0;
    }
    if (!t->writing || t->offset >= 256) return 0;
    t->buffer[t->offset++] = out;
    iskra_tape_byte(t);
    if (t->offset == 256) {
      memcpy(t->data + t->position, t->buffer, 256);
      t->position += 256;
      if (t->length < t->position) t->length = t->position;
      t->writing = false;
    }
    t->status = 1;
    break;
  case 12:
    if (iskra_tape_eot(t)) return 0;
    iskra_tape_motion(t,ISKRA_FORWARD);
    t->offset = 0;
    t->reading = true;
    t->writing = false;
    break;
  case 13:
    if (!t->reading) return 0;
    if (t->offset >= 256) { t->status = 9; return 1; }
    *in = t->data[t->position + t->offset++];
    iskra_tape_byte(t);
    if (t->offset == 256) t->position += 256;
    break;
  default: return 0;
  }
  return 2;
}

#endif
