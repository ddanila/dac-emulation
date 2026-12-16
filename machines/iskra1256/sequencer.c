#include "sequencer.h"

void iskra_start(iskra_sequencer *s, bool reset_key, bool x1_30_low) {
  *s = (iskra_sequencer){.page = reset_key, .x1_30_low = x1_30_low};
}

static uint16_t address(const iskra_sequencer *s) {
  return iskra_p6_offset(&s->ap, s->page, s->x1_30_low);
}

iskra_bus iskra_observe(const iskra_sequencer *s, const uint8_t rom[ISKRA_ROM_SIZE]) {
  iskra_bus bus = {.address = address(s), .decoded = s->rgm_valid};
  bus.data = rom[bus.address];
  if (s->rgm_valid) {
    bus.strobes = iskra_p6_strobes(s->rgm);
    bus.lines = iskra_decode_byte(s->rgm);
  }
  return bus;
}

bool iskra_apply(iskra_sequencer *s, const uint8_t rom[ISKRA_ROM_SIZE], iskra_control c) {
  switch (c.pulse) {
  case ISKRA_LATCH:
    s->rgm = rom[address(s)];
    s->rgm_valid = true;
    return true;
  case ISKRA_INCREMENT:
    return iskra_p6_step(&s->ap, (iskra_p6_inputs){.load_n = true, .increment = true});
  case ISKRA_STACK_WRITE:
    s->stack[s->sp] = address(s) & 0x3fff;
    s->written |= 1u << s->sp;
    return true;
  case ISKRA_SP_UP:
    s->sp = (s->sp + 1) & 15;
    return true;
  case ISKRA_SP_DOWN:
    s->sp = (s->sp + 15) & 15;
    return true;
  case ISKRA_USP_SET:
  case ISKRA_USP_CLEAR:
    s->usp = c.pulse == ISKRA_USP_SET;
    s->usp_valid = true;
    return true;
  case ISKRA_LOAD_AP:
  case ISKRA_LOAD_PAGE: {
    iskra_p6 tmp = s->ap;
    if (c.select == 7 && c.pulse == ISKRA_LOAD_PAGE && s->rgm_valid && s->usp_valid) {
      /* Drawing (1), D1..D6 input 7. D7 and D8 are unresolved. */
      tmp.low = (s->rgm & 31) | (s->usp << 5);
    } else {
      uint8_t stack = 0;
      if (c.select == 1) {
        if (!(s->written & (1u << s->sp)) || (c.t3 && c.pulse == ISKRA_LOAD_AP))
          return false;
        stack = (uint8_t)~(s->stack[s->sp] >> (c.t3 ? 8 : 0));
      }
      iskra_p6_inputs in = {.select = c.select, .m2 = c.m2, .stack = stack,
                            .rom_n = (uint8_t)~rom[address(s)]};
      if (!iskra_p6_step(&tmp, in))
        return false;
    }
    if (c.pulse == ISKRA_LOAD_PAGE) {
      s->page = tmp.low & 63;
      /* D16.1 samples D6 pin 6 (net 50) on net 28. */
      s->usp = (tmp.low & 32) != 0;
      s->usp_valid = true;
    } else
      s->ap = tmp;
    return true;
  }
  }
  return false;
}
