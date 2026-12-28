"""Check compact workload records against a short native replay."""
import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory


with TemporaryDirectory(dir="build") as tmp:
    image = Path(tmp) / "groups.mem"
    log = Path(tmp) / "checkpoints"
    tape = Path(tmp) / "zones.umt"
    image.write_text("""entry 0000
0000 310020
0001 030001
0002 000020
0003 310021
0004 030002
0005 000021
0006 370020
0007 320000
0010 340000
0011 310020
0012 020002
0013 160020
0014 370020
0020 123456
0021 234567
""")
    args = ["build/ural1-run", image, "--max-tacts", "50", "--resume-at", "0006",
            "--magnetic-write", "--dump-magnetic", tape]
    trace = list(map(json.loads, subprocess.check_output(args).splitlines()))
    result = json.loads(subprocess.check_output(
        [*args, "--summary", "--checkpoints", log, "--checkpoint-at", "0010"]))
    rows = list(map(json.loads, log.read_text().splitlines()))
    assert [r["event"] for r in rows] == ["record", "record", "stop", "pc", "play", "stop"]
    assert [r["zone"] for r in rows if r["zone"]] == ["0001", "0002", "0002"]
    assert rows[3]["printed"] == 1 and rows[3]["pc"] == "0010"
    assert result["printer"] == ["123456000000", ""]
    assert result["magnetic_reads"] == 1 and result["S"] == "0234567000000"
    assert result["tacts"] == len(trace)
    assert result["instructions"] == sum(t["done"] for t in trace)
    assert result["reason"] == "halt"
    for row in [*rows, result]:
        t = trace[row["tacts"] - 1]
        for field, key, width in [("S", "s", 13), ("R", "r", 12), ("counter", "f", 4),
                                  ("pc", "pc", 4), ("command", "command", 6)]:
            assert row[field] == format(t[key], f"0{width}o")
        assert row["phi"] is bool(t["phi"]) and row["omega"] is bool(t["omega"])

    # The lamp total follows the clock through tape and printer waits.
    lamps = Path(tmp) / "lamps"
    timed = json.loads(subprocess.check_output(
        [*args, "--summary", "--elapsed", "--lamps", lamps]))
    rows = list(map(json.loads, lamps.read_text().splitlines()))
    assert len(rows) == len(trace) and max(r["total"] for r in rows) > 100000
    assert sum(r["total"] for r in rows) * 1000 == timed["elapsed"]

    partial = json.loads(subprocess.check_output(
        ["build/ural1-run", image, "--summary", "--max-tacts", "1"]))
    assert partial["reason"] == "budget" and partial["instructions"] == 0

    # Idle tacts are rows of the instruction that caused them.
    image.write_text("""entry 0000
0000 020020
0001 010020
0002 000000
0003 160010
0004 370000
0020 300000
""")
    args = ["build/ural1-run", image, "--max-tacts", "20"]
    trace = list(map(json.loads, subprocess.check_output(args).splitlines()))
    assert [(t["idle"], t["done"], t["origin"], t["decoder"]) for t in trace] == [
        ("none", 1, 0, 0o02), ("none", 0, 1, 0o01), ("skip", 1, 1, 0),
        ("none", 0, 3, 0o16), ("retry", 1, 3, 0), ("none", 1, 4, 0o37)]
    result = json.loads(subprocess.check_output([*args, "--summary"]))
    assert result["tacts"] == 6 and result["instructions"] == 4

    # Compare a product and a four-tact division with the ordinary trace.
    detail = Path(tmp) / "arithmetic"
    image.write_text("""entry 0000
0000 020010
0001 060011
0002 070011
0003 370000
0010 200000
0011 200000
""")
    args = ["build/ural1-run", image, "--max-tacts", "10"]
    trace = list(map(json.loads, subprocess.check_output(args).splitlines()))
    result = json.loads(subprocess.check_output(
        [*args, "--summary", "--checkpoints", log, "--arithmetic", detail]))
    assert result == json.loads(subprocess.check_output([*args, "--summary"]))
    events = list(map(json.loads, detail.read_text().splitlines()))
    assert [r["phase"] for r in events] == [1, 1, 2, 3, 4]
    assert [r["instruction"] for r in events] == [2, 3, 3, 3, 3]
    assert [r["pc"] for r in events] == [1, 2, 2, 2, 2]
    for i, row in enumerate(events, 1):
        assert row["tact"] == i + 1 and row["command"] == trace[i-1]["command"]
        for key in ("s", "r", "extra"):
            assert row["before_" + key] == trace[i-1][key]
            assert row[key] == trace[i][key]
    assert events[0]["partials"] == [1 << 39] * 35
    for row in events[1:]:
        assert len(row["digits"]) == len(row["remainders"]) == (
            18 if row["phase"] in (2, 3) else 0)
    assert subprocess.run([*args, "--arithmetic", image], capture_output=True).returncode == 2

    # Lamp times come one line per tact and leave the trace alone.
    both = [*args, "--lamps", lamps, "--arithmetic", detail]
    assert trace == list(map(json.loads, subprocess.check_output(both).splitlines()))
    rows = list(map(json.loads, lamps.read_text().splitlines()))
    assert [(r["tact"], r["pc"]) for r in rows] == [
        (i, t["origin"]) for i, t in enumerate(trace, 1)]
    assert all(r["total"] == 10000 for r in rows)
    assert [len(rows[0][k]) for k in ("decoder", "counter", "command", "s", "r")] == [
        5, 11, 18, 37, 36]
    assert subprocess.run([*args, "--lamps", image], capture_output=True).returncode == 2
