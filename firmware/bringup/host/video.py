"""The coder for src/video.h: frames of palette colours to the codes the badge
plays, and the header that holds them. host/badapple_art.py and
host/doomdemo_record.py use it; run alone, it checks itself:

    python3 video.py
"""
import numpy as np

W, H = 64, 40
N = W * H


def code_frame(prev, cur):
    """The codes for frame cur (N colours below 128) after frame prev (None for a keyframe)."""
    out = bytearray()
    i, last = 0, -1
    while i < N:
        same = 0
        if prev is not None:
            while i + same < N and same < 64 and cur[i + same] == prev[i + same]:
                same += 1
        if same >= 2 or (same == 1 and cur[i] != last):
            out.append(0x80 | same - 1)
            i += same
        elif cur[i] == last:
            run = 0
            while i + run < N and run < 64 and cur[i + run] == last:
                run += 1
            out.append(0xC0 | run - 1)
            i += run
        else:
            out.append(cur[i])
            last = cur[i]
            i += 1
    return out


def code(frames, key):
    """(data, keys) for frames, an array of shape (count, N): every key-th frame a keyframe."""
    data, keys, prev = bytearray(), [], None
    for n, frame in enumerate(frames):
        cur = bytes(frame)
        assert len(cur) == N and max(cur) < 128
        if n % key == 0:
            keys.append(len(data))
            prev = None
        data += code_frame(prev, cur)
        prev = cur
    return bytes(data), keys


def decode(data, count):
    """The frames back from data, as src/video.h decodes them."""
    pix, frames, s = bytearray(N), [], 0
    for _ in range(count):
        i = last = 0
        while i < N:
            c = data[s]
            s += 1
            n = min((c & 63) + 1, N - i)
            if c < 0x80:
                pix[i], last, i = c, c, i + 1
            elif c < 0xC0:
                i += n
            else:
                pix[i:i + n] = bytes([last]) * n
                i += n
        frames.append(bytes(pix))
    return frames


def c_string(data, width=96):
    """data as lines of C string literals, with the shortest octal escapes that stay unambiguous
    (a line ends its escapes: C joins the literals after reading them)."""
    lines, line = [], []
    for i, b in enumerate(data):
        nxt = data[i + 1] if i + 1 < len(data) else 0
        if 32 <= b < 127 and chr(b) not in '"\\?':
            line.append(chr(b))
        elif 48 <= nxt <= 55:  # an octal digit follows: all three digits
            line.append("\\%03o" % b)
        else:
            line.append("\\%o" % b)
        if len(line) >= width:
            lines.append('"' + "".join(line) + '"')
            line = []
    if line:
        lines.append('"' + "".join(line) + '"')
    return "\n".join(lines)


def write_header(path, name, about, palette, frames, key, fps, by):
    """src/<name>_art.h: the palette (LED levels), the frames coded, and NAME_VIDEO for src/video.h."""
    data, keys = code(frames, key)
    up = name.upper()
    rows = ", ".join("{%d, %d, %d}" % tuple(c) for c in palette)
    key_lines = ",\n  ".join(", ".join(str(k) for k in keys[i:i + 16]) for i in range(0, len(keys), 16))
    with open(path, "w") as f:
        f.write(f"// {about} Written by {by}: do not edit.\n#pragma once\n#include \"video.h\"\n\n")
        f.write(f"const uint8_t {up}_PALETTE[{len(palette)}][3] = {{{rows}}};\n")
        f.write(f"const uint32_t {up}_KEYS[] = {{\n  {key_lines}}};\n")
        f.write(f"// {len(frames)} frames, {len(data)} bytes.\nconst uint8_t {up}_DATA[] =\n{c_string(data)};\n")
        f.write(f"const Video {up}_VIDEO = {{{up}_PALETTE, {up}_DATA, {up}_KEYS, {len(palette)}, {len(frames)}, {key}, {fps}}};\n")
    return len(data), keys


if __name__ == "__main__":
    # Random blobs that move and flicker: the codes decode to the frames, keyframes stand alone.
    rng = np.random.default_rng(1)
    frames = np.zeros((40, N), np.uint8)
    for n in range(1, 40):
        frames[n] = frames[n - 1]
        a = rng.integers(0, N - 300)
        frames[n, a:a + rng.integers(1, 300)] = rng.integers(0, 128)
        frames[n, rng.integers(0, N, 20)] = rng.integers(0, 128, 20)
    data, keys = code(frames, 7)
    assert decode(data, 40) == [bytes(f) for f in frames]
    assert decode(data[keys[3]:], 1)[0] == bytes(frames[21])
    text = c_string(bytes(range(256)) + b"\x01\x31?\x7f")
    assert b"".join(eval("b" + line) for line in text.split("\n")) == bytes(range(256)) + b"\x01\x31?\x7f"
    print("video.py ok:", len(data), "bytes for", frames.nbytes)
