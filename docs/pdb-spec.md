# PDB specification (controller/power board)

- Status: Schematic and layout done (see ADR 0006). Ordered from JLCPCB on 2026-12-06: 5 boards, assembled (PCB Y11-11828714A, assembly SMT026120662670-11828714A).
- Date: 2026-11-09
- Architecture decisions: [ADR 0005](adr/0005-pdb-architecture.md)
- Implementation decisions and deviations from the candidates below:
  [ADR 0006](adr/0006-pdb-implementation.md)

The PDB powers and drives the matrix board (`cad/led_bage.*`). It takes USB-C
PD from a power bank, makes the 5 V LED rail, and carries the ESP32-S3 that
renders frames into the matrix's 8 data lanes. It mounts on the back of the
badge.

## 1. Interfaces to the matrix

The matrix board is fixed (ordered 2026-11-09). The PDB must mate with it
as built.

**J2 (power).** On the matrix this is a JST VH 10-pin, B10PS-VH, on the back,
with the cable exiting the top edge. The PDB has the same header. The cable is
straight-through with a VHR-10N housing on each end and AWG18 wire.

| Pin | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 |
|---|---|---|---|---|---|---|---|---|---|---|
| Net | GND | 5V | GND | 5V | GND | 5V | GND | 5V | GND | 5V |

The 26 A peak spreads over 5 contacts, about 5.2 A each. VH is rated 10 A per
contact. The matrix has its own reverse-polarity P-FET and TVS
([ADR 0002](adr/0002-reverse-polarity-power-entry.md)).

**J1 (data).** On the matrix this is a Molex CLIK-Mate 2.0 mm 8-pin, 502443-0870
(vertical, back side). The PDB has a matching CLIK-Mate header and a
straight-through cable. Matrix pin *n* carries DATA(9−*n*):

| Pin | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
|---|---|---|---|---|---|---|---|---|
| Net | DATA8 | DATA7 | DATA6 | DATA5 | DATA4 | DATA3 | DATA2 | DATA1 |

- DATAn drives chain n: DATA1 → DA…, DATA8 → DH…, 320 LEDs each.
- The matrix buffers every lane with a 74AHCT1G125 (TTL input thresholds) and
  a 330 Ω series resistor. The ESP32-S3's 3.3 V outputs drive J1 directly, so
  the PDB needs no level shifters.
- J1 has no ground pin. The data return path is J2's GND, which is accepted.
- The inputs have no pull-downs. A floating J1 is accepted.

## 2. Power

### Input: USB-C PD sink

- USB-C receptacle on the PDB's top edge. The cable runs along the lanyard to
  a UGREEN Nexode 145 W 25000 mAh bank in a pocket.
- PD 3.1 EPR sink up to **28 V × 5 A (140 W)**. That is the bank's USB-C1
  maximum, and it needs a 240 W (EPR, 5 A) cable.
- Falls back to whatever the source offers: 20 V × 5 A, 20 V × 3 A, 15 V, 12 V
  and 9 V.
- The PD controller has an I²C interface, so the firmware can read the source
  PDOs and the live contract, and can request a voltage.
  - Chosen: Diodes **AP33772S** (C50341643, EPR/AVS to 28 V, I²C 0x52, drives
    the VBUS switch), with a 5 mΩ sense shunt and 5.1 kΩ Rd on CC1/CC2.
  - Fallback: WCH **CH224A** (C42459160).
- Two N-MOSFETs back to back (BSC0702LS, 60 V, common source), driven by the
  PD controller, switch VBUS to the buck input (VIN). The AP33772S closes them
  on the first contract, 5 V by default, so the LED rail is held off by the
  buck's EN (see below), not by the switch.
- A TVS sits on VBUS: SMBJ28A (standoff 28 V, breakdown 31.1–35.8 V). Every
  part on VBUS survives it, except the AP33772S's ISENP/VOUT pins (31 V
  absolute maximum), which no TVS that stays off at 29.4 V can protect
  ([ADR 0006](adr/0006-pdb-implementation.md)).
- At most 10 µF of capacitance before the switch (ceramics only), at most
  100 µF after it (Type-C cSnkBulk / cSnkBulkPd).
- ESD protection: PESD36VS2UT (36 V standoff) on CC1/CC2, USBLC6-2SC6 on
  D+/D−.
- A **5 V-only source** (a PC port, a legacy charger) runs the MCU and USB data
  only. The LED rail stays off, because a buck can't make 5 V from 5 V.

### 5 V LED rail

- 2-phase synchronous buck from VIN (9–28 V) to 5.0 V.
  - Chosen: TI **LM5143** (C5219258, 3.5–65 V input) in interleaved mode at
    248 kHz, BSC059N04LS6 / BSC014N04LSI MOSFETs (40 V), 3.3 µH COILANK
    APS1010 inductors (11.9 × 11 × 10 mm), inductor-DCR current sensing.
  - Modelled efficiency from 28 V: about 93 % at 5 A, 95–96 % at 10–26 A.
- Rated for **26 A peak**: 140 W × ~92 % efficiency, minus the MCU.
- Efficiency target: ≥ 93 % at 5–20 A.
- The enable pin is MCU-controlled (GPIO45, 10 kΩ pull-down) and held off at
  boot. Soft start (6.3 ms) covers about 1.6 mF of matrix capacitance.
- Power good is not wired: no GPIO is left.
- An INA226 current/power monitor (C49851) on the 5 V output, with a 1 mΩ
  shunt, gives 25 mV at 25 A. It provides the closed-loop power cap and an
  over-current alert.

| Contract | Input | 5 V budget | LED current |
|---|---|---|---|
| 28 V × 5 A (EPR, 240 W cable) | 140 W | ~127 W | ~25 A |
| 20 V × 5 A (100 W cable) | 100 W | ~91 W | ~18 A |
| 20 V × 3 A (60 W cable) | 60 W | ~54 W | ~11 A |
| 9 V × 3 A | 27 W | ~24 W | ~4.8 A |
| 5 V only | — | — | LEDs off |

The full white array would draw 45 A (5.85 mA per colour, measured on one
lane on 2026-12-19; the design assumed 5 mA and 38 A), so the firmware
always caps brightness.
It caps to the negotiated contract, the INA226 reading and the temperature,
whichever is lowest.

### 3.3 V rail

- A small always-on buck from VBUS to 3.3 V for the ESP32-S3 and the
  peripherals.
  - Chosen: TI **LMR36520** (C2879422, 4.2–65 V, 2 A, 400 kHz). The LMR51430
    candidate (38 V absolute maximum) would not survive the VBUS TVS clamp.
- It runs whenever USB-C is plugged in, independent of the LED rail.

### Thermal

140 W is a peak, not a sustained load. A 71 × 150 mm board sheds roughly
10–15 W for a 30 K rise by natural convection and radiation. That is an
estimate to measure on the first boards.

- **Matrix:** the firmware's sustained power cap is set by temperature, not by
  the bank. Peaks up to the contract are allowed for short effects.
- **PDB:** about 8–10 W of buck loss at full load, sitting against the
  wearer's back. A TMP102 (C99269) next to the buck, and one facing the matrix,
  feed the firmware's derating.
- Battery life: the bank holds about 90 Wh, so roughly 5 h at a 15 W average.

## 3. Controller

- **ESP32-S3-WROOM-1-N16R8** (C2913202): 16 MB flash, 8 MB octal PSRAM for
  frame buffers and video, Wi-Fi and BLE, native USB.
- **LED output:** 8-bit parallel through the LCD_CAM peripheral with DMA.
  320 px × 24 bit × 1.25 µs ≈ 9.6 ms per frame, so 60 FPS leaves headroom.
- **USB:** GPIO19/20 go to the USB-C D−/D+ for flashing, CDC console and file
  transfer.

### Pin budget (draft)

WROOM-1 N16R8 exposes 33 GPIOs. GPIO35–37 go to the octal PSRAM and 19/20 to
USB, which leaves **31**. All 31 are allocated:

| Function | GPIO | Count |
|---|---|---|
| Button 1 / BOOT | 0 | 1 |
| I²C SDA, SCL | 1, 2 | 2 |
| Shared IRQ, open-drain, active low (PD via a 2N7002, INA226, 2× TMP102, IMU) | 3 | 1 |
| DATA1–4 | 4, 5, 6, 7 | 4 |
| LCD_CAM WR clock (unrouted, required by the i80 driver) | 8 | 1 |
| Mic I²S BCLK, WS, DIN | 9, 10, 14 | 3 |
| microSD SDMMC 1-bit CMD, CLK, D0 | 11, 12, 13 | 3 |
| DATA5–8 | 15, 16, 17, 18 | 4 |
| Expansion IO_B | 21 | 1 |
| Expansion IO_A, SCK, MOSI, MISO, CS | 38, 39, 40, 41, 42 | 5 |
| Expansion UART TX, RX | 43, 44 | 2 |
| 5 V buck enable (strap pin, pulled low, so the LED rail is off at boot) | 45 | 1 |
| Expansion IO_C (strap pin: add-ons must not pull it high at boot) | 46 | 1 |
| Buttons 2, 3 | 47, 48 | 2 |

- microSD runs 1-bit. That gives about 5 MB/s against the 0.46 MB/s that 60 FPS
  video needs. Measured on 2026-12-19 with a 128 GB card: 4.7 MB/s reading
  and 3.6 MB/s writing at a 40 MHz bus clock, half of that at 20 MHz. The
  rates are the same with the rail on and the matrix drawing 7.5 A. The
  card has to be FAT32: the prebuilt ESP-IDF libraries come without exFAT.
- If pins run short, move the buttons and the buck enable to an I²C expander
  such as a TCA9534.
- The WR clock pin cannot come free: the i80 driver (ESP-IDF 5.5) refuses to
  start without a pin for WR and one for D/C. Both are given GPIO8, which
  works (bring-up, 2026-12-19); no further pin is needed.

## 4. Peripherals

| Function | Part (candidate, LCSC, stock 2026-11-09) | Notes |
|---|---|---|
| Buttons ×3 | Alps SKRTLAE010 side-actuated (C110293, 24650) | On the PDB's left edge. Button 1 doubles as BOOT. |
| microSD | Hirose DM3AT-SF-PEJM5 push-push (C114218, 479) | Animations, video, config. 1-bit SD; card detect not wired (no GPIO). |
| Microphone | TDK ICS-43434 (C5656610, 4452) | I²S MEMS, bottom port through the PDB, for audio-reactive effects. |
| Ambient light | not on the PDB | Option (a) of §7: a forward-facing sensor (e.g. VEML7700, 0x10) on the Qwiic port. |
| Temperature | TI TMP102 ×2 (C99269, 26577) | I²C 0x48 next to the buck's high-side MOSFETs, 0x49 away from the buck. ALERT on the shared IRQ. |
| Power monitor | TI INA226 (C49851, 13329) | I²C 0x41, 1 mΩ WSLP3921 shunt on the 5 V output. |
| IMU | ST LSM6DS3TR-C (C967633, 7438) | I²C 0x6A, INT1 on the shared IRQ (through 1 kΩ; firmware sets it open-drain, active low). |
| Qwiic | JST SM04B-SRSS-TB side entry (C160404, 81749) | I²C plus 3.3 V for quick sensor add-ons, on the left edge. |

### Expansion port

A 2×8 header for later upgrades such as LoRa (an SX1262 needs SPI plus
RESET, BUSY and DIO1), GPS, or another radio:

| | | | |
|---|---|---|---|
| 1 3V3 | 2 5V | 3 GND | 4 GND |
| 5 SCK | 6 MOSI | 7 MISO | 8 CS |
| 9 IO_A | 10 IO_B | 11 IO_C | 12 SDA |
| 13 SCL | 14 UART TX | 15 UART RX | 16 GND |

- 3.3 V budget for add-ons: 500 mA.
- 5 V comes from the LED rail, so it's off until a PD contract is in place.
- 2.54 mm through-hole header (C68234), on the bottom edge.

## 5. Mechanical

- **Envelope:** mounts on the matrix back over the LED field, where the only
  parts are 0603 caps about 0.9 mm tall. The usable area is about 65 × 95 mm.
- **Keep-outs on the matrix back:**
  - The top band, matrix y < 15 mm: J1, J2, and the U2–U9/R row.
  - The polymer cap row, matrix y > 118 mm, where the caps stand 5.8 mm tall.
- **Gap:** at least 1.5 mm between the PDB's bottom side and the matrix caps.
- **Mounting:** the matrix has no mounting holes besides the two 5 mm lanyard
  holes. Proposed: a 3D-printed back shell that clips the matrix edge and holds
  the PDB. The shell is designed together with the PDB outline.
- **Placement on the PDB:**
  - USB-C on the top edge.
  - J1/J2 headers near the top, next to the matrix connectors, for short
    cables.
  - Buttons on a side edge.
  - The microSD socket reachable from an edge.
- **Board:** 4 layers, 1.6 mm, black, ENIG, 1 oz outer and inner copper, JLC
  standard capability, assembled at JLC from stocked parts (same flow as
  [ADR 0004](adr/0004-jlcpcb-assembly-files.md)).
- **As laid out:** 65 × 95 mm, 3 mm corner radius. The PDB's top-left corner
  sits at matrix (69.33, 19.0), x mirrored, so it covers matrix x 4.33–69.33,
  y 19–114.
  - All parts on the top side (facing the wearer). J2 and J6 are
    through-hole, so their leads stick out towards the matrix: the shell's
    standoffs must clear them.
  - Tallest parts: the buck inductors (10 mm), J2 and the ESP32 module.
  - Three M2 holes for the back shell: (60.5, 36), (63, 82.3), (12, 91.5) in PDB
    coordinates.

## 6. Firmware requirements

The firmware lives in `firmware/` (PlatformIO, already in the `nix develop`
shell).

1. **PD:**
   - Read the source PDOs and request the highest voltage up to 28 V.
   - Derive the 5 V budget from the contract.
   - Enable the LED rail only after a contract of 9 V or more.
2. **Power limiting:**
   - A pixel-sum current model (mA per channel step, calibrated on the first
     boards).
   - A closed-loop correction from the INA226.
   - A hard cut on the INA226 alert.
3. **Thermal derating** from both TMP102s.
4. **8-lane parallel LED driver** at 60 FPS, with double buffering in PSRAM.
5. **Content:** animations from flash and microSD, audio-reactive modes, and
   automatic brightness from the ALS.
6. **UI:** buttons for mode, brightness and power. Wi-Fi/BLE control later.
7. **Updates:** flashing over USB, and OTA over Wi-Fi.

## 7. Open questions

- **Light sensor placement:** decided, option (a): a tiny forward-facing
  sensor board on the Qwiic port. The board itself is not designed yet.
- **Wi-Fi range:** the ESP32's antenna sits about 4 mm above the matrix's
  ground planes. Measure on the first boards; fallback is the WROOM-1U with
  an external antenna.
- **Back shell and attachment:** 3D-printed, together with the PDB outline.
  Needs a design pass.
- **Cables:**
  - CLIK-Mate: housing 502439-0800 (C505358) with 502438-0000 crimps
    (C294058), or the ready-made Molex 221958-1083 (300 mm, pin 1 to pin 1
    still to confirm).
  - VH: VHR-10N housings (C157902) with SVH-41T-P1.1 crimps (C160350, 16–20
    AWG, for the AWG18 wire). The harness length is still open.
- **Sustained power cap:** set from thermal measurements on the first matrix
  boards.

## 8. Verification

- **Schematic:** ERC clean. Every IC's pinout checked against JLC's library, as
  done for the matrix.
  - Symbols and footprints come from KiCad's official libraries. Every
    footprint was fitted pad for pad onto JLC's footprint for its part, and
    the placement checked in JLC's preview
    ([ADR 0004](adr/0004-jlcpcb-assembly-files.md)).
  - The AP33772S and LM5143 circuits were checked against the reference
    designs in their datasheets.
- **Checks:** `python3 cad/pdb/test_pdb.py` runs every check listed below that
  can be scripted. It compares the netlist with `cad/pdb/design.py` and with
  the tables in this spec.
- **Layout:**
  - DRC clean against JLC rules.
  - Scripted end-to-end checks like `cad/test_board.py`: outline within the
    envelope, connector positions, J1/J2 pinout matching the tables above,
    JLC placement of one part of each kind.
- **Bring-up, in this order:**
  1. 3.3 V rail and USB enumeration. The flash arrives blank, so a fresh board
     drops off USB and comes back every ~2.5 s until it is flashed.
     `firmware/bringup` (`cd firmware/bringup && pio run -t upload && pio
     device monitor`) then checks the I²C bus, the IMU and the microphone. At
     boot it dumps the AP33772S registers at 0x52 and 0x70. It then prints one
     line per second: missing and extra I²C addresses, how often SDA, SCL and
     IRQ sit low while the bus is idle (it should be never) with the first
     SDA and IRQ edges, an accelerometer, gyro and temperature sample, the mic
     level, the AP33772S's voltage and current, the 5 V rail's voltage and
     current from the INA226, both TMP102 temperatures, and running I²C
     error and IMU register-readback counters. It
     drives GPIO45 only on the `e` command of step 3, so the LED rail stays
     off otherwise. Status: the AP33772S
     fails to start after a hot plug into a live 5 V port and starts cleanly
     on a PD charger; see [`pdb-bringup-u2.md`](pdb-bringup-u2.md). The IMU
     and the microphone answer and read sensibly (2026-12-19). The fan
     raises the microphone's level by 34 dB, in every octave band (the
     probe's `s` command prints them). Talking 10 to 20 cm away (about 80 dB
     SPL at the port) still shows, by 3 to 11 dB in the bands from 125 Hz
     to 1 kHz; nothing was seen from 2 kHz up. The noise is steady within
     0.5 dB while the badge lies still. All three axes of the IMU read 1 g
     within 2 %. What to do about the fan's noise is open. The
     microSD socket reads and writes (`c`, `C`; 2026-12-19).
  2. PD contract at 9, 20 and 28 V. The probe lists the source's PDOs (`p`)
     and requests a fixed one (`r<n>`, never above 28 V). A charger's cable
     carries no USB data, so the probe also reports and takes commands over
     Wi-Fi, on TCP port 23; see the tools section of
     [`pdb-bringup-u2.md`](pdb-bringup-u2.md). Status: 9, 12, 15 and 20 V
     negotiated on one board from a 20 V, 3 A charger on 2026-12-17
     (20 V from the power bank as well), by the
     AP33772S's own voltage reading, and 20.1 V on a meter at the 20 V
     step. 28 V is open: it needs a 240 W cable, which is not at hand.
  3. The 5 V rail, first into an electronic load (5 → 25 A, efficiency and
     temperature), then into the matrix. No electronic load is at hand, so
     the order is: no load first, then the matrix. The probe's `e` command
     turns the buck on for 30 s at a time, `o` turns it off; it refuses
     below a 9 V contract and switches off on over-current, over-temperature
     or a failed sensor read. Status: on 2026-12-17 the buck regulated at
     5.0 V without a load from a 9 V and a 20 V contract on one board (by
     the INA226 and a meter). On the scope it comes up in 6 ms without
     overshoot; without a load it ripples by 70 mV from 20 V (bursts, 60
     per second) and by under 10 mV from 9 V. On 2026-12-19 it fed the
     idle matrix on a second board: 1.45 A at 5.0 V, ripple about 10 mV,
     +2.8 K next to the buck after 2 minutes. More load needs step 4.
  4. One lane, then all 8 at 60 FPS. The probe drives lane 1 through the RMT
     peripheral: `k` runs a bar down it, `w<n>` shows it white at a level.
     Status: on 2026-12-19 lane 1 took data and loaded the rail to 3.3 A
     at 4.98 V; the bar ran cleanly and the white was even. With the fan
     running (100 µF at its connector) the rail stays within 9 mV at that
     load, and a 1.4 A step moves it by less than 15 mV. The same day all
     eight lanes took data through LCD_CAM, each drawing what the model
     expects, and a moving bar on all lanes held 60 frames per second.
     From the 20 V contract the rail then carried 8.85 A at 5.00 V. By the
     AP33772S's input reading 83 % of the power arrives on the rail; that
     figure is not trusted yet and needs an independent measurement.
  5. Calibrate the power model against the INA226.
  6. A thermal soak to set the sustained cap.
