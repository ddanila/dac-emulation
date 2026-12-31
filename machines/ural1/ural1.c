#include "ural1.h"
#include <stddef.h>

#define BIT(n) (UINT64_C(1) << (n))
#define SIGN BIT(35)
#define MAG (SIGN - 1)
#define WORD (BIT(36) - 1)
#define MAIN (BIT(37) - 1)
#define ACC (BIT(43) - 1)

static uint64_t direct(uint64_t s)
{
    return s >> 36 ? SIGN | (~s & MAG) : s & MAG;
}

static uint64_t encoded(uint64_t word)
{
    uint64_t a = (word & MAG) << 6;
    return word & SIGN ? ACC ^ a : a;
}

static void latch(struct ural1 *m, uint64_t a)
{
    m->s = a >> 6;
    m->extra = a & 077;
    m->omega = m->sign = m->s >> 36;
}

/* Digits of S in direct code. The sign trigger, not the sign digit of S,
   inverts them (figs. 8.17, 8.19). */
static uint64_t digits_of(const struct ural1 *m)
{
    return (m->sign ? ~m->s : m->s) & MAG;
}

/* S to R in 04, 06, 12, 13 and 14 (fig. 8.17). */
static uint64_t operand_s(const struct ural1 *m)
{
    return digits_of(m) | (m->sign ? SIGN : 0);
}

/* S to the drum or printer. The sign is the overflow digit (T99 p. 93). */
static uint64_t output_s(const struct ural1 *m)
{
    return digits_of(m) | (m->s & SIGN);
}

static uint64_t operand_r(const struct ural1 *m)
{
    return (m->r & MAG) | (m->sign ? SIGN : 0);
}

/* A reset of R also clears the places at both ends of its shift chain. */
static void clear_r_ends(struct ural1 *m)
{
    m->r_extra = 0;
    m->r_sign = false;
}

static void transfer(struct ural1 *m, uint64_t word)
{
    m->r = word;
    clear_r_ends(m);
    latch(m, encoded(word));
}

/* R and its six extra places shift as one chain (T97 p. 91, fig. 8.61 T210).
   Then all of it goes to S, inverted for a negative word (T100 p. 94).
   The sign register moves into digit 35, but keeps the sign if nothing
   shifts (T157-158, T89). */
static void shift_right(struct ural1 *m, uint64_t word, unsigned places)
{
    uint64_t chain = (word << 6 | m->r_extra) >> places;
    m->r = chain >> 6;
    m->r_extra = chain & 077;
    m->r_sign = !places && (word & SIGN);
    latch(m, encoded(m->r) ^ m->r_extra);
}

/* T127: end-around carry enters the extra adder, not position 1 of S. */
static uint64_t add(uint64_t a, uint64_t b)
{
    uint64_t sum = a + b;
    return (sum & ACC) + (sum >> 43);
}

static bool excess(uint64_t s)
{
    return ((s >> 36) ^ (s >> 35)) & 1;
}

/* Technical description II, pp. 41–42, 127–129. Each shift loses
   the lowest bit of the register including its six additional places. */
static uint64_t product_step(uint64_t sum, uint64_t *reg, bool negative, bool take)
{
    uint64_t part = *reg;
    part >>= 1;
    *reg = part;
    return take ? add(sum, negative ? ACC ^ part : part) : sum;
}

static uint64_t round_product(uint64_t sum)
{
    bool minus = sum >> 42;
    uint64_t magnitude = minus ? ACC ^ sum : sum;
    magnitude = (magnitude + 040) & ~UINT64_C(077);
    return minus ? ACC ^ magnitude : magnitude;
}

static void multiply(struct ural1 *m, uint64_t x, bool accumulate,
                     struct ural1_arithmetic *trace)
{
    uint64_t y = accumulate ? operand_r(m) : operand_s(m);
    uint64_t sum = accumulate ? (m->s << 6) | m->extra : 0;
    /* Only 05 takes the extra places of R. S to R copies none (T98 p. 92).
       The first shift moves the sign register into digit 35 (T139 p. 127). */
    uint64_t factor = (y & MAG) << 6;
    if (accumulate)
        factor |= (m->r_sign ? BIT(41) : 0) | m->r_extra;
    uint64_t part = factor;
    bool negative = (x ^ y) & SIGN;
    for (unsigned i = 0; i < 35; ++i) {
        sum = product_step(sum, &part, negative, x & BIT(34 - i));
        if (trace)
            trace->product.partials[i] = sum;
    }
#ifdef DAC_URAL1_EXACT_PRODUCT
    /* Comparison build only. Keep all fractional places through
       accumulation, then take the six guards from the final magnitude.
       Preserve the normal signed-zero conventions on exact cancellation. */
    __int128 total = (__int128)factor * (x & MAG);
    if (negative)
        total = -total;
    if (accumulate) {
        uint64_t raw = (m->s << 6) | m->extra;
        __int128 addend = (__int128)(m->s >> 36 ? ACC ^ raw : raw) << 35;
        total += m->s >> 36 ? -addend : addend;
    }
    if (total)
        sum = total < 0 ? ACC ^ (uint64_t)(-total >> 35) : (uint64_t)(total >> 35);
    else if ((x & MAG) && factor)
        sum = ACC;
#endif
    if (trace) {
        trace->product.factor = y;
        trace->product.unrounded = sum;
        trace->correction = (int)((sum >> 5) & 1) - (int)(sum >> 42);
    }
    /* Omega, A1 and phi of a positive sum are read before the carry of the
       rounding arrives (T76, T214, T216). A negative one is rounded at I4. */
    uint64_t rounded = round_product(sum), seen = sum >> 42 ? rounded : sum;
    latch(m, rounded);
    m->omega = m->sign = seen >> 42;
    m->phi = accumulate && excess(seen >> 6);
    m->r = 0;
    clear_r_ends(m);
}

/* T142: subtract the divisor magnitude from a positive dividend,
   add it to a negative dividend. The divisor sign selects quotient
   digits, never for the direction of the remainder update. */
static bool divide(struct ural1 *m, uint64_t x, struct ural1_arithmetic *trace)
{
    if (!m->phase) {
        bool negative = m->s >> 36;
        uint64_t a = (m->s << 6) | m->extra;
        uint64_t divisor = (x & MAG) << 6;
        m->r = x;
        clear_r_ends(m);
        m->quotient = 0;
        latch(m, add(a, negative ? divisor : ACC ^ divisor));
        m->omega = false;
        m->sign = x & SIGN;
        m->phi = negative == (bool)(m->s >> 36);
        /* 37 places, without the extra ones (fig. 8.19). */
        m->equal_magnitudes = m->s == MAIN;
    } else if (m->phase < 3) {
        /* T102, T147: the 37-bit remainder and 36-bit quotient now
           shift separately. The latter occupies extra and a 30-bit
           shift register. Each digit precedes the next addition. */
        uint64_t d = m->r & MAG;
        bool divisor_sign = m->r & SIGN;
        for (unsigned i = 0; i < 18; ++i) {
            uint64_t twice = ((m->s << 1) & MAIN) | (m->s >> 36);
            bool sign = twice >> 36;
            m->quotient = (m->quotient << 1) | (sign == divisor_sign);
            uint64_t sum = twice + (sign ? d : MAIN ^ d);
            m->s = (sum & MAIN) + (sum >> 37);
            if (trace) {
                trace->division.remainders[i] = m->s;
                trace->division.digits[i] = m->quotient;
            }
        }
        if (m->phase == 2) {
            /* T85, T149: one last digit without a shift. */
            if ((m->s >> 36) == divisor_sign) {
                m->quotient = (m->quotient + 1) & WORD;
                if (trace)
                    trace->correction = 1;
            }
            if (m->equal_magnitudes && !divisor_sign)
                m->phi = !m->phi;
        }
        m->extra = (m->quotient >> 30) & 077;
    } else {
        /* T149, T151: copy bit 36 into 37, toggle 37 on overflow and
           decrement a negative quotient without end-around carry. Omega and
           A1 take the sign before that, which matters for 0 / 0. */
        uint64_t q = m->quotient;
        bool negative = (bool)(q & SIGN) != m->phi;
        latch(m, negative ? ((q | BIT(36)) << 6) - 1 : q << 6);
        m->omega = m->sign = negative;
        m->phi |= m->equal_magnitudes;
        m->r = 0;
        return true;
    }
    ++m->phase;
    return false;
}

static void store(struct ural1 *m, struct ural1_event *e, unsigned addr, bool full)
{
    if (m->drum_block)
        return;
    uint64_t value = output_s(m);
    e->first = addr;
    e->writes = full ? 2 : 1;
    /* An odd full address writes the low half (B565 p. 25). */
    if ((addr & 1) && (m->command & 04000))
        m->drum[addr] = value & 0777777;
    else
        m->drum[addr] = value >> 18;
    if (full)
        m->drum[addr+1] = value & 0777777;
}

/* T166-167, fig. 8.27. First tact of 15. */
static void normalize(struct ural1 *m)
{
    uint64_t digits = digits_of(m);
    m->omega = false;
    clear_r_ends(m);
    if (excess(m->s)) {
        /* The lost digit stays in the highest extra place (T66 p. 63). */
        m->r_extra = (digits & 1) << 5;
        digits = digits >> 1 | BIT(34);
        uint64_t a = digits << 6 | m->r_extra;
        if (m->sign)
            a ^= ACC;
        m->s = a >> 6;
        m->extra = a & 077;
        m->exponent = BIT(18);
    } else {
        /* A digit that differs from A1 comes up within 35 places, or never. */
        m->exponent = SIGN;
        for (unsigned i = 0; i < 35 && (m->s >> 34 & 1) == m->sign; ++i) {
            m->s = (m->s << 1 & MAIN) | m->s >> 36;
            m->exponent += BIT(18);
        }
        if (!digits) {
            m->omega = true;
            m->exponent = SIGN;
        }
    }
    m->r = digits | (m->sign ? SIGN : 0);
    m->phase = 1;
}

static void fetch(struct ural1 *m, unsigned pc, uint32_t modifier)
{
    m->pc = pc & 03777;
    uint32_t cmd = m->drum[m->pc] + modifier;
    while (cmd >> 18)
        cmd = (cmd & 0777777) + (cmd >> 18);
    if ((cmd & 0400000) && m->indexing)
        cmd -= ~m->f & 03777;
    m->command = cmd & 0777777;
}

/* A write disturbs the read amplifiers while the next few drum positions
   pass. The limit of 27 positions is an estimate from the approximate
   100 us of the blocking circuit (B436, B437). */
static bool disturbed(unsigned stored, unsigned fetched)
{
    int d = (int)(stored >> 1 & 511) - (int)(fetched >> 1 & 511);
    return (d >= 0 && d <= 27) || d <= -491;
}

/* Real time. The rules cite the technical description, volumes II (T) and
   III (B), and Yushchenko (Y). Divisions round down. */
#define TACT ((uint64_t)URAL1_TACT_NS)

/* T14, B55. Time of a drum pulse, numbered from 1 through 2048 a turn. */
static uint64_t pulse_time(uint64_t pulse)
{
    uint64_t zone = (pulse - 1) / 512;
    return zone / 4 * TACT + 338000 + zone % 4 * 1901000 +
           ((pulse - 1) % 512 + 1) * 1873000 / 512;
}

/* B226-227, B241-242. The first of the four pulses B1 (Cyrillic) of a drum
   access, given as the number of the drum pulse at its trailing edge. It
   begins at or after the given time. One comes in each zone and lasts 128
   pulses by count. The time must lie after the first turn. */
static uint64_t drum_access(uint64_t from, unsigned address)
{
    uint64_t pulse = from / TACT * 2048 + 512 - ((address & 01777) >> 1);
    for (unsigned i = 0; i < 5 && pulse_time(pulse - 128) < from; ++i)
        pulse += 512;
    return pulse;
}

/* B370, B420. The first C4 pulse after a drum access steps the address. */
static uint64_t address_step(uint64_t after)
{
    uint64_t phase = after % TACT;
    unsigned zone = phase < 320000 ? 0 : (phase - 320000) / 1901000 + 1;
    return after - phase + (zone < 4 ? 320000 + zone * UINT64_C(1901000) : TACT + 320000);
}

/* Trailing edge of the first C120 pulse with a later leading edge. */
static uint64_t c120_end(uint64_t after)
{
    uint64_t phase = after % TACT, lead;
    if (phase < 28000)
        lead = 28000;
    else if (phase < 178000)
        lead = 178000;
    else if (phase < 328000)
        lead = 328000;
    else
        lead = 328000 + ((phase - 328000) / 190000 + 1) * 190000;
    if (lead > 9828000)
        lead = TACT + 28000;
    return after - phase + lead + 120000;
}

/* B264-269, B379, B518 fig. 10.6. The part of a word that four punched rows
   bring to R before the end. */
static uint64_t punched_rows(uint64_t word, bool full, uint64_t cell, uint64_t t, uint64_t end)
{
    static const uint64_t bits[2][4] = {
        {0, UINT64_C(0444444000000), UINT64_C(0222222000000), UINT64_C(0111111000000)},
        {UINT64_C(0x444444444), UINT64_C(0xa22222222),
         UINT64_C(0x111111111), UINT64_C(0x088888888)}
    };
    uint64_t r = 0;
    for (unsigned i = 0; i < 4; ++i) {
        uint64_t signal_end = cell + t / 8 + i * t / 4 + 200000;
        /* Here the trailing edge of C120 must be later, not the leading one. */
        if (c120_end(signal_end - 120000) + 170000 < end)
            r |= word & bits[full][i];
    }
    return r;
}

/* B285-291. The same for twelve magnetic rows. M3 moves each three rows to R
   until the tape stops, but no row enters after the end. */
static uint64_t magnetic_rows(uint64_t word, uint64_t cell, uint64_t t,
                              uint64_t end, uint64_t stop)
{
    uint64_t r = 0;
    for (unsigned i = 0; i < 12; ++i) {
        uint64_t m3 = cell + (i / 3 * 3 + 2) * t / 12 + 500000;
        if (cell + i * t / 12 + 180000 < end && m3 < stop)
            r |= word & (UINT64_C(0700000000000) >> 3 * i);
    }
    return r;
}

static void default_timing(struct ural1 *m)
{
    if (!m->cell_time)
        m->cell_time = URAL1_CELL_NS;
    if (!m->line_time)
        m->line_time = URAL1_LINE_NS;
    if (!m->motion_set) {
        m->lag[0] = URAL1_PUNCHED_LAG_NS;
        m->lag[1] = URAL1_MAGNETIC_LAG_NS;
        m->coast[0] = m->coast[1] = URAL1_COAST_CELLS;
        m->motion_set = true;
    }
}

bool ural1_set_tape_motion(struct ural1 *m, bool magnetic, uint32_t lag, uint32_t coast)
{
    if (lag > URAL1_LAG_MAX_NS || coast > URAL1_COAST_MAX_CELLS || m->device)
        return false;
    default_timing(m); /* the other tape keeps its values */
    m->lag[magnetic] = lag;
    m->coast[magnetic] = coast;
    return true;
}

bool ural1_set_timing(struct ural1 *m, uint32_t cell, uint64_t start, uint32_t line)
{
    if (cell < URAL1_CELL_MIN_NS || cell > URAL1_CELL_MAX_NS || !line || m->device)
        return false;
    m->cell_time = cell;
    m->line_time = line;
    m->start_position = m->punched_position = m->magnetic_position = start;
    return true;
}

/* B328-329. Whole tacts pass until the previous line is finished. The tact
   of the command itself is already in the elapsed time. */
static void start_line(struct ural1 *m)
{
    uint64_t now = m->elapsed - TACT;
    if (m->printer_ready > now)
        now += (m->printer_ready - now + TACT - 1) / TACT * TACT;
    m->printer_ready = now + m->line_time;
    m->elapsed = now + TACT;
}

/* Last tact of an instruction. Base is what the command register already
   holds when the fetched command is added to it. */
static void complete(struct ural1 *m, struct ural1_event *e, unsigned pc, uint32_t base)
{
    if (m->print_mode) {
        e->listing = true;
        e->address = m->origin;
        e->instruction = m->original;
        e->result = m->print_mode == 2;
        e->accumulator = output_s(m);
        e->perforate = m->perforate;
    }
    m->phase = 0;
    fetch(m, pc, base);
    if (!m->stop && m->address_stop && m->pc == m->stop_address)
        m->stop = URAL1_ADDRESS;
    e->done = true;
}

void ural1_fetch(struct ural1 *m, unsigned entry)
{
    m->phase = 0;
    m->idle = URAL1_NO_IDLE;
    fetch(m, entry, 0);
    if (!m->stop && m->address_stop && m->pc == m->stop_address)
        m->stop = URAL1_ADDRESS;
}

/* B433, B326: eleven ones clear all twelve bits and end indexing. */
static void end_loop(struct ural1 *m)
{
    if ((m->f & 03777) == 03777) {
        m->f = 0;
        m->indexing = false;
    }
}

static struct ural1_zone *find_zone(struct ural1_media *media, unsigned number)
{
    for (unsigned i = 0; i < media->count; ++i)
        if (media->zones[i].number == number)
            return &media->zones[i];
    return 0;
}

static struct ural1_zone *new_zone(struct ural1_media *media, unsigned number)
{
    if (media->count >= media->capacity || find_zone(media, number))
        return 0;
    struct ural1_zone *z = &media->zones[media->count++];
    z->number = number;
    z->count = z->cells = 0;
    return z;
}

static bool digits(const char *p, unsigned n, unsigned bits, uint64_t *value)
{
    *value = 0;
    for (unsigned i = 0; i < n; ++i) {
        unsigned d = p[i] - '0';
        if (d >= (1u << bits) || d > 9)
            return false;
        *value = (*value << bits) | d;
    }
    return true;
}

/* UPT carries the marker and ten tracks. Decode only on transfer: the
   31 address selects six octal tracks or the complete decimal interval. */
static unsigned octal_tracks(uint64_t row)
{
    unsigned half = 0;
    for (unsigned i = 0; i < 6; ++i)
        half |= ((row >> (12 + 4*i)) & 7) << (3*i);
    return half;
}

static uint64_t decimal_tracks(uint64_t row)
{
    return ((row >> 1) & MAG) | (row & BIT(38) ? SIGN : 0);
}

bool ural1_parse_tape(struct ural1_media *media, const char *text, bool magnetic)
{
    if (!media || !media->zones || !text)
        return false;
    media->count = 0;
    struct ural1_zone *z = 0;
    unsigned header = 0;
    while (*text) {
        const char *p = text;
        while (*text && *text != '\n' && *text != '\r')
            ++text;
        unsigned n = text - p;
        while (*text == '\n' || *text == '\r')
            ++text;
        if (!n || *p == '#')
            continue;
        uint64_t v;
        if (magnetic) {
            if (n == 9 && p[0] == 'z' && p[1] == 'o' && p[2] == 'n' &&
                p[3] == 'e' && p[4] == ' ') {
                if ((z && !z->count) || !digits(p+5, 4, 3, &v) || (v & ~01177u))
                    return false;
                z = new_zone(media, v);
                if (!z)
                    return false;
            } else {
                if (!z || (n != 6 && n != 12) || !digits(p, n, 3, &v) ||
                    z->count + n/6 > 2048)
                    return false;
                if (n == 12)
                    z->halves[z->count++] = v >> 18;
                z->halves[z->count++] = v & 0777777;
                ++z->cells;
            }
        } else {
            if (n != 11 || p[0] != '8' || !digits(p+1, 10, 4, &v))
                return false;
            if (header) {
                if (header == 3) {
                    unsigned number = octal_tracks(v) >> 6;
                    if (number < 2 || (v & ~UINT64_C(0x17700000)))
                        return false;
                    z = new_zone(media, number);
                    if (!z)
                        return false;
                } else if (v) {
                    return false;
                }
                --header;
            } else if (v == UINT64_C(0x2000200000)) {
                if (z && !z->count)
                    return false;
                header = 4;
            } else {
                if (!z || z->count == 2068)
                    return false;
                z->rows[z->count++] = v;
                ++z->cells;
            }
        }
    }
    return !header && z && z->count;
}

static bool interlocked(const struct ural1 *m)
{
    return m->device == URAL1_PUNCH ? m->stop_punch : m->stop_magnetic;
}

static void select_zone(struct ural1 *m, unsigned selector)
{
    m->zone = selector & 07777;
    m->progress = m->length = 0;
    switch ((selector >> 12) & 037) {
    case 1: m->device = URAL1_PUNCH; break;
    case 2: m->device = URAL1_PLAY; break;
    case 3: m->device = URAL1_RECORD; break;
    default: m->stop = URAL1_UNSUPPORTED; return;
    }
    m->seeking = true;
    if (interlocked(m))
        m->stop = URAL1_INTERLOCK;
}

void ural1_initial_start(struct ural1 *m)
{
    ural1_reset(m);
    m->stop = URAL1_RUNNING;
    m->initial = true;
    m->origin = 0;
    m->decoder = 031;
    m->original = 0310002;
    m->start = 2;
    m->pc = 1;
    m->command = 2;  /* M106, during initial zone search */
    select_zone(m, 0010002);
}

/* Cells of a zone besides its data. Half of the gap between zones stands on
   each side, so no number is just before the heads at rest (B512). The empty
   cells follow the number. On magnetic tape they hold the start punch, and
   the second SL comes with the first word (B500, fig. 13.9 at B378). */
static const struct layout { unsigned before, number, empty, after; }
    punched_layout = {8, 3, 2, 7},      /* B261, B357 */
    magnetic_layout = {15, 5, 7, 15};   /* B500 */

static const struct layout *layout(bool punch)
{
    return punch ? &punched_layout : &magnetic_layout;
}

static uint64_t zone_length(const struct ural1 *m, const struct ural1_zone *z, bool punch)
{
    unsigned held = punch ? z->count : (z->count + 1) / 2;
    const struct layout *l = layout(punch);
    unsigned data = held > z->cells ? held : z->cells;
    return (uint64_t)(l->before + l->number + l->empty + data + l->after) * m->cell_time;
}

/* Travel to a zone past all zones with lower numbers. */
static uint64_t zone_start(const struct ural1 *m, const struct ural1_media *media,
                           bool punch, unsigned number)
{
    uint64_t sum = 0;
    for (unsigned i = 0; i < media->count; ++i)
        if (media->zones[i].number < number)
            sum += zone_length(m, &media->zones[i], punch);
    return sum;
}

static uint64_t tape_loop(const struct ural1 *m, const struct ural1_media *media, bool punch)
{
    return zone_start(m, media, punch, 010000);
}

/* The number of the zone at the position, which becomes an offset in it.
   A blank tape gives 010000 and keeps the position. */
static unsigned leave_zone(const struct ural1 *m, const struct ural1_media *media,
                           bool punch, uint64_t *position)
{
    uint64_t loop = tape_loop(m, media, punch);
    if (loop)
        *position %= loop;
    for (unsigned i = 0; i < media->count; ++i) {
        const struct ural1_zone *z = &media->zones[i];
        uint64_t start = zone_start(m, media, punch, z->number);
        if (*position >= start && *position - start < zone_length(m, z, punch)) {
            *position -= start;
            return z->number;
        }
    }
    return 010000;
}

/* A word of the zone, counted from 0, as it stands complete in R. */
static uint64_t tape_word(const struct ural1_zone *z, bool punch, bool full, unsigned i)
{
    if (punch) {
        if (i >= z->count)
            return 0;
        return full ? decimal_tracks(z->rows[i]) : (uint64_t)octal_tracks(z->rows[i]) << 18;
    }
    unsigned half = full ? 2 * i : i;
    uint64_t word = half < z->count ? (uint64_t)z->halves[half] << 18 : 0;
    return full && half + 1 < z->count ? word | z->halves[half+1] : word;
}

/* The same for a drum word. An odd full address gives a half (B244). */
static uint64_t drum_word(const struct ural1 *m, bool full, unsigned address)
{
    uint64_t word = (uint64_t)m->drum[address & 03777] << 18;
    return full && !(address & 1) ? word | m->drum[(address + 1) & 03777] : word;
}

/* B371. Each drum zone gives R nine bits of a recorded word, zone 0 the
   highest. A half word lies in two zones and takes the upper places. So
   does the odd half read for an odd full address. */
static uint64_t recorded_group(uint64_t word, bool full, unsigned address, unsigned zone)
{
    if (!full || (address & 1)) {
        if (zone / 2 != (address & 1))
            return 0;
        zone %= 2;
    }
    return word & (UINT64_C(0777000000000) >> 9 * zone);
}

/* B370-371. S is what R collected between the last two SL, R what came after.
   On the same C120 pulse the SL acts first and the group enters the clear R.
   A slow drum access can bring groups of a word after the next SL. Groups of
   words before the last recorded one are too old to matter. */
static void recorded_registers(struct ural1_transfer *t, bool late)
{
    uint64_t act = c120_end(t->sl + late * t->cell);
    uint64_t previous = c120_end(t->sl + late * t->cell - t->cell);
    t->s = t->r = 0;
    for (unsigned k = 0; k < 3; ++k) {
        unsigned address = t->last + (k << t->full);
        uint64_t pulse = drum_access(t->sl - (2 - k) * t->cell + 300000, address);
        for (unsigned i = 0; i < 4; ++i, pulse += 512) {
            uint64_t entry = c120_end(pulse_time(pulse));
            uint64_t group = recorded_group(t->words[k], t->full, address,
                                            (pulse - 1) / 512 % 4);
            if (entry >= act)
                t->r |= group;
            else if (entry >= previous)
                t->s |= group;
        }
    }
}

/* S and R after the end signal. With a late end one more SL has come.
   first is the start of the cell after the last word. */
static void final_registers(struct ural1 *m, uint64_t first, bool late)
{
    struct ural1_transfer *t = &m->transfer;
    uint64_t cell = first + late * t->cell;
    if (t->kind == URAL1_RECORD) {
        recorded_registers(t, late);
    } else {
        t->s = t->words[late];
        t->r = t->kind == URAL1_PUNCH
            ? punched_rows(t->words[1+late], t->full, cell, t->cell, t->end)
            : magnetic_rows(t->words[1+late], cell, t->cell, t->end, t->stop);
    }
    /* T174 p. 157. S gets direct code with the sign in the overflow digit.
       A1 is zero (T105 p. 99). The rules do not mention omega. It stays. */
    m->s = t->s;
    m->extra = 0;
    m->sign = false;
    /* The sign register takes the sign that arrives in R (T95 p. 90). */
    clear_r_ends(m);
    m->r = t->r;
    m->r_sign = t->r & SIGN;
}

/* B370-380. Replace the tacts counted for a finished group by its real time.
   The position is an offset in the zone with the given number. */
static void time_transfer(struct ural1 *m, const struct ural1_media *media,
                          const struct ural1_zone *z, unsigned within, uint64_t *position)
{
    struct ural1_transfer *t = &m->transfer;
    const struct layout *l = layout(m->device == URAL1_PUNCH);
    bool punch = m->device == URAL1_PUNCH, record = m->device == URAL1_RECORD;
    t->kind = m->device;
    t->full = m->start & 04000;
    t->count = m->length >> t->full;
    /* The displayed end of a recording is four ahead. */
    t->last = (m->command & 04000) | ((m->command - (record ? 4 : 0)) & 03777);
    t->cell = m->cell_time;
    t->lag = m->lag[!punch];
    t->coast = m->coast[!punch];
    t->loop = tape_loop(m, media, punch);
    if (within < 010000)
        *position += zone_start(m, media, punch, within);
    t->origin = *position % t->loop;
    t->zone = zone_start(m, media, punch, z->number) + l->before * t->cell;
    if (t->zone < t->origin)
        t->zone += t->loop;
    /* The tape stands for the lag, then moves at full speed (B272, B274). */
    uint64_t moving = m->tape_started + t->lag;
    uint64_t first = moving + t->zone - t->origin +
                     (l->number + l->empty + t->count) * t->cell;
    t->sl = first + (punch ? 0 : 30000);
    /* A recording reads two more words (B370). */
    uint64_t pulse = drum_access(t->sl + 300000, t->last + (record ? 2 << t->full : 0));
    t->end = address_step(pulse_time(pulse + 3 * 512));
    t->stop = (t->end / TACT + 1) * TACT;
    t->done = t->stop + TACT;
    for (unsigned i = 0; i < 4; ++i)
        t->words[i] = record ? drum_word(m, t->full, t->last + (i << t->full))
                             : tape_word(z, punch, t->full, t->count - 1 + i);
    final_registers(m, first, t->sl + t->cell < t->end);
    /* The coast (B507, B510) takes no machine time. */
    *position = (t->origin + t->stop - moving + t->coast * t->cell) % t->loop;
    m->elapsed = t->done;
}

/* M139–142. One logical search and one data item per following tact. The
   last tact sets the real time and registers. */
static bool group_tact(struct ural1 *m, struct ural1_event *e)
{
    bool punch = m->device == URAL1_PUNCH;
    bool record = m->device == URAL1_RECORD;
    unsigned width = (m->start & 04000) ? 2 : 1;
    struct ural1_media *media = punch ? &m->punched : &m->magnetic;
    struct ural1_zone *z = find_zone(media, m->zone);
    if (!media->zones) {
        m->stop = URAL1_MEDIA_ERROR;
        return false;
    }
    if (record && (!media->writable || m->magnetic_block)) {
        m->stop = URAL1_PROTECTED;
        return false;
    }
    if (m->seeking) {
        if ((m->zone & ~(punch ? 0177u : 01177u)) ||
            (!z && (!record || media->count >= media->capacity))) {
            m->stop = URAL1_MEDIA_ERROR;
            return false;
        }
        if (m->initial) {
            m->pc = 2;
            m->command = 010;
        } else {
            fetch(m, m->pc, 0);
        }
        unsigned end = m->command & 03777;
        m->length = ((end - m->start) & 03777) + width;
        /* Ends of different parity never meet (M141 p. 140). */
        if ((width == 2 && ((m->start ^ end) & 1)) ||
            (record && m->length > (width == 2 ? 03774u : 03772u))) {
            m->stop = URAL1_UNSUPPORTED;
            return false;
        }
        if (!record && z->count < m->length / (punch ? width : 1)) {
            m->stop = URAL1_MEDIA_ERROR;
            return false;
        }
        /* Z11 and Z13: signed packed decimal has an implicit low zero.
           Validate only the selected intervals, before the first write. */
        if (punch && width == 2) {
            for (unsigned i = 0; i < m->length / 2; ++i) {
                if (z->rows[i] & UINT64_C(0xb000000001)) {
                    m->stop = URAL1_MEDIA_ERROR;
                    return false;
                }
            }
        }
        if (record)
            m->command = (m->command & 04000) | ((end + 4) & 03777);
        m->seeking = false;
        /* The tape starts at the end of the first tact. Initial input has no
           tact of 31, so its search is the first. */
        m->tape_started = m->elapsed - TACT;
        if (m->initial) {
            m->transfer.start = m->tape_started;
            m->tape_started = m->elapsed;
        }
        return false;
    }

    unsigned a = (m->start + m->progress) & 03777;
    bool odd = width == 2 && (a & 1);  /* uses only the odd halves */
    if (record) {
        m->recording[m->progress] = m->drum[a];
        if (width == 2)
            m->recording[m->progress+1] = odd ? 0 : m->drum[a+1];
    } else if (!m->drum_block) {
        e->first = a;
        e->writes = odd ? 1 : width;
        if (punch) {
            uint64_t row = z->rows[m->progress / width];
            if (width == 1) {
                m->drum[a] = octal_tracks(row);
            } else {
                uint64_t packed = decimal_tracks(row);
                if (!odd)
                    m->drum[a] = packed >> 18;
                m->drum[a+!odd] = packed & 0777777;
            }
        } else if (odd) {
            m->drum[a] = z->halves[m->progress+1];
        } else {
            for (unsigned i = 0; i < width; ++i)
                m->drum[a+i] = z->halves[m->progress+i];
        }
    }
    m->progress += width;
    if (m->progress < m->length)
        return false;
    uint64_t *position = punch ? &m->punched_position : &m->magnetic_position;
    unsigned within = leave_zone(m, media, punch, position);
    if (record) {
        if (!z)
            z = new_zone(media, m->zone);
        if (!z) {
            m->stop = URAL1_MEDIA_ERROR;
            return false;
        }
        for (unsigned i = 0; i < m->length; ++i)
            z->halves[i] = m->recording[i];
        z->count = m->length;
        e->committed = true;
    }
    /* A half word takes a whole cell (B242, B373). */
    unsigned words = punch ? z->count : (z->count + width - 1) / width;
    if (z->cells < words)
        z->cells = words;
    time_transfer(m, media, z, within, position);
    /* M142–143: suppress the erroneous extra 01 after a full transfer. */
    m->device = URAL1_IDLE;
    return true;
}

struct ural1_event ural1_tact(struct ural1 *m)
{
    return ural1_tact_trace(m, NULL);
}

struct ural1_event ural1_tact_trace(struct ural1 *m, struct ural1_arithmetic *trace)
{
    struct ural1_event event = {0};
    if (trace)
        trace->op = 0;
    if (m->stop)
        return event;
    default_timing(m);
    m->elapsed += TACT;
    if (m->idle) {
        event.idle = m->idle;
        m->idle = URAL1_NO_IDLE;
        m->decoder = 0;
        if (event.idle == URAL1_IDLE_SKIP && m->phi && m->response == URAL1_STOP)
            m->stop = URAL1_OVERFLOW;
        complete(m, &event, m->pc, m->hold_command ? m->command : 0);
        return event;
    }
    if (m->phase && m->decoder == 030) {
        /* B443, B445: the modifier waits in the command register. */
        complete(m, &event, m->pc, m->command);
        return event;
    }
    unsigned op = (m->command >> 12) & 037;
    unsigned addr = m->command & 03777;
    bool full = (m->command & 04000) && !(addr & 1);
    uint64_t x = (uint64_t)m->drum[addr] << 18;
    if (full)
        x |= m->drum[addr+1];
    unsigned next = m->pc + 1;
    uint32_t base;
    bool skip = false, stored = false;
    if (m->device) {
        if (!group_tact(m, &event))
            return event;
        next = m->initial ? 2 : m->pc + 1;
        m->initial = false;
        goto finish;
    }
    if (!m->phase) {
        m->origin = m->pc;
        m->original = m->command;
        m->decoder = op;
        if (m->print_mode == 1)
            goto finish;
        m->phi = false;
    }

    if (trace && op >= 005 && op <= 007) {
        trace->op = op;
        trace->phase = m->phase + 1;
        trace->operand = x;
        trace->correction = 0;
    }
    switch (op) {
    case 000: case 027: case 033: case 035: case 036:
        break;
    case 001: case 003: case 004: case 026: {
        uint64_t a = (m->s << 6) | m->extra;
        if (op == 004) {
            a = digits_of(m) << 6;
            x |= SIGN;
        } else if (op == 003) {
            x ^= SIGN;
        }
        latch(m, add(a, encoded(x)));
        m->r = (x & MAG) | (m->omega ? SIGN : 0);
        clear_r_ends(m);
        m->phi = (op == 001 || op == 003) && excess(m->s);
        break;
    }
    case 002: case 037:
        transfer(m, x);
        if (op == 037)
            m->stop = URAL1_HALT;
        break;
    case 005: case 006:
        multiply(m, x, op == 005, trace);
        break;
    case 007:
        if (!divide(m, x, trace))
            return event;
        break;
    case 010:
        transfer(m, (direct(m->s) & MAG) | (x & SIGN));
        break;
    case 011: {
        unsigned shift = (direct(m->s) >> 18) & 077;
        uint64_t r = operand_r(m);
        if (m->s >> 36)
            shift_right(m, r, shift);
        else
            transfer(m, (r << shift) & WORD);
        m->omega = !(m->r & MAG);
        break;
    }
    case 012: case 013: case 014: {
        uint64_t y = operand_s(m);
        if (addr & 1)
            x >>= 18;
        transfer(m, op == 012 ? y & x : op == 013 ? y | x : y ^ x);
        m->omega = op == 014 ? m->r != 0 : m->r == 0;
        break;
    }
    case 015:
        if (!m->phase) {
            normalize(m);
            return event;
        } else {
            bool zero = m->omega;
            store(m, &event, addr, full);
            stored = event.writes;
            transfer(m, m->exponent);
            m->omega = zero;
        }
        break;
    case 016:
        store(m, &event, addr, full);
        stored = event.writes;
        m->omega = m->s >> 36;
        break;
    case 017:
        m->r = x;
        clear_r_ends(m);
        m->sign = x & SIGN;
        m->omega = !(x & MAG);
        break;
    case 020:
        transfer(m, ((uint64_t)addr << 18) | (m->command & 04000 ? SIGN : 0));
        break;
    case 021: case 022:
        if (op == 022 || m->omega)
            next = addr;
        break;
    case 023:
        if ((addr & 7) && (m->keys & (1u << ((addr & 7) - 1))))
            skip = true;
        break;
    case 024:
        if (m->indexing) {
            unsigned step = m->f & 04000 ? 1 : 2;
            m->f = (m->f & 04000) | ((m->f + step) & 03777);
            next = addr;
            end_loop(m);
        }
        break;
    case 025:
        m->f = ~m->command & 07777;
        m->indexing = true;
        end_loop(m);
        break;
    case 030:
        base = m->drum[addr];
        if (base & 0400000)
            base ^= 0377777;
        if (m->hold_command)
            base += m->original;
        m->command = (base & 0777777) + (base >> 18);
        m->pc = m->repeat ? m->origin : next & 03777;
        m->phase = 1;
        return event;
    case 031:
        m->start = m->command & 07777;
        m->transfer.start = m->elapsed - TACT;
        fetch(m, next, 0);
        /* Z19–20, M141: keep the selector in the command register
           during search, with the counter already at the endpoint line. */
        m->pc = (next + 1) & 03777;
        select_zone(m, m->command);
        return event;
    case 032:
        start_line(m);
        event = ural1_print(m);
        if (!m->count_groups)
            ++m->print_count;
        break;
    case 034:
        start_line(m);
        event.output = URAL1_FEED;
        if (m->count_groups)
            ++m->print_count;
        break;
    }
    /* 07 comes here only at the end of tact four, as the circuit asks even
       for phi from tact one (B450 p. 171). */
    if (m->phi && m->response != URAL1_BLOCK)
        skip = m->phi_latch = true;
finish:
    if (m->repeat)
        next = m->origin;
    /* M102: when clearing is inhibited the command register adds. */
    base = m->hold_command ? m->original : 0;
    if (skip) {
        /* B450: the skipped command arrives and the counter passes it. */
        m->idle = URAL1_IDLE_SKIP;
        fetch(m, next, base);
        if (!m->repeat)
            m->pc = (m->pc + 1) & 03777;
    } else if (stored && disturbed(addr, next)) {
        m->idle = URAL1_IDLE_RETRY;
        m->pc = next & 03777;
        m->command = base;
    } else {
        complete(m, &event, next, base);
    }
    m->phase = 0;
    return event;
}

/* Panel lamps. Times are us from the start of a tact. A working pulse acts
   at the trailing edge of its C120 pulse (T14 fig. 7.2). */
enum {
    I1 = 148, I2 = 298, I3 = 9568, I4 = 9758, I5 = 9948, TACT_US = 10000,
    SLOT = 190, SLOT3 = 448 /* the first C120 pulse after I2 */
};

/* One register on the panel, from what it showed last. */
struct shown {
    uint64_t *lamps, value;
    unsigned count, since;
};

static void expose(uint64_t *lamps, unsigned count, uint64_t value, uint64_t time)
{
    for (unsigned i = 0; i < count; ++i)
        if (value >> i & 1)
            lamps[i] += time;
}

static void show(struct shown *x, unsigned time, uint64_t value)
{
    expose(x->lamps, x->count, x->value, time - x->since);
    x->since = time;
    x->value = value;
}

/* The C120 pulse that takes a group of nine bits from a drum zone. */
static unsigned group_time(unsigned address, unsigned zone)
{
    return c120_end(pulse_time(512 * zone + 512 - ((address & 01777) >> 1))) / 1000;
}

/* T139-140 pp. 127-128. Shift pulse 0-35 of 05, 06, 12, 13 and 14. Nine
   follow each group of the operand. */
static unsigned burst_time(unsigned address, unsigned pulse)
{
    return group_time(address, pulse / 9) + pulse % 9 * SLOT;
}

/* A word from the drum enters the clear R in four groups. */
static void show_read(struct shown *r, uint64_t word, uint32_t command)
{
    uint64_t sum = 0;
    show(r, r->since < I1 ? I1 : r->since, 0);
    for (unsigned zone = 0; zone < 4; ++zone) {
        sum |= recorded_group(word, command & 04000, command & 03777, zone);
        show(r, group_time(command, zone), sum);
    }
}

/* S and R while a command runs. The caller sets the final values at I5. */
static void show_registers(const struct ural1 *old, const struct ural1 *m,
                           const struct ural1_arithmetic *t,
                           struct shown *s, struct shown *r)
{
    unsigned op = old->command >> 12 & 037, address = old->command & 03777;
    uint64_t x = drum_word(old, old->command & 04000, address);
    uint64_t word;
    switch (op) {
    case 002: case 037:
        show(s, I1, 0);
        /* fall through */
    case 001: case 003: case 026: /* T127 p. 117 */
        show_read(r, x, old->command);
        show(s, I3, m->s);
        break;
    case 004: /* figs. 8.16, 8.17 */
        word = digits_of(old);
        show(r, I1, word);
        show(r, I2, 0);
        show(s, I2, word);
        show_read(r, x, old->command);
        show(s, I3, m->s);
        break;
    case 005: case 006: /* T139-141 pp. 127-129 */
        word = (old->r & MAG) | (old->r_sign ? SIGN : 0);
        if (op == 006) {
            word = digits_of(old);
            show(r, I1, word);
            show(s, I2, 0);
        }
        for (unsigned i = 1; i <= 35; ++i) {
            show(r, burst_time(address, i), word >> i);
            show(s, burst_time(address, i), t->product.partials[i-1] >> 6);
        }
        show(r, I4, 0);
        if (t->product.unrounded >> 42)
            show(s, I4, m->s);
        break;
    case 007: /* T142-151 pp. 130-138 */
        if (!old->phase) {
            show_read(r, x, old->command);
            show(s, I3, m->s);
        } else if (old->phase < 3) {
            for (unsigned i = 0; i < 18; ++i)
                show(s, SLOT3 + 2 * i * SLOT, t->division.remainders[i]);
        } else {
            show(r, I1, 0);
            for (unsigned i = 1; i <= 36; ++i)
                show(s, SLOT3 + (i - 1) * SLOT,
                     (old->s << i | old->quotient >> (36 - i)) & MAIN);
        }
        break;
    case 010: /* figs. 8.16, 8.17 */
        show(r, I3, m->r);
        show(s, I4, m->s);
        break;
    case 011: { /* T157-158 pp. 142-143 */
        unsigned shift = (direct(old->s) >> 18) & 077;
        word = operand_r(old);
        show(s, I2, word);
        for (unsigned i = 1; i <= shift && i <= 36; ++i) {
            show(s, SLOT3 + (i - 1) * SLOT, (word << i) & MAIN);
            show(r, SLOT3 + (i - 1) * SLOT, word >> i);
        }
        if (!(old->s >> 36))
            show(r, I4, m->r);
        break;
    }
    case 012: case 013: case 014: /* figs. 8.15-8.17, 8.24 */
        word = operand_s(old);
        show(r, I1, word);
        show(s, I2, word);
        for (unsigned i = 1; i <= 36; ++i)
            show(s, burst_time(address, i - 1), (word << i | m->r >> (36 - i)) & MAIN);
        show(r, I3, 0);
        show(r, I4, m->r);
        break;
    case 015: /* T166-167, figs. 8.15-8.17 */
        show(r, I1, 0);
        if (!old->phase) {
            show(r, I2, digits_of(old));
            word = old->s;
            for (unsigned i = 0; i < 35 && word != m->s; ++i) {
                word = excess(old->s) ? m->s : (word << 1 & MAIN) | word >> 36;
                show(s, SLOT3 + i * SLOT, word);
            }
            show(r, I3, m->r);
        } else {
            show(r, I4, m->r);
            show(s, I4, 0);
        }
        break;
    case 017: /* T129 p. 119 */
        show_read(r, x, old->command);
        break;
    case 020: /* T129 p. 119 */
        show(s, I1, 0);
        show(r, I1, 0);
        show(r, I2, m->r);
        show(s, I3, m->s);
        break;
    }
}

/* The command counter between tacts. While the machine runs it is already one
   ahead of the command in the register (fig. 12.10 at B459). */
static unsigned counter(const struct ural1 *m)
{
    bool same = m->idle || m->device || m->repeat || (m->phase && m->decoder == 030);
    return (m->pc + !same) & 03777;
}

static struct shown start_lamps(uint64_t *lamps, uint64_t value, unsigned count)
{
    struct shown bank;
    bank.lamps = lamps;
    bank.value = value;
    bank.count = count;
    bank.since = 0;
    return bank;
}

static void expose_tact(const struct ural1 *old, const struct ural1 *m,
                        const struct ural1_arithmetic *t, struct ural1_lamps *lamps)
{
    unsigned op = old->command >> 12 & 037;
    bool second = old->phase && old->decoder == 030;
    bool runs = !old->idle && !old->device && !second && old->print_mode != 1;
    struct shown s = start_lamps(lamps->s, old->s, 37);
    struct shown r = start_lamps(lamps->r, old->r, 36);
    struct shown command = start_lamps(lamps->command, old->command, 18);
    struct shown pc = start_lamps(lamps->counter, counter(old), 11);
    struct shown omega = start_lamps(&lamps->omega, old->omega, 1);
    /* I1 already took phi away in the idle tact of a skip (fig. 12.16). */
    bool gone = !old->decoder && old->response != URAL1_STOP;
    struct shown phi = start_lamps(&lamps->phi, old->phi && !gone, 1);

    /* Time beyond the tact: a wait for the printer or the tape. */
    uint64_t wait = (m->elapsed - old->elapsed) / 1000;
    wait = wait > TACT_US ? wait - TACT_US : 0;
    expose(s.lamps, s.count, s.value, wait);
    expose(r.lamps, r.count, r.value, wait);
    expose(command.lamps, command.count, command.value, wait);
    expose(pc.lamps, pc.count, pc.value, wait);
    expose(omega.lamps, 1, omega.value, wait);
    expose(lamps->decoder, 5, m->decoder, wait + TACT_US);
    lamps->total += wait + TACT_US;

    if (runs)
        show_registers(old, m, t, &s, &r);
    show(&s, I5, m->s);
    show(&r, I5, m->r);

    /* Fig. 12.10 at B459, B313 p. 166. A stop keeps the counter. */
    if ((runs && (op == 021 || op == 022 || op == 024)) || (old->device && !m->device))
        show(&pc, I1, m->pc);
    show(&pc, I4, m->stop ? pc.value : counter(m));

    /* Fig. 12.10. Held in 07 and 15 (B321-322 pp. 178-180), before the second
       tact of 30 (B443 p. 177) and during a transfer. */
    bool held = old->hold_command || second || (m->phase && m->decoder != 030) ||
                (old->device && m->device);
    if (!held)
        show(&command, I2, 0);
    show(&command, I3, m->command);

    /* Fig. 8.9 at T76. These commands clear omega: 01-07, 10-17, 20, 26.
       The model also lets 37 set it. */
    if (runs && !old->phase && (UINT32_C(0x8041fffe) >> op & 1))
        show(&omega, I1, 0);
    show(&omega, I5, m->omega);

    /* Fig. 8.9 at T76, T142 p. 130, T149 p. 136, B450 p. 171. */
    bool dividing = runs && op == 007;
    bool kept = (dividing && old->phase) || old->print_mode == 1 ||
                (old->idle && old->response == URAL1_STOP);
    if (!kept)
        show(&phi, I1, 0);
    if (dividing && !old->phase)
        show(&phi, I2, old->s >> 36);
    if (runs)
        show(&phi, dividing && old->phase == 3 ? I4 : I5, m->phi);

    show(&s, TACT_US, 0);
    show(&r, TACT_US, 0);
    show(&command, TACT_US, 0);
    show(&pc, TACT_US, 0);
    show(&omega, TACT_US, 0);
    show(&phi, TACT_US, 0);
}

struct ural1_event ural1_tact_lamps(struct ural1 *m, struct ural1_arithmetic *trace,
                                    struct ural1_lamps *lamps)
{
    if (!lamps || m->stop)
        return ural1_tact_trace(m, trace);
    struct ural1 old = *m;
    struct ural1_arithmetic own;
    if (!trace)
        trace = &own;
    struct ural1_event event = ural1_tact_trace(m, trace);
    expose_tact(&old, m, trace, lamps);
    return event;
}

void ural1_reset(struct ural1 *m)
{
    m->pc = m->f = m->phase = m->decoder = 0;
    m->idle = URAL1_NO_IDLE;
    m->indexing = m->initial = m->seeking = false;
    m->device = URAL1_IDLE;
    m->zone = m->progress = m->length = 0;
    m->stop = URAL1_PAUSED;
    default_timing(m);
}

void ural1_clear_phi(struct ural1 *m)
{
    m->phi_latch = false;
}

void ural1_pause(struct ural1 *m)
{
    if (!m->stop)
        m->stop = URAL1_PAUSED;
}

void ural1_resume(struct ural1 *m)
{
    if (m->stop == URAL1_INTERLOCK && interlocked(m))
        return;
    if (m->stop != URAL1_UNSUPPORTED && m->stop != URAL1_MEDIA_ERROR)
        m->stop = URAL1_RUNNING;
}

void ural1_erase(struct ural1 *m, bool left, bool right, unsigned milliseconds)
{
    if (left && right && milliseconds >= 1000)
        for (unsigned i = 0; i < 2048; ++i)
            m->drum[i] = 0;
}

void ural1_enter_number(struct ural1 *m, uint64_t number)
{
    transfer(m, number & WORD);
}

void ural1_enter_command(struct ural1 *m, unsigned command)
{
    if (!m->phase && !m->device) {
        m->command = command & 0777777;
        m->idle = URAL1_NO_IDLE;
    }
}

uint64_t ural1_control(const struct ural1 *m)
{
    unsigned a = m->control_address & 03777;
    uint64_t word = (uint64_t)m->drum[a] << 18;
    return (m->control_address & 04001) == 04000 ? word | m->drum[a+1] : word;
}

struct ural1_event ural1_print(struct ural1 *m)
{
    struct ural1_event event = {0};
    event.output = URAL1_PRINT;
    event.value = output_s(m);
    event.decimal = m->panel_decimal && m->printer_decimal;
    event.perforate = m->perforate;
    return event;
}

struct ural1_event ural1_step(struct ural1 *m)
{
    return ural1_step_lamps(m, NULL);
}

struct ural1_event ural1_step_lamps(struct ural1 *m, struct ural1_lamps *lamps)
{
    struct ural1_event e = {0};
    if (m->device || (!m->idle && !m->phase && m->print_mode != 1 &&
                      ((m->command >> 12) & 037) == 031))
        return e;
    ural1_resume(m);
    do {
        e = ural1_tact_lamps(m, NULL, lamps);
    } while (!m->stop && !m->split && !e.done && !m->idle);
    ural1_pause(m);
    return e;
}
