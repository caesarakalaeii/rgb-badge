"""Pictures on the badge's matrix: show.py ADDRESS SECONDS IMAGE [IMAGE ...]

Each IMAGE must be 40 pixels wide and 64 high. Its colours are scaled from
0-255 down to 0-16, the brightest the probe shows. The rail must be able to
come on (r<n>, a<n> first). Several images are shown in turn, STEP_S each,
for SECONDS in all; then the probe's hold time lets the rail go off.

    python3 show.py check        # the conversion, without a board
"""
import sys, time
import serial
from PIL import Image

W, H, MAX, STEP_S = 40, 64, 16, 4


def frame(image):
    """The bytes the probe's 'i' command takes: red, green, blue per LED, row by row."""
    assert image.size == (W, H), f"{image.size} is not {W} by {H}"
    return bytes(round(v * MAX / 255) for v in image.convert("RGB").tobytes())


def send(s, picture):
    """Rail on (or kept on), then the picture; the probe's answer about it, or None after 5 s."""
    s.write(b"e" + b"i" + picture)
    end, buf = time.time() + 5, b""
    while time.time() < end:  # the probe takes one command per report, so the answer takes a second
        buf += s.read(4096)
        for line in buf.decode(errors="replace").splitlines():
            if line.startswith(("image", "rail: not")):
                return line


def main(address, seconds, paths):
    frames = [frame(Image.open(p)) for p in paths]
    s = serial.serial_for_url(address if address.startswith("/dev/") else f"socket://{address}:23", timeout=0.1)
    end, shown = time.time() + seconds, 0
    while time.time() < end:
        reply = send(s, frames[shown % len(frames)])
        if shown < len(frames) or not str(reply).startswith("image: shown"):
            print(paths[shown % len(frames)], "->", reply)
        if not str(reply).startswith("image: shown"):
            sys.exit("the probe did not show it")
        shown += 1
        time.sleep(STEP_S if len(frames) > 1 else min(10, max(0, end - time.time())))


if sys.argv[1:] == ["check"]:
    test = Image.new("RGB", (W, H))
    test.putpixel((0, 0), (255, 128, 0))
    test.putpixel((39, 63), (8, 7, 255))
    data = frame(test)
    assert len(data) == W * H * 3 and data[:3] == bytes([16, 8, 0]) and data[-3:] == bytes([1, 0, 16]) and max(data) == MAX
    print("ok")
else:
    main(sys.argv[1], float(sys.argv[2]), sys.argv[3:])
