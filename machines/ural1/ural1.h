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
    unsigned cells; /* data cells reserved on the tape, never shrinks */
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

/* All times are ns of elapsed time, all positions ns of tape travel. */
enum {
    URAL1_TACT_NS = 10000000,
    URAL1_CELL_MIN_NS = 11818181, URAL1_CELL_NS = 13000000, URAL1_CELL_MAX_NS = 14444444,
    URAL1_LINE_NS = 600000000, URAL1_PUNCH_LINE_NS = 400000000,
    URAL1_PUNCHED_LAG_NS = 50000000, URAL1_MAGNETIC_LAG_NS = 25000000,
    URAL1_LAG_MAX_NS = 1000000000,
    URAL1_COAST_CELLS = 2, URAL1_COAST_MAX_CELLS = 15
};

/* The last finished group transfer. Valid once its last tact is done. */
struct ural1_transfer {
    enum ural1_device kind;
    bool full;
    unsigned count, last;  /* words, 12-bit address in the third line */
    uint64_t cell, start, origin, zone, loop, sl, end, stop, done;
    uint64_t words[4], s, r;
    uint64_t lag;
    unsigned coast;
};

/* Microseconds each panel lamp was lit, lowest digit first, summed over the
   tacts made with it. Zero it to start again. The README lists what is
   documented and what is approximate. */
struct ural1_lamps {
    uint64_t s[37], r[36], command[18], decoder[5], counter[11], omega, phi, total;
};

struct ural1 {
    uint32_t drum[2048], command;
    unsigned pc, f, keys, decoder;
    enum ural1_response response;
    enum ural1_stop stop;
    uint64_t s, r;  /* raw 37-bit modified ones' complement and 36-bit direct,
                       see also sign */
    unsigned extra;
    bool omega, phi; /* the lamps on the panel show these */
    bool phi_latch;  /* neon in the third rack, see ural1_clear_phi */

    /* Panel switches and peripheral state. */
    bool drum_block, magnetic_block, stop_punch, stop_magnetic;
    bool address_stop, repeat, hold_command, split;
    bool panel_decimal, printer_decimal, perforate, count_groups;
    unsigned stop_address, control_address, print_mode, print_count;
    struct ural1_media punched, magnetic;
    enum ural1_device device;
    unsigned zone, progress, length; /* progress and length in drum halves */

    /* Sequencing state, retained across calls. */
    bool indexing, equal_magnitudes;
    unsigned phase;
    enum ural1_idle idle; /* the next tact is idle */
    uint64_t exponent, quotient;
    bool initial, seeking;
    unsigned start, origin, original;
    uint32_t recording[2048];

    /* Real time. Use ural1_set_timing for the three settings. */
    uint64_t elapsed;                             /* since power-on */
    uint64_t punched_position, magnetic_position; /* reduced at a transfer */
    uint64_t start_position;
    uint32_t cell_time, line_time;                /* zero until the first tact or reset */
    uint64_t printer_ready, tape_started;
    struct ural1_transfer transfer;

    /* Start lag in ns and coast in cells, punched tape first. Zero is a real
       value. Use ural1_set_tape_motion. */
    bool motion_set; /* false until the defaults or a setting are in place */
    uint32_t lag[2], coast[2];

    /* Sign trigger A1 of R, shared with S. Operations that read R take its
       sign from here, not from r. It can differ from the sign digit of S. */
    bool sign;

    unsigned r_extra; /* six places below R, filled by shifts to the right */
    bool r_sign;      /* sign register beside digit 35 of R, used by 05 */
};

/* Zero-initialize, load 18-bit halves into drum, set switches and fetch. */
void ural1_fetch(struct ural1 *m, unsigned entry);
struct ural1_event ural1_tact(struct ural1 *m);
struct ural1_event ural1_tact_trace(struct ural1 *m, struct ural1_arithmetic *trace);
/* Either observation may be NULL. Neither changes the result. */
struct ural1_event ural1_tact_lamps(struct ural1 *m, struct ural1_arithmetic *trace,
                                    struct ural1_lamps *lamps);

/* Set ns per tape cell, the position of both tapes and ns per printed line.
   Returns false and changes nothing for a cell time out of range, a zero
   line time or an unfinished transfer. */
bool ural1_set_timing(struct ural1 *m, uint32_t cell, uint64_t start, uint32_t line);

/* Set the start lag in ns and the coast in whole cells of one tape. Returns
   false and changes nothing for a value out of range or during a transfer. */
bool ural1_set_tape_motion(struct ural1 *m, bool magnetic, uint32_t lag, uint32_t coast);

/* Supply unused zone storage. Mount only after a successful parse. */
bool ural1_parse_tape(struct ural1_media *media, const char *text, bool magnetic);
void ural1_initial_start(struct ural1 *m);
void ural1_reset(struct ural1 *m);
/* The button that clears the latch. The latch records that phi occurred while
   it was not blocked, and has no effect on the machine. */
void ural1_clear_phi(struct ural1 *m);
void ural1_pause(struct ural1 *m);
void ural1_resume(struct ural1 *m);
struct ural1_event ural1_step(struct ural1 *m);
struct ural1_event ural1_step_lamps(struct ural1 *m, struct ural1_lamps *lamps);
void ural1_enter_command(struct ural1 *m, unsigned command);
void ural1_enter_number(struct ural1 *m, uint64_t number);
uint64_t ural1_control(const struct ural1 *m);
struct ural1_event ural1_print(struct ural1 *m);
void ural1_erase(struct ural1 *m, bool left, bool right, unsigned milliseconds);

#endif
