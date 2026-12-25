"""Both badges' printed parts on one 300 x 300 mm plate of the Anet E12. Orca's
own arrange needs two plates; this hand layout is a pinwheel of the two shells
and two rings, at least 17 mm from the bed's edges, with a fan cover, a set of
button pins and one gland of each size inside each ring. Run after
enclosure.py, which writes the STLs. Writes one_plate.3mf, one object per part,
for OrcaSlicer with --arrange 0. With the argument "small", only the rings and
what lies in them, in the middle of the bed: small_parts.3mf."""

import sys
import zipfile
from itertools import combinations
from pathlib import Path

import numpy as np
from stl import mesh

import enclosure as e

HERE = Path(__file__).parent
BED = 300.0
GAP = 2.5  # between any two parts
NEST_GAP = 0.9  # from a part inside a ring to the ring (the fan cover has 1 mm)
BRIM = 7.0  # Orca's auto brim round each shell
PURGE = (4.6, 20, 5.8, 200)  # x0, y0, x1, y1 of the start G-code's purge line
# How far the room inside a front ring lies in from its left, bottom, right and
# top edge, as it lies on the bed: the lip over the board, and at the top the
# discs over the eyelets
OPENING = (e.OUTER[2] - (e.BOARD[2] - e.LIP), e.OUTER[3] - (e.BOARD[3] - e.LIP), e.BOARD[0] + e.LIP - e.OUTER[0],
           max(y for _, y in e.EYELETS) + e.EYELET_DISC - e.OUTER[1])


def ring_contents(ring, cover):
    """A fan cover, a set of pins and the three glands inside the ring at index
    ring; their corners are given from the lower left corner of its room."""
    glands = [(f"usb_gland_{d}", False, (3 + 19 * i, 79), ring) for i, d in enumerate(e.CABLE_DS)]
    return [(cover, False, (1, 2.5), ring), ("button_pins", False, (3, 93), ring)] + glands


# file, turned 90 degrees, (x, y) of the turned part's lower left corner on the
# bed, or in a ring's room, and the index of that ring
LAYOUT = [("back_shell", True, (17, 22), None), ("back_shell_left_fan", True, (102.2, 201.6), None),
          ("front_ring", False, (206.6, 22), None), ("front_ring", False, (17, 107.2), None)]
LAYOUT += ring_contents(3, "fan_cover") + ring_contents(2, "fan_cover_left_fan")
OUTPUT = "one_plate.3mf"
if "small" in sys.argv[1:]:
    ring_w, ring_h = e.OUTER[2] - e.OUTER[0], e.OUTER[3] - e.OUTER[1]
    LAYOUT = [("front_ring", False, (BED / 2 + dx, (BED - ring_h) / 2), None) for dx in (-ring_w - 1.5, 1.5)]
    LAYOUT += ring_contents(0, "fan_cover") + ring_contents(1, "fan_cover_left_fan")
    OUTPUT = "small_parts.3mf"

CONTENT_TYPES = ('<?xml version="1.0" encoding="UTF-8"?><Types xmlns="http://schemas.openxmlformats.org/package/2006/'
                 'content-types"><Default Extension="rels" ContentType="application/vnd.openxmlformats-package.'
                 'relationships+xml"/><Default Extension="model" ContentType="application/vnd.ms-package.'
                 '3dmanufacturing-3dmodel+xml"/></Types>')
RELS = ('<?xml version="1.0" encoding="UTF-8"?><Relationships xmlns="http://schemas.openxmlformats.org/package/2006/'
        'relationships"><Relationship Target="/3D/3dmodel.model" Id="rel0" '
        'Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"/></Relationships>')


def placed(name, turn, corner):
    vectors = mesh.Mesh.from_file(HERE / f"{name}.stl").vectors.copy()
    if turn:
        vectors[..., [0, 1]] = vectors[..., [1, 0]] * [-1, 1]
    vectors -= vectors.reshape(-1, 3).min(0)
    vectors[..., :2] += corner
    return vectors


def model_xml(parts):
    """The 3MF model: each part an object, its vertices already in bed coordinates."""
    objects, items = [], []
    for i, (vectors, (name, *_)) in enumerate(zip(parts, LAYOUT), 1):
        points, faces = np.unique(vectors.reshape(-1, 3).round(4), axis=0, return_inverse=True)
        vertices = "".join(f'<vertex x="{x:.4f}" y="{y:.4f}" z="{z:.4f}"/>' for x, y, z in points)
        triangles = "".join(f'<triangle v1="{a}" v2="{b}" v3="{c}"/>' for a, b, c in faces.reshape(-1, 3))
        objects.append(f'<object id="{i}" name="{name}" type="model"><mesh><vertices>{vertices}</vertices>'
                       f"<triangles>{triangles}</triangles></mesh></object>")
        items.append(f'<item objectid="{i}"/>')
    return ('<?xml version="1.0" encoding="UTF-8"?><model unit="millimeter" '
            'xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02">'
            f'<resources>{"".join(objects)}</resources><build>{"".join(items)}</build></model>')


def clear(a, b, gap=GAP):
    """Two boxes (x0, y0, x1, y1) at least gap apart."""
    return a[0] >= b[2] + gap or b[0] >= a[2] + gap or a[1] >= b[3] + gap or b[1] >= a[3] + gap


def room(ring_box):
    x0, y0, x1, y1 = ring_box
    return x0 + OPENING[0], y0 + OPENING[1], x1 - OPENING[2], y1 - OPENING[3]


if __name__ == "__main__":
    corners = []
    for name, turn, corner, ring in LAYOUT:
        assert ring is None or not LAYOUT[ring][1], "only unturned rings hold parts"
        base = (0, 0) if ring is None else room((*corners[ring], 0, 0))[:2]
        corners.append((base[0] + corner[0], base[1] + corner[1]))
    parts = [placed(name, turn, corner) for (name, turn, _, _), corner in zip(LAYOUT, corners)]
    boxes = [(*p.reshape(-1, 3).min(0)[:2], *p.reshape(-1, 3).max(0)[:2]) for p in parts]
    shell = [name.startswith("back_shell") for name, *_ in LAYOUT]
    for i, j in combinations(range(len(LAYOUT)), 2):
        if LAYOUT[i][3] == LAYOUT[j][3]:  # both on the bed, or in the same ring
            gap = BRIM + GAP if shell[i] or shell[j] else GAP
            assert clear(boxes[i], boxes[j], gap), f"{LAYOUT[i][0]} and {LAYOUT[j][0]} too close"
    for (name, _, _, ring), box, s in zip(LAYOUT, boxes, shell):
        assert min(box) >= 0 and max(box) <= BED, f"{name} leaves the bed: {box}"
        if ring is None:
            assert clear(box, PURGE, BRIM + GAP if s else GAP), f"{name} on the purge line"
        else:
            x0, y0, x1, y1 = room(boxes[ring])
            assert x0 + NEST_GAP <= box[0] and box[2] <= x1 - NEST_GAP and y0 + NEST_GAP <= box[1] \
                and box[3] <= y1 - NEST_GAP, f"{name} doesn't fit inside its ring: {box}, room {x0, y0, x1, y1}"
    edge = min(min(box[0], box[1], BED - box[2], BED - box[3]) for box in boxes)
    with zipfile.ZipFile(HERE / OUTPUT, "w", zipfile.ZIP_DEFLATED) as package:
        package.writestr("[Content_Types].xml", CONTENT_TYPES)
        package.writestr("_rels/.rels", RELS)
        package.writestr("3D/3dmodel.model", model_xml(parts))
    print(f"{len(parts)} parts on the plate, none too close to another or the purge line; "
          f"{edge:.1f} mm from the bed's edges")
