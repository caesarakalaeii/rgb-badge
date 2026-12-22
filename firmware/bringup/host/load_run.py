"""Load run on the 5 V rail: all lanes white at rising levels, with the fan.

    python3 load_run.py ADDRESS LEVEL:SECONDS [LEVEL:SECONDS ...]
    python3 load_run.py check        # the parser, without a board

Set the contract (r<n>) and the current limit (a<n>) first. The run switches
the rail on, waits for the fan, holds each level for its time and prints
what the probe measured over the second half of it, then goes dark, keeps
the fan running for COOL_S and switches the rail off. It stops early, the
same way, if the probe switches the rail off or refuses a frame, or if a
board sensor passes MAX_C. The matrix has no sensor of its own: keep the
times short.
"""
import re, statistics as st, sys, time
import serial

MAX_C, COOL_S = 55.0, 30
LINE = re.compile(r"pd (\d+) mV (\d+) mA.*?rail (ON|off) ([\d.-]+) V ([\d.-]+) A of ([\d.]+) A, tmp102 ([\d.]+) ([\d.]+) C")


def parse(line):
    """(input mV, input mA, rail on, rail V, rail A, limit A, tmp102 a, tmp102 b) or None."""
    m = LINE.search(line)
    return m and (int(m[1]), int(m[2]), m[3] == "ON", *map(float, m.group(4, 5, 6, 7, 8)))


def hold(s, command, seconds):
    """Send a command, collect the reports of `seconds`; True as second value if the run must stop."""
    s.write(command.encode())
    rows, buf, end, last_e = [], b"", time.time() + seconds, time.time()
    while time.time() < end:
        if time.time() - last_e > 10:  # the rail goes off 30 s after the last 'e'
            s.write(b"e")
            last_e = time.time()
        buf += s.read(4096)
        *lines, buf = buf.split(b"\n")
        for line in (l.decode(errors="replace") for l in lines):
            if line.startswith(("rail OFF", "leds: refused", "leds: frame FAILED", "rail: not enabled")):
                print("  probe:", line.strip())
                return rows, True
            row = parse(line)
            if row:
                rows.append(row)
                if max(row[6:]) > MAX_C:
                    print(f"  a board sensor reads {max(row[6:])} C")
                    return rows, True
    return rows, False


def main(address, steps):
    s = serial.serial_for_url(address if address.startswith("/dev/") else f"socket://{address}:23", timeout=0.5)
    rows, stop = hold(s, "e", 5)  # the fan takes about 3 s to come up
    print("level   rail V    A  (of)  input V     A   out W   in W  out/in  tmp102")
    for level, seconds in steps:
        if stop:
            break
        rows, stop = hold(s, f"w{level}", seconds)
        r = rows[len(rows) // 2:] or rows
        if r:
            mv, ma, _, v, a, lim, ta, tb = (st.mean(c) for c in zip(*r))
            print(f"{level:5} {v:8.2f} {a:5.2f} {lim:5.1f} {mv / 1000:8.2f} {ma / 1000:5.2f} {v * a:7.1f} "
                  f"{mv * ma / 1e6:6.1f} {v * a / (mv * ma / 1e6):7.2f}  {r[-1][6]:.1f} {r[-1][7]:.1f}")
    rows, _ = hold(s, "w0", COOL_S)  # dark, fan on
    if rows:
        print(f"dark for {COOL_S} s: {rows[-1][4]:.2f} A, tmp102 {rows[-1][6]:.1f} {rows[-1][7]:.1f}")
    s.write(b"o")


if sys.argv[1:] == ["check"]:
    row = parse("t= 1ms missing: | pd 20240 mV 432 mA, requested 20000 mV | rail ON 5.03 V 1.56 A of 6.0 A, tmp102 26.9 25.0 C | lanes 0")
    assert row == (20240, 432, True, 5.03, 1.56, 6.0, 26.9, 25.0), row
    assert parse("rail OFF: hold time over") is None
    print("ok")
else:
    main(sys.argv[1], [tuple(map(int, a.split(":"))) for a in sys.argv[2:]])
