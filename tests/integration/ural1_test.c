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
    struct ural1_arithmetic t;
    ural1_tact_trace(&m, &t);
    assert(t.op == 005 && t.phase == 1 && t.correction == -1);
    assert(t.product.unrounded == UINT64_C(0170671777775620));
    assert(t.product.partials[34] == t.product.unrounded);
    assert(m.s == UINT64_C(01706717777755) && m.extra == 077);
    assert(!m.r && m.omega && !m.phi);

    /* Yushchenko p. 210. 06 distinguishes the position of the zero.
       Two zeros use the diagnostic parity convention. */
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
            bool minus = pos != 0 && (signs == 1 || signs == 2);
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
    assert(!m.stop && !m.phi && m.s == SIGN-1);
    for (unsigned i = 0; i < 4; ++i)
        ural1_tact(&m);
    assert(m.pc == 016 && !m.stop && !m.phi && m.s == SIGN-1);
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
    assert(m.phi && m.phi_lamp);
    ural1_clear_phi(&m);
    assert(m.phi && !m.phi_lamp);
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

int main(void)
{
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
