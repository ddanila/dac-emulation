#ifndef ISKRA1256_MACHINE_H
#define ISKRA1256_MACHINE_H

#include "datapath.h"
#include "keyboard.h"
#include "memory.h"
#include "sequencer.h"
#include "timing.h"
#include <stddef.h>

/* Bounded ROM control model. No host instruction interpreter. */
typedef enum {
  ISKRA_PROGRESS, ISKRA_BUDGET, ISKRA_HELD_RESET, ISKRA_ROM_WAIT,
  ISKRA_NEED_CONDITION, ISKRA_NEED_DATAPATH,
  ISKRA_NEED_PERIOD, ISKRA_NEED_ALU, ISKRA_NEED_STACK, ISKRA_NEED_MUX,
  ISKRA_BREAK, ISKRA_NEED_M2, ISKRA_NEED_BUS, ISKRA_MEMORY_WAIT,
  ISKRA_NEED_MEMORY_CONTROL, ISKRA_NEED_READ_PATH, ISKRA_NEED_SHORT_ACCESS,
  ISKRA_ROM_HOLE, ISKRA_IO_WAIT, ISKRA_UNKNOWN_INPUT, ISKRA_UNLISTED,
  ISKRA_ALIAS_PAGE, ISKRA_ALIAS_DIGIT
} iskra_result;

enum {
  ISKRA_EV_CAPTURE = 1, ISKRA_EV_COUNT = 2, ISKRA_EV_OPERAND = 4,
  ISKRA_EV_LOAD = 8, ISKRA_EV_PAGE = 16, ISKRA_EV_STACK = 32,
  ISKRA_EV_UP = 64, ISKRA_EV_DOWN = 128, ISKRA_EV_USP = 256, ISKRA_EV_WRITE = 512,
  ISKRA_EV_AO = 1024, ISKRA_EV_ACCESS_SET = 2048,
  ISKRA_EV_CALL = 4096, ISKRA_EV_ANSWER = 8192, ISKRA_EV_RELEASE = 16384,
  ISKRA_EV_RSO = 32768, ISKRA_EV_DROP_CALL = 65536, ISKRA_EV_READ_ACC = 131072,
  ISKRA_EV_K_BUS = 262144, ISKRA_EV_TIMEOUT = 524288,
  ISKRA_EV_LOOKUP = 1u<<20, ISKRA_EV_IO_CALL = 1u<<21,
  ISKRA_EV_IO_REPLY = 1u<<22, ISKRA_EV_RETIRE = 1u<<23
};
/* Unverified board options. All zero preserves the evidence-only run. */
typedef enum { ISKRA_READ_STOP, ISKRA_READ_IDLE, ISKRA_READ_PLUS } iskra_read_trial;
typedef enum {
  ISKRA_K_STOP, ISKRA_K_PRESET_PLUS, ISKRA_K_PRESET_MINUS
} iskra_k_trial;
typedef struct {
  bool local_cpu_byte; /* P2 low bus only, no DMA */
  bool released_high; /* extend confirmed P2 pulls to all RSO pins */
  /* Candidate select 6 upper inputs. Default retains the old high bias.
   * Set explicit_b with a zero known mask to propagate unresolved pins. */
  bool explicit_b;
  iskra_byte select6;
  iskra_byte select5; /* raw D5..8 pin 14 levels, bits 4..7 */
  iskra_read_trial read;
  iskra_byte select4; /* D3..8 pin 15, raw bits 2..7 */
  iskra_k_trial group_k;
  /* Candidate P4/P5 writeback and address sequencing. */
  /* Independent trials for P3 D14.1 and the post-RIO W clock.
   * Neither is implied by accumulator writeback. */
  bool arithmetic_c4, read_w;
  bool writeback;
  bool subtract, fields, indexed_rom, peripheral, retire;
  bool probe_unlisted; /* allow raw decode under strict retirement guards */
  bool probe_common; /* open decoder outputs, common clocks only */
  bool ram_exec; /* experimental, 16 KiB data space with shared upper 8 KiB */
  bool decimal, expansion; /* digit serial trial and second P1 bank */
  bool empty_expansion; /* released data pins and timeout outside local RAM */
} iskra_experiment;

typedef struct {
  bool x1_30_low;
  /* Stop at unmodeled data effects instead of tracing independent AP controls. */
  bool strict_data;
  iskra_experiment experiment;
} iskra_profile;

/* Logical external data pins. pending freezes the CPU until acknowledged. */
typedef struct {
  uint8_t output, input, device, command, status;
  bool pending, answered;
} iskra_io_port;

typedef struct {
  uint8_t phase, src, dst, a, b;
  bool borrow_or_carry, minus;
} iskra_decimal;

typedef struct {
  iskra_decimal bcd;
  uint8_t second_bank; /* 4 KiB bank number, 0..1 on stock configurations */
  iskra_io_port io;
  uint8_t saved_ap, page_operand;
  iskra_byte index_n;
  iskra_sequencer seq;
  iskra_experiment experiment;
  iskra_timing timer;
  iskra_keyboard keyboard;
  iskra_registers regs;
  iskra_route route;
  iskra_p2_registers p2;
  iskra_byte ao_n; /* P2 D21/D22 parallel load, raw pin levels */
  iskra_level rso_enable, tgr_n;
  iskra_byte address_latch;
  iskra_datapath sample;
  bool sampled;
  uint64_t edges;
  uint32_t events;
  uint16_t commands_n;
  bool request, reset, ready;
  /* Diagnostic overrides. Supplying only byte width derives the word
   * and lane from AO and RSO. amp_high_n or upper_n selects the legacy
   * fixture with explicit word-coordinate pins instead. */
  iskra_byte amp_high_n;
  iskra_level upper_n, wide_n;
  bool memory_ready, cpu_call, call_withdrawn, read_unrouted;
  iskra_memory_bus memory;
  iskra_ram ram, expansion; /* Last so half-cycles skip the arrays. */
  /* When enabled, the lower half mirrors the boot ROM. The upper half is
   * the single shared byte array seen by fetch and the data port. */
  uint8_t program[ISKRA_ROM_SIZE];
} iskra_state;

typedef struct {
  const uint8_t *rom;
  iskra_profile profile;
  const uint8_t *valid; /* optional ISKRA_ROM_SIZE map, same lifetime as rom */
  iskra_state state;
} iskra_machine;

iskra_profile iskra_circuit_boot(void);
bool iskra_machine_reply(iskra_machine *, iskra_reply);

/* Borrow the logical reader image. Keep it alive for the machine lifetime. */
bool iskra_machine_init(iskra_machine *m, const uint8_t *rom, size_t size, iskra_profile profile);
void iskra_machine_power(iskra_machine *m);
void iskra_machine_reset(iskra_machine *m, bool down);
bool iskra_machine_contact(iskra_machine *m, unsigned sw, bool down);
iskra_bus iskra_machine_observe(const iskra_machine *m);
/* Raw port data and electrically resolved pins during an access. */
iskra_memory_controls iskra_machine_memory_controls(const iskra_state *s);
iskra_result iskra_machine_tick(iskra_machine *m);
/* Stop before capturing at break_at. Use ISKRA_ROM_SIZE for no breakpoint. */
iskra_result iskra_machine_run(iskra_machine *m, uint64_t budget, unsigned break_at);
/* In-process checkpoints for replay against the same ROM and profile. */
iskra_state iskra_machine_save(const iskra_machine *m);
bool iskra_machine_load(iskra_machine *m, const iskra_state *s);
#endif
