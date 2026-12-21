"""Turn ../bad_apple.mp4 into the frames the badapple firmware plays.

Each frame is 40 x 64 pixels at 1 bit per pixel (ffmpeg's monob), row by row
from the top left as seen from the front, 320 bytes, at the video's 30 fps.
The 4:3 picture is shrunk to 53 x 40, cut at mid grey into black and white,
centred and turned a quarter turn clockwise, like Doom (doom/badge.c).

PlatformIO runs this before every badapple build and writes .pio/badapple.bin.
By hand: python3 badapple.py OUT.bin
"""

import subprocess
import sys
from pathlib import Path

FILTER = "scale=53:40:flags=area,format=gray,lut=c0='255*gte(val,128)',pad=64:40:-1:0,transpose=clock,format=monob"


def convert(video, out):
    cmd = ["ffmpeg", "-v", "error", "-y", "-i", str(video), "-vf", FILTER, "-f", "rawvideo", str(out)]
    subprocess.run(cmd, check=True)


if __name__ == "__main__":
    convert(Path(__file__).resolve().parent.parent / "bad_apple.mp4", sys.argv[1])
else:  # PlatformIO pre-script for env:badapple, run by SCons
    Import("env")  # noqa: F821
    project = Path(env["PROJECT_DIR"])  # noqa: F821
    convert(project.parent / "bad_apple.mp4", project / ".pio" / "badapple.bin")
