# ADR 0004: JLCPCB assembly files

- Status: Accepted
- Date: 2026-10-30

## Context

JLCPCB was quoted as a second source for the 5-board turnkey order, and on
2026-11-09 it got the order. JLC quoted €776.17 including components. After
review, PCBWay quoted $1,844.80, or $1,544.80 with a $300 sponsorship
discount. JLC's assembly flow differs from PCBWay's in three ways:

- The BOM is matched by LCSC part number. Several designed parts can't be
  placed there:
  - The C&C polymer caps are not stocked.
  - RCT02100KFLF (C173682) has no placement model.
  - J1 (C587927) is placeable, but JLC unticks it on every upload because it
    carries a hard-to-place fee.
- JLC places its own model of each part at the CPL position and angle.
  KiCad's centroid uses footprint origins and angles that don't always match
  those models. JLC's preview showed:
  - U1 and U2–U9 turned 90°.
  - J2 four pins off its pads, because KiCad's origin is pin 1.
  - The polymer cap substitute (C19270701) reversed. Its pads lined up, but
    JLC's engineer asked us to confirm polarity on 2026-11-11, and the bottom
    render put the + terminal on the GND pad. JLC's corrected renders
    (2026-11-12) show + on pad 1 on both sides.
- JLC reads bottom-side angles as seen from below. The 45° back-side 0603 caps
  showed up 90° off.

## Decision

`cad/export_fab.py` writes `led_bage-bom-jlc.csv` and `led_bage-cpl-jlc.csv`
next to the vendor-neutral BOM and centroid.

**BOM.** The BOM maps each MPN to an LCSC part. Where JLC can't place the
designed part, a stocked equivalent stands in:

| Designed part | JLC part |
|---|---|
| CSH0605-101M1CT | JBLM2101M016C058RTM (C19270701): 100 µF 16 V polymer, 6.3 × 5.8 mm |
| RCT02330RFLF | basic part C25104 |
| RCT02100KFLF | basic part C25741 |
| RCT0210KFLF | basic part C25744 |

The schematic keeps the designed MPNs, so the PCBWay BOM is unchanged.

Designator cells are split at 2000 characters. JLC states a 2048-character
cap, but it rejected a file with 2045–2048-character cells.

**CPL.**
- Bottom-side angle = 180° − KiCad angle.
- Per-footprint corrections:
  - SOT-23-5: −90°.
  - PowerPAK SO-8 (U1): −90°.
  - JST VH (J2): origin moved from pin 1 to the middle of the pin row.
  - Molex CLIK-Mate (J1): +180°, and the origin moved 0.175 mm to the middle
    of the pads.
  - Polymer caps (C_Elec 6.3 × 5.4, C650–C659): +180°, so the + terminal sits
    on pad 1 (VDD_S). This applies to both sides, because the offset belongs to
    JLC's model of the part. U2–U9 and J1 render correctly in the same bottom
    view, which confirms the bottom-side rule.

All corrections were read off JLC's placement preview. `cad/test_board.py`
pins the resulting placement of one part of each kind.

**PDB (2026-12-06).** The PDB has 33 footprints, too many to read off the
preview by eye. Its corrections were computed instead:

- The preview loads JLC's own footprint for every LCSC part (the responses of
  `/api/components/searchByNumbers` and `searchByUuids`, captured from the
  placement step). Each holds the pads' numbers and positions around the
  footprint's origin, which is the point JLC puts at the CPL position.
- Each KiCad footprint was fitted onto JLC's, pad for pad: the turn and the
  origin offset that land every JLC pad on the KiCad pad with the same number.
  The fit reproduces the J1 and J2 corrections above, which the preview had
  confirmed for the matrix.
- Result:
  - −90°: SOT-23-6, SOT-563, MSOP-10, HTSOP-8, TDSON-8, the ICS-43434
    microphone and the 2×8 pin header.
  - 180°: SOT-23, and the 7343 polymer caps (C54, C55), whose pad 1 (+) is on
    the other end in JLC's footprint.
  - Origin moved, no turn: the ESP32-S3 module (0.635 mm), the USB-C socket
    (1.308 mm), the microSD socket, the Qwiic header and the buttons. The pin
    header's origin moves from pin 1 to its middle.
  - Everything else matches as it is, including both QFNs, the IMU, the
    diodes and the electrolytic cap.
- Polarity of the two-pad parts was read from each footprint's + and − marks
  and checked against the pad-1 net.
- A fresh upload of the corrected CPL was then checked in the preview: every
  part sits on its pads, and every pin-1 dot and polarity mark matches the
  board's silkscreen. `cad/pdb/test_pdb.py` pins one part of each kind.
- D2 (PESD36VS2UT) was first listed as C3706373, which has no footprint in
  JLC's library: the preview drew a placeholder. It now uses C85381, the same
  Nexperia part's reel listing, which has one and takes the SOT-23
  correction.

## Consequences

- A new footprint, or a part moved to the other side, needs a look in JLC's
  preview. If its model is off, it needs a `JLC_FIX` entry.
- `JLC_FIX` is keyed by KiCad footprint, but JLC's footprint belongs to the
  LCSC part. A second part on the same KiCad footprint needs its own check.
  The PDB's three TDSON-8 parts differ only in origin, by under 0.06 mm.
- JLC unticks J1, the USB-C socket and the microphone on every PDB upload,
  because it flags them as hard to place. They must be ticked again by hand.
- For polarized two-terminal parts, aligned pads prove nothing, because a 180°
  error lines up just as well. Check JLC's + mark against the pad-1 net.
- After each BOM/CPL upload, J1 and the LED rows (flagged "multiple types")
  must be ticked again by hand.
- The polymer cap substitute is 0.4 mm taller than the designed part.
