#!/usr/bin/env python3
"""
Build the project-local library (pdb.kicad_sym, pdb.pretty/) from the parts in
design.py, so the PDB project opens without any global library setup.

Sources: "Lib:Name" comes from kicad-libs/ (see kicad-repos.txt), "custom:Name"
from CUSTOM / CUSTOM_FP below (drawn from the datasheets).

Run: python3 cad/pdb/build_lib.py   (re-run after adding a part to design.py)
"""
import pathlib
import shutil

import design
from sexpr import Sym, dump, find, first, parse

HERE = pathlib.Path(__file__).resolve().parent
LIBS = HERE.parents[1] / "kicad-libs"
SYM_DIRS = [LIBS / "kicad-symbols", LIBS / "kicad-libraries" / "symbols"]
FP_DIRS = [LIBS / "kicad-footprints", LIBS / "kicad-libraries" / "footprints"]


def pin(num, name, kind, x, y, angle, length=2.54):
    return ["pin", Sym(kind), Sym("line"), ["at", x, y, angle], ["length", length],
            ["name", name, ["effects", ["font", ["size", 1.27, 1.27]]]],
            ["number", num, ["effects", ["font", ["size", 1.27, 1.27]]]]]


def ic(name, ref, left, right, footprint, datasheet, description):
    """Box symbol: left/right are [(number, name, kind)], top to bottom; None leaves a gap."""
    rows = max(len(left), len(right))
    half = (rows - 1) * 2.54 / 2
    w = 2.54 * (4 + max(len(n or "") for side in (left, right) for _, n, _ in [s or (0, "", 0) for s in side]) // 2)
    w = round(w / 2.54) * 2.54
    pins = []
    for side, x, angle in ((left, -w / 2 - 5.08, 0), (right, w / 2 + 5.08, 180)):
        for i, p in enumerate(side):
            if p:
                pins.append(pin(p[0], p[1], p[2], x, round(half - i * 2.54, 2), angle, 5.08))
    props = [["property", k, v, ["at", 0, y, 0], ["effects", ["font", ["size", 1.27, 1.27]], *(
        [["hide", Sym("yes")]] if hide else [])]]
             for k, v, y, hide in (("Reference", ref, half + 3.81, False), ("Value", name, -half - 3.81, False),
                                   ("Footprint", footprint, 0, True), ("Datasheet", datasheet, 0, True),
                                   ("Description", description, 0, True))]
    return ["symbol", name, ["exclude_from_sim", False], ["in_bom", True], ["on_board", True], *props,
            ["symbol", f"{name}_0_1", ["rectangle", ["start", -w / 2, half + 2.54], ["end", w / 2, -half - 2.54],
                                        ["stroke", ["width", 0.254], ["type", Sym("default")]],
                                        ["fill", ["type", Sym("background")]]]],
            ["symbol", f"{name}_1_1", *pins]]


I, O, B, P, W = "input", "output", "bidirectional", "passive", "power_in"
CUSTOM = {
    # TI LM5143-Q1 (VQFN-40 RHA), pinout from LCSC C5219258 (LM5143QRHARQ1), checked
    # against the TI datasheet.
    "LM5143": lambda: ic("LM5143", "U", left=[
        ("25", "VIN", W), ("31", "EN1", I), ("40", "EN2", I), None,
        ("37", "RT", P), ("38", "DITH", P), ("34", "MODE", I), ("33", "DEMB", I), ("39", "SYNCOUT", O),
        ("32", "RES", P), None,
        ("30", "SS1", P), ("29", "COMP1", P), ("28", "FB1", I), ("1", "SS2", P), ("2", "COMP2", P),
        ("3", "FB2", I), None, ("36", "VDDA", P), ("35", "AGND", W), ("41", "EP", P)],
        right=[("15", "VCC", P), ("16", "VCC", P), ("6", "VCCX", W), None,
               ("20", "HB1", P), ("22", "HO1", O), ("23", "HOL1", P), ("21", "SW1", P), ("18", "LO1", O),
               ("19", "LOL1", P), ("17", "PGND1", W), ("27", "CS1", I), ("26", "VOUT1", I), ("24", "PG1", O), None,
               ("11", "HB2", P), ("9", "HO2", O), ("8", "HOL2", P), ("10", "SW2", P), ("13", "LO2", O),
               ("12", "LOL2", P), ("14", "PGND2", W), ("4", "CS2", I), ("5", "VOUT2", I), ("7", "PG2", O)],
        footprint="pdb:VQFN-40-1EP_6x6mm_P0.5mm_EP3.5x3.5mm",
        datasheet="https://www.ti.com/lit/ds/symlink/lm5143-q1.pdf",
        description="65 V dual-channel / dual-phase synchronous buck controller"),
}


def two_pad(name, descr, pad_w, pad_h, pitch, body_w, body_h):
    """Two-terminal SMD footprint: pads pad_w x pad_h, centres `pitch` apart."""
    pads = [["pad", n, Sym("smd"), Sym("rect"), ["at", x, 0], ["size", pad_w, pad_h],
             ["layers", "F.Cu", "F.Paste", "F.Mask"]] for n, x in (("1", -pitch / 2), ("2", pitch / 2))]
    cx, cy = max(pitch + pad_w, body_w) / 2 + 0.25, max(pad_h, body_h) / 2 + 0.25
    line = ["stroke", ["width", 0.1], ["type", Sym("solid")]]
    return ["footprint", name, ["version", 20241229], ["generator", "pdb_build_lib"], ["layer", "F.Cu"],
            ["descr", descr], ["attr", Sym("smd")],
            ["fp_text", Sym("reference"), "REF**", ["at", 0, -cy - 1], ["layer", "F.SilkS"],
             ["effects", ["font", ["size", 1, 1], ["thickness", 0.15]]]],
            ["fp_text", Sym("value"), name, ["at", 0, cy + 1], ["layer", "F.Fab"],
             ["effects", ["font", ["size", 1, 1], ["thickness", 0.15]]]],
            ["fp_rect", ["start", -body_w / 2, -body_h / 2], ["end", body_w / 2, body_h / 2], line, ["layer", "F.Fab"]],
            ["fp_rect", ["start", -cx, -cy], ["end", cx, cy], ["stroke", ["width", 0.05], ["type", Sym("solid")]],
             ["layer", "F.CrtYd"]],
            *pads]


CUSTOM_FP = {
    # COILANK APS1010 (APS-F datasheet): body 11.9 x 11.0, land a 3.7 gap, b 10.5 span, c 11.0 pad height
    "L_Coilank_APS1010": lambda: two_pad("L_Coilank_APS1010", "COILANK APS1010 molded power inductor",
                                         3.4, 11.0, 3.7 + 3.4, 11.9, 11.0),
    # Vishay WSLP3921 (doc 30315): body 10.0 x 5.2, pads d 2.7 x b 6.2, l 5.6 between them
    "R_Shunt_Vishay_WSLP3921": lambda: two_pad("R_Shunt_Vishay_WSLP3921", "Vishay WSLP3921 power metal strip shunt",
                                               2.7, 6.2, 5.6 + 2.7, 10.0, 5.2),
}


def lib_symbol(source):
    lib, name = source.split(":")
    if lib == "custom":
        return CUSTOM[name]()
    for d in SYM_DIRS:
        f = d / f"{lib}.kicad_sym"
        if f.exists():
            syms = {s[1]: s for s in find(parse(f.read_text()), "symbol")}
            sym = syms[name]
            parent = first(sym, "extends")
            if parent:  # flatten: parent's graphics and pins, child's properties
                base = syms[parent[1]]
                props = {p[1]: p for p in find(sym, "property")}
                sym = [x for x in base if not (isinstance(x, list) and x[0] == "property")]
                sym[1] = name
                sym[2:2] = list(props.values())
                for unit in find(sym, "symbol"):
                    unit[1] = unit[1].replace(parent[1], name, 1)
            return sym
    raise FileNotFoundError(source)


def main():
    syms = {}
    for src in sorted({p.sym for p in design.PARTS} | {f"power:{n}" for n in ("GND", "+3V3", "+5V", "VBUS", "PWR_FLAG")}):
        syms[src.split(":")[1]] = lib_symbol(src)
    lib = ["kicad_symbol_lib", ["version", 20241209], ["generator", "pdb_build_lib"],
           ["generator_version", "10.0"], *syms.values()]
    (HERE / "pdb.kicad_sym").write_text(dump(lib) + "\n")

    pretty = HERE / "pdb.pretty"
    pretty.mkdir(exist_ok=True)
    fps = {p.fp for p in design.PARTS if p.fp} | {"MountingHole:MountingHole_2.2mm_M2"}  # board-only (layout.py)
    for src in sorted(fps):
        lib, name = src.split(":")
        dst = pretty / f"{name}.kicad_mod"
        if lib == "custom":
            dst.write_text(dump(CUSTOM_FP[name]()) + "\n")
            continue
        f = next(d / f"{lib}.pretty" / f"{name}.kicad_mod" for d in FP_DIRS
                 if (d / f"{lib}.pretty" / f"{name}.kicad_mod").exists())
        shutil.copyfile(f, dst)
    stale = {f.stem for f in pretty.glob("*.kicad_mod")} - {s.split(":")[1] for s in fps}
    for s in stale:
        (pretty / f"{s}.kicad_mod").unlink()
    print(f"{len(syms)} symbols, {len(fps)} footprints")


if __name__ == "__main__":
    main()
