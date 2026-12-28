/* One machine per WebAssembly instance. No browser timing or transcript here. */
#include "ural1.h"
#include <emscripten/emscripten.h>
#include <string.h>

#define API EMSCRIPTEN_KEEPALIVE
#define CAP 256
static struct ural1 m;
static struct ural1_zone media[3][CAP];
static struct ural1_zone *spare = media[2];
static char buffer[4000001];
static double state[48];
static struct ural1_event event;
static unsigned ticks, changes;
static struct ural1_lamps lamps;
static bool lamps_on;

API char *ural_buffer(void) { return buffer; }
API uint32_t *ural_drum(void) { return m.drum; }
API void ural_boot(void) {
    m = (struct ural1){0};
    m.punched = (struct ural1_media){media[0],0,CAP,false};
    m.magnetic = (struct ural1_media){media[1],0,CAP,false};
    spare = media[2];
    ticks = changes = 0;
    lamps = (struct ural1_lamps){0};
    ural1_reset(&m);
}

/* 0 punched, 1 protected magnetic, 2 blank, 3 eject. Parse before swapping. */
API int ural_mount(unsigned kind, unsigned bytes) {
    if (kind > 3 || bytes >= sizeof buffer || !m.stop || m.device ||
        memchr(buffer,0,bytes)) return 0;
    buffer[bytes] = 0;
    struct ural1_media next = {spare,0,CAP,kind == 2};
    if (kind < 2 && (!ural1_parse_tape(&next,buffer,kind!=0) || !next.count)) return 0;
    struct ural1_media *drive = kind ? &m.magnetic : &m.punched;
    spare = drive->zones;
    *drive = next;
    *(kind ? &m.magnetic_position : &m.punched_position) = m.start_position;
    if (kind) changes = 0;
    return 1;
}

API unsigned ural_zones(void) { return m.magnetic.count; }
API uint32_t *ural_zone(unsigned i) {
    if (i >= m.magnetic.count) return NULL;
    const struct ural1_zone *z=&m.magnetic.zones[i];
    static uint32_t export_zone[2050];
    export_zone[0]=z->number;
    export_zone[1]=z->count;
    memcpy(export_zone+2,z->halves,z->count*sizeof(uint32_t));
    return export_zone;
}

/* ns per tape cell, position of both tapes and ns per printed line. Fails on
   a bad value or during a transfer. */
API int ural_timing(double cell, double start, double line) {
    if (!(cell >= 0 && cell <= UINT32_MAX && line >= 0 && line <= UINT32_MAX &&
          start >= 0 && start <= 9007199254740991.0)) return 0;
    return ural1_set_timing(&m,(uint32_t)cell,(uint64_t)start,(uint32_t)line);
}

/* us each lamp was lit since the last clear, lowest digit first: S 0-36,
   R 37-72, command register 73-90, decoder 91-95, counter 96-106, omega 107,
   phi 108, total 109. The first clear also starts the count. */
API void ural_lamps_clear(void) {
    lamps = (struct ural1_lamps){0};
    lamps_on = true;
}
API double *ural_lamps(void) {
    static double lit[110];
    uint64_t raw[110];
    _Static_assert(sizeof raw == sizeof lamps, "lamp order");
    memcpy(raw,&lamps,sizeof raw);
    for (unsigned i = 0; i < 110; ++i) lit[i]=(double)raw[i];
    return lit;
}

API void ural_switch(unsigned key, unsigned value) {
    switch (key) {
    case 0: m.keys=value & 127; break;
    case 1: m.response=value%3; break;
    case 2: m.drum_block=value; break;
    case 3: m.magnetic_block=value; break;
    case 4: m.stop_punch=value; break;
    case 5: m.stop_magnetic=value; break;
    case 6: m.address_stop=value; break;
    case 7: m.stop_address=value & 03777; break;
    case 8: m.control_address=value & 07777; break;
    case 9: m.repeat=value; break;
    case 10: m.hold_command=value; break;
    case 11: m.split=value; break;
    case 12: m.panel_decimal=value; break;
    case 13: m.printer_decimal=value; break;
    case 14: m.perforate=value; break;
    case 15: m.print_mode=value%3; break;
    case 16: if (!m.device && m.stop) m.magnetic.writable=!value; break;
    case 17: m.count_groups=value; break;
    }
}

API double *ural_action(unsigned action, double value) {
    event=(struct ural1_event){0};
    switch (action) {
    case 1: ural1_initial_start(&m); ticks=0; break;
    case 2: ural1_resume(&m); break;
    case 3: ural1_pause(&m); break;
    case 4: ural1_reset(&m); break;
    case 5: event=ural1_step_lamps(&m,lamps_on ? &lamps : NULL); break;
    case 6: if (!m.stop) {
        event=ural1_tact_lamps(&m,NULL,lamps_on ? &lamps : NULL);
        ticks++;
    } break;
    case 7: ural1_enter_command(&m,(unsigned)value); break;
    case 8: ural1_enter_number(&m,(uint64_t)value); break;
    case 9: event=ural1_print(&m); break;
    case 10: ural1_clear_phi(&m); break;
    case 11: ural1_erase(&m,true,true,(unsigned)value); break;
    }
    if (event.committed) changes++;
    double values[]={m.pc,m.command,m.s,m.r,m.extra,m.omega,m.phi,m.phi_latch,
        m.f,m.decoder,m.device,m.zone,m.progress,m.length,m.stop,ural1_control(&m),
        m.magnetic.writable,ticks,changes,event.output,event.value,event.listing,
        event.address,event.instruction,event.result,event.accumulator,event.decimal,
        event.perforate,event.writes,event.first,m.origin,m.original,m.seeking,
        m.hold_command,m.repeat,m.drum_block,m.magnetic_block,m.split,m.print_mode,m.response,
        event.idle,m.idle,m.elapsed};
    _Static_assert(sizeof values <= sizeof state, "snapshot capacity");
    memcpy(state,values,sizeof values);
    return state;
}
