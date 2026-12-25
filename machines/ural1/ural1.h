#ifndef DAC_URAL1_H
#define DAC_URAL1_H

#include <stdbool.h>
#include <stdint.h>

enum ural1_response { URAL1_SKIP, URAL1_BLOCK, URAL1_STOP };
enum ural1_stop { URAL1_RUNNING, URAL1_HALT, URAL1_OVERFLOW, URAL1_UNSUPPORTED };
enum ural1_output { URAL1_NONE, URAL1_PRINT, URAL1_FEED };

struct ural1_event {
    bool done;
    unsigned writes, first;  /* contiguous half cells, values in drum */
    enum ural1_output output;
    uint64_t value;
};

struct ural1 {
    uint32_t drum[2048], command;
    unsigned pc, f, keys;
    enum ural1_response response;
    enum ural1_stop stop;
    uint64_t s, r;  /* raw 37-bit modified ones' complement and 36-bit direct */
    unsigned extra;
    bool omega, phi;

    /* Sequencing state, retained across calls. */
    bool indexing, quotient_negative, equal_magnitudes;
    unsigned phase;
    uint64_t exponent, quotient;
};

/* Zero-initialize, load 18-bit halves into drum, set switches and fetch. */
void ural1_fetch(struct ural1 *m, unsigned entry);
struct ural1_event ural1_tact(struct ural1 *m);

#endif
