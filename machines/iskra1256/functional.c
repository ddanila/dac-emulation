#include "functional.h"

void iskra_functional_init(iskra_functional *m, const uint8_t *image, const uint8_t *valid) {
  *m = (iskra_functional){.image=image, .valid=valid};
}

static bool available(iskra_functional *m, unsigned address) {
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

/* Packed decimal workspace. The source bank and alignment are hypotheses
 * from the ROM's digit loops. Sample borrow before the quotient digits. */
static void decimal(iskra_functional *m, bool minus) {
  unsigned offset = m->acc & 7, base = m->acc & 8 ? 8 : 16;
  int carry = 0;
  for (unsigned n = 0; n < 8; ++n) {
    unsigned src = n + offset < 8 ? m->ram[base + n + offset] : 0;
    unsigned result = 0;
    for (unsigned bit = 0; bit <= 4; bit += 4) {
      int digit = (src >> bit) & 15;
      int value = ((m->ram[n] >> bit) & 15) + carry + (minus ? -digit : digit);
      carry = value < 0 ? (value - 9) / 10 : value / 10;
      result |= (unsigned)(value - carry * 10) << bit;
      if (minus && n == 7 - offset && bit == (base == 8 ? 4u : 0u))
        m->w2 = carry >= 0;
    }
    m->ram[n] = (uint8_t)result;
  }
  if (!minus) m->w2 = carry > 0;
  m->acc = 0;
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
  if (m->device == 5) {
    m->acc = 2;
    if (cmd == 9) return ISKRA_F_DISPLAY;
  } else {
    m->acc = reply.status < 0 ? 0 : (uint8_t)reply.status;
    if (reply.valid_mask) m->input = reply.data & reply.valid_mask;
  }
  return ISKRA_F_STEP;
}

static void memory(iskra_functional *m, unsigned op, unsigned operand) {
  unsigned group = op >> 4;
  unsigned short_addr = 0x18 | (op & 7);
  if (op == 0x24 || op == 0x25) m->address = operand;
  else if (group == 4 || group == 8 || group == 12) m->address = 0x20 | (op & 15);
  else if (op & 8) m->address = (m->page << 8) | m->ram[short_addr];
  else m->address = short_addr;
  bool local = m->address < sizeof m->ram;
  unsigned value = local ? m->ram[m->address] : 0;
  bool nibble = group == 5 || group == 6 || group == 9 || group == 10 ||
                group == 13 || group == 14;
  unsigned shift = (group & 1) ? 0 : 4;
  if (op == 0x25 || op >= 0xc0) {
    if (nibble)
      value = (value & ~(15u << shift)) | ((m->acc & 15u) << shift);
    else value = m->acc;
    if (local) m->ram[m->address] = (uint8_t)value;
    m->acc = 0;
  } else {
    if (nibble) value = (value >> shift) & 15;
    arithmetic(m, value, op >= 0x40 && op < 0x80);
  }
}

iskra_functional_result iskra_functional_step(iskra_functional *m) {
  unsigned pc = m->pc, page = pc & 0x3f00;
  if (!available(m, pc)) return ISKRA_F_HOLE;
  unsigned op = m->image[pc], next = page | ((pc + 1) & 255), operand = 0;
  iskra_functional_result result = ISKRA_F_STEP;
  if (op <= 0x25 || (op >= 0x2c && op <= 0x2f)) {
    if (!available(m, next)) return ISKRA_F_HOLE;
    operand = m->image[next];
    next = page | ((pc + 2) & 255);
  }
  if (op < 0x20) {
    m->sp = (m->sp + 1) & 15;
    m->stack[m->sp] = (uint16_t)next;
    m->written |= 1u << m->sp;
    next = m->bank | (op << 8) | operand;
  } else if (op <= 0x22) {
    if (op == 0x20) m->acc ^= operand;
    if (op == 0x21) m->acc &= operand;
    if (op == 0x22) m->acc |= operand;
    m->w1 = !m->acc;
    m->w2 = false;
  } else if (op == 0x23) {
    arithmetic(m, operand, false);
  } else if (op == 0x26) {
    unsigned address = page | m->acc;
    if (!available(m, address)) return ISKRA_F_HOLE;
    m->acc = m->image[address];
  } else if (op == 0x27) {
    m->output = m->acc;
    m->acc = m->input;
    m->input = 0;
  } else if (op == 0x28) {
    if (m->polled && !m->keys.request) return ISKRA_F_WAIT;
    m->polled = !m->keys.request;
    m->w1 = true;
    m->w2 = m->keys.request;
    m->acc = 0;
  } else if (op == 0x29) {
    result = command(m);
    if (result == ISKRA_F_WAIT) return result;
  } else if (op >= 0x2c && op <= 0x2f) {
    bool taken = op == 0x2c ? !m->w1 : op == 0x2d ? m->w1 : op == 0x2e ? m->w2 : true;
    if (taken) next = page | operand;
    if (op != 0x2f) m->acc = 0;
  } else if (op == 0x30) {
    unsigned slot = page | ((pc + 2 + m->acc) & 255);
    if (!available(m, next) || !available(m, slot)) return ISKRA_F_HOLE;
    next = (m->image[next] << 8) | m->image[slot];
    m->bank = next & 0x2000;
    m->acc = 0;
  } else if (op == 0x31 || op == 0x39) {
    m->bank = (pc & 0x2000) ^ 0x2000;
  } else if (op == 0x35 || op == 0x36) {
    decimal(m, op == 0x36);
  } else if (op == 0x3b) {
    if (!(m->written & (1u << m->sp))) return ISKRA_F_STACK;
    next = m->stack[m->sp];
    m->written &= ~(1u << m->sp);
    m->sp = (m->sp - 1) & 15;
    m->bank = next & 0x2000;
  } else if (op == 0x3f) {
    m->page = m->acc;
    m->acc = 0;
  } else if ((op & 0xf8) == 0x58 || (op & 0xf8) == 0x68) {
    arithmetic(m, 1 + (op & 3), !(op & 4));
    if (op < 0x60) {
      if (m->address < sizeof m->ram) m->ram[m->address] = m->acc;
      m->acc = 0;
    }
  } else if (op == 0x24 || op == 0x25 || op >= 0x40) {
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
