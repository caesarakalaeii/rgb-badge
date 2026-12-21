"""Bad Apple!! for the badge, from test_animations/bad_apple.mp4 to src/badapple_art.h:

    python3 badapple_art.py

ffmpeg shrinks the 4:3 video by area to 64 x 48, and the middle 40 rows fill
the badge turned sideways. Each pixel is one of four greys, up to WHITE, and
changes only when the video is more than HOLD of a step past the grey shown:
that holds back the flicker of the video's own compression, which would
otherwise cost most of the space. host/video.py codes the frames.
"""
import subprocess
from pathlib import Path

import numpy as np

import video

ROOT = Path(__file__).resolve().parent.parent  # firmware/bringup
SOURCE = ROOT.parent.parent / "test_animations" / "bad_apple.mp4"
FPS, KEY = 30, 60       # the video's rate; a keyframe every 2 s
GREYS, WHITE = 4, 9     # white at LED level 9: a white frame takes some 1.6 A
HOLD = 0.3


def greys():
    """The frames as grey values of 0 to 1, shape (count, 40, 64)."""
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", str(SOURCE), "-vf", "scale=64:48:flags=area,format=gray",
                          "-f", "rawvideo", "-"], check=True, capture_output=True).stdout
    return np.frombuffer(raw, np.uint8).reshape(-1, 48, 64)[:, 4:44] / 255


def steps(frames):
    """Each frame as grey steps 0 to GREYS - 1, with the hold."""
    x = frames * (GREYS - 1)
    shown = np.rint(x[0])
    out = np.empty(x.shape, np.uint8)
    for n, frame in enumerate(x):
        shown = np.where(np.abs(frame - shown) > 0.5 + HOLD, np.rint(frame), shown)
        out[n] = shown
    return out


if __name__ == "__main__":
    frames = steps(greys()).reshape(-1, video.N)
    palette = [[round(WHITE * s / (GREYS - 1))] * 3 for s in range(GREYS)]
    size, _ = video.write_header(ROOT / "src" / "badapple_art.h", "badapple",
                                 f"Bad Apple!!, {GREYS} greys, {FPS} frames a second, for src/app_badapple.h.",
                                 palette, frames, KEY, FPS, "host/badapple_art.py")
    print(len(frames), "frames,", size, "bytes")
