#ifndef ISKRA_ASSEMBLY_H
#define ISKRA_ASSEMBLY_H

#include <stdint.h>
enum { I_ROM = 16384, I_SYMBOLS = 8192, I_NAME = 48 };
enum { I_LABEL, I_CONST, I_REGISTER, I_VAR };
typedef struct {
  char name[I_NAME];
  int value;
  unsigned type, length, line, pending, scope, pc;
  const char *expression; /* Only used while resolving forward constants. */
} iskra_symbol;

typedef struct {
  uint8_t bytes[I_ROM], kind[I_ROM], expected[I_ROM], check[I_ROM];
  uint32_t line[I_ROM];
  uint16_t origin[I_ROM];
  uint8_t instruction[I_ROM], reserved[65536];
  unsigned error_column, ram_size;
  uint16_t index[I_SYMBOLS*2];
  iskra_symbol symbols[I_SYMBOLS];
  unsigned count, error_line;
  char error[240];
} iskra_assembly;

/* kind: 0 hole, 1 retained/ordinary, 2 reconstructed. No file I/O. */
int iskra_assemble(iskra_assembly *out, const char *source, int allow_wrap);
typedef struct {
  const char *name, *manual, *form, *effect, *time_us;
  unsigned base, bits, size;
} iskra_instruction;
const iskra_instruction *iskra_describe(unsigned code);
unsigned iskra_disassemble(char text[64], unsigned pc, unsigned op, unsigned arg);
/* Explicit inferred encodings. Default APIs retain .byte round trips. */
const iskra_instruction *iskra_describe_extended(unsigned code);
unsigned iskra_disassemble_mode(char text[64], unsigned pc, unsigned op, unsigned arg, int experimental);
int iskra_assemble_mode(iskra_assembly *out, const char *source, int allow_wrap, int experimental);
int iskra_assemble_ram(iskra_assembly *, const char *, int wrap, int experimental, unsigned ram_size);
#endif
