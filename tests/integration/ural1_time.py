"""Check transfer times and registers against a plain list of drum and tape events.

Nothing here is computed the way the core does it: every pulse and row of the
transfer is listed, sorted and applied in order.
"""
from pathlib import Path
import json
import random
import subprocess
import sys
from tempfile import TemporaryDirectory

TURN = 10_000_000
C53 = [28_000, 178_000] + [328_000 + 190_000*i for i in range(51)]
ZONES = [338_000 + 1_901_000*z for z in range(4)]
# Time of each counted drum pulse in a turn. Pulse 1 of zone 0 has index 0.
PULSES = [z + k*1_873_000//512 for z in ZONES for k in range(1, 513)]
PUNCHED = {
    1: [[35, 31, 27, 23, 19, 15, 11, 7, 3], [36, 34, 30, 26, 22, 18, 14, 10, 6, 2],
        [33, 29, 25, 21, 17, 13, 9, 5, 1], [32, 28, 24, 20, 16, 12, 8, 4]],
    0: [[], [36, 33, 30, 27, 24, 21], [35, 32, 29, 26, 23, 20], [34, 31, 28, 25, 22, 19]]}


def edges(offsets, start, turns=4):
    first = start//TURN - 1
    return [t*TURN + x for t in range(first, first+turns) for x in offsets]


def act(signal):
    """Trailing edge of the first C120 pulse that begins after the signal."""
    return min(x for x in edges(C53, signal) if x > signal) + 120_000


def access(sl, address):
    """Zone and trailing edge of each of the four pulses of a drum access."""
    n = (address & 0o1777) >> 1
    base = (sl//TURN - 1)*4
    found = []
    for i in range(base, base + 16):
        tail = 512*i + 511 - n
        times = [q//2048*TURN + PULSES[q % 2048] for q in (tail-128, tail)]
        if times[0] >= sl + 300_000:
            found.append((i % 4, times[1]))
    return found[:4]


class Tape:
    def __init__(self, start, before, number, empty, after):
        self.before, self.lead = before, number + empty
        self.blank = before + number + empty + after
        self.zones, self.cells, self.position = {}, {}, start

    def layout(self):
        return [(z, i) for z in sorted(self.zones) for i in range(self.blank + self.cells[z])]

    def give(self, zone, words, cells, T):
        """Change the layout and keep the place inside the current zone."""
        old = self.layout()
        if old:
            cell, rest = divmod(self.position % (len(old)*T), T)
            place = old[cell]
        if words is not None:
            self.zones[zone] = words
        self.cells[zone] = max(cells, self.cells.get(zone, 0))
        if old:
            self.position = self.layout().index(place)*T + rest


def transfer(kind, tape, zone, full, first, count, T, lag, coast, start, drum):
    width = 1 + full
    last = (first + (count-1)*width) % 2048
    began = start + TURN
    layout = tape.layout()
    loop = len(layout)*T
    origin = tape.position % loop
    where = layout.index((zone, tape.before))*T
    if where < origin:
        where += loop
    base = began + lag + where - origin
    delay = 0 if kind == "punch" else 30_000
    # The second SL comes as the first data cell begins.
    SL = {j: base + (tape.lead-2+j)*T + delay for j in range(1, count + 6)}
    final = (last + 2*width) % 2048 if kind == "record" else last
    end = min(x for x in edges([z - 18_000 for z in ZONES], SL[count+2], 6)
              if x > access(SL[count+2], final)[3][1])
    stop = min(x for x in edges([0], end) if x > end)

    def drum_word(i):
        a = (first + i*width) % 2048
        return drum[a] << 18 | (drum[a+1] if full and a % 2 == 0 else 0)

    def tape_word(i):
        halves = tape.zones[zone]
        if kind == "punch":
            return halves[i] if i < len(halves) else 0
        part = (halves + [0]*(2*count + 20))[i*width:(i+1)*width]
        return part[0] << 18 | (part[1] if full else 0)

    word = drum_word if kind == "record" else tape_word
    # On the same C120 pulse an SL acts before a drum group enters R.
    events = [(act(t), 1, "shift", 0) for t in SL.values() if t < end]
    if kind == "record":
        for k in range(1, count + 3):
            address = first + (k-1)*width
            for z, tail in access(SL[k], address):
                if full and address % 2 == 0:
                    place = z
                elif z//2 == address % 2:
                    place = z % 2
                else:
                    continue
                mask = 0o777 << 27 - 9*place
                events.append((act(tail), 2, "R", word(k-1) & mask))
    else:
        for k in range(1, count + 4):
            cell = base + (tape.lead-1+k)*T
            value = word(k-1)
            if kind == "punch":
                for i in range(4):
                    over = cell + T//8 + i*T//4 + 200_000
                    enter = min(x + 120_000 for x in edges(C53, over)
                                if x + 120_000 > over) + 170_000
                    if enter < end:
                        events.append((enter, 0, "R", sum(
                            value & 1 << b-1 for b in PUNCHED[full][i])))
            else:
                for g in range(4):
                    got = 0
                    for i in range(3*g, 3*g + 3):
                        if cell + i*T//12 + 180_000 < end:
                            got |= value & 7 << 33 - 3*i
                    m3 = cell + (3*g+2)*T//12 + 500_000
                    if m3 < stop:
                        events.append((act(m3), 0, "R", got))
    s = r = 0
    for _, _, what, value in sorted(events):
        if what == "shift":
            s, r = r, 0
        else:
            r |= value
    tape.position = (origin + stop - began - lag + coast*T) % loop
    fields = dict(kind=kind, full=full, count=count, last=f"{last | full << 11:04o}", cell=T,
                  lag=lag, coast=coast,
                  start=start, origin=origin, zone=where, loop=loop, sl=SL[count+2],
                  end=end, stop=stop, done=stop + TURN,
                  words=",".join(f"{word(count-1+i):012o}" for i in range(4)),
                  s=f"{s:012o}", r=f"{r:012o}")
    late = SL[count+3] < end
    return "transfer " + " ".join(f"{k}={v}" for k, v in fields.items()), stop + TURN, late


def interval(half):
    return f"80{half:06o}000"


def decimal(rng):
    digits = rng.choice("04") + "".join(rng.choice("0123456789") for _ in range(8))
    text = digits + rng.choice("02468")
    bits = int(text, 16)
    return "8" + text, (bits >> 38 & 1) << 35 | bits >> 1 & (1 << 35) - 1


def case(rng, tmp, seen):
    T = rng.choice([11_818_181, 13_000_000, 14_444_444, rng.randint(11_818_181, 14_444_444)])
    start = rng.choice([0, 1, 18*T, rng.randrange(10**9), rng.randrange(10**12)])
    line = rng.choice([400_000_000, 600_000_000, rng.randint(1, 50_000_000)])
    motion, options = {"punch": (50_000_000, 2), "magnetic": (25_000_000, 2)}, []
    if rng.randrange(4):
        lags = [rng.choice([0, 10**9, rng.randrange(10**8)]) for _ in range(2)]
        coasts = [rng.choice([0, 15, rng.randrange(16)]) for _ in range(2)]
        motion = dict(zip(motion, zip(lags, coasts)))
        options = ["--tape-lag", "%d,%d" % tuple(lags), "--tape-coast", "%d,%d" % tuple(coasts)]
    punched, magnetic = Tape(start, 8, 3, 2, 7), Tape(start, 15, 5, 7, 15)
    drum = [0]*2048
    deck, groups, code, held = {}, [], [], {}
    for i in range(2):
        kind = rng.choice(["punch", "read", "record"])
        full, count = rng.randrange(2), rng.randint(1, 5)
        first = rng.choice([0o1770, 0o2000, 0o3766, 0o1000, rng.randrange(0o200, 0o3770)])
        first ^= full & first & rng.randrange(2)  # full addresses even or odd
        zone = 4 + i if kind == "punch" else rng.choice([1, 0o20, 0o1003])
        size = count + rng.randrange(4)
        if kind == "read" and count << full > held.get(zone, 20):
            kind = "record"  # the first group left too short a zone
        if kind == "record":
            held[zone] = count << full
        groups.append((kind, zone, full, first, count))
        end = (first + (count-1)*(1+full)) % 2048
        code += [0o310000 | full << 11 | first, "punch read record".split().index(kind)+1 << 12 | zone,
                 full << 11 | end]
        if kind == "punch":
            if full:
                rows = [decimal(rng) for _ in range(size)]
            else:
                rows = [(interval(h), h << 18) for h in (rng.randrange(1 << 18) for _ in range(size))]
            deck[zone] = rows
    code += [0o320000, 0o320000, 0o340000, 0o370000]
    boot = [0o310100, 0o010003, 0o000100 + len(code) - 1, 0o220100, 0, 0, 0]
    deck[2] = [(interval(h), h << 18) for h in boot]
    deck[3] = [(interval(h), h << 18) for h in code]
    order = list(deck)
    rng.shuffle(order)
    text = ""
    for z in order:
        text += f"82000200000\n80000000000\n{interval(z << 6)}\n80000000000\n80000000000\n"
        text += "".join(row + "\n" for row, _ in deck[z])
        punched.zones[z] = [w for _, w in deck[z]]
        punched.cells[z] = len(deck[z])
    tape_text = ""
    for z in rng.sample([1, 0o20, 0o1003, 0o1100], 4):
        # A zone that is only recorded may be new.
        if all(g[0] == "record" or g[1] != z for g in groups) and rng.randrange(2) and z != 0o1100:
            continue
        tape_text += f"zone {z:04o}\n"
        halves = []
        for _ in range(rng.randint(10, 14)):
            pair = [rng.randrange(1 << 18) for _ in range(2)]
            halves += pair
            tape_text += "%06o%06o\n" % tuple(pair)
        magnetic.zones[z], magnetic.cells[z] = halves, len(halves)//2
    (tmp/"a.upt").write_text(text)
    (tmp/"a.umt").write_text(tape_text)
    result = json.loads(subprocess.check_output([
        "build/ural1-run", tmp/"a.upt", "--max-tacts", "1000", "--magnetic", tmp/"a.umt",
        "--magnetic-write", "--dump-magnetic", tmp/"out.umt", "--summary", "--elapsed",
        "--transfers", tmp/"log", "--cell-time", str(T), "--tape-start", str(start),
        "--line-time", str(line), *options]))
    lines = (tmp/"log").read_text().splitlines()

    now, expected = 0, []
    groups = [("punch", 2, 0, 2, 7), ("punch", 3, 0, 0o100, len(code)), *groups]
    for i, (kind, zone, full, first, count) in enumerate(groups):
        tape = punched if kind == "punch" else magnetic
        width = 1 + full
        if kind == "record":
            # An odd full address gives its half and an empty low half.
            tape.give(zone, [0 if full and first % 2 and k % 2 else drum[(first+k) % 2048]
                             for k in range(count*width)], count, T)
        elif kind == "read":
            tape.give(zone, None, -(-len(tape.zones[zone])//width), T)
        text, now, late = transfer(kind, tape, zone, full, first, count, T,
                                   *motion["punch" if kind == "punch" else "magnetic"], now, drum)
        expected.append(text)
        seen.add((kind, full, late))
        if kind == "punch":
            data = [h for w in tape.zones[zone] for h in ([w >> 18, w & 0o777777] if full else [w >> 18])]
        elif kind == "read":
            data = tape.zones[zone]
        if kind != "record":
            for k in range(count*width):
                if not full or first % 2 == 0:
                    drum[(first+k) % 2048] = data[k]
                elif k % 2:
                    drum[(first+k-1) % 2048] = data[k]  # the low half only
        if i == 1:
            now += TURN  # the jump
    assert lines == expected, "\n".join(["", *lines, "expected", *expected])
    for _ in range(2):
        finish = now + line
        while now < finish:
            now += TURN
    assert result["reason"] == "halt" and result["elapsed"] == now + 2*TURN
    s = expected[-1].split(" s=")[1][:12]
    assert result["printer"] == [s, s, ""]


rng = random.Random(1)
seen = set()
with TemporaryDirectory(dir="build") as name:
    for _ in range(int(sys.argv[1]) if len(sys.argv) > 1 else 200):
        case(rng, Path(name), seen)
    image = Path(name)/"a.mem"
    image.write_text("entry 0000\n0000 370000\n")
    run = ["build/ural1-run", image, "--max-tacts", "1"]
    for bad in (["--cell-time", "11818180"], ["--cell-time", "14444445"], ["--line-time", "0"],
                ["--line-time", "4294967296"], ["--tape-start", "-1"], ["--elapsed"],
                ["--tape-lag", "0"], ["--tape-lag", "0,1000000001"], ["--tape-lag", "0,0,0"],
                ["--tape-coast", "16,0"], ["--tape-coast", "-1,0"], ["--tape-coast", "0,"],
                ["--transfers", image]):
        assert subprocess.run([*run, *bad], capture_output=True).returncode == 2, bad
    assert "elapsed" not in json.loads(subprocess.check_output([*run, "--summary"]))
assert len(seen) == 12, seen  # each kind and width, with and without a late SL
