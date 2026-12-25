#include "ural1.h"
#include <assert.h>

#define SIGN (UINT64_C(1) << 35)
#define NEG_ZERO ((UINT64_C(1) << 37) - 1)

static void arithmetic(void)
{
    struct ural1 m = {.drum = {
        0020010, 0010011, 0010012, 0030012,
        [010] = 0400000, 0000000, 0000001
    }};
    ural1_fetch(&m, 0);
    ural1_tact(&m);
    assert(m.s == NEG_ZERO && m.extra == 077 && m.omega);
    ural1_tact(&m);
    assert(m.r == SIGN && m.s == NEG_ZERO);
    ural1_tact(&m);
    assert(m.s == (1u << 18) && !m.extra && !m.omega);
    ural1_tact(&m);
    assert(m.s == NEG_ZERO && m.extra == 077);

    /* Six times 3/4 with overflow inhibited. T35, T70 and T127
       put the end-around carry into the lowest extra position. */
    m = (struct ural1){.drum = {0020010, 0260010, 0260010, 0260010,
        0260010, 0260010, [010] = 0300000}};
    ural1_fetch(&m, 0);
    for (unsigned i = 0; i < 6; ++i)
        ural1_tact(&m);
    assert(m.s == SIGN / 2 && m.extra == 1 && !m.phi);

    /* T45 p.43, rows 1–10. */
    m = (struct ural1){.drum = {0174010, 0054012,
        [010] = 0527000, 032, 0250000, 02}};
    ural1_fetch(&m, 0);
    ural1_tact(&m);
    ural1_tact(&m);
    assert(m.s == UINT64_C(01706717777755) && m.extra == 077);
    assert(!m.r && m.omega && !m.phi);
}

static void division(void)
{
    /* T50–51, pp.47–48, including the final remainder. */
    struct ural1 m = {.drum = {0020010, 0070011, [010] = 0133000, 0160000}};
    ural1_fetch(&m, 0);
    ural1_tact(&m);
    for (unsigned i = 0; i < 3; ++i) {
        struct ural1_event event = ural1_tact(&m);
        assert(!event.done && !event.writes && !m.phi);
        assert(m.pc == 1 && m.command == 0070011 && m.r == SIGN * 7 / 16);
    }
    assert(m.s == SIGN * 7 / 16);
    assert(ural1_tact(&m).done);
    assert(m.s == SIGN * 13 / 16 && !m.r && !m.omega && m.pc == 2);

    /* Negative dividend variant of T50. At the fourth shift the
       remainder cancels to -0. The next shift leaves +7/16 and the
       remaining digits are ones. The third tact rounds before the
       fourth tact subtracts a unit (T85, T142, T147, T149, T151). */
    m.drum[010] = 0533000;
    ural1_fetch(&m, 0);
    ural1_tact(&m);
    ural1_tact(&m);
    assert(m.s == SIGN * 21 / 256 && !m.extra && !m.phi);
    ural1_tact(&m);
    assert(m.s == SIGN * 7 / 16 && !m.extra && m.quotient == 0457777);
    ural1_tact(&m);
    assert(m.s == SIGN * 7 / 16 && m.extra == 046 && !m.omega);
    assert(m.quotient == UINT64_C(0460000000000));
    ural1_tact(&m);
    assert(m.s == (NEG_ZERO ^ (SIGN * 13 / 16)) && m.extra == 077 && m.omega);

    /* Equality produces -0 in the first difference. For two positive
       operands φ flips at the end of tact three (T145, T149). */
    m.drum[010] = m.drum[011];
    m.response = URAL1_BLOCK;
    ural1_fetch(&m, 0);
    ural1_tact(&m);
    ural1_tact(&m);
    assert(m.s == NEG_ZERO && !m.phi);
    ural1_tact(&m);
    assert(!m.phi);
    ural1_tact(&m);
    assert(m.phi && m.extra == 040);
    ural1_tact(&m);
    assert(m.phi && m.s == SIGN);

    /* Exact integer rounding oracle for small ratios below two. */
    for (unsigned d = 2; d <= 64; ++d) {
        for (unsigned n = 0; n < 2*d; ++n) {
            for (unsigned signs = 0; signs < 4; ++signs) {
                m.drum[010] = n | ((signs & 1) << 17);
                m.drum[011] = d | ((signs & 2) << 16);
                ural1_fetch(&m, 0);
                for (unsigned i = 0; i < 5; ++i)
                    ural1_tact(&m);
                uint64_t q = (n * SIGN + d/2) / d;
                bool negative = signs == 1 || signs == 2;
                assert(m.s == (negative ? NEG_ZERO ^ q : q));
                assert(m.phi == (n >= d) && m.omega == negative);
            }
        }
    }
}

static void control(void)
{
    struct ural1 m = {.drum = {0250011, 0420001, 0240001}};
    ural1_fetch(&m, 0);
    ural1_tact(&m);
    assert(m.command == 0417770 && m.drum[1] == 0420001); /* M134 */
    ural1_fetch(&m, 2);
    ural1_tact(&m);
    assert(m.pc == 1 && m.f == 07767);

    m = (struct ural1){.drum = {0300010, 0544130, [010] = 0502360}};
    ural1_fetch(&m, 0);
    ural1_tact(&m);
    assert(m.command == 0441550 && m.drum[1] == 0544130); /* M129 */

    m = (struct ural1){.drum = {0160001, 0, [03777] = 0020010, [010] = 0370010}};
    ural1_fetch(&m, 03777);
    ural1_tact(&m);
    assert(m.pc == 0);
    struct ural1_event event = ural1_tact(&m);
    assert(event.first == 1 && event.writes == 1 && m.command == 0370010);
    ural1_tact(&m);
    assert(m.stop == URAL1_HALT && m.pc == 2);

    m = (struct ural1){.drum = {0020010, 0010010, 0, 0154012, [010] = 0200000},
                       .response = URAL1_STOP};
    ural1_fetch(&m, 0);
    ural1_tact(&m);
    ural1_tact(&m);
    assert(m.stop == URAL1_OVERFLOW && m.phi && m.pc == 3 && m.s == SIGN);
    m.stop = URAL1_RUNNING;
    assert(!ural1_tact(&m).done && m.pc == 3 && m.s == SIGN / 2);
    event = ural1_tact(&m);
    assert(event.writes == 2 && m.drum[012] == 0200000 && !m.drum[013]);
    assert(m.s == (1u << 18) && m.s == m.r && !m.omega);
}

int main(void)
{
    arithmetic();
    division();
    control();
    return 0;
}
