# ADR 0007: Active cooling and the enclosure stack

- Status: Proposed
- Date: 2026-12-14

## Context

The first matrix bring-up ran the board from a bench supply and an ESP32 dev
board. At about 20 W the board got very warm. The XL-1010 LEDs are rated to
+85 °C (JLC parts data for C5349953), and their quiescent current is 0.35 mA,
so about 0.9 A of the draw is idle. ADR 0005 expected the sustained power cap
to come from thermal measurements; [the PDB spec](../pdb-spec.md) estimates
10–15 W for a 30 K rise without a fan.

A blower fan from a MacBook Pro 14" (A2442) holds the matrix at a steady 45 °C
on the test patterns. It runs straight from 5 V, draws 2 W, and is fairly quiet.
It is 68 × 65 × 5 mm with a 35 mm inlet on one face and an outlet on one edge.

The PDB spec planned a 3D-printed back shell holding the PDB about 1.5 mm
behind the matrix. The badge still hangs from a lanyard, so its back lies
against clothing, and it has no front window. The matrix has a row of 5.8 mm
polymer caps along its bottom edge on both sides (C650–C659). The PDB covers
65 of the matrix's 71 mm width and 95 of its 150 mm height.

## Options considered

1. **Fan between the matrix and the PDB, pulling air down the board** through
   a 3 mm gap in front of its inlet. The channel is the fan's only intake, so
   the inlet is starved. Rejected.
2. **Fan below the display, inlet behind a front grille**, blowing up the back
   of the matrix. Free intake and a simple air path, but the badge grows to
   about 240 mm tall. Rejected for size.
3. **Fan behind the PDB, pushing air along the board.** Chosen.

## Decision

- **Active cooling with one blower fan** that pushes fresh air along the back
  of the matrix.
- **The fan sits behind the PDB's lower half** (matrix y 64–129), behind J6,
  the PDB's 8.5 mm pin header, with its inlet facing back. The PDB stays where
  the spec put it, 4 mm behind the matrix.
- **Stack, front to back:**
  - a front ring over the board edge, no window; the front caps stay on show
    for the DIY look,
  - the matrix board,
  - a 4 mm channel (the PDB's pin tails reach about 1.8 mm into it),
  - the PDB, parts facing back,
  - the fan,
  - a 5 mm intake space,
  - the fan cover, a separate printed plate with a grille.
- **Air path, a U:**
  - The fan draws fresh air through slots in both side walls and through the
    cover's grille. The side slots keep it breathing when the back lies
    against clothing.
  - It blows out of its top edge, up through the space behind the PDB, past
    the PDB's parts, which get cooled first.
  - A rounded corner between the back wall and the top wall turns the air
    forward over the PDB's top edge into the channel.
  - The air runs down the back of the whole matrix and leaves through the
    bottom wall.
  - Rails along the PDB's edges close the channel's sides. Without them the
    air would cut across through the 3.3 mm gaps beside the PDB and skip the
    matrix.
  - A wall below the PDB keeps the two legs of the U apart. The fan's pocket
    is closed above and below the intake space and beside the fan, so outlet
    air can't come back round to the inlet.
- **PDB mounting:**
  - H1 stands on the back wall.
  - H2 and H3 sit over the fan, so they hang from the left wall and the wall
    below the PDB, and the fan rests against them. They need print supports.
  - The fan goes in from the back, and the cover holds it with 2 M2 screws.
- **Lanyard:** one ear on the enclosure. The matrix's own eyelets are not used,
  because the USB-C plug path runs where the right one is.
- **Starting model:** `cad/enclosure/enclosure.py` writes a STEP file with the
  printed parts, reference blocks (matrix board with its caps, PDB with its
  inductors and J6) and the real fan, `fan.step`, drawn in Onshape. The fan
  sits in a plate cut to its outline, which seals the gaps round its curved
  housing. `export_boards.py` exports both boards from KiCad with their 3D
  models in the same place and checks them against the shell and the fan.
  Both scripts fail or report when parts overlap. The model is a starting
  point for editing in Onshape.

## Consequences

- The badge is about 76 × 170 × 30 mm; the front caps stand 4.6 mm proud of
  the ring.
- The PDB sits about 5 mm behind the matrix, close to the spec's 1.5 mm gap, so
  the J1 and J2 cables keep their planned lengths. J2's cable turns round in a
  10 mm space above the board, which may be tight for AWG18.
- Printed parts: shell, front ring, fan cover, and three loose button pins.
  The PDB's side buttons sit about 3 mm inside the right wall, too deep to
  reach through its holes, so a pin in each hole presses them; a flange
  inside keeps each pin in (2026-12-21).
- The laptop has two fans, mirror images of each other. The shell and the
  fan cover come in a version for each (`enclosure_left_fan.step` for the
  left one); the ring and the pins fit both, and both versions are checked
  (2026-12-21).
- The fan needs 2 W. Powered from the 5 V pin on the PDB's expansion header,
  it is off whenever the LED rail is off.
- The fan needs a capacitor at its connector. Bare, it put spikes of about
  ±100 mV on the 5 V rail (110 mV of ripple against 10 mV without it);
  with 100 µF across its supply wires the rail is back at under 10 mV.
  Measured on 2026-12-19, see `docs/pdb-bringup-u2.md`, "Lane 1". The
  matrix must not be lit without the fan: it passes 60 °C quickly.
- Warm air leaves at the bottom, away from the wearer's face. Intake and
  exhaust are both at the bottom end, so some exhaust may be drawn back in.
- The top is the turning space and has no vents. The USB-C opening in the
  top wall passes the plug's overmould; once the plug is in, a printed gland
  slides onto the cable and fills the opening, with a slot for the cable
  (printed for 4.0, 4.5 and 5.0 mm cables) (2026-12-22).
- The sustained power cap should now come from measurements with the fan
  running, in the enclosure.
- Second print round (2026-12-22), from the first prints:
  - The matrix's two 5 mm lanyard eyelets let the channel's air out at the
    front. The front ring has a disc over each, covering its pad and vias, with
    a plug in the hole.
  - The bottom vents had a shelf above them, the front wall over the bottom
    room, that stood in the air; pulling out its supports broke the vents'
    bars. A solid wedge with a 45° underside now fills it, holds the board's
    bottom edge and turns the air to eight vents with pointed tops, which
    replace the microSD hole too. The board's side ledges, the rails beside the
    PDB (except over the button pins) and the front wall beside the board's
    bottom corners are 45° underneath or solid, so none of them needs supports.
  - The side intake slots and the button holes have pointed tops. Their
    supports stood on the bed up to 9 mm outside the shell, which kept the
    shells from sharing a plate with the other parts. Ten slots a side with
    2 mm bars replace eight square ones; the open area is 3 % smaller.
  - H1's post stood alone on the back wall. It has a flared foot and a web to
    the left wall as wide as the post (a thin strut was tried first); the webs
    of H2 and H3 grew from 3 mm to the post's 6 mm. H1's web stands across the
    air going up beside the left wall, over 8 mm of the 72 mm width.
  - Screws are M2 throughout, the size of the PDB's holes: 1.8 mm pilot holes
    in bosses 6 mm across (the ring's columns 5.6 mm), 2.5 mm clearance holes.
    The fan cover's screws moved 2.4 mm out from the opening and have bosses;
    the cover grew to match along its length. Across, it is 1 mm narrower each
    side than the front ring's opening, so it prints inside a ring and both
    badges fit on one plate (`plate.py`). That leaves it 0.1 mm short of the
    back opening's edges, where only fresh air can come in.
  - Print settings: 0.12 mm layers, 210 °C, flow 1.18 (20 % over the
    calibrated 0.98) against the wall separation of the first prints. The hole
    sizes above allow for the over-extrusion.
- The microSD card sits deep inside. The outer hole for it was in a place
  where it was no use, and the Qwiic hole had nothing to connect, so both are
  gone; the badge comes apart to change the card (2026-12-22).
