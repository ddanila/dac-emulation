#ifndef ISKRA_CASSETTE_H
#define ISKRA_CASSETTE_H

#include "crb.h"
#include "drive005.h"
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

/* Optional П12 service for a single forward block. 3.030.002 ТО §6.9,
 * tables 10 and 11. Durations count extra busy replies, not CPU cycles.
 * The first separator is frame 1. Data bytes start at frame 2. A nonzero
 * bad_frame models a misplaced separator on each read. A nonzero loss_at
 * drops ready on that transfer command (8, 9, C or D) after attachment.
 * disconnect_after cuts the bus after N answered transactions (0 disables
 * the cut). This is separate from the drive dropping its ready line. */
typedef struct {
  unsigned byte_polls, rewind_polls, bad_frame, loss_at, disconnect_after;
  bool at_beginning, protected_media;
  unsigned remaining, rewind_left, transfers, answered;
  bool rewinding, offline;
  uint8_t active, pending, data_register;
} iskra_p12;

/* Logical 005-33 media. Caller supplies capacity bytes of storage. */
typedef struct {
  uint8_t *data;
  size_t capacity, length, position;
  unsigned offset;
  uint8_t buffer[256], status;
  bool writing, reading;
  iskra_transport *drive; /* NULL keeps instantaneous operation. */
  iskra_p12 *p12; /* NULL retains the fixed-size TAP service. */
  iskra_drive005 *physical; /* Optional clocked electrical interface. */
} iskra_tape;

/* A disconnected unit cannot acknowledge even a status request. */
static inline bool iskra_tape_connected(const iskra_tape *t) {
  return !t->p12 || !t->p12->disconnect_after ||
         t->p12->answered < t->p12->disconnect_after;
}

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

/* The block length belongs to the sender. A command B carrying 00 or 08
 * stops transfer. Neither the 256-byte TAP convention nor the number of
 * bytes or checksum sent by a specific ROM enters the controller. */
static inline uint8_t iskra_p12_command(iskra_tape *t, unsigned cmd, uint8_t out, uint8_t *in) {
  iskra_p12 *p=t->p12;
  if (!t->data || t->drive || t->position>t->length || t->length>t->capacity) return 0;
  if (!iskra_tape_connected(t)) return 0;
  ++p->answered;
  switch (cmd) {
  case 0: return 2;
  case 1:
    p->at_beginning=false;
    p->rewinding=t->reading=t->writing=false;
    p->active=0;
    p->data_register=0;
    t->status=2;
    return 2;
  case 11:
    if (out!=0 && out!=4 && out!=8 && out!=12 && out!=15) return 0;
    p->rewinding=out==15;
    p->rewind_left=p->rewind_polls;
    p->at_beginning=false;
    p->active=0;
    t->status=2;
    t->writing=out==4 && !p->protected_media && !p->offline;
    t->reading=out==12 && !p->offline;
    return 2;
  case 15:
    if (p->rewinding && !p->offline) {
      if (p->rewind_left) --p->rewind_left;
      else {
        p->rewinding=false;
        p->at_beginning=true;
        t->position=0;
      }
    }
    *in=(uint8_t)((p->offline ? 0 : 1) | (p->at_beginning ? 2 : 0) |
        (p->rewinding || t->reading || t->writing ? 8 : 0) |
        (p->protected_media ? 16 : 0));
    return 2;
  case 8: case 9: case 12: case 13:
    if (p->active) return 1;
    if (++p->transfers==p->loss_at && p->loss_at) {
      p->offline=true;
      p->rewinding=t->reading=t->writing=false;
    }
    if (p->offline) return 1;
    if ((cmd<12 && !t->writing) || (cmd>=12 && !t->reading)) return 0;
    p->active=(uint8_t)cmd;
    p->pending=out;
    p->remaining=p->byte_polls;
    t->status=1;
    return 1;
  case 4:
    if (p->active && p->remaining) {
      --p->remaining;
      return 1;
    }
    if (p->active) {
      unsigned op=p->active;
      p->active=0;
      t->status=2;
      if (op==8 || op==9) {
        if (t->position==t->capacity) t->status=1;
        else {
          t->data[t->position++]=p->pending;
          t->length=t->position;
        }
      } else if (op==13 && p->bad_frame>1 && t->position==p->bad_frame-2) {
        t->status=3;
      } else if (op==12) {
        /* Missing leading separator on a malformed block. */
        if (p->bad_frame==1) t->status=3;
        else if (t->position==t->length) t->status=1;
      } else if (t->position==t->length) {
        t->status=1;
      } else {
        p->data_register=t->data[t->position++];
      }
    }
    /* Command 4 drives the data register on ИМ and status on МС.
     * Command F selected extended status only for that transaction. */
    *in=p->data_register;
    return t->status;
  default: return 0;
  }
}

/* Logical bus replies inferred from ROM 320C, 3285, 3300.
 * A short write never replaces a zone. The firmware does its own file
 * framing, name search and program compilation. */
static inline uint8_t iskra_tape_command(iskra_tape *t, unsigned cmd, uint8_t out, uint8_t *in) {
  if (t->physical) return iskra_drive_call(t->physical,cmd,out,in);
  if (t->p12) return iskra_p12_command(t, cmd, out, in);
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
