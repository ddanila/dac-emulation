"""Make a standalone 8080 ROM for the mainboard Juku keyboard and 320x241 video."""
import json
from pathlib import Path


def build(video, letters):
    rom = bytearray(16384)
    code = bytearray(video)
    labels, refs = {}, []
    screen = 0xd800
    bitmap = 0x1000

    def emit(*values):
        code.extend(values)

    def word(op, address):
        emit(op, address & 255, address >> 8)

    def branch(op, label):
        refs.append((len(code) + 1, label))
        word(op, 0)

    def mark(name):
        labels[name] = len(code)

    def text(y, string, scale=1):
        for i, char in enumerate(string):
            for row, bits in enumerate(letters.get(char, [])):
                for col, bit in enumerate(bits):
                    if bit == '1':
                        x = 160 - len(string)*4*scale + (i*8+col+1)*scale
                        for dx in range(scale):
                            for dy in range(scale*2):
                                offset = (y+row*scale*2+dy)*40 + (x+dx)//8
                                rom[bitmap+offset] |= 128 >> ((x+dx) % 8)

    text(32, 'DAC / CLASSROOM 01')
    text(62, 'JUKU E5104', 2)
    text(113, 'TYPE THE WORD   J U K U')
    text(200, 'RESET TO START AGAIN')
    for y in (18, 222):
        rom[bitmap+y*40+3:bitmap+y*40+37] = b'\xff'*34
    slots = [screen+150*40+13+4*i for i in range(4)]
    for slot in slots:
        rom[bitmap+slot-screen+18*40] = 0x7e

    emit(0xf3)                   # DI
    word(0x31, 0xd700)           # SP below video
    word(0x21, bitmap)
    word(0x11, screen)
    word(0x01, 40*241)
    mark('copy')
    emit(0x7e, 0x12, 0x23, 0x13, 0x0b, 0x78, 0xb1)
    branch(0xc2, 'copy')
    emit(0x0e, 0, 0x16, 0)       # C = progress, D = held
    mark('scan')
    emit(0x06, 0)                # B = matrix column
    mark('column')
    emit(0x78, 0xd3, 4, 0xdb, 5, 0x0f)  # OUT A, IN B, RRC (GS in carry)
    branch(0xd2, 'contact')
    emit(0x04, 0x78, 0xfe, 16)
    branch(0xc2, 'column')
    emit(0x16, 0)                # rearm only after a full idle sweep
    branch(0xc3, 'scan')
    mark('contact')
    emit(0x2f, 0xe6, 7, 0x5f, 0x7a, 0xb7)  # E = decoded 74148 row
    branch(0xc2, 'scan')
    emit(0x16, 1, 0x78, 7, 7, 7, 0xb3, 0x6f, 0x26, 0x0c, 0x7e, 0x5f)
    # E = letter from contact table. Save progress and held flag while drawing.
    emit(0x79, 0x87, 0x6f, 0x26, 0x0d, 0x7e, 0x23, 0x66, 0x6f)
    emit(0x7b, 0xc5, 0xd5)
    branch(0xcd, 'put')
    emit(0xd1, 0xc1, 0x69, 0x26, 0x0e, 0x7e, 0xbb)
    branch(0xc2, 'scan')         # retry same slot on mismatch
    emit(0x0c, 0x79, 0xfe, 4)
    branch(0xc2, 'scan')
    for i, char in enumerate('WELL DONE'):
        word(0x21, screen+180*40+16+i)
        emit(0x3e, ord(char))
        branch(0xcd, 'put')
    emit(0x76)                   # HLT until Reset
    mark('put')                  # A = ASCII, HL = first scanline
    emit(0xeb, 0x6f, 0x26, 0, 0x29, 0x29, 0x29, 0x29)
    word(0x01, 0x400)
    emit(0x09, 0xeb, 0x06, 14)
    mark('row')
    emit(0x1a, 0x77, 0x13, 0x7d, 0xc6, 40, 0x6f, 0x7c, 0xce, 0, 0x67, 0x05)
    branch(0xc2, 'row')
    emit(0xc9)
    for offset, label in refs:
        code[offset:offset+2] = labels[label].to_bytes(2, 'little')
    assert len(code) < 0x400
    rom[:len(code)] = code
    for char, rows in letters.items():
        for y in range(14):
            rom[0x400+ord(char)*16+y] = int(rows[y//2], 2) << 2
    layout = Path(__file__).resolve().parents[1]/'machines/juku/keyboards.json'
    rom[0xc00:0xc80] = b'-'*128
    for key in json.loads(layout.read_text())['layouts']['juku']['keys']:
        if key['label'] in letters:
            rom[0xc00+key['id']] = ord(key['label'])
    rom[0xd00:0xd08] = b''.join(slot.to_bytes(2, 'little') for slot in slots)
    rom[0xe00:0xe04] = b'JUKU'
    return rom
