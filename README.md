# Ultra-High-Density RGB Matrix Badge

A wearable RGB matrix badge featuring 2560 individually addressable LEDs on a 71 × 150 mm board with a 62.5 × 104 mm portrait display area.

## Project Overview

This project implements an ultra-dense LED matrix badge designed for human viewing (not camera-optimized) with parallel data lanes to achieve smooth 60+ FPS refresh rates. The design uses a two-board architecture separating the dense LED matrix from controller/power electronics for improved manufacturability and maintainability.

### Key Specifications

| Parameter | Value |
|-----------|-------|
| Display Area | 62.5 mm × 104 mm (portrait) |
| Resolution | 40 × 64 pixels (2560 total) |
| Board Size | 71 mm × 150 mm, 5 mm corner radius |
| Pixel Pitch | 1.5625 mm (X) × 1.625 mm (Y) |
| Target Refresh Rate | 60+ FPS |
| Power Source | USB-C PD Powerbank |
| Quantity | ~10 boards |
| PCB Tool | KiCad |

### Resolution Preview

A quick browser-based mockup of the 40 × 64 LED grid lives in [`mockup/`](mockup/). It cycles through 11 test animations (rainbow, plasma, sparkle, scrolling text, rings, matrix rain, A* snake, thumbs-up, pride flag, a multi-scene cat, and a video-driven Bad Apple) so you can sanity-check what 2560 LEDs at this pitch can actually display before writing firmware.

Run from the repo root:

```bash
python3 -m http.server -d mockup 8000
# then open http://localhost:8000/
```

Cycle with `←` / `→` arrow keys or the on-screen buttons; `space` pauses.

### Development Environment

`nix develop` provides KiCad (with `import pcbnew` working from plain Python), PlatformIO, ffmpeg and the linters. `nix flake show` lists the available commands.

Board layout changes are scripted in `cad/` and checked end to end (outline, lanyard holes, power-entry wiring, silkscreen art, fab minimums, fab outputs, JLCPCB assembly files, DRC with schematic parity) by:

```bash
python3 cad/test_board.py
```

Fab outputs (6-layer Gerbers + drill and their zip, BOM, centroid, and the JLCPCB BOM/CPL with LCSC parts and placement corrections, [ADR 0004](docs/adr/0004-jlcpcb-assembly-files.md)) are regenerated into `cad/fab/` by:

```bash
python3 cad/export_fab.py
```

Design decisions are recorded in [`docs/adr/`](docs/adr/).

## Hardware Architecture

### Two-Board Design

#### 1. Matrix PCB (`cad/led_bage.*`)

![Matrix PCB layout: 71 × 150 mm board, lanyard holes and J2 in the top band, LED field, bulk caps along the bottom](docs/images/matrix-pcb-layout.png)

- Dense 64×40 LED array, 8 chains of 320 LEDs (refs `DA1`..`DH320`)
- 6-layer stackup: F.Cu | GND | VDD_S | VDD_S | GND | B.Cu, two fanout vias per LED
- Input protection on board: reverse-polarity P-FET (Si7145DP, drain on the input) + SMBJ6.0CA TVS, copper pours for the ~30 A input path ([ADR 0002](docs/adr/0002-reverse-polarity-power-entry.md))
- Connectors: J1 data (Molex CLIK-Mate 8-pin), J2 power (JST VH 10-pin, back side, cable exits the top edge)
- Rounded-rectangle outline with two 5 mm plated lanyard holes in a top band beside J2 ([ADR 0001](docs/adr/0001-board-outline-and-lanyard-mounting.md))
- Silkscreen artwork in the top-right corner (front view) of both sides, traced from `cad/art/front.png` / `back.png` (1-bit exports of the artist's PSD layers, canvas = board outline) by `cad/add_silkscreen_art.py`
- Design rules within PCBWay and JLCPCB standard capability: 0.1 mm track/space floor, data nets in a 0.1 mm `Data` netclass ([ADR 0003](docs/adr/0003-fab-design-rules.md))
- Optimized for minimal rework risk

A 100-LED sample board (`cad/led_bage_sample/`) has been fabricated as a reference.

#### 2. Controller/Power PCB (PDB)

Spec: [`docs/pdb-spec.md`](docs/pdb-spec.md), decisions: [ADR 0005](docs/adr/0005-pdb-architecture.md) (architecture), [ADR 0006](docs/adr/0006-pdb-implementation.md) (parts and layout).

- 65 × 95 mm, 4 layers, all parts on the top side; mounted on the badge back, short J1/J2 cables to the matrix
- USB-C PD 3.1 EPR sink up to 28 V × 5 A (140 W) via an AP33772S and a back-to-back N-FET VBUS switch, fallbacks to 9 V
- 2-phase LM5143 buck to 5 V, 26 A peak (248 kHz, inductor-DCR sensing); always-on LMR36520 3.3 V buck
- ESP32-S3-WROOM-1-N16R8 drives the 8 lanes directly (the matrix buffers them, no level shifters)
- 3 side buttons, push-push microSD, I²S microphone, LSM6DS3TR-C IMU, 2× TMP102, INA226 on the 5 V output, Qwiic (ambient light sensor goes there), 2×8 expansion header (LoRa etc.)
- Easy to iterate/upgrade without risking LED matrix

![PDB layout: USB-C, J2 and J1 along the top edge, PD stage on the left, 2-phase buck in the centre, ESP32-S3 with its antenna at the right edge, microSD and the expansion header along the bottom](docs/images/pdb-layout.png)

The PDB's schematic and placement are generated from one netlist file, `cad/pdb/design.py`. The routing was finished by hand after Freerouting, so `pdb.kicad_pcb` is now edited in KiCad and no longer regenerated: `gen_pcb.py` and `route.py` would discard the hand routing. Every connection is routed and DRC is clean apart from silkscreen warnings (see [ADR 0006](docs/adr/0006-pdb-implementation.md)).

```bash
python3 cad/pdb/build_lib.py      # project-local symbols/footprints (pdb.kicad_sym, pdb.pretty/)
python3 cad/pdb/gen_schematic.py  # hierarchical schematic, one sheet per block
python3 cad/pdb/gen_pcb.py        # (rebuilds the board: discards the hand routing) placement, power pours, via arrays
python3 cad/pdb/route.py          # (same) plane fanout vias, Freerouting (Java 25), then the GND fills
python3 cad/pdb/test_pdb.py       # netlist vs design.py and the spec, ERC, outline, edges, DRC + parity, fab files with JLC placement
python3 cad/pdb/jlc_stock.py      # (network) JLC stock of every part
python3 cad/export_fab.py cad/pdb/fab cad/pdb/pdb.kicad_pcb   # Gerbers, BOM, CPL
```

**Rationale:** Separating control from display allows safe iteration on USB/PD/MCU without risking the expensive, dense LED field.

## Component Selection

### LED: XINGLIGHT XL-1010RGBC-2812B

**Why this LED:**
- Cost: ~€0.03/pixel at volume (extremely competitive)
- Package: 1.0×1.0×0.8 mm (1010 SMD)
- Protocol: WS2812B-compatible (1-wire smart RGB)
- Supply: 3.5–5.5V (100% functional at 4.5–5.5V)
- PWM: ~1.0 kHz, 256 grayscale steps per channel
- Timing: ~1.2 µs per bit (~800 kbps class)

**Electrical Characteristics:**
- VDD: 3.5–5.5V (running at 5V)
- DIN VIH (min): 2.8V, VIL (max): 1.6V
- Current: 5.85 mA/channel → 17.6 mA/pixel at full white, measured on one lane of the first matrix on 2026-12-19 (the design assumed 5 mA and 15 mA)
- Full array theoretical max: 2560 × 17.6 mA = 45 A @ 5V (225W)

**Footprint Details:**
- 4× corner pads, 0.40 mm × 0.40 mm each
- Body-to-body clearance: ~0.56–0.63 mm at chosen pitch
- Minimal courtyard required for dense packing

### Microcontroller: ESP32-S3

**Selection criteria:**
- Sufficient GPIO for 8+ parallel data lanes
- DMA-capable for smooth LED updates
- Good headroom for complex animations
- 3.3V I/O (the matrix's 74AHCT1G125 lane buffers take 3.3V logic)
- Well-supported by Arduino/ESP-IDF ecosystems

### Power Architecture

#### Strategy: PD Negotiation → Buck Conversion

```
USB-C PD Powerbank (25000mAh, 145W class; USB-C1 up to 140W)
    ↓ (PD 3.1 EPR up to 28V × 5A, falls back to 20/15/12/9V)
2-phase Buck Converter
    ↓ (5V rail for LEDs, 26A peak)
LED Matrix (power capped in firmware)
    +
    ↓ (always-on 3.3V buck from VBUS)
ESP32-S3 + Logic
```

**PD Voltage Selection:**
- The highest contract the source offers, up to 28 V EPR (needs a 240 W cable)
- The firmware derives its 5 V power budget from the contract, corrected by an INA226 and derated by temperature
- 140 W is a peak: the sustained cap comes from thermal measurements on the first boards ([ADR 0005](docs/adr/0005-pdb-architecture.md))

**Rationale:**
- Reduces cable/connector current stress
- Provides stable 5V rail despite powerbank voltage
- Allows brightness capping in firmware to manage realistic power draw

## Data Distribution Architecture

### 8-Lane Parallel Design

**Mapping:**
- 8 data lanes, each driving 320 pixels
- Each lane: 8 rows × 40 columns, serpentine
- Lanes arranged as horizontal bands down the 64-row display

**Refresh Math (per lane):**
```
1 pixel = 24 bits × 1.2 µs ≈ 28.8 µs
320 pixels ≈ 9.22 ms
+ Reset time (>200 µs) ≈ 9.4–9.8 ms total
→ Max refresh ≈ 100+ FPS per lane
```

**Actual target:** 60 FPS with comfortable headroom

### Signal Integrity

#### Level Shifting and Series Resistors
- ESP32 outputs: 3.3V logic; the LEDs need VIH ≥ 2.8V at 5V supply
- On the matrix board, every lane goes through a 74AHCT1G125 buffer (TTL input thresholds, 5V output) and a 330Ω series resistor into the first LED
- So the PDB drives J1 straight from the ESP32-S3 pins

## PCB Design Considerations (KiCad)

### Matrix PCB Layout

#### LED Footprint Settings
```
Pads: 4× corner pads, 0.40mm × 0.40mm
Courtyard: Minimal (allow overlap for dense packing)
Soldermask: Conservative expansion per fab limits
Pitch: 1.5625mm (X) × 1.625mm (Y)
```

#### Placement Strategy
1. Create LED footprint with tight courtyard
2. Place first LED
3. Use **Rectangular Array Placement** for 64×40 grid
4. Disable clearance outline visualization in Appearance panel if needed
5. Verify soldermask web meets fab minimums

#### Decoupling Strategy

**Datasheet requirement:** "Decoupling capacitance between each LED is essential"

**Implemented:**
- 640× 1 µF 0603 on B.Cu, one per 2×2 LED block, rotated 45° between fanout vias
- 10× 100 µF polymer bulk caps in 5 front/back pairs along the bottom edge of the grid

### Power Distribution

**Primary concern:** Transients and current steps, not just average power

**Design for:**
- Fast load steps as LEDs switch between frames
- Large bulk capacitance on 5V rail near buck converter
- Low-impedance power distribution across matrix
- Star or mesh power routing to minimize voltage drop

**Enforcement:** Global brightness limiting in firmware to prevent exceeding powerbank capability

## Manufacturing Constraints

### Reflow Profile (from LED datasheet)
- Peak temperature: 260°C for 6 seconds maximum
- Maximum reflow cycles: 2
- **Implication:** Don't risk matrix board with unnecessary rework

### Hand Soldering (rework only)
- Iron: <30W, <300°C
- Contact time: <3 seconds per terminal
- **One touch per terminal maximum**

### Moisture Sensitivity
- Store sealed with desiccant
- After opening: use quickly in low humidity
- If compromised: bake at 60°C for 24 hours before use

**Recommendation:** Order LEDs in moisture-barrier bags, open only when ready for assembly, and complete assembly quickly.

## Development Roadmap

### Current Status: Matrix PCB Layout

#### Completed
- [x] LED selection and validation
- [x] Architecture decisions (two-board, 8-lane)
- [x] Power strategy (PD negotiation + buck)
- [x] LED footprint and 64×40 grid placement
- [x] 100-LED sample board fabricated
- [x] Matrix PCB: fanout vias, decoupling, bulk caps, 6-layer power planes
- [x] Matrix PCB: all 8 data chains routed (0 unconnected items in DRC)
- [x] Matrix PCB: input protection and J1/J2 connectors
- [x] Matrix PCB: rounded-rectangle outline and lanyard holes
- [x] Matrix PCB: front and back silkscreen artwork

#### Next Steps

1. **Matrix PCB Finish**
   - Clear DRC and schematic-parity warnings
   - Done: 5 boards ordered with turnkey assembly from JLCPCB on 2026-11-09 (Gerbers, JLC BOM and CPL in `cad/fab/`, [ADR 0004](docs/adr/0004-jlcpcb-assembly-files.md))

2. **Controller/Power PCB (PDB)**
   - Done: schematic, placement, power copper and routing in `cad/pdb/` ([ADR 0006](docs/adr/0006-pdb-implementation.md))
   - Done: ordered from JLCPCB on 2026-12-06 (5 boards assembled: black, ENIG, 1 oz inner copper; Gerbers, JLC BOM and CPL in `cad/pdb/fab/`, placement checked in JLC's preview, [ADR 0004](docs/adr/0004-jlcpcb-assembly-files.md))
   - Bring-up in the order of [`docs/pdb-spec.md`](docs/pdb-spec.md) §8. Step 1 was blocked by the AP33772S PD controller failing to start. Measured on 2026-12-17: it fails when VBUS steps up in microseconds (hot plug into a live 5 V port, as on the bench hub) and starts cleanly on a PD charger, which ramps VBUS; whether the board should soften that edge is open ([`docs/pdb-bringup-u2.md`](docs/pdb-bringup-u2.md)). Step 2 (PD contract): one board negotiated 9, 12, 15 and 20 V from a 20 V, 3 A charger on 2026-12-17, driven over Wi-Fi by the probe in `firmware/bringup`; 28 V is open until a 240 W (5 A, EPR) cable is at hand. Step 3 (5 V rail): the buck regulates at 5.0 V without a load and into the idle matrix (1.45 A, 2026-12-19); step 4: all eight lanes take data from the PDB through LCD_CAM at 60 frames per second, by current and frame timing, and the rail carried 8.85 A at 5.00 V from a 20 V contract (2026-12-19); the buck's efficiency is still to be measured properly. The IMU and the microphone answer; the fan raises the microphone's level by 34 dB in every octave band, which the enclosure or the firmware has to deal with; talking 10 to 20 cm away still shows in the bands from 125 Hz to 1 kHz. The microSD socket reads a 128 GB card at 4.7 MB/s and writes it; cards must be FAT32, since the firmware's FAT library has no exFAT
   - Back shell and cables; light-sensor Qwiic board

3. **Firmware Architecture**
   - ESP32-S3 parallel output driver using DMA
   - Brightness limiting enforcement
   - Animation framework
   - USB power negotiation handling

4. **Prototype & Test**
   - Order small batch (1-2 sets)
   - Validate assembly process
   - Test refresh rates and power consumption
   - Iterate before production run

## Bill of Materials (Estimated)

| Component | Quantity | Unit Cost | Total |
|-----------|----------|-----------|-------|
| XL-1010RGBC-2812B LED | 2560 | €0.03 | €76.80 |
| ESP32-S3 Module | 1 | ~€5 | €5 |
| Buck Converter IC + passives | 1 | ~€2-5 | €3.50 |
| PCBs (Matrix + Controller) | 2 | ~€30-50 | €40 |
| Connectors, passives, misc | - | - | €10-20 |
| **Total per badge (estimate)** | | | **~€140-150** |

*Note: Costs are rough estimates and will vary with supplier, quantity, and shipping.*

## References

- LED Datasheet: XINGLIGHT XL-1010RGBC-2812B (WS2812B protocol)
- MCU: ESP32-S3 Technical Reference Manual
- Target Powerbank: UGREEN Nexode 145W Max 25000mAh (or equivalent USB-C PD)

## Design Philosophy

**Key Principles:**
1. **Human-optimized, not camera-optimized** – No special PWM requirements for video compatibility
2. **Maintainability over integration** – Two-board design allows safe iteration
3. **Parallel over serial** – 8 data lanes enable smooth refresh without exotic protocols
4. **Design for manufacturing** – Minimize rework risk on dense LED matrix
5. **Power awareness** – Design for transients and steps, enforce limits in firmware

## License

This project is licensed under the GNU Affero General Public License v3.0 (AGPL-3.0) - see the [LICENSE](LICENSE) file for details.

## Contributors

- [@caesarakalaeii](https://github.com/caesarakalaeii) - Project creator and maintainer

---

**Project Status:** Active Development
**Last Updated:** 2026-11-09
