"""The screen, or part of it, on the badge over Wi-Fi:

    python3 stream.py ADDRESS          # the whole screen, the badge turned sideways (top edge to the left)
    python3 stream.py ADDRESS --pick   # a region picked with the mouse (slurp)
    python3 stream.py ADDRESS --tall   # upright, 40 x 64
    python3 stream.py ADDRESS --test   # moving colour bars instead of the screen
    python3 stream.py check            # the conversion, without a badge

wf-recorder (Wayland compositors with wlr-screencopy, such as Hyprland)
captures the screen, and its ffmpeg filters double the colour and shrink it
by area to the badge's 64 x 40 (or 40 x 64), cropped to fill. Each colour
goes from sRGB to linear light and to an LED level, white at PEAK, as
host/clip_art.py does. The badge's bench firmware (pdb) takes the frames on
TCP port 7777 after the OTA password (from src/wifi_secret.h, or the
BADGE_PASSWORD variable), switches to its STREAM app and keeps its LIGHT
setting. Ctrl-C ends the stream; the badge goes back to waiting after 2 s.
"""
import argparse
import os
import re
import socket
import subprocess
import sys
import time
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parent.parent  # firmware/bringup
PORT, PEAK, SATURATION = 7777, 14, 2
W, H = 40, 64  # the matrix, upright


def packet(frame, tall):
    """One frame for the badge: frame is (H, W, 3) sRGB if tall, else (W, H, 3) as seen sideways."""
    levels = np.rint(PEAK * (frame / 255.0) ** 2.2).astype(np.uint8)
    upright = levels if tall else np.rot90(levels, -1)  # sideways: the picture's top is the matrix's right edge
    assert upright.shape == (H, W, 3)
    return b"BDG1" + np.ascontiguousarray(upright).tobytes()


def screen(tall, region, fps):
    """Frames from wf-recorder, forever."""
    w, h = (W, H) if tall else (H, W)
    cmd = ["wf-recorder", "-y", "-D", "-r", str(fps), "-c", "rawvideo", "-m", "rawvideo", "-x", "rgb24", "-F",
           f"eq=saturation={SATURATION},scale={w}:{h}:force_original_aspect_ratio=increase:flags=area,crop={w}:{h}",
           "-f", "/dev/stdout"] + (["-g", region] if region else [])
    rec = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    try:
        while len(data := rec.stdout.read(w * h * 3)) == w * h * 3:
            yield np.frombuffer(data, np.uint8).reshape(h, w, 3)
        sys.exit("wf-recorder stopped (is this a wlroots Wayland session?)")
    finally:
        rec.terminate()


def bars(tall, fps):
    """Moving colour bars, paced at fps."""
    w, h = (W, H) if tall else (H, W)
    hue = np.arange(w)[None, :, None] / w + np.array([0, 1 / 3, 2 / 3])
    for n in range(10 ** 9):
        frame = 127.5 + 127.5 * np.cos(2 * np.pi * (hue + n / (4 * fps)))
        yield np.broadcast_to(frame, (h, w, 3)).astype(np.uint8)
        time.sleep(1 / fps)


def password():
    if os.environ.get("BADGE_PASSWORD"):
        return os.environ["BADGE_PASSWORD"]
    return re.search(r'OTA_PASS\s+"([^"]*)"', (ROOT / "src" / "wifi_secret.h").read_text()).group(1)


def main():
    ap = argparse.ArgumentParser(description="Stream the screen to the badge over Wi-Fi.")
    ap.add_argument("address")
    ap.add_argument("--pick", action="store_true", help="pick a region with the mouse (slurp)")
    ap.add_argument("--tall", action="store_true", help="upright 40 x 64 instead of sideways 64 x 40")
    ap.add_argument("--test", action="store_true", help="colour bars instead of the screen")
    ap.add_argument("--fps", type=int, default=30)
    a = ap.parse_args()
    region = subprocess.run(["slurp"], capture_output=True, text=True, check=True).stdout.strip() if a.pick else None
    s = socket.create_connection((a.address, PORT), timeout=5)
    s.sendall(password().encode() + b"\n")
    sent, since = 0, time.time()
    try:
        for frame in (bars if a.test else lambda tall, fps: screen(tall, region, fps))(a.tall, a.fps):
            s.sendall(packet(frame, a.tall))
            sent += 1
            if time.time() - since >= 2:
                print(f"{sent / (time.time() - since):.1f} frames/s", flush=True)
                sent, since = 0, time.time()
    except (BrokenPipeError, ConnectionResetError):
        sys.exit("the badge closed the stream: wrong password, or another stream took over")
    except KeyboardInterrupt:
        pass


if sys.argv[1:] == ["check"]:
    wide = np.zeros((W, H, 3), np.uint8)
    wide[0, 0] = (255, 0, 0)      # the sideways picture's top left ...
    wide[W - 1, H - 1, 2] = 128   # ... and bottom right
    p = np.frombuffer(packet(wide, False)[4:], np.uint8).reshape(H, W, 3)
    assert p[0, W - 1].tolist() == [PEAK, 0, 0] and p[H - 1, 0, 2] == round(PEAK * (128 / 255) ** 2.2)  # as badge_set_wide
    tall = np.zeros((H, W, 3), np.uint8)
    tall[5, 7] = (0, 255, 0)
    p = np.frombuffer(packet(tall, True)[4:], np.uint8).reshape(H, W, 3)
    assert len(packet(tall, True)) == 4 + W * H * 3 and p[5, 7].tolist() == [0, PEAK, 0] and p.sum() == PEAK
    print("stream.py ok")
elif __name__ == "__main__":
    main()
