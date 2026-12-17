#ifndef ISKRA1256_MEMORY_H
#define ISKRA1256_MEMORY_H
#include "ram.h"
#include "datapath.h"

/* P2 D13-D16 and D9-D12. Settled byte ports, raw levels. A lane can
 * retain its value, sample M4, or sample its own memory pins. */
typedef struct { iskra_byte rno, rso; } iskra_p2_registers;
typedef enum { ISKRA_KEEP, ISKRA_FROM_M4, ISKRA_FROM_MP } iskra_p2_source;
bool iskra_p2_load(iskra_p2_registers *regs, iskra_p2_source low, iskra_p2_source high,
                   iskra_byte m4, iskra_word mp_n);
iskra_word iskra_p2_output(iskra_p2_registers regs);

/* Candidate direct address outputs at the P2 register boundary.
 * AMP1..15 and ML/ST are raw. Does not imply access or width. */
typedef struct { iskra_word amp_n; iskra_level upper_n; } iskra_address_pins;
iskra_address_pins iskra_p2_direct_address(iskra_byte ao_n, iskra_byte rso_n);

/* Settled P2 D25..28 write ports. The access drive mask uses bit 0
 * for ML/ST and bits 1..15 for AMP1..15, independent of data validity. */
iskra_byte iskra_p2_address_latch(iskra_byte previous, iskra_byte ao_n,
                                  bool arithmetic, bool tgr_n);
/* ML/ST at bit 0, AMP1..15 at bits 1..15. An enabled unknown
 * driver stays unknown even if there is a resistor on that line. */
iskra_word iskra_resolve_pins(iskra_word source, uint16_t drive,
                              uint16_t pull_up, uint16_t pull_down);
enum { ISKRA_P2_PULLS = 0x9e00 }; /* AMP9..12,15 on 3.055.147 */
typedef struct {
  iskra_address_pins address;
  iskra_word resolved_n;
  bool eligible; /* local byte transaction with complete controls */
  uint16_t drive;
  iskra_level write, wide_n;
  bool access, call, answer;
} iskra_memory_controls;

/* Logical local word coordinates, after P2 selection. Byte operations
 * always use bits 0..7 of the bus, including upper-byte accesses. */
typedef struct {
  uint16_t address;
  bool write, wide, upper;
  iskra_word data;
  /* Byte port nibble enables, zero selects the complete byte. */
  uint8_t field; /* 1 low, 2 high */
} iskra_memory_request;

typedef struct {
  iskra_memory_request request;
  iskra_word response;
  bool pending, answered;
} iskra_memory_bus;

/* P2 prepared transaction, call held until reply, then release.
 * Answer exactly once. The caller supplies the readiness transition. */
bool iskra_memory_begin(iskra_memory_bus *bus, iskra_memory_request request);
bool iskra_memory_answer(iskra_memory_bus *bus, iskra_ram *ram);
bool iskra_memory_release(iskra_memory_bus *bus);
#endif
