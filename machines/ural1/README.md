# Ural-1

`make test-ural1` builds and checks the instance-based C11 core and builds
the native trace runner. For example, from the repository root:

```sh
make build/ural1-run
printf 'entry 0000\n0000 020010\n0001 070011\n0010 133000\n0011 160000\n' >build/ural1.mem
build/ural1-run build/ural1.mem --max-tacts 5
```

The example divides 91/256 by 7/16 (T50–51). The input starts with
`entry XXXX`, followed by octal half-address and half-word pairs
`XXXX XXXXXX`. Unspecified halves and initial registers are zero.
`--keys MASK` takes a decimal mask with key 1 at the low bit.
On φ the default skips one command, `--stop-phi` also stops and
`--block-phi` continues in sequence.

One JSON object per architectural tact uses decimal integers. S is the
raw modified ones' complement accumulator, split
between the 37 main positions (`s`) and six additional positions
(`extra`). R is a direct-code word. F is the complemented loop register.
`done=1` marks the last tact of an instruction. PC and command then
describe the next fetch, including indexing and modification. During 07
and the first tact of 15 they stay unchanged. Each write
reports a half-address and new contents, including unchanged values.
Print and line advance are logical events. The trace ends on a machine
stop or on reaching the budget. Real time is a separate count, described
below.

### Added tacts

Page numbers in this section refer to volume III of the technical
description (B, by PDF file number) and to M and Z below. K is the address
of the running command.

- 30 takes two tacts. The first ends with PC K+1 and the modifier in the
  command register, the 17 number bits inverted if it is negative. The second
  adds the command from K+1 (B443 p. 177, B445 p. 175).
- A skip after φ or 23 adds an idle tact. The running command ends with PC
  K+2 and the skipped command in the register. The idle tact fetches from
  K+2 (B315 p. 168, B450 p. 171). A stop on φ comes at its end (Z7 p. 6,
  M98 p. 97).
- A store by 16 or 15 that disturbs the next fetch ends with PC K+1 and
  the register clear. An idle tact repeats the fetch (B323 p. 182,
  B324 p. 184, M128–129 pp. 127–128). With d the stored minus the fetched
  position, `address >> 1 & 511`, this happens for d from 0 to 27 and
  from −491 down. The limit of 27 is an estimate from an approximate
  100 µs. The second range and the ignored low bit are inferences from
  fig. 12.27 (B437).

`idle` is `skip` or `retry` on idle tacts and `none` on all others. An idle
tact belongs to the instruction that caused it. `origin` and `original`
still name that instruction, `decoder` is 0 and only the idle row has
`done=1`. S, R, ω, φ and the drum do not change.

The model assumes that a store suppressed by the drum write inhibit
disturbs nothing. With command repeat on, the counter stays at K and a
skip still takes its idle tact. With clearing of the command register
inhibited, every fetch adds to it, including the one in an idle tact.
The rules do not cover these switch combinations.

## Real time

The core counts elapsed time since power-on in whole nanoseconds. Page
numbers are those of volume III (B) unless marked T, Y or M. Y198 is p. 198
of Yushchenko (1963), Sm9 is p. 9 of Smolnikov.

- A tact is one drum turn, 10 ms (T14 fig. 7.2, B55, Y198). Every counted
  tact adds one turn, idle tacts included. Instructions start at drum
  phase 0. A stopped machine adds nothing.
- A finished group replaces its counted tacts by its real time. Until its
  last tact the count is provisional. The last tact also sets S and R.
  The tact count itself never includes waits.
- A tape cell takes 13 ms (B498, B520). The setting accepts 11,818,181 to
  14,444,444 ns (Y198, B527). A half word takes a whole cell (B242, B373).
- Each tape is a loop of zones in number order. On punched
  tape a zone has 8 empty cells, a number of three cells, two empty cells,
  its data and 7 empty cells (B261 p. 72, B357 p. 248). On magnetic tape it
  has 15 empty cells, a number of five, 7 empty cells, its data and 15 empty
  cells (B500 p. 107). The 7 cells cover the way to the start punch and to
  the second СЛ (fig. 13.9 at B378). So position 0 lies in the middle of a
  gap (B512 p. 91). Its data cells
  never become fewer. Loaded magnetic lines take one cell each. If a zone is
  read as halves, it then keeps a cell for each half. All intervals after
  the header of a punched zone count as data, a punched gap too.
- The tape gets its start at the end of the first tact and its stop at the
  first tact boundary after the end signal. One idle tact follows
  (B370–371). The search takes the first zone number that passes completely.
- After the start the tape stands for a lag, 50 ms punched and 25 ms
  magnetic, then runs at full speed. After the stop it coasts two cells. The
  machine does not wait for that, but the next search begins further on, with
  the full lag. Lag and coast are estimates from data of the drive motor
  (B272 p. 92, B274 fig. 10.12, B507 p. 97, B510 p. 93).
- Initial input has no tact of 31. Its search tact is the first.
- The end signal waits for four drum pulses of the last word and the next
  C4 pulse (B226–227, B241–242, B370, B420). A recording first reads two
  more words, full or half to match the group (B370).
- After input S holds the last word and R the rows of the next cell that
  came before the end (B264–269, B285–291, B379, B518 fig. 10.6). After a
  recording they normally hold the two extra words (B371). If the end comes
  later than one more cell, S takes R once more (B352, B489 p. 125). A slow
  drum access can then leave part of a word in each. S holds direct code with the sign in the
  overflow digit (T174 p. 157). The guard digits and the sign trigger are
  zero (T105 p. 99). ω does not change.
- Commands 32 and 34 start a line of 600 ms, or 400 ms with the punch
  (B328–329, Y198, Sm9). A new line waits whole tacts for the previous one.
  Set the line time yourself, `perforate` does not change it. Listing
  modes and the print button take no line time.

Call `ural1_set_timing` for the cell time, the start position of both tapes
and the line time. Call `ural1_set_tape_motion` for the lag (0 to 1 s) and
coast (0 to 15 cells) of one tape. A machine that never does gets the
estimates. Both refuse bad values and calls during a transfer. Reset
keeps all settings, the elapsed time and the tape positions. After a group
`transfer` in the machine structure gives its times, words, S and R.

In the runner use `--cell-time NS`, `--tape-start NS` and `--line-time NS`.
`--tape-lag PUNCHED,MAGNETIC` takes ns, `--tape-coast PUNCHED,MAGNETIC` cells.
`--elapsed` adds `elapsed` to the final `--summary` object. `--transfers PATH`
writes one line per finished group. The path may be `/dev/stderr`. Times are
decimal ns, words and registers octal. `origin` and `zone` are tape
positions, `words` are the last word and the three after it.

## Arithmetic diagnostics

Use `--arithmetic PATH` with either trace or summary mode. A separate JSON
line records each tact of 05, 06 or 07. All values are decimal integers.
`tact`, `instruction` and `phase` count from one. `pc`, `command`, `op`
and `operand` describe the executing instruction. `before_s`, `before_r`
and `before_extra` precede it within the tact. `s`, `r`, `extra`, `omega`
and `phi` give the state after the tact.

- For 05 and 06, `factor` is the direct multiplicand without the extra
  places and the sign register of R, which 05 also uses. `partials` gives
  35 raw 43-bit sums after the magnitude bits, most significant first.
  `unrounded` is the input to final rounding. `correction` is the signed
  change in units of the last main accumulator place.
- For 07, `equal` records the equality latch. `quotient` is the stored
  quotient register. `remainders` and `digits` give 18 successive raw
  main sums and quotient registers before rounding in each of phases
  two and three. Both arrays are empty in phases one and four.
  `correction` records the phase-three increment.

Call `ural1_tact_trace` with a caller-owned `struct ural1_arithmetic` for
the intermediate values. The structure has no valid payload when `op`
is zero. These observations omit physical pulse delays.

For offline comparisons only, `make build/ural1-exact` requires a compiler
supporting 128-bit integers. It rounds the full product with the addend.
The optional `partials` still show the six-place calculation, while
`unrounded` gives the six guard positions from the exact sum. This
alternative is absent from the normal runner and WebAssembly module.

## Lamp times

Call `ural1_tact_lamps` or `ural1_step_lamps` with a caller-owned
`struct ural1_lamps`. It adds up the µs each panel lamp was lit, lowest digit
first, and their `total`. Share of time lit is the brightness of a lamp. The
results of the machine do not change. A stopped machine adds nothing, so draw
its state instead. Ordinary tacts do no work for this.

In the runner `--lamps PATH` writes one JSON line per tact, in trace and summary
mode. `tact` counts from one and `pc` is the address of the running command.
`total`, `omega` and `phi` are µs. The arrays `decoder` (5), `counter` (11),
`command` (18), `s` (37) and `r` (36) hold µs per lamp, digit 1 first.

The times follow these sources. И1–И5 are the working pulses (T14 fig. 7.2).

- The counter is one ahead of the running command and steps at И4. A jump that
  is taken loads it at И1 (B459 fig. 12.10, B313 p. 166).
- The command register fills at И3 and clears at И2 of the next tact
  (fig. 12.10). In 07 and 15 it holds the command until the last tact
  (B321–322 pp. 178–180), in 30 the modifier until the command is added (B443
  p. 177).
- The decoder holds the operation for its whole tact, and zero in the idle tact
  of a skip (B451 fig. 12.16).
- ω and φ change at И5. И1 of the next tact clears φ, except within 07, so φ of
  another command is a flash of 0.2 ms (T76 fig. 8.9, fig. 12.16). И1 clears ω
  only for the commands listed in fig. 8.9. Jumps and prints leave it lit.
- In tact one of 07 φ shows the sign of the dividend from И2 to И5 (T142
  p. 130). For equal numbers it is set at И4 of tact four.
- R fills in four groups as the word passes the heads. S changes at И3 in
  additions (T127 p. 117). 05 and 06 show 35 shifts and sums in four bursts of
  nine pulses (T139–141 pp. 127–129), 07 a remainder every 380 µs and then 36
  shifts of the quotient (T145–151 pp. 132–138), 11 its shifts (T157–158
  pp. 142–143).

These points are approximations.

- Every pulse acts at the trailing edge of its С120 pulse. Pulses shaped by
  С50 or С100 really end up to 70 µs earlier. Clearing just before a load at the
  same pulse is not shown, nor are carries.
- The decoder really changes at И6, about 50 µs before the tact ends.
- A drum group enters R at the first С120 pulse after its position has passed, as
  for a recording (B371). A burst of shifts starts at that same pulse. Half words
  use all four bursts.
- A burst schedule like that of 05 is used for 12–14, with the result entering S
  from the right. In 15 one left shift per С120 pulse follows И2, and a shift to
  the right takes one step. Rounding in 05 and 06 is one change of S, at И4 for
  a negative sum and at И5 otherwise. The last unit of a negative quotient is
  part of the change at И5.
- The sign lamp of R shows the sign digit of `r`. A word read from the drum
  brings its own sign with the first group.
- In 04 S shows its digits without the sign from И2 to И3.
- The idle tact before a stop on φ keeps φ lit. The books stop the machine before
  that tact instead (fig. 12.16).
- After a store that disturbs the next fetch the command register stays dark
  and the counter does not step.
- During a group the registers show what the core holds between tacts. Rows
  moving through R and S are not shown.
- Waits for the printer and the tape belong to the tact that adds them to
  `elapsed`. All lamps then keep the state from the start of that tact, with φ
  dark. So `total` always equals the elapsed time.
- With `print_mode` 1 φ, ω, S and R stay as they are.

## Long runs

```sh
build/ural1-run build/ural1.mem --max-tacts 60000000 --summary \
  --checkpoints build/checkpoints.jsonl --checkpoint-at 0001
```

With `--summary`, stdout carries a single JSON object. The runner streams
the `printer` array as it runs, using twelve octal digits per word and
an empty string per feed. The final state contains octal strings for
`pc` and `counter` (F, four digits each), `command` (six), `S` (thirteen)
and `R` (twelve), booleans `phi` and `omega`, and decimal counts for
`tacts`, `instructions` and `magnetic_reads`. Each completed instruction
counts once, including a group or initial input. Only completed playback
groups count as reads. Check `reason` for the machine stop or `budget`
for an exhausted limit. Both return exit status zero.

With either stdout format, `--checkpoints PATH` writes one JSON line per
machine stop (including resumed halts), completed group or selected fetch.
Repeat `--checkpoint-at OCTAL` to select next PCs after instruction
completion. The initial fetch alone produces no row. Each row has the same
state fields, with `reason` set to `none` while running, and a cumulative
`printed` count including feeds in place of the array. The `event` field
is `stop`, then in order of precedence a group (`punch`, `play`, `record`)
or `pc`. The executed address `origin` and active group `zone` are four
octal digits. Outside a transfer `zone` is null.

## Replay with devices

```sh
build/ural1-run record.upt --max-tacts 3000 --magnetic-write --dump-magnetic build/library.umt
build/ural1-run demo.upt --max-tacts 20000 --magnetic build/library.umt --resume-at 0005 --dump-drum build/demo.mem
```

These examples take external decks. A `.upt` starts with initial input.
Use `--magnetic` with either input type. Writing requires `--magnetic-write`
and a separate output path. Without a mounted image it starts with blank
tape. The runner exports completed zones in number order. A blank tape
produces no file, so use fresh paths. A drum dump contains the current
counter and all 2048 halves. Each `--resume-at` consumes one matching
executed 37 address in order, in octal, retaining its halt in the trace.

`origin` and `original` name the instruction being executed, `decoder`
its opcode, or 0 in an idle tact. During a group transfer `device` indicates punched input (1),
magnetic playback (2) or recording (3). It returns to idle (0) on
completion. `zone`, `progress` and `length` remain available until the
next selection. Counts are in drum halves. `committed` marks a completed
recording. Missing or short zones stop with `media-error`, inhibited
recordings with `protected`, unsupported endpoints with `unsupported`.

The text formats follow the [research decks](https://github.com/ddanila/emural/tree/dbc8d26ac4fd760a90e571daaa72a971d3e6e750/library/media).
Blank lines and lines beginning with `#` are ignored. UMT uses `zone XXXX`
and twelve octal digits per word, with six for an unpaired half. UPT
uses eleven digits per interval including the leading marker 8. The
five header intervals are `82000200000`, a blank, the zone number
(e.g. `80000200000`), then two blanks. Each blank is `80000000000`.
Zone data includes any punched gap. The runner limits input tapes to
4 MiB each.

For embedding, give `ural1_parse_tape` fresh caller-owned storage with
`capacity` zone slots. Set `writable` explicitly for recording. Keep
the storage alive while mounted and finish or reset transfers before
remounting. The C core has no process-wide state.

## Readings and limits

Scan IDs refer to the editions in the
[Ural-1 register](https://github.com/ddanila/ural-1/tree/main/reference).
The programming basis is Krinitsky et al., K23–34, pp. 248–259,
notes and table 8.1. The technical description, vol. 2 (T), supplies
the more detailed transfers below.

- T35–37 pp. 34–36, T127–129 pp. 117–119 and T133 p. 122 give the
  cyclic adder, sign latch and clearing paths. R retains the operand
  magnitude with the result sign. T70 p. 67 and T128 p. 118 inhibit
  φ for 26.
- T42–43 pp. 41–42 and T45 p. 43 give shifted partial products, six
  extra positions and final rounding. T139–141 pp. 127–129 specify
  shift before conditional transfer and the correction at И4 or И5.
  In 06, Yushchenko (1963), p. 210 (Y213), gives +0 for a nonzero
  multiplicand and either zero multiplier. A zero multiplier adds nothing,
  so it leaves +0 in 06 and S itself in 05. A zero multiplicand with a
  nonzero multiplier and a negative product adds −0. That turns +0 into −0
  and changes no other sum. The final rounding still applies. R is cleared.
  In a positive 05 φ, ω and the sign trigger are read before the rounding
  carry has passed all digits (T76, T178, T214, T216). So 35 ones that round
  up give 1.0 in S with φ = 0. After 0 ÷ 0 with equal signs, 05 with a zero
  factor gives ω = 0 and φ = 1.
- T47–51 pp. 45–48, T147 p. 134
  and T149 p. 136 give non-restoring division, two sets of 18 shifts
  and the last quotient digit. T142 p. 130 selects direct or inverted
  divisor magnitude by the dividend sign. T102 p. 96 routes carry
  through all 43 positions in tact one and through 37 in tacts two
  and three. The six extra positions then hold the top of the quotient
  (T100 p. 94). T85 p. 81 adds a rounding unit if the last remainder
  sign matches the divisor sign. T151 p. 138 decrements negative results
  in tact four without cyclic carry. A zero dividend and a nonzero divisor
  give +0 for all signs.
- No circuit tests the divisor for zero (T142–151 pp. 130–138). The ordinary
  steps run and φ is 1. 0 ÷ 0 gives +0 for unequal signs. For equal signs it
  leaves sign 0, overflow 1 and all digits one, with ω = 1 (Y214 p. 211). A
  store then writes −0. For n ÷ 0 let n′ be the dividend magnitude rounded
  up to an even integer. Equal signs give overflow and the digits 2³⁵ − n′,
  unequal signs a negative number with the digits n′ − 1.
- On equality the first difference is −0. T145 p. 132 and T149 p. 136
  qualify the initial sign comparison by toggling φ in tact three for
  positive divisors and setting φ unconditionally in tact four.
  K26 p. 251 includes equality, while T46 p. 44 explicitly mentions
  only larger dividends.
  Ratios outside the single overflow
  position are diagnostic. R clears per K25–26 pp. 250–251.
- T151 p. 138, T154 p. 140, T158 p. 143 and T162–163 pp. 146–147
  describe the result transfers to R for sign, shift and logic.
- R has no sign of its own. The trigger `sign` (А1) serves R and S
  (T105–106 pp. 99–100). It differs from the sign digit of S after 17 with
  the other sign, 0 ÷ 0 with equal signs and some transfers. 05 and 11 take
  the sign of R from it. `r` shows zero after 05, 06 and 07 even if the
  trigger is 1. Store, print, 04, 06 and 12–15 invert the digits of S by the
  trigger. A store or print, also in the listing of S, takes its sign from
  the overflow digit (T99 p. 93). 10 and 11 use the sign digit of S.
- R has six extra places too (`r_extra`). 11 to the right and the first tact
  of 15 to the right shift digits into them without rounding (T54 p. 51, T57
  p. 54, T66 p. 63, T97 p. 91). A copy from R to S takes them along, inverted
  for a negative word (T100 p. 94). A copy from S to R, a store and a print
  ignore the extra places of S (T98 p. 92, T171–172, T175–176). Every
  operation that loads R clears its extra places, so only 05 can use them,
  after 11 to the right. That use follows from figs. 8.16 and 8.56, no
  printed example shows it. The runner and the browser do not show `r_extra`.
- The sign register of R (`r_sign`, 09-Рг-20, fig. 8.18 T94) stands beside
  digit 35. 11 with count −0 leaves the sign of R there, and a transfer the
  sign that arrived in R (T95 p. 90, T157–158). It is cleared together with
  `r_extra`. 05 shifts it into digit 35 (T139 p. 127), so the multiplicand is
  then |R| + 1. No text mentions this effect. It follows from figs. 8.16,
  8.18 and 8.58. The runner and the browser do not show it.
- 07 tests for equal numbers in 37 places only (fig. 8.19). A first remainder
  between −1 and 0 units of the lowest digit counts as equal and sets φ, as
  for 3.5 ÷ 4 units. No text mentions this. Later tacts drop the extra
  places of the dividend.
- T72 p. 69 distinguishes mismatch from all-zero detection. K23 note 5
  and T162 align odd short logic operands low.
- T63–65 pp. 60–62 and T168 p. 152 describe normalization. Left
  shift counts include negative zero. 15 turns the 37 digits of S left until
  the top digit differs from the trigger. It does so even if R got only
  zeros, but then ω is 1 and the count is −0 (T120–121 pp. 111–112). T68 p. 65 and T171 p. 155 give
  storage via the overflow bit. For 20, T69–70 pp. 66–67 and K29
  p. 254 specify the sign test and identify its gate. This conflicts
  with the final sentence of T129 p. 119, which says ω is always clear.
  The model follows the gate description.
- Smolnikov M120–121 pp. 119–120 and M129–130, M134 pp. 128–129,
  133 describe control, command modification, complemented counting,
  indexing across opcode boundaries and stopping after fetch.
  Zhdanyuk Z7 p. 6 gives the φ switches. The implementation applies
  modification before indexing and represents the inactive initial
  counter separately from an active zero register.
- When the low eleven bits of the loop counter reach 3777, by 24 or by
  25 0000 or 4000, all twelve bits clear and indexing ends in that tact.
  That 24 still jumps. A later 24 falls through until the next 25
  (B433 p. 187, B326 p. 188).

An odd full address uses only its odd half (B244 p. 42, Y216–217
pp. 213–214, K23 notes 4 and 5). A read puts it in the high half with zeros
below, 12–14 in the low half. A store writes the low half of S there
(B565 p. 25). The even half keeps its value.

Open readings are listed in the
[discrepancy register](https://github.com/ddanila/ural-1/blob/main/reference/discrepancies.csv).

## Input and operator controls

- Smolnikov M103 p. 102, M106 p. 105 and Zhdanyuk Z18–20 pp. 17–19
  give initial input. During search the counter and command show 0001
  and 00 0002. Zone 2 supplies seven halves to 0002–0010, then execution
  starts at 0002. The model folds the implied jump into the final write.
- M139–142 pp. 138–141 and K34 p. 258 table 8.1 give the three-command
  group. The first selects start and width. The second selects punched
  input (01), magnetic playback (02) or recording (03) and zone. The
  third supplies the inclusive endpoint across drum wrap. Z19–20
  pp. 18–19 and M141 p. 140 distinguish the displays during ordinary
  search. The counter holds the third address while the command register
  shows the second line, switching to the third when the zone is found.
  The decoder holds 31. Punched short input uses the low three bits of each of six
  tracks. Full input uses nine tetrads with implicit low zero and a
  separate sign (Z13–14 pp. 12–13 figs. 4–5). Magnetic heads use zones
  0000–0177 and 1000–1177. The displayed recording end advances by four.
- M142–143 pp. 141–142 describe a repeated endpoint selection on
  full transfers, producing a false 01 and potentially φ. The core
  implements the documented correction and issues no spurious addition.
  Two odd full ends move (a₂ − a₁) / 2 + 1 words (Y224 p. 221). From tape
  the low half goes to the odd half. To tape the odd half goes to the high
  half with zeros below. Ends of different parity never meet (M141 p. 140),
  so they stop with `unsupported` before any write. The recording limit follows the M142 example with a maximum
  3772 short halves or 3772 address span in full mode (octal). The units
  remain uncertain.
- Logical scheduling uses a selection tact for 31, one search tact and
  one tact per item. Initial start begins in search. A paused transfer
  retains its place. Reset discards a pending recording, keeping the prior
  zone intact. These are replay conventions. Z5 p. 4 excludes groups
  from its pause guarantee.
- Z4–6 pp. 3–5, M102–103 pp. 101–102 and M106 p. 105 describe both
  erase buttons (one second here), drum and magnetic write inhibits,
  stops before zone search, counter and loop reset, single step, repeat,
  command accumulation and address stop before execution. Release a
  tape interlock and call `ural1_resume` to search. `ural1_reset` leaves
  drum, S, R and command intact. `ural1_step` excludes groups and
  completes 07, 15 and 30 (B443 p. 177, Z5–6 pp. 4–5) unless `split`
  selects individual tacts. Each idle tact needs its own press. A pause
  keeps a pending idle tact. Reset, `ural1_fetch` and entering a command
  discard it. Address stop and program print wait for the end of the
  instruction, including its idle tact. The reported split normalization malfunction has no specified
  numerical result and is not simulated. Use `ural1_tact` for debugging
  within a group.
- The φ lamp on the panel shows φ of the arithmetic unit, `phi` (B345
  p. 224). A latch in the third rack, `phi_latch`, remembers that φ occurred.
  Its neon is on the cell itself. It is set only while φ is not blocked, for 07
  at the end of tact four (B316 fig. 12.15, B450 p. 171, Smolnikov p. 97).
  `ural1_clear_phi` is the button that clears it. That has no other effect. Z12–15 pp. 11–14 and
  M104–105 pp. 103–104 describe command and number entry and drum
  inspection. To skip a tact enter a zero command and step. Use
  `control_address` with `ural1_control` for the display. The model
  aligns a selected short half high.
- Z8–11 pp. 7–10 figs. 2–3, K34 p. 258 and M143 p. 142 give program
  listing, direct-code output, decimal switches and counter selection.
  `print_mode` 1 lists without executing, 2 reports the command and
  resulting S. Both decimal switches must be on for packed decimal
  output. `ural1_print` emits one S event. The peripheral receives data
  and format flags including punch selection. Electrical supplies,
  printer mechanics and physical perforation are outside this model.

## Browser ABI 1

With Emscripten on PATH, run `make wasm-ural1 build/ural1-run` and
`node tests/integration/ural1_wasm.mjs path/to/visitor.upt`. The latter
compares native and browser states at every tact, including pause/resume,
and checks the terminal drum. Generate the example in the Ural checkout
with `python3 quorum/media.py`.

Instantiate one standalone module per machine, call `_initialize` and
`ural_boot`. The [binding](../../runners/browser/ural.c) defines the switch
and action numbers and the ordered Float64 snapshot (all integers fit
exactly). Entries 40 and 41 give the kind of the tact just made and
of a pending idle tact (0 none, 1 skip, 2 retry). Entry 42 is the elapsed
time in ns, exact for the first 104 days. Entry 6 is φ for the lamp, entry 7
the latch. `ural_timing` sets the cell time,
tape start and line time and returns 0 if it refuses them. A mounted tape
begins at the tape start.
`ural_lamps_clear` starts and restarts the [lamp times](#lamp-times).
`ural_lamps` returns them as 110 Float64 values in µs, lowest digit first: S
0–36, R 37–72, command register 73–90, decoder 91–95, counter 96–106, ω 107, φ
108 and the total 109. Each call refreshes the array.
Action zero observes without advancing. Copy the snapshot
before the next action. Drum and exported zones are Uint32 arrays.
Stage up to 4,000,000 bytes at `ural_buffer` and mount only while stopped.
A failed mount preserves the previous medium. The worker supplies
scheduling, file I/O and formatting. No JavaScript CPU state is required.
