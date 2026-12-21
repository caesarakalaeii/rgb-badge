#!/usr/bin/env python3
"""Check the firmware's ledIndex() against where the LEDs sit on the matrix PCB.

Run: python3 test_animations/matrix_test/test_mapping.py  (needs g++)
"""

import re
import subprocess
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
PCB = HERE.parents[1] / "cad" / "led_bage.kicad_pcb"
DUMP = """
#include <cstdio>
#include "mapping.h"
int main() {
  for (int y = 0; y < HEIGHT; y++)
    for (int x = 0; x < WIDTH; x++) printf("%d\\n", ledIndex(x, y));
}
"""


def firmware_indices():
    """ledIndex(x, y) for every pixel, row by row from the top left."""
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "dump"
        compile_cmd = ["g++", "-std=c++17", "-I", HERE / "src", "-x", "c++", "-", "-o", exe]
        subprocess.run(compile_cmd, input=DUMP, text=True, check=True)
        out = subprocess.run([exe], capture_output=True, text=True, check=True).stdout
    return [int(n) for n in out.split()]


def pcb_indices():
    """Chain * 320 + place in the chain for every LED, in the same order.

    The LEDs are on the front and the board file is drawn from the front, so
    sorting by (y, x) walks the display as the viewer sees it.
    """
    leds = {}
    for footprint in PCB.read_text().split("\n\t(footprint ")[1:]:
        ref = re.search(r'\(property "Reference" "D([A-H])(\d+)"', footprint)
        if ref:
            x, y = map(float, re.search(r"\(at ([-\d.]+) ([-\d.]+)", footprint).groups())
            leds[round(y, 2), round(x, 2)] = (ord(ref[1]) - ord("A")) * 320 + int(ref[2]) - 1
    return [leds[key] for key in sorted(leds)]


if __name__ == "__main__":
    pcb, firmware = pcb_indices(), firmware_indices()
    assert len(pcb) == 2560, len(pcb)
    wrong = [(i % 40, i // 40) for i in range(2560) if firmware[i] != pcb[i]]
    assert not wrong, f"{len(wrong)} pixels differ, first (x, y): {wrong[:5]}"
    print("ok: ledIndex() matches all 2560 LED positions on the PCB")
