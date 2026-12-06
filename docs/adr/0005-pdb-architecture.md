# ADR 0005: PDB (controller/power board) architecture

- Status: Accepted
- Date: 2026-11-09

## Context

The matrix board is ordered. It takes 5 V on J2 (JST VH 10-pin, 5 × 5 V and
5 × GND) and 8 data lanes on J1 (CLIK-Mate 8-pin). Each lane is buffered on the
matrix by a 74AHCT1G125, so 3.3 V logic is enough to drive it. Full white is
38 A at 5 V.

The power source is a UGREEN Nexode 145 W 25000 mAh bank, and three are on
hand. Its USB-C1 port delivers up to 140 W through PD 3.1 EPR (28 V × 5 A).
USB-C2 tops out at 65 W.

The README planned a separate controller/power board, to keep USB, PD and MCU
iteration away from the expensive LED board.

## Decision

- **One board, the PDB:** the USB-C PD sink, the 5 V buck, the 3.3 V rail, the
  ESP32-S3 and the peripherals: buttons, microSD, I²S mic, light sensor,
  temperature and power monitoring, and an expansion port. No level shifters,
  because the matrix already buffers the lanes.
- **Mounted on the badge back** over the LED field, with short J1/J2 cables.
  The long cable up the lanyard is USB-C at up to 28 V, so it carries 5 A
  instead of 25 A at 5 V.
- **The input uses the bank's full port:**
  - A PD 3.1 EPR sink up to 28 V × 5 A, with fallbacks down to 9 V.
  - A 2-phase buck to 5 V rated for a 26 A peak.
  - 5 V-only sources run the MCU only.
- **The firmware owns the power limit:**
  - The budget comes from the negotiated contract.
  - It is corrected by an INA226 on the 5 V rail.
  - It is derated by temperature. The sustained cap is set from thermal
    measurements, not from the bank's 140 W.

Details, pin budget and candidate parts: [docs/pdb-spec.md](../pdb-spec.md).

## Consequences

- Using all 140 W needs a 240 W (EPR) USB-C cable. A 100 W cable limits the
  board to about 18 A, a 60 W cable to about 11 A.
- About 8–10 W of buck loss at full load sits against the wearer. That needs
  copper area, temperature sensing and derating.
- The ESP32-S3's 31 free GPIOs are fully allocated. Further features need an
  I²C expander or the expansion port.
- A light sensor on a back-mounted board can't see the room. It needs a
  forward-facing spot (an open question in the spec).
- The matrix has no mounting holes besides the lanyard holes, so the PDB is
  held by a 3D-printed back shell designed with it.
