#ifndef ISKRA_ISA_H
#define ISKRA_ISA_H

/* 3.030.002 ТО, appendix 1. ROM addresses are reader offsets. */
enum iskra_opcode {
  I_CALL=0, I_XOR=0x20, I_AND, I_OR, I_ADDI, I_ADD_RAM, I_STORE_RAM,
  I_TABLE, I_EXCHANGE, I_POLL, I_IO, I_BNW1=0x2c, I_BW1, I_BW2, I_JMP,
  I_DISPATCH, I_BANK, I_BCDADD=0x35, I_BCDSUB, I_BANK_ALIAS=0x39,
  I_RET=0x3b, I_PAGE=0x3f,
  I_SUB_B=0x40, I_SUB_LOW=0x50, I_K_STORE=0x58, I_SUB_HIGH=0x60,
  I_K=0x68, I_SUB_A=0x70, I_ADD_B=0x80, I_STORE_B=0xc0
};

/* Encodings inferred from the low three decoder inputs on P4 D3.
 * Preserve the fetched byte for bus reads, provenance and diagnostics. */
static inline unsigned iskra_semantic(unsigned op) {
  switch (op) {
    case 0x33: case 0x37: case 0x38: case 0x39: case 0x3d: case 0x3e:
      return op ^ 8;
    default: return op;
  }
}

static inline int iskra_unresolved(unsigned op) {
  return op==0x2a || op==0x2b || op==0x32 || op==0x34 || op==0x3a || op==0x3c;
}

static inline unsigned iskra_next(unsigned pc, unsigned count) {
  return (pc & 0x3f00) | ((pc + count) & 255);
}

/* DISPATCH also reads a page byte, but has no sequential successor. */
static inline int iskra_operand(unsigned op) {
  return op <= I_STORE_RAM || (op >= I_BNW1 && op <= I_JMP);
}

static inline int iskra_k(unsigned op) {
  return (op & 0xf8) == I_K || (op & 0xf8) == I_K_STORE;
}
#endif
