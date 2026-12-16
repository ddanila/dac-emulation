#ifndef ISKRA1256_DATAPATH_H
#define ISKRA1256_DATAPATH_H
#include <stdbool.h>
#include <stdint.h>

/* Raw P3 pin levels. Masked-off bits have no value. */
typedef struct { uint8_t value, known; } iskra_byte;
typedef enum { ISKRA_X, ISKRA_LOW, ISKRA_HIGH } iskra_level;
typedef struct {
  iskra_byte rgcm;
  iskra_level w1, w2, w0;
} iskra_registers;

typedef struct {
  iskra_byte m2, f;
  uint8_t select;
  bool logic;
  iskra_level c4_n, c8_n, equal;
} iskra_datapath;

/* Active-low source commands sampled by P3 D25/D26 (bits 0..7
 * correspond to nets 142,141,140,144,143,137,241,138, bit 8 is D8.2 pin 3). */
enum {
  ISKRA_CORR_N=1, ISKRA_SHIFT_N=2, ISKRA_RGCM_N=4, ISKRA_IO_A_N=8,
  ISKRA_IO_B_N=16, ISKRA_RNO_N=32, ISKRA_RNOM_N=64, ISKRA_RSO_N=128, ISKRA_IO_C_N=256
};
typedef struct {
  iskra_byte m3, io[3], rno, rso;
} iskra_sources;
typedef struct {
  iskra_byte m4, m1;
  unsigned p3_select;
} iskra_route;
/* Direct-source subset of P4 D34 and P5 D34. Other inputs idle.
 * lines uses the bit numbering of iskra_timing_lines. */
unsigned iskra_direct_commands(bool pk, bool tab, unsigned lines);
iskra_route iskra_route_bus(unsigned commands_n, iskra_sources sources);

/* Net order 217,221,240,222,244,219. The first six bits are raw.
 * mux selects M1, correction, RgCM or the unresolved fourth input.
 * correction is the pair of externally supplied low and high correction nibbles. */
enum { ISKRA_MINUS_N=1, ISKRA_PLUS_N=2, ISKRA_DC_N=4, ISKRA_V_N=8,
       ISKRA_AND_N=16, ISKRA_II_T1_N=32 };
iskra_datapath iskra_p3(iskra_registers regs, unsigned pins, unsigned mux,
                        iskra_byte m1, iskra_byte correction);
/* Isolated f0 write edges outside IV.t2. This excludes asynchronous
 * set/clear and correction cycles. AVDC is P3 net 106. */
void iskra_p3_write(iskra_registers *regs, iskra_datapath bus, bool write_rgcm,
                    bool write_w, bool avdc);
iskra_level iskra_p4_condition(iskra_registers regs, uint8_t rgm);
#endif
