"""Any video clip for the badge, in colour and sideways, as src/<name>_art.h:

    python3 clip_art.py VIDEO NAME [START_S [SECONDS [FPS]]]   # e.g. clip.mp4 crysis 30 45 24
    python3 clip_art.py check                                  # the conversion, on a test pattern

ffmpeg doubles the colour (SATURATION: a handful of levels per colour
turns mild colours grey), scales the clip by area until it covers 64 x 40
and crops the middle, at FPS frames a second. The LEDs' light is linear in
the level, so each colour goes from sRGB to linear light and then to a
level, white at PEAK. That gives the contrast back and draws less current
than mapping the values straight (Crysis: 0.4 A on average against 0.65).
Then a palette of 128 and the codes of src/video.h, as Doom's demo does
(host/doomdemo_record.py): a pixel keeps its colour while the new one is
next to it. 48 s at 24 frames a second take about 0.7 MB of flash.
"""
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np

import video
from doomdemo_record import close, palette_of

ROOT = Path(__file__).resolve().parent.parent  # firmware/bringup
PEAK, SATURATION = 14, 2


def frames_of(path, start, seconds, fps):
    """The clip as an array (frames, 40, 64, 3) of 0-255."""
    raw = subprocess.run(["ffmpeg", "-v", "error", "-ss", str(start), "-t", str(seconds), "-i", str(path), "-vf",
                          f"fps={fps},eq=saturation={SATURATION},scale=64:40:force_original_aspect_ratio=increase:flags=area,crop=64:40",
                          "-f", "rawvideo", "-pix_fmt", "rgb24", "-"], check=True, capture_output=True).stdout
    return np.frombuffer(raw, np.uint8).reshape(-1, 40, 64, 3)


def convert(path, name, start=0.0, seconds=45.0, fps=24, out=None):
    """Writes the header; returns (frames, bytes of codes)."""
    rgb = frames_of(path, start, seconds, fps)
    palette, frames = palette_of(np.rint(PEAK * (rgb / 255) ** 2.2).astype(int))
    shown = frames.copy()
    for n in range(1, len(frames)):
        shown[n] = np.where(close(palette[shown[n - 1]], palette[frames[n]]), shown[n - 1], frames[n])
    size, _ = video.write_header(out or ROOT / "src" / f"{name}_art.h", name,
                                 f"{Path(path).name} from {start} s, {len(shown)} frames at {fps} a second, for src/app_{name}.h.",
                                 palette.tolist(), shown, 2 * fps, fps, "host/clip_art.py")
    return len(shown), size


if sys.argv[1:] == ["check"]:
    with tempfile.TemporaryDirectory() as tmp:
        clip, header = Path(tmp) / "clip.mp4", Path(tmp) / "test_art.h"
        subprocess.run(["ffmpeg", "-v", "error", "-f", "lavfi", "-i", "testsrc=size=320x180:rate=30:duration=3",
                        "-pix_fmt", "yuv420p", str(clip)], check=True)
        count, size = convert(clip, "test", 0, 2, 12, header)
        text = header.read_text()
        assert count == 24 and "TEST_VIDEO" in text and f"{count} frames, {size} bytes" in text
    print("clip_art.py ok")
elif __name__ == "__main__":
    path, name = sys.argv[1], sys.argv[2]
    count, size = convert(path, name, *(float(a) for a in sys.argv[3:5]), *(int(a) for a in sys.argv[5:6]))
    print(count, "frames,", size, "bytes")
