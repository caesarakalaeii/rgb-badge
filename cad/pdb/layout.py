"""
PDB board geometry: outline, mounting holes, placement, pours and the
power-stage copper. Coordinates are mm in the PDB's own frame, seen from its
top side (the side facing the wearer), origin at the top-left corner.

The PDB mounts on the matrix back, top side out, so its x axis runs mirrored
to the matrix's: PDB x = MATRIX_X0 - matrix x, PDB y = matrix y - MATRIX_Y0.
"""
import itertools
import math
import pathlib

import pcbnew

W, H, CORNER_R = 65.0, 95.0, 3.0
MATRIX_X0, MATRIX_Y0 = 69.33, 19.0  # matrix coordinates of the PDB's top-left corner
HOLES = [(60.5, 36.0), (63.0, 82.3), (12.0, 91.5)]  # M2, for the back shell

# ref -> (x, y, rotation in degrees, counter-clockwise); every part on the top side
PLACE = {
    # top band: USB-C left, matrix power J2 (mating face on the top edge) centre, matrix data J1 right
    "J3": (6.2, 3.1, 180), "J2": (50.2, 15.45, 180), "J1": (59.13, 12.5, 90),
    # USB-C PD input: ESD and CC Rd under J3, TVS, 5 mOhm sense shunt, AP33772S left of the VBUS switch;
    # Q1 (tab up: VBUS_S) and Q2 (tab down: VIN) face each other source to source
    "U3": (4.0, 10.6, 0), "D2": (9.2, 10.6, 0), "C4": (4.0, 14.0, 0), "R7": (8.0, 15.0, 90),
    "R8": (10.6, 15.0, 90), "D1": (4.5, 20.0, 0), "R9": (12.5, 19.8, 270), "U2": (5.0, 28.0, 0),
    "C5": (9.0, 24.0, 90), "C6": (1.3, 26.5, 90), "C7": (1.3, 29.0, 90), "C8": (5.0, 32.0, 0),
    "R11": (9.0, 27.4, 90), "R10": (9.0, 30.4, 90), "RT1": (8.0, 32.4, 0),
    "Q1": (13.0, 26.5, 90), "Q2": (13.0, 33.7, 270), "D3": (8.0, 35.4, 90),
    "Q3": (4.0, 36.0, 0), "R12": (4.0, 38.7, 0),
    # 5 V buck: output node and current shunt under J2, phase 2 left, phase 1 right, LM5143 between
    "R21": (34.0, 23.2, 90), "C54": (24.5, 21.5, 180), "C55": (56.5, 27.5, 0), "U5": (40.6, 21.5, 180),
    "L3": (22.5, 31.5, 90), "L2": (45.5, 31.5, 90),
    "C48": (30.2, 31.4, 270), "C49": (34.0, 31.4, 270), "C50": (37.8, 31.4, 270),
    "C51": (30.2, 36.4, 270), "C52": (34.0, 36.4, 270), "C53": (37.8, 36.4, 270),
    # high side inside (short gate loop to U10, VIN tab down), low side outside (SW tab up)
    "Q7": (19.5, 41.6, 90), "Q5": (25.5, 41.6, 270), "Q4": (42.5, 41.6, 270), "Q6": (48.5, 41.6, 90),
    # input caps straddle high-side drain (VIN, inside) and low-side source (GND, outside)
    "C39": (22.5, 45.9, 180), "C40": (22.5, 46.9, 180), "C35": (45.5, 45.9, 0), "C36": (45.5, 46.9, 0),
    "C44": (22.5, 49.55, 180), "C45": (22.5, 53.05, 180), "C46": (22.5, 56.55, 180),
    "C41": (45.5, 49.55, 0), "C42": (45.5, 53.05, 0), "C43": (45.5, 56.55, 0),
    "U10": (34.0, 46.5, 0), "C47": (58.5, 50.0, 90),
    # ESP32-S3, antenna at the right edge
    "U1": (48.65, 68.4, 270),
    # bottom: microSD on the bottom edge, expansion header, buttons and Qwiic on the left edge
    "J4": (28.0, 86.07, 0), "J6": (42.11, 90.77, 90), "J5": (3.4, 86.0, 270),
    "SW1": (1.8, 62.0, 270), "SW2": (1.8, 69.0, 270), "SW3": (1.8, 76.0, 270),  # plungers over the edge
    # LM5143 small parts: analog set above the IC, drivers and bootstrap below, DCR sense by the CS pins
    "R23": (29.4, 40.0, 90), "C30": (31.2, 40.2, 90), "C28": (33.1, 40.2, 90), "C29": (35.0, 40.2, 90),
    "R24": (36.7, 40.0, 90), "R25": (38.0, 40.0, 90), "R26": (31.0, 51.6, 0), "C31": (31.0, 52.7, 0),
    "C32": (31.0, 53.8, 0),
    "C25": (33.0, 55.9, 0), "C26": (36.5, 55.9, 0), "C24": (37.5, 51.6, 0), "C27": (37.5, 53.4, 0),
    "D5": (28.0, 51.6, 270), "D4": (40.4, 51.6, 270), "C37": (26.6, 56.8, 90), "C33": (41.4, 56.8, 90),
    "R31": (28.9, 42.4, 90), "R32": (28.9, 44.3, 90), "C38": (28.9, 46.2, 270), "R30": (28.9, 48.1, 90),
    "R28": (39.1, 42.4, 90), "R29": (39.1, 44.3, 90), "C34": (39.1, 46.2, 270), "R27": (39.1, 48.1, 90),
    "C21": (40.6, 24.1, 0), "U6": (52.7, 41.0, 0), "C19": (52.7, 43.0, 0),
    # ESP32 support
    "C1": (56.2, 56.9, 0), "C2": (53.4, 57.2, 0), "R1": (51.3, 57.2, 0), "C3": (49.4, 57.2, 0),
    "R4": (50.0, 80.6, 90), "R5": (51.5, 80.6, 90), "R6": (53.0, 80.6, 90), "R2": (41.5, 80.6, 90),
    "R3": (43.0, 80.6, 90),
    # microSD pull-ups along the socket's contact row
    "R15": (21.6, 75.5, 90), "R16": (23.0, 75.5, 90), "R17": (24.4, 75.5, 90), "R18": (25.8, 75.5, 90),
    "R19": (27.2, 75.5, 90), "C16": (30.0, 75.5, 90), "C17": (31.9, 75.5, 90),
    # 3.3 V buck, bottom left: VBUS comes down the left edge, +3V3 is used mostly down here
    "U4": (12.0, 62.5, 0), "C9": (6.6, 62.5, 90), "C10": (6.6, 66.6, 90), "C11": (12.5, 58.6, 0),
    "C12": (12.5, 66.6, 0), "R13": (16.8, 67.2, 0), "R14": (16.8, 68.4, 0), "L1": (20.5, 62.5, 0),
    "C13": (27.4, 60.2, 0), "C14": (27.4, 62.5, 0), "C15": (27.4, 64.8, 0),
    # sensors
    "U8": (10.5, 73.0, 0), "C18": (13.0, 73.0, 90), "R20": (10.5, 70.3, 0),
    "U9": (18.0, 73.0, 0), "C22": (20.8, 72.6, 90), "C23": (15.3, 72.6, 90), "R22": (18.0, 75.5, 0),
    "U7": (14.0, 81.0, 0), "C20": (14.0, 83.0, 0),
}


def mm(v):
    return pcbnew.FromMM(v)


def vec(x, y):
    return pcbnew.VECTOR2I(mm(x), mm(y))


def edge(board, shape, width=0.1):
    s = pcbnew.PCB_SHAPE(board)
    s.SetShape(shape)
    s.SetLayer(pcbnew.Edge_Cuts)
    s.SetWidth(mm(width))
    board.Add(s)
    return s


def outline(board):
    r = CORNER_R
    for x1, y1, x2, y2 in ((r, 0, W - r, 0), (W, r, W, H - r), (W - r, H, r, H), (0, H - r, 0, r)):
        seg = edge(board, pcbnew.SHAPE_T_SEGMENT)
        seg.SetStart(vec(x1, y1))
        seg.SetEnd(vec(x2, y2))
    d = r * (1 - math.sqrt(0.5))
    for sx, sy, mx, my, ex, ey in ((0, r, d, d, r, 0), (W - r, 0, W - d, d, W, r),
                                   (W, H - r, W - d, H - d, W - r, H), (r, H, d, H - d, 0, H - r)):
        edge(board, pcbnew.SHAPE_T_ARC).SetArcGeometry(vec(sx, sy), vec(mx, my), vec(ex, ey))


def mounting_holes(board):
    for i, (x, y) in enumerate(HOLES, 1):
        fp = pcbnew.FootprintLoad(str(pathlib.Path(__file__).with_name("pdb.pretty")), "MountingHole_2.2mm_M2")
        fp.SetFPIDAsString("pdb:MountingHole_2.2mm_M2")
        fp.SetReference(f"H{i}")
        fp.Reference().SetVisible(False)
        fp.SetAttributes(fp.GetAttributes() | pcbnew.FP_BOARD_ONLY | pcbnew.FP_EXCLUDE_FROM_BOM
                         | pcbnew.FP_EXCLUDE_FROM_POS_FILES)
        fp.SetPosition(vec(x, y))
        board.Add(fp)


def place(board):
    for fp in board.GetFootprints():
        ref = fp.GetReference()
        if ref in PLACE:
            x, y, rot = PLACE[ref]
            fp.SetPosition(vec(x, y))
            fp.SetOrientationDegrees(rot)


# Copper pours: (net, layer, priority, polygon). Power nets pour solid; GND fills everything else.
F, IN1, IN2, B = pcbnew.F_Cu, pcbnew.In1_Cu, pcbnew.In2_Cu, pcbnew.B_Cu
BOARD = [(0, 0), (W, 0), (W, H), (0, H)]
POURS = [
    # USB-C PD: VBUS from R9 to the In2 VBUS pour, R9 -> Q1 drain, the switch's common source, VIN out of Q2
    ("VBUS", F, 5, [(9.8, 17.5), (13.9, 17.5), (13.9, 19.25), (9.8, 19.25)]),
    ("VBUS_S", F, 5, [(10.0, 20.6), (15.6, 20.6), (15.6, 28.2), (10.0, 28.2)]),
    ("VBUS_SRC", F, 5, [(11.9, 29.0), (14.1, 29.0), (14.1, 31.3), (11.9, 31.3)]),
    ("VIN", F, 5, [(10.0, 32.2), (16.4, 32.2), (16.4, 39.4), (10.0, 39.4)]),
    # buck switch nodes: inductor pad + high-side sources + low-side drain tab (gate pins kept out)
    ("BUCK_SW2", F, 5, [(16.8, 33.0), (28.3, 33.0), (28.3, 39.5), (24.3, 39.5), (24.3, 37.8), (22.7, 37.8),
                        (22.7, 43.1), (16.8, 43.1)]),
    ("BUCK_SW1", F, 5, [(39.7, 33.0), (51.3, 33.0), (51.3, 43.1), (46.0, 43.1), (46.0, 39.5), (41.2, 39.5),
                        (41.2, 37.8), (39.7, 37.8)]),
    # hot loops: high-side drain -> input caps -> low-side source
    ("VIN", F, 5, [(22.8, 40.0), (28.4, 40.0), (28.4, 47.5), (25.6, 47.5), (25.6, 58.3), (22.8, 58.3)]),
    ("VIN", F, 5, [(39.6, 40.0), (45.2, 40.0), (45.2, 58.3), (42.4, 58.3), (42.4, 47.5), (39.6, 47.5)]),
    ("GND", F, 5, [(16.6, 43.6), (20.9, 43.6), (20.9, 45.3), (21.8, 45.3), (21.8, 58.3), (16.6, 58.3)]),
    ("GND", F, 5, [(45.8, 43.6), (49.9, 43.6), (49.9, 58.3), (45.8, 58.3)]),
    # 5 V output node and the shunt to J2
    ("V5_BUCK", F, 5, [(16.8, 25.0), (25.8, 25.0), (25.8, 19.6), (29.4, 19.6), (29.4, 25.0), (55.5, 25.0),
                       (55.5, 30.6), (16.8, 30.6)]),
    ("+5V", F, 5, [(14.3, 12.8), (52.4, 12.8), (52.4, 18.9), (37.6, 18.9), (37.6, 21.0), (30.4, 21.0),
                   (30.4, 18.9), (14.3, 18.9)]),
    ("+5V", B, 5, [(12.3, 12.8), (52.4, 12.8), (52.4, 20.5), (12.3, 20.5)]),
    # In2: the power layer
    ("VBUS", IN2, 5, [(0.5, 4.5), (11.8, 4.5), (11.8, 22.0), (0.5, 22.0)]),
    # VIN under both phases, joined along the bottom: the window over U10 is left for routing
    ("VIN", IN2, 5, [(10.0, 32.2), (16.6, 32.2), (16.6, 39.6), (28.6, 39.6), (28.6, 52.0), (39.4, 52.0),
                     (39.4, 39.6), (55.0, 39.6), (55.0, 44.8), (62.5, 44.8), (62.5, 55.2), (55.0, 55.2),
                     (55.0, 58.4), (16.6, 58.4), (16.6, 41.0), (10.0, 41.0)]),
    # V5_BUCK also fills the window under U10: its VOUT/VCCX/FB/current-sense pads drop straight onto it
    ("V5_BUCK", IN2, 5, [(17.0, 24.6), (51.6, 24.6), (51.6, 39.0), (39.2, 39.0), (39.2, 51.4), (28.8, 51.4),
                         (28.8, 39.0), (17.0, 39.0)]),
    ("+5V", IN2, 5, [(12.3, 4.5), (53.5, 4.5), (53.5, 23.0), (12.3, 23.0)]),
    ("GND", IN1, 1, BOARD),
]
# GND everywhere else, added after routing (Freerouting reads every pour as a plane and would route around it)
FILLS = [("GND", IN2, 0, BOARD), ("GND", B, 0, BOARD), ("GND", F, 0, BOARD)]


def pours(board, nets, table):
    for net, layer, priority, pts in table:
        z = pcbnew.ZONE(board)
        z.SetLayer(layer)
        z.SetNet(nets[net])
        z.SetAssignedPriority(priority)
        z.SetLocalClearance(mm(0.25))
        z.SetMinThickness(mm(0.25))
        z.SetPadConnection(pcbnew.ZONE_CONNECTION_FULL)  # reflowed; J2/J6 GND pins want the copper too
        z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_ALWAYS)
        outline = z.Outline()
        outline.NewOutline()
        for x, y in pts:
            outline.Append(mm(x), mm(y))
        board.Add(z)


# Layer changes for the power paths: (net, [(x, y)], via diameter, drill)
VIAS = [
    ("VBUS", [(3.8, 8.2), (8.6, 8.2)], 0.8, 0.4),  # J3 VBUS pads -> In2
    ("VBUS", [(10.4, 17.9), (10.4, 18.8), (11.1, 18.35)], 0.6, 0.3),  # In2 -> R9
    ("VIN", [(x, y) for x in (10.8, 12.0, 13.2, 14.4, 15.6) for y in (37.9, 38.8)], 0.6, 0.3),  # Q2 -> In2
    ("VIN", [(25.2, y) for y in (48.0, 51.3, 54.8, 58.0)] + [(28.0, 45.6), (28.0, 46.8)], 0.6, 0.3),
    ("VIN", [(42.8, y) for y in (48.0, 51.3, 54.8, 58.0)] + [(40.0, 45.6), (40.0, 46.8)], 0.6, 0.3),
    ("GND", [(x, y) for x in (17.2, 18.4, 19.6) for y in (46.0, 48.0, 50.0, 52.0, 54.0, 56.0, 58.0)], 0.6, 0.3),
    ("GND", [(x, y) for x in (47.2, 48.4, 49.6) for y in (46.0, 48.0, 50.0, 52.0, 54.0, 56.0, 58.0)], 0.6, 0.3),
    ("V5_BUCK", [(29.0, 25.5), (29.0, 26.5), (29.0, 27.5),
                 (38.9, 25.5), (38.9, 26.5), (38.9, 27.5)], 0.6, 0.3),
    # ports: let the router reach the switch nodes and VBUS_S from the other layers
    ("BUCK_SW2", [(28.0, 37.6)], 0.6, 0.3), ("BUCK_SW1", [(40.0, 37.6)], 0.6, 0.3),
    ("VBUS_S", [(10.4, 22.5)], 0.6, 0.3),
    ("+5V", [(x, y) for x in (16.5, 20.5, 24.4, 28.4, 32.3, 36.3, 44.2, 48.1) for y in (13.4, 18.3)], 0.6, 0.3),
]
# (net, width, [(x, y), ...]) on F.Cu
TRACKS = [
    ("VBUS", 0.6, [(3.8, 7.0), (3.8, 8.2)]),
    ("VBUS", 0.6, [(8.6, 7.0), (8.6, 8.2)]),
    # INA226 sense lines from the shunt's pad corners (U5 rotated 180: Vin+ 22.5, Vin- 22.0, Vbus 21.5 on x 38.5)
    ("V5_BUCK", 0.25, [(38.5, 22.5), (37.9, 22.5), (37.9, 25.3)]),
    ("+5V", 0.25, [(38.5, 22.0), (37.8, 22.0), (37.8, 21.5), (38.5, 21.5)]),
    ("+5V", 0.25, [(37.8, 21.5), (37.2, 21.5), (37.2, 20.7)]),
]


def stitch(board, nets):
    for net, pts, dia, drill in VIAS:
        for x, y in pts:
            v = pcbnew.PCB_VIA(board)
            v.SetPosition(vec(x, y))
            v.SetWidth(mm(dia))
            v.SetDrill(mm(drill))
            v.SetNet(nets[net])
            board.Add(v)
    for net, width, pts in TRACKS:
        for a, b in itertools.pairwise(pts):
            t = pcbnew.PCB_TRACK(board)
            t.SetStart(vec(*a))
            t.SetEnd(vec(*b))
            t.SetWidth(mm(width))
            t.SetLayer(F)
            t.SetNet(nets[net])
            board.Add(t)


def apply(board, nets):
    outline(board)
    mounting_holes(board)
    place(board)
    pours(board, nets, POURS)
    stitch(board, nets)
