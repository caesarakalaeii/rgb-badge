"""Doom's attract-mode demo, recorded for the badge into src/doomdemo_art.h:

    python3 doomdemo_record.py

Fetches doomgeneric at a pinned commit and the shareware DOOM1.WAD (checked
against its SHA-256) into firmware/bringup/.pio/doomdemo/ (ignored, so
neither is committed), builds Doom there with the backend below instead of
a window, and lets it play its title and first demo (DEMO1, E1M5) as fast
as it goes, one frame for every tic of Doom's 35 a second. Each frame is
shrunk by area to 64 x 40, exactly a fifth of Doom's 320 x 200, and taken to
LED levels at 255 -> LED_MAX_LEVEL, linear like the matrix itself. The clip
starts LEAD before the title melts into the demo and lasts SECONDS. The
palette has PALETTE colours (palette_of), and a pixel keeps its last colour
while the new one is close (close()), which roughly halves the size.
host/video.py codes the frames.

The frames come from id Software's shareware episode, which may be passed on
unmodified only; a recording in the firmware is a work derived from it.
"""
import hashlib
import os
import re
import subprocess
import urllib.request
from pathlib import Path

import numpy as np

import video

ROOT = Path(__file__).resolve().parent.parent  # firmware/bringup
WORK = ROOT / ".pio" / "doomdemo"
DOOMGENERIC = "https://github.com/ozkl/doomgeneric", "e257a09527062bfb986b6e5e0780839b6cbd5b71"
# Shareware DOOM1.WAD v1.8 (MD5 5f4eb849b1af12887dec04a2a12e5e62 on DoomWiki), as test_animations/matrix_test/doom
WAD = "https://www.pc-freak.net/files/doom-wad-files/Doom1.WAD", "bb449c7480e9a02a62012d041406e8e43daa51caa0650646d1307d8650b8f837"
FPS, KEY = 35, 70        # Doom's tic rate; a keyframe every 2 s
LEAD, SECONDS = 2, 80
LEVELS, PALETTE = 16, 128

# A doomgeneric backend without a window: every frame Doom draws goes to the
# file $OUT as 64 x 40 RGB, and it stops after $FRAMES. The clock moves only
# when Doom sleeps (waiting for the next tic, or during the melt), and
# singletics runs one tic each loop: every tic is one frame.
BACKEND = r"""
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "d_loop.h"
#include "doomgeneric.h"

static uint32_t now_ms = 1;
static long frames, limit;
static FILE *out;

void DG_Init(void) {
  limit = atol(getenv("FRAMES"));
  out = fopen(getenv("OUT"), "wb");
  if (!out) exit(1);
  singletics = true;
}
void DG_SleepMs(uint32_t ms) { now_ms += ms; }
uint32_t DG_GetTicksMs(void) { return now_ms; }
int DG_GetKey(int *pressed, unsigned char *key) { (void)pressed, (void)key; return 0; }
void DG_SetWindowTitle(const char *title) { (void)title; }

void DG_DrawFrame(void) {
  enum { S = DOOMGENERIC_RESX / 64 };
  uint8_t rgb[40][64][3];
  for (int y = 0; y < 40; y++)
    for (int x = 0; x < 64; x++) {
      unsigned sum[3] = {0, 0, 0};
      for (int dy = 0; dy < S; dy++)
        for (int dx = 0; dx < S; dx++) {
          pixel_t p = DG_ScreenBuffer[(y * S + dy) * DOOMGENERIC_RESX + x * S + dx];
          sum[0] += p >> 16 & 255, sum[1] += p >> 8 & 255, sum[2] += p & 255;
        }
      for (int c = 0; c < 3; c++) rgb[y][x][c] = (sum[c] + S * S / 2) / (S * S);
    }
  fwrite(rgb, sizeof rgb, 1, out);
  if (++frames >= limit) fclose(out), exit(0);
}

int main(int argc, char **argv) {
  doomgeneric_Create(argc, argv);
  for (;;) doomgeneric_Tick();
}
"""


def fetch():
    """doomgeneric's sources and the WAD in WORK."""
    WORK.mkdir(parents=True, exist_ok=True)
    src = WORK / "doomgeneric"
    if not src.exists():
        subprocess.run(["git", "clone", "-q", DOOMGENERIC[0], str(src)], check=True)
    subprocess.run(["git", "-C", str(src), "checkout", "-q", DOOMGENERIC[1]], check=True)
    wad = WORK / "doom1.wad"
    if not wad.exists():
        data = urllib.request.urlopen(WAD[0]).read()
        assert hashlib.sha256(data).hexdigest() == WAD[1], "the WAD is not the shareware v1.8 one"
        wad.write_bytes(data)
    return src / "doomgeneric", wad


def record(src, wad, frames):
    """Doom's first frames as an array (frames, 40, 64, 3) of 0-255."""
    (WORK / "record.c").write_text(BACKEND)
    names = re.search(r"^SRC_DOOM = (.*)$", (src / "Makefile").read_text(), re.M).group(1).split()
    sources = [str(src / n.replace(".o", ".c")) for n in names if n != "doomgeneric_xlib.o"]
    subprocess.run(["cc", "-O2", "-w", "-DNORMALUNIX", "-DLINUX", "-D_DEFAULT_SOURCE", f"-I{src}", "-o",
                    str(WORK / "record"), str(WORK / "record.c"), *sources, "-lm"], check=True)
    out = WORK / "frames.rgb"
    env = dict(os.environ, FRAMES=str(frames), OUT=str(out), HOME=str(WORK))
    # The shareware WAD is v1.8 and so are its demos: Doom must play them as 1.8 did.
    subprocess.run([str(WORK / "record"), "-iwad", str(wad), "-gameversion", "1.8"], cwd=WORK, env=env,
                   check=True, stdout=subprocess.DEVNULL)
    return np.fromfile(out, np.uint8).reshape(-1, 40, 64, 3)


def close(a, b):
    """Whether colours a and b (LED levels, shape (..., 3)) are near enough to keep a for b:
    each part one level apart at most, and exact where either is darker than 2."""
    d = np.abs(a.astype(int) - b)
    return ((d == 0) | ((d <= 1) & (np.minimum(a, b) >= 2))).all(-1)


def palette_of(levels):
    """PALETTE colours, and every pixel as its nearest one. Half are the colours used most; each of the
    rest is the one farthest from those so far, weighed by how much it is used, so that the rare bright
    ones (muzzle flashes, fireballs) keep a colour of their own."""
    flat = levels.reshape(-1, 3).astype(int)
    keys = (flat[:, 0] * (LEVELS + 1) + flat[:, 1]) * (LEVELS + 1) + flat[:, 2]
    used, counts = np.unique(keys, return_counts=True)
    colours = np.stack(np.unravel_index(used, (LEVELS + 1,) * 3), 1)
    palette = list(colours[np.argsort(-counts, kind="stable")[:PALETTE // 2]])
    far = ((colours[:, None, :] - np.array(palette)[None]) ** 2).sum(2).min(1)
    while len(palette) < PALETTE:
        pick = colours[np.argmax(far * np.sqrt(counts))]
        palette.append(pick)
        far = np.minimum(far, ((colours - pick) ** 2).sum(1))
    palette = np.array(palette)
    nearest = ((colours[:, None, :] - palette[None]) ** 2).sum(2).argmin(1).astype(np.uint8)
    return palette, nearest[np.searchsorted(used, keys)].reshape(len(levels), video.N)


if __name__ == "__main__":
    src, wad = fetch()
    rgb = record(src, wad, (12 + SECONDS) * FPS)  # the title shows for less than 12 s
    melt = next(n for n in range(len(rgb)) if (rgb[n] != rgb[0]).any())
    start = melt - LEAD * FPS
    rgb = rgb[start:start + SECONDS * FPS]
    palette, frames = palette_of((rgb.astype(int) * LEVELS + 127) // 255)
    shown = frames.copy()
    for n in range(1, len(frames)):
        shown[n] = np.where(close(palette[shown[n - 1]], palette[frames[n]]), shown[n - 1], frames[n])
    size, _ = video.write_header(ROOT / "src" / "doomdemo_art.h", "doomdemo",
                                 f"Doom's title and DEMO1, {SECONDS} s at {FPS} frames a second, for src/app_doomdemo.h.",
                                 palette.tolist(), shown, KEY, FPS, "host/doomdemo_record.py")
    print(len(shown), "frames from frame", start, "of the attract loop,", size, "bytes")
