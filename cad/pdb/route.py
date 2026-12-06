#!/usr/bin/env python3
"""
Route pdb.kicad_pcb with Freerouting, then pour the board-wide GND fills.

gen_pcb.py leaves only the power pours and the In1 GND plane, because
Freerouting reads every pour as a plane and would route around a board-wide
fill. Freerouting needs Java 25 (FREEROUTING_JAVA overrides the path).

Run: python3 cad/pdb/route.py [--reuse-ses | --more]   (after gen_pcb.py; routing takes ~8 minutes,
--reuse-ses re-imports the last pdb.ses instead: fanout() is deterministic, so it still fits;
--more continues routing a routed board: drops the GND fills, routes what is left, pours them again)
"""
import math
import os
import pathlib
import subprocess
import sys

import layout
import pcbnew
from gen_pcb import PCB, fill_zones

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
from freerouting_io import export_dsn, import_ses

JAVA = os.environ.get("FREEROUTING_JAVA", "/usr/lib/jvm/java-25-openjdk/bin/java")
JAR = os.environ.get("FREEROUTING_JAR", "/usr/lib/freerouting/freerouting-executable.jar")


VIA_D, CLEAR, EDGE = 0.6, 0.2, 0.7  # fanout via, its clearance to other nets, minimum distance to the edge
PLANES = {"GND": layout.IN1, "VIN": layout.IN2, "V5_BUCK": layout.IN2, "+5V": layout.IN2, "VBUS": layout.IN2}


def inside(pts, x, y):
    """Point in polygon (even-odd)."""
    hit = False
    for (x0, y0), (x1, y1) in zip(pts, pts[1:] + pts[:1]):
        if (y0 > y) != (y1 > y) and x < x0 + (y - y0) * (x1 - x0) / (y1 - y0):
            hit = not hit
    return hit


def seg_dist(px, py, ax, ay, bx, by):
    dx, dy = bx - ax, by - ay
    t = max(0.0, min(1.0, ((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy or 1)))
    return math.hypot(px - ax - t * dx, py - ay - t * dy)


def fanout(board):
    """Drop a via next to every SMD pad of a plane net (GND to In1, the In2 power nets to their In2 pour), so
    the router only has signals left. Pads already inside a pour of their own net on F.Cu are skipped."""
    mm = pcbnew.ToMM
    rects, segs, vias = [], [], []  # obstacles: pad boxes, track segments (with half width), via centres
    for fp in board.GetFootprints():
        for p in fp.Pads():
            bb = p.GetBoundingBox()
            rects.append((p.GetNetname(), mm(bb.GetLeft()), mm(bb.GetTop()), mm(bb.GetRight()), mm(bb.GetBottom()),
                          p.GetAttribute() == pcbnew.PAD_ATTRIB_SMD))
    for t in board.GetTracks():
        if t.GetClass() == "PCB_VIA":
            vias.append((t.GetNetname(), mm(t.GetPosition().x), mm(t.GetPosition().y)))
        else:
            segs.append((t.GetNetname(), mm(t.GetStart().x), mm(t.GetStart().y), mm(t.GetEnd().x), mm(t.GetEnd().y),
                         mm(t.GetWidth()) / 2))
    outer = [(net, pts) for net, layer, _, pts in layout.POURS if layer in (layout.F, layout.B)]
    u1 = board.FindFootprintByReference("U1").GetBoundingBox()  # keep vias out of the antenna end
    keepout = (mm(u1.GetRight()) - 7.0, mm(u1.GetTop()), layout.W, mm(u1.GetBottom()))

    def free(net, x, y, r):
        if not (EDGE <= x <= layout.W - EDGE and EDGE <= y <= layout.H - EDGE):
            return False
        if keepout[0] <= x <= keepout[2] and keepout[1] <= y <= keepout[3]:
            return False
        for n, x0, y0, x1, y1, smd in rects:
            if n != net and x0 - r - CLEAR < x < x1 + r + CLEAR and y0 - r - CLEAR < y < y1 + r + CLEAR:
                return False
        for n, ax, ay, bx, by, hw in segs:
            if n != net and seg_dist(x, y, ax, ay, bx, by) < r + hw + CLEAR:
                return False
        for n, vx, vy in vias:
            if math.hypot(x - vx, y - vy) < VIA_D + (0 if n == net else CLEAR):
                return False
        ring = [(x + (r + CLEAR) * math.cos(a), y + (r + CLEAR) * math.sin(a)) for a in
                (i * math.pi / 4 for i in range(8))] + [(x, y)]
        return not any(n != net and any(inside(pts, *q) for q in ring) for n, pts in outer)

    added = 0
    for fp in board.GetFootprints():
        for p in fp.Pads():
            net = p.GetNetname()
            if net not in PLANES or p.GetAttribute() != pcbnew.PAD_ATTRIB_SMD:
                continue
            cx, cy = mm(p.GetPosition().x), mm(p.GetPosition().y)
            if any(n == net and inside(pts, cx, cy) for n, pts in outer):
                continue  # the pour connects it
            if any(n == net and min(math.hypot(cx - ax, cy - ay), math.hypot(cx - bx, cy - by)) < 0.3
                   for n, ax, ay, bx, by, _ in segs):
                continue  # already wired (layout.TRACKS)
            plane = [pts for n, layer, _, pts in layout.POURS if n == net and layer == PLANES[net]]
            bb = p.GetBoundingBox()
            hw, hh = mm(bb.GetWidth()) / 2, mm(bb.GetHeight()) / 2
            for d in (0.55, 0.8, 1.1, 1.5):
                cands = [(cx + (hw + d) * sx, cy) for sx in (1, -1)] + [(cx, cy + (hh + d) * sy) for sy in (1, -1)] + \
                        [(cx + (hw + d) * sx, cy + (hh + d) * sy) for sx in (1, -1) for sy in (1, -1)]
                ok = [(x, y) for x, y in cands if free(net, x, y, VIA_D / 2)
                      and all(seg_dist(qx, qy, cx, cy, x, y) >= hw0 + 0.125 + CLEAR
                              for n, qx0, qy0, qx1, qy1, smd in rects if n != net
                              for qx, qy, hw0 in [((qx0 + qx1) / 2, (qy0 + qy1) / 2, min(qx1 - qx0, qy1 - qy0) / 2)])
                      and (not plane or any(inside(pts, x, y) for pts in plane))]
                if ok:
                    break
            if not ok:
                continue
            x, y = ok[0]
            v = pcbnew.PCB_VIA(board)
            v.SetPosition(layout.vec(x, y))
            v.SetWidth(layout.mm(VIA_D))
            v.SetDrill(layout.mm(0.3))
            v.SetNet(p.GetNet())
            board.Add(v)
            t = pcbnew.PCB_TRACK(board)
            t.SetStart(p.GetPosition())
            t.SetEnd(v.GetPosition())
            t.SetWidth(layout.mm(0.25))
            t.SetLayer(layout.F)
            t.SetNet(p.GetNet())
            board.Add(t)
            vias.append((net, x, y))
            segs.append((net, cx, cy, x, y, 0.125))
            added += 1
    return added


KEEP_ROUTABLE = {"GND", "VBUS_SRC"}  # small or ground pours other nets may cross


def keep_wires_off_pours(dsn):
    """Freerouting reads pours as planes that other nets may route across, which would split the power
    copper. In1/In2 become power layers (planes only, no traces); the outer-layer power pours get wire
    keepouts. Nets reach the pours through vias: fanout() and the port vias in the switch nodes."""
    def poly(layer, pts):
        coords = " ".join(f"{x * 1000:.0f} {-y * 1000:.0f}" for x, y in pts + pts[:1])
        return f'    (wire_keepout "" (polygon {layer} 0 {coords}))\n'
    layers = {layout.F: "F.Cu", layout.IN1: "In1.Cu", layout.IN2: "In2.Cu", layout.B: "B.Cu"}
    keepouts = "".join(poly(layers[layer], pts) for net, layer, _, pts in layout.POURS
                       if net not in KEEP_ROUTABLE and layer in (layout.F, layout.B))
    text = dsn.read_text()
    for inner in ("In1.Cu", "In2.Cu"):
        text = text.replace(f"(layer {inner}\n      (type signal)", f"(layer {inner}\n      (type power)")
    marker = "    (via "
    assert marker in text
    dsn.write_text(text.replace(marker, keepouts + marker, 1))


def main():
    board = pcbnew.LoadBoard(str(PCB))
    if "--more" in sys.argv:
        for z in [z for z in board.Zones() if z.GetAssignedPriority() == 0]:  # the FILLS
            board.Remove(z)
            z.thisown = False  # see cad/redesign_top_band.py: a collected wrapper corrupts SWIG
    else:
        print(f"fanout: {fanout(board)} vias")
    board.Save(str(PCB))
    ses = PCB.with_suffix(".ses")  # gitignored, like the .dsn
    if "--reuse-ses" not in sys.argv:
        dsn = export_dsn(PCB)
        keep_wires_off_pours(dsn)
        subprocess.run([JAVA, "-jar", JAR, "--gui.enabled=false", "-de", str(dsn), "-do", str(ses), "-mp", "60"],
                       check=True)
    import_ses(PCB, ses)
    board = pcbnew.LoadBoard(str(PCB))
    nets = {n: board.FindNet(n) for n in {f[0] for f in layout.FILLS}}
    layout.pours(board, nets, layout.FILLS)
    board.Save(str(PCB))
    fill_zones()


if __name__ == "__main__":
    main()
