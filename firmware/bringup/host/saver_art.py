"""The screen saver's pictures, from art/saver/ to src/saver_art.h:

    python3 host/saver_art.py [PREVIEW.png]

- All-Chat's mark (art/saver/allchat_logo.svg): the chat bubble as rsvg-convert
  draws it, and the infinity traced here along its path, so that each of its
  LEDs knows how far along the path it lies (the app runs All-Chat's
  four-colour snake along it, as the site does).
- The 40C3 logo (art/saver/40C3_Logo_0.svg, CC0, see art/saver/SOURCE.md).
- Every PNG in art/saver/emotes/, in name order: Caesar's Twitch emotes.

Each is fitted to the matrix's 40 LEDs of width. An LED is kept if the
picture covers enough of it; its colour is the picture's, made linear
(gamma) and scaled so that white is WHITE levels, in sixteenths of a level.
Needs Pillow, numpy and rsvg-convert. PREVIEW, if given, shows the pictures
as the LEDs would (the snake as it sets off), to hold against their sources.
"""
import glob
import io
import os
import subprocess
import sys

import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
ART = os.path.join(HERE, "..", "art", "saver")
W = 40                  # the matrix's width
GAMMA, WHITE = 1.6, 12  # as the mascot's art (src/app_mascot.h): picture to LED levels
EMOTE_WHITE = 10        # the emotes fill most of the matrix: a little dimmer
EMOTE_H = 46            # and leave room under them for a line of words
KEEP = 0.3              # the least cover of an LED that is drawn
SNAKE = ["#9146FF", "#FF0000", "#53FC18", "#69C9D0"]  # InfinityLogo.tsx: Twitch, YouTube, Kick, TikTok
FAINT = 16 / 0.07       # the bubble's 7 % white is level 1, the least an LED shows; its other faint whites in step
TRACK = 0.07 + 0.08 * 0.93  # the infinity's track under the snake: 8 % white over the bubble
PIECE = 0.55 / 4        # each colour of the snake: a quarter of 55 % of the path


def level(rgb, cover=1.0, white=WHITE):
    """sRGB of 255 to LED levels in sixteenths: 0 to 255 for 0 to 16."""
    lin = (np.asarray(rgb, float) / 255) ** GAMMA * cover * white * 16
    return np.clip(np.rint(lin), 0, 255).astype(int)


def hexrgb(h):
    return [int(h[i:i + 2], 16) for i in (1, 3, 5)]


def render(svg, width):
    png = subprocess.run(["rsvg-convert", "-w", str(width), svg], check=True, capture_output=True).stdout
    return Image.open(io.BytesIO(png)).convert("RGBA")


def fit(im, width, height=64):
    """Cropped to what is drawn and shrunk into width by height LEDs: colour (of 255) and cover per LED."""
    im = im.crop(im.getbbox())
    a = np.asarray(im, float) / 255
    pre = Image.fromarray(np.uint8(np.dstack([a[..., :3] * a[..., 3:], a[..., 3]]) * 255 + 0.5), "RGBA")
    k = min(width / im.width, height / im.height)
    small = np.asarray(pre.resize((round(im.width * k), round(im.height * k)), Image.BOX), float) / 255
    cover = small[..., 3]
    rgb = np.where(cover[..., None] > 0, small[..., :3] / np.maximum(cover[..., None], 1e-6), 0) * 255
    return rgb, cover


def infinity_path(n=4000):
    """Points along InfinityLogo's path 'M6 10c5 0 7-8 12-8a4 4 0 0 1 0 8c-5 0-7-8-12-8a4 4 0 1 0 0 8'."""
    t = np.linspace(0, 1, n)[:, None]
    def cubic(p0, p1, p2, p3):
        p0, p1, p2, p3 = map(np.array, (p0, p1, p2, p3))
        return (1 - t) ** 3 * p0 + 3 * (1 - t) ** 2 * t * p1 + 3 * (1 - t) * t ** 2 * p2 + t ** 3 * p3
    def arc(cx, a0, a1):
        a = a0 + (a1 - a0) * t[:, 0]
        return np.stack([cx + 4 * np.cos(a), 6 + 4 * np.sin(a)], 1)
    return np.concatenate([cubic((6, 10), (11, 10), (13, 2), (18, 2)), arc(18, -np.pi / 2, np.pi / 2),
                           cubic((18, 10), (13, 10), (11, 2), (6, 2)), arc(6, -np.pi / 2, -3 * np.pi / 2)])


def allchat():
    """The bubble from the SVG; the infinity traced: cover and how far along the path (0 to 254)."""
    big = render(os.path.join(ART, "allchat_logo.svg"), 24 * 40)  # 40 pixels a unit of its 24 by 24 box
    x0, y0, x1, y1 = big.getbbox()
    rgb, cover = fit(big, W)
    scale = W / (x1 - x0)                                          # LEDs a pixel of `big`
    # InfinityLogo.tsx: the infinity's 24 by 14 box fills 0.67 by 0.39 of the bubble's 24, centred and
    # raised by a tenth of its height. Its path in the bubble's units, then in LEDs.
    k = min(0.67 * 24 / 24, 0.39 * 24 / 14)
    path = infinity_path() * k + ((24 - 24 * k) / 2, (24 - 14 * k) / 2 - 0.1 * 0.39 * 24)
    path = ((path * 40 - (x0, y0)) * scale)[::2]
    along = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(path, axis=0).T))])
    along /= along[-1]
    half = 2.5 * k * 40 * scale / 2                                 # half the stroke, in LEDs
    def nearest(pts):  # distance to the path and how far along it, for each point
        d = np.concatenate([((pts[i:i + 256, None, :] - path[None]) ** 2).sum(2) for i in range(0, len(pts), 256)])
        return np.sqrt(d.min(1)), along[d.argmin(1)]
    h, sub = cover.shape[0], 6
    ys, xs = np.mgrid[0:h * sub, 0:W * sub]
    inside = (nearest(np.stack([xs.ravel() + 0.5, ys.ravel() + 0.5], 1) / sub)[0] <= half).reshape(h, sub, W, sub).mean((1, 3))
    ys, xs = np.mgrid[0:h, 0:W]
    dist, t = (a.reshape(h, W) for a in nearest(np.stack([xs.ravel() + 0.5, ys.ravel() + 0.5], 1)))
    leds = []
    for y in range(h):
        for x in range(W):
            if inside[y, x] >= KEEP:
                c = min(255, round(inside[y, x] * 255))           # the snake's colour is laid over this cover
                leds.append((x, y, c, c, c, min(254, int(t[y, x] * 255))))
            elif dist[y, x] > half + 1 and cover[y, x] * rgb[y, x].mean() / 255 >= 0.035:  # the bubble, but not in
                c = min(255, round(cover[y, x] * rgb[y, x].mean() / 255 * FAINT))           # the infinity's shadow
                leds.append((x, y, c, c, c, 255))
    return W, h, leds


def picture(im, height=64, white=WHITE):
    """A logo or an emote: the LEDs it covers enough that are not black (its outlines are)."""
    rgb, cover = fit(im, W, height)
    h, w = cover.shape
    leds = [(x, y, *level(rgb[y, x], cover[y, x], white), 255) for y in range(h) for x in range(w) if cover[y, x] >= KEEP]
    return w, h, [led for led in leds if max(led[2:5]) >= 8]


def table(name, art):
    w, h, leds = art
    body = "\n".join("  " + ",".join(str(int(v)) for led in leds[i:i + 12] for v in led) + "," for i in range(0, len(leds), 12))
    return f"const uint8_t SAVER_{name}_LEDS[] = {{\n{body}\n}};\nconst SaverArt SAVER_{name} = {{{w}, {h}, {len(leds)}, SAVER_{name}_LEDS}};\n"


def preview(arts, path, cell=6):
    pad = 8
    out = Image.new("RGB", (len(arts) * (W * cell + pad) + pad, 64 * cell + 2 * pad), (18, 18, 20))
    d = ImageDraw.Draw(out)
    for n, (_, (w, h, leds)) in enumerate(arts):
        ox = pad + n * (W * cell + pad)
        for y in range(64):
            for x in range(W):
                d.ellipse((ox + x * cell, pad + y * cell, ox + x * cell + cell - 2, pad + y * cell + cell - 2), fill=(26, 26, 28))
        oy = (64 - h) // 2
        for x, y, r, g, b, t in leds:
            if t < 255:  # a snapshot of the snake as the app runs it, its head at the start of the path
                k = int((PIECE - t / 255) % 1 / PIECE)
                r, g, b = level(hexrgb(SNAKE[k]), r / 255) if k < 4 else [round(TRACK * FAINT * r / 255)] * 3
            d.ellipse((ox + x * cell, pad + (oy + y) * cell, ox + x * cell + cell - 2, pad + (oy + y) * cell + cell - 2),
                      fill=tuple(min(255, v * 255 // 256) for v in (r, g, b)))
    out.save(path)


def main(preview_path=None):
    arts = [("ALLCHAT", allchat()), ("LOGO40C3", picture(render(os.path.join(ART, "40C3_Logo_0.svg"), W * 10)))]
    emotes = sorted(glob.glob(os.path.join(ART, "emotes", "*.png")))
    assert emotes, "no emotes: put Caesar's emotes as PNG files in art/saver/emotes/"
    arts += [(f"EMOTE{n}", picture(Image.open(p).convert("RGBA"), EMOTE_H, EMOTE_WHITE)) for n, p in enumerate(emotes)]
    snake = ", ".join("{%d, %d, %d}" % tuple(level(hexrgb(c))) for c in SNAKE)
    track = "{%d, %d, %d}" % ((round(TRACK * FAINT),) * 3)
    green = "{%d, %d, %d}" % tuple(level(hexrgb("#75B54B")))
    out = ("// The screen saver's pictures. Written by host/saver_art.py from art/saver/: do not edit.\n"
           "#pragma once\n#include <stdint.h>\n\n"
           "// A picture as the LEDs it lights: x, y, red, green, blue, along for each. Colours are LED levels\n"
           "// in sixteenths (0 to 255 for 0 to 16); `along` is how far along All-Chat's infinity the LED\n"
           "// lies, 0 to 254, or 255 if it is not on it. On it, the LED is the snake's colour and red, green\n"
           "// and blue say how much of the LED the stroke covers (255: all).\n"
           "struct SaverArt {\n  int w, h, n;\n  const uint8_t *leds;\n};\n\n"
           f"// All-Chat's snake (InfinityLogo.tsx), head first, and the track it runs on; 40C3's key green.\n"
           f"const uint8_t SAVER_SNAKE[4][3] = {{{snake}}};\nconst uint8_t SAVER_TRACK[3] = {track};\n"
           f"const uint8_t SAVER_GREEN[3] = {green};\n\n" +
           "\n".join(table(name, art) for name, art in arts) +
           f"\nconst SaverArt *const SAVER_EMOTES[] = {{{', '.join('&SAVER_EMOTE%d' % n for n in range(len(emotes)))}}};\n"
           f"constexpr int SAVER_EMOTE_COUNT = {len(emotes)};\n")
    path = os.path.join(HERE, "..", "src", "saver_art.h")
    open(path, "w").write(out)
    for name, (w, h, leds) in arts:
        print(f"{name:9} {w} by {h}, {len(leds)} LEDs")
    print(f"{os.path.normpath(path)}: {sum(len(a[2]) for _, a in arts) * 6} bytes of LEDs")
    if preview_path:
        preview(arts, preview_path)


main(*sys.argv[1:])
