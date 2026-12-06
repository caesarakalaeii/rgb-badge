#!/usr/bin/env python3
"""
Write the PDB schematic (pdb.kicad_sch + one sub-sheet per block) from design.py.

Every symbol pin gets a short wire stub ending in a power symbol (GND, +3V3,
+5V, VBUS), a global label (any other net) or a no-connect flag. Parts are
packed left to right in design order, so a block's parts sit together.
design.py is the source of truth: edit it and re-run, don't hand-edit the
generated sheets.

Run: python3 cad/pdb/gen_schematic.py, then python3 cad/pdb/test_pdb.py
"""
import pathlib
import uuid

import design
from sexpr import Sym, dump, find, first, parse

HERE = pathlib.Path(__file__).resolve().parent
LIB = "pdb"
POWER = {"GND", "+3V3", "+5V", "VBUS"}  # nets drawn as power symbols
GRID = 2.54
STUB = 2.54
FONT = 1.27
SHEETS = {"A3": (420, 297), "A2": (594, 420)}
NS = uuid.UUID("6c1f4a52-6f0e-4d39-9a0a-5b7e1d2c3b4a")


def uid(*key):
    return str(uuid.uuid5(NS, "/".join(map(str, key))))


def snap(v):
    return round(round(v / GRID) * GRID, 4)


def load_symbols():
    lib = parse((HERE / f"{LIB}.kicad_sym").read_text())
    return {s[1]: s for s in find(lib, "symbol")}


def pins_of(sym):
    """[(number, name, x, y, angle, length)] in symbol coordinates (y up)."""
    out = []
    for unit in find(sym, "symbol"):
        for p in find(unit, "pin"):
            x, y, a = (float(v) for v in first(p, "at")[1:4])
            out.append((first(p, "number")[1], first(p, "name")[1], x, y, int(a),
                        float(first(p, "length")[1])))
    return out


def body_bbox(sym):
    """Symbol body bounding box in sheet orientation (y down): x0, y0, x1, y1."""
    xs, ys = [], []

    def walk(node):
        for k in node:
            if not isinstance(k, list) or not k:
                continue
            if k[0] in ("start", "end", "center", "mid", "xy") and len(k) >= 3:
                xs.append(float(k[1]))
                ys.append(-float(k[2]))
            if k[0] == "pin":
                x, y, _a = (float(v) for v in first(k, "at")[1:4])
                xs.append(x)
                ys.append(-y)
            elif k[0] != "property":
                walk(k)
    for unit in find(sym, "symbol"):
        walk(unit)
    return min(xs), min(ys), max(xs), max(ys)


# stub direction in sheet coordinates (y down) for a pin angle
OUT = {0: (-1, 0), 180: (1, 0), 90: (0, 1), 270: (0, -1)}


def text_len(s):
    return 0.8 * FONT * len(s) + 3


def prop(name, value, x, y, hide=False, angle=0, justify=None):
    eff = ["effects", ["font", ["size", FONT, FONT]]]
    if justify:
        eff.append(["justify", Sym(justify)])
    node = ["property", name, value, ["at", x, y, angle]]
    if hide:
        node.append(["hide", Sym("yes")])
    return node + [eff]


class Sheet:
    def __init__(self, name, title, root_uuid, sheet_uuid):
        self.name, self.title = name, title
        self.path = f"/{root_uuid}/{sheet_uuid}"
        self.items, self.used = [], {}
        self.pwr = 0

    def symbol(self, lib_name, ref, value, x, y, fields, angle=0, footprint="", in_bom=True):
        sym = SYMS[lib_name]
        self.used[lib_name] = sym
        props = [prop("Reference", ref, *fields["ref"]), prop("Value", value, *fields["value"]),
                 prop("Footprint", footprint, x, y, hide=True), prop("Datasheet", "", x, y, hide=True)]
        for k, v in fields.get("extra", {}).items():
            props.append(prop(k, v, x, y, hide=True))
        self.items.append(["symbol", ["lib_id", f"{LIB}:{lib_name}"], ["at", x, y, angle],
                           ["unit", 1], ["in_bom", in_bom], ["on_board", in_bom], ["dnp", False],
                           ["uuid", uid(self.name, ref)], *props,
                           *[["pin", n, ["uuid", uid(self.name, ref, "pin", n)]]
                             for n in sorted({p[0] for p in pins_of(sym)})],
                           ["instances", ["project", "pdb", ["path", self.path, ["reference", ref], ["unit", 1]]]]])

    def wire(self, x0, y0, x1, y1):
        self.items.append(["wire", ["pts", ["xy", x0, y0], ["xy", x1, y1]],
                           ["stroke", ["width", 0], ["type", Sym("default")]],
                           ["uuid", uid(self.name, "w", x0, y0, x1, y1)]])

    def terminate(self, net, x, y, d, vertical=False):
        """Power symbol, global label or no-connect at a stub end pointing in direction d."""
        if net is None:
            self.items.append(["no_connect", ["at", x, y], ["uuid", uid(self.name, "nc", x, y)]])
        elif net in POWER and not d[0]:  # sideways power symbols collide on 2.54 mm pin rows: label those
            self.pwr += 1
            ref = f"#PWR{self.name}{self.pwr:03d}"
            # GND hangs below its pin, rails stand above it: point them along the stub
            base = {(0, 1): 0, (0, -1): 180}[d]
            angle = base if net == "GND" else (base + 180) % 360
            value = (x + d[0] * 4.5, y + d[1] * 4.5, False, 0)
            self.symbol(net, ref, net, x, y, {"ref": (x, y, True), "value": value}, angle=angle, in_bom=False)
        else:
            angle = {(1, 0): 0, (-1, 0): 180, (0, -1): 90, (0, 1): 270}[d]
            if d[1] and not vertical:
                angle = 0
            self.items.append(["global_label", net, ["shape", Sym("passive")], ["at", x, y, angle],
                               ["fields_autoplaced", True],
                               ["effects", ["font", ["size", FONT, FONT]],
                                ["justify", Sym("right" if angle in (180, 270) else "left")]],
                               ["uuid", uid(self.name, "gl", net, x, y)],
                               ["property", "Intersheetrefs", "${INTERSHEET_REFS}", ["at", x, y, 0],
                                ["effects", ["font", ["size", FONT, FONT]], ["hide", Sym("yes")]]]])

    def text(self, s, x, y, size=2.54):
        self.items.append(["text", s, ["exclude_from_sim", False], ["at", x, y, 0],
                           ["effects", ["font", ["size", size, size], ["bold", True]], ["justify", Sym("left")]],
                           ["uuid", uid(self.name, "t", s)]])

    def write(self, paper):
        node = ["kicad_sch", ["version", 20250114], ["generator", "pdb_gen_schematic"],
                ["generator_version", "10.0"], ["uuid", self.path.split("/")[-1]], ["paper", paper],
                ["title_block", ["title", f"PDB: {self.title}"], ["company", "rgb-badge"]],
                ["lib_symbols", *[[s[0], f"{LIB}:{s[1]}", *s[2:]] for s in self.used.values()]],
                *self.items]
        (HERE / f"{self.name}.kicad_sch").write_text(dump(node) + "\n")


def is_ic(sym):
    """ICs get vertical labels on top/bottom pins; small parts get horizontal ones (they pack tighter)."""
    return len(pins_of(sym)) > 4


def extents(p):
    """Room needed around the body for stubs and labels: left, right, top, bottom (mm)."""
    sym, nets = SYMS[p.symbol], resolve(p)
    ext = {0: 0.0, 180: 0.0, 90: 0.0, 270: 0.0}
    for num, _name, _x, _y, a, _l in pins_of(sym):
        net = nets[num]
        label = text_len(net) if net and (net not in POWER or a in (0, 180)) else 6 if net else 1
        if a in (90, 270) and not is_ic(sym):
            ext[a] = max(ext[a], STUB + 4)
            ext[180] = max(ext[180], label - 2)  # horizontal label hangs to the right
        else:
            ext[a] = max(ext[a], STUB + label)
    return ext[0] + 1, ext[180] + 1, ext[270] + 3, ext[90] + 3


def layout(sheet, parts, y0):
    """Shelf-pack parts on the sheet; returns the paper size used."""
    x0 = 20.32
    x, y, row_h = x0, y0, 0.0
    width = SHEETS["A3"][0] - 2 * x0
    placed = []
    for p in parts:
        bx0, by0, bx1, by1 = body_bbox(SYMS[p.symbol])
        left, right, top, bottom = extents(p)
        right += 4 + 1.0 * max(len(p.ref), len(p.value))  # ref/value text
        w, h = left + (bx1 - bx0) + right, top + (by1 - by0) + bottom
        if x + w > x0 + width and x > x0:
            x, y, row_h = x0, y + row_h, 0.0
        ox, oy = snap(x + left - bx0), snap(y + top - by0)
        placed.append((p, ox, oy))
        x += w
        row_h = max(row_h, h)
    paper = "A3" if y + row_h < SHEETS["A3"][1] - 20 else "A2"
    for p, ox, oy in placed:
        draw(sheet, p, ox, oy)
    return paper


def draw(sheet, p, ox, oy):
    sym = SYMS[p.symbol]
    _bx0, by0, bx1, by1 = body_bbox(sym)
    tx = ox + bx1 + extents(p)[1] + 1.27
    mid = oy + (by0 + by1) / 2
    fields = {"ref": (tx, mid - 1.27, p.ref.startswith("#"), 0, "left"), "value": (tx, mid + 1.27, False, 0, "left"),
              "extra": p.fields}
    sheet.symbol(p.symbol, p.ref, p.value, ox, oy, fields, footprint=p.footprint and f"{LIB}:{p.footprint}",
                 in_bom=not p.ref.startswith("#"))
    pins, done = resolve(p), {}
    for num, name, px, py, a, length in pins_of(sym):
        sx, sy = ox + px, oy - py
        net = pins[num]
        if (sx, sy) in done:  # stacked pins share one stub
            assert done[(sx, sy)] == net, (p.ref, num, net, done[(sx, sy)])
            continue
        done[(sx, sy)] = net
        if net is None:
            sheet.terminate(None, sx, sy, None)
            continue
        dx, dy = OUT[a]
        ex, ey = round(sx + dx * STUB, 4), round(sy + dy * STUB, 4)
        sheet.wire(sx, sy, ex, ey)
        sheet.terminate(net, ex, ey, (dx, dy), vertical=is_ic(sym))


def resolve(p):
    """{pin number: net} from the design's pin keys (names or numbers); every pin must be listed."""
    pins = pins_of(SYMS[p.symbol])
    by_name = {}
    for num, name, *_ in pins:
        by_name.setdefault(name, []).append(num)
    out = {}
    for key, net in p.pins.items():
        nums = [key] if key in {q[0] for q in pins} else by_name.get(key)
        assert nums, f"{p.ref}: no pin {key!r} on {p.symbol}"
        for n in nums:
            assert n not in out or out[n] == net, (p.ref, n)
            out[n] = net
    missing = {q[0] for q in pins} - set(out)
    assert not missing, f"{p.ref}: pins {sorted(missing)} not assigned (use None for no-connect)"
    return out


def pin_name(p, num):
    return next(q[1] for q in pins_of(SYMS[p.symbol]) if q[0] == num)


SYMS = load_symbols()


def main():
    root_uuid = uid("root")
    sheets = []
    for i, (name, title) in enumerate(design.SHEETS):
        parts = [p for p in design.PARTS if p.sheet == name]
        sheet = Sheet(name, title, root_uuid, uid("sheet", name))
        notes = design.NOTES.get(name, ())
        paper = layout(sheet, parts, 30.48 + 2.54 * len(notes))
        sheet.text(title, 20.32, 20.32)
        for j, line in enumerate(notes):
            sheet.text(line, 20.32, 24.13 + j * 2.54, size=1.27)
        sheet.write(paper)
        sheets.append((name, title, sheet))
    root = ["kicad_sch", ["version", 20250114], ["generator", "pdb_gen_schematic"],
            ["generator_version", "10.0"], ["uuid", root_uuid], ["paper", "A4"],
            ["title_block", ["title", "PDB (controller/power board)"], ["company", "rgb-badge"],
             ["comment", 1, "Generated by cad/pdb/gen_schematic.py from design.py"]],
            ["lib_symbols"]]
    for i, (name, title, sheet) in enumerate(sheets):
        x, y = 20.32 + (i % 4) * 66.04, 30.48 + (i // 4) * 50.8
        root.append(["sheet", ["at", x, y], ["size", 55.88, 33.02], ["fields_autoplaced", True],
                     ["stroke", ["width", 0.1524], ["type", Sym("solid")]], ["fill", ["color", 0, 0, 0, 0.0]],
                     ["uuid", sheet.path.split("/")[-1]],
                     prop("Sheetname", title, x, y - 0.7, justify="left bottom"),
                     prop("Sheetfile", f"{name}.kicad_sch", x, y + 33.6, justify="left top"),
                     ["instances", ["project", "pdb", ["path", f"/{root_uuid}", ["page", str(i + 2)]]]]])
    root.append(["sheet_instances", ["path", "/", ["page", "1"]]])
    (HERE / "pdb.kicad_sch").write_text(dump(root) + "\n")
    print(f"wrote pdb.kicad_sch + {len(sheets)} sheets, {len(design.PARTS)} parts")


if __name__ == "__main__":
    main()
