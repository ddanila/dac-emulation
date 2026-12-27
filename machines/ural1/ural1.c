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
    m->omega = m->s >> 36;
}

static void transfer(struct ural1 *m, uint64_t word)
{
    m->r = word;
    latch(m, encoded(word));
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
    uint64_t y = accumulate ? m->r : direct(m->s);
    uint64_t sum = accumulate ? (m->s << 6) | m->extra : 0;
    uint64_t part = (y & MAG) << 6;
    bool negative = (x ^ y) & SIGN;
    for (unsigned i = 0; i < 35; ++i) {
        sum = product_step(sum, &part, negative, x & BIT(34 - i));
        if (trace)
            trace->product.partials[i] = sum;
    }
#ifdef DAC_URAL1_EXACT_PRODUCT
    /* Comparison build only. Keep all 70 fractional places through
       accumulation, then take the six guards from the final magnitude.
       Preserve the normal signed-zero conventions on exact cancellation. */
    __int128 total = (__int128)(y & MAG) * (x & MAG);
    if (negative)
        total = -total;
    if (accumulate) {
        uint64_t raw = (m->s << 6) | m->extra;
        __int128 addend = (__int128)(m->s >> 36 ? ACC ^ raw : raw) << 29;
        total += m->s >> 36 ? -addend : addend;
    }
    if (total)
        sum = total < 0 ? ACC ^ (uint64_t)(-total >> 29) : (uint64_t)(total >> 29);
    else if ((x & MAG) && (y & MAG))
        sum = ACC;
#endif
    /* Yushchenko 1963 p. 210 (Y213), T139 p. 127. No magnitude pulse
       selects a transfer for a zero multiplier. Keep parity only for the
       unspecified case where both operands are zero. */
    if (!accumulate && !(x & MAG) && !(y & MAG) && negative)
        sum = ACC;
    if (trace) {
        trace->product.factor = y;
        trace->product.unrounded = sum;
        trace->correction = (int)((sum >> 5) & 1) - (int)(sum >> 42);
    }
    latch(m, round_product(sum));
    m->r = 0;
    m->phi = accumulate && excess(m->s);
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
        m->quotient = 0;
        m->quotient_negative = negative != (bool)(x & SIGN);
        latch(m, add(a, negative ? divisor : ACC ^ divisor));
        m->omega = false;
        m->phi = negative == (bool)(m->s >> 36);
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
           decrement a negative quotient without end-around carry. */
        uint64_t q = m->quotient;
        bool negative = (bool)(q & SIGN) != m->phi;
        if (!(m->r & MAG) || !q) {
            /* Diagnostic zero divisor, or signed zero (K23 note 2). */
            latch(m, m->quotient_negative ? ACC : 0);
        } else {
            latch(m, negative ? ((q | BIT(36)) << 6) - 1 : q << 6);
        }
        m->phi |= m->equal_magnitudes || !(m->r & MAG);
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
    uint64_t value = (direct(m->s) & MAG) | (m->s & SIGN);
    e->first = addr;
    e->writes = full ? 2 : 1;
    /* Odd full encodings are diagnostic only. Use K23 note 4. */
    if ((addr & 1) && (m->command & 04000))
        m->drum[addr] = value & 0777777;
    else
        m->drum[addr] = value >> 18;
    if (full)
        m->drum[addr+1] = value & 0777777;
}

static void normalize(struct ural1 *m)
{
    uint64_t a = m->s >> 36 ? MAIN ^ m->s : m->s;
    m->r = direct(m->s);
    m->omega = a == 0;
    if (a & SIGN) {
        a >>= 1;
        m->exponent = BIT(18);
    } else {
        m->exponent = SIGN;
        while (a && !(a & BIT(34))) {
            a <<= 1;
            m->exponent += BIT(18);
        }
    }
    m->s = m->s >> 36 ? MAIN ^ a : a;
    if (m->exponent == BIT(18)) {
        m->r = direct(m->s);
        m->extra = m->s >> 36 ? 077 : 0;
    }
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

/* Last tact of an instruction. Base is what the command register already
   holds when the fetched command is added to it. */
static void complete(struct ural1 *m, struct ural1_event *e, unsigned pc, uint32_t base)
{
    if (m->print_mode) {
        e->listing = true;
        e->address = m->origin;
        e->instruction = m->original;
        e->result = m->print_mode == 2;
        e->accumulator = direct(m->s);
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
    z->count = 0;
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

/* M139–142. One logical search and one data item per following tact.
   No motor or drum timing is implied. */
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
        if ((width == 2 && ((m->start | end) & 1)) ||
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
        return false;
    }

    unsigned a = (m->start + m->progress) & 03777;
    if (record) {
        for (unsigned i = 0; i < width; ++i)
            m->recording[m->progress+i] = m->drum[a+i];
    } else if (!m->drum_block) {
        e->first = a;
        e->writes = width;
        if (punch) {
            uint64_t row = z->rows[m->progress / width];
            if (width == 1) {
                m->drum[a] = octal_tracks(row);
            } else {
                uint64_t packed = ((row >> 1) & MAG) | (row & BIT(38) ? SIGN : 0);
                m->drum[a] = packed >> 18;
                m->drum[a+1] = packed & 0777777;
            }
        } else {
            for (unsigned i = 0; i < width; ++i)
                m->drum[a+i] = z->halves[m->progress+i];
        }
    }
    m->progress += width;
    if (m->progress < m->length)
        return false;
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
            a = (direct(m->s) & MAG) << 6;
            x |= SIGN;
        } else if (op == 003) {
            x ^= SIGN;
        }
        latch(m, add(a, encoded(x)));
        m->r = (x & MAG) | (m->omega ? SIGN : 0);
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
        transfer(m, m->s >> 36 ? m->r >> shift : (m->r << shift) & WORD);
        m->omega = !(m->r & MAG);
        break;
    }
    case 012: case 013: case 014: {
        uint64_t y = direct(m->s);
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
        fetch(m, next, 0);
        /* Z19–20, M141: keep the selector in the command register
           during search, with the counter already at the endpoint line. */
        m->pc = (next + 1) & 03777;
        select_zone(m, m->command);
        return event;
    case 032:
        event = ural1_print(m);
        if (!m->count_groups)
            ++m->print_count;
        break;
    case 034:
        event.output = URAL1_FEED;
        if (m->count_groups)
            ++m->print_count;
        break;
    }
    m->phi_lamp |= m->phi;
    if (m->phi && m->response != URAL1_BLOCK)
        skip = true;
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

void ural1_reset(struct ural1 *m)
{
    m->pc = m->f = m->phase = m->decoder = 0;
    m->idle = URAL1_NO_IDLE;
    m->indexing = m->initial = m->seeking = false;
    m->device = URAL1_IDLE;
    m->zone = m->progress = m->length = 0;
    m->stop = URAL1_PAUSED;
}

void ural1_clear_phi(struct ural1 *m)
{
    m->phi_lamp = false;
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
    return (struct ural1_event){
        .output = URAL1_PRINT, .value = direct(m->s),
        .decimal = m->panel_decimal && m->printer_decimal,
        .perforate = m->perforate
    };
}

struct ural1_event ural1_step(struct ural1 *m)
{
    struct ural1_event e = {0};
    if (m->device || (!m->idle && !m->phase && m->print_mode != 1 &&
                      ((m->command >> 12) & 037) == 031))
        return e;
    ural1_resume(m);
    do {
        e = ural1_tact(m);
    } while (!m->stop && !m->split && !e.done && !m->idle);
    ural1_pause(m);
    return e;
}
