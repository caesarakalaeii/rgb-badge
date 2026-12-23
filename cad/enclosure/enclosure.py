#!/usr/bin/env python3
"""Enclosure for the badge: matrix board, PDB and one MacBook blower fan.

Writes enclosure.step next to this file, for Onshape: the back shell, the front
ring, the fan cover, three button pins and a USB cable gland to print, plus the
matrix board (with
its polymer caps), the PDB and the fan as reference parts. The fan is fan.step,
the right-hand fan as drawn in Onshape. The laptop's left-hand fan is its mirror
image; enclosure_left_fan.step is the same badge around that one, with its own
back shell and fan cover. build123d 0.15 has no OCP module any more. Run:

    uv run --python 3.13 --with 'build123d<0.15' python cad/enclosure/enclosure.py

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

from build123d import (Align, Box, Compound, Cone, Cylinder, Plane, Polygon, Pos, Rectangle, RectangleRounded,
                       Rot, Solid, export_step, export_stl, extrude, import_step, offset,
                       section)
from OCP.BRepBuilderAPI import BRepBuilderAPI_Transform

BOARD = (1.3, -19.7, 72.36, 130.4)  # matrix outline x0, y0, x1, y1 (cad/led_bage.kicad_pcb)
BOARD_R = 5.0
# Polymer caps C650-C659, the same five spots on the front and the back
CAPS = [(9.4, 122.54), (22.8, 122.46), (36.85, 122.34), (51.6, 122.46), (64.4, 122.54)]
CAP_R, CAP_H = 3.15, 5.8
EYELETS = [(7.8, -13.2), (65.86, -13.2)]  # the matrix's 5 mm lanyard eyelets (H1, H2), 11 mm pads
EYELET_DISC = 6.0  # radius of the front ring's disc over each
CLEAR = 0.3  # around the board in its pocket, and around the fan
# Screws: M2 throughout, the size of the PDB's holes (2.2 mm). Each cuts its own
# thread into a pilot hole in a boss; the part it holds has a clearance hole.
# Both are a little large: the prints over-extrude by 20 % (ADR 0007).
PILOT = 0.9  # radius, 1.8 mm
CLEARANCE = 1.25  # radius, 2.5 mm
BOSS = 3.0  # radius of the plastic round a pilot hole
FAN_ROOM_X = CLEAR + 0.5  # beside the fan, left and right: the first print held it too tight across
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
SCREWS = [(MID_X + dx, y) for dx in (-34.5, 34.5)
          for y in (BOARD[1] - TOP_ROOM / 2, BOARD[3] + BOTTOM_ROOM / 2)]
PDB_OUTLINE = *pdb(65, 0), *pdb(0, 95)
PDB_HOLES = [pdb(60.5, 36), pdb(63, 82.3), pdb(12, 91.5)]  # H1 above the fan, H2 and H3 over it
INDUCTORS = [pdb(22.5, 31.5), pdb(45.5, 31.5)]  # L2, L3, 11.9 x 11 x 10 mm
J6 = *pdb(61.66, 86.45), *pdb(40.34, 92.54)  # 2x8 pin header, 8.5 mm tall
J6_PINS = *pdb(59.89 + 0.85, 88.23 - 0.85), *pdb(42.11 - 0.85, 90.77 + 0.85)
USB = pdb(6.2, 3.1)  # J3, plug comes in from the top
# The opening in the top wall passes the plug's 12.5 x 8 mm overmould. Once the
# plug is in, a gland closes it round the cable.
USB_HOLE = USB[0] - 6.25, Z_PDB_TOP - 1.6 - 4, USB[0] + 6.25, Z_PDB_TOP - 1.6 + 4  # x0, z0, x1, z1
CABLE_DS = (4.0, 4.5, 5.0)  # cable diameters a gland is printed for; the check uses the middle one
BUTTONS = [pdb(1.8, y) for y in (62, 69, 76)]  # SW1-SW3, stems point to +x
# Their stems (Alps SKRTLAE010, from the footprint's fab outline) are 2 mm wide and reach
# 2.04 mm past the switch's centre, 0.24 mm beyond the PDB's edge. No drawing gives their
# height; 1.8 mm, centred on the wall's holes, is assumed.
SW_TIP = BUTTONS[0][0] + 2.04
BUTTON_Z = Z_PDB_TOP - 0.9
BUTTON_GAP = 0.2  # pin to stem at rest: the knob to turn if a press does nothing, or a pin rattles
PROUD = 1.0  # how far the pins stand out of the wall
assert PROUD > BUTTON_GAP + 0.4, "a pin goes flush before the stem reaches its stop (travel 0.2 +0.2/-0.1 mm)"
SD_X = pdb(28, 0)[0]  # J4, card comes in from the bottom; no hole outside, the badge comes apart for it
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
# The left-hand fan, mirrored across the badge's middle. FAN is centred there, so
# it is both fans' bounding box, and everything placed by it fits either fan.
MIRROR = Plane.YZ.offset(MID_X)
LEFT_FAN = FAN_SOLID.mirror(MIRROR)


def on_fan(lx, ly):
    """A point given in fan.step's coordinates, in board coordinates."""
    return FAN_SHIFT[0] - lx, -(FAN_SHIFT[1] + ly)


OPENING = FAN[0] - FAN_ROOM_X, FAN[1] - CLEAR, FAN[2] + FAN_ROOM_X, FAN[3] + CLEAR  # in the back wall: the fan goes in from the back
# The cover's screws sit far enough from the opening for a boss round each pilot
# hole. Across, the cover is 1 mm narrower each side than the front ring's
# opening, so it prints inside a ring (plate.py); that leaves it 0.1 mm short of
# the back opening's edges, where only fresh air comes in.
COVER_SCREW_IN = 2.4  # from the opening's edge
COVER_PLATE = (BOARD[0] + LIP + 1, OPENING[1] - COVER_SCREW_IN - 2.5,
               BOARD[2] - LIP - 1, OPENING[3] + COVER_SCREW_IN + 2.5)
COVER_SCREWS = [(MID_X + dx, y) for dx in (-20, 20)
                for y in (OPENING[1] - COVER_SCREW_IN, OPENING[3] + COVER_SCREW_IN)]


def back_shell(fan=FAN_SOLID):
    shell = block(*OUTER, Z_OUTSIDE, 0, r=7)
    shell -= block(*INNER, Z_INSIDE, Z_BACK, r=5)
    shell -= block(*POCKET, Z_BACK, 0, r=BOARD_R + CLEAR)

    # Ledges the board rests on: both sides and the top corners; the wedge below
    # holds the bottom edge. The side ones are 45° underneath, so they print
    # without supports. J2's cable passes over the middle of the top edge. The top
    # ones reach 2 mm under the front wall beyond the board's edge: touching it
    # along a line only, they came out as loose pieces.
    x0, y0, x1, y1 = BOARD
    w = 1.2 + CLEAR
    wall, tip = POCKET[0], POCKET[0] + w  # anticlockwise, or it extrudes the other way
    side = Polygon((wall, Z_BACK), (wall, Z_BACK - 0.6 - w), (tip, Z_BACK - 0.6), (tip, Z_BACK), align=None)
    ledge = extrude(Plane.XZ.offset(y0 + 5) * side, y1 - y0 - 10)
    shell += ledge + ledge.mirror(MIRROR)
    for ledge in [(x0 + 5, POCKET[1] - 2, x0 + 13, POCKET[1] + w), (x1 - 13, POCKET[1] - 2, x1 - 5, POCKET[1] + w)]:
        shell += block(*ledge, Z_BACK - 1.4, Z_BACK)

    # Below the board's bottom edge a solid wedge, its underside at 45°, holds the
    # edge, turns the air from the channel back to the vents and prints without
    # supports. The shelf there used to stand in the air, and pulling out its
    # supports broke the vents' bars.
    wy, wz = POCKET[3] - w, Z_BACK - 1.4  # the wedge's inner, lower corner
    side = Polygon((-wy, Z_BACK), (-INNER[3], Z_BACK), (-INNER[3], wz - (INNER[3] - wy)), (-wy, wz), align=None)
    wedge = extrude(Plane.YZ.offset(INNER[0]) * side, INNER[2] - INNER[0])
    shell += wedge & block(*INNER, Z_INSIDE, Z_BACK, r=5)
    # And beside the board's rounded bottom corners, solid down to the back wall,
    # where the front wall would hang in the air
    r = BOARD_R + CLEAR
    corner = block(POCKET[0], POCKET[3] - r, POCKET[0] + r, POCKET[3], Z_INSIDE, Z_BACK)
    shell += (corner + corner.mirror(MIRROR)) - block(*POCKET, Z_INSIDE, Z_BACK, r=r)

    # Fan pocket: walls above and below the intake space, and a plate at the
    # fan's depth with its outline cut out, so the outlet air can't come back
    # round the fan's edges. The opening in the back wall lets the fan in.
    shell += block(INNER[0], OPENING[1] - CAVITY_WALL, INNER[2], OPENING[1], Z_INSIDE, Z_FAN_BACK)
    shell += block(INNER[0], FAN[1], INNER[2], OPENING[3], Z_FAN_BACK, Z_FAN_FRONT)
    shell += block(INNER[0], OPENING[3], INNER[2], OPENING[3] + CAVITY_WALL, Z_INSIDE, Z_FAN_FRONT)
    # The outline is cut out of the finished walls: fused in as a plate with the
    # cut already made, its curved edges broke the union and wiped out the shell.
    # Widened across by cutting it twice, moved left and right: fine while the
    # outline is wider than that move at every height.
    outline = offset(section(fan, section_by=Plane.XY.offset(Z_FAN_FRONT - 1)), CLEAR)
    for dx in (CLEAR - FAN_ROOM_X, FAN_ROOM_X - CLEAR):
        shell -= Pos(dx, 0, Z_FAN_BACK - (Z_FAN_FRONT - 1)) * extrude(outline, FAN_THICK)
    for x, y in COVER_SCREWS:  # bosses for the cover's screws, cut back by the opening
        shell += rod(x, y, BOSS, Z_INSIDE, Z_FAN_BACK)
    shell -= block(*OPENING, Z_OUTSIDE, Z_FAN_BACK)
    for x, y in COVER_SCREWS:
        shell -= rod(x, y, PILOT, Z_OUTSIDE, Z_FAN_BACK)

    # Air in: both side walls, level with the space behind the fan. Pointed tops,
    # so no supports stand on the bed beside the shell; 2 mm bars between them
    # keep the open area within a tenth of the square slots' every 7 mm.
    zb, zt = Z_OUTSIDE + 0.3, Z_FAN_BACK - 0.3
    for y in range(int(OPENING[1]) + 3, int(OPENING[3]) - 4, 6):
        slot = Polygon((-y - 4, zb), (-y, zb), (-y, zt - 2), (-y - 2, zt), (-y - 4, zt - 2), align=None)  # anticlockwise
        for x0, x1 in ((OUTER[0], OPENING[0]), (OPENING[2], OUTER[2])):
            shell -= extrude(Plane.YZ.offset(x0) * slot, x1 - x0)

    # Rails beside the PDB close the channel's sides. Without them the air would
    # leave the channel through the gaps along the PDB's edges and skip the matrix.
    # They are 45° underneath, so they print without supports, except over the
    # button pins.
    for rx0, rx1 in ((INNER[0], PDB_OUTLINE[0] - CLEAR), (PDB_OUTLINE[2] + CLEAR, INNER[2])):
        shell += block(rx0, PDB_OUTLINE[1], rx1, PDB_OUTLINE[3], Z_PDB, Z_PDB_TOP)
    tip = PDB_OUTLINE[0] - CLEAR  # anticlockwise, as the ledges
    side = Polygon((INNER[0], Z_PDB_TOP), (INNER[0], Z_PDB_TOP - (tip - INNER[0])), (tip, Z_PDB_TOP), align=None)
    under = extrude(Plane.XZ.offset(PDB_OUTLINE[1]) * side, PDB_OUTLINE[3] - PDB_OUTLINE[1])
    pins = block(INNER[2] - 4, BUTTONS[0][1] - 4, INNER[2], BUTTONS[-1][1] + 4, Z_INSIDE, Z_PDB_TOP)
    shell += under + (under.mirror(MIRROR) - pins)

    # Wall below the PDB: keeps the air going up behind the PDB apart from the
    # air leaving the channel; the notch is room for the microSD card
    shell += block(INNER[0], BAFFLE[0], INNER[2], BAFFLE[1], Z_FAN_FRONT, Z_PDB)
    shell -= block(SD_X - 6.5, BAFFLE[0], SD_X + 6.5, BAFFLE[1], *SD_Z)

    # PDB mounting, M2 screws from the channel side. Each post is joined to the
    # nearest wall by a web as wide as the post. H1 stands on the back wall, on a
    # flared foot, its web to the left wall. H2 and H3 sit over the fan, so they
    # hang from the left wall and the wall below the PDB, and the fan rests
    # against them: print with supports.
    (h1x, h1y), (h2x, h2y), (h3x, h3y) = PDB_HOLES
    shell += rod(h1x, h1y, BOSS, Z_INSIDE, Z_PDB_TOP) + block(INNER[0], h1y - BOSS, h1x, h1y + BOSS, Z_INSIDE, Z_PDB_TOP)
    shell += Pos(h1x, -h1y, Z_INSIDE) * Cone(BOSS + 2.5, BOSS, 2.5, align=(Align.CENTER, Align.CENTER, Align.MIN))
    shell += rod(h2x, h2y, BOSS, Z_FAN_FRONT, Z_PDB_TOP) + block(INNER[0], h2y - BOSS, h2x, h2y + BOSS, Z_FAN_FRONT, Z_PDB_TOP)
    shell += rod(h3x, h3y, BOSS, Z_FAN_FRONT, Z_PDB_TOP) + block(h3x - BOSS, h3y, h3x + BOSS, BAFFLE[0], Z_FAN_FRONT, Z_PDB_TOP)
    for x, y in PDB_HOLES:
        shell -= rod(x, y, PILOT, Z_PDB_TOP - 6, Z_PDB_TOP)

    # Columns for the ring's screws, in the walls so they print without support
    for x, y in SCREWS:
        shell += rod(x, y, 2.8, Z_INSIDE, Z_BACK)
        shell -= rod(x, y, PILOT, Z_BACK - 8, 0)

    # Rounded corner between the back wall and the top wall, where the air turns
    # into the channel
    r = 10.0
    corner = block(INNER[0], INNER[1], INNER[2], INNER[1] + r, Z_INSIDE, Z_INSIDE + r)
    corner -= Pos(MID_X, -(INNER[1] + r), Z_INSIDE + r) * Rot(0, 90, 0) * Cylinder(r, INNER[2] - INNER[0])
    shell += corner

    # Air out: eight vents in the bottom wall, under the wedge, with pointed tops
    # so they print without supports
    top = wz - (INNER[3] - wy)  # the wedge's underside at the wall
    for i in range(8):
        x = MID_X + (i - 3.5) * 8
        vent = Polygon((x - 2.5, Z_INSIDE + 1), (x + 2.5, Z_INSIDE + 1), (x + 2.5, top - 2.5), (x, top), (x - 2.5, top - 2.5),
                       align=None)
        shell -= extrude(Plane.XZ.offset(INNER[3] - 0.5) * vent, WALL + 1.5)

    x0, z0, x1, z1 = USB_HOLE
    shell -= block(x0, TOP_WALL[0], x1, TOP_WALL[1], z0, z1)

    # Buttons: holes in the right wall in front of the plungers, teardrops pointing
    # up (a square on the circle, corner up), so they print without supports
    r = 1.6
    hole = Rot(0, 90, 0) * Cylinder(r, WALL + 2, align=(Align.CENTER, Align.CENTER, Align.MIN))
    hole += Pos(WALL / 2 + 1, 0, r / 2 ** 0.5) * Rot(45, 0, 0) * Box(WALL + 2, r, r)
    for _, y in BUTTONS:
        shell -= Pos(INNER[2] - 1, -y, BUTTON_Z) * hole

    # Lanyard ear on the back face, so it prints on the bed
    ear = block(MID_X - 9, OUTER[1] - 10, MID_X + 9, OUTER[1] + 1, Z_OUTSIDE, Z_OUTSIDE + 4, r=3)
    ear -= rod(MID_X, OUTER[1] - 5.5, 2.5, Z_OUTSIDE, Z_OUTSIDE + 4)
    return shell + ear


def fan_cover(left=False):
    """Plate over the back opening with a grille in front of the inlet, and posts
    that hold the fan against the PDB's standoffs and the walls in front of it.
    The plate and its screws are symmetric, so the left fan's is the mirror image."""
    cover = block(*COVER_PLATE, Z_OUTSIDE - COVER, Z_OUTSIDE, r=2)
    (ix, iy), r = on_fan(*FAN_INLET[:2]), FAN_INLET[2]
    inlet = rod(ix, iy, r, Z_OUTSIDE - COVER, Z_OUTSIDE)
    for y in range(int(iy - r) + 1, int(iy + r), 4):
        cover -= inlet & block(ix - r, y, ix + r, y + 2, Z_OUTSIDE - COVER, Z_OUTSIDE)
    for x, y in (on_fan(*post) for post in FAN_POSTS):
        assert (rod(x, y, 2, Z_FAN_BACK, Z_FAN_BACK + 0.2) & FAN_SOLID).volume > 0, f"post at {x:.1f}, {y:.1f} misses the fan"
        cover += rod(x, y, 2, Z_OUTSIDE, Z_FAN_BACK)
    for x, y in COVER_SCREWS:
        cover -= rod(x, y, CLEARANCE, Z_OUTSIDE - COVER, Z_OUTSIDE)
    return cover.mirror(MIRROR) if left else cover


def button_pins():
    """Loose plungers in the right wall's holes, one per switch, put in from inside
    before the PDB. A flange inside keeps each one in, the switch's stem keeps it
    from falling inwards. Their tops are flat, to clear the rail and to print on."""
    x0, x1, top = SW_TIP + BUTTON_GAP, OUTER[2] + PROUD, Z_PDB_TOP - 0.2
    pins = []
    for _, y in BUTTONS:
        pin = Pos(x0, -y, BUTTON_Z) * Rot(0, 90, 0) * Cylinder(1.3, x1 - x0, align=(Align.CENTER, Align.CENTER, Align.MIN))
        pin += block(INNER[2] - 1.2, y - 2.5, INNER[2], y + 2.5, BUTTON_Z - 2.5, top)
        pins.append(pin & block(x0, y - 3, x1, y + 3, BUTTON_Z - 3, top))
    return Compound(pins)


def front_ring():
    """A plain frame over the board's edge; the front caps stay on show. Over each
    of the matrix's lanyard eyelets a disc reaches in from the frame, covering its
    pad and vias, with a plug in its hole, so the channel's air stays in."""
    ring = block(*OUTER, 0, RING, r=7) - block(*grow(BOARD, -LIP), 0, RING, r=BOARD_R - LIP)
    for x, y in EYELETS:
        ring += rod(x, y, EYELET_DISC, 0, RING) + rod(x, y, 2.35, Z_BACK + 0.2, 0)
    for x, y in SCREWS:
        ring -= rod(x, y, CLEARANCE, 0, RING)
    return ring


def usb_gland(cable_d):
    """Closes the USB-C opening round the cable once the plug is in: a block that
    fills the opening, a flange outside, and a slot from the middle to the back
    edge that the cable slides into. The opening's wall closes the slot."""
    x0, z0, x1, z1 = USB_HOLE
    ux, uz, fit = (x0 + x1) / 2, (z0 + z1) / 2, 0.15
    gland = block(x0 + fit, TOP_WALL[0], x1 - fit, TOP_WALL[1], z0 + fit, z1 - fit)
    gland += block(x0 - 1.5, TOP_WALL[0] - 1.2, x1 + 1.5, TOP_WALL[0], z0 - 1.5, z1 + 1.5)
    r = cable_d / 2 + 0.1
    along_y = Rot(90, 0, 0) * Cylinder(r, 10, align=(Align.CENTER, Align.CENTER, Align.CENTER))
    gland -= Pos(ux, -(TOP_WALL[0] + TOP_WALL[1]) / 2, uz) * along_y
    gland -= block(ux - r, TOP_WALL[0] - 2, ux + r, TOP_WALL[1] + 1, z0 - 2, uz)
    return gland


def reference_parts(fan=FAN_SOLID):
    board = block(*BOARD, Z_BACK, 0, r=BOARD_R)
    for x, y in CAPS:
        board += rod(x, y, CAP_R, 0, CAP_H) + rod(x, y, CAP_R, Z_BACK, Z_BACK - CAP_H)
    for x, y in EYELETS:
        board -= rod(x, y, 2.5, Z_BACK, 0)
    pdb_board = block(*PDB_OUTLINE, Z_PDB, Z_PDB_TOP, r=3)
    for x, y in INDUCTORS:
        pdb_board += block(x - 6, y - 5.5, x + 6, y + 5.5, Z_PDB_TOP, Z_PDB_TOP - 10)
    pdb_board += block(*J6, Z_PDB_TOP, Z_PDB_TOP - 8.5)
    pdb_board += block(*J6_PINS, Z_PDB, Z_PDB + 1.8)  # pin tails and solder
    for x, y in BUTTONS:  # the switches' stems
        pdb_board += block(x + 1.21, y - 1, SW_TIP, y + 1, Z_PDB_TOP, Z_PDB_TOP - 1.8)
    return {"matrix board": board, "PDB": pdb_board, "fan": fan}


def check_and_write(name, fan, left, shared):
    """Checks one version of the enclosure, around one fan, and writes it: the
    STEP with every part, and STL files of the parts only it has."""
    own = {"back shell": back_shell(fan), "fan cover": fan_cover(left)}
    parts = {**own, **shared, **reference_parts(fan)}
    # Each printed part is one piece. A failed union leaves loose pieces and
    # makes the overlap check below pass on almost nothing.
    for part, pieces in (("back shell", 1), ("front ring", 1), ("fan cover", 1), ("button pins", len(BUTTONS)),
                         ("usb gland", 1)):
        assert len(parts[part].solids()) == pieces, f"{name}: {part} is in {len(parts[part].solids())} pieces"
    # Nothing stands out of the shell's outline, the ear included
    bb = parts["back shell"].bounding_box()
    assert (bb.min.X > OUTER[0] - 1e-3 and bb.max.X < OUTER[2] + 1e-3 and bb.min.Y > -OUTER[3] - 1e-3
            and bb.max.Y < -(OUTER[1] - 10) + 1e-3 and bb.min.Z > Z_OUTSIDE - 1e-3 and bb.max.Z < 1e-3), \
        f"{name}: the back shell stands out of its outline: {bb}"
    # Parts may touch but must not overlap
    names = list(parts)
    for i, a in enumerate(names):
        for b in names[i + 1:]:
            overlap = (parts[a] & parts[b]).volume
            assert overlap < 1e-3, f"{name}: {a} and {b} overlap by {overlap:.2f} mm³"
    # The printed fan pocket was too tight across: the fan has room to move sideways
    for dx in (-FAN_ROOM_X + 0.05, FAN_ROOM_X - 0.05):
        assert (Pos(dx, 0, 0) * fan & parts["back shell"]).volume < 1e-3, f"{name}: fan moved {dx} mm hits the shell"
    # Each pin, pushed in a little past the gap, meets its switch's stem
    for pin in parts["button pins"].solids():
        assert (Pos(-BUTTON_GAP - 0.1, 0, 0) * pin & parts["PDB"]).volume > 0, "a pin misses its switch"
    for label, part in parts.items():
        part.label = label
    out = Path(__file__).with_name(name + ".step")
    export_step(Compound(children=list(parts.values())), out)
    write_stl(own, "" if name == "enclosure" else name.removeprefix("enclosure"))
    print(f"wrote {out}")


def write_stl(parts, suffix=""):
    """The printed parts as STL, turned to print and standing on Z = 0: the shell
    and the cover with their back faces down, the ring with its front face down,
    the pins on their flat tops, the glands on their flanges."""
    turns = {"back shell": Rot(), "front ring": Rot(0, 180, 0), "fan cover": Rot(), "button pins": Rot(180, 0, 0),
             "usb gland": Rot(-90, 0, 0)}
    for name, part in parts.items():
        part = next(turn for kind, turn in turns.items() if name.startswith(kind)) * part
        part = Pos(0, 0, -part.bounding_box().min.Z) * part
        export_stl(part, Path(__file__).with_name(name.replace(" ", "_") + suffix + ".stl"), tolerance=0.01)


if __name__ == "__main__":
    shared = {"front ring": front_ring(), "button pins": button_pins(), "usb gland": usb_gland(CABLE_DS[1])}
    write_stl({"front ring": shared["front ring"], "button pins": shared["button pins"]})
    write_stl({f"usb gland {d}": usb_gland(d) for d in CABLE_DS})
    check_and_write("enclosure", FAN_SOLID, False, shared)
    check_and_write("enclosure_left_fan", LEFT_FAN, True, shared)
    depth = RING - (Z_OUTSIDE - COVER)
    print(f"{OUTER[2] - OUTER[0]:.1f} x {OUTER[3] - OUTER[1]:.1f} mm without the ear, "
          f"{depth:.1f} mm deep, the front caps {CAP_H - RING:.1f} mm proud of the ring")
