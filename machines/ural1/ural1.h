#ifndef DAC_URAL1_H
#define DAC_URAL1_H

#include <stdbool.h>
#include <stdint.h>

enum ural1_response { URAL1_SKIP, URAL1_BLOCK, URAL1_STOP };
enum ural1_stop {
    URAL1_RUNNING, URAL1_HALT, URAL1_OVERFLOW, URAL1_UNSUPPORTED,
    URAL1_PAUSED, URAL1_ADDRESS, URAL1_INTERLOCK, URAL1_PROTECTED, URAL1_MEDIA_ERROR
};
enum ural1_output { URAL1_NONE, URAL1_PRINT, URAL1_FEED };
/* Tacts with an empty decoder, owned by the instruction that caused them. */
enum ural1_idle { URAL1_NO_IDLE, URAL1_IDLE_SKIP, URAL1_IDLE_RETRY };
enum ural1_device { URAL1_IDLE, URAL1_PUNCH, URAL1_PLAY, URAL1_RECORD };

struct ural1_zone {
    unsigned number, count;
    union {
        uint32_t halves[2048]; /* magnetic */
        uint64_t rows[2068];   /* punched intervals, including possible gap */
    };
};

struct ural1_media {
    struct ural1_zone *zones;
    unsigned count, capacity;
    bool writable;
};

struct ural1_event {
    bool done;               /* last tact of an instruction, idle ones included */
    enum ural1_idle idle;
    unsigned writes, first;  /* contiguous half cells, values in drum */
    enum ural1_output output;
    uint64_t value;
    bool listing, result, decimal, perforate, committed;
    unsigned address, instruction; /* program print line */
    uint64_t accumulator;          /* program print II, direct */
};

/* Optional observations of a single arithmetic tact. op=0 for other tacts.
   Partial sums are 43-bit S including the six extra places. Quotient samples
   precede rounding and are valid only in phases 2 and 3. */
struct ural1_arithmetic {
    unsigned op, phase;
    uint64_t operand;
    int correction;
    union {
        struct { uint64_t factor, partials[35], unrounded; } product;
        struct { uint64_t remainders[18], digits[18]; } division;
    };
};

struct ural1 {
    uint32_t drum[2048], command;
    unsigned pc, f, keys, decoder;
    enum ural1_response response;
    enum ural1_stop stop;
    uint64_t s, r;  /* raw 37-bit modified ones' complement and 36-bit direct */
    unsigned extra;
    bool omega, phi, phi_lamp;

    /* Panel switches and peripheral state. */
    bool drum_block, magnetic_block, stop_punch, stop_magnetic;
    bool address_stop, repeat, hold_command, split;
    bool panel_decimal, printer_decimal, perforate, count_groups;
    unsigned stop_address, control_address, print_mode, print_count;
    struct ural1_media punched, magnetic;
    enum ural1_device device;
    unsigned zone, progress, length; /* progress and length in drum halves */

    /* Sequencing state, retained across calls. */
    bool indexing, quotient_negative, equal_magnitudes;
    unsigned phase;
    enum ural1_idle idle; /* the next tact is idle */
    uint64_t exponent, quotient;
    bool initial, seeking;
    unsigned start, origin, original;
    uint32_t recording[2048];
};

/* Zero-initialize, load 18-bit halves into drum, set switches and fetch. */
void ural1_fetch(struct ural1 *m, unsigned entry);
struct ural1_event ural1_tact(struct ural1 *m);
struct ural1_event ural1_tact_trace(struct ural1 *m, struct ural1_arithmetic *trace);

/* Supply unused zone storage. Mount only after a successful parse. */
bool ural1_parse_tape(struct ural1_media *media, const char *text, bool magnetic);
void ural1_initial_start(struct ural1 *m);
void ural1_reset(struct ural1 *m);
void ural1_clear_phi(struct ural1 *m);
void ural1_pause(struct ural1 *m);
void ural1_resume(struct ural1 *m);
struct ural1_event ural1_step(struct ural1 *m);
void ural1_enter_command(struct ural1 *m, unsigned command);
void ural1_enter_number(struct ural1 *m, uint64_t number);
uint64_t ural1_control(const struct ural1 *m);
struct ural1_event ural1_print(struct ural1 *m);
void ural1_erase(struct ural1 *m, bool left, bool right, unsigned milliseconds);

#endif
