#include "machine.h"
#include "isa.h"
#include <string.h>

/* Idle P3 logic mode C writes all high even with unknown operands.
 * Candidate D26 strobe during initialization and after a bus store. */
static void idle_write(iskra_state *s) {
  iskra_datapath bus = iskra_p3(s->regs, 0x3f, 0, (iskra_byte){0}, (iskra_byte){0});
  iskra_p3_write(&s->regs, bus, true, false, false);
}

static bool store_accumulator(iskra_state *next, const iskra_state *old) {
  next->route = iskra_route_bus(old->commands_n, (iskra_sources){.m3=old->regs.rgcm});
  if (next->route.p3_select != 2) return false;
  iskra_p2_load(&next->p2, ISKRA_FROM_M4, ISKRA_KEEP, next->route.m4, (iskra_word){0});
  if (old->experiment.writeback) idle_write(next);
  return true;
}

static void entry(iskra_machine *m, bool key) {
  iskra_start(&m->state.seq, key, m->profile.x1_30_low);
  m->state.seq.usp_valid = true; /* P6 D31.2 clear */
  m->state.timer = (iskra_timing){0};
  m->state.events = 0;
  m->state.bcd = (iskra_decimal){0};
  m->state.second_bank = false;
  m->state.io=(iskra_io_port){0};
  m->state.saved_ap=m->state.page_operand=0;
  m->state.index_n=(iskra_byte){0};
  m->state.address_latch = (iskra_byte){0};
  m->state.rso_enable = m->state.tgr_n = ISKRA_X;
  m->state.call_withdrawn = m->state.cpu_call = m->state.read_unrouted = false;
  m->state.memory = (iskra_memory_bus){0};
  m->state.regs = (iskra_registers){0};
  if (m->state.experiment.writeback) idle_write(&m->state);
  m->state.route = (iskra_route){0};
  /* P2 XL1 cells have port writes, no asynchronous clear. A held
   * Reset supplies no port strobes. Power has already cleared knowledge. */
  if (!key) m->state.p2 = (iskra_p2_registers){0};
  m->state.ao_n = (iskra_byte){0};
  m->state.sample = (iskra_datapath){0};
  m->state.sampled = false;
  m->state.commands_n = 0x1ff;
  m->state.request = !key;
  m->state.reset = key;
}

void iskra_machine_power(iskra_machine *m) {
  m->state = (iskra_state){.ready = true, .memory_ready = true};
  m->state.experiment = m->profile.experiment;
  if (m->state.experiment.ram_exec) memcpy(m->state.program,m->rom,8192);
  entry(m, false);
}

bool iskra_machine_init(iskra_machine *m, const uint8_t *rom, size_t size, iskra_profile profile) {
  if (!m || !rom || size != ISKRA_ROM_SIZE ||
      (profile.experiment.probe_common && (!profile.experiment.probe_unlisted || !profile.experiment.writeback)) ||
      (profile.experiment.probe_unlisted && (!profile.strict_data || !profile.experiment.retire)) ||
      (profile.experiment.read_w && profile.experiment.read != ISKRA_READ_PLUS) ||
      (profile.experiment.empty_expansion && !profile.experiment.writeback) ||
      (profile.experiment.writeback && (!profile.experiment.local_cpu_byte ||
        !profile.experiment.group_k || !profile.experiment.read)) ||
      (unsigned)profile.experiment.group_k > ISKRA_K_PRESET_MINUS ||
      (profile.experiment.select4.known & 3) ||
      (profile.experiment.select4.value & ~profile.experiment.select4.known) ||
      (unsigned)profile.experiment.read > ISKRA_READ_PLUS ||
      (profile.experiment.select6.known & 15) ||
      (profile.experiment.select6.value & ~profile.experiment.select6.known) ||
      (profile.experiment.select5.known & 15) ||
      (profile.experiment.select5.value & ~profile.experiment.select5.known))
    return false;
  m->valid = NULL;
  m->rom = rom;
  m->profile = profile;
  iskra_machine_power(m);
  return true;
}

void iskra_machine_reset(iskra_machine *m, bool down) {
  iskra_contact(&m->state.keyboard, ISKRA_RESET, down);
  if (down == m->state.reset)
    return;
  if (down) {
    entry(m, true);
  } else {
    m->state.reset = false;
    m->state.request = true;
  }
}

bool iskra_machine_contact(iskra_machine *m, unsigned sw, bool down) {
  if (sw == ISKRA_RESET) {
    iskra_machine_reset(m, down);
    return true;
  }
  return iskra_contact(&m->state.keyboard, sw, down);
}

static const uint8_t *program(const iskra_machine *m) {
  return m->state.experiment.ram_exec ? m->state.program : m->rom;
}

static bool present(const iskra_machine *m, unsigned address) {
  return (m->state.experiment.ram_exec && address>=8192) || !m->valid || m->valid[address];
}

iskra_bus iskra_machine_observe(const iskra_machine *m) {
  return iskra_observe(&m->state.seq, program(m));
}

iskra_state iskra_machine_save(const iskra_machine *m) { return m->state; }

bool iskra_machine_load(iskra_machine *m, const iskra_state *s) {
  iskra_experiment e = m->profile.experiment;
  if (!s || s->experiment.read != e.read ||
      s->experiment.group_k != e.group_k ||
      s->experiment.arithmetic_c4 != e.arithmetic_c4 ||
      s->experiment.read_w != e.read_w ||
      s->experiment.subtract != e.subtract || s->experiment.fields != e.fields ||
      s->experiment.indexed_rom != e.indexed_rom || s->experiment.retire != e.retire ||
      s->experiment.peripheral != e.peripheral ||
      s->experiment.probe_common != e.probe_common ||
      s->experiment.probe_unlisted != e.probe_unlisted ||
      s->experiment.expansion != e.expansion || s->experiment.decimal != e.decimal ||
      s->experiment.ram_exec != e.ram_exec ||
      (e.ram_exec && memcmp(s->program,m->rom,8192)) ||
      s->second_bank > (e.ram_exec ? 3 : e.expansion ? 1 : 0) ||
      (s->bcd.phase && (!e.decimal || s->bcd.phase>5 || s->bcd.dst>7 ||
        s->bcd.src<8 || s->bcd.src>23 || s->cpu_call || s->io.pending)) ||
      (s->io.pending && (!e.peripheral || s->cpu_call || s->reset)) ||
      s->memory.request.field>2 || (s->memory.request.field && (!e.fields || s->memory.request.wide)) ||
      s->experiment.writeback != e.writeback ||
      s->experiment.empty_expansion != e.empty_expansion ||
      s->experiment.select4.known != e.select4.known ||
      s->experiment.select4.value != e.select4.value ||
      s->experiment.local_cpu_byte != e.local_cpu_byte ||
      s->experiment.released_high != e.released_high ||
      s->experiment.explicit_b != e.explicit_b ||
      s->experiment.select6.value != e.select6.value ||
      s->experiment.select6.known != e.select6.known ||
      s->experiment.select5.value != e.select5.value ||
      s->experiment.select5.known != e.select5.known ||
      s->commands_n > 0x1ff || (s->memory.answered && !s->memory.pending) ||
      (s->cpu_call && (!s->memory.pending || s->reset)) ||
      (s->call_withdrawn && (!s->cpu_call || !s->memory.answered ||
                             s->read_unrouted == s->memory.request.write)) ||
      (s->cpu_call && !s->call_withdrawn && s->read_unrouted) ||
      (unsigned)s->tgr_n > ISKRA_HIGH || (unsigned)s->rso_enable > ISKRA_HIGH ||
      (unsigned)s->wide_n > ISKRA_HIGH || (unsigned)s->upper_n > ISKRA_HIGH ||
      (s->memory.pending && s->memory.request.address >= 2048) ||
      s->regs.w0 > ISKRA_HIGH || s->regs.w1 > ISKRA_HIGH || s->regs.w2 > ISKRA_HIGH ||
      s->seq.x1_30_low != m->profile.x1_30_low || s->seq.sp >= 16 ||
      s->seq.page >= 64 || s->timer.period >= 4 || s->timer.phase >= 3 ||
      s->reset != iskra_reset_pressed(&s->keyboard))
    return false;
  m->state = *s;
  return true;
}

typedef struct {
  bool pv, ret, pk, tab, branch, indirect, carry_page, memory, store, load_rso, group_k, k_minus, short_a, literal, condition, arithmetic;
  bool group_a, k1, short_read, indirect_store, group_b, b_store;
  bool minus,exchange,poll,command;
  unsigned field,pins;
} controls;

static controls decode(uint8_t byte, iskra_experiment e) {
  iskra_decode d = iskra_decode_byte(byte);
  controls c = {
    .pv = byte < 32,                     /* P5 D5 pin 7 */
    .ret = d.p4_d3 & (1u << 12),
    .pk = d.p4_d3 & (1u << 9),
    .tab = d.p4_d1 & (1u << 6),
    .branch = d.p4_d1 & (1u << 15),
    .indirect = d.p5_d2 & 0x8080,
    .carry_page = d.p4_d3 & (1u << 10),
    .memory = d.p4_d1 & 0x30,
    .group_k = d.p5_d3 & 0x0cc0,
    .k_minus = d.p5_d3 & ((1u << 6) | (1u << 10)), /* P5 D18.2 (drawing 2) */
    .group_a = d.p5_d2 & 0xfcfc,
    .k1 = d.p5_d3 & 0xc0,
    .short_read = d.p5_d2 & (1u << 6),
    .indirect_store = d.p5_d2 & (1u << 15),
    .group_b = (byte & 0xb0) == 0x80,
    .b_store = (byte & 0xf0) == 0xc0,
    .short_a = d.p5_d2 & (1u << 14),
    .load_rso = d.p4_d3 & (1u << 4),
    .store = d.p4_d1 & 0x20,
    .literal = d.p4_d1 & 0xf,
    .condition = d.p4_d1 & 0x7000,
    .arithmetic = d.p4_d3 & ((1u << 5) | (1u << 6)) /* X9:24,29 */
  };
  /* P5 D2 selects octets in the add/store groups. D3 selects
   * quartets in the subtract group, excluding the K lines. */
  if (e.subtract && (byte & 0xc0)==0x40 && !c.group_k) {
    c.minus=true;
    if (!(byte & 0x30)) c.group_b=true;
    else if ((byte & 0x30)==0x30) {
      c.short_read=!(byte&8);
      c.indirect=!!(byte&8);
    }
  }
  if (e.fields && (byte&0xc0) && !c.group_k &&
      ((byte&0x30)==0x10 || (byte&0x30)==0x20) && (byte>=128 || e.subtract)) {
    c.field=(byte>>4)&3;
    c.indirect=!!(byte&8);
    c.indirect_store=c.indirect && byte>=192;
    c.short_a=!c.indirect && byte>=192;
    c.short_read=!c.indirect && byte<192;
  }
  if (c.indirect) c.group_a=true;
  if (e.peripheral) {
    c.exchange=!!(d.p4_d1 & 128);
    c.poll=!!(d.p4_d1 & 256);
    c.command=!!(d.p4_d1 & 512);
  }
  if (iskra_cycle_pin(byte) || (c.field && c.indirect)) c.pins |= ISKRA_P3_105;
  if (!c.pk) c.pins |= ISKRA_P3_227;
  if (c.arithmetic) {
    c.pins |= ISKRA_P3_231;
    if (e.decimal) c.pins &= ~ISKRA_P3_105;
  }
  return c;
}

/* Subset of P6 D30/D33 for address writes. During II.t1 a requested
 * continuation selects ROM. PV at II.t2 selects RgM/USP. */
static unsigned source(controls c, bool request, unsigned lines) {
  if ((c.short_a || c.short_read || c.indirect) && (lines & 2)) return 5;
  if (c.group_b && (lines & 2)) return 6;
  if (c.group_k && (lines & 2)) return 4;
  if (c.ret && (lines & 6)) return 1;
  if (c.pv && (lines & 32)) return 7;
  if (request && (c.pins & ISKRA_P3_105) && (lines & 16)) return 2;
  return 8;
}

static bool capture_due(const iskra_state *s) {
  return !s->reset && s->request && !s->timer.period && !s->timer.phase &&
         !s->timer.q1 && !s->timer.q2;
}

static void sample_literal(iskra_state *s) {
  iskra_decode d = iskra_decode_byte(s->seq.rgm);
  /* P5 D11/D8 at II.t1. P4 D28 inhibits plus for AVDC. */
  unsigned pins = ISKRA_MINUS_N;
  if (d.p4_d1 & 7) pins |= ISKRA_PLUS_N;
  if (!(d.p5_d1 & 1)) pins |= ISKRA_DC_N;
  if (!(d.p5_d1 & 2)) pins |= ISKRA_AND_N;
  if (!(d.p5_d1 & 4)) pins |= ISKRA_V_N;
  s->sample = iskra_p3(s->regs, pins, s->route.p3_select, s->route.m1, (iskra_byte){0});
  s->sampled = true;
}

iskra_memory_controls iskra_machine_memory_controls(const iskra_state *s) {
  iskra_memory_controls p = {
    .access = (s->events & ISKRA_EV_ACCESS_SET) || s->cpu_call,
    .call = s->cpu_call && !s->call_withdrawn, .answer = s->memory.answered
  };
  if (!p.access) return p;
  controls c = decode(s->seq.rgm,s->experiment);
  if (c.memory || (c.short_a && s->experiment.local_cpu_byte) ||
      (s->experiment.writeback && (c.k1 || c.short_read || c.indirect || c.group_b))) {
    /* D25 Q2 -> D8.2 -> D5 M22. D21 inverts the command
     * for the active-high P2 write trigger. */
    unsigned mux = iskra_route_bus(s->commands_n, (iskra_sources){0}).p3_select;
    p.write = (mux & 2) ? ISKRA_HIGH : ISKRA_LOW;
    if (s->cpu_call) p.wide_n = s->memory.request.wide ? ISKRA_LOW : ISKRA_HIGH;
    else if (s->experiment.local_cpu_byte) p.wide_n = ISKRA_HIGH;
    else p.wide_n = s->wide_n;
  }
  p.drive = 15 | (s->tgr_n == ISKRA_HIGH ? 240 : 0) |
            (s->rso_enable == ISKRA_HIGH ? 0xff00 : 0);
  p.address = iskra_p2_direct_address(s->address_latch, s->p2.rso);
  p.address.amp_n.known &= p.drive >> 1;
  p.address.amp_n.data &= p.address.amp_n.known;
  iskra_word source = {(p.address.amp_n.data << 1) | (p.address.upper_n == ISKRA_HIGH),
                       (p.address.amp_n.known << 1) | (p.address.upper_n != ISKRA_X)};
  unsigned pulls = s->experiment.released_high ? 0xff00 : ISKRA_P2_PULLS;
  if (s->rso_enable == ISKRA_X) pulls = 0;
  p.resolved_n = iskra_resolve_pins(source, p.drive, pulls, 0);
  bool mixed = s->experiment.local_cpu_byte && (s->amp_high_n.known || s->upper_n || s->wide_n);
  unsigned range_mask=s->experiment.ram_exec ? 0xc000 : s->experiment.expansion ? 0xe000 : 0xf000;
  p.eligible = !mixed && p.write && p.wide_n == ISKRA_HIGH && p.resolved_n.known == 0xffff &&
               (p.resolved_n.data & range_mask)==range_mask;
  return p;
}

/* A held CPU call suspends the sequencer. Service edges describe ordering,
 * not a measured P1 latency. Resolve the address only once per call. */
static bool start_call(iskra_state *s) {
  iskra_memory_controls p = iskra_machine_memory_controls(s);
  if (!p.write || !p.wide_n) return false;
  if (s->experiment.local_cpu_byte && !p.eligible) {
    if (!s->experiment.empty_expansion || p.resolved_n.known != 65535 ||
        (p.resolved_n.data & 0xf000) == 0xf000 || s->amp_high_n.known ||
        s->upper_n || s->wide_n) return false;
    /* Optional missing-board timeout. Never alias high addresses onto P1. */
    if (p.write == ISKRA_LOW) {
      iskra_p2_load(&s->p2, ISKRA_FROM_MP, ISKRA_KEEP, (iskra_byte){0},
                    (iskra_word){255,255});
      s->read_unrouted = true;
    }
    s->events = ISKRA_EV_TIMEOUT;
    ++s->edges;
    return true;
  }
  unsigned address;
  s->second_bank=false;
  iskra_level upper = s->upper_n;
  if (s->amp_high_n.known || upper) {
    /* Legacy settled word-coordinate fixture. Never mix a partial
     * override with the register-derived address. */
    if (s->ao_n.known != 255 || s->amp_high_n.known != 255 ||
        (s->wide_n == ISKRA_HIGH && !upper)) return false;
    address = 0xffff ^ ((s->amp_high_n.value << 8) | s->ao_n.value);
  } else {
    if (!p.eligible) return false;
    upper = (p.resolved_n.data & 1) ? ISKRA_HIGH : ISKRA_LOW;
    address = (p.resolved_n.data ^ 0xffff) >> 1;
    s->second_bank = address>>11;
    address &= 2047;
  }
  iskra_word raw = iskra_p2_output(s->p2);
  iskra_memory_request request = {
    .address = address,
    .write = p.write == ISKRA_HIGH, .wide = p.wide_n == ISKRA_LOW, .upper = upper == ISKRA_LOW,
    .data = {~raw.data & raw.known, raw.known}
  };
  controls c=decode(s->seq.rgm,s->experiment);
  if (!c.indirect || s->timer.period) request.field=c.field;
  if (request.field && request.write) {
    unsigned shift=request.field==2 ? 4 : 0;
    request.data.data=(request.data.data & 15)<<shift;
    request.data.known=(request.data.known & 15)<<shift;
  }
  if (!iskra_memory_begin(&s->memory, request)) return false;
  s->cpu_call = true;
  s->events = ISKRA_EV_CALL;
  ++s->edges;
  return true;
}

static iskra_result service_call(iskra_state *s) {
  iskra_memory_bus *bus = &s->memory;
  if (!bus->answered) {
    if (!s->memory_ready) return ISKRA_MEMORY_WAIT;
    if (s->second_bank>=2) {
      /* A data transaction suspends the sequencer. A subsequent fetch
       * sees the write on the answer edge, including field stores. */
      iskra_memory_request r=bus->request;
      if (!s->experiment.ram_exec || r.wide) return ISKRA_NEED_MEMORY_CONTROL;
      unsigned address=4096*s->second_bank + 2*r.address + r.upper;
      unsigned mask=r.field==1 ? 15 : r.field==2 ? 240 : 255;
      if (r.write) {
        if ((r.data.known & mask)!=mask) return ISKRA_UNKNOWN_INPUT;
        s->program[address]=(s->program[address]&~mask)|(r.data.data&mask);
      } else bus->response=(iskra_word){s->program[address],255};
      bus->answered=true;
    } else if (!iskra_memory_answer(bus, s->second_bank ? &s->expansion : &s->ram)) return ISKRA_NEED_MEMORY_CONTROL;
    s->events = ISKRA_EV_ANSWER;
  } else if (!s->call_withdrawn) {
    if (!bus->request.write) {
      iskra_word mp = {~bus->response.data & bus->response.known, bus->response.known};
      iskra_p2_load(&s->p2, ISKRA_FROM_MP, bus->request.wide ? ISKRA_FROM_MP : ISKRA_KEEP,
                    (iskra_byte){0}, mp);
      s->read_unrouted = true;
    }
    s->call_withdrawn = true;
    s->events = ISKRA_EV_DROP_CALL;
  } else {
    iskra_memory_release(bus);
    s->call_withdrawn = false;
    s->cpu_call = false;
    s->events = ISKRA_EV_RELEASE;
  }
  ++s->edges;
  return ISKRA_PROGRESS;
}

/* Candidate settled arithmetic edge outside IV.t2. D1.3 inverts 106.
 * With comparison disabled, the D14.1/D11 path can pass net 03.
 * Keep the old isolated f0 experiment when that term is unqualified. */
static void commit_bus(iskra_state *s, iskra_datapath bus, bool clock_w, bool avdc) {
  iskra_p3_write(&s->regs, bus, true, clock_w, avdc);
  if (clock_w && !avdc && s->experiment.arithmetic_c4)
    s->regs.w1 = bus.c4_n;
}

iskra_profile iskra_circuit_boot(void) {
  return (iskra_profile){.strict_data=true,.experiment={
    .local_cpu_byte=true,.released_high=true,.writeback=true,.empty_expansion=true,
    .select4={252,252},.select5={224,240},.select6={208,240},.explicit_b=true,
    .read=ISKRA_READ_PLUS,.group_k=ISKRA_K_PRESET_PLUS,.arithmetic_c4=true,.read_w=true,
    .subtract=true,.fields=true,.indexed_rom=true,.peripheral=true,.retire=true,.decimal=true}};
}

/* Candidate input transfer: cleared accumulator, complemented M1, plus.
 * Neither exchange nor table access clocks arithmetic flags. */
static void input_transfer(iskra_state *s, iskra_byte raw, bool external) {
  idle_write(s);
  s->regs.w0=ISKRA_LOW;
  s->route=iskra_route_bus(external ? 0x1ff^ISKRA_IO_A_N : 0x1ff,
                            (iskra_sources){.io={raw},.m3=raw});
  s->sample=iskra_p3(s->regs,0x3d,0,s->route.m1,(iskra_byte){0});
  commit_bus(s,s->sample,false,false);
}

bool iskra_machine_reply(iskra_machine *m, iskra_reply reply) {
  iskra_state *s=&m->state;
  if (!s->io.pending || reply.status < -1 || reply.status>15) return false;
  s->io.pending=false;
  s->io.answered=reply.status>=0;
  s->io.status=s->io.answered ? reply.status : 0;
  if (s->io.answered && reply.valid_mask) s->io.input=reply.data & reply.valid_mask;
  input_transfer(s,(iskra_byte){255-s->io.status,255},true);
  s->regs.w1=s->io.answered ? ISKRA_HIGH : ISKRA_LOW;
  s->regs.w2=ISKRA_LOW;
  s->events=ISKRA_EV_IO_REPLY;
  ++s->edges;
  return true;
}

/* P6 AP mux input zero. Index selection is a hypothesis about strobes,
 * not a direct jump. AP and the original page remain separate until III. */
static bool load_m2(iskra_state *s, const uint8_t *rom, iskra_pulse pulse, uint8_t raw) {
  return iskra_apply(&s->seq,rom,(iskra_control){.pulse=pulse,.select=0,.m2=raw});
}

static bool available(const iskra_machine *m) {
  return present(m,iskra_machine_observe(m).address);
}

/* Reject unsupported experimental inputs before capture. The private
 * read port leaves the modeled bus, timing and transaction stream intact. */
static iskra_result check_capture(iskra_machine *m, iskra_bus bus) {
  iskra_state *s=&m->state;
  if (iskra_unresolved(bus.data)) return ISKRA_UNLISTED;
  if (bus.data==0x33 && !(s->seq.written & (1u<<s->seq.sp))) return ISKRA_NEED_STACK;
  /* Check the whole selected decimal span before any byte is stored.
   * Keep the original ALU stop for the documented instructions. */
  bool decimal=s->experiment.decimal && (bus.data==0x35 || bus.data==0x36);
  if (!decimal && bus.data!=0x38 && bus.data!=0x3d && bus.data!=0x3e) return ISKRA_PROGRESS;
  if (s->regs.rgcm.known!=255) return ISKRA_UNKNOWN_INPUT;
  unsigned a=255-s->regs.rgcm.value;
  if (bus.data==0x38) {
    unsigned arg=iskra_next(bus.address,1), slot=iskra_next(bus.address,2+a);
    if (!present(m,arg) || !present(m,slot)) return ISKRA_ROM_HOLE;
    return program(m)[arg]>63 ? ISKRA_ALIAS_PAGE : ISKRA_PROGRESS;
  }
  unsigned first=(a&8 ? 8 : 16)+(a&7);
  for (unsigned i=0; i<8-(a&7); ++i) {
    for (unsigned j=0; j<2; ++j) {
      unsigned addr=i+(j ? first : 0);
      iskra_memory_bus port={0};
      iskra_memory_request req={.address=addr/2,.upper=addr&1};
      if (!iskra_memory_begin(&port,req) || !iskra_memory_answer(&port,&s->ram))
        return ISKRA_NEED_MEMORY_CONTROL;
      if (port.response.known!=255) return ISKRA_UNKNOWN_INPUT;
      if ((port.response.data&15)>9 || (port.response.data>>4)>9)
        return decimal ? ISKRA_NEED_ALU : ISKRA_ALIAS_DIGIT;
    }
  }
  return ISKRA_PROGRESS;
}

/* §1.10: transaction-level candidate. Hold the period counter while the
 * two reads, two P3 digit slices and write complete. Only valid BCD digits
 * are covered. The actual IV.t2 correction strobes remain unresolved. */
static iskra_result decimal_edge(iskra_state *s) {
  iskra_decimal *d=&s->bcd;
  unsigned event=0;
  if (d->phase==3 || d->phase==4) {
    unsigned shift=d->phase==3 ? 0 : 4;
    unsigned a=(d->a>>shift)&15, b=(d->b>>shift)&15;
    if (a>9 || b>9) return ISKRA_NEED_ALU;
    iskra_registers r={.rgcm={255-a,255},
      .w0=(d->minus ^ d->borrow_or_carry) ? ISKRA_HIGH : ISKRA_LOW};
    s->sample=iskra_p3(r,d->minus ? 0x3e : 0x3d,0,(iskra_byte){255-b,255},(iskra_byte){0});
    unsigned raw=(~s->sample.f.value)&15;
    bool carry=s->sample.c4_n==ISKRA_HIGH;
    d->borrow_or_carry=d->minus ? !carry : carry || raw>9;
    if (d->borrow_or_carry) raw=(raw+(d->minus ? 10 : 6))&15;
    d->a=(d->a & ~(15u<<shift)) | (raw<<shift);
    iskra_level w=d->borrow_or_carry!=d->minus ? ISKRA_HIGH : ISKRA_LOW;
    if (!shift) s->regs.w1=w;
    else s->regs.w2=d->minus && d->src>=16 ? s->regs.w1 : w;
    ++d->phase;
  } else if (!s->memory.pending) {
    unsigned addr=d->phase==1 ? d->src : d->dst;
    iskra_memory_request request={.address=addr>>1,.upper=addr&1,
      .write=d->phase==5,.data={d->a,255}};
    if (!iskra_memory_begin(&s->memory,request)) return ISKRA_NEED_MEMORY_CONTROL;
    event=ISKRA_EV_CALL;
  } else if (!s->memory.answered) {
    if (!s->memory_ready) return ISKRA_MEMORY_WAIT;
    if (!iskra_memory_answer(&s->memory,&s->ram)) return ISKRA_NEED_MEMORY_CONTROL;
    event=ISKRA_EV_ANSWER;
  } else {
    if (d->phase!=5 && s->memory.response.known!=255) return ISKRA_UNKNOWN_INPUT;
    if (d->phase==1) d->b=s->memory.response.data;
    if (d->phase==2) d->a=s->memory.response.data;
    iskra_memory_release(&s->memory);
    event=ISKRA_EV_RELEASE;
    if (d->phase!=5) ++d->phase;
    else if ((d->src&7)==7) {
      idle_write(s);
      d->phase=0;
    } else {
      ++d->src;
      ++d->dst;
      /* П5 D20.4 counts D21 and D22 down together. Neither borrows. */
      s->ao_n.value=(uint8_t)(s->ao_n.value-0x11);
      d->phase=1;
    }
  }
  ++s->edges;
  s->events=event;
  return ISKRA_PROGRESS;
}

iskra_result iskra_machine_tick(iskra_machine *m) {
  const iskra_state *old = &m->state;
  if (old->reset) return ISKRA_HELD_RESET;
  if (old->io.pending) return ISKRA_IO_WAIT;
  if (old->bcd.phase) return decimal_edge(&m->state);
  if (old->cpu_call) return service_call(&m->state);
  if (old->read_unrouted && old->experiment.writeback &&
      decode(old->seq.rgm,old->experiment).indirect && old->timer.period == 0) {
    /* First reply is the pointer. Hold RIO until II.t1 samples it. */
    m->state.read_unrouted = false;
    m->state.commands_n = 0x1ff ^ ISKRA_RIO_N;
    m->state.events = 0;
  m->state.bcd = (iskra_decimal){0};
  m->state.second_bank = false;
    ++m->state.edges;
    return ISKRA_PROGRESS;
  }
  if (old->read_unrouted && old->experiment.read != ISKRA_READ_STOP &&
      old->experiment.local_cpu_byte) {
    /* Candidate post-reply strobe. Never supply an accumulator value
     * directly. The ALU still depends on RIO, RgCM and W0. */
    iskra_state *s = &m->state;
    s->route = iskra_route_bus(0x1ff ^ ISKRA_RIO_N, (iskra_sources){.rio=s->p2.rio});
    controls c=decode(s->seq.rgm,s->experiment);
    if (c.field) {
      unsigned sh=c.field==2 ? 4 : 0;
      s->route.m1=(iskra_byte){240|((s->route.m1.value>>sh)&15),
                                240|((s->route.m1.known>>sh)&15)};
    }
    unsigned pins = s->experiment.read == ISKRA_READ_PLUS ? 0x3d : 0x3f;
    if (c.minus) { pins=0x3e; s->regs.w0=ISKRA_HIGH; }
    s->sample = iskra_p3(s->regs, pins, s->route.p3_select, s->route.m1, (iskra_byte){0});
    commit_bus(s, s->sample, s->experiment.read_w, false);
    s->read_unrouted = false;
    s->events = ISKRA_EV_READ_ACC;
    ++s->edges;
    return ISKRA_PROGRESS;
  }
  if (old->read_unrouted && m->profile.strict_data) return ISKRA_NEED_READ_PATH;
  if (old->request && !old->ready) return ISKRA_ROM_WAIT;
  if (old->memory.pending) return ISKRA_MEMORY_WAIT;
  iskra_state next;
  memcpy(&next, old, offsetof(iskra_state, ram));
  controls c = decode(old->seq.rgm,old->experiment);
  /* P4 D1 outputs 10/11 and D3 pins 7/11 have no traced loads.
   * In this trial keep the real decoder and common clocks running.
   * Do not infer a second ROM access from the period alone. */
  bool common = false;
  if (old->experiment.probe_common) {
    iskra_decode d = iskra_decode_byte(old->seq.rgm);
    common = (d.p4_d1 & 0x0c00) || (d.p4_d3 & 0x0880);
  }
  bool wb = old->experiment.writeback;
  bool indexed = wb && (c.short_read || c.indirect || c.group_b);
  bool k_trial = c.group_k && old->experiment.group_k != ISKRA_K_STOP;
  if (old->events & ISKRA_EV_ACCESS_SET) {
    if (start_call(&m->state)) return ISKRA_PROGRESS;
    if (m->profile.strict_data) return c.short_a ? ISKRA_NEED_SHORT_ACCESS : ISKRA_NEED_MEMORY_CONTROL;
    if (!c.store) next.p2 = (iskra_p2_registers){0};
  }
  if (old->read_unrouted || ((old->events & ISKRA_EV_ACCESS_SET) && !c.store)) {
    next.regs = (iskra_registers){0};
    next.read_unrouted = false;
  }
  iskra_level take = iskra_p4_condition(old->regs, old->seq.rgm);
  next.sampled = false;
  unsigned known = old->seq.rgm_valid ? ISKRA_P3_105 | ISKRA_P3_227 | ISKRA_P3_231 : 0;
  if (!iskra_half_cycle(&next.timer, iskra_period_pins(&old->timer, c.pins, known)))
    return ISKRA_NEED_PERIOD;

  unsigned lines = iskra_timing_lines(&next.timer);
  bool f0 = next.timer.q1 && next.timer.q2;
  bool fc = next.timer.clk && next.timer.q2;
  bool t3 = lines && next.timer.phase == 2;
  unsigned events = 0;
  iskra_sources buses = {.rio = old->p2.rio, .rso = old->p2.rso};
  /* P3 D25/D26 retain the source through the following phase. */
  if (old->timer.clk && old->timer.q2 && !old->timer.q1 && old->seq.rgm_valid) {
    unsigned previous = iskra_timing_lines(&old->timer);
    /* Candidate P4 D14/D34 store sources, sampled before t3. */
    next.commands_n = iskra_direct_commands(c.pk, c.tab, previous);
    if (wb && (((previous & 2) && (c.short_a || c.b_store || c.k1)) ||
               ((previous & 32) && c.indirect_store)))
      next.commands_n &= ~ISKRA_RGCM_N;
    if ((c.store && (previous & 32)) || (c.load_rso && (previous & 1))) next.commands_n &= ~ISKRA_RGCM_N;
  }
  if (old->sampled && fc && k_trial && (lines & 2)) {
    /* Candidate P4 D26/D29 and D18.3 release, AVDC inactive. */
    commit_bus(&next, old->sample, true, false);
    events |= ISKRA_EV_WRITE;
  }
  if (old->sampled && fc && c.literal && (lines & 16)) {
    /* P4 D26/D29 and D18.3 release together at the end of f0. */
    commit_bus(&next, old->sample, true, old->seq.rgm != 0x23);
    events |= ISKRA_EV_WRITE;
  }
  if (capture_due(old)) {
    if (!available(m)) return ISKRA_ROM_HOLE;
    if (old->experiment.retire && !old->experiment.probe_unlisted) {
      iskra_result check=check_capture(m,iskra_machine_observe(m));
      if (check!=ISKRA_PROGRESS) return check;
    }
    events = ISKRA_EV_CAPTURE;
  } else if (old->seq.rgm_valid) {
    if (f0 && (lines & 1)) {
      if (!common && !c.pv && !c.ret && !c.branch && !c.condition && !c.literal &&
          !(c.arithmetic && old->experiment.decimal) && !c.pk && !c.tab && !c.memory && !c.short_a && !c.load_rso && !k_trial &&
          !indexed && !c.exchange && !c.poll && !c.command && !(wb && c.carry_page)) {
        if (m->profile.strict_data) return ISKRA_NEED_BUS;
        /* Unmodeled writes must not leave a stale known flag. */
        next.regs = (iskra_registers){0};
        next.p2 = (iskra_p2_registers){0};
        next.ao_n = (iskra_byte){0};
      }
      if (c.arithmetic && old->experiment.decimal) {
        if (old->regs.rgcm.known!=255) return ISKRA_UNKNOWN_INPUT;
        unsigned control=255-old->regs.rgcm.value;
        next.bcd=(iskra_decimal){.phase=1,.src=(control&8 ? 8 : 16)+(control&7),
          /* П4 D3 pin 5, active low. */
          .minus=!!(iskra_decode_byte(old->seq.rgm).p4_d3 & (1u<<5)),
          .borrow_or_carry=!!(control&128)};
        /* П3 select 3: RgCM low half on bits 5-8, open inputs below. */
        next.ao_n=(iskra_byte){((255-control)&15)<<4 | 15,255};
        next.second_bank=false;
      }
      events |= ISKRA_EV_COUNT;
      next.request = false;
    }
    /* P4 D33.2 clocks its grounded D when /I.t1 rises. D24's
     * arithmetic preset terms are inactive in the literal subset. */
    if ((c.literal || wb) && !old->timer.period && !old->timer.phase && next.timer.phase == 1)
      next.regs.w0 = ISKRA_LOW;
    if (c.pv && !old->timer.period && old->timer.phase == 0 && next.timer.phase == 1)
      events |= ISKRA_EV_UP;
    if (c.pv && fc && (lines & 6)) events |= ISKRA_EV_STACK;
    if (fc && (lines & 2)) {
      if (c.carry_page) events |= ISKRA_EV_USP;
    }
    /* D33.1 complementary output after /I.t2 rises, or /II.t2 clear. */
    if (((iskra_timing_lines(&old->timer) & 2) && !(lines & 2)) || (lines & 32))
      next.tgr_n = ISKRA_HIGH;
    if (lines & 512) next.tgr_n = ISKRA_LOW;
    /* P4 D15.2 pin 5 is net 137 (positive group A from X9:40).
     * Only the second period can preset D34.2 after I.t2 clears it. */
    if (lines & 2) next.rso_enable = ISKRA_LOW;
    if ((lines & 16) && c.group_a) next.rso_enable = ISKRA_HIGH;
    if (c.load_rso && f0 && (lines & 2)) {
      /* P4 D7.2/D6.3, X7:41 to P2 D9..12. */
      buses.m3 = old->regs.rgcm;
      next.route = iskra_route_bus(old->commands_n, buses);
      if (next.route.p3_select != 2) return ISKRA_NEED_M2;
      iskra_p2_load(&next.p2, ISKRA_KEEP, ISKRA_FROM_M4, next.route.m4, (iskra_word){0});
      if (wb) idle_write(&next);
      events |= ISKRA_EV_RSO;
    }
    /* P6 D30.1. The two preset interpretations are isolated from
     * strict execution. D33.2 clears on exit from I.t1. */
    if (k_trial && !old->timer.period && !old->timer.phase && next.timer.phase == 1)
      next.regs.w0 = ISKRA_LOW;
    if (k_trial && (lines & 2)) {
      bool preset = old->experiment.group_k == ISKRA_K_PRESET_PLUS ? !c.k_minus : c.k_minus;
      next.regs.w0 = preset ? ISKRA_HIGH : ISKRA_LOW;
    }
    if (c.group_k && f0 && (lines & 2)) {
      if (source(c, old->request, lines) != 4) return ISKRA_NEED_MUX;
      iskra_byte high = old->experiment.select4;
      buses.m3 = (iskra_byte){(~old->seq.rgm & 3) | high.value, 3 | high.known};
      next.route = iskra_route_bus(old->commands_n, buses);
      if (k_trial) {
        if (next.route.p3_select) return ISKRA_NEED_M2;
        unsigned pins = ISKRA_II_T1_N | ISKRA_DC_N | ISKRA_AND_N | ISKRA_V_N |
                        (c.k_minus ? ISKRA_PLUS_N : ISKRA_MINUS_N);
        next.sample = iskra_p3(next.regs,pins,0,next.route.m1,(iskra_byte){0});
        next.sampled = true;
      }
      events |= ISKRA_EV_K_BUS;
    }
    if ((c.short_a || indexed) && f0 && (lines & 2)) {
      /* P6 D30/D33/D32, select 5. D1..3 pin 14 take raw RgM,
       * D4 pin 14 shares the low enable rail. D5..8 unresolved. */
      unsigned select = source(c, old->request, lines);
      if (select == 5) {
        iskra_byte upper = old->experiment.select5;
        buses.m3 = (iskra_byte){(~old->seq.rgm & 7) | upper.value, 15 | upper.known};
      } else if (select == 6) {
        /* D1..4 pin 13. Upper drivers unresolved on this slice. */
        iskra_byte upper = old->experiment.explicit_b ? old->experiment.select6 :
                           (iskra_byte){0xf0,0xf0};
        buses.m3 = (iskra_byte){(~old->seq.rgm & 15) | upper.value, 15 | upper.known};
      } else return ISKRA_NEED_MUX;
      next.route = iskra_route_bus(old->commands_n, buses);
      next.ao_n = next.route.m1;
      events |= ISKRA_EV_AO;
    }
    /* Indirect group A reuses the first reply as AO. Only the
     * second access sees the RSO page. K1 instead retains AO. */
    if (wb && c.indirect && f0 && (lines & 16)) {
      next.route = iskra_route_bus(0x1ff ^ ISKRA_RIO_N, buses);
      next.ao_n = next.route.m1;
      events |= ISKRA_EV_AO;
    }
    if (f0 && (((lines & 4) && (c.short_a || indexed || (wb && c.k1))) ||
               ((lines & 64) && wb && c.indirect))) {
      if (wb && !(old->commands_n & ISKRA_RGCM_N)) {
        if (!store_accumulator(&next, old)) return ISKRA_NEED_M2;
      }
      events |= ISKRA_EV_ACCESS_SET;
    }
    if (f0 && (lines & 2)) {
      if (c.pk || c.tab) {
        if (!old->experiment.indexed_rom) return ISKRA_NEED_M2;
        if (old->regs.rgcm.known!=255) return ISKRA_UNKNOWN_INPUT;
        next.saved_ap=old->seq.ap.low;
        next.index_n=old->regs.rgcm;
      }
      if (c.exchange || c.command) {
        if (old->regs.rgcm.known!=255) return ISKRA_UNKNOWN_INPUT;
        uint8_t out=~old->regs.rgcm.value;
        if (c.exchange) {
          next.io.output=out;
          input_transfer(&next,(iskra_byte){255-old->io.input,255},true);
          next.io.input=0;
        } else {
          next.io.command=out;
          if (!out) next.io.device=old->io.output;
          next.io.pending=true;
          next.io.answered=false;
          events|=ISKRA_EV_IO_CALL;
        }
      }
      if (c.poll) {
        idle_write(&next);
        next.regs.w1=ISKRA_HIGH;
        next.regs.w2=old->keyboard.request ? ISKRA_HIGH : ISKRA_LOW;
      }
    }
    if (f0 && c.tab && (lines&4)) {
      if (!load_m2(&next,program(m),ISKRA_LOAD_AP,old->index_n.value)) return ISKRA_NEED_MUX;
    }
    if (f0 && c.pk && (lines&16)) {
      if (!available(m)) return ISKRA_ROM_HOLE;
      events|=ISKRA_EV_OPERAND;
      next.page_operand=iskra_machine_observe(m).data;
      /* AP points to the page byte. Carry-in adds the table displacement. */
      next.regs.w0=ISKRA_HIGH;
      next.sample=iskra_p3(next.regs,0x3d,0,(iskra_byte){255-old->saved_ap,255},(iskra_byte){0});
      next.index_n=next.sample.f;
    }
    if (f0 && c.pk && (lines&32)) {
      if (old->index_n.known!=255 || !load_m2(&next,program(m),ISKRA_LOAD_AP,old->index_n.value))
        return ISKRA_NEED_MUX;
    }
    if (f0 && ((c.tab && (lines&16)) || (c.pk && (lines&256)))) {
      if (!available(m)) return ISKRA_ROM_HOLE;
      events|=ISKRA_EV_LOOKUP;
      iskra_byte data={255-iskra_machine_observe(m).data,255};
      if (c.tab) input_transfer(&next,data,false);
      else idle_write(&next);
      if (!load_m2(&next,program(m),ISKRA_LOAD_AP,c.tab ? (uint8_t)~old->saved_ap : data.value))
        return ISKRA_NEED_MUX;
    }
    if (f0 && c.pk && (lines&512) &&
        !load_m2(&next,program(m),ISKRA_LOAD_PAGE,(uint8_t)~old->page_operand)) return ISKRA_NEED_MUX;
    if (wb && c.condition && fc && (lines & 2)) idle_write(&next);
    if (c.ret) {
      if (f0 && (lines & 2)) events |= ISKRA_EV_LOAD;
      if ((lines & 4) && !old->timer.q1 && !old->timer.q2)
        events |= ISKRA_EV_COUNT;
      if (fc && (lines & 4)) events |= ISKRA_EV_PAGE;
      if (old->timer.phase == 2 && !old->timer.period && next.timer.phase == 0)
        events |= ISKRA_EV_DOWN;
    }
    if (!common && (lines & 16) && !c.pk && !c.tab && !(c.short_read && (c.minus || c.field))) {
      if (c.condition && take == ISKRA_X) return ISKRA_NEED_CONDITION;
      if (!c.pv && !c.memory && !c.literal && !c.branch && !c.condition && !c.indirect)
        return ISKRA_NEED_DATAPATH;
      if (f0 && !c.indirect) {
        if (!available(m)) return ISKRA_ROM_HOLE;
        events |= ISKRA_EV_OPERAND;
        if (c.pv || take == ISKRA_HIGH) events |= ISKRA_EV_LOAD;
        if (c.literal || c.memory) {
          if (source(c, old->request, lines) != 2) return ISKRA_NEED_MUX;
          buses.m3 = (iskra_byte){(uint8_t)~iskra_machine_observe(m).data, 255};
          next.route = iskra_route_bus(old->commands_n, buses);
          if (c.literal) sample_literal(&next);
          else {
            /* P5 D14.2 group Ya, II.t1 f0 -> P2 net 131. */
            next.ao_n = next.route.m1;
            events |= ISKRA_EV_AO;
          }
        }
      }
    }
    if (c.memory && (lines & 64) && f0) {
      /* P4 D34 selects RgCM in II.t2. At access, D4 samples the
       * high P3 mux select. P6 source zero passes M2 to M3. */
      unsigned mux = iskra_route_bus(old->commands_n, buses).p3_select;
      if (mux != (c.store ? 2u : 0u)) return ISKRA_NEED_M2;
      if (mux == 2) {
        if (!store_accumulator(&next, old)) return ISKRA_NEED_M2;
      }
      events |= ISKRA_EV_ACCESS_SET;
    }
    if ((lines & 32) && c.pv && fc) events |= ISKRA_EV_PAGE;
    if ((lines & 32) && (c.literal || c.memory || (c.condition && take == ISKRA_LOW)) &&
        !old->timer.q1 && !old->timer.q2)
      events |= ISKRA_EV_COUNT;
    if (old->timer.period == 1 && next.timer.period >= 2 && !c.pk)
      return c.arithmetic ? ISKRA_NEED_ALU : ISKRA_NEED_DATAPATH;
    /* P5 net 208 clears the request during t2. P6 D29.2 clocks
     * D16.2 when t3 ends, assuming no external stack return. */
    if (lines && next.timer.phase == 1) next.request = false;
    if (old->timer.phase == 2 && next.timer.phase == 0) next.request = true;
  }
  unsigned sel = source(c, old->request, lines);
  static const struct { unsigned event; iskra_pulse pulse; } actions[] = {
    {ISKRA_EV_CAPTURE, ISKRA_LATCH}, {ISKRA_EV_COUNT, ISKRA_INCREMENT},
    {ISKRA_EV_LOAD, ISKRA_LOAD_AP}, {ISKRA_EV_PAGE, ISKRA_LOAD_PAGE},
    {ISKRA_EV_STACK, ISKRA_STACK_WRITE}, {ISKRA_EV_UP, ISKRA_SP_UP},
    {ISKRA_EV_DOWN, ISKRA_SP_DOWN}
  };
  for (size_t i = 0; i < sizeof actions / sizeof actions[0]; ++i) {
    if (!(events & actions[i].event)) continue;
    iskra_control in = {.pulse = actions[i].pulse, .select = sel, .t3 = t3};
    if (!iskra_apply(&next.seq, program(m), in))
      return sel == 1 ? ISKRA_NEED_STACK : ISKRA_NEED_MUX;
  }
  if (events & ISKRA_EV_USP) {
    next.seq.usp = !(old->seq.page & 32);
    next.seq.usp_valid = true;
  }
  if (events & ISKRA_EV_ACCESS_SET)
    next.address_latch = iskra_p2_address_latch(old->address_latch, next.ao_n,
                                                c.arithmetic, next.tgr_n == ISKRA_HIGH);
  if (old->experiment.retire && old->timer.phase==2 && !next.timer.phase && !next.timer.period)
    events|=ISKRA_EV_RETIRE;
  next.events = events;
  ++next.edges;
  memcpy(&m->state, &next, offsetof(iskra_state, ram));
  return ISKRA_PROGRESS;
}

iskra_result iskra_machine_run(iskra_machine *m, uint64_t budget, unsigned break_at) {
  while (budget--) {
    if (capture_due(&m->state) && iskra_machine_observe(m).address == break_at)
      return ISKRA_BREAK;
    iskra_result r = iskra_machine_tick(m);
    if (r != ISKRA_PROGRESS) return r;
  }
  return ISKRA_BUDGET;
}
