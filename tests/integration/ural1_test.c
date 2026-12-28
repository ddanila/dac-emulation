#include "ural1.h"
#include <assert.h>
#include <string.h>

#define SIGN (UINT64_C(1) << 35)
#define NEG_ZERO ((UINT64_C(1) << 37) - 1)
#define WORD_ONES ((UINT64_C(1) << 36) - 1)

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
    struct ural1_arithmetic t;
    ural1_tact_trace(&m, &t);
    assert(t.op == 005 && t.phase == 1 && t.correction == -1);
    assert(t.product.unrounded == UINT64_C(0170671777775620));
    assert(t.product.partials[34] == t.product.unrounded);
    assert(m.s == UINT64_C(01706717777755) && m.extra == 077);
    assert(!m.r && m.omega && !m.phi);

    /* Yushchenko p. 210. 06 distinguishes the position of the zero.
       A zero multiplier always gives +0. */
    for (unsigned signs = 0; signs < 4; ++signs) {
        for (unsigned pos = 0; pos < 3; ++pos) {
            m.drum[0] = 0024010;
            m.drum[1] = 0064012;
            m.drum[010] = (signs & 1) << 17;
            m.drum[011] = pos == 0 ? 3 : 0;
            m.drum[012] = (signs & 2) << 16;
            m.drum[013] = pos == 1 ? 3 : 0;
            ural1_fetch(&m, 0);
            ural1_tact(&m);
            ural1_tact(&m);
            bool minus = pos == 1 && (signs == 1 || signs == 2);
            assert(m.s == (minus ? NEG_ZERO : 0));
            assert(m.extra == (minus ? 077 : 0) && m.omega == minus);
            assert(!m.r && !m.phi);
        }
    }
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
                bool negative = n && (signs == 1 || signs == 2);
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
    ural1_tact(&m);
    assert(m.command == 0441550 && m.drum[1] == 0544130); /* M129 */

    m = (struct ural1){.drum = {0160001, 0, [03777] = 0020010, [010] = 0370010}};
    ural1_fetch(&m, 03777);
    ural1_tact(&m);
    assert(m.pc == 0);
    struct ural1_event event = ural1_tact(&m);
    assert(event.first == 1 && event.writes == 1 && !event.done);
    assert(ural1_tact(&m).idle == URAL1_IDLE_RETRY && m.command == 0370010);
    ural1_tact(&m);
    assert(m.stop == URAL1_HALT && m.pc == 2);

    m = (struct ural1){.drum = {0020010, 0010010, 0, 0154012, [010] = 0200000},
                       .response = URAL1_STOP};
    ural1_fetch(&m, 0);
    ural1_tact(&m);
    assert(!ural1_tact(&m).done && !m.stop && m.phi && m.pc == 3);
    ural1_tact(&m);
    assert(m.stop == URAL1_OVERFLOW && m.phi && m.pc == 3 && m.s == SIGN);
    m.stop = URAL1_RUNNING;
    assert(!ural1_tact(&m).done && m.pc == 3 && m.s == SIGN / 2);
    event = ural1_tact(&m);
    assert(event.writes == 2 && m.drum[012] == 0200000 && !m.drum[013]);
    assert(m.s == (1u << 18) && m.s == m.r && !m.omega);
}

/* A row is a tact with the state after it. */
static void row(struct ural1 *m, bool done, enum ural1_idle idle, unsigned pc,
                unsigned command, unsigned decoder)
{
    struct ural1_arithmetic t;
    uint64_t s = m->s, r = m->r;
    bool omega = m->omega, phi = m->phi;
    struct ural1_event e = ural1_tact_trace(m, &t);
    assert(e.done == done && e.idle == idle);
    assert(m->pc == pc && m->command == command && m->decoder == decoder);
    if (idle)
        assert(m->s == s && m->r == r && m->omega == omega && m->phi == phi &&
               !e.writes && !e.output && !t.op);
}

static void retry(void)
{
    static const struct { unsigned stored, fetched; bool repeat; } cases[] = {
        {0110, 0100, true}, {0200, 0101, false},      /* fig. 12.28 */
        {0100, 0100, true}, {0076, 0100, false},      /* d = 0, -1 */
        {0166, 0100, true}, {0167, 0100, true},       /* d = 27 */
        {0170, 0100, false},                          /* d = 28 */
        {0022, 01750, true}, {0024, 01750, false},    /* d = -491, -490 */
        {0110, 02100, true}, {02022, 01750, true},    /* other drum half */
    };
    for (unsigned i = 0; i < sizeof cases / sizeof *cases; ++i) {
        unsigned a = cases[i].stored, next = cases[i].fetched;
        for (unsigned op = 015; op <= 016; ++op) {
            struct ural1 m = {.s = SIGN / 2};
            m.drum[next-1] = op << 12 | a;
            m.drum[next] = 0220003;
            ural1_fetch(&m, next-1);
            if (op == 015)
                row(&m, false, URAL1_NO_IDLE, next-1, op << 12 | a, op);
            bool repeat = cases[i].repeat;
            /* Storing into the next command changes what is fetched. */
            unsigned command = a == next ? 0200000 : 0220003;
            row(&m, !repeat, URAL1_NO_IDLE, next, repeat ? 0 : command, op);
            assert(m.drum[a] == 0200000);
            if (repeat) {
                assert(m.origin == next-1);
                row(&m, true, URAL1_IDLE_RETRY, next, command, 0);
                assert(m.origin == next-1);
            }
            /* No write, no disturbance. */
            m.drum_block = true;
            ural1_fetch(&m, next-1);
            while (!ural1_tact(&m).done)
                ;
            assert(m.decoder == op);
        }
    }
}

static void skips(void)
{
    /* 3/4 + 3/4 sets phi. The skipped command and its successor are indexed. */
    struct ural1 m = {.drum = {0250002, 0020010, 0010010, 0420100, 0420200, 0370000,
                               [010] = 0300000}};
    ural1_fetch(&m, 0);
    ural1_tact(&m);
    ural1_tact(&m);
    row(&m, false, URAL1_NO_IDLE, 4, 0420076, 001);
    assert(m.phi);
    row(&m, true, URAL1_IDLE_SKIP, 4, 0420176, 0);
    assert(m.phi && !m.stop && m.origin == 2 && m.original == 0010010);
    ural1_tact(&m);
    assert(!m.phi && m.origin == 4);

    m.response = URAL1_BLOCK;
    ural1_fetch(&m, 1);
    ural1_tact(&m);
    row(&m, true, URAL1_NO_IDLE, 3, 0420076, 001);
    assert(m.phi);

    /* Key 2 skips across the end of the drum. It never stops on phi. */
    m = (struct ural1){.drum = {0220005, [03776] = 0230002, 0310000},
                       .keys = 2, .response = URAL1_STOP};
    ural1_fetch(&m, 03776);
    row(&m, false, URAL1_NO_IDLE, 0, 0310000, 023);
    row(&m, true, URAL1_IDLE_SKIP, 0, 0220005, 0);
    assert(!m.stop);
    m.keys = 1;
    ural1_fetch(&m, 03776);
    row(&m, true, URAL1_NO_IDLE, 03777, 0310000, 023);
}

static void modification(void)
{
    /* The second 30 is itself modified to use 0011. Its negative modifier
       -1 becomes 777776 and takes one from the command. */
    struct ural1 m = {.drum = {0300010, 0300010, 0020101,
                               [010] = 1, 0400001}};
    ural1_fetch(&m, 0);
    row(&m, false, URAL1_NO_IDLE, 1, 0000001, 030);
    row(&m, true, URAL1_NO_IDLE, 1, 0300011, 030);
    row(&m, false, URAL1_NO_IDLE, 2, 0777776, 030);
    assert(m.origin == 1 && m.original == 0300011);
    row(&m, true, URAL1_NO_IDLE, 2, 0020100, 030);
}

static void loops(void)
{
    struct ural1 m = {.drum = {0250002, 0240001, 0420100, 0240001}};
    ural1_fetch(&m, 0);
    row(&m, true, URAL1_NO_IDLE, 1, 0240001, 025);
    assert(m.f == 07775);
    row(&m, true, URAL1_NO_IDLE, 1, 0240001, 024);
    assert(m.f == 07776 && m.indexing);
    row(&m, true, URAL1_NO_IDLE, 1, 0240001, 024);  /* the last step jumps */
    assert(!m.f && !m.indexing);
    row(&m, true, URAL1_NO_IDLE, 2, 0420100, 024);
    assert(!m.f);

    /* A full loop counts in twos. */
    m.drum[0] = 0254004;
    ural1_fetch(&m, 0);
    ural1_tact(&m);
    assert(m.f == 03773);
    ural1_tact(&m);
    assert(m.f == 03775 && m.pc == 1);
    ural1_tact(&m);
    assert(!m.f && !m.indexing && m.pc == 1);

    for (unsigned width = 0; width <= 04000; width += 04000) {
        m.drum[0] = 0250000 | width;
        ural1_fetch(&m, 0);
        m.f = 07000;
        ural1_tact(&m);
        assert(!m.f && !m.indexing);
        ural1_tact(&m);
        assert(m.pc == 2 && !m.f);
    }
}

static void punched(void)
{
    /* Synthetic two-zone deck. The decimal value is Z13 p.12. */
    static const char deck[] =
        "# First interval marks the zone\n"
        "82000200000\n80000000000\n80000200000\n80000000000\n80000000000\n"
        "80315724000\n80010004000\n80005724000\n80025724000\n"
        "80320000000\n80340000000\n80370000000\n"
        "82000200000\n80000000000\n80000400000\n80000000000\n80000000000\n"
        "84937689432\n";
    struct ural1_zone zones[2];
    struct ural1 m = {.punched = {.zones = zones, .capacity = 2}, .stop_punch = true};
    assert(!ural1_parse_tape(&m.punched, "82000200000", false));
    assert(ural1_parse_tape(&m.punched, deck, false));
    ural1_initial_start(&m);
    assert(m.stop == URAL1_INTERLOCK && m.pc == 1 && m.command == 2);
    ural1_resume(&m);
    assert(m.stop == URAL1_INTERLOCK);
    m.stop_punch = false;
    ural1_resume(&m);
    assert(m.seeking && m.pc == 1 && m.command == 2); /* M106, before search completes */
    assert(!ural1_tact(&m).done && m.length == 7);
    for (unsigned i = 0; i < 7; ++i) {
        struct ural1_event e = ural1_tact(&m);
        assert(e.writes == 1 && e.first == 2+i && e.done == (i == 6));
    }
    assert(m.pc == 2 && m.command == 0315724);
    ural1_pause(&m);
    assert(!ural1_step(&m).done && m.stop == URAL1_PAUSED && m.pc == 2);
    ural1_resume(&m);
    ural1_tact(&m);
    assert(m.decoder == 031 && m.command == 0010004 && m.seeking);
    assert(m.pc == 4); /* Z19–20, selector still displayed at the third address */
    ural1_tact(&m);
    assert(m.pc == 4 && m.command == 05724 && m.decoder == 031);
    struct ural1_event e = ural1_tact(&m);
    assert(e.done && e.writes == 2 && e.first == 01724 && m.pc == 5);
    ural1_tact(&m);
    m.panel_decimal = true;
    assert(!ural1_print(&m).decimal);
    m.printer_decimal = true;
    e = ural1_tact(&m);
    assert(e.output == URAL1_PRINT && e.decimal && e.value == UINT64_C(0623355045031));
    assert(m.print_count == 1);
    m.count_groups = true;
    assert(ural1_tact(&m).output == URAL1_FEED && m.print_count == 2);
    ural1_tact(&m);
    assert(m.stop == URAL1_HALT && m.decoder == 037);

    /* Reject short input, a lost low digit bit and invalid sign tracks. */
    m.drum[01724] = 7;
    for (unsigned i = 0; i < 3; ++i) {
        ural1_reset(&m);
        ural1_resume(&m);
        zones[1].count = i != 0;
        zones[1].rows[0] = i == 1 ? 1 : UINT64_C(0x2000000000);
        ural1_fetch(&m, 2);
        ural1_tact(&m);
        ural1_tact(&m);
        assert(m.stop == URAL1_MEDIA_ERROR && m.drum[01724] == 7);
    }
}

static void magnetic(void)
{
    struct ural1_zone zones[2];
    struct ural1 m = {.magnetic = {.zones = zones, .capacity = 2},
        .drum = {[010] = 0317776, 0031173, 04000, 0314020, 0021173, 022,
                 [03776] = 0123456, 0765432, [0] = 0234567, 0654321},
        .stop_magnetic = true, .s = SIGN-1, .response = URAL1_STOP};
    assert(!ural1_parse_tape(&m.magnetic, "zone 0200\n000001", true));
    assert(!ural1_parse_tape(&m.magnetic, "zone 0001\n000001\nzone 0001\n000002", true));
    assert(ural1_parse_tape(&m.magnetic, "zone 0173\n000001\nzone 1173\n000002", true));
    ural1_fetch(&m, 010);
    ural1_tact(&m);
    assert(m.stop == URAL1_INTERLOCK && m.device == URAL1_RECORD);
    m.stop_magnetic = false;
    ural1_resume(&m);
    ural1_tact(&m);
    assert(m.stop == URAL1_PROTECTED && !m.progress);
    m.magnetic.writable = true;
    m.magnetic_block = true;
    ural1_resume(&m);
    ural1_tact(&m);
    assert(m.stop == URAL1_PROTECTED && zones[1].halves[0] == 2);
    m.magnetic_block = false;
    ural1_resume(&m);
    ural1_tact(&m);
    assert(m.command == 04004 && m.length == 4);
    assert(!ural1_tact(&m).committed && m.progress == 2);
    ural1_reset(&m);
    assert(!m.device && !m.progress && zones[1].count == 1 && zones[1].halves[0] == 2);
    ural1_resume(&m);
    ural1_fetch(&m, 010);
    for (unsigned i = 0; i < 3; ++i)
        ural1_tact(&m);
    ural1_pause(&m);
    assert(!ural1_tact(&m).done && m.progress == 2 && zones[1].count == 1);
    ural1_resume(&m);
    assert(ural1_tact(&m).committed && m.pc == 013);
    assert(zones[0].halves[0] == 1 && zones[1].count == 4);
    assert(zones[1].halves[0] == 0123456 && zones[1].halves[3] == 0654321);
    /* The drum is empty after the two recorded words. */
    assert(!m.stop && !m.phi && !m.s && !m.r);
    for (unsigned i = 0; i < 4; ++i)
        ural1_tact(&m);
    /* S holds the last word read and R the empty cell after it. */
    assert(m.pc == 016 && !m.stop && !m.phi && m.s == UINT64_C(0234567654321) && !m.r);
    for (unsigned i = 0; i < 4; ++i)
        assert(m.drum[020+i] == m.drum[(03776+i) & 03777]);

    m.drum_block = true;
    m.drum[020] = 7;
    ural1_fetch(&m, 013);
    for (unsigned i = 0; i < 4; ++i)
        assert(!ural1_tact(&m).writes);
    assert(m.pc == 016 && m.drum[020] == 7);
    m.drum[015] = 023;
    ural1_fetch(&m, 013);
    ural1_tact(&m);
    ural1_tact(&m);
    assert(m.stop == URAL1_UNSUPPORTED);
}

static void panel(void)
{
    struct ural1 m = {.drum = {[02740] = 0370000, 0200001, [0101] = 0034206}};
    ural1_enter_command(&m, 0222740);
    ural1_step(&m);
    assert(m.stop == URAL1_PAUSED && m.pc == 02740 && m.command == 0370000);
    m.print_mode = 1;
    m.address_stop = true;
    m.stop_address = 02741;
    ural1_resume(&m);
    struct ural1_event e = ural1_tact(&m);
    assert(e.listing && !e.result && e.address == 02740 && e.instruction == 0370000);
    assert(m.stop == URAL1_ADDRESS && m.command == 0200001 && m.decoder == 037);
    m.print_mode = 2;
    e = ural1_step(&m);
    assert(e.listing && e.result && e.accumulator == (1u << 18));
    m.print_mode = 0;
    ural1_enter_number(&m, UINT64_C(0044206000000));
    ural1_enter_command(&m, 0160101);
    m.drum_block = true;
    assert(!ural1_step(&m).writes && m.drum[0101] == 0034206);
    m.drum_block = false;
    ural1_enter_command(&m, 0160101);
    assert(ural1_step(&m).writes == 1 && m.drum[0101] == 0044206);
    m.control_address = 04100;
    assert(ural1_control(&m) == 0044206);
    ural1_erase(&m, true, false, 1500);
    ural1_erase(&m, true, true, 999);
    assert(m.drum[0101] == 0044206);
    ural1_erase(&m, true, true, 1000);
    assert(!m.drum[0101]);
    m.repeat = m.hold_command = true;
    ural1_enter_command(&m, 0200003);
    unsigned pc = m.pc;
    ural1_step(&m);
    assert(m.pc == pc && m.command == 0200003);

    m = (struct ural1){.drum = {0070010, 0070010, [010] = 0200000}, .split = true};
    ural1_fetch(&m, 0);
    assert(!ural1_step(&m).done && m.phase == 1);
    m.split = false;
    assert(ural1_step(&m).done && m.pc == 1);
    assert(ural1_step(&m).done && m.pc == 2);
    ural1_enter_number(&m, SIGN / 2);
    ural1_enter_command(&m, 0010010);
    ural1_step(&m);
    assert(m.phi && m.phi_latch);
    ural1_clear_phi(&m);
    assert(m.phi && !m.phi_latch);
    m.idle = URAL1_NO_IDLE;
    m.response = URAL1_BLOCK;
    ural1_enter_number(&m, SIGN / 2);
    ural1_enter_command(&m, 0010010);
    ural1_step(&m);
    assert(m.phi && !m.phi_latch);

    /* An overflow in tact one of 07 reaches the latch in tact four. */
    m = (struct ural1){.drum = {0070010, [010] = 0200000}, .s = SIGN / 2 + 1};
    ural1_fetch(&m, 0);
    for (unsigned i = 0; i < 4; ++i) {
        assert(!m.phi_latch && m.phi == (i > 0));
        ural1_tact(&m);
    }
    assert(m.phi_latch);
}

/* Each idle tact needs its own press. Panel actions wait for the end of
   the instruction. */
static void presses(void)
{
    struct ural1 m = {.drum = {0300020, 0150011, 0230001, 0310000, 0220000},
                      .s = SIGN / 2, .keys = 1, .print_mode = 2,
                      .address_stop = true, .stop_address = 2};
    ural1_fetch(&m, 0);
    struct ural1_event e = ural1_step(&m);
    assert(e.done && e.listing && m.pc == 1 && m.command == 0150011);
    e = ural1_step(&m);  /* both tacts of 15 */
    assert(!e.done && !e.listing && e.writes == 1 && m.pc == 2 && !m.command);
    assert(m.stop == URAL1_PAUSED);
    e = ural1_step(&m);
    assert(e.done && e.listing && e.address == 1 && e.idle == URAL1_IDLE_RETRY);
    assert(m.stop == URAL1_ADDRESS && m.command == 0230001);
    assert(!ural1_step(&m).listing && m.pc == 4 && m.command == 0310000);
    e = ural1_step(&m);  /* a skipped 31 in the register does not lock the button */
    assert(e.done && e.listing && e.address == 2 && m.pc == 4 && m.command == 0220000);

    /* Stop on phi comes with the second press. Entering a command, a new
       fetch or reset drops the pending tact. */
    m = (struct ural1){.drum = {0010010, 0, 0370000, [010] = 0300000},
                       .s = SIGN / 2, .response = URAL1_STOP};
    for (unsigned i = 0; i < 4; ++i) {
        m.s = SIGN / 2;
        ural1_fetch(&m, 0);
        ural1_step(&m);
        assert(m.stop == URAL1_PAUSED && m.phi && m.pc == 2);
        if (i == 0) {
            e = ural1_step(&m);
            assert(e.done && m.stop == URAL1_OVERFLOW && m.command == 0370000);
        } else if (i == 1) {
            ural1_enter_command(&m, 0220007);
            assert(ural1_step(&m).done && m.decoder == 022 && m.pc == 7);
        } else {
            if (i == 2)
                ural1_reset(&m);
            ural1_fetch(&m, 2);
            assert(ural1_step(&m).done && m.stop == URAL1_HALT);
        }
    }

    /* Repeat holds the counter and still takes the idle tact. */
    m.repeat = true;
    m.response = URAL1_SKIP;
    m.s = SIGN / 2;
    ural1_fetch(&m, 0);
    assert(!ural1_step(&m).done && !m.pc);
    assert(ural1_step(&m).done && !m.pc && m.command == 0010010);
}

#define MS UINT64_C(1000000)

/* One group at 0100 with the tapes given. The first word is A. The start is
   counted from the zone number, 8 or 15 cells into the zone. The times below
   assume two empty cells after a number of one cell. The number and the empty
   cells really take 2 cells more on punched tape and 9 on magnetic tape. A
   lag fills these up to whole turns, so all drum phases stay. There is no
   coast. */
#define A UINT64_C(0123456701234)
static struct ural1_zone tapes[2];
static uint64_t later; /* the whole turns */

static void group(struct ural1 *m, unsigned device, bool full, unsigned first,
                  uint32_t cell, uint64_t start)
{
    static const char punched[] = "82000200000\n80000000000\n80000400000\n"
        "80000000000\n80000000000\n80123456000\n80777777000\n";
    static const char magnetic[] = "zone 0004\n123456701234\n777777777777\n";
    *m = (struct ural1){.punched = {.zones = &tapes[0], .capacity = 1},
                        .magnetic = {.zones = &tapes[1], .capacity = 1, .writable = true}};
    assert(ural1_parse_tape(&m->punched, punched, false));
    assert(ural1_parse_tape(&m->magnetic, magnetic, true));
    m->drum[0100] = 0310000 | full << 11 | first;
    m->drum[0101] = device << 12 | 4;
    m->drum[0102] = full << 11 | first;
    ural1_fetch(m, 0100);
    uint64_t before = device == 1 ? 8 : 15, more = (device == 1 ? 2 : 9) * (uint64_t)cell;
    later = (more + 10*MS - 1) / (10*MS) * (10*MS);
    assert(ural1_set_timing(m, cell, before*cell + start, URAL1_LINE_NS));
    assert(ural1_set_tape_motion(m, device != 1, later - more, 0));
}

static void run(struct ural1 *m)
{
    assert(!ural1_tact(m).done && m->elapsed == 10*MS && !m->s && !m->r);
    assert(!ural1_tact(m).done && !m->s && !m->r);
    assert(ural1_tact(m).done && !m->stop && m->elapsed == m->transfer.done);
}

static void times(const struct ural1 *m, uint64_t sl, uint64_t end, uint64_t stop)
{
    assert(m->transfer.sl == later + sl && m->transfer.end == later + end);
    assert(m->transfer.stop == later + stop && m->elapsed == later + stop + 10*MS);
}

/* One word is transferred. The tape starts at 10 ms with the number cell at
   the heads, so the fifth cell begins at 10+4T. That is the SL of the word.
   Pulse 512-n of a zone ends B1. For n=0 these ends are at 2.211, 4.112,
   6.013 and 7.914 ms and the leading edges at 1.74275 and so on. For n=511
   they are at 0.341658 ms and so on, each begun in the previous zone, at
   1.746408 ms for the one that ends in zone 1. C4 comes at 0.320, 2.221, 4.122, 6.023 ms. */
static void transfer_time(void)
{
    struct ural1 m;
    /* D=62.3 ms. The first pulse is in zone 1, the fourth in zone 0. */
    group(&m, 1, false, 0, URAL1_CELL_NS, 0);
    run(&m);
    times(&m, 62*MS, 72221000, 80*MS);
    /* 100 ms of travel, less 4 ms of lag. */
    assert(m.punched_position == (104+96)*MS && m.magnetic_position == 104*MS);
    assert(!m.drum[1] && m.drum[0] == 0123456);
    /* Rows 2 and 3 of the next cell enter near 67.4 and 70.7 ms. The signal
       of row 4 begins only at 73.375 ms. */
    assert(m.s == 0123456000000 && m.r == UINT64_C(0666666000000));

    /* n=511. The first leading edge at 61.746 ms is too early, so the
       fourth pulse is in zone 1. Row 4 enters at 73.848 ms, before the end. */
    group(&m, 1, false, 01776, URAL1_CELL_NS, 0);
    run(&m);
    times(&m, 62*MS, 74122000, 80*MS);
    assert(m.s == 0123456000000 && m.r == UINT64_C(0777777000000));

    /* Slowest tape. The fourth pulse ends at 77.914 ms, after the last C4. */
    group(&m, 1, false, 0, URAL1_CELL_MAX_NS, 0);
    run(&m);
    times(&m, 67777776, 80320000, 90*MS);
    assert(m.r == UINT64_C(0666666000000));

    /* Fastest tape. The next SL at 69.090905 ms precedes the end. */
    group(&m, 1, false, 0, URAL1_CELL_MIN_NS, 0);
    run(&m);
    times(&m, 57272724, 70320000, 80*MS);
    assert(ural1_print(&m).value == UINT64_C(0777777000000) && !m.r);

    /* Magnetic SL is 30 us later. The tenth row enters at 71.930 ms, the next
       one too late. M3 still brings the lone first digit of the last group. */
    group(&m, 2, true, 0, URAL1_CELL_NS, 0);
    m.drum[0103] = 0054110;
    m.drum[0110] = 0200000;
    run(&m);
    times(&m, 62030000, 72221000, 80*MS);
    assert(m.drum[0] == 0123456 && m.drum[1] == 0701234);
    assert(m.s == A && m.r == UINT64_C(0777777777700));
    /* R brought a sign, so 05 takes 1 + 0377777777700 / 2**35, times 1/2. */
    assert(m.r_sign && !m.sign);
    ural1_tact(&m);
    assert(m.phi && !m.r_sign);
    assert(m.s == A + SIGN/2 + UINT64_C(0377777777700)/2);

    /* The number cell has begun to pass, so the tape goes round. A zone is
       42 cells and two words, 572 ms. The lag is 3 ms and 13 cells lead to the
       SL, so it is at 10+3+572+169.03 ms less 1 ns. D is at 4.33 ms of a turn
       and the pulses in zones 2, 3, 0 and 1. The travel is 757 ms. */
    group(&m, 2, true, 0, URAL1_CELL_NS, 1);
    run(&m);
    later = 0;
    times(&m, 754029999, 764122000, 770*MS);
    assert(m.transfer.origin == 195*MS + 1 && m.transfer.zone == (195+572)*MS);
    assert(m.transfer.loop == 572*MS && m.magnetic_position == 380*MS + 1);
}

/* The defaults of a machine that is never set, from position 0. */
static void tape_motion(void)
{
    /* SL is at 10+50+104+78 ms for 50 ms of lag, 8 cells to the number and 6
       to the end of the word. D=242.3 ms, so the pulses are in zones 1, 2, 3
       and 0. */
    struct ural1 m, fresh = {0};
    group(&m, 1, false, 0, URAL1_CELL_NS, 0);
    m.punched_position = m.magnetic_position = 0;
    m.motion_set = false;
    later = 0;
    fresh = m;
    run(&m);
    times(&m, 242*MS, 252221000, 260*MS);
    assert(m.s == 0123456000000 && m.r == UINT64_C(0666666000000));
    /* 200 ms of travel and two cells of coast. The number is 164 ms away
       round the loop of 286 ms. The lag comes again: 270+10+50+164+78 ms. */
    assert(m.punched_position == 226*MS && !m.magnetic_position);
    m.s = m.r = 0;
    ural1_fetch(&m, 0100);
    for (unsigned i = 0; i < 3; ++i)
        ural1_tact(&m);
    times(&m, 572*MS, 582221000, 590*MS);

    /* 25 ms of lag, 15 cells and 13 cells on magnetic tape: 10+25+195+169.03. */
    m = fresh;
    m.drum[0101] = 2 << 12 | 4;
    run(&m);
    times(&m, 399030000, 410320000, 420*MS);
    assert(m.magnetic_position == (385+26)*MS && !m.punched_position);

    /* Zero is a setting, also for one tape alone. */
    m = fresh;
    assert(ural1_set_tape_motion(&m, false, 0, 0));
    run(&m);
    assert(m.transfer.sl == 192*MS && m.lag[1] == 25*MS && m.coast[1] == 2);
    assert(m.punched_position == m.transfer.stop - 10*MS);
    ural1_reset(&m);
    assert(!m.lag[0] && !m.coast[0]);

    assert(!ural1_set_tape_motion(&m, false, 1000000001, 0));
    assert(!ural1_set_tape_motion(&m, true, 0, 16));
    assert(!m.lag[0] && m.lag[1] == 25*MS && m.coast[1] == 2);
    assert(ural1_set_tape_motion(&m, true, 1000000000, 15) && !m.lag[0]);
}

static void recording_time(void)
{
    /* Two more words are read. The last is at 0000, so n=0. */
    struct ural1 m;
    group(&m, 3, true, 03774, URAL1_CELL_NS, 0);
    m.drum[03774] = 1;
    m.drum[03776] = 0523456, m.drum[03777] = 0701234;
    m.drum[0] = 0765432, m.drum[1] = 0123456;
    run(&m);
    times(&m, 62030000, 72221000, 80*MS);
    /* S has direct code: the sign is in the overflow digit only. */
    assert(m.s == UINT64_C(0523456701234) && !m.extra && !m.sign);
    assert(ural1_print(&m).value == m.s);
    assert(m.r == UINT64_C(0765432123456) && tapes[1].count == 2 && tapes[1].cells == 2);

    /* Fastest tape, last word at n=511. Its first pulse is in zone 1 and ends
       at 62.242658 ms. Zone 0 follows at 70.341658 ms, after the SL of
       69.120905 ms took the other three groups. The end is at 72.221 ms. */
    group(&m, 3, true, 01772, URAL1_CELL_MIN_NS, 0);
    m.drum[01776] = m.drum[01777] = 0777777;
    m.drum[02001] = 0777777; /* one word further, never read */
    run(&m);
    times(&m, 57302724, 72221000, 80*MS);
    assert(m.s == UINT64_C(0000777777777) && m.r == UINT64_C(0777000000000));

    /* Here the extra SL at 70.430 ms and the end of zone 0 at 70.341658 ms
       share the C120 pulse that begins at 70.518 ms. The SL acts first. */
    group(&m, 3, true, 01772, 12080000, 0);
    m.drum[01776] = m.drum[01777] = 0777777;
    run(&m);
    times(&m, 58350000, 72221000, 80*MS);
    assert(m.s == UINT64_C(0000777777777) && m.r == UINT64_C(0777000000000));

    /* The same with halves. The last one is odd and uses zones 2 and 3. */
    group(&m, 3, false, 01775, URAL1_CELL_MIN_NS, 0);
    m.drum[01776] = 0111111, m.drum[01777] = 0777777;
    run(&m);
    times(&m, 57302724, 72221000, 80*MS);
    assert(ural1_print(&m).value == UINT64_C(0777777000000) && !m.r && tapes[1].count == 1);
}

static void clock_time(void)
{
    /* Four tacts of 07, then a skip with its idle tact. */
    struct ural1 m = {.drum = {0070010, 0230001, 0370000, 0370000, [010] = 0200000}, .keys = 1};
    ural1_fetch(&m, 0);
    for (unsigned i = 1; i <= 7; ++i) {
        ural1_tact(&m);
        assert(m.elapsed == i * 10*MS);
    }
    assert(m.stop == URAL1_HALT);
    ural1_tact(&m);
    assert(m.elapsed == 70*MS);
    ural1_reset(&m);
    assert(m.elapsed == 70*MS);

    /* The second and third line wait. A line takes whole tacts. */
    static const struct { uint32_t line; uint64_t second, third; } cases[] = {
        {URAL1_LINE_NS, 610, 1210}, {URAL1_PUNCH_LINE_NS, 410, 810},
        {15000001, 30, 50}, {10000000, 20, 30}, {1, 20, 30}
    };
    for (unsigned i = 0; i < sizeof cases / sizeof *cases; ++i) {
        m = (struct ural1){.drum = {0320000, 0340000, 0320000}, .s = 5, .r = 6};
        assert(ural1_set_timing(&m, URAL1_CELL_NS, 0, cases[i].line));
        ural1_fetch(&m, 0);
        ural1_tact(&m);
        assert(m.elapsed == 10*MS);
        assert(ural1_tact(&m).output == URAL1_FEED && m.elapsed == cases[i].second * MS);
        assert(ural1_tact(&m).output == URAL1_PRINT && m.elapsed == cases[i].third * MS);
        assert(m.s == 5 && m.r == 6);
    }
}

static void settings(void)
{
    struct ural1 m = {0};
    ural1_reset(&m);
    assert(m.cell_time == 13000000 && m.line_time == 600000000 && !m.magnetic_position);
    assert(!ural1_set_timing(&m, 11818180, 7, 1));
    assert(!ural1_set_timing(&m, 14444445, 7, 1));
    assert(!ural1_set_timing(&m, 13000000, 7, 0));
    assert(m.cell_time == 13000000 && m.line_time == 600000000 && !m.start_position);
    assert(ural1_set_timing(&m, 11818181, 7, 1) && ural1_set_timing(&m, 14444444, 8, 2));
    ural1_reset(&m);
    assert(m.cell_time == 14444444 && m.line_time == 2);
    assert(m.punched_position == 8 && m.magnetic_position == 8);
    group(&m, 2, true, 0, URAL1_CELL_NS, 0);
    ural1_tact(&m);
    assert(!ural1_set_timing(&m, 13000000, 0, 1) && !ural1_set_tape_motion(&m, true, 0, 0));
}

#define WORD(m, a) ((uint64_t)(m).drum[a] << 18 | (m).drum[(a)+1])
#define DIGITS (SIGN - 1)

static void put(struct ural1 *m, unsigned a, uint64_t word)
{
    m->drum[a] = word >> 18;
    m->drum[a+1] = word & 0777777;
}

/* Load S with 02 and R with 17, then run one command with operand x. */
static struct ural1 command(unsigned op, uint64_t s, uint64_t r, uint64_t x)
{
    struct ural1 m = {.drum = {0024100, 0174102, op << 12 | 04104}, .response = URAL1_BLOCK};
    if (op != 005)
        m.drum[1] = 0; /* 17 would change the sign trigger */
    put(&m, 0100, s);
    put(&m, 0102, r);
    put(&m, 0104, x);
    ural1_fetch(&m, 0);
    for (unsigned i = 0; i < 3; ++i)
        while (!ural1_tact(&m).done)
            ;
    assert(m.pc == 3);
    return m;
}

static void zeros(void)
{
    for (unsigned signs = 0; signs < 4; ++signs) {
        uint64_t a = signs & 1 ? SIGN : 0, b = signs & 2 ? SIGN : 0;
        bool minus = signs == 1 || signs == 2;
        /* Only a zero multiplicand, a nonzero multiplier and a negative
           product add -0. */
        for (unsigned zero = 1; zero < 4; ++zero) {
            uint64_t y = a | (zero & 1 ? 0 : 5), x = b | (zero & 2 ? 0 : 5);
            bool add = zero == 1 && minus;
            struct ural1 m = command(006, y, 0, x);
            assert(m.s == (add ? NEG_ZERO : 0) && m.extra == (add ? 077 : 0));
            assert(m.omega == add && m.sign == add && !m.r && !m.phi);
            m = command(005, 0, y, x);
            assert(m.s == (add ? NEG_ZERO : 0) && m.omega == add && m.sign == add);
            m = command(005, SIGN, y, x);
            assert(m.s == NEG_ZERO && m.extra == 077 && m.omega && m.sign && !m.r);
            m = command(005, 3, y, x);
            assert(m.s == 3 && !m.extra && !m.sign);
            m = command(005, SIGN | 3, y, x);
            assert(m.s == (NEG_ZERO ^ 3) && m.sign && !m.phi);
        }

        struct ural1 m = command(007, a, 0, b | 5);
        assert(!m.s && !m.extra && !m.omega && !m.phi && !m.sign && !m.r);
        m = command(007, a, 0, b);
        assert(m.s == (minus ? 0 : SIGN | DIGITS) && m.phi && !m.r);
        assert(m.omega == !minus && m.sign == !minus);

        static const uint64_t dividends[] = {6, 7, 1, SIGN / 2, DIGITS};
        for (unsigned i = 0; i < 5; ++i) {
            uint64_t n = dividends[i], even = n + (n & 1);
            m = command(007, a | n, 0, b);
            bool negative = minus && even != SIGN;
            assert(m.s == (negative ? 2*SIGN + even - 1 : 2*SIGN - even));
            assert(m.phi && m.omega == negative && m.sign == negative);
        }
    }
}

/* Commands that read S while the sign trigger and S disagree. */
static void triggers(void)
{
    struct ural1 zero = command(007, 0, 0, 0), m;
    put(&zero, 0106, UINT64_C(0400000000005));
    static const struct { unsigned op; uint64_t s; } cases[] = {
        {016, SIGN | DIGITS}, {032, SIGN | DIGITS},
        {004, NEG_ZERO ^ 5},           /* 0 less 5 */
        {012, NEG_ZERO}, {013, NEG_ZERO ^ 5}, {014, 5},
        {015, 1u << 18}                /* the overflow gives a count of +1 */
    };
    for (unsigned i = 0; i < sizeof cases / sizeof *cases; ++i) {
        m = zero;
        m.drum[3] = cases[i].op << 12 | 04106;
        ural1_fetch(&m, 3);
        struct ural1_event e;
        do {
            e = ural1_tact(&m);
            if (e.output)
                assert(e.value == SIGN);
        } while (!e.done);
        assert(m.s == cases[i].s);
        if (cases[i].op == 016)
            assert(WORD(m, 0106) == SIGN && m.omega == false && m.sign);
        if (cases[i].op == 015)
            assert(WORD(m, 0106) == (SIGN | SIGN/2) && !m.sign && !m.omega);
    }

    /* 05 reads R as zero with the sign left by 07: -0 times 5. */
    m = zero;
    m.s = m.extra = 0;
    m.drum[3] = 0054104;
    put(&m, 0104, 5);
    ural1_fetch(&m, 3);
    ural1_tact(&m);
    assert(m.s == NEG_ZERO && !m.r);

    /* The guards are ones after 0 / 0, so rounding in 05 carries into the
       sign. Omega, the trigger and phi are read before the carry. */
    m = zero;
    m.drum[3] = 0054104;
    put(&m, 0104, 0);
    ural1_fetch(&m, 3);
    ural1_tact(&m);
    assert(m.s == 2*SIGN && !m.extra && !m.omega && !m.sign && m.phi);

    /* 17 with the other sign inverts the digits that 16 stores. */
    m = (struct ural1){.drum = {0024100, 0174102, 0164104}};
    put(&m, 0100, 5);
    put(&m, 0102, SIGN | 9);
    ural1_fetch(&m, 0);
    for (unsigned i = 0; i < 3; ++i)
        ural1_tact(&m);
    assert(m.s == 5 && m.sign && m.r == (SIGN | 9) && WORD(m, 0104) == DIGITS - 5);

    /* After the same 17, 15 looks for a zero digit. Two rotations bring one
       up, together with both leading ones to the sign places. */
    static const struct { uint64_t s, r, stored, count; bool omega, minus; } shifts[] = {
        {SIGN/2 | SIGN/4, SIGN/4 - 1, WORD_ONES, 2, false, true},
        /* No digit reaches R, so the count is -0 although S turns 35 places. */
        {DIGITS, 0, UINT64_C(0700000000000), 0, true, true},
        {WORD_ONES, 0, UINT64_C(0300000000000), 0, true, false}
    };
    for (unsigned i = 0; i < 3; ++i) {
        m.drum[2] = 0154104;
        put(&m, 0100, shifts[i].s);
        put(&m, 0102, (shifts[i].minus ? SIGN : 0) | 9);
        ural1_fetch(&m, 0);
        for (unsigned k = 0; k < 3; ++k)
            ural1_tact(&m);
        assert(m.r == ((shifts[i].minus ? SIGN : 0) | shifts[i].r));
        ural1_tact(&m);
        assert(WORD(m, 0104) == shifts[i].stored && m.omega == shifts[i].omega);
        assert(m.r == (SIGN | shifts[i].count << 18) && m.sign);
    }

    /* 3/4 + 3/4 prints with the overflow digit as its sign. */
    m = command(001, SIGN/4*3, 0, SIGN/4*3);
    assert(m.phi && !m.omega && ural1_print(&m).value == (SIGN | SIGN/2));
}

/* Load R with 17 after a count in S, shift with 11, then run one command. */
static struct ural1 shifted(unsigned count, uint64_t r, unsigned op, uint64_t x)
{
    struct ural1 m = {.drum = {0204000 | count, 0174102, 0110000, op << 12 | 04104},
                      .response = URAL1_BLOCK};
    put(&m, 0102, r);
    put(&m, 0104, x);
    ural1_fetch(&m, 0);
    for (unsigned i = 0; i < 4; ++i)
        ural1_tact(&m);
    return m;
}

static void extra_places(void)
{
    /* T57 p. 55, 11 places to the right. 00 changes nothing. */
    struct ural1 m = shifted(11, UINT64_C(0266515171577), 0, 0);
    assert(m.r == UINT64_C(055523236) && m.r_extra == 033);
    assert(m.s == m.r && m.extra == 033);

    /* T66 p. 63, the first tact of 15 after an overflow. */
    m = (struct ural1){.drum = {0024100, 0034102, 0154104}, .response = URAL1_BLOCK};
    put(&m, 0100, WORD_ONES);
    put(&m, 0102, UINT64_C(0223000000000));
    ural1_fetch(&m, 0);
    for (unsigned i = 0; i < 3; ++i)
        ural1_tact(&m);
    assert(m.s == UINT64_C(01466400000000) && m.extra == 037);
    assert(m.r == UINT64_C(0711377777777) && m.r_extra == 040);
    ural1_tact(&m);
    assert(!m.extra && !m.r_extra);

    /* 3 shifted by one place is 1.5. 05 multiplies all of it by 3/4:
       1.5 + 1.125 rounds to 3 and 1.5 - 1.125 to 0. */
    m = shifted(1, 3, 005, SIGN/4*3);
    assert(m.s == 3 && !m.extra && !m.r_extra);
    m = shifted(1, 3, 005, SIGN | SIGN/4*3);
    assert(!m.s && !m.extra);

    /* A count of -0 leaves the sign of R beside digit 35. 05 then multiplies
       by 1 1/2: -1/2 - 3/4 overflows and -1/2 - 3/16 = -11/16. */
    m = shifted(0, SIGN | SIGN/2, 005, SIGN/2);
    assert(m.s == (NEG_ZERO ^ (SIGN + SIGN/4)) && m.phi && m.omega && !m.r_sign);
    m = shifted(0, SIGN | SIGN/2, 005, SIGN/8);
    assert(m.s == (NEG_ZERO ^ (SIGN/16*11)) && !m.phi && m.omega);
    /* 00 keeps the register, 17 and a shift by one place clear it. */
    assert(shifted(0, SIGN | 1, 0, 0).r_sign);
    assert(!shifted(0, SIGN | 1, 017, SIGN).r_sign && !shifted(1, SIGN | 1, 0, 0).r_sign);

    /* The rounding carry through 35 ones comes too late for phi. The same sum
       by plain addition sets it. */
    for (unsigned unit = 0; unit < 2; ++unit) {
        m = command(005, DIGITS, 1 + unit, SIGN/2);
        assert(m.s == SIGN && !m.extra && m.phi == unit && !m.omega && !m.sign);
    }

    /* 1.5 - 2 = -0.5 has no main digits and prints as -0. */
    m = shifted(1, 3, 003, 2);
    assert(m.s == NEG_ZERO && m.extra == 037 && !m.r_extra && m.omega);
    assert(ural1_print(&m).value == SIGN);

    /* 3.5 / 4 leaves -0.5 after one tact, which counts as equal numbers. */
    m = shifted(1, 7, 007, 4);
    assert(m.s == NEG_ZERO && m.extra == 037 && !m.r_extra);
    while (!ural1_tact(&m).done)
        ;
    assert(m.s == SIGN && !m.extra && m.phi && !m.omega);
}

static void odd_addresses(void)
{
    struct ural1 m = {.drum = {0024101, 0164103, 0124101,
        [0100] = 0111111, 0654321, 0222222, 0333333}};
    ural1_fetch(&m, 0);
    ural1_tact(&m);
    assert(m.r == UINT64_C(0654321000000));
    ural1_enter_number(&m, UINT64_C(0123456765432));
    struct ural1_event e = ural1_tact(&m);
    assert(e.first == 0103 && e.writes == 1);
    assert(m.drum[0102] == 0222222 && m.drum[0103] == 0765432);
    while (m.pc != 3)
        ural1_tact(&m);
    assert(m.r == (0765432 & 0654321));

    /* One word between odd full addresses. The times are those of n=0. */
    group(&m, 2, true, 1, URAL1_CELL_NS, 0);
    m.drum[0] = 7;
    run(&m);
    times(&m, 62030000, 72221000, 80*MS);
    assert(m.drum[0] == 7 && m.drum[1] == 0701234 && !m.drum[2]);
    assert(m.s == A && m.r == UINT64_C(0777777777700) && !m.sign);

    /* The digits 0123456000 less the implicit zero bit. */
    group(&m, 1, true, 1, URAL1_CELL_NS, 0);
    m.drum[0] = 7;
    run(&m);
    times(&m, 62*MS, 72221000, 80*MS);
    assert(m.drum[0] == 7 && m.drum[1] == 0530000 && m.s == 0x91a2b000);

    /* The two words after the last are at 3777 and 0001. */
    group(&m, 3, true, 03775, URAL1_CELL_NS, 0);
    m.drum[03774] = m.drum[03776] = m.drum[0] = 0777777;
    m.drum[03775] = 0123456, m.drum[03777] = 0765432, m.drum[1] = 0654321;
    run(&m);
    times(&m, 62030000, 72221000, 80*MS);
    assert(tapes[1].count == 2 && tapes[1].halves[0] == 0123456 && !tapes[1].halves[1]);
    assert(m.s == UINT64_C(0765432000000) && m.r == UINT64_C(0654321000000));

    /* Ends of different parity. */
    for (unsigned device = 1; device <= 3; ++device) {
        for (unsigned first = 0; first < 2; ++first) {
            group(&m, device, true, first, URAL1_CELL_NS, 0);
            m.drum[0102] ^= 1;
            ural1_tact(&m);
            e = ural1_tact(&m);
            assert(m.stop == URAL1_UNSUPPORTED && !e.writes && !m.drum[0] && !m.drum[1]);
            assert(tapes[1].count == 4 && tapes[1].halves[0] == 0123456);
        }
    }

    /* A negative last word stands in S as overflow and is stored whole. */
    group(&m, 2, true, 0, URAL1_CELL_MIN_NS, 0);
    m.drum[0103] = 0164110;
    run(&m);
    assert(m.s == WORD_ONES && !m.extra && !m.omega && !m.sign);
    ural1_tact(&m);
    assert(WORD(m, 0110) == WORD_ONES);
}

static void bounded(const uint64_t *lamps, unsigned count, uint64_t total)
{
    for (unsigned i = 0; i < count; ++i)
        assert(lamps[i] <= total);
}

/* Shares of a tact, against the film of a real machine where it shows them. */
static void lamp_times(void)
{
    /* A negative dividend lights phi in tact one of 07. An overflow lights it
       in the other three. Otherwise it stays dark (T142 p. 130). */
    static const struct { uint32_t dividend, divisor; bool first, rest; } cases[] = {
        {0500000, 0700000, true, false}, {0100000, 0300000, false, false},
        {0340000, 0261344, false, true}, {0740000, 0661344, true, true},
    };
    for (unsigned c = 0; c < 4; ++c) {
        struct ural1 m = {.response = URAL1_BLOCK, .drum = {[0100] = 0020010,
            0070011, 0020012, [010] = cases[c].dividend, cases[c].divisor}};
        ural1_fetch(&m, 0100);
        ural1_tact(&m);
        for (unsigned i = 0; i < 4; ++i) {
            struct ural1_lamps l = {0};
            ural1_tact_lamps(&m, NULL, &l);
            bool lit = i ? cases[c].rest : cases[c].first;
            assert(l.total == 10000 && (lit ? l.phi > 9000 : l.phi < 500));
            /* The counter stands behind 07. The register holds 07 for three
               tacts and clears early in the fourth. */
            assert(l.counter[1] > 9000 && l.counter[0] < 500 && l.counter[6] == 10000);
            assert(i < 3 ? l.command[12] == 10000 : l.command[12] < 1000);
            assert(l.decoder[0] == 10000 && !l.decoder[4]);
        }
    }

    /* A skipped cell never shows in the counter after a jump that is taken. */
    struct ural1 m = {.drum = {0220003, 0, 0, 0340000}};
    struct ural1_lamps l = {0};
    ural1_fetch(&m, 0);
    ural1_tact_lamps(&m, NULL, &l);
    assert(l.counter[0] > 9000 && l.counter[1] > 9000 && l.counter[2] < 500);

    /* Omega and the command register are lit for a small part of the time. The
       multiplicand moves through R, the sums stand in S. */
    m = (struct ural1){.drum = {0020010, 0060010, 0030010, 0220000, [010] = 0500000}};
    l = (struct ural1_lamps){0};
    ural1_fetch(&m, 0);
    for (unsigned i = 0; i < 40; ++i)
        ural1_tact_lamps(&m, NULL, &l);
    assert(l.total == 400000 && l.omega && l.omega < l.total / 20);
    for (unsigned i = 0; i < 18; ++i)
        assert(l.command[i] < l.total / 10);
    assert(l.r[34] < l.r[20] && l.r[20]);

    /* Phi of an overflow that skips is a short flash (fig. 12.16). */
    m = (struct ural1){.drum = {0010010, [010] = 0300000}, .s = SIGN / 2};
    l = (struct ural1_lamps){0};
    ural1_fetch(&m, 0);
    for (unsigned i = 0; i < 3; ++i)
        ural1_tact_lamps(&m, NULL, &l);
    assert(l.phi && l.phi < 500);

    /* A stopped machine adds nothing. A printer wait counts in full. */
    m = (struct ural1){.drum = {0320000, 0320000, 0370000}, .s = SIGN};
    l = (struct ural1_lamps){0};
    ural1_fetch(&m, 0);
    for (unsigned i = 0; i < 9; ++i)
        ural1_tact_lamps(&m, NULL, &l);
    assert(m.stop == URAL1_HALT && l.total == 620000 && l.total == m.elapsed / 1000);
    assert(l.s[35] > 600000);

    /* Any mix of commands runs alike with and without the lamps. */
    uint64_t seed = 1;
    for (unsigned run = 0; run < 300; ++run) {
        struct ural1 a = {.keys = 5, .response = run % 3};
        for (unsigned i = 0; i < 2048; ++i) {
            seed = seed * UINT64_C(6364136223846793005) + 1442695040888963407u;
            a.drum[i] = seed >> 46;
        }
        a.hold_command = run % 7 == 0;
        a.repeat = run % 11 == 0;
        a.print_mode = run % 13 % 3;
        ural1_fetch(&a, 0);
        struct ural1 b = a;
        l = (struct ural1_lamps){0};
        for (unsigned i = 0; i < 100 && !a.stop; ++i) {
            ural1_tact(&a);
            ural1_tact_lamps(&b, NULL, &l);
            assert(a.s == b.s && a.r == b.r && a.extra == b.extra && a.pc == b.pc &&
                   a.command == b.command && a.phi == b.phi && a.omega == b.omega &&
                   a.stop == b.stop && a.f == b.f && a.elapsed == b.elapsed &&
                   a.phi_latch == b.phi_latch && a.sign == b.sign);
        }
        assert(l.total == a.elapsed / 1000 && !memcmp(a.drum, b.drum, sizeof a.drum));
        bounded(l.s, 37, l.total);
        bounded(l.r, 36, l.total);
        bounded(l.command, 18, l.total);
        bounded(l.decoder, 5, l.total);
        bounded(l.counter, 11, l.total);
        assert(l.omega <= l.total && l.phi <= l.total);
    }
}

int main(void)
{
    lamp_times();
    zeros();
    triggers();
    extra_places();
    odd_addresses();
    transfer_time();
    tape_motion();
    recording_time();
    clock_time();
    settings();
    retry();
    skips();
    modification();
    loops();
    presses();
    arithmetic();
    division();
    control();
    punched();
    magnetic();
    panel();
    return 0;
}
