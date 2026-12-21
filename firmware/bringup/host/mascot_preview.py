"""Frames from host/mascot_preview.cpp as one picture: mascot_preview.py OUT.png [COLUMNS] < frames

Each frame is drawn as the matrix would show it, LED by LED; the levels
0 to 16 are stretched to the screen's full range.
"""
import sys
from PIL import Image, ImageDraw

W, H = 40, 64
CELL = int(sys.argv[3]) if len(sys.argv) > 3 else 6
data = sys.stdin.buffer.read()
frames = [data[i:i + W * H * 3] for i in range(0, len(data), W * H * 3)]
columns = int(sys.argv[2]) if len(sys.argv) > 2 else len(frames)
rows = -(-len(frames) // columns)
out = Image.new("RGB", (columns * (W * CELL + 12) + 12, rows * (H * CELL + 12) + 12), (18, 18, 20))
d = ImageDraw.Draw(out)
for n, f in enumerate(frames):
    ox, oy = 12 + n % columns * (W * CELL + 12), 12 + n // columns * (H * CELL + 12)
    for y in range(H):
        for x in range(W):
            c = tuple(min(255, v * 255 // 16) for v in f[(y * W + x) * 3:(y * W + x) * 3 + 3])
            d.ellipse((ox + x * CELL, oy + y * CELL, ox + x * CELL + CELL - 2, oy + y * CELL + CELL - 2), fill=c if any(c) else (26, 26, 28))
out.save(sys.argv[1])
print(len(frames), "frames")
