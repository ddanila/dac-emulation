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
On `done=1`, PC and command describe the next fetch, including indexing
and modification. Intermediate tacts hold PC and command. Each write
reports a half-address and new contents, including unchanged values.
Print and line advance are logical events. The trace ends on a machine
stop or on reaching the budget. Group transfer (31) stops as unsupported.
The runner excludes drum rotational delays and device mechanics.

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
  extra positions and final rounding. T47–51 pp. 45–48, T147 p. 134
  and T149 p. 136 give non-restoring division, two sets of 18 shifts
  and the last quotient digit. T142 p. 130 selects direct or inverted
  divisor magnitude by the dividend sign. T102 p. 96 routes carry
  through all 43 positions in tact one and through 37 in tacts two
  and three. The six extra positions then hold the top of the quotient
  (T100 p. 94). T85 p. 81 adds a rounding unit if the last remainder
  sign matches the divisor sign. T151 p. 138 decrements negative results
  in tact four without cyclic carry. The model preserves the sign of a
  zero quotient by parity (K23 note 2).
- On equality the first difference is −0. T145 p. 132 and T149 p. 136
  qualify the initial sign comparison by toggling φ in tact three for
  positive divisors and setting φ unconditionally in tact four.
  K26 p. 251 includes equality, while T46 p. 44 explicitly mentions
  only larger dividends.
  Ratios outside the single overflow
  position are diagnostic. R clears per K25–26 pp. 250–251.
- T151 p. 138, T154 p. 140, T158 p. 143 and T162–163 pp. 146–147
  describe the result transfers to R for sign, shift and logic.
  T72 p. 69 distinguishes mismatch from all-zero detection. K23 note 5
  and T162 align odd short logic operands low.
- T63–65 pp. 60–62 and T168 p. 152 describe normalization. Left
  shift counts include negative zero. T68 p. 65 and T171 p. 155 give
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

Open readings are for diagnostic replay only. For 06 with a zero
operand the model uses sign parity (K23 note 2). For division by zero
it emits a signed zero and φ. Odd full addresses use K23 note 4,
reading one half and writing the low half. These conventions do not
settle the alternatives in the
[discrepancy register](https://github.com/ddanila/ural-1/blob/main/reference/discrepancies.csv).
