#include "isa.h"
#include "functional.h"
#include <string.h>

void iskra_functional_init(iskra_functional *m, const uint8_t *image, const uint8_t *valid) {
  memset(m, 0, sizeof *m);
  m->image = image;
  m->valid = valid;
  m->ram_size = 4096;
}

static inline void record(iskra_functional *m, iskra_access_kind kind,
                          unsigned addr, unsigned value, unsigned mask, bool present) {
  if (m->observe) {
    iskra_observation *o = m->observe;
    o->access[o->count++] = (iskra_access){addr,value,mask,present,kind};
  }
}

bool iskra_program_present(const iskra_functional *m, unsigned address) {
  if (address>=0x4000) return false;
  const iskra_unharvard *s=m->card;
  if (s && s->stock) return s->firmware && (!s->present || s->present[address]);
  if (s && address>=ISKRA_CARD_BASE) return s->valid[address-ISKRA_CARD_BASE];
  return !m->valid || m->valid[address];
}

uint8_t iskra_program_byte(const iskra_functional *m, unsigned address) {
  if (address>=0x4000) return 0;
  const iskra_unharvard *s=m->card;
  if (s && s->stock) return s->firmware ? s->firmware[address] : 0;
  if (s && address>=ISKRA_CARD_BASE) return s->bytes[address-ISKRA_CARD_BASE];
  if (s && address>>7==15) return s->response;
  return m->image[address];
}

static bool available(iskra_functional *m, unsigned address, iskra_access_kind kind) {
  bool present = address<0x4000 && (!m->card || iskra_unharvard_call(m->card,address))
      && iskra_program_present(m,address);
  if (m->observe) record(m,kind,address,present ? iskra_program_byte(m,address) : 0,255,present);
  if (present) {
    if (m->reads) m->reads[address] = 1;
    return true;
  }
  m->fault = (uint16_t)address;
  return false;
}

static void arithmetic(iskra_functional *m, unsigned b, bool minus) {
  unsigned a = m->acc;
  m->w1 = minus ? (a & 15) >= (b & 15) : (a & 15) + (b & 15) >= 16;
  m->w2 = minus ? a >= b : a + b >= 256;
  m->acc = (uint8_t)(minus ? a - b : a + b);
}

/* 3.030.002 ТО, appendix 1 §1.10 (pp. 41–42). Align the selected
 * operand byte with the low byte of РгС. Bit 7 rounds by one unit. */
static void decimal(iskra_functional *m, bool minus) {
  unsigned offset = m->acc & 7, base = m->acc & 8 ? 8 : 16;
  int carry = (m->acc & 0x80) ? (minus ? -1 : 1) : 0;
  for (unsigned n = 0; n + offset < 8; ++n) {
    unsigned src = m->ram[base + n + offset];
    record(m,ISKRA_RAM_READ,base+n+offset,src,255,true);
    record(m,ISKRA_RAM_READ,n,m->ram[n],255,true);
    unsigned result = 0;
    for (unsigned bit = 0; bit <= 4; bit += 4) {
      int digit = (src >> bit) & 15;
      int value = ((m->ram[n] >> bit) & 15) + carry + (minus ? -digit : digit);
      carry = value < 0 ? (value - 9) / 10 : value / 10;
      result |= (unsigned)(value - carry * 10) << bit;
      if (bit == 0) m->w1 = minus ? carry >= 0 : carry > 0;
      else m->w2 = minus ? carry >= 0 : carry > 0;
    }
    m->ram[n] = (uint8_t)result;
    record(m,ISKRA_RAM_WRITE,n,result,255,true);
  }
  if (minus && base == 16) m->w2 = m->w1;
  /* П2 D21/D22 hold both cell numbers and are the address latch.
   * П5 D20.4 steps both halves between bytes, so the operand half ends
   * at byte seven and a following К store uses this cell. */
  m->address = (uint16_t)(((m->acc & 8) | 7) << 4 | (7 - offset));
  m->acc = 0;
}

/* Germanenko and Minkov, Fig. 2. Only the two captured blocks on
 * the 5 V range are available. No pacing, interrupts or conversion. */
static uint8_t adc_command(iskra_adc *a, unsigned cmd, uint8_t out, uint8_t *in) {
  *in = 0;
  if (cmd == 0) return 2;
  if (cmd == 11) {
    a->active = out == 32 || out == 33;
    if (!a->active) return 0;
    a->channel = out - 32;
    a->offset = 0;
    return 2;
  }
  if ((cmd == 12 || cmd == 14) && a->active && a->offset < sizeof a->bytes[0]) {
    *in = a->bytes[a->channel][a->offset++];
    return 2;
  }
  return 0;
}

/* 015-30, table 3. Selection does not complete the pending operation.
 * Fault is a reply of zero, unlike silence from an absent interface. */
static iskra_functional_result daro_command(iskra_functional *m, unsigned cmd) {
  iskra_daro *d = m->daro;
  m->acc = 0;
  if (cmd == 0) m->acc = 2;
  else if (d->paper_out) return ISKRA_F_STEP;
  else if (cmd == 1) {
    d->remaining = d->reset_polls;
    m->acc = 1;
  } else if (cmd == 4) {
    m->acc = d->remaining ? 1 : 2;
    if (d->remaining) --d->remaining;
  } else if (cmd >= 8 && cmd <= 10) {
    m->acc = 1;
    if (d->remaining) return ISKRA_F_STEP;
    d->remaining = d->byte_polls;
    return ISKRA_F_PRINT;
  }
  return ISKRA_F_STEP;
}

static iskra_functional_result command(iskra_functional *m) {
  unsigned cmd = m->acc;
  if (cmd == 13) m->polled = false;
  if (!cmd) m->device = m->output;
  /* The ROM reissues read after selecting the interrupting device.
   * Keep the pending key latched until the data poll consumes it. */
  if (m->device == 1 && cmd == 13 && m->keys.ready) {
    m->w1 = true;
    m->w2 = false;
    m->acc = 1;
    return ISKRA_F_STEP;
  }
  iskra_reply reply = iskra_keyboard_command(&m->keys, (uint8_t)cmd, m->output);
  if (!m->continuous && m->device == 1 && cmd == 4 && reply.status == 1) return ISKRA_F_WAIT;
  m->w1 = true;
  m->w2 = false;
  if (m->analog && iskra_connected(m->analog,m->device)) {
    reply=iskra_analog_io(m->analog,m->device,cmd,m->output);
    m->input=reply.data;
    m->acc=(uint8_t)reply.status;
  } else if (m->adc && m->device == 32) {
    m->acc = adc_command(m->adc, cmd, m->output, &m->input);
  } else if (m->tape && (m->device & 127) == 8 && iskra_tape_connected(m->tape)) {
    m->input = 0;
    m->acc = iskra_tape_command(m->tape, cmd, m->output, &m->input);
  } else if (m->printer && m->device == 12) {
    if (m->daro) return daro_command(m, cmd);
    /* §5.10.5, ROM 3125/3148. Ready immediately. A one-byte
     * transmission uses the final-byte command on its own. */
    m->acc = cmd == 0 || cmd == 4 ? 2 : 0;
    if (cmd >= 8 && cmd <= 10) {
      m->acc = 2;
      return ISKRA_F_PRINT;
    }
  } else if (m->device == 5) {
    m->acc = 2;
    if (cmd == 9) return ISKRA_F_DISPLAY;
  } else {
    /* 3.030.002 ТО §1.9: W1 follows Ответ ВВ. A disconnected
     * device times out, distinct from an answered status of zero. */
    m->w1 = reply.status >= 0;
    m->acc = reply.status < 0 ? 0 : (uint8_t)reply.status;
    if (reply.valid_mask) m->input = reply.data & reply.valid_mask;
  }
  return ISKRA_F_STEP;
}

static void memory(iskra_functional *m, unsigned op, unsigned operand) {
  unsigned group = op >> 4;
  unsigned short_addr = 0x18 | (op & 7);
  if (op == I_ADD_RAM || op == I_STORE_RAM) m->address = operand;
  else if (group == 4 || group == 8 || group == 12) m->address = 0x20 | (op & 15);
  else if (op & 8) {
    record(m,ISKRA_RAM_READ,short_addr,m->ram[short_addr],255,true);
    m->address = (m->page << 8) | m->ram[short_addr];
  }
  else m->address = short_addr;
  bool local = m->address < m->ram_size;
  unsigned value = local ? m->ram[m->address] : 0;
  bool nibble = group == 5 || group == 6 || group == 9 || group == 10 ||
                group == 13 || group == 14;
  unsigned shift = (group & 1) ? 0 : 4;
  unsigned mask = nibble ? 15u << shift : 255;
  if (op == I_STORE_RAM || op >= I_STORE_B) {
    if (nibble)
      value = (value & ~(15u << shift)) | ((m->acc & 15u) << shift);
    else value = m->acc;
    record(m,ISKRA_RAM_WRITE,m->address,value,mask,local);
    if (local) m->ram[m->address] = (uint8_t)value;
    m->acc = 0;
  } else {
    record(m,ISKRA_RAM_READ,m->address,value,mask,local);
    if (nibble) value = (value >> shift) & 15;
    arithmetic(m, value, op >= I_SUB_B && op < I_ADD_B);
  }
}

iskra_functional_result iskra_functional_step(iskra_functional *m) {
  unsigned pc = m->pc, page = pc & 0x3f00;
  if (m->observe) m->observe->count = 0;
  if (!available(m, pc, ISKRA_FETCH_OP)) return ISKRA_F_HOLE;
  unsigned old_acc = m->acc;
  unsigned raw = iskra_program_byte(m,pc), op = iskra_semantic(raw), next = iskra_next(pc, 1), operand = 0;
  iskra_functional_result result = ISKRA_F_STEP;
  if (iskra_operand(op)) {
    if (!available(m, next, ISKRA_FETCH_ARG)) return ISKRA_F_HOLE;
    operand = iskra_program_byte(m,next);
    next = iskra_next(pc, 2);
  }
  if (op < I_XOR) {
    m->sp = (m->sp + 1) & 15;
    m->stack[m->sp] = (uint16_t)next;
    m->written |= 1u << m->sp;
    next = m->bank | (op << 8) | operand;
  } else if (op <= I_OR) {
    /* Reconstructed П3 D10 at the literal write strobe. The complemented
     * IP3 slices still generate carry in logic mode (S=9,14,11, Cn low).
     * §1.6 specifies only W1. Compute the pin from the original operands. */
    unsigned a = m->acc;
    m->w2 = op == I_XOR ? a + operand >= 256 :
            op == I_AND && a + (a & ~operand) >= 256;
    if (op == I_XOR) m->acc ^= operand;
    if (op == I_AND) m->acc &= operand;
    if (op == I_OR) m->acc |= operand;
    m->w1 = !m->acc;
  } else if (op == I_ADDI) {
    arithmetic(m, operand, false);
  } else if (op == I_TABLE) {
    unsigned address = page | m->acc;
    if (!available(m, address, ISKRA_LOOKUP)) return ISKRA_F_HOLE;
    m->acc = iskra_program_byte(m,address);
  } else if (op == I_EXCHANGE) {
    m->output = m->acc;
    m->acc = m->input;
    m->input = 0;
  } else if (op == I_POLL) {
    if (!m->continuous && m->polled && !m->keys.request) return ISKRA_F_WAIT;
    m->polled = !m->keys.request;
    m->w1 = true;
    m->w2 = m->keys.request;
    m->acc = 0;
  } else if (op == I_IO) {
    result = command(m);
    if (result == ISKRA_F_WAIT) return result;
  } else if (op >= I_BNW1 && op <= I_JMP) {
    bool taken = op == I_BNW1 ? !m->w1 : op == I_BW1 ? m->w1 : op == I_BW2 ? m->w2 : true;
    if (taken) next = page | operand;
    if (op != I_JMP) m->acc = 0;
  } else if (op == I_DISPATCH) {
    unsigned slot = iskra_next(pc, 2 + m->acc);
    if (!available(m, next, ISKRA_FETCH_ARG) || !available(m, slot, ISKRA_LOOKUP)) return ISKRA_F_HOLE;
    if (raw != op && iskra_program_byte(m,next) > 63) return ISKRA_F_ALIAS_PAGE;
    next = (iskra_program_byte(m,next) << 8) | iskra_program_byte(m,slot);
    m->bank = next & 0x2000;
    m->acc = 0;
  } else if (op == I_BANK) {
    m->bank = (pc & 0x2000) ^ 0x2000;
  } else if (op == I_BCDADD || op == I_BCDSUB) {
    if (raw != op) {
      unsigned offset = m->acc & 7, base = m->acc & 8 ? 8 : 16;
      for (unsigned i = 0; i + offset < 8; ++i) {
        unsigned a = m->ram[i], b = m->ram[base + offset + i];
        if (a > 0x99 || b > 0x99 || (a & 15) > 9 || (b & 15) > 9)
          return ISKRA_F_ALIAS_DIGIT;
      }
    }
    decimal(m, op == I_BCDSUB);
  } else if (op == I_RET) {
    if (!(m->written & (1u << m->sp))) return ISKRA_F_STACK;
    next = m->stack[m->sp];
    m->written &= ~(1u << m->sp);
    m->sp = (m->sp - 1) & 15;
    m->bank = next & 0x2000;
  } else if (op == I_PAGE) {
    m->page = m->acc;
    m->acc = 0;
  } else if (iskra_k(op)) {
    arithmetic(m, 1 + (op & 3), !(op & 4));
    if (op < I_SUB_HIGH) {
      /* §1.5: reuse the previous cell number, always on page zero. */
      m->address &= 0xff;
      record(m,ISKRA_RAM_WRITE,m->address,m->acc,255,true);
      m->ram[m->address] = m->acc;
      m->acc = 0;
    }
  } else if (op == I_ADD_RAM || op == I_STORE_RAM || op >= I_SUB_B) {
    memory(m, op, operand);
  } else return ISKRA_F_OPCODE;
  m->pc = (uint16_t)next;
  if (m->continuous || m->analog) {
    unsigned elapsed=iskra_duration(op,old_acc,m->w1);
    if (m->continuous) m->ticks+=elapsed;
    if (m->analog) iskra_analog_advance(m->analog,elapsed);
  }
  ++m->instructions;
  return result;
}

iskra_functional_result iskra_functional_run(iskra_functional *m, size_t budget) {
  while (budget--) {
    iskra_functional_result result = iskra_functional_step(m);
    if (result != ISKRA_F_STEP) return result;
  }
  return ISKRA_F_LIMIT;
}

iskra_functional_result iskra_run_until(iskra_functional *m, uint64_t deadline) {
  m->continuous = true;
  while (m->ticks < deadline) {
    iskra_functional_result r = iskra_functional_step(m);
    if (r != ISKRA_F_STEP) return r;
  }
  return ISKRA_F_LIMIT;
}

bool iskra_tap(iskra_functional *m, unsigned code) {
  unsigned key = (code & 127) + 1;
  if (!m->keys.armed || code > 255 || key >= ISKRA_RESET) return false;
  if (code & 128) iskra_contact(&m->keys, ISKRA_SHIFT, true);
  iskra_contact(&m->keys, key, true);
  iskra_contact(&m->keys, key, false);
  if (code & 128) iskra_contact(&m->keys, ISKRA_SHIFT, false);
  return true;
}
