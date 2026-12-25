#include "ural1.h"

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

/* T42–43: truncate each shifted multiplicand to the available positions.
   Round the final accumulator once, including any previous addend. */
static void multiply(struct ural1 *m, uint64_t x, bool accumulate)
{
    uint64_t y = accumulate ? m->r : direct(m->s);
    uint64_t sum = accumulate ? (m->s << 6) | m->extra : 0;
    uint64_t part = (y & MAG) << 6;
    bool negative = (x ^ y) & SIGN;
    for (uint64_t bit = SIGN >> 1; bit; bit >>= 1) {
        part >>= 1;
        if (x & bit)
            sum = add(sum, negative ? ACC ^ part : part);
    }
    if (!accumulate && !(x & MAG) && negative)
        sum = ACC; /* Diagnostic parity convention for a zero multiplier. */
    bool minus = sum >> 42;
    uint64_t magnitude = minus ? ACC ^ sum : sum;
    magnitude = (magnitude + 040) & ~UINT64_C(077);
    latch(m, minus ? ACC ^ magnitude : magnitude);
    m->r = 0;
    m->phi = accumulate && excess(m->s);
}

/* T142: subtract the divisor magnitude from a positive dividend,
   add it to a negative dividend. The divisor sign selects quotient
   digits, never for the direction of the remainder update. */
static bool divide(struct ural1 *m, uint64_t x)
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
        }
        if (m->phase == 2) {
            /* T85, T149: one last digit without a shift. */
            if ((m->s >> 36) == divisor_sign)
                m->quotient = (m->quotient + 1) & WORD;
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
    cmd = (cmd & 0777777) + (cmd >> 18);
    if ((cmd & 0400000) && m->indexing)
        cmd -= ~m->f & 03777;
    m->command = cmd & 0777777;
}

void ural1_fetch(struct ural1 *m, unsigned entry)
{
    fetch(m, entry, 0);
}

struct ural1_event ural1_tact(struct ural1 *m)
{
    struct ural1_event event = {0};
    if (m->stop)
        return event;
    unsigned op = (m->command >> 12) & 037;
    unsigned addr = m->command & 03777;
    bool full = (m->command & 04000) && !(addr & 1);
    uint64_t x = (uint64_t)m->drum[addr] << 18;
    if (full)
        x |= m->drum[addr+1];
    unsigned next = m->pc + 1;
    uint32_t modifier = 0;
    if (!m->phase)
        m->phi = false;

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
        multiply(m, x, op == 005);
        break;
    case 007:
        if (!divide(m, x))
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
            transfer(m, m->exponent);
            m->omega = zero;
        }
        break;
    case 016:
        store(m, &event, addr, full);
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
            ++next;
        break;
    case 024:
        if (m->indexing && (m->f & 03777) != 03777) {
            unsigned step = m->f & 04000 ? 1 : 2;
            m->f = (m->f & 04000) | ((m->f + step) & 03777);
            next = addr;
        }
        break;
    case 025:
        m->f = ~m->command & 07777;
        m->indexing = true;
        break;
    case 030:
        modifier = m->drum[addr];
        if (modifier & 0400000)
            modifier ^= 0377777;
        break;
    case 031:
        m->stop = URAL1_UNSUPPORTED;
        return event;
    case 032:
        event.output = URAL1_PRINT;
        event.value = direct(m->s);
        break;
    case 034:
        event.output = URAL1_FEED;
        break;
    }
    if (m->phi && m->response != URAL1_BLOCK) {
        ++next;
        if (m->response == URAL1_STOP)
            m->stop = URAL1_OVERFLOW;
    }
    m->phase = 0;
    fetch(m, next, modifier);
    event.done = true;
    return event;
}
