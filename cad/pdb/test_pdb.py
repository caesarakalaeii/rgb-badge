#!/usr/bin/env python3
"""
End-to-end checks for the PDB (docs/pdb-spec.md, ADR 0006).

Schematic: the netlist matches design.py, ERC is clean, and the interfaces match
the spec tables (J1/J2 pinout, ESP32-S3 pin budget, expansion port, Qwiic, I2C
addresses, IRQ, VBUS switch, buck strapping, Type-C capacitance).
Board: outline and envelope on the matrix, connectors on their edges, J1/J2
pads carry the spec's nets, DRC clean with schematic parity.

Run (needs kicad-cli and pcbnew, e.g. inside `nix develop`):
    python3 cad/pdb/test_pdb.py
"""
import functools
import pathlib
import re
import subprocess
import tempfile

import design
from gen_schematic import pin_name, resolve
from sexpr import find, first, parse

HERE = pathlib.Path(__file__).resolve().parent
SCH = HERE / "pdb.kicad_sch"


def kicad(*args):
    return subprocess.run(["kicad-cli", *map(str, args)], check=True, capture_output=True, text=True)


@functools.cache
def netlist():
    """{(ref, pin): net} from the schematic as KiCad reads it."""
    with tempfile.TemporaryDirectory() as tmp:
        out = pathlib.Path(tmp, "pdb.net")
        kicad("sch", "export", "netlist", "--format", "kicadsexpr", "-o", out, SCH)
        tree = parse(out.read_text())
    nets = {}
    for net in find(first(tree, "nets"), "net"):
        name = first(net, "name")[1]
        for node in find(net, "node"):
            nets[(first(node, "ref")[1], first(node, "pin")[1])] = name
    return nets


def pin_net(ref, pin):
    return netlist()[(ref, str(pin))]


def test_netlist_matches_design():
    got = {k: v for k, v in netlist().items() if not k[0].startswith("#")}
    want = {}
    for p in design.PARTS:
        if p.ref.startswith("#"):
            continue
        for num, net in resolve(p).items():
            want[(p.ref, num)] = net
    for key, net in want.items():
        assert key in got, f"{key} missing from the schematic"
        if net is None:
            assert got[key].startswith("unconnected-"), (key, got[key])
        else:
            assert got[key] == net, (key, got[key], net)
    assert set(got) == set(want), set(got) ^ set(want)


def test_erc():
    with tempfile.TemporaryDirectory() as tmp:
        rpt = pathlib.Path(tmp, "erc.rpt")
        kicad("sch", "erc", "--severity-all", "-o", rpt, SCH)
        report = rpt.read_text()
    errors = re.findall(r"^(\[\w+\]: .*)\n(?:.*\n)*?.*; error$", report, re.MULTILINE)
    assert "ERC messages: 0" in report or not errors, report


def by_function(ref):
    """{pin name: net} for an IC (first pin of each name)."""
    out = {}
    for p in design.PARTS:
        if p.ref == ref:
            for num in resolve(p):
                out[pin_name(p, num)] = pin_net(ref, num)
    return out


def test_j2_power_pinout():
    # Spec §1: JST VH 10-pin, pin 1 GND, alternating GND / 5V.
    for pin in range(1, 11):
        assert pin_net("J2", pin) == ("GND" if pin % 2 else "+5V"), pin


def test_j1_data_pinout():
    # Spec §1: matrix pin n carries DATA(9-n), straight-through cable.
    for pin in range(1, 9):
        assert pin_net("J1", pin) == f"DATA{9 - pin}", pin


# Spec §3 pin budget: GPIO -> net
GPIO = {0: "BTN1", 1: "SDA", 2: "SCL", 3: "IRQ", 4: "DATA1", 5: "DATA2", 6: "DATA3", 7: "DATA4",
        8: None, 9: "MIC_BCLK", 10: "MIC_WS", 14: "MIC_SD", 11: "SD_CMD", 12: "SD_CLK", 13: "SD_D0",
        15: "DATA5", 16: "DATA6", 17: "DATA7", 18: "DATA8", 21: "EXP_IO_B", 38: "EXP_IO_A",
        39: "EXP_SCK", 40: "EXP_MOSI", 41: "EXP_MISO", 42: "EXP_CS", 45: "BUCK_EN", 46: "EXP_IO_C",
        47: "BTN2", 48: "BTN3", 35: None, 36: None, 37: None}


def test_esp32_pin_budget():
    pins = by_function("U1")
    for gpio, net in GPIO.items():
        got = pins[f"IO{gpio}"]
        assert (got.startswith("unconnected-") if net is None else got == net), (gpio, got, net)
    assert pins["TXD0"] == "EXP_TX" and pins["RXD0"] == "EXP_RX"
    assert pins["USB_D-"] == "USB_DN" and pins["USB_D+"] == "USB_DP"
    assert pins["3V3"] == "+3V3" and pins["GND"] == "GND"


def pulls(net):
    """Nets reached from `net` through one resistor."""
    out = set()
    for p in design.PARTS:
        if p.ref.startswith("R"):
            a, b = (pin_net(p.ref, n) for n in ("1", "2"))
            if net in (a, b):
                out.add(b if a == net else a)
    return out


def test_boot_straps():
    # GPIO45 low at boot keeps the LED rail off and VDD_SPI at 3.3 V; GPIO0 high = normal boot.
    assert "GND" in pulls("BUCK_EN")
    assert "+3V3" in pulls("BTN1")
    assert "+3V3" in pulls("IRQ"), "shared IRQ is open-drain"
    assert {"+3V3"} <= pulls("SDA") and {"+3V3"} <= pulls("SCL")


def test_expansion_port():
    # Spec §4: 2x8 header
    want = {1: "+3V3", 2: "+5V", 3: "GND", 4: "GND", 5: "EXP_SCK", 6: "EXP_MOSI", 7: "EXP_MISO",
            8: "EXP_CS", 9: "EXP_IO_A", 10: "EXP_IO_B", 11: "EXP_IO_C", 12: "SDA", 13: "SCL",
            14: "EXP_TX", 15: "EXP_RX", 16: "GND"}
    ref = next(p.ref for p in design.PARTS if p.fields.get("Function") == "expansion")
    for pin, net in want.items():
        assert pin_net(ref, pin) == net, (pin, pin_net(ref, pin), net)


def test_qwiic():
    ref = next(p.ref for p in design.PARTS if p.fields.get("Function") == "qwiic")
    assert [pin_net(ref, n) for n in (1, 2, 3, 4)] == ["GND", "+3V3", "SDA", "SCL"]


def test_i2c_addresses():
    # INA226 0x41 (A1 = GND, A0 = VS), TMP102 0x48 / 0x49, IMU 0x6A: no collisions with AP33772S 0x52.
    assert by_function("U5")["A1"] == "GND" and by_function("U5")["A0"] == "+3V3"
    assert {by_function("U6")["ADD0"], by_function("U7")["ADD0"]} == {"GND", "+3V3"}
    assert by_function("U9")["SDO/SA0"] == "GND"


def test_irq_sources_are_open_drain():
    # Everything on IRQ pulls low only: the AP33772S's 5 V push-pull INT goes through Q3.
    on_irq = {k for k, v in netlist().items() if v == "IRQ" and not k[0].startswith("#")}
    assert on_irq == {("U1", "15"), ("R6", "2"), ("Q3", "3"), ("U5", "3"), ("U6", "3"), ("U7", "3"),
                      ("R22", "2")}, on_irq
    assert by_function("Q3")["G"] == "PD_INT" and by_function("Q3")["S"] == "GND"


def test_vbus_switch_back_to_back():
    # Common-source N-FET pair: body diodes face each other, so VIN can't back-feed VBUS.
    q1, q2 = by_function("Q1"), by_function("Q2")
    assert q1["S"] == q2["S"] == "VBUS_SRC" and q1["G"] == q2["G"] == "VBUS_GATE"
    assert {q1["D"], q2["D"]} == {"VBUS_S", "VIN"}


def test_buck_interleaved_strapping():
    u = by_function("U10")
    assert u["MODE"] == u["VDDA"] == "BUCK_VDDA" and u["FB2"] == "GND"
    assert u["EN1"] == u["EN2"] == "BUCK_EN"
    assert u["COMP1"] == u["COMP2"] and u["SS1"] == u["SS2"]
    assert u["VOUT1"] == u["VOUT2"] == u["VCCX"] == "V5_BUCK"


def farads(value):
    num, unit = re.match(r"([\d.]+)([pnu])F", value).groups()
    return float(num) * {"p": 1e-12, "n": 1e-9, "u": 1e-6}[unit]


def capacitance(*nets):
    return sum(farads(p.value) for p in design.PARTS if p.ref.startswith("C")
               and {pin_net(p.ref, "1"), pin_net(p.ref, "2")} & set(nets)
               and "GND" in {pin_net(p.ref, "1"), pin_net(p.ref, "2")})


def test_type_c_capacitance_limits():
    # USB Type-C: <= 10 uF before the contract (cSnkBulk), <= 100 uF after the switch (cSnkBulkPd).
    assert capacitance("VBUS", "VBUS_S") <= 10e-6, capacitance("VBUS", "VBUS_S")
    assert capacitance("VIN") <= 100e-6, capacitance("VIN")


def test_every_part_has_lcsc():
    for p in design.PARTS:
        assert p.ref.startswith("#") or re.fullmatch(r"C\d+", p.fields.get("LCSC", "")), p.ref


def test_stock_check_covers_every_part():
    # jlc_stock.py looks up every real part; PWR_FLAGs carry no LCSC number and must not break it.
    import jlc_stock
    listed = {ref for refs in jlc_stock.parts().values() for ref in refs}
    assert listed == {p.ref for p in design.PARTS if not p.ref.startswith("#")}


# ---------------------------------------------------------------- board
PCB = HERE / "pdb.kicad_pcb"
W, H = 65.0, 95.0
MATRIX = (1.3, -19.7, 72.36, 130.4)  # matrix outline, matrix coordinates (cad/test_board.py)
KEEPOUT_TOP, KEEPOUT_BOTTOM = 15.0, 118.0  # matrix y: connector band above, polymer caps below (spec section 5)


@functools.cache
def board():
    import pcbnew
    return pcbnew.LoadBoard(str(PCB))


def mm(v):
    import pcbnew
    return pcbnew.ToMM(v)


def courtyard(ref):
    import pcbnew
    bb = board().FindFootprintByReference(ref).GetCourtyard(pcbnew.F_CrtYd).BBox()
    return mm(bb.GetLeft()), mm(bb.GetTop()), mm(bb.GetRight()), mm(bb.GetBottom())


def close(a, b, tol=0.1):
    return abs(a - b) <= tol


def test_outline_and_envelope():
    import layout
    bb = board().GetBoardEdgesBoundingBox()
    got = [mm(v) for v in (bb.GetLeft(), bb.GetTop(), bb.GetRight(), bb.GetBottom())]
    assert all(close(g, w) for g, w in zip(got, (0, 0, W, H))), got
    assert board().GetCopperLayerCount() == 4
    # mapped onto the matrix back (x mirrored): inside the outline, clear of the keep-out bands
    x0, x1 = layout.MATRIX_X0 - W, layout.MATRIX_X0
    y0, y1 = layout.MATRIX_Y0, layout.MATRIX_Y0 + H
    assert MATRIX[0] <= x0 and x1 <= MATRIX[2], (x0, x1)
    assert KEEPOUT_TOP <= y0 and y1 <= KEEPOUT_BOTTOM, (y0, y1)


def test_mounting_holes_match_spec():
    # The back shell is designed from the spec's coordinates: they must be the board's.
    line = re.search(r"Three M2 holes[^\n]*", (HERE.parents[1] / "docs/pdb-spec.md").read_text()).group()
    spec = {(float(x), float(y)) for x, y in re.findall(r"\(([\d.]+), ([\d.]+)\)", line)}
    holes = {(mm(fp.GetPosition().x), mm(fp.GetPosition().y)) for fp in board().GetFootprints()
             if fp.GetReference().startswith("H")}
    assert holes == spec, (holes, spec)


def test_parts_on_top_side():
    flipped = [fp.GetReference() for fp in board().GetFootprints() if fp.IsFlipped()]
    assert not flipped, flipped


def test_connectors_on_their_edges():
    # Spec section 5: USB-C and J2 on the top edge, buttons on a side edge, microSD on an edge.
    assert close(courtyard("J2")[1], 0, 0.2), "J2's mating face must sit on the top edge"
    assert courtyard("J3")[1] < 0 < courtyard("J3")[3], "USB-C must overhang the top edge"
    assert courtyard("J1")[1] < 5 and courtyard("J1")[2] > W - 3, "J1 near the top-right corner"
    assert close(courtyard("J4")[3], H, 0.2), "microSD opening on the bottom edge"
    for ref in ("SW1", "SW2", "SW3", "J5"):
        assert courtyard(ref)[0] < 0.5, f"{ref} must sit on the left edge"
    assert courtyard("U1")[2] > W - 0.5, "ESP32 antenna on the right edge"


def test_buttons_push_from_the_edge():
    # Alps SKRTLAE010 land pattern: the plunger is on the anchor-pad side and sticks out over the
    # board edge; no copper under it (2 x 1.2 mm between the anchor pads).
    import pcbnew
    for ref in ("SW1", "SW2", "SW3"):
        fp = board().FindFootprintByReference(ref)
        shapes = [g for g in fp.GraphicalItems() if g.GetLayer() == pcbnew.F_Fab and isinstance(g, pcbnew.PCB_SHAPE)]
        assert min(mm(g.GetBoundingBox().GetLeft()) for g in shapes) < 0, f"{ref}: plunger must overhang the left edge"
        y = mm(fp.GetPosition().y)
        under = pcbnew.BOX2I(pcbnew.VECTOR2I_MM(0.3, y - 1.0), pcbnew.VECTOR2I_MM(1.2, 2.0))
        for z in board().Zones():
            if z.IsOnLayer(pcbnew.F_Cu) and not z.GetIsRuleArea():
                poly = z.GetFilledPolysList(pcbnew.F_Cu)
                hit = [(x, yy) for x in (0.4, 0.9, 1.4) for yy in (y - 0.9, y, y + 0.9)
                       if poly.Contains(pcbnew.VECTOR2I_MM(x, yy))]
                assert not hit, f"{ref}: {z.GetNetname()} copper under the plunger at {hit}"
        tracks = [t for t in board().GetTracks() if t.IsOnLayer(pcbnew.F_Cu) and t.GetBoundingBox().Intersects(under)]
        assert not tracks, f"{ref}: track or via under the plunger"


def test_matrix_connector_pads():
    # The pads, not just the symbol pins, carry the spec's nets.
    for ref, want in (("J2", {str(n): "GND" if n % 2 else "+5V" for n in range(1, 11)}),
                      ("J1", {str(n): f"DATA{9 - n}" for n in range(1, 9)})):
        got = {p.GetNumber(): p.GetNetname() for p in board().FindFootprintByReference(ref).Pads()
               if p.GetNumber() in want}
        assert got == want, (ref, got)


def test_drc():
    with tempfile.TemporaryDirectory() as tmp:
        rpt = pathlib.Path(tmp, "drc.rpt")
        kicad("pcb", "drc", "--schematic-parity", "--severity-all", "-o", rpt, PCB)
        report = rpt.read_text()
    assert "Found 0 unconnected pads" in report, re.search(r"Found \d+ unconnected pads", report).group()
    assert "Found 0 Footprint errors" in report, report  # the report's schematic parity section
    errors = re.findall(r"^(\[\w+\]: .*)\n.*; error$", report, re.MULTILINE)
    assert not errors, "\n".join(errors[:20])


def test_fab_outputs():
    # Gerbers for all 4 copper layers; JLC BOM and CPL agree part for part, every part has its LCSC number.
    import csv
    import sys
    sys.path.insert(0, str(HERE.parent))
    from export_fab import export
    with tempfile.TemporaryDirectory() as tmp:
        export(tmp, PCB)
        files = {p.name for p in pathlib.Path(tmp).rglob("*") if p.is_file()}
        bom = list(csv.DictReader(pathlib.Path(tmp, "pdb-bom-jlc.csv").read_text().splitlines()))
        cpl = {r["Designator"]: (float(r["Mid X"][:-2]), float(r["Mid Y"][:-2]), float(r["Rotation"]))
               for r in csv.DictReader(pathlib.Path(tmp, "pdb-cpl-jlc.csv").read_text().splitlines())}
    for layer in ("F_Cu", "In1_Cu", "In2_Cu", "B_Cu", "F_Mask", "F_Paste", "Edge_Cuts"):
        assert any(f"-{layer}." in f for f in files), layer
    want = {p.fields["LCSC"] for p in design.PARTS if "LCSC" in p.fields}
    assert {r["LCSC Part #"] for r in bom} == want
    placed = {ref for r in bom for ref in r["Designator"].split(",")}
    assert placed == set(cpl) == {p.ref for p in design.PARTS if not p.ref.startswith("#")}, placed ^ set(cpl)
    # One part of each kind, as JLC's own footprint for it sits on our pads (ADR 0004): x, y, angle.
    # C54: JLC's pad 1 (+) is on the other end. J6, U1, J3: JLC's origin is not KiCad's.
    jlc = {
        "U10": (34.0, -46.5, 0), "U2": (5.0, -28.0, 0), "U9": (18.0, -73.0, 0), "L2": (45.5, -31.5, 90),
        "D1": (4.5, -20.0, 0), "D3": (8.0, -35.4, 90), "D4": (40.4, -51.6, 270), "C47": (58.5, -50.0, 90),
        "C54": (24.5, -21.5, 0), "Q3": (4.0, -36.0, 180), "D2": (9.2, -10.6, 180), "U3": (4.0, -10.6, 270),
        "U4": (12.0, -62.5, 270), "U5": (40.6, -21.5, 90), "U6": (52.7, -41.0, 270), "Q1": (13.0, -26.55, 0),
        "U8": (10.5, -72.922, 270), "J6": (51.0, -89.5, 0), "U1": (48.015, -68.4, 270),
        "J3": (6.2, -4.408, 180), "J4": (27.925, -85.895, 0), "J5": (3.462, -86.0, 270),
        "SW1": (1.725, -62.0, 270), "J1": (59.305, -12.5, 270), "J2": (32.38, -15.45, 180),
    }
    for ref, at in jlc.items():
        assert all(close(a, b, 0.002) for a, b in zip(cpl[ref], at)), (ref, cpl[ref])


if __name__ == "__main__":
    for name, test in list(globals().items()):
        if name.startswith("test_"):
            test()
            print("ok", name)
