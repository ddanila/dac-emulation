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

static bool available(iskra_functional *m, unsigned address, iskra_access_kind kind) {
  if (m->observe) {
    bool present = address < 0x4000 && (!m->valid || m->valid[address]);
    record(m,kind,address,present ? m->image[address] : 0,255,present);
  }
  if (address < 0x4000 && (!m->valid || m->valid[address])) {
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
  m->acc = 0;
}

/* Instantaneous bus replies inferred from ROM 320C, 3285, 3300.
 * A short write never replaces a zone. The firmware does its own file
 * framing, name search and program compilation. */
static uint8_t cassette(iskra_tape *t, unsigned cmd, uint8_t out, uint8_t *in) {
  if (!t->data || t->position > t->length || t->length > t->capacity ||
      (t->position | t->length) % 256) return 0;
  switch (cmd) {
  case 0: break;
  case 1: t->writing = t->reading = false; t->status = 1; break;
  case 4: return t->reading && t->offset == 256 ? 1 : 2;
  case 11:
    switch (out) {
    case 0: case 8: t->writing = t->reading = false; break;
    case 4: case 12: break;
    case 14: case 15:
      t->writing = t->reading = false;
      t->position = out == 15 ? 0 : t->length;
      break;
    default: return 0;
    }
    t->status = out == 4 ? 9 : 1;
    break;
  case 15: *in = t->status ? t->status : 1; break;
  case 8: case 9:
    if (cmd == 8) {
      if (t->capacity - t->position < 256) return 0;
      t->reading = false;
      t->writing = true;
      t->offset = 0;
    }
    if (!t->writing || t->offset >= 256) return 0;
    t->buffer[t->offset++] = out;
    if (t->offset == 256) {
      memcpy(t->data + t->position, t->buffer, 256);
      t->position += 256;
      if (t->length < t->position) t->length = t->position;
      t->writing = false;
    }
    t->status = 1;
    break;
  case 12:
    if (t->position == t->length) return 0;
    t->offset = 0;
    t->reading = true;
    t->writing = false;
    break;
  case 13:
    if (!t->reading) return 0;
    if (t->offset >= 256) { t->status = 9; return 1; }
    *in = t->data[t->position + t->offset++];
    if (t->offset == 256) t->position += 256;
    break;
  default: return 0;
  }
  return 2;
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
  if (m->device == 1 && cmd == 4 && reply.status == 1) return ISKRA_F_WAIT;
  m->w1 = true;
  m->w2 = false;
  if (m->adc && m->device == 32) {
    m->acc = adc_command(m->adc, cmd, m->output, &m->input);
  } else if (m->tape && (m->device & 127) == 8) {
    m->input = 0;
    m->acc = cassette(m->tape, cmd, m->output, &m->input);
  } else if (m->printer && m->device == 12) {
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
  unsigned raw = m->image[pc], op = iskra_semantic(raw), next = iskra_next(pc, 1), operand = 0;
  iskra_functional_result result = ISKRA_F_STEP;
  if (iskra_operand(op)) {
    if (!available(m, next, ISKRA_FETCH_ARG)) return ISKRA_F_HOLE;
    operand = m->image[next];
    next = iskra_next(pc, 2);
  }
  if (op < I_XOR) {
    m->sp = (m->sp + 1) & 15;
    m->stack[m->sp] = (uint16_t)next;
    m->written |= 1u << m->sp;
    next = m->bank | (op << 8) | operand;
  } else if (op <= I_OR) {
    if (op == I_XOR) m->acc ^= operand;
    if (op == I_AND) m->acc &= operand;
    if (op == I_OR) m->acc |= operand;
    m->w1 = !m->acc;
    m->w2 = false;
  } else if (op == I_ADDI) {
    arithmetic(m, operand, false);
  } else if (op == I_TABLE) {
    unsigned address = page | m->acc;
    if (!available(m, address, ISKRA_LOOKUP)) return ISKRA_F_HOLE;
    m->acc = m->image[address];
  } else if (op == I_EXCHANGE) {
    m->output = m->acc;
    m->acc = m->input;
    m->input = 0;
  } else if (op == I_POLL) {
    if (m->polled && !m->keys.request) return ISKRA_F_WAIT;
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
    if (raw != op && m->image[next] > 63) return ISKRA_F_ALIAS_PAGE;
    next = (m->image[next] << 8) | m->image[slot];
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
