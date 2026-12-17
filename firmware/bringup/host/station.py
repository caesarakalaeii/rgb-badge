"""Swap station: every ESP that appears on any /dev/ttyACM* gets 20 s of its
probe output captured and a verdict keyed by MAC (= the USB serial number)
appended to boards.log; the raw output goes to board_<mac>_<HHMMSS>.log.
Boards must already run the bring-up probe. Runs until killed.
"""
import glob, os, re, statistics as st, time, serial


def capture(port, seconds):
    t, s = time.time(), None
    while s is None and time.time() - t < 10:
        try:
            s = serial.Serial(port, 115200, timeout=0.3)
        except serial.SerialException:
            time.sleep(0.2)
    lines, t = [], time.time()
    while s and time.time() - t < seconds:
        try:
            l = s.readline()
        except serial.SerialException:
            break
        if l:
            lines.append(l.decode(errors="replace").rstrip())
    if s:
        s.close()
    return lines


def verdict(lines):
    txt = "\n".join(lines)
    sda = [float(x) for x in re.findall(r"idle SDA low ([\d.]+)%", txt)]
    miss = re.findall(r"missing:([^|]*?) extra:([^|]*)", txt)
    rb = re.findall(r"readback (\d+)/(\d+) bad", txt)
    pick = lambda k: next((l for l in lines if l.startswith(k)), k + " ?")
    return (f"reports {len(sda)}, 0x52 missing in {sum('0x52' in m for m, _ in miss)}, "
            f"0x70 seen in {sum('0x70' in e for _, e in miss)}, SDA low median {st.median(sda) if sda else '?'}%, "
            f"readback bad {rb[-1][0] + '/' + rb[-1][1] if rb else '?'}\n  "
            + "\n  ".join(pick(k) for k in ("boot scan", "regs 0x52", "regs 0x70", "imu config")))


log = open("boards.log", "a", buffering=1)
seen = set(glob.glob("/dev/ttyACM*"))
while True:
    now = set(glob.glob("/dev/ttyACM*"))
    new, seen = now - seen, now
    for port in new:
        time.sleep(0.5)
        mac = open(f"/sys/class/tty/{os.path.basename(port)}/device/../serial").read().strip().lower()
        out = capture(port, 20)
        open(f"board_{mac.replace(':', '')}_{time.strftime('%H%M%S')}.log", "w").write("\n".join(out))
        log.write(f"{time.strftime('%H:%M:%S')} {mac}: {verdict(out)}\n")
        print(f"{mac} done", flush=True)
        seen = set(glob.glob("/dev/ttyACM*"))
    time.sleep(0.3)
