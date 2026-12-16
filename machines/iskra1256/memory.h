#ifndef ISKRA1256_MEMORY_H
#define ISKRA1256_MEMORY_H
#include "ram.h"

/* Logical local word coordinates, after P2 selection. Byte operations
 * always use bits 0..7 of the bus, including upper-byte accesses. */
typedef struct {
  uint16_t address;
  bool write, wide, upper;
  iskra_word data;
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
