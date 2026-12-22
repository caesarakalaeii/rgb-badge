#!/usr/bin/env python3
"""Check Bad Apple end to end: video -> badapple.py -> the firmware's
framePixel() -> badge pixel, against the video shrunk and turned on its own.

Run: python3 test_animations/matrix_test/test_badapple.py  (needs ffmpeg, g++, numpy)
"""

import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
VIDEO = HERE.parent / "bad_apple.mp4"
WIDTH, HEIGHT = 40, 64
PICTURE_W = 53  # the 4:3 video, 40 pixels high once turned
DUMP = """
#include <cstdio>
#include "mapping.h"
int main() {
  uint8_t frame[HEIGHT * ((WIDTH + 7) / 8)];
  while (fread(frame, sizeof frame, 1, stdin) == 1)
    for (int y = 0; y < HEIGHT; y++)
      for (int x = 0; x < WIDTH; x++) putchar(framePixel(frame, x, y));
}
"""


def firmware_pixels(frames):
    """Every frame in the file `frames` as the firmware reads it, as (frame, y, x)."""
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "dump"
        compile_cmd = ["g++", "-std=c++17", "-I", HERE / "src", "-x", "c++", "-", "-o", exe]
        subprocess.run(compile_cmd, input=DUMP, text=True, check=True)
        with open(frames, "rb") as stdin:
            out = subprocess.run([exe], stdin=stdin, capture_output=True, check=True).stdout
    return np.frombuffer(out, np.uint8).reshape(-1, HEIGHT, WIDTH).astype(bool)


def expected_pixels():
    """The video shrunk to 53 x 40, cut at mid grey and turned like doom/badge.c:
    badge pixel (x, y) shows picture column y - 5 and row 39 - x."""
    shrink = ["-vf", f"scale={PICTURE_W}:{WIDTH}:flags=area,format=gray", "-f", "rawvideo", "-"]
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", VIDEO, *shrink], capture_output=True, check=True).stdout
    picture = np.frombuffer(raw, np.uint8).reshape(-1, WIDTH, PICTURE_W) >= 128
    badge = np.zeros((len(picture), HEIGHT, WIDTH), bool)
    left = (HEIGHT - PICTURE_W) // 2
    badge[:, left : left + PICTURE_W] = picture.transpose(0, 2, 1)[:, :, ::-1]
    return badge


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        frames = Path(tmp) / "badapple.bin"
        subprocess.run([sys.executable, HERE / "badapple.py", frames], check=True)
        got = firmware_pixels(frames)
    want = expected_pixels()
    assert got.shape == want.shape == (6572, HEIGHT, WIDTH), (got.shape, want.shape)
    wrong = np.argwhere(got != want)
    assert not len(wrong), f"{len(wrong)} pixels differ, first (frame, y, x): {wrong[:5].tolist()}"
    print(f"ok: all {len(got)} frames match the video, {got.mean():.0%} of pixels white")
