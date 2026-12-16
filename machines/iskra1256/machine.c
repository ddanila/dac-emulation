#include "machine.h"
#include <string.h>

static void entry(iskra_machine *m, bool key) {
  iskra_start(&m->state.seq, key, m->profile.x1_30_low);
  m->state.seq.usp_valid = true; /* P6 D31.2 clear */
  m->state.timer = (iskra_timing){0};
  m->state.events = 0;
  m->state.memory = (iskra_memory_bus){0};
  m->state.regs = (iskra_registers){0};
  m->state.route = (iskra_route){0};
  m->state.p2 = (iskra_p2_registers){0};
  m->state.ao_n = (iskra_byte){0};
  m->state.sample = (iskra_datapath){0};
  m->state.sampled = false;
  m->state.commands_n = 0x1ff;
  m->state.request = !key;
  m->state.reset = key;
}

void iskra_machine_power(iskra_machine *m) {
  m->state = (iskra_state){.ready = true};
  entry(m, false);
}

bool iskra_machine_init(iskra_machine *m, const uint8_t *rom, size_t size, iskra_profile profile) {
  if (!m || !rom || size != ISKRA_ROM_SIZE)
    return false;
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

iskra_bus iskra_machine_observe(const iskra_machine *m) {
  return iskra_observe(&m->state.seq, m->rom);
}

iskra_state iskra_machine_save(const iskra_machine *m) { return m->state; }

bool iskra_machine_load(iskra_machine *m, const iskra_state *s) {
  if (!s || s->commands_n > 0x1ff || (s->memory.answered && !s->memory.pending) ||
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
  bool pv, ret, pk, tab, branch, indirect, carry_page, memory, literal, condition, arithmetic;
  unsigned pins;
} controls;

static controls decode(uint8_t byte) {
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
    .literal = d.p4_d1 & 0xf,
    .condition = d.p4_d1 & 0x7000,
    .arithmetic = d.p4_d3 & ((1u << 5) | (1u << 6)) /* X9:24,29 */
  };
  if (iskra_cycle_pin(byte)) c.pins |= ISKRA_P3_105;
  if (!c.pk) c.pins |= ISKRA_P3_227;
  if (c.arithmetic) c.pins |= ISKRA_P3_231;
  return c;
}

/* Subset of P6 D30/D33 for address writes. During II.t1 a requested
 * continuation selects ROM. PV at II.t2 selects RgM/USP. */
static unsigned source(controls c, bool request, unsigned lines) {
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

iskra_result iskra_machine_tick(iskra_machine *m) {
  const iskra_state *old = &m->state;
  if (old->reset) return ISKRA_HELD_RESET;
  if (old->request && !old->ready) return ISKRA_ROM_WAIT;
  if (old->memory.pending) return ISKRA_MEMORY_WAIT;
  iskra_state next;
  memcpy(&next, old, offsetof(iskra_state, ram));
  controls c = decode(old->seq.rgm);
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
  iskra_sources buses = {.rno = old->p2.rno, .rso = old->p2.rso};
  /* P3 D25/D26 retain the source through the following phase. */
  if (old->timer.clk && old->timer.q2 && !old->timer.q1 && old->seq.rgm_valid)
    next.commands_n = iskra_direct_commands(c.pk, c.tab, iskra_timing_lines(&old->timer));
  if (old->sampled && fc && c.literal && (lines & 16)) {
    /* P4 D26/D29 and D18.3 release together at the end of f0. */
    iskra_p3_write(&next.regs, old->sample, true, true, old->seq.rgm != 0x23);
    events |= ISKRA_EV_WRITE;
  }
  if (capture_due(old)) {
    events = ISKRA_EV_CAPTURE;
  } else if (old->seq.rgm_valid) {
    if (f0 && (lines & 1)) {
      if (!c.pv && !c.ret && !c.branch && !c.condition && !c.literal &&
          !c.pk && !c.tab && !c.memory) {
        if (m->profile.strict_data) return ISKRA_NEED_BUS;
        /* Unmodeled writes must not leave a stale known flag. */
        next.regs = (iskra_registers){0};
        next.p2 = (iskra_p2_registers){0};
        next.ao_n = (iskra_byte){0};
      }
      events |= ISKRA_EV_COUNT;
      next.request = false;
    }
    /* P4 D33.2 clocks its grounded D when /I.t1 rises. D24's
     * arithmetic preset terms are inactive in the literal subset. */
    if (c.literal && !old->timer.period && !old->timer.phase && next.timer.phase == 1)
      next.regs.w0 = ISKRA_LOW;
    if (c.pv && !old->timer.period && old->timer.phase == 0 && next.timer.phase == 1)
      events |= ISKRA_EV_UP;
    if (c.pv && fc && (lines & 6)) events |= ISKRA_EV_STACK;
    if (fc && (lines & 2)) {
      if (c.carry_page) events |= ISKRA_EV_USP;
    }
    /* The later P4 D34 terms do not establish an I.t2 source. */
    if ((c.pk || c.tab) && f0 && (lines & 2)) return ISKRA_NEED_M2;
    if (c.ret) {
      if (f0 && (lines & 2)) events |= ISKRA_EV_LOAD;
      if ((lines & 4) && !old->timer.q1 && !old->timer.q2)
        events |= ISKRA_EV_COUNT;
      if (fc && (lines & 4)) events |= ISKRA_EV_PAGE;
      if (old->timer.phase == 2 && !old->timer.period && next.timer.phase == 0)
        events |= ISKRA_EV_DOWN;
    }
    if (lines & 16) {
      if (c.condition && take == ISKRA_X) return ISKRA_NEED_CONDITION;
      if (!c.pv && !c.memory && !c.literal && !c.branch && !c.condition && !c.indirect)
        return ISKRA_NEED_DATAPATH;
      if (f0 && !c.indirect) {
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
      if (c.memory && fc) {
        if (m->profile.strict_data) return ISKRA_NEED_MEMORY_CONTROL;
        next.regs = (iskra_registers){0};
        next.p2 = (iskra_p2_registers){0};
      }
    }
    /* P5 D7 -> D23.3 -> D24.1. Projection of the group Ya term
     * only. This strobe does not imply a P3 D5 reply or a RAM write. */
    if (c.memory && (lines & 64) && f0) events |= ISKRA_EV_ACCESS_SET;
    if ((lines & 32) && c.pv && fc) events |= ISKRA_EV_PAGE;
    if ((lines & 32) && (c.literal || c.memory || (c.condition && take == ISKRA_LOW)) &&
        !old->timer.q1 && !old->timer.q2)
      events |= ISKRA_EV_COUNT;
    if (old->timer.period == 1 && next.timer.period >= 2)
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
    if (!iskra_apply(&next.seq, m->rom, in))
      return sel == 1 ? ISKRA_NEED_STACK : ISKRA_NEED_MUX;
  }
  if (events & ISKRA_EV_USP) {
    next.seq.usp = !(old->seq.page & 32);
    next.seq.usp_valid = true;
  }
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
