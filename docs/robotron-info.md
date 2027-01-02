# Robotron classroom experiments

Ю. Соловьев, «Несколько слов о “Роботроне-1715”», *Информатика и образование*,
1991 №3 pp. 29–32 and №4 pp. 37–40. The author describes the 1715 and
explicitly marks exceptions for the 1715M. The [museum activity](https://ddanila.github.io/dac/?activity=info)
runs a new adaptation on the S550 / CAS / S600 / TOS/M 1.0 reference.
[Example guide](https://github.com/ddanila/dac/blob/main/docs/robotron/info-1991.md).

## Display

Run `make test-robotron-devices`. The menu-order test in
[robotron_devices_test.c](../tests/integration/robotron_devices_test.c)
takes two paths to the same display RAM. With visible field attributes, put a
reverse marker before MENU. If the terminating marker comes a refresh late,
the first space beyond the intended field is lit. Write the terminator first
and that space stays dark. Sample the intermediate frame as well as the
settled one. This isolates scanout from interpreter timing and BIOS translation.

In example 4 on p. 30 the comment says “stop” but the operand at port 19h
is zero. In the 1715M model both 00h and 40h disable video. Only 00h
starts a four-parameter reset. Following it immediately with 20h interrupts
that sequence. Read status once for VE and IC, then again to see IC clear.
The 40h/20h control case has VE without IC. This distinction matters even
when both redisplay the same text. Retain the current command decoder.
The listing supplies no physical status capture.

## Keyboard and printer

Run the firmware-specific checks with a local 2 KiB S600 ROM.

```sh
make build/robotron-keyboard-rom-test
build/robotron-keyboard-rom-test /path/to/s600.bin
```

[The ROM test](../tests/integration/robotron_keyboard_rom.c) uses ports 0Eh
and 0Ch to poll RR0, select RR1 and read each byte of a clean packet.
The low nibble of the first byte describes Ctrl, Shift, SI/SO and Lock.
The second byte is the key code. The optional matrix audit uses the same
path. The receiver error tests exercise overrun and reset separately.
A second consumer such as BIOS console input can take a byte between polls.
An empty read returns zero in this model, so example 6's “last byte” trick
has no guaranteed meaning. The S600 audit gives E0h, 1Bh for
contact 66. The separate character adapter maps Escape to 9Bh.

The repeat check holds Space (column 12, bit 1) with and without Lock
(column 8, bit 5). It compares complete packets over equal eight-million-tick
windows including the initial delay. These counts do not measure steady-state
frequency. The magazine's factor of two is not an acceptance limit. The
separate REP switch is column 8, bit 6.

Example 9 sends 2,000 NULs to LST. The museum verifies the byte stream.
The native printer tests separately cover CTS gating, a frame already
under way, and loss when gating is disabled. Power-on noise, analog printer
settling and a universal four-second delay are outside this model.
