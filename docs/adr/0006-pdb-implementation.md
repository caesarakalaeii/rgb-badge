# ADR 0006: PDB implementation (schematic, parts, layout)

- Status: Accepted
- Date: 2026-11-09

## Context

[ADR 0005](0005-pdb-architecture.md) and [docs/pdb-spec.md](../pdb-spec.md)
fix the PDB's architecture and list candidate parts. Turning them into a
schematic and a board, with every part checked against its datasheet and JLC's
stock, showed that some candidates and one spec rule don't hold:

- **No TVS can protect every part on VBUS.** The spec says every part on VBUS
  must survive the TVS clamp. But the AP33772S's ISENP and VOUT pins are rated
  31 V absolute maximum, and a TVS that stays off at 29.4 V (EPR 28 V + 5 %)
  breaks down at 31.1 V or more. Diodes' own evaluation board has no VBUS TVS.
- **The LMR51430 (3.3 V candidate) is rated 38 V absolute maximum,** below the
  SMBJ28A's 45.4 V clamp at full surge current.
- **The AP33772S's INT pin is a 5 V push-pull, active-high output.** It can
  neither drive the ESP32-S3 directly nor share the open-drain IRQ line.
- **The AP33772S closes the VBUS switch on the first contract, 5 V by
  default.** So the switch does not keep the buck off VBUS by itself.
- **Every GPIO is taken.** The LM5143's power-good and the microSD card
  detect have nowhere to go.
- The user asked for an IMU on 2026-11-09.

## Decision

**Source of truth.** `cad/pdb/design.py` lists every part, its LCSC number
and its pin nets. Scripts generate the rest:
- `gen_schematic.py` draws the hierarchical schematic.
- `gen_pcb.py` builds the board from the schematic's netlist.
- `route.py` routes the signals with Freerouting.
- `test_pdb.py` checks the KiCad netlist against `design.py` and against the
  spec's tables, and checks ERC, DRC with schematic parity, and the layout.

The project carries its own symbol and footprint library (`pdb.kicad_sym`,
`pdb.pretty/`, built by `build_lib.py`), so it opens without any global
library setup. Footprints come from the KiCad libraries where one matches the
part; the WSLP3921 shunt and the APS1010 inductor are drawn from their
datasheets.

**Power input**
- **TVS: SMBJ28A** (standoff 28 V, breakdown 31.1–35.8 V). It protects the
  65 V LM5143, the 40 V buck MOSFETs and the 60 V VBUS switch at realistic
  hot-plug and ESD currents, where it clamps near its breakdown voltage. The
  AP33772S's 31 V pins rely on their own margin; this is accepted as the
  vendor does.
- **3.3 V: LMR36520** (4.2–65 V, 2 A) instead of the LMR51430.
- **VBUS switch:** two BSC0702LS (60 V) back to back with a common source,
  6.2 kΩ gate resistor and a 15 V gate-source Zener. A 5 mΩ shunt feeds the
  AP33772S's current sense.
- **LED rail stays off at boot.** The buck's EN is held low by the ESP32's
  GPIO45 pull-down, independent of the VBUS switch. The firmware enables it
  after a contract of 9 V or more.
- **Type-C capacitance limits:** at most 10 µF before the switch, at most
  100 µF after it. Ceramics only before the switch.

**5 V buck:** LM5143 in interleaved mode at 248 kHz.
- Inductors: 3.3 µH COILANK APS1010 per phase.
- Current sense: inductor DCR.
- MOSFETs: BSC059N04LS6 high side, BSC014N04LSI low side.
- Output capacitors: 6 × 47 µF ceramic plus 2 × 330 µF POSCAP.
- Modelled efficiency: 95–96 % at 10–26 A from 28 V.

**Peripherals**
- **Shared IRQ:** open-drain, active low. On it:
  - the AP33772S, through a 2N7002;
  - the INA226 (0x41, so it does not collide with common Qwiic add-ons at
    0x40);
  - both TMP102s (0x48 / 0x49);
  - a new LSM6DS3TR-C IMU (0x6A). Its INT1 is push-pull until the firmware
    makes it open-drain, so a 1 kΩ series resistor limits any contention
    before then.
- **Light sensor:** not on the PDB. Spec option (a): a forward-facing
  sensor on the Qwiic port.
- **microSD:** Hirose DM3AT push-push socket, card detect unconnected.
- **Buttons:** Alps SKRTLAE010 side-actuated switches on the left edge.
- **Expansion header:** through-hole 2.54 mm, 2×8.
- **USB-C:** GCT USB4105-GF-A (5 A, 48 V rated). ESD protection is a
  PESD36VS2UT on CC1/CC2 and a USBLC6-2SC6 on D+/D−.

**Layout**
- **Board:** 65 × 95 mm, 4 layers. The PDB's top-left corner sits at matrix
  (69.33, 19.0); x is mirrored, because the PDB faces away from the matrix.
- **Layers:**
  - F.Cu: parts, signals and power pours.
  - In1: solid GND.
  - In2: power pours (VBUS, VIN, V5_BUCK, +5V) and GND.
  - B.Cu: signals and GND.
- **Parts:** all on the top side. J2 and J6 are through-hole.
- **Fabrication (JLCPCB, ordered 2026-12-06):** 1.6 mm, black, ENIG, 1 oz
  outer and 1 oz inner copper, plugged vias, 5 boards assembled.
  - ENIG gives the 0.5 mm-pitch QFNs and the LGA microphone and IMU flat pads.
  - JLC's default inner copper is 0.5 oz. 1 oz halves the resistance of In2's
    power pours, which share the 26 A output path.
  - The CPL carries the placement corrections of
    [ADR 0004](0004-jlcpcb-assembly-files.md).
- **Top edge:** USB-C on the left, J2 in the centre with its mating face on
  the edge, J1 on the right.
- **Left column:** the PD stage and the 3.3 V buck.
- **Centre:** the buck. Its 26 A output runs from the inductors over a
  V5_BUCK pour, through the 1 mΩ shunt, into a +5V band along J2's pins on
  F.Cu, In2 and B.Cu.
- **Bottom:** the ESP32-S3 module with its antenna at the right edge, the
  microSD socket on the bottom edge, buttons and Qwiic on the left edge, and
  the expansion header.

## Consequences

- The spec's "every part on VBUS survives the TVS clamp" rule is relaxed for
  the AP33772S. If a board dies at hot-plug, this is the first suspect.
- PG and card detect are invisible to the firmware. It reads the 5 V rail
  from the INA226, and detects the card by trying to mount it.
- The firmware must:
  - make the IMU's INT1 open-drain, active low before enabling its
    interrupts;
  - poll every IRQ source on an interrupt.
- The ESP32 antenna sits about 4 mm above the matrix's ground planes. Wi-Fi
  range must be measured on the first boards; the WROOM-1U with an external
  antenna is the fallback.
- **Matrix-side clearance:** J2's and J6's through-hole leads stick out on
  the side facing the matrix, so the back shell's standoffs must leave room
  for them as well as for the 1.5 mm gap.
- **Parts to watch:**
  - The CLIK-Mate header J1 (C587927) had 131 in stock at JLC on
    2026-11-09 and 71 on 2026-12-06.
  - The AP33772S (C50341643) had 16 in stock on 2026-12-06.
  - The LM5143 had 667 in stock on 2026-12-06. JLC lists it as
    LM5143QRHARQ1; TI's datasheet only lists LM5143QRWGRQ1. JLC's footprint
    for it has TI's 3.3 mm exposed pad and fits ours pad for pad.
- Editing `design.py` and re-running the scripts regenerates the schematic;
  manual edits to it would be lost. The board is no longer regenerated (see
  Routing below): schematic changes reach it through KiCad's "Update PCB from
  Schematic".
- **Routing (2026-11-10).**
  - Freerouting left 27 connections. Most were at the LM5143: the Power
    (0.5 mm) and Gate (0.4 mm) track widths plus clearance don't fit between
    0.5 mm-pitch QFN pins, and Freerouting can't neck a track down at a pad.
  - A scripted hand pass routed the rest. It also fixed three defects the
    autorouter had left:
    - The AP33772S's exposed pad and pin 3 had no ground connection; they
      now have three vias to In1.
    - The Q1/Q2 gate track ran between the two source rows and split the
      common-source copper that carries the full VBUS current; it now runs
      round Q1's gate end.
    - The LM5143's exposed pad reached ground only through one track; it now
      has four vias to In1.
  - In2 carries a few signals through its GND areas: VBUS down the left edge
    to U4 and U2, R11's VIN sense, BTN1, and the expansion header's +5V.
  - **BUCK_RES (U10 pin 32 to C29)** had no way out under the net-class
    rules: pin 32's only exit ran between pin 33's GND via and the EN via,
    0.3 mm apart. Two changes freed it:
    - C28 and C29 swapped places, so RES runs straight up to C29. C28, the
      VDDA bypass, is now fed from pin 36 (VDDA) instead of from pin 34
      (MODE).
    - DEMB (pin 33) and AGND (pin 35) share one GND via above MODE. EN's
      B.Cu run moved up 0.28 mm to make room for it.
  - **+5V to J6 pin 2** runs 85 mm on In2: up the left edge past the PD
    stage and into the In2 +5V pour. It is 0.4 mm wide, not the Power
    class's 0.5 mm, because 0.5 mm doesn't fit between the left column's
    vias. No other path exists without cutting into a pour: the VIN pour
    on In2 and J1's data lines on B.Cu block the middle and the right. The
    track is about 0.1 Ω with the 1 oz inner copper ordered, so about 50 mV
    drop at 0.5 A. That is fine for add-on boards, which mostly use the
    3.3 V pin.
  - **The board is now maintained in KiCad, not regenerated:** `gen_pcb.py`
    and `route.py` would discard the hand routing. `layout.py` still matches
    the board's placement.
- **Buttons turned round (2026-12-06).** The first placement had the three
  SKRTLAE010 switches the wrong way: terminals at the board edge, plungers
  pointing into the board. It was caught in JLC's placement preview before
  the order was paid.
  - Alps's land pattern puts the plunger on the side of the two anchor pads,
    with the board edge at the anchor pads' outer end and no copper under
    the plunger (2 × 1.2 mm between the anchor pads).
  - The switches now sit at x = 1.8 mm, turned 180°. The anchor pads end
    0.3 mm from the edge (the copper-to-edge rule), so the plunger sticks out
    0.24 mm; Alps's drawing gives 0.54 mm with pads up to the edge. Travel is
    0.2 mm, so the shell's button caps need a nub that reaches the plunger.
  - Each switch has an F.Cu rule area under its plunger: no pour, tracks or
    vias.
  - BTN1–3 and the switches' GND vias were re-routed, and SCL's via by SW1
    moved up 1 mm, clear of the anchor pad.
  - `test_buttons_push_from_the_edge` checks the direction and the
    copper-free area. The older check only asked for the courtyard to touch
    the edge, which the wrong placement also passed.
