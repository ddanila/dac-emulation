# Iskra-1256

Experimental internal component of the ROM interface (П6, drawing 3.055.150
variant 1). The eight-bit address counter wraps locally. Its high address,
command phase, stack and control timing are separate circuits. The caller
supplies their signals. Input select values 0–3 use nets 1–8, 85–92, 9–16
and 93–100 respectively. Page-only inputs are handled by the sequencer.

Test with `make test-iskra-p6`. The separate Iskra hardware research
repository compares this component with a structural Verilog model.
There is no session kind or machine boot support yet.

The reader packs the command line (counter bit 0), АП lines 1–7
(counter bits 1–7), АП lines 8–13 (page), then X1:30. This projection
does not determine the physical setting of X1:30. The strobe helper
predicts which decode enables a byte would assert if latched. Firmware
data and instruction boundaries must be established separately.

## 007-30 keyboard

The transaction model follows [3.040.259 ТО](https://retro-computer.ru/Lists/DocumentList/DispForm.aspx?ID=5)
table 1, section 6.2 and appendix 1. Contact IDs follow the manual.
The matrix on drawing 3.040.261 ends at S107. The drawing routes S108
to net 26 (Рус/лат) and S111 to net 25 (RS), reversing the appendix
labels. Use manual ID 108 for the separate Reset signal and 111 for LAT
until the physical variant is identified. No matrix byte is sent on Reset. Bit 7 follows the modifier behavior in 6.2.10.

The model accepts the first new press after D, clears the request on reading
the ready code and assumes a single interrupt enable per arm. These latch
lifetimes require hardware confirmation. It omits scan phase, debounce,
simultaneous-key priority and response timing. Test with
`make test-iskra-keyboard`.

## Decoder outputs

The decoder maps a latched byte to asserted lines on П4 and П5.
It follows 3.093.357 and 3.093.358. The component identifiers are
D numbers, separate from the placement numbers printed with a plus sign.
A zero mask means no output selected on the modeled package. It does
not imply a no-op. Timing is modeled separately. Arithmetic is unresolved.

## Timing and ROM control

Run `make test-iskra-sequencer`. The timing API advances one edge of
П3 net 208 in the free-running case. It accepts known masks for the
period inputs and stops before an edge requiring an unknown level.
The D23/D24 feedback and the decoder enable polarity are reconstruction
hypotheses. The clock block circuit and propagation delays are omitted.

The sequencer accepts individual external pulses, including separate
stack count and write pulses. Its 16-slot return stack assumes inverted
RAM outputs and a relative initial pointer of zero. It rejects unwritten
slots. On drawing (1) the page mux also accepts select 7 with the low five
РгМ bits and the separate ТгУСП bit. Selects 4–6 remain unresolved.
The caller supplies 32 KiB in logical reader order. A latch pulse samples
the current byte. Moving the address leaves the decoder inputs unchanged.
Power and Reset initialize separate experiments using the manual entry
addresses. There is no autonomous instruction dispatcher.

The fetch API runs one initial period with an active ROM request,
prompt data, an unblocked clock and all unrelated write controls idle.
It holds the selected X1:30 level throughout. The cycle pin is reconstructed
from the P4 and P5 group gates on the (2) drawings. At the final period
edge the timer indicates whether period I repeats or period II follows.
The API then returns ISKRA_STOP. It does not execute the rest of the
control network or establish a firmware instruction boundary.

## Continuous control and data probes

Run `make test-iskra-machine`. The bounded machine model takes the same
logical reader image. A tick commits a CPU half cycle or service step, or returns a
stop reason with the state unchanged. Breakpoints apply before latch
capture. CPU state, the keyboard, outstanding local memory request and
the two RAM banks are included in in-process checkpoints. Reset cancels
the request and retains RAM. Power clears the known masks.

The direct path samples the ROM bus for 20–23 at II.t1 f0 and writes
the accumulator and W flags when f0 ends. Unknown inputs propagate by
bit. A known flag can drive a conditional transfer. The first TAB/PK
load stops until its M2 source is established. Source selection assumes idle
external devices and no correction or asynchronous flag overrides.

For F0–F7 the candidate group A path loads four known AO bits at
I.t2 f0. Strict execution stops at the I.t3 access pulse with
`ISKRA_NEED_SHORT_ACCESS`. The open upper mux inputs and access
controls remain unresolved. No address fixture can authorize this call.

The candidate 37/3F path selects RgCM in I.t1 and captures M4 into
RSO in I.t2. `iskra_machine_memory_controls` reports drive and known
masks separately during access. The RSO port is disabled for F0..F7
and enabled at II.t1 for 24/25. The resolved mask also includes modeled
bias on released pins. Driven unknowns remain unknown.

An all-zero `iskra_profile.experiment` leaves the unverified controls
open. For diagnostics, `local_cpu_byte` assumes CPU byte exchanges on
the low data port and applies D5 direction sampling to short accesses.
It excludes external width and address overrides. `select5` supplies
raw levels and a known mask only for bits 4–7 on П6. `released_high`
tests pull-ups on the remaining released RSO pins. The optional
`read` trial clocks an idle or plus result from RIO through the ALU
once after release. Its event is ISKRA_EV_READ_ACC. Checkpoints
cannot cross these configurations. These options require physical
confirmation before use in a reference configuration.

For 24/25 the model loads the raw low address counter from M1. The
25 store term selects RgCM in II.t2 and loads RIO at II.t3 f0.
With `strict_data` the next tick requires settled address and lane
inputs. The default profile can project AP past an unresolved access,
invalidating affected read state. Neither profile boots a complete machine.

The direct byte experiment uses `iskra_p2_direct_address` with AO
and RSO raw levels. AO bit zero selects the lane. The other seven bits
and RSO form the 15-bit word address. An explicit `wide_n=ISKRA_HIGH`
with unknown override pins enables this experiment. Missing address
bits stop the call. Power clears RSO
knowledge. Key Reset holds the П2 cells in the absence of write pulses.

Legacy fixtures may supply `amp_high_n` (complemented high word address byte),
`wide_n` (low for a word) and `upper_n` (low for upper byte).
Supplying any known override address bit or lane selects this fixture
and requires a complete word address. Inputs default to unknown. Only local word
addresses 0–2047 are accepted. CALL freezes the transaction. ANSWER
waits for `memory_ready` and commits once. DROP_CALL samples read pins
into RIO and, for words, RSO while the reply is still asserted.
RELEASE removes the reply. Strict mode then stops at NEED_READ_PATH
until the register consumer is established. Service ticks suspend the
CPU timer and model ordering only. Reset cancels calls and leaves
external pins intact. Power removes fixture inputs and sets ready.

The datapath API takes raw electrical levels. The bus route accepts
settled source commands. Register writes and the f0 flag sample can be
driven independently. The П2 register helpers accept raw M4 and memory
pins with the port selects already decoded. The RAM transaction API
takes logical data after
local selection, in 16-bit word coordinates. Begin holds a request,
answer commits it once and release ends the exchange. Byte transfers
use the low eight bus bits even for the upper half of the addressed word.
The standalone bus API also accepts externally driven requests.

## Functional model

The instruction-level model starts with 4096 bytes of visible RAM. Set
`ram_size` before boot for larger configurations (up to 65536 bytes).
The separate circuit model retains the local 4 KiB board.

Attach a zero-initialized `iskra_tape` with caller-owned storage and
capacity to enable device 8/136. The backing store holds complete 256-byte
zones in traversal order. The ROM supplies the file framing. The model
supports sequential transfers and F04 winding. Its instantaneous status
transitions are inferred from the ROM. Physical two-track recording,
transport timing, write protection and arbitrary seeking remain open.

Set `printer` to attach a ready text printer at device 12. On
`ISKRA_F_PRINT`, consume `output` as one byte and resume execution.
The model accepts beginning, continuation and end commands from the ROM
without simulating mechanical timing or paper sensors.

For the [Искра 015-30 interface](https://retro-computer.ru/Lists/DocumentList/Attachments/6/ISKRA-1256%281982%29_BIF_015_30-DARO%20Printer%20Interface.pdf#page=5)
also set `daro` to a caller-owned, zero-initialized `iskra_daro`.
Table 3 distinguishes a completed command (2), a command in progress (1)
and a fault (0). Set `reset_polls` and `byte_polls` to the number of busy
status replies to return after initialization and after accepting each
byte. Zero allows completion by the first status request. Command 0
selects the interface without resetting this count. Setting `paper_out`
causes a fault reply on subsequent operations. A disconnected interface
gives no reply. A write with busy replies pending is ignored.

This models the order of events. Poll counts are experiment inputs.
The model makes no conversion to carriage or line feed times and
does not simulate the marks on paper.

Device 32 accepts an optional zero-initialized `iskra_adc` with two
caller-supplied 512-byte buffers. Command 11 selects the ±5 V input on
channel 1 or 2 (32 or 33) and rewinds that block. Commands 12 and 14
consume one byte each. This models the bus traffic for the 1988 two-channel
acquisition routine. This compatibility source and the clocked converters are separate.
Leave both pointers null on a machine without analog interfaces.

Attach a zero-initialized `iskra_analog` to `analog` and set the installed
mask for input 32 and outputs 36–39. Advance time by CPU retirement or
call `iskra_analog_advance` on a standalone bench. Supply integer mV inputs
at the current instant or route a channel to one of the outputs.
3.048.115 ТО and 3.048.114 ПС give first-result bounds. The model repeats at 48 µs, samples at
completion, rounds to the nearest step and changes the output after
100 µs. It does not simulate amplifier error or overvoltage behavior.

`connector005.h` provides marker placement for whole 005-33 media and
a separate 005-36-01 fixture at 5.282.310. Use a dedicated drive instance
for the external fixture. Its input is asserted connector functions, never
a CPU command. External speed and stop times remain estimates.

### Instruction observations and address experiments

Set the optional functional CPU `observe` pointer to caller-owned storage
after initialization. Each step replaces its ordered logical access list.
A blocked or faulting step can contain reads without retiring. Compare the
instruction counter before recording a completed instruction. The byte mask
identifies the selected bits and present distinguishes timeouts and holes.

For select 6, `explicit_b` enables a raw upper-nibble value and known mask.
The old experiment assumes high levels. The manual-compatible hypothesis
uses D0/F0 for select 6 and E0/F0 for select 5. Neither determines the
physical connection of unresolved inputs.

Two independent, default-off edge model trials distinguish flag data from
clock enable. `arithmetic_c4` passes the sampled low carry to W1 on
arithmetic commits. `read_w` clocks both flags with ACC after the final
RIO read and requires `ISKRA_READ_PLUS`. The two options are checked on
snapshot restore. Neither changes the functional interpreter. The trials
model settled values outside IV.t2. Physical clock timing remains open.

### Experimental circuit boot

Use iskra_circuit_boot() with iskra_machine_init and set machine.valid to a
ROM-sized presence map for sparse images. The caller supplies RAM contents
and responds to ISKRA_EV_IO_CALL using iskra_machine_reply. A pending call
holds the sequencer. Status -1 means no answer, 0..15 means an answered
command. W1 follows the answer in both engines (3.030.002 ТО §1.9).
Count ISKRA_EV_RETIRE once per successful tick. No interpreter is linked
into the edge model. See the research repository's docs/circuit-boot.md
for the switchable hypotheses and the limits of the boot experiment.

The circuit boot profile enables the decimal experiment. Setting
`experiment.decimal` holds the sequencer during the §1.10 decimal
transaction. Each byte takes two P1 reads, two low-slice P3 operations
with decimal correction and a P1 write. Invalid digits and unknown
operands stop execution. The number of edges is provisional.
`experiment.boards` is the number of installed 4 KiB P1 arrays, up to
sixteen, placed from address 0 upwards. Address lines 12–15 choose one.
The default is the single stock board.

The interpreter and circuit boot profile accept six inferred encodings
(33, 37, 38, 39, 3D, 3E). The decoder uses П4 D3 pin 5 for subtraction.
The additional checks on alias inputs reject invalid packed decimals,
unwritten returns and dispatch pages outside the 14-bit ROM before
execution. Physical behavior is unconfirmed. The assembly mode APIs
opt into explicit experimental names. Default listings preserve .byte.

For isolated experiments only, setting `experiment.probe_unlisted` on
the strict retirement profile permits the captured byte to drive its
normal decoder lines without experimental input checks. Missing bus
controls still stop execution. Never load a probe snapshot into a normal
profile.

### 005-33 cassette

`iskra_tape_command` supplies the firmware-facing device 8/136 service.
With no drive attached, the existing instantaneous TAP behavior applies.
An attached `iskra_transport` records motion delays on its own virtual
microsecond clock. Insert a cassette explicitly. A low-level caller can
issue motion and advance time while testing readiness. The synchronous
command adapter waits on that clock without changing CPU pacing. BOT and
EOT are logical media boundaries. The 10× winding speed and ten slots
per byte are experimental. Speed tolerances and channel skew apply to
offline waveform experiments.

For one forward block, set `tape.p12` to a caller-owned, zero-initialized
`iskra_p12` and leave `drive` null. Use the actual byte length of the
block. This service follows 3.030.002 ТО §6.9, tables 10–11 for the
3.055.146 interface. Command B sends a motion code. F reads detailed
status. Commands 8, 9, C and D initiate a transfer. Poll 4 until the
reply changes from 1 to 2 (complete) or 3 (framing error). On a completed
read, 4 puts the data byte on the information bus. It survives an
intervening F in the interface register. The firmware supplies the
length, compares bytes and verifies its own checksum.

`byte_polls` and `rewind_polls` count extra busy replies. Set
`at_beginning` to start with a latched rewind limit, `protected_media`
for the write interlock, or `bad_frame` for a separator fault at frame
one or a later data frame. `loss_at` drops drive readiness on a numbered
transfer command. `disconnect_after` simulates loss of the interface
after a number of answered transactions. In the latter case the CPU
observes a timeout, with W1 clear. A command client outside the CPU
can check `iskra_tape_connected` before issuing another command.

The service models forward transfer, stop and rewind only. A request
beyond the block stays busy. It does not predict physical media timing,
the ninth bit, end markers, or reverse playback. Use the separate
fixed-zone service for the standard П7 TAP workflow.

`crb.h` maps asserted tracks to bits using 3.060.048 ТО table 3.
The nine slots of §3.21.1 are interpreted as eight data bits and parity.
Both bit order and parity are selectable. Hardware interchange is unverified.

### Symbolic assembly

`iskra_assemble_ram` accepts a caller-owned assembly result, a single expanded
source string, wrap and experimental flags, and a RAM size in bytes.
`iskra_assemble_mode` defaults to 4 KiB. Allocate the result outside small
thread stacks. Inspect it only on success, except for the first error,
line and column. Symbol types distinguish ROM labels, constants, register
aliases and RAM reservations. Register values are their physical RAM
addresses. The instruction array gives the width at each opcode start,
and origin records the enclosing .org for each emitted byte.

The project layer in [Iskra research](https://github.com/ddanila/iskra-1256/blob/main/docs/assembly.md)
handles files, macro expansion, formatting and multi-diagnostic analysis.
The C API performs no file access and emits no implicit machine instructions.
