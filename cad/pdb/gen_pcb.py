#!/usr/bin/env python3
"""
Build pdb.kicad_pcb from the schematic: footprints from pdb.pretty with the
schematic's nets, placed per layout.py, plus outline, stackup, zones and the
power-stage copper. Signal routing is done by Freerouting afterwards
(route.py), so re-running this drops all tracks.

Run (inside `nix develop`): python3 cad/pdb/gen_pcb.py
"""
import pathlib
import re
import subprocess
import tempfile

import layout
import pcbnew
from sexpr import find, first, parse

HERE = pathlib.Path(__file__).resolve().parent
PCB = HERE / "pdb.kicad_pcb"
SCH = HERE / "pdb.kicad_sch"
mm = pcbnew.FromMM


def netlist():
    """[(ref, value, footprint, fields, path)], {(ref, pad): net} from the schematic."""
    with tempfile.TemporaryDirectory() as tmp:
        out = pathlib.Path(tmp, "pdb.net")
        subprocess.run(["kicad-cli", "sch", "export", "netlist", "--format", "kicadsexpr", "-o", str(out),
                        str(SCH)], check=True, capture_output=True)
        tree = parse(out.read_text())
    comps = []
    for c in find(first(tree, "components"), "comp"):
        fields = {first(f, "name")[1]: f[2] for f in find(first(c, "fields") or [], "field") if len(f) > 2}
        path = first(first(c, "sheetpath"), "tstamps")[1] + first(c, "tstamps")[1]
        comps.append((first(c, "ref")[1], first(c, "value")[1], first(c, "footprint")[1], fields, path))
    pads = {}
    for n in find(first(tree, "nets"), "net"):
        for node in find(n, "node"):
            pads[(first(node, "ref")[1], first(node, "pin")[1])] = first(n, "name")[1]
    return comps, pads


def load_footprints(board, comps, pads):
    nets = {}
    for name in sorted(set(pads.values())):
        nets[name] = pcbnew.NETINFO_ITEM(board, name)
        board.Add(nets[name])
    for ref, value, footprint, fields, path in comps:
        fp = pcbnew.FootprintLoad(str(HERE / "pdb.pretty"), footprint.split(":")[1])
        assert fp, footprint
        fp.SetFPIDAsString(footprint)
        fp.SetReference(ref)
        fp.SetValue(value)
        # silk: designators only on the parts big enough to carry them; the rest live on F.Fab
        text = fp.Reference()
        if re.match(r"(R|C|RT|D|Q3)\d", ref) and not ref.startswith("C47"):
            text.SetVisible(False)
        text.SetTextSize(pcbnew.VECTOR2I(mm(0.8), mm(0.8)))
        text.SetTextThickness(mm(0.12))
        fp.SetPath(pcbnew.KIID_PATH(path))
        for k, v in fields.items():
            if k not in ("Footprint", "Datasheet", "Description"):
                fp.SetField(k, v)
                fp.GetField(k).SetVisible(False)
        for pad in fp.Pads():
            net = pads.get((ref, pad.GetNumber()))
            if net:
                pad.SetNet(nets[net])
        board.Add(fp)
    return nets


def fill_zones():
    """pcbnew's Python ZONE_FILLER ignores holes here; kicad-cli fills like the GUI does."""
    with tempfile.TemporaryDirectory() as tmp:
        subprocess.run(["kicad-cli", "pcb", "drc", "--refill-zones", "--save-board", "-o", f"{tmp}/drc.rpt",
                        str(PCB)], check=True, capture_output=True)


def main():
    comps, pads = netlist()
    board = pcbnew.NewBoard(str(PCB))
    board.SetCopperLayerCount(4)
    nets = load_footprints(board, comps, pads)
    layout.apply(board, nets)
    board.Save(str(PCB))
    fill_zones()
    print(f"wrote {PCB.name}: {len(comps)} footprints, {len(nets)} nets")


if __name__ == "__main__":
    main()
