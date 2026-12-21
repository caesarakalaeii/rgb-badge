#!/usr/bin/env python3
"""Enclosure for the badge: matrix board, PDB and one MacBook blower fan.

Writes enclosure.step next to this file, for Onshape: the back shell, the front
ring and the fan cover to print, plus the matrix board (with its polymer caps),
the PDB and the fan as reference parts. The fan is fan.step, the right-hand
fan as drawn in Onshape. Run:

    uv run --python 3.13 --with build123d python cad/enclosure/enclosure.py

Positions use the matrix board's KiCad coordinates (x right, y down, seen from
the front). The model turns y into -Y so the badge stands upright. Z = 0 is the
LED side of the matrix board, negative towards the wearer.

Stack, front to back: front ring (the front caps stay on show), matrix board,
4 mm air channel, PDB with its parts facing back, the fan (behind the PDB's
lower half, inlet facing back), a 5 mm intake space, the fan cover.

Air path, a U: the fan draws fresh air through slots in both side walls and
the fan cover's grille and blows it out of its top edge, up through the space
behind the PDB, past its parts. A rounded corner turns it at the top into the
channel, which is closed by the matrix board in front, the PDB behind and rails
along the PDB's edges. The air runs down the back of the whole matrix board and
leaves through the bottom wall. A wall below the PDB keeps the two legs apart.
"""

from pathlib import Path

from build123d import (Align, Compound, Cylinder, Plane, Pos, Rectangle, RectangleRounded, Rot,
                       Solid, export_step, export_stl, extrude, import_step, offset, section)
from OCP.BRepBuilderAPI import BRepBuilderAPI_Transform

BOARD = (1.3, -19.7, 72.36, 130.4)  # matrix outline x0, y0, x1, y1 (cad/led_bage.kicad_pcb)
BOARD_R = 5.0
# Polymer caps C650-C659, the same five spots on the front and the back
CAPS = [(9.4, 122.54), (22.8, 122.46), (36.85, 122.34), (51.6, 122.46), (64.4, 122.54)]
CAP_R, CAP_H = 3.15, 5.8
CLEAR = 0.3  # around the board in its pocket, and around the fan
WALL = 2.0
TOP_ROOM = 10.0  # above the board: J2's cable turns round, the USB-C cable leaves
BOTTOM_ROOM = 6.0  # below the board: ring screws, room for the air to turn
RING = 1.2  # front ring thickness
LIP = 1.5  # how far the ring reaches over the board's edge
# fan.step: 5 mm thick, 7 mm along its outlet edge (+y), inlet on the +z face.
# Its inlet (x, y, radius) and the flat spots the cover's posts press on, in its
# own coordinates.
FAN_STEP = Path(__file__).with_name("fan.step")
FAN_THICK = 5.0
FAN_INLET = (-8.886, 0.637, 16.75)
FAN_POSTS = [(-27, 8), (22, 8), (15, -20), (-24, -18)]
PLENUM = 5.0  # intake space behind the fan
COVER = 1.6  # fan cover thickness

# Depth of each surface
Z_BACK = -1.6  # back of the matrix board
Z_PDB = Z_BACK - 0.9 - 4.0  # 0603 caps, then a 4 mm channel; the PDB's pin tails reach 1.8 mm into it
Z_PDB_TOP = Z_PDB - 1.6
Z_FAN_FRONT = Z_PDB_TOP - 8.5 - 0.5  # J6, the PDB's 8.5 mm pin header, is the tallest part under the fan
Z_FAN_BACK = Z_FAN_FRONT - FAN_THICK
Z_OUTSIDE = Z_FAN_BACK - PLENUM  # the shell's back face, where the fan cover sits
Z_INSIDE = Z_OUTSIDE + 1.6
assert Z_INSIDE <= Z_PDB_TOP - 10.0 - 0.5, "no room for the 10 mm buck inductors"


def grow(box, d):
    x0, y0, x1, y1 = box
    return x0 - d, y0 - d, x1 + d, y1 + d


def block(x0, y0, x1, y1, z0, z1, r=0.0):
    """A box between two corners in board coordinates and two depths, corners rounded to r."""
    shape = RectangleRounded(x1 - x0, y1 - y0, r) if r else Rectangle(x1 - x0, y1 - y0)
    face = Pos((x0 + x1) / 2, -(y0 + y1) / 2) * shape
    return Pos(0, 0, min(z0, z1)) * extrude(face, abs(z1 - z0))


def rod(x, y, r, z0, z1):
    """A cylinder along Z at board position (x, y)."""
    base = Pos(x, -y, min(z0, z1))
    return base * Cylinder(r, abs(z1 - z0), align=(Align.CENTER, Align.CENTER, Align.MIN))


def baked(shape, loc):
    """shape moved by loc, with the move written into its geometry. Left as a
    location on the part, Onshape put the fan back where fan.step drew it."""
    return Solid(BRepBuilderAPI_Transform(shape.wrapped, loc.wrapped.Transformation(), True).Shape())


def pdb(px, py):
    """PDB coordinates to board coordinates: the PDB's top-left corner sits at
    (69.33, 19.0), mirrored in x (docs/pdb-spec.md)."""
    return 69.33 - px, 19.0 + py


POCKET = grow(BOARD, CLEAR)
INNER = POCKET[0], BOARD[1] - TOP_ROOM, POCKET[2], BOARD[3] + BOTTOM_ROOM
OUTER = grow(INNER, WALL)
MID_X = (BOARD[0] + BOARD[2]) / 2
TOP_WALL = OUTER[1], INNER[1]
SCREWS = [(MID_X + dx, y) for dx in (-35.07, 35.07)
          for y in (BOARD[1] - TOP_ROOM / 2, BOARD[3] + BOTTOM_ROOM / 2)]
PDB_OUTLINE = *pdb(65, 0), *pdb(0, 95)
PDB_HOLES = [pdb(60.5, 36), pdb(63, 82.3), pdb(12, 91.5)]  # H1 above the fan, H2 and H3 over it
INDUCTORS = [pdb(22.5, 31.5), pdb(45.5, 31.5)]  # L2, L3, 11.9 x 11 x 10 mm
J6 = *pdb(61.66, 86.45), *pdb(40.34, 92.54)  # 2x8 pin header, 8.5 mm tall
J6_PINS = *pdb(59.89 + 0.85, 88.23 - 0.85), *pdb(42.11 - 0.85, 90.77 + 0.85)
USB = pdb(6.2, 3.1)  # J3, plug comes in from the top
BUTTONS = [pdb(1.8, y) for y in (62, 69, 76)]  # SW1-SW3, plungers point to +x
QWIIC = pdb(3.4, 86)  # J5, plug comes in from +x
SD_X = pdb(28, 0)[0]  # J4, card comes in from the bottom
SD_Z = Z_PDB_TOP - 0.2, Z_PDB_TOP - 2.7
BAFFLE = PDB_OUTLINE[3] + 0.2, PDB_OUTLINE[3] + 1.8  # y span of the wall below the PDB

# The fan is turned over about Y so its inlet faces back, outlet edge up,
# centred across the badge, its outlet edge below H1's standoff and the wall
# that closes the intake space at the top.
CAVITY_WALL = 3.0
FAN_TOP = PDB_HOLES[0][1] + 2.5 + CAVITY_WALL + 1.0
_turned = baked(import_step(FAN_STEP).solids()[0], Rot(0, 180, 0))
_bb = _turned.bounding_box()
FAN_SHIFT = MID_X - _bb.center().X, -FAN_TOP - _bb.max.Y
FAN_SOLID = baked(_turned, Pos(*FAN_SHIFT, Z_FAN_FRONT))
_bb = FAN_SOLID.bounding_box()
FAN = _bb.min.X, -_bb.max.Y, _bb.max.X, -_bb.min.Y  # its outline's bounding box


def on_fan(lx, ly):
    """A point given in fan.step's coordinates, in board coordinates."""
    return FAN_SHIFT[0] - lx, -(FAN_SHIFT[1] + ly)


OPENING = grow(FAN, CLEAR)  # in the back wall: the fan goes in from the back
COVER_PLATE = OPENING[0] - 1, OPENING[1] - CAVITY_WALL, OPENING[2] + 1, OPENING[3] + CAVITY_WALL
COVER_SCREWS = [(MID_X + dx, y) for dx in (-20, 20)
                for y in (OPENING[1] - CAVITY_WALL / 2, OPENING[3] + CAVITY_WALL / 2)]


def back_shell():
    shell = block(*OUTER, Z_OUTSIDE, 0, r=7)
    shell -= block(*INNER, Z_INSIDE, Z_BACK, r=5)
    shell -= block(*POCKET, Z_BACK, 0, r=BOARD_R + CLEAR)

    # Ledges the board rests on: both sides, the bottom, and the top corners.
    # J2's cable passes over the middle of the top edge. The bottom and top
    # ones reach 2 mm under the front wall beyond the board's edge: touching it
    # along a line only, they came out as loose pieces.
    x0, y0, x1, y1 = BOARD
    w = 1.2 + CLEAR
    for ledge in [(POCKET[0], y0 + 5, POCKET[0] + w, y1 - 5), (POCKET[2] - w, y0 + 5, POCKET[2], y1 - 5),
                  (x0 + 5, POCKET[3] - w, x1 - 5, POCKET[3] + 2),
                  (x0 + 5, POCKET[1] - 2, x0 + 13, POCKET[1] + w), (x1 - 13, POCKET[1] - 2, x1 - 5, POCKET[1] + w)]:
        shell += block(*ledge, Z_BACK - 1.4, Z_BACK)

    # Fan pocket: walls above and below the intake space, and a plate at the
    # fan's depth with its outline cut out, so the outlet air can't come back
    # round the fan's edges. The opening in the back wall lets the fan in.
    shell += block(INNER[0], OPENING[1] - CAVITY_WALL, INNER[2], OPENING[1], Z_INSIDE, Z_FAN_BACK)
    shell += block(INNER[0], FAN[1], INNER[2], OPENING[3], Z_FAN_BACK, Z_FAN_FRONT)
    shell += block(INNER[0], OPENING[3], INNER[2], OPENING[3] + CAVITY_WALL, Z_INSIDE, Z_FAN_FRONT)
    # The outline is cut out of the finished walls: fused in as a plate with the
    # cut already made, its curved edges broke the union and wiped out the shell.
    outline = offset(section(FAN_SOLID, section_by=Plane.XY.offset(Z_FAN_FRONT - 1)), CLEAR)
    shell -= Pos(0, 0, Z_FAN_BACK - (Z_FAN_FRONT - 1)) * extrude(outline, FAN_THICK)
    shell -= block(*OPENING, Z_OUTSIDE, Z_FAN_BACK)
    for x, y in COVER_SCREWS:
        shell -= rod(x, y, 0.85, Z_OUTSIDE, Z_OUTSIDE + 5)

    # Air in: both side walls, level with the space behind the fan
    for y in range(int(OPENING[1]) + 3, int(OPENING[3]) - 4, 7):
        shell -= block(OUTER[0], y, OPENING[0], y + 4, Z_FAN_BACK - 0.3, Z_OUTSIDE + 0.3)
        shell -= block(OPENING[2], y, OUTER[2], y + 4, Z_FAN_BACK - 0.3, Z_OUTSIDE + 0.3)

    # Rails beside the PDB close the channel's sides. Without them the air would
    # leave the channel through the gaps along the PDB's edges and skip the matrix.
    for rx0, rx1 in ((INNER[0], PDB_OUTLINE[0] - CLEAR), (PDB_OUTLINE[2] + CLEAR, INNER[2])):
        shell += block(rx0, PDB_OUTLINE[1], rx1, PDB_OUTLINE[3], Z_PDB, Z_PDB_TOP)

    # Wall below the PDB: keeps the air going up behind the PDB apart from the
    # air leaving the channel, guides the microSD card
    shell += block(INNER[0], BAFFLE[0], INNER[2], BAFFLE[1], Z_FAN_FRONT, Z_PDB)
    shell -= block(SD_X - 6.5, BAFFLE[0], SD_X + 6.5, BAFFLE[1], *SD_Z)

    # PDB mounting, M2 self-tapping from the channel side. H1 stands on the back
    # wall. H2 and H3 sit over the fan, so they hang from the left wall and the
    # wall below the PDB, and the fan rests against them: print with supports.
    (h1x, h1y), (h2x, h2y), (h3x, h3y) = PDB_HOLES
    shell += rod(h1x, h1y, 2.5, Z_INSIDE, Z_PDB_TOP)
    shell += rod(h2x, h2y, 2.5, Z_FAN_FRONT, Z_PDB_TOP) + block(INNER[0], h2y - 1, h2x, h2y + 1, Z_FAN_FRONT, Z_PDB_TOP)
    shell += rod(h3x, h3y, 2.5, Z_FAN_FRONT, Z_PDB_TOP) + block(h3x - 1, h3y, h3x + 1, BAFFLE[0], Z_FAN_FRONT, Z_PDB_TOP)
    for x, y in PDB_HOLES:
        shell -= rod(x, y, 0.85, Z_PDB_TOP - 6, Z_PDB_TOP)

    # Columns for the ring's M2 screws, in the walls so they print without support
    for x, y in SCREWS:
        shell += rod(x, y, 2.3, Z_INSIDE, Z_BACK)
        shell -= rod(x, y, 0.85, Z_BACK - 8, 0)

    # Rounded corner between the back wall and the top wall, where the air turns
    # into the channel
    r = 10.0
    corner = block(INNER[0], INNER[1], INNER[2], INNER[1] + r, Z_INSIDE, Z_INSIDE + r)
    corner -= Pos(MID_X, -(INNER[1] + r), Z_INSIDE + r) * Rot(0, 90, 0) * Cylinder(r, INNER[2] - INNER[0])
    shell += corner

    # Air out: the bottom wall, at the end of the channel. The slots leave the
    # microSD card's path alone.
    for x in (6, 14, 22, 50, 58):
        shell -= block(x, INNER[3] - 1, x + 5, OUTER[3] + 1, Z_BACK - 1.4, Z_FAN_FRONT)

    # USB-C plug from the top, 12.5 x 8 mm for the overmould
    ux, _ = USB
    uz = Z_PDB_TOP - 1.6
    shell -= block(ux - 6.25, TOP_WALL[0], ux + 6.25, TOP_WALL[1], uz - 4, uz + 4)

    # Buttons: holes in the right wall in front of the plungers
    for _, y in BUTTONS:
        hole = Rot(0, 90, 0) * Cylinder(1.6, WALL + 2, align=(Align.CENTER, Align.CENTER, Align.MIN))
        shell -= Pos(INNER[2] - 1, -y, Z_PDB_TOP - 0.9) * hole

    _, qy = QWIIC
    shell -= block(INNER[2] - 1, qy - 4, OUTER[2] + 1, qy + 4, Z_PDB_TOP + 1, Z_PDB_TOP - 4)

    shell -= block(SD_X - 7, INNER[3] - 1, SD_X + 7, OUTER[3] + 1, *SD_Z)

    # Lanyard ear on the back face, so it prints on the bed
    ear = block(MID_X - 9, OUTER[1] - 10, MID_X + 9, OUTER[1] + 1, Z_OUTSIDE, Z_OUTSIDE + 4, r=3)
    ear -= rod(MID_X, OUTER[1] - 5.5, 2.5, Z_OUTSIDE, Z_OUTSIDE + 4)
    return shell + ear


def fan_cover():
    """Plate over the back opening with a grille in front of the inlet, and posts
    that hold the fan against the PDB's standoffs and the walls in front of it."""
    cover = block(*COVER_PLATE, Z_OUTSIDE - COVER, Z_OUTSIDE, r=2)
    (ix, iy), r = on_fan(*FAN_INLET[:2]), FAN_INLET[2]
    inlet = rod(ix, iy, r, Z_OUTSIDE - COVER, Z_OUTSIDE)
    for y in range(int(iy - r) + 1, int(iy + r), 4):
        cover -= inlet & block(ix - r, y, ix + r, y + 2, Z_OUTSIDE - COVER, Z_OUTSIDE)
    for x, y in (on_fan(*post) for post in FAN_POSTS):
        assert (rod(x, y, 2, Z_FAN_BACK, Z_FAN_BACK + 0.2) & FAN_SOLID).volume > 0, f"post at {x:.1f}, {y:.1f} misses the fan"
        cover += rod(x, y, 2, Z_OUTSIDE, Z_FAN_BACK)
    for x, y in COVER_SCREWS:
        cover -= rod(x, y, 1.2, Z_OUTSIDE - COVER, Z_OUTSIDE)
    return cover


def front_ring():
    """A plain frame over the board's edge; the front caps stay on show."""
    ring = block(*OUTER, 0, RING, r=7) - block(*grow(BOARD, -LIP), 0, RING, r=BOARD_R - LIP)
    for x, y in SCREWS:
        ring -= rod(x, y, 1.2, 0, RING)
    return ring


def reference_parts():
    board = block(*BOARD, Z_BACK, 0, r=BOARD_R)
    for x, y in CAPS:
        board += rod(x, y, CAP_R, 0, CAP_H) + rod(x, y, CAP_R, Z_BACK, Z_BACK - CAP_H)
    pdb_board = block(*PDB_OUTLINE, Z_PDB, Z_PDB_TOP, r=3)
    for x, y in INDUCTORS:
        pdb_board += block(x - 6, y - 5.5, x + 6, y + 5.5, Z_PDB_TOP, Z_PDB_TOP - 10)
    pdb_board += block(*J6, Z_PDB_TOP, Z_PDB_TOP - 8.5)
    pdb_board += block(*J6_PINS, Z_PDB, Z_PDB + 1.8)  # pin tails and solder
    return {"matrix board": board, "PDB": pdb_board, "fan": FAN_SOLID}


if __name__ == "__main__":
    parts = {"back shell": back_shell(), "front ring": front_ring(), "fan cover": fan_cover(),
             **reference_parts()}
    # Each printed part is one piece. A failed union leaves loose pieces and
    # makes the overlap check below pass on almost nothing.
    for name in ("back shell", "front ring", "fan cover"):
        assert len(parts[name].solids()) == 1, f"{name} is in {len(parts[name].solids())} pieces"
    # Parts may touch but must not overlap
    names = list(parts)
    for i, a in enumerate(names):
        for b in names[i + 1:]:
            overlap = (parts[a] & parts[b]).volume
            assert overlap < 1e-3, f"{a} and {b} overlap by {overlap:.2f} mm³"
    for name, part in parts.items():
        part.label = name
    out = Path(__file__).with_suffix(".step")
    export_step(Compound(children=list(parts.values())), out)
    # The printed parts as STL, turned to print and standing on Z = 0: the shell
    # and the cover with their back faces down, the ring with its front face down.
    for name, turn in (("back shell", Rot()), ("front ring", Rot(0, 180, 0)), ("fan cover", Rot())):
        part = turn * parts[name]
        part = Pos(0, 0, -part.bounding_box().min.Z) * part
        export_stl(part, out.with_name(name.replace(" ", "_") + ".stl"), tolerance=0.01)
    depth = RING - (Z_OUTSIDE - COVER)
    print(f"wrote {out}: {OUTER[2] - OUTER[0]:.1f} x {OUTER[3] - OUTER[1]:.1f} mm without the ear, "
          f"{depth:.1f} mm deep, the front caps {CAP_H - RING:.1f} mm proud of the ring")
