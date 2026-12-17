"""UNI-T UPO1104 (firmware 1.01.0046) over the Linux usbtmc driver.

The scope sends most replies without the USBTMC bulk-IN header, so the
driver's read() rejects them ("wrong MsgID 85", 85 = 'U'). query() lets read()
send REQUEST_DEV_DEP_MSG_IN and then fetches the reply with the raw read
ioctl. Other quirks: SCALe and TRIGger:LEVel are entered divided by the probe
factor (10x probe: 0.2 means 2 V), OFFSet is in volts, the trigger source is
:TRIGger:SOURce CHANnel<n> (:TRIG:EDGE:SOUR does nothing), a single shot
reports TRIGED for about 0.5 s while it stores the record and only then STOP
(read it only after STOP; every capture lost on 2026-12-17 was read earlier), and some commands only answer in their long form
(:WAVeform:MODE?, :ACQuire:MEMory:DEPTh?). Only one process may talk to the
scope at a time.

Do not read the acquisition memory (:WAVeform:MODE RAW): at 70K and at 700K
depth the record comes back as 10240-point pieces, some of them from another
moment, and two reads of one stopped acquisition differ. The screen record
is repeatable. For a finer look, capture at a faster timebase: 700 points at
20 us/div is 0.4 us per point. Command reference: the UPO1000 programming manual,
https://assets.testequity.com/te1/Documents/pdf/uni-t/Uni-T_UPO1000_Programming_Manual_0424.pdf

    python3 scope.py '*IDN?' ':TIM:SCAL?'     # queries
    python3 scope.py --shot screen.png        # screenshot (needs Pillow)
    python3 scope.py --selftest               # end-to-end check, scope attached
"""
import ctypes, fcntl, io, os, sys, time

DEV = "/dev/usbtmc0"
_IOWR = lambda nr, size: (3 << 30) | (size << 16) | (91 << 8) | nr
_IOW = lambda nr, size: (1 << 30) | (size << 16) | (91 << 8) | nr
SET_TIMEOUT, RAW_READ = _IOW(10, 4), _IOWR(14, 20)


class Msg(ctypes.Structure):  # struct usbtmc_message, packed
    _layout_ = "ms"
    _pack_ = 1
    _fields_ = [("transfer_size", ctypes.c_uint32), ("transferred", ctypes.c_uint32),
                ("flags", ctypes.c_uint32), ("message", ctypes.c_void_p)]


fd = os.open(DEV, os.O_RDWR)
fcntl.ioctl(fd, SET_TIMEOUT, ctypes.c_uint32(500))


def read_raw(limit=4 << 20):
    out = b""
    while len(out) < limit:
        buf = ctypes.create_string_buffer(65536)
        m = Msg(65536, 0, 0, ctypes.addressof(buf))
        try:
            fcntl.ioctl(fd, RAW_READ, m)
        except OSError:  # timeout: nothing (more) to read
            break
        out += buf.raw[:m.transferred]
        if m.transferred < 65536 and m.transferred % 512:  # short packet ends the reply
            break
    return out


def write(cmd):
    os.write(fd, cmd.encode() + b"\n")


def _unframe(r):
    """Replies come both bare and with a proper 12-byte DEV_DEP_MSG_IN header."""
    if len(r) >= 12 and r[0] == 2 and r[2] == 255 - r[1]:
        return r[12:12 + int.from_bytes(r[4:8], "little")]
    return r


def query(cmd, timeout=2.0, binary=False):
    """Drain stale data, send, then let read() request the reply and the raw
    ioctl collect it. A text reply is complete once it ends in a newline."""
    read_raw()
    write(cmd)
    out, t = b"", time.time()
    while time.time() - t < timeout:
        try:
            os.read(fd, 64)
        except OSError:
            pass
        out += _unframe(read_raw())
        if out and (binary or out.endswith(b"\n")):
            break
    return out if binary else out.strip()


def _block(cmd, timeout):
    """Payload of a binary reply (IEEE 488.2 block: '#', digit count, length,
    data), collected across as many reads as the scope splits it into."""
    d = query(cmd, timeout=timeout, binary=True)
    if d[:1] != b"#":  # the scope sends an empty line while it has no finished acquisition
        raise IOError(f"{cmd}: no data block, got {d[:20]!r}")
    n = int(d[1:2]); end = 2 + n + int(d[2:2 + n])
    while len(d) < end:
        more = read_raw()
        if not more:
            break
        d += more
    return d[2 + n:end]


def wave(ch):
    """Screen record (700 points) of one channel as (dt, volts). The y
    increment comes without the probe factor, and offsets are displayed volts."""
    write(f":WAV:SOUR CHAN{ch}")
    time.sleep(0.15)
    pre = query(":WAV:PRE?").decode().split(",")
    dt, yinc, yref = float(pre[4]), float(pre[7]), int(pre[9])
    probe = float(query(f":CHAN{ch}:PROB?"))
    offs = float(query(f":CHAN{ch}:OFFS?"))
    return dt, [(b - yref) * yinc * probe - offs for b in _block(":WAV:DATA?", 5)]


def screenshot(path):
    from PIL import Image
    Image.open(io.BytesIO(_block(":DISPlay:DATA?", 8))).save(path)


def wait_for(*states, timeout=10):
    """Block until :TRIGger:STATus? reports one of the states."""
    t = time.time()
    while query(":TRIGger:STATus?").decode() not in states:
        assert time.time() - t < timeout, f"scope never reached {states}"
        time.sleep(0.3)


def selftest():
    """Force a single shot and check that the frozen screen record reads back
    the same twice. Leaves the scope in AUTO, triggering on CH1."""
    write(":RUN")
    write(":TRIGger:SOURce CHANnel4")  # a flat channel, so nothing but the force can trigger
    write(":TRIGger:SWEep SINGle")
    wait_for("READY")
    write(":TRIGger:FORCe")
    wait_for("STOP")
    first, again = wave(3), wave(3)
    assert len(first[1]) == 700, f"screen record has {len(first[1])} points, not 700"
    assert first == again, "two reads of one stopped acquisition differ"
    write(":TRIGger:SOURce CHANnel1")
    assert query(":TRIGger:SOURce?") == b"CHANnel1", "trigger source did not change"
    write(":TRIGger:SWEep AUTO")
    write(":RUN")
    print(f"ok: {len(first[1])} points at {first[0] * 1e6:g} us, read back identically")


if __name__ == "__main__":
    if sys.argv[1:2] == ["--selftest"]:
        selftest()
    elif sys.argv[1:2] == ["--shot"]:
        screenshot(sys.argv[2])
    else:
        for c in sys.argv[1:]:
            print(c, "->", query(c)[:300])
