#ifndef ISKRA1256_FETCH_H
#define ISKRA1256_FETCH_H

#include "sequencer.h"
#include "timing.h"

/* First-period experiment with an active ROM request at reset release,
 * prompt ROM response, no blocking, other AP/stack strobes inactive. */
typedef struct {
  iskra_sequencer seq;
  iskra_timing timer;
  bool request, complete;
} iskra_fetch;

typedef enum {
  ISKRA_WAIT, ISKRA_CAPTURE, ISKRA_COUNT, ISKRA_PERIOD_EDGE, ISKRA_STOP
} iskra_event;

void iskra_fetch_start(iskra_fetch *f, bool reset_key, bool x1_30_low);
/* Stops after the first falling QC. ISKRA_STOP leaves the state untouched. */
iskra_event iskra_fetch_step(iskra_fetch *f, const uint8_t rom[ISKRA_ROM_SIZE]);
#endif
