"""The mascot's artwork, from the character sheet to src/mascot_art.h:

    python3 mascot_art.py SHEET.png [PREVIEW.png]

SHEET is the character sheet (CAESAR_DESIGN_SHEET1.png, 3583 by 2520, by
Spookzy Sketches; not in this repository). The head is traced from its "!!"
portrait at three texels per LED: every pixel of the sheet is put into one
of a few flat colours, and a texel takes the colour most of its patch has.
Eyes, brows and mouth are then painted over, because the firmware draws
moving ones (src/mascot.h). The body is drawn by hand below, one texel per
LED. PREVIEW, if given, shows the head large with a texel grid, for placing
the face in mascot.h.
"""
import sys
from collections import Counter
from PIL import Image, ImageDraw

# letter: name in the firmware, colours it has on the sheet, colour to show (of 255)
COLOURS = {
    ".": ("NONE", [(28, 31, 33), (26, 28, 30), (11, 11, 12), (33, 32, 33), (27, 21, 19), (48, 52, 38), (18, 19, 21)], (0, 0, 0)),
    "H": ("HAIR", [(122, 90, 60), (130, 96, 65), (114, 78, 55), (120, 84, 57), (143, 105, 70)], (165, 95, 40)),
    "h": ("HAIR_LIT", [(176, 132, 88), (196, 161, 115), (165, 122, 80)], (225, 150, 75)),
    "B": ("DARK", [(96, 70, 50), (105, 76, 56), (63, 49, 38), (67, 54, 42), (75, 54, 40)], (95, 48, 20)),
    "S": ("SKIN", [(249, 204, 179), (246, 203, 182), (240, 216, 199), (248, 218, 196), (252, 203, 169), (251, 222, 198)], (255, 180, 135)),
    "s": ("SHADE", [(172, 136, 123), (190, 144, 122), (223, 187, 150), (236, 160, 150), (228, 170, 150)], (225, 125, 95)),
    "W": ("WHITE", [(255, 255, 255), (205, 208, 245), (225, 228, 250)], (255, 255, 255)),
    "E": ("IRIS", [(196, 90, 32), (170, 70, 25), (215, 110, 45), (150, 60, 25), (125, 48, 22), (105, 40, 20)], (255, 105, 15)),
    "M": ("MOUTH", [(95, 30, 42), (120, 45, 50), (70, 25, 35)], (120, 20, 30)),
    "m": ("LIP", [(225, 115, 105), (210, 100, 95)], (235, 100, 90)),
    "C": ("SHIRT", [(247, 237, 222), (244, 230, 216), (248, 232, 213), (219, 198, 191), (219, 196, 189), (232, 215, 205)], (240, 230, 185)),
    "c": ("STRIPE", [], (185, 175, 135)),
    "g": ("FRAME", [(112, 117, 105), (88, 92, 84), (135, 140, 128), (143, 115, 92), (132, 116, 87)], (70, 90, 65)),
    "G": ("LENS", [(170, 195, 62), (150, 175, 50), (205, 222, 110), (125, 150, 45)], (170, 255, 40)),
    "!": ("MARK", [(255, 168, 45), (245, 150, 30)], (255, 150, 0)),
    "P": ("PUPIL", [], (70, 22, 5)),
    "D": ("DROP", [], (120, 190, 255)),
    "Z": ("ZED", [], (140, 150, 255)),
    "K": ("BLACK", [], (0, 0, 0)),               # an outline: black that covers what is behind it
}
FLAT = [(letter, rgb) for letter, (_, rgbs, _) in COLOURS.items() for rgb in rgbs]
HEAD_BOX, HEAD_W = (2232, 112, 2652, 642), 72   # 17.5 sheet pixels are one LED

# The body, one texel per LED: neck, collar, shirt with pinstripes, the suspender as a dark gap.
TORSO = [
    "........sSSSSSSSSs..............",
    "........sSSSSSSSSs..............",
    "........sSSSSSSSSs..............",
    ".......CSSSSSSSSSSC.............",
    ".....CCCCSSSSSSSSCCCC...........",
    "....CCcCCCSSSSSSCCCcCC..........",
    "...CCCcCCCCSSSSCCCCcCCCC........",
    ".CCcCCcCCcCCSSSCCcCCcCC.C.......",
    "CCCcCCcCCcCCCSSCCcCCcCCc.CCC....",
    "CCCcCCcCCcCCCCScCcCCcCCcC.CCC...",
    "CCCcCCcCCcCCcCCcCcCCcCCcC.CcCC..",
    "CCCcCCcCCcCCcCCcCcCCcCCcCC.cCCC.",
] + ["CCCcCCcCCcCCcCCcCcCCcCCcCC.cCCcC"] * 10


def letter(rgb):
    return min(FLAT, key=lambda f: sum((a - b) ** 2 for a, b in zip(rgb, f[1])))[0]


def trace(sheet, box, width):
    im = sheet.crop(box)
    height = round(im.height * width / im.width)
    cls = [[letter(im.getpixel((x, y))) for x in range(im.width)] for y in range(im.height)]
    rows = []
    for ty in range(height):
        row = ""
        for tx in range(width):
            x0, x1 = tx * im.width // width, (tx + 1) * im.width // width
            y0, y1 = ty * im.height // height, (ty + 1) * im.height // height
            count = Counter(cls[y][x] for y in range(y0, y1) for x in range(x0, x1))
            dark = count.pop(".", 0)  # thin outlines must not win over the colour they surround
            row += "." if not count or dark > 0.6 * (dark + sum(count.values())) else count.most_common(1)[0][0]
        rows.append(row)
    return rows


def head(sheet):
    g = [list(r) for r in trace(sheet, HEAD_BOX, HEAD_W)]
    h = len(g)

    def fill(x0, y0, x1, y1, to, only=None):  # inclusive box; only what is drawn, never the background
        for y in range(y0, min(y1, h - 1) + 1):
            for x in range(x0, x1 + 1):
                if g[y][x] != "." and (only is None or g[y][x] in only):
                    g[y][x] = to(x, y) if callable(to) else to

    beard = lambda x, y: "H" if y < 75 else "B"
    fill(0, 0, 71, 20, "H", "MEm")              # stray dark red in the hair
    fill(24, 34, 43, 57, "S")                   # left eye, its brow and shade
    fill(51, 36, 67, 58, "S", "WEMmHhBgCs")     # right eye and brow
    fill(44, 34, 52, 62, "S", "WgCMEm")         # nose highlight
    fill(33, 63, 58, 82, beard)                 # the open mouth
    fill(0, 0, 71, h - 1, "S", "WgC")           # leftovers of white
    fill(24, 31, 41, 34, "S", "HB")             # what is left of the brows
    fill(53, 34, 63, 36, "S", "HB")
    fill(15, 37, 24, 44, "S", "s")              # shade under the left brow
    fill(45, 47, 50, 53, "S", "Bs")             # specks at the nose
    fill(29, 64, 34, 77, beard, "Ss")           # what is left of the lips
    fill(14, 62, 19, 80, "B", "Ss")             # the jaw's edge under the ear
    fill(0, 78, 71, h - 1, ".", "Ssm")          # the neck below the jaw: it belongs to the body
    for x, y in [(51, y) for y in range(45, 57)] + [(52, y) for y in range(50, 57)] + [(x, y) for x in range(49, 55) for y in (57, 58)]:
        g[y][x] = "s"                           # the nose, turned to the right
    return ["".join(r) for r in g]


def preview(rows, path, cell=7):
    w, h = len(rows[0]), len(rows)
    im = Image.new("RGB", (w * cell + 40, h * cell + 30), (40, 40, 44))
    d = ImageDraw.Draw(im)
    for y, row in enumerate(rows):
        for x, ch in enumerate(row):
            if ch != ".":
                d.rectangle((40 + x * cell, 30 + y * cell, 40 + x * cell + cell - 1, 30 + y * cell + cell - 1), fill=COLOURS[ch][2])
    for x in range(0, w, 6):
        d.line((40 + x * cell, 30, 40 + x * cell, 30 + h * cell), fill=(70, 70, 80))
        d.text((41 + x * cell, 14), str(x), fill=(200, 200, 200))
    for y in range(0, h, 6):
        d.line((40, 30 + y * cell, 40 + w * cell, 30 + y * cell), fill=(70, 70, 80))
        d.text((6, 25 + y * cell), str(y), fill=(200, 200, 200))
    im.save(path)


def table(name, rows):
    index = {letter: n for n, letter in enumerate(COLOURS)}
    body = "\n".join("  " + ",".join(str(index[ch]) for ch in row) + "," for row in rows)
    return f"const int MASCOT_{name}_W = {len(rows[0])}, MASCOT_{name}_H = {len(rows)};\nconst uint8_t MASCOT_{name}[] = {{\n{body}\n}};\n"


def main(sheet_path, preview_path=None):
    rows = head(Image.open(sheet_path).convert("RGB"))
    assert all(len(r) == 32 for r in TORSO)
    if preview_path:
        preview(rows, preview_path)
    names = ", ".join("MC_" + name for name, _, _ in COLOURS.values())
    palette = ", ".join("{%d, %d, %d}" % rgb for _, _, rgb in COLOURS.values())
    out = ("// The mascot's artwork. Written by host/mascot_art.py from the character sheet: do not edit.\n"
           "#pragma once\n#include <stdint.h>\n\n"
           f"enum : uint8_t {{ {names}, MC_COUNT }};\n"
           f"// Red, green, blue of 255, as drawn; mascot.h dims them for the LEDs.\nconst uint8_t MASCOT_PALETTE[MC_COUNT][3] = {{{palette}}};\n\n"
           "// The head without eyes, brows and mouth, three texels per LED.\n" + table("HEAD", rows) +
           "\n// Neck, collar and shirt, one texel per LED.\n" + table("TORSO", TORSO))
    path = __file__.rsplit("/", 2)[0] + "/src/mascot_art.h"
    open(path, "w").write(out)
    print(f"{path}: head {len(rows[0])} by {len(rows)} texels, torso {len(TORSO[0])} by {len(TORSO)}")


main(*sys.argv[1:])
