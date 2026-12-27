# PDB bring-up checkpoint: the AP33772S start-up fault

Status on the evening of 2026-12-17, after the bring-up session of
2026-12-16 and two more the next day (see "Session of 2026-12-17" and
"Evening of 2026-12-17"). **Cause of the stuck starts, as far as
measured (see "Supply ramp" at the end of the evening section): U2 loops
when its supply steps up in microseconds, as in a hot plug into a live 5 V
port, and starts cleanly when the supply ramps over 2 to 3 ms, as from a
PD charger.** Two boards, one of them unmodified: 10 of 10 healthy on a PD
charger, 5 of 5 stuck on the hub. On the charger U2 then negotiates 9, 12,
15 and 20 V on request (see "PD contracts on a charger"). The I²C pin levels (theory 6), the lead
before that, do not decide it. Why a fast edge upsets U2 is not
understood. This file records what the fault looks like, the state of
each board, every theory tried with its result, and the next steps, so the
work can continue without repeating the measurements.

## Summary

At power-up, U2 (AP33772SDKZ-13-FA02, the USB PD sink controller) randomly
latches into a fixed 6.4 ms loop instead of starting normally. In that state
it never answers on I²C at 0x52, never closes the VBUS switch (so VIN stays
at 0 V and the LED rail can never get its 9–28 V input), and, while its
SDA pin is on the shared bus, it drags SDA low half the time and corrupts
every other I²C transfer. A power cycle clears it. It is not a hard latch,
though: on 2026-12-17 cd:10 left the loop without a power cycle, around a
reflash of its ESP. The odds are per board, and no board is immune: cc:d8
starts cleanly on about 1 plug-in in 10, the others more often, and cd:10,
clean on every plug-in before, was found stuck too.

Disproven so far: a hard defect on two boards, ESP I²C traffic as the
trigger, leftover charge on VIN, flux residue, and a bouncing or ringing
VBUS edge.

The trigger is the supply edge (theory 9, "Supply ramp" below). Every
plug-in before 2026-12-17 20:55 was a hot plug into a live 5 V port, which
a PD source never does: it switches VBUS on after the attach and ramps it.

Theory 6 (U2's SDA/SCL straight on the 3.3 V bus, where the datasheet asks
for 4.37–5.33 V and working designs use a level shifter) was the lead for a
few hours on 2026-12-17, because cc:d8 started cleanly 10 times in a row
after its SCL pull-up was resoldered. Those ten starts most likely had a
soft supply instead: U2 loops just the same with both pins clean at V5V
when the edge is hard. The deviation from the datasheet remains, as a
risk, not as the cause.

## What the fault looks like

| | Stuck | Healthy |
|---|---|---|
| I²C | 0x52 never ACKs. 0x70 still ACKs while U2's pins are on the bus | 0x52 and 0x70 ACK |
| SDA (U2 on the bus) | held low 3.38 ms, released 2.91 ms (±5 µs), period 6.29 ms, forever. SCL untouched | high when idle |
| U2's own SDA pin (cut free, 10 k to V5V) | swings 0 V / 4.8 V, period 6.4 ms | high (4.76 V) |
| IRQ (U2 INT via Q3) | ~12 µs low blip 88 ± 2 µs after each SDA fall | no blips |
| V18 (C7) | steps by 64–80 mV with the same period, 1.68–1.76 V | flat 1.84 V |
| VIN (C47 +) | 0 V: the VBUS switch never closes | = VBUS (4.84 V on a 5 V port): U2 closes the switch on its own at 5 V |

### Anatomy of the loop

Measured on cc:d8 on 2026-12-17, scope triggered on U2's SDA pin and
averaged over 64 sweeps:

| t | Event |
|---|---|
| 0 | U2 releases SDA. Within 10 µs V18 drops by 85 mV (1.80 → 1.715 V, with an undershoot to about 1.68 V) |
| 3.08 ms | U2 pulls SDA low. V18 stays down |
| 3.7 ms | V18 steps back up to 1.80 V |
| about 6.3 ms | a 20 mV wiggle on V18, 100–160 µs before the end |
| 6.40 ms | U2 releases SDA again |

This reads as a reset loop: about 3 ms of reset and boot with the core
drawing more current, then the firmware runs for 3.3 ms, pulls SDA low as
its first visible act, and is reset again. The first cycle after power-on
already has this timing (SDA pin high for 3.0 ms from power-on, then low for
3.4 ms). The one clean start ever scoped (2026-12-16 21:20) had SDA low at
2.0 ms and released for good at 15.2 ms.

The period belongs to the chip and drifts: cc:d8 6.29 ms on 2026-12-16,
6.40 ms the next morning in a colder room (IMU at 17 °C), cd:10 6.60 ms.
On one scope range V18 read 1.83 V healthy and 1.78 V / 1.70 V in the two
phases of the loop an hour later.

A meter-only health check follows from the last row of the first table: VIN on C47's + terminal
is about 5 V when U2 is healthy and 0 V when it is stuck.

Register snapshot of a healthy U2 (0x00–0x1F, single-byte reads, so 16-bit
registers show their low byte):

```
0x52: 00 01 03 00 F8 03 10 00 00 00 00 00 10 41 88 CE 00 15 03 1A 64 00 19 01 19 00 78 78 00 00 00 00
0x70: FF FF FF FF FF FF FF FF FF FF FF FF FF FF FF FF 00 00 08 00 FF FF FF FF 00 00 00 00 08 00 00 00
```

STATUS 01 (STARTED), MASK 03, OPMODE 00, CONFIG F8, PDCONFIG 03, SYSTEM 10,
TEMP 0x1A–0x1C (26–28 °C), VSELMIN 19, OTPTHR and DRTHR 78 (120 °C). The
datasheet documents only 0x52; **0x70 is also U2**: it vanished from the bus
when U2's SDA/SCL were cut free.

That snapshot was taken a few milliseconds after power-on. A U2 that has
settled on the hub (cd:10, 2026-12-17 21:30, 16-bit registers read whole)
reports STATUS 00, OPMODE 81 (legacy source, CC2), VREQ 5000 mV, IREQ
3000 mA, VOLTAGE 4720 mV, CURRENT 72 mA, TEMP 27 °C, PD_MSGRLT 00 and no
source PDOs.

### Start-up timing (scope, 100 µs resolution, t = 0 at VBUS)

Identical in stuck and healthy plug-ins up to about 2 ms:

| t | Event |
|---|---|
| 0 | VCC steps 0 → 5 V in under 0.1 ms |
| 0.1 ms | V18 up: U2's core runs |
| 0–2.5 ms | SDA sits *above* the still-dead +3V3 rail (0.5–1.4 V): U2 pulls it up |
| 2.9–3.0 ms | +3V3 crosses 1.4 V |
| 4.6–4.7 ms | +3V3 crosses 3.0 V |
| healthy | U2 pulls SDA low at 2.0 ms and releases it for good at 15.2 ms |
| stuck | U2 pulls SDA low at 3.0 ms, releases it at 6.4–6.6 ms, then the 6.3 ms loop |
| ~15 ms | the ESP leaves reset (EN RC), long after U2 has decided |

After unplugging, VBUS (C9 etc.) stays at 0.8–2 V for minutes, and VIN keeps
about 4 V for more than 10 s after a healthy session (the switch isolates it).

## Board state

| Board (MAC 84:c7:bb:49:…) | History | Now |
|---|---|---|
| cc:44 | PR #3 (other PC and cable): stuck. 2026-12-16 18:20–18:27: 5 healthy power-ups. 18:39, 20:15: stuck | unmodified |
| cc:d8 | PR #3: stuck. 2026-12-16: stuck on about 20 plug-ins; healthy at 20:21, 21:20 (came up together with cd:10, whose +3V3 was jumpered to it) and 22:41 (after IPA cleaning). 2026-12-17: healthy when looked at 16 min after the 08:27 plug-in, stuck on the plug-ins at 09:41 and 09:43, still stuck at 12:45 after a reflash of its ESP. SCL pull-up resoldered at about 17:00; **healthy on all 10 plug-ins observed since** (17:06, 17:16, 17:26, 17:30, 17:32, 17:43, and 18:38, 18:42:00, 18:42:20, 18:42:33 with SCL shorted to ground; the last three were quick replugs, 3 to 8 s unplugged). With a FET on SCL from 20:34: stuck on 3 of 3 hot plugs into the hub, healthy on 4 of 4 into a PD charger | **reworked**, see below, plus a level-shifter FET on SCL (see "Supply ramp"). U2 is still off the bus on SDA |
| cc:bc | PR #3: healthy. 19:08, 20:11: stuck. 2026-12-17 from 21:03: healthy on 5 of 5 plug-ins into a PD charger, stuck on 2 of 2 into the hub (21:08:00, 21:08:36). 21:27: healthy on the charger again, contracts up to 20 V | unmodified; on the power bank from 21:32; its 5 V buck ran without a load at 21:49–22:00; left at a 5 V contract with the rail off, and unplugged by hand at about 22:01 |
| cc:8c | PR #3: healthy. 19:32: stuck. 2026-12-19 14:52: stuck on a hot plug into a PC port | unmodified; the matrix is connected to it since 2026-12-19, J2 only until 15:13 (J1 was forgotten); 192.168.178.83; on the power bank from 14:59, unplugged at 15:13 to connect J1, back on it from 15:14 with J1 and the fan; assembled into the enclosure with 100 µF at the fan from 16:28 |
| cd:10 | healthy on every plug-in in PR #3 and six on 2026-12-16. 2026-12-17: plugged in at 09:42, **stuck** when first read at 12:38, healthy at 12:42 after a reflash of its ESP, with no power cycle in between | unmodified; was the +3V3 donor via J6 pins 1/3 at 21:14–21:20, check the jumpers are off |

All five run the `firmware/bringup` probe: cc:8c the build of 2026-12-19
16:40 (eight lanes through LCD_CAM), cd:10 and
cc:bc the build of 2026-12-17 21:50 (e736ba7, PD and rail commands, Wi-Fi;
192.168.178.57 and .59 on the bench network), cc:d8 the build of that
morning with the dump and bus commands, cc:44 the build of 2026-12-16.

### Rework on cc:d8

U2's I²C pins are cut off the bus and pulled up the way DS46176 Figure 1
does it. With the cuts the ESP cannot reach U2 (0x52 and 0x70 are gone), but
the IMU, INA226, both TMP102s, Qwiic and J6 work normally.

- **SDA cut**, bottom side: U2's SDA runs on B.Cu from the via at
  (2.08, 27.41) to the first other device at (45.23, 29.19). The cut is on
  the straight run at y = 29.19 mm, x ≈ 32 mm (KiCad coordinates), about
  14 mm below the J2 pin row, between J2's 5th and 6th pin counted from the
  left when the board is viewed from the bottom.
- **SCL cut**, top side: U2's SCL runs on F.Cu along the left board edge
  (x = 0.74 mm) to a junction at (0.83, 31.42). The cut is about 0.6 mm
  below C7's lower pad (y ≈ 30.4).
- **R_SDA 10 k**: C6's lower pad (PD_V5V) to the SDA via.
- **R_SCL 10 k**: V5V to the SCL stub at the corner left of the C6/C7 gap,
  with a short wire. This joint was resoldered on 2026-12-17 at about
  17:00, when the probe went onto the stub. It was most likely open before:
  nothing else changed, and the board's behaviour did (see "Evening of
  2026-12-17"). Hard to solder; do not rework it without need.
- **Scope probes** until 2026-12-17 17:00, soldered wires (mapping inferred
  from the readings): CH1 VCC (C5), CH2 V18 (C7), CH3 U2's SDA pin (U2 side
  of the cut), CH4 VIN (C47 +). **Since then:** CH1 U2's SDA pin, CH2 U2's
  SCL pin (the stub), CH3 and CH4 not connected.

To undo: remove both resistors and bridge both cuts with a wire.

## Theories tried

| # | Theory | Test | Result | Verdict |
|---|---|---|---|---|
| 1 | Two boards have a hard defect | replugs and reflashes of all 5 boards, two hosts, several ports and a dock | boards flip: cc:44 stuck → healthy → stuck, cc:bc and cc:8c healthy → stuck | disproven: random per power-up, odds per board |
| 2 | Cracked joint, temperature | pressing and flexing U2 while running; DC levels on C5/C6/C7 | no effect; levels normal | unlikely (freezer and heat test never done) |
| 3 | Probe artefact | handling the board while running | the "corrupt IMU frame" counter was an at-rest accelerometer check that fired on motion | probe fixed; real corruption only comes from the stuck SDA pattern |
| 4 | ESP I²C traffic during U2's start-up | probe that waits until SDA has been quiet for 100 ms | stuck 2 of 3; U2 already looping before `setup()` | disproven; the ESP only leaves reset ~15 ms after VBUS |
| 5 | Recoverable from firmware | SMBus timeout (SCL low 50 ms), SDA+SCL low 100 ms, 1000 SCL clocks, general-call reset ×3 | no change on 2026-12-16. On 2026-12-17 cd:10 left the loop between 12:38 and 12:42 with VBUS never interrupted; in that time its ESP was reset into the ROM loader, flashed (about 6 s without I²C traffic) and restarted. cc:d8, whose U2 is cut off the bus, stayed stuck through the same reflash | open: something on the bus side can end the loop. Not reproduced yet |
| 6 | U2's SDA/SCL on the 3.3 V bus, with pull-ups on the late +3V3 rail (Figure 1 pulls them to V5V; recommended VSDA/VSCL 4.37–5.33 V) | scope timing, then the cc:d8 rework above | 2026-12-16: U2 still loops with its SDA pin held at 4.8 V, but the SCL pull-up joint was open then, so that test was void. After the joint was resoldered on 2026-12-17: 10 healthy starts out of 10. Then, with SCL on the bus through a FET and both pins clean at V5V from power-on: stuck on 3 of 3 hot plugs | **not the cause.** U2 loops with correct levels on both pins when the supply edge is hard, and an unmodified board starts cleanly on a PD charger. The 10 of 10 fits a soft supply at those plug-ins (theory 9). What stays: the pins run outside the datasheet's recommended range, and three working designs level-shift |
| 7 | Leftover charge on VIN reaches U2's VOUT pin via R11 at boot | rested plug-in with VIN 0 V, quick replug with VIN 4 V | stuck in both | disproven |
| 8 | Flux residue leaking onto floating pins | IPA scrub and dry around U2 | 1 healthy, 2 stuck afterwards | no change (residue under the QFN not ruled out) |
| 9 | Supply quality, brown-out | scope on VCC/V18, multimeter; on 2026-12-17 the VCC edge of two stuck plug-ins at 1 µs per point | one step of about 4 µs, a dip to 3.9–4.1 V that recovers within 40 µs while the board's capacitors charge, then flat at 4.72–4.84 V; no bounce, no ringing, no overshoot in the 5–8 ms recorded before the edge and the 1.6 and 4.6 ms after it. A single 1 µs, 0.3 V spike 3.04 ms after one edge is crosstalk from U2's SDA pin falling. The lower V18 in the stuck state is the core drawing more current | edge quality (bounce, ringing) ruled out. **Edge speed is the trigger**, measured in the evening of 2026-12-17: supply up in 0.02 ms → stuck, up in 2 to 3 ms → healthy, on a reworked and on an unmodified board (see "Supply ramp") |
| 10 | A running U2 can be pushed into the loop from the bus | probe commands on the healthy cd:10: SCL low 500 ms, SDA low 500 ms, START with both lines low 500 ms, address 0x52 then SCL stalled 500 ms. On cc:d8: U2's SCL pin shorted to ground for 40 s while running | U2 stays healthy every time | no: once started, U2 is robust |
| 11 | U2 needs SCL high when it boots | cc:d8 plugged in with U2's SCL pin shorted to ground (probe tip to probe ground, the 10 k pull-up limits the current) | healthy: SDA pin quiet, INT asserted as on a healthy board. Four plug-ins out of four | no, a firmly low SCL is fine too. What is left: an SCL that is neither, such as a floating pin (cc:d8 before the resolder) or a line creeping up with +3V3 and then idling at 3.3 V (every unmodified board). Untested |

## Facts settled on the way

- The 5 V LED rail staying off with the power bank is expected with the
  probe: it drives GPIO45 only on its `e` command (until 2026-12-17 21:39
  not at all), and the LM5143 needs 9–28 V on VIN, which only comes once
  the ESP asks U2 for a PD contract over I²C (bring-up step 2). A stuck U2
  does not even pass 5 V to VIN.
- Datasheet DS46176 Rev. 10-2 points the PDB deviates from: Figure 1 pulls
  SDA/SCL up to V5V and wires DP/DN to the receptacle's D+/D−; the
  recommended operating conditions give VSDA/VSCL 4.37–5.33 V and VDP/VDN
  2.75–3.25 V; DP/DN "could be unconnected if moisture detection function
  is waived", with no register documented to waive it.

## Session of 2026-12-17

Remote session with cc:d8 on the scope, two plug-ins of it by hand, and
cd:10 attached without probes. First the checkpoint above was checked
against DS46176, the EVB user guide (Rev. 2.0, October 2025,
<https://www.diodes.com/assets/Evaluation-Boards/AP33772S-Sink-Controller-EVB-User-Guide.pdf>)
and the raw log of the 2026-12-16 session: the pin numbers, register
defaults, datasheet quotes and scope timings hold. The results of the day
are worked into the sections above (loop anatomy, board state, theories 5,
6, 9 and 10). What is left to say:

Limits of the evidence:

- **Absolute voltages are good to about ±0.1 V.** The same healthy V18 read
  between 1.75 and 1.83 V over one morning. Compare levels only within one
  capture or one scope range.
- **Every plug-in so far was a hot plug into a live 5 V port.** A PD
  charger on a C-to-C cable switches VBUS on only after the attach and
  ramps it; that case is untested.
- **No healthy start-up was captured on the scope after the rework** until
  the evening (see below). The post-rework captures up to then (three on
  2026-12-16, two on 2026-12-17) are all stuck, and all were taken with the
  SCL pull-up joint most likely open.
- **The SCL bodge was checked with a meter, not the scope**, until the
  evening. Only U2's SDA pin had a probe.
- **cd:10's history on 2026-12-17 is thin.** Nobody read it between the
  plug-in at 09:42 and 12:38, and its recovery was seen once.
- **No way to power-cycle a board from the PC.** The hub the boards hang on
  (Genesys 05e3:0610/0626) keeps VBUS on when the kernel disables the port
  on both the USB 2 and the USB 3 side: VCC stayed at 4.8 V. New start-ups
  need a hand on the plug.

Additions:

- **0x70 tells the two states apart.** Register 0x1C at 0x70 reads 08 in
  all healthy boot dumps and 00 in all six readable stuck ones. Register
  0x10 read 80 once, on the one dump taken before STATUS.STARTED was set.
  The stuck dumps were read through the disturbed bus; the probe's `d`
  command now reads between U2's SDA pulses, so repeat them with it.
- **0x70 is a register file of its own.** The healthy cd:10 (all of 0x52
  above 0x1F read 00 with single-byte reads; "??" = two reads disagreed):

  ```
  00: FF FF FF FF FF FF FF FF FF FF FF FF FF FF FF FF
  10: 00 00 08 00 FF FF FF FF 00 00 00 00 08 00 00 00
  20: FF FF FF FF FF FF FF FF 03 03 ?? 03 03 FF FF FF
  30: 24 24 00 FF FF FF FF FF FF FF FF FF FF FF FF FF
  40–7F: FF
  80: 69 7E EE 00 08 19 00 08 00 11 00 00 00 00 00 FF
  90: 03 03 00 00 30 00 08 00 40 00 02 80 80 00 00 00
  A0: FF 00 0D 02 E8 02 C4 04 A2 00 D9 09 78 00 20 20
  B0: 48 02 FF 00 20 0A 41 80 18 00 03 21 00 70 07 00
  C0: 20 BB 00 00 00 00 00 AF 00 18 E1 00 F2 FF E5 1F
  D0: C0 00 E1 66 F0 70 98 3A 00 00 F0 A4 44 F8 00 FF
  E0: 00 00 00 01 07 1E 48 11 00 06 00 ?? ?? ?? 00 00
  F0: ?? 0F CF FF 04 05 0B 00 3B ?? 03 ?? 03 03 03 ??
  ```
- **U2's firmware has a second personality.** The EVB carries an optional
  AT24C64 EEPROM (U4) on the same SDA/SCL pins, with write-protect jumpers
  and "EEPROM / MCU" boxes on the silkscreen. The firmware can therefore
  act as an I²C master and has to choose a mode at start-up; how it chooses
  is not documented.
- **Pins the datasheet plays down have functions on the EVB schematic:**
  pin 10 ("NC") is ISEL/GPIO6, pin 7 is FLT/GPIO2, pin 11 VSEL/GPIO5, pin 8
  LED/GPIO1, DP and DN are GPIO8 and GPIO7. The EVB leaves 7, 10 and 11 on
  a header, so floating is its default too.
- **Moisture detection** checks DN only and retries every 2200 ms, with
  VOUT off and the LED flickering. That period does not match the 6.4 ms
  loop. The EVB wires DP/DN to the receptacle through 0 Ω and pulls SDA/SCL
  up to V5V with 4.7 k.

## Evening of 2026-12-17

At about 17:00 the probes on cc:d8 were moved to U2's two I²C pins and the
SCL pull-up was resoldered to take the probe. From then on the board
behaved differently.

- **10 healthy starts out of 10 observed** (times in "Board state"), against
  mostly stuck before. A healthy U2 shows a quiet SDA pin at 4.76 V and a
  steadily asserted INT (the probe reports IRQ low 100 % with one edge).
  More plug-ins were made in between that no tool recorded.
- **A healthy start with both pins on the scope** (17:43:39, 100 µs per
  point, t = 0 at power-on):

  | t | U2's SDA pin | U2's SCL pin |
  |---|---|---|
  | 0–2.5 ms | rises 2.2 → 4.64 V with V5V | the same |
  | 2.5 ms | U2 pulls it to 0.04 V | stays at 4.64–4.72 V |
  | 4.9 ms | low | sinks to 3.84–4.00 V within 0.4 ms and stays there |
  | 15.4 ms | released, 4.76 V | back at 4.76 V within the same 100 µs |

  So U2 holds SDA low for 12.9 ms, and for the last 10.5 ms of that it
  loads its own SCL pin: 0.85 V across the 10 k pull-up is about 85 µA,
  like 45 kΩ to ground. With the stock 2.2 k to 3.3 V the same load would
  leave about 3.15 V. Whether V5V itself sags in that window is not
  excluded: SDA was low and V5V (C6) had no probe.
- **The two pins are not shorted**: 2.3 ms with SDA at 0.04 V and SCL at
  4.7 V.
- **SCL shorted to ground does not upset U2**, neither while running nor
  at power-on (theories 10 and 11).
- **Plugging in cc:d8 makes cd:10 drop off USB and re-enumerate** within
  the same second, every time. Both hang on the same hub, so its VBUS dips
  at the hot plug. A board's U2 can therefore see a supply glitch whenever
  a neighbour is plugged in; cd:10's unexplained change of state at noon
  may belong here.

Then the circuit was compared with working designs instead of testing one
more theory. Three open designs with an AP33772S, read from their KiCad
schematics:

| Design | Host | U2's SDA/SCL | To the host |
|---|---|---|---|
| [PicoPD Pro](https://github.com/CentyLab/PicoPD_Pro) | RP2040, 3.3 V | own nets, 5.1 k to V5V (pin 20) | two BSS138, gates on 3.3 V, 5.1 k to 3.3 V on the host side |
| [RotoPD](https://github.com/CentyLab/RotoPD) | Qwiic header, 3.3 V | own nets, 5.1 k to V5V | two BSS138, as above |
| [dcpower](https://github.com/hnz1102/dcpower) | ESP32-S3-WROOM-1-N16R8, the PDB's module | own nets, 4.7 k to V5V | PCA9306 |

None connects U2 to a 3.3 V bus directly; the PDB does, with 2.2 k to
+3V3. The other pins give no lead: DN/DP are unconnected on PicoPD Pro and
RotoPD as on the PDB, the NC pins are grounded on one and open on the
others, and all three use the external 5.1 k Rd on CC1/CC2 that the PDB
has.

Limits:

- Ten plug-ins on one board. The stuck rate of cc:d8 before was high but
  never counted properly.
- The resolder is the only change known, and nobody measured the joint
  before it.
- The mechanism inside U2 is unknown. A firmly low SCL is fine (theory 11),
  so "SCL must be high" is too simple.
- U2 on cc:d8 still cannot be reached over I²C, so nothing beyond the
  start-up is tested there: no register access, no PD contract.

### Supply ramp (20:30 to 21:00)

A salvaged N-MOSFET (from a MacBook logic board, 820-02098 Q5216/Q6070
class, SOT-523) now joins U2's SCL stub to the bus on cc:d8: drain on the
stub, source on the bus side, gate on +3V3 (wire to U3 pin 5). It works:
the stub rests at 4.76 V and follows the bus down to 0.12 V. SDA is still
isolated. Probes: CH1 U2 SDA stub, CH2 U2 SCL stub, CH3 bus SCL (J6 pin
13), CH4 +3V3 (J6 pin 1).

With the FET fitted cc:d8 stuck on all three hot plugs into the hub
(20:34, 20:36, 20:48). The 20:48 capture (20 µs per point) shows both U2
pins clean at V5V from power-on, no glitch on SCL, and U2 looping from its
first cycle (SDA low at 3.06 ms, released at 6.38 ms). A quiet bus does
not end the loop: U2 looped through an 8 s reflash of the ESP. So clean
5 V levels on SDA/SCL do not prevent the loop.

What differs between the stuck and the healthy captures is the supply
ramp, read from the stubs, which follow V5V:

| Plug-in | Source | Supply 1 V → 4.5 V | Result |
|---|---|---|---|
| 17:43:39 | hub, whose rail sagged (cd:10 dropped off USB in the same second) | 2.1 ms | healthy |
| 20:48:11 | hub, rail stiff (cd:10 untouched) | 0.02 ms | stuck |
| 20:55:58, 20:57:21, 20:58:06 | USB-C PD charger, C-to-C cable | 2.96–2.98 ms | healthy, 3 of 3 (a fourth plug-in was healthy on the live poll) |

The morning's two stuck captures had the same hard edge (VCC up in 4 µs,
theory 9). In a healthy start U2 pulls SDA low 2.5 to 2.9 ms after
power-on and holds it; in a stuck one at 3.06 ms. At all ten healthy
plug-ins of the afternoon cd:10 dropped off the hub in the same second,
at the three stuck ones of the evening it did not, so the afternoon's
"10 of 10 after the resolder" most likely measured a sagging hub rail,
not the pull-up. Why the hub sagged then and not later is not known.

The same on an unmodified board, cc:bc, judged from its bus SDA (J6 pin
12; a stuck U2 holds it low half the time in 3.3 ms blocks):

| Source | Plug-ins | Result |
|---|---|---|
| PD charger, C-to-C | 21:03:09, 21:03:59, 21:04:36, 21:05:19, 21:06:09 | healthy, 5 of 5 (SDA flat high) |
| Hub, live port | 21:08:00, 21:08:36 | stuck, 2 of 2 (SDA low 49–52 %, lows of 3.3 ms; the probe reports a corrupted bus) |

Together: 9 of 9 healthy on the PD charger, 5 of 5 stuck on the hub in
the same evening, same boards, same probes.

Limits: one charger, one hub, two boards; the ramp was measured on cc:d8
only; the edge time at which U2 tips is somewhere between 0.02 and 2 ms
and not located; a PC's USB-C port (which also switches VBUS on after the
attach) is untested; and it is not known why the hub's rail sagged in the
afternoon and not in the evening.

### PD contracts on a charger (21:27 to 21:30)

Bring-up step 2 of `docs/pdb-spec.md` §8, on cc:bc (unmodified), with the
probe's `p` and `r<n>` commands over Wi-Fi.

cc:bc left the hub at 21:27:16 and answered from the charger at 21:27:35
with a healthy U2: 0x52 and 0x70 on the bus, SDA quiet. That is the tenth
healthy start out of ten on a charger. Twelve seconds after power-on U2
reported STATUS 06 (NEWPDO, READY), OPMODE 02 (PD source, CC1), VREQ
5000 mV, IREQ 3000 mA, VOLTAGE 5120 mV, and these source PDOs:

| PDO | Word | Meaning |
|---|---|---|
| 1 | A032 | fixed 5 V, 3 A |
| 2 | A05A | fixed 9 V, 3 A |
| 3 | A078 | fixed 12 V, 3 A |
| 4 | A096 | fixed 15 V, 3 A |
| 5 | A0C8 | fixed 20 V, 3 A |
| 6 | E2D2 | PPS up to 21 V, 3 A |

Each fixed PDO was requested in turn and held for 5 s, the last one for
longer:

| Time | PD_REQMSG | VREQ | VOLTAGE (U2's ADC) | CURRENT |
|---|---|---|---|---|
| 21:27:53 | 2800 | 9000 mV | 9200 mV | 72 mA |
| 21:28:20 | 3800 | 12000 mV | 12320 mV | 72 mA |
| 21:28:25 | 4800 | 15000 mV | 15360 mV | 72 mA |
| 21:28:30 | 5800 | 20000 mV | 20400 mV | 72 mA |

- The new voltage was there in the first report after each request, so
  within about a second. No I²C error, no SDA pulse, 0x52 and 0x70 present
  throughout; after 30 s at 20 V, TEMP read 28 °C and the IMU 20.5 °C.
- PD_MSGRLT read 01 before the first request and after every one.
- After a request U2 asserts INT (IRQ low 100 %) until STATUS is read.
- U2's VOLTAGE reads 2.0 to 2.7 % above the nominal voltage at every step
  (5120 mV at 5 V on the charger, 4720 mV on the hub). A meter on C47 +
  read 20.1 V during the 20 V contract, so U2 read 1.5 % above the meter
  and the VBUS switch passes the contract voltage to VIN.
- CURRENT read 72 mA, three steps of 24 mA, at every voltage and also on
  the hub. The 3.3 V buck should draw less current as the voltage rises, so
  the reading is not usable at this level. Not explained.

**On the power bank (21:32).** cc:bc, moved from the charger to the UGREEN
bank, started healthy there too (1 of 1) and reported PD mode on CC1. The
bank offered the same six PDOs as the charger, word for word: nothing
above 3 A, no EPR entry in slots 8 to 13 ten and twenty-five seconds after
power-on, with PDCONFIG 03 (EPR and PPS/AVS enabled). A source only offers
5 A and EPR over a cable whose e-marker allows it, and the bench has no
240 W (5 A, EPR) cable, which fits. 28 V stays untested until there is
one.

The bank's 20 V works: requested at 21:34:51 (PD_REQMSG 5800), VREQ
20000 mV, VOLTAGE 20320 to 20400 mV in the first report and still 23 s
later, bus clean. With the cable at hand the bank therefore gives the
badge 20 V × 3 A, the 60 W row of the contract table in `docs/pdb-spec.md`
§2 (about 11 A of LED current).

Limits: one board, one charger, one plug-in into the bank. The meter
checked the 20 V step on the charger only. Nothing loaded VIN: the 5 V
buck was off throughout. The Wi-Fi console was used at −49 to −60 dBm, on
the bench only.

### 5 V rail without a load (21:49 to 21:52)

Bring-up step 3, first part, on cc:bc on the power bank with nothing on
the 5 V output. The LM5143 ran for the first time on any of the boards.

| Time | Contract | What | Rail (INA226) |
|---|---|---|---|
| 21:49:27 | 20 V | `e`, 8 s, then `o` | 5.03 V after 100 ms, then 4.99 to 5.04 V over 13 reports, 0.00 A |
| 21:51:00 | 20 V | `e` once, no repeat | 4.98 to 5.04 V for 49 reports (30 s), then "rail OFF: hold time over" |
| 21:51:48 | 9 V | `r2`, then `e` | 5.01 V after 100 ms and in every report |
| about 21:52:00 | 9 V → 5 V | `r1` with the rail on | "rail OFF: request below 9 V" before the request went out |
| after | 5 V | `e` | refused |

- Both TMP102s stayed at 26.4 to 26.7 °C, U2's VOLTAGE at the contract
  voltage, the bus clean, no I²C error.
- Switched off without a load, the rail falls by about 0.5 V per second
  at first and still holds 1 V after 50 s.
- The rail reads steadier at 9 V (5.01 V every time) than at 20 V (4.98 to
  5.04 V). The scope shows why, see below.

A meter on the 5 V output read 5 V while the rail was on.

On the scope (21:57 to 22:00, CH1 on J2's 5 V output, 10× probe, captures
`cap_2157*` to `cap_2200*`):

| Capture | Contract | Settings | Result |
|---|---|---|---|
| 215732 | 20 V | DC, 1 V/div, 40 µs per point, triggered by the rise | switch-on: monotonic ramp, 10 to 90 % in 4.24 ms, at 5.06 V after 6 ms (soft start is designed for 6.3 ms), highest point 5.12 V = 0.9 % above the end value, which is one or two ADC steps |
| 215836 | 20 V | AC, 20 MHz limit, 20 mV/div, 0.04 µs per point | flat over 28 µs: 3 mV between the 1st and 99th percentile, no switching edge in the window |
| 215851, 215945 | 20 V | same, 40 and 100 µs per point | a sawtooth: up by about 70 mV within one or two points, then a straight fall for 16.7 ms. 70 mV (1st to 99th percentile), at most 96 mV peak to peak |
| 220009 | 9 V | same, 100 µs per point | flat over 70 ms: 7 mV, 1.2 mV rms |

So without a load and from 20 V the buck works in bursts, about 60 per
second, and coasts in between; the LM5143 is strapped for diode emulation
at light load. From 9 V no bursts show at this resolution. The burst
ripple is ±0.7 % of 5 V. What the rail does under load is not measured.

Limits: one board, no load, at most 30 s at a time; one capture per
setting; the probe was on its ground lead, so the fast captures are an
upper bound for noise, not a ripple measurement. Of the probe's switch-off conditions the hold time,
the `o` command, a request below 9 V and the refusal were exercised;
over-current, over-temperature, a failed sensor read and a contract that
drops on its own were not. Voltage changes with the buck running (9 ↔
20 V) were not tried.

### 5 V rail with the matrix (2026-12-19, 14:59 to 15:06)

Bring-up step 3, second part, on cc:8c (unmodified) with the matrix on
J2, on the power bank, with the firmware written on 2026-12-17 (data lines
held low, `a<n>`, buck enable released at boot). No LED data is sent, so
the 2560 LEDs are an idle load. **The J1 data cable was not plugged in**,
which came out at 15:13: the matrix's buffer inputs floated during
everything in this section, and the held-low data lines were not part of
the test.

cc:8c started healthy on the bank (the bank's second clean start out of
two, the third board to start cleanly on a PD source) and got the same six
PDOs as cc:bc.

| Time | Contract | What | Rail (INA226) | Input (U2) |
|---|---|---|---|---|
| 15:00:19 | 9 V | limit 4 A, `e`, 12 s | 4.99 V, 1.40 to 1.46 A | 9.12 V, 888 to 912 mA |
| 15:00:51 | 9 V | OTA update sent with the rail on | "rail OFF: OTA update" before the upload; after the restart off, 0.58 V and falling, 0.00 A | 72 mA |
| 15:01:59 | 20 V | limit 6 A, `e` every 15 s, 124 s | 5.03 V in all 191 reports, 1.34 to 1.59 A, mean 1.47 A | 20.16 to 20.32 V, 384 to 456 mA, mean 419 mA |
| 15:05:05 | 9 V | `e`, 30 s, then off by the hold time | 4.99 V, 1.47 A; limit shown as 4.9 A, the 9 V budget | |

- **Idle matrix: about 1.45 A at 5 V, 7.3 W**, or 0.57 mA per LED.
- Over the 124 s at 20 V the TMP102 next to the buck rose from 24.1 to
  26.9 °C and was still rising by about 1 K per minute; the other one went
  from 23.8 to 25.0 °C. No I²C error, U2 present throughout.
- Input power at 20 V was about 8.5 W for 7.4 W into the matrix, with the
  3.3 V rail and Wi-Fi in the difference. U2's current reading steps by
  24 mA (6 % here), so this is no efficiency figure.
- With a load U2's CURRENT follows the load; the flat 72 mA is what it
  shows with the buck off.
- The restart fix works as far as tested: the rail went off before the
  update and was off after it. That the old build leaves it on was not
  shown.

On the scope (CH1 on the 5 V rail, 10× probe; AC captures with the 20 MHz
limit and 20 mV/div):

| Capture | Contract | Result |
|---|---|---|
| 150020 | 9 V | switch-on into the matrix: monotonic, 10 to 90 % in 4.12 ms, flat after 6 ms, no overshoot, no dip. The trace runs from −0.27 to 4.77 V, a span of 5.04 V; the scope's zero was off |
| 150208 | 20 V | 28 µs window: 13 mV (1st to 99th percentile), 3.2 mV rms, with a pattern about every 2 µs, which fits two phases at 248 kHz |
| 150224 | 20 V | 70 ms window: 10 mV, 2.1 mV rms, no bursts |
| 150516, 150532 | 9 V | 9 and 10 mV, 2.0 and 1.9 mV rms |

So the 60 Hz bursts of the unloaded rail are gone with 1.5 A of load, as
expected.

Limits: one board, one matrix, an idle load of 1.5 A only, 2 minutes at
most. The LEDs stayed dark throughout, as seen at the bench, with J1
open. Not exercised:
over-current and over-temperature switch-off, a failed sensor read, a
voltage change with the buck running. Captures: `ripple.py` prints the
figures above from them.

### Lane 1 (2026-12-19, 15:12 to 15:21)

Bring-up step 4, first part, on cc:8c on the power bank at the 9 V
contract. The probe got a single-lane output for DATA1 (GPIO4, RMT, see
"Tools"): `k` runs a bar down the lane, `w<n>` shows it white at level n.

A first run at 15:12 went out with J1 still open and reached nothing. From
15:14 J1 was connected.

**The fan.** From 15:12 on the rail drew more with nothing lit: 1.41 to
1.48 A 100 ms after switch-on, then 1.7 A, and 1.85 to 1.93 A from about
2.5 s on. The committed build without the lane output, put back on the
board for one run, showed the same climb, so it is not the firmware. The
enclosure's fan hangs on the 5 V rail and is needed to keep the lit matrix
cool; the climb is what a fan spinning up looks like, about 0.45 A. That
it was attached between the runs of 15:06 (1.45 A, flat) and 15:12 is an
assumption.

**Data reaches lane 1**, by the current alone (four to three reports per
level, dark before and after):

| Level | Rail | Added by the lane | Per colour at full level | Input (U2, 9.1 V) |
|---|---|---|---|---|
| 0 | 4.99 V, 1.89 A | | | 1194 mA |
| 8 | 4.99 V, 2.07 A | 0.18 A | 5.89 mA | 1320 mA |
| 16 | 4.99 V, 2.23 A | 0.34 A | 5.60 mA | 1428 mA |
| 32 | 4.98 V, 2.60 A | 0.71 A | 5.87 mA | 1680 mA |
| 64 | 4.98 V, 3.32 A | 1.42 A | 5.91 mA | 2160 mA |
| 0 | 4.99 V, 1.85 A | | | 1200 mA |

- The current is linear in the level: **5.85 mA per colour at full
  level**, 17.6 mA for a white LED, against the 5 and 15 mA assumed so
  far. A white lane would take 5.6 A, the white matrix 45 A instead of
  38 A. `src/hardware/led.h` now uses the measured figure.
- The rail gave 3.32 A at 4.98 V from the 9 V contract.
- At level 64 the input was 19.7 W for 16.5 W on the rail. The 3.3 V rail
  is in the difference and U2's current steps by 24 mA, so this is a rough
  figure, and it is below the 93 % the buck is meant to reach.
- At the bench: the bar ran down the top eight rows from start to end,
  both times, without stopping or changing colour, and the white was even
  at every level, with no dead or wrong-coloured LED.

**On the scope with the fan on the rail** (15:29 to 15:31, CH1 on the 5 V
rail, AC, 20 MHz limit, 20 mV/div, each capture on the scope's own
trigger):

| Capture | Load | Window | 1st to 99th percentile | rms |
|---|---|---|---|---|
| 152941 | lane 1 at level 64, 3.3 A | 2.8 ms | 113 mV | 33.5 mV |
| 152957 | the same | 70 ms | 100 mV | 30.1 mV |
| 153014 | the same | 28 µs | 179 mV: one event, +102 then −76 mV, ringing at about 140 kHz and gone after 20 µs | |
| 153107 | lane dark, 1.85 A | 2.8 ms | 114 mV | 34.5 mV |
| 153123 | the same | 70 ms | 102 mV | 32.7 mV |

- **The ripple is the same with the lane dark as with it lit, so it is the
  fan's**, not the LEDs' and not the buck's: about 110 mV and 34 mV rms,
  with peaks about every 0.56 ms in the 2.8 ms captures. Without the fan
  the rail showed 10 mV under the idle matrix (see "5 V rail with the
  matrix").
- What the lit lane adds is below that and not measured. The buck's own
  ripple at 3.3 A, and a load step, cannot be seen while the fan's spikes
  trigger the scope before anything else. Taking the fan off the rail for
  the capture is not an option with LEDs lit: without it the matrix passes
  60 °C quickly. The captures 153107 and 153123 are the "before" for the
  capacitor below.
- Forced captures failed here, because the scope triggers on the fan's
  spikes at once and never waits armed; `capture.py` without `--force`
  records them.

**With 100 µF across the fan's supply wires** (16:28 to 16:33, the badge
now assembled in its enclosure; same scope settings; cc:8c started healthy
on the bank again):

| Capture | Load | Window | 1st to 99th percentile | rms |
|---|---|---|---|---|
| 162912 | lane dark, fan running, 1.9 A | 2.8 ms | 6 mV | 1.5 mV |
| 162942 | the same | 70 ms | 9 mV | 1.5 mV |
| 163132 | lane 1 at level 64, 3.3 A | 28 µs | 6 mV | 1.3 mV |
| 163159 | the same | 2.8 ms | 8 mV | 1.7 mV |
| 163227 | the same | 70 ms | 9 mV | 1.7 mV |

- **The fan's ripple is gone**: from 114 mV to 6 to 9 mV, which is the
  floor of this setup. The scope no longer triggers by itself; these are
  forced captures. A DC reading confirmed the probe was still on the rail
  (4.99 V on, 0.72 V and falling after switch-off).
- The peaks every 0.56 ms were therefore the fan's spikes repeating, not a
  slow ripple of their own, as first read.
- The assembly changed in the same step as the capacitor, so the probe's
  position and its pickup may have changed too. The capacitor is the
  likely cause, not the proven one.
- **Under 3.3 A the rail stays within 9 mV.** The buck's ripple at this
  load is at or below the floor.
- **Load step of 1.4 A** (lane from level 64 to dark and back, all 320 LEDs
  at once): no excursion beyond 15 mV. The capture triggered at +15 mV on
  the release (163259) shows no transient shape in 2.8 ms, 13 mV overall;
  the step up did not trigger at −15 mV at all.
- The TMP102s read 28.4 and 28.1 °C at the end.
- Assembled, the board reported Wi-Fi at −62 dBm, against −48 to −58 dBm
  on the open bench.

Limits: one lane, white only, levels up to 64, held for 4 s in the
calibration and for up to about 100 s during the captures, one contract.
The probe was on its ground lead, so the 140 kHz ringing may be partly its
own.

### All eight lanes (2026-12-19, 16:39 to 16:43)

Bring-up step 4, second part, on cc:8c in the assembled badge on the power
bank, 9 V contract, fan running.

The probe now sends all eight lanes at once through the LCD_CAM
peripheral, with the framework's i80 LCD driver (ESP-IDF 5.5.6) and DMA:
every LED bit is four bus bytes at 3.2 MHz (all lanes high, the bit twice,
all low), a frame is 30 784 bytes and takes 9.6 ms. The single-lane RMT
output is gone. Two things the driver wants that the LEDs do not: a write
clock pin and a D/C pin. Both are given GPIO8, the one unrouted pin; a
first attempt without a write clock pin was refused with
ESP_ERR_INVALID_ARG. That cost nothing: the bus is set up at the first
frame, not at boot, so the probe kept running and nothing was lit.

By the current (dark at the end: 1.90 A, fan included):

| Command | Shown | Rail | Added |
|---|---|---|---|
| `l1` to `l8` | one lane white at level 16, the rest dark | 2.19 to 2.23 A | 0.29 to 0.33 A each |
| `w8` | all eight lanes white at level 8 | 3.25 A | 1.35 A |
| `k`, twice | a bar of four LEDs down all lanes together | | 81 frames in 1350 ms: 60.0 per second |

- Every lane takes data and draws what the model expects (0.35 A for a
  lane at level 16, 1.41 A for all eight at level 8, both a few percent
  high).
- **60 frames per second holds**, each frame encoded and sent in its
  16.7 ms slot, with Wi-Fi and the console running.
- No I²C error; the TMP102s read 28.0 and 27.9 °C at the end.
- At the bench: the lanes lit one after the other from top to bottom,
  each a clean band of eight rows; the white over the whole matrix was
  even, with no dead or wrong-coloured LED; the eight bars ran in step
  from start to end, without flicker or stray pixels.

Limits: white only, levels 8 and 16, a few seconds each; one contract; no
look at the data lines themselves (the scope sat on the rail); frames
with a moving pattern for 1.35 s at a time, not sustained.

### Load run at the 20 V contract (2026-12-19, 16:50 to 16:54)

cc:8c in the assembled badge on the power bank, 20 V × 3 A contract, limit
set to 10 A, fan running. `host/load_run.py` showed all lanes white at
rising levels (5 s at level 8, 12 s each at 16, 24 and 32, 10 s at 40),
then 30 s dark with the fan on. The figures are means over the second half
of each step; the input is U2's reading.

| Level | Rail | Model | Input | Out | In | Out/in | TMP102 at the end |
|---|---|---|---|---|---|---|---|
| 8 | 5.03 V, 3.28 A | 3.31 A | 20.32 V, 0.96 A | 16.5 W | 19.5 W | 0.84 | 28.8, 28.4 °C |
| 16 | 5.02 V, 4.66 A | 4.72 A | 20.28 V, 1.41 A | 23.4 W | 28.5 W | 0.82 | 29.1, 28.1 °C |
| 24 | 5.01 V, 6.06 A | 6.13 A | 20.26 V, 1.83 A | 30.4 W | 37.0 W | 0.82 | 29.2, 28.2 °C |
| 32 | 5.02 V, 7.48 A | 7.54 A | 20.20 V, 2.27 A | 37.5 W | 46.0 W | 0.82 | 30.0, 28.5 °C |
| 40 | 5.00 V, 8.85 A | 8.95 A | 20.16 V, 2.66 A | 44.3 W | 53.6 W | 0.83 | 30.4, 28.9 °C |

- **The rail holds 5.00 to 5.03 V up to 8.85 A, 44 W.** No switch-off, no
  I²C error.
- The current follows the model (1.9 A for the dark matrix and the fan,
  plus 5.85 mA per colour) within 1 to 2 %.
- VBUS at the board falls by 0.16 V at 2.66 A.
- **Out/in is 0.82 to 0.84 at every step, and it was 0.85 at 3.3 A from
  the 9 V contract.** If that were the buck's efficiency, it would be far
  below the 93 % the design aims for, with 9 W lost on the board at the
  top step. A ratio that is the same at 9 V and at 20 V, and from 16 to
  54 W, looks more like a scale error in one of the two current readings
  than like a converter: U2's CURRENT reading about 12 % high (its sense
  resistor is 5 mΩ, and a milliohm of copper in the sense path would do
  it) would put the buck at 95 %. Neither is shown. The board sensors rose
  by 1.6 K in the minute, which does not decide it. **Open until the
  input power is measured independently** (the bank's display, a USB-C
  meter, or a meter in the 5 V path to check the INA226).
- On the scope, in a second pass at level 32 (7.46 A, capture 165333,
  70 ms window, forced): 27 mV between the 1st and 99th percentile,
  5.3 mV rms. A 28 µs capture meant for the same load (165359) was taken
  after the lanes had gone dark: 31 mV, 4.4 mV rms at 1.9 A.
- After both passes the board sensors read 31 °C. How warm the matrix got
  was not measured: it has no sensor.

Limits: white only; at most 12 s per level and 24 s at level 32; nothing
above 8.85 A (the contract's budget is 10.8 A, and 3 A at the input is
the bank's limit); one board.

### IMU and microphone (2026-12-19, 17:00 to 17:03)

cc:8c in the assembled badge, lying still, 20 V contract, from the probe's
report lines (one accelerometer and gyro sample and one 64 ms microphone
window per report, 12 reports per condition):

| Condition | Accelerometer | Gyro | Microphone, left slot |
|---|---|---|---|
| All off | −0.017, −0.009, −0.971 g; spread 2, 1, 11 mg | +1.32, −1.93, −0.16 dps; spread up to 0.18 | −71.5 dBFS (−78.2 to −62.6) |
| Fan on, LEDs dark (1.92 A) | −0.016, −0.009, −0.980 g; spread 1 mg | +1.40, −1.97, −0.18 dps; spread 0.05 | **−37.6 dBFS** (−38.0 to −37.2) |
| Fan on, all lanes at level 16 (4.67 A) | −0.016, −0.009, −0.979 g; spread 1, 3, 9 mg | +1.57, −2.18, −0.23 dps; spread up to 0.32 | −37.5 dBFS (−37.9 to −37.2) |

- **IMU:** answers, reads 0.97 to 0.98 g on its z axis with the badge
  lying flat, and does not notice the fan. The gyro's rest offset is
  about +1.4, −2.0, −0.2 dps. All 9400 readbacks of its known registers
  were right. Its temperature reads 26 °C where the TMP102s read 30 °C.
- **Microphone:** answers on the left slot, and the right slot is exactly
  0, as wired. **The fan raises its level by 34 dB**, from −71.5 to
  −37.6 dBFS; by the part's sensitivity (−26 dBFS at 94 dB SPL) that is
  about 82 dB SPL at the port, where a quiet room read 48. The port sits
  in the fan's air stream. Lit LEDs add nothing to it.

**The fan's noise by octave** (17:06, the probe's new `s` command: 16
windows of 64 ms, Hann, dBFS per octave band; two or three runs each,
which agree within 1 dB except in the quiet room):

| Band | 31 | 63 | 125 | 250 | 500 | 1k | 2k | 4k | 8k | All |
|---|---|---|---|---|---|---|---|---|---|---|
| All off | −85 | −86 | −85 | −84 | −85 | −90 | −91 | −87 | −85 | −76 |
| Fan on, LEDs dark | −55 | −49 | −47 | −50 | −51 | −50 | −43 | −43 | −48 | −37.4 |
| Fan on, lanes at level 16 | −57 | −50 | −46 | −50 | −51 | −50 | −43 | −43 | −48 | −37.3 |

- **The fan's noise is broadband**, 30 to 48 dB above the quiet room in
  every octave and strongest around 2 to 4 kHz, with its strongest single
  line at 109 Hz. It is not rumble that a high-pass filter would remove.
- By the part's sensitivity a band at −43 dBFS is about 77 dB SPL at the
  port. Sound has to come close to that in a band to show there; the noise
  is steady, so subtracting its known level per band is an option for the
  firmware, and so is moving the port out of the air stream.
- Lit LEDs change nothing in any band.
- Whether this is sound, air blowing across the port, or the fan's motor
  coupling in electrically is not separated.

**A sound test without sound** (18:11, before the two runs above). Fan on, one spectrum every
1.6 s: six with the matrix dark, then lane 1 was lit as the cue to make
sound near the badge. The cue was not understood, and no sound was made.
The spectra changed all the same, about 8 s after the lane was lit, and
stayed changed for nine readings (14 s):

| Band | 31 | 63 | 125 | 250 | 500 | 1k | 2k | 4k | 8k | All |
|---|---|---|---|---|---|---|---|---|---|---|
| First six readings | −58.2 | −50.2 | −47.2 | −50.0 | −51.4 | −50.3 | −42.9 | −43.0 | −48.3 | −37.6 |
| The nine changed readings | −57.5 | −49.6 | −45.5 | −47.2 | −48.2 | −47.1 | −42.2 | −45.3 | −48.9 | −37.0 |
| Change, dB | +0.7 | +0.6 | +1.7 | +2.8 | +3.2 | +3.2 | +0.7 | −2.3 | −0.6 | +0.6 |

- This says nothing about sound against the fan; that test is still to
  do.
- **The fan's noise at the port is not constant.** With nobody making a
  sound, the 250 Hz to 1 kHz bands rose by about 3 dB and the 4 kHz band
  fell by 2.3 dB, where the first six readings stay within 0.5 dB of each
  other. The lit lane is not a likely cause: the change came 8 s after it,
  and all lanes lit changed no band above 63 Hz by more than 1 dB in the
  table above.
- What changed physically was not recorded (the run kept only the spectra,
  not the IMU's readings). The user took the run for the IMU test, so the
  badge may well have been picked up and turned. A fixed noise level per band, subtracted in
  firmware, would have been off by 2 to 3 dB here.

**Sound against the fan** (18:31, the badge lying flat, as the user says and
the accelerometer shows, scope probe removed). Fan on, one spectrum about every
1.9 s: eight in silence, then lane 1 lit as the cue and 16 more, then
four with the matrix dark again. The sound started at the seventh
reading after the cue and lasted to the 16th:

| Band | 31 | 63 | 125 | 250 | 500 | 1k | 2k | 4k | 8k | All |
|---|---|---|---|---|---|---|---|---|---|---|
| Fan only, before (8 readings) | −57.9 | −50.1 | −47.3 | −50.5 | −51.9 | −50.6 | −43.0 | −42.7 | −47.9 | −37.6 |
| With sound, median of 9 | −57.1 | −50.2 | −44.0 | −46.1 | −40.7 | −46.3 | −42.5 | −42.3 | −47.4 | −35.1 |
| With sound, strongest reading | | | −41.2 | −43.0 | −31.6 | −40.0 | −41.3 | | | −29.9 |
| Fan only, after (4 readings) | −58.6 | −51.2 | −47.5 | −50.6 | −51.7 | −50.4 | −42.8 | −42.4 | −47.8 | −37.5 |

- **Sound shows through the fan's noise from 125 Hz to 1 kHz:** by 11 dB
  in the 500 Hz band (20 dB at its strongest), and by 3 to 4 dB in the
  bands next to it. The strongest frequency moved from the fan's 109 Hz
  to between 156 and 656 Hz. By the part's sensitivity the 500 Hz band
  then held about 79 dB SPL at the port, 88 at its strongest.
- **Nothing shows at 2 kHz and above** (changes of 0.5 dB or less), where
  the fan's noise is highest, about 78 dB SPL per band. The sound was the
  user talking, 10 to 20 cm from the badge, and speech carries little up
  there: this shows that speech at that distance does not clear the noise
  above 2 kHz, not that those bands are deaf.
- Talking at that distance is roughly 75 to 85 dB SPL, so the 79 measured
  says the microphone's scale is about right. By distance alone the same
  voice at 1 m would be 16 dB weaker, about 63 dB SPL in the 500 Hz band,
  under the fan's 68 there: **conversation at arm's length and beyond
  would not show.** That is reckoned, not measured.
- The level over all bands rose by 2.5 dB (8 dB at its strongest): a
  plain level meter sees this sound, but only just.
- **With the badge lying still the fan's noise held within 0.5 dB** in
  every band from 125 Hz up, before and after the sound, over a minute.
  So the shift in the run without sound, below, most likely came from the
  badge being handled. A fixed level per band can then serve as the floor
  in firmware, with a few dB of margin for handling.
- The rail's 30 s hold ran out right after the 16th reading, because a
  reading takes 1.9 s and not the 1.1 s the run was planned with. It was
  switched on again within the second, with the fan still turning, and
  the four readings after it match the eight before.

**IMU axes** (18:14, rail off, scope probe removed, the badge turned by
hand; one sample per 0.6 s). Five positions were held, each for 2 to 11 s:

| Position | x, g | y, g | z, g |
|---|---|---|---|
| 1. Lying flat | −0.005 | +0.006 | −0.978 |
| 2. | −0.04 | +1.005 | +0.04 |
| 3. | −1.016 | +0.00 | +0.03 |
| 4. | +1.000 | +0.03 | +0.10 |
| 5. (2 s, not settled) | −0.05 | −0.98 | −0.17 |

- **All three accelerometer axes work**, and each reads 1 g within 2 %
  when it points up or down (x: −1.016 and +1.000; y: +1.005 and about
  −0.98; z: −0.978, one direction only).
- **All three gyro axes respond** (up to 140 dps in the turns) and return
  to the rest offset. The gyro's sign agrees with the accelerometer's:
  tipping the badge from flat to position 2 read −95 dps about x while
  the 1 g moved from −z to +y, which is what the right-hand rule gives.
- **Axes of the badge**, taking position 1 as flat with the LEDs up and
  position 2 as upright as worn, which was the order asked for: **+y
  points to the top edge, +z out of the back towards the wearer, and +x,
  which follows from those two, to the left edge as seen from the
  front.** Position 3 then stood on that left edge and position 4 on the
  right one, position 5 was upside down. +z out of the back agrees with
  the layout: U9 is on the PDB's top side, which faces the wearer.
- Not compared with the axes drawn in the LSM6DS3TR-C's datasheet.

A first attempt at the two rail-on conditions recorded nothing of use: the
board had restarted at 17:00:31 (uptime 12 s at 17:00:43, contract back at
5 V, U2 healthy), so the rail stayed off, and the commands' replies were
not looked at. The restart was the board being replugged by hand.

### microSD (2026-12-19, 18:48 to 18:50)

cc:8c in the assembled badge, rail off, on the 5 V contract. The card: a
128 GB one (it names itself SN128), sold as exFAT, which the FAT library
of this build cannot read (`FF_FS_EXFAT` is 0 in the prebuilt ESP-IDF
libraries). `host/sdcard.py` made it FAT32 on the PC (one partition, 32 KB
clusters) and put a 4 MB `test.bin` on it, CRC-32 73518964. Then, with the
probe's `c` and `C` commands, 1-bit SD mode:

| Bus clock | First 2 MB, raw | `test.bin` through FAT | CRC-32 | 1 MB written | Read back |
|---|---|---|---|---|---|
| 20 MHz (3 runs) | 2.32 MB/s | 2.42 MB/s | right, 3 of 3 | 2.00 MB/s | the same |
| 40 MHz (3 runs) | 4.34 MB/s | 4.72 MB/s | right, 3 of 3 | 3.58 MB/s | the same |

- **The socket works**, reading and writing, at both speeds. The card
  still mounts and reads correctly after the two write tests.
- **4.7 MB/s at 40 MHz**, ten times the 0.46 MB/s that video at 60 frames
  per second needs, and what the spec expected of one data line.
- Without a card the check ends in `ESP_ERR_TIMEOUT` and the probe
  carries on.
- **Cards above 32 GB must be made FAT32** as long as the firmware uses
  the prebuilt libraries; exFAT needs them built with it switched on.
- Limits: one card, one board, about 70 MB read and 5 MB written in all.
  Nothing was read while frames go out: the probe sends none while it
  reads, so the matrix only held what it showed (see below).
- The board had restarted about 8 s before the first check (by its
  uptime), while the card was being put in. Whether it was replugged or
  the card's insertion reset it is not recorded.

**With the rail on and the matrix lit** (18:54 to 18:56, 20 V contract,
fan running, all lanes white, bus clock 40 MHz; one `C40` and one `c40`
per level):

| Matrix | Rail | First 2 MB, raw | `test.bin` | CRC-32 | 1 MB written | Read back |
|---|---|---|---|---|---|---|
| Dark, before | 5.04 V, 1.92 A | 4.34 MB/s | 4.72 MB/s | right | | |
| Level 16 | 5.02 V, 4.67 A | 4.34 MB/s | 4.72 MB/s | right, 2 of 2 | 3.49 MB/s | the same |
| Level 32 | 5.01 V, 7.48 A | 4.34 MB/s | 4.72 MB/s | right, 2 of 2 | 3.55 MB/s | the same |
| Dark, after | 5.04 V, 1.79 A | 4.34 MB/s | 4.72 MB/s | right | | |

- **The buck, the fan and 7.5 A into the matrix do not disturb the
  card:** the rates are the same to the last digit as with the rail off,
  and every checksum and read-back is right.
- The board sensors read at most 29.8 °C; each level was lit for about
  15 s.
- Still open: reading the card while frames are being sent, which is
  what playing video from it means. The probe cannot do both at once.

## Open theories and next steps

**Current plan (2026-12-17, 21:15).** The level shifter of steps A to C is
not needed to make U2 start; keep those steps only as background.

I. **Carry on with the bring-up on a PD source.** Step 2 of
   `docs/pdb-spec.md` §8 (ask U2 for a contract over I²C) was blocked only
   by the stuck starts. On a charger the board's USB-C port carries no
   data, so the probe reports over Wi-Fi as well (see "Tools"). Done on
   2026-12-17 for 9, 12, 15 and 20 V (see "PD contracts on a charger").
   Open: 28 V. It needs a 240 W (5 A, EPR) cable, which the bench does
   not have; with the cable at hand the bank offered 3 A PDOs only.
   Step 3 is done as far as the bench allows: the 5 V buck regulates
   without a load and into the matrix (see "5 V rail without a load" and
   "5 V rail with the matrix"). Step 4 is done as far as the probe goes:
   all eight lanes take data through LCD_CAM at 60 frames per second (see
   "Lane 1" and "All eight lanes"). The rail has carried 8.85 A from the 20 V contract (see
   "Load run at the 20 V contract"). Open: the buck's efficiency, which
   reads 83 % by U2's figures and needs an independent input
   measurement; sustained load and frames, with the matrix's temperature
   watched; and the 28 V contract, which waits for a 240 W cable. After that the bring-up list
   of `docs/pdb-spec.md` §8 is through and the real firmware is next. To
   keep in mind: over-current is only checked once per report, about
   0.6 s; the INA226's alert is not used yet.
II. **Find out which sources give a hard edge.** A PC's USB-C port with a
   C-to-C cable, a power bank, the hub. That decides how often a user or
   the bench will meet the fault: flashing and debugging over USB happen
   on exactly such ports, and a stuck U2 corrupts the shared I²C bus.
III. **Decide whether to soften the edge on the board.** An inrush
   limiter at the VBUS input (it has to pass 28 V and 5 A) would do it and
   would also keep the board from sagging a hub. A filter on U2's VCC pin
   alone is not an option: VCC is the low side of the 5 mΩ current sense.
   This changes the design and needs an ADR.
IV. **cc:d8:** either fit the second FET on SDA, which puts U2 back on the
   bus through a shifter, or undo the rework. Not urgent.
V. Automated power cycling (step B below) is still worth having for II
   and III.

Older list, steps A to C first, as written before the supply-ramp result. Steps 0 to 5 are the list from the morning of
2026-12-17, kept for the measurements they describe; most of them only
matter if A fails.

A. **Level shifter on cc:d8.** Connect U2's two stubs (already on V5V
   through 10 k) to the bus through a level shifter: two BSS138 with the
   gates on +3V3, or a BSS138 or PCA9306 module with its high side on V5V.
   The bus side is on the Qwiic connector and on J6, so only the two stubs
   and V5V need soldering. No shifter part is needed for the test: one
   small N-MOSFET per line does it, and every PDB carries one (Q3, a
   2N7002 in SOT-23, which only inverts U2's INT). Per line: drain (the
   single pin) to U2's stub, source to the bus side of the cut, gate to
   +3V3; the 10 k to V5V and R4/R5 stay. The 74AHCT1G125 buffers on hand
   drive one way only and cannot carry SDA. Pass: U2 still starts cleanly every time, 0x52
   and 0x70 answer, and the bus stays clean.
B. **Count, do not guess.** Every result so far rests on a handful of
   plug-ins by hand. A switchable VBUS (a hub that `uhubctl` can switch, a
   Raspberry Pi's ports, or a bench supply with remote on/off) gives 50
   power cycles per configuration in minutes: `station.py` reads the
   verdict of an unmodified board from its probe, `watch.py` that of cc:d8
   from the scope. First numbers to get: cc:d8 as it is, cc:d8 with the
   shifter, one unmodified board.
C. **Decide the fix.** If A and B hold, the PDB needs the shifter: a bodge
   on the five boards (two cuts, two pull-ups to V5V, two FETs) and a
   board revision. That changes the design, so it needs an ADR; step 5
   below already says so.


0. **Cheap tests first.**
   (a) Put a scope probe on U2's SCL pin on cc:d8 (the stub between pin 5
   and the cut). It must sit at 4.8 V through a stuck start-up. If it
   floats or sits low, the rework never tested the pull-up theory.
   (b) On an unmodified board that is stuck, send `q` to the probe: it
   releases the bus for 8 s and counts U2's SDA pulses per second. Also
   hold the ESP in reset for a while. If U2 leaves the loop, bus traffic
   keeps it in and a quiet, pulled-up bus lets it out.
   (c) On the same stuck board, send `d` and diff the 0x70 dump against the
   healthy one above.
   (d) Plug a stuck-prone board into a PD charger with a C-to-C cable a few
   times and check VIN: a ramped VBUS that always starts cleanly points at
   the hot-plug edge rate.
   (e) Keep `capture.py` running on cc:d8 until a healthy start-up is on
   record, and compare its SDA timing with the 2.0 ms / 15.2 ms above.
   (f) Flip the USB-C plug and compare the stuck rate: DN (pin 18) floats
   next to CC1 (pin 17), and the plug orientation decides which CC pin
   jumps at plug-in. Touch pins 18/19 with a finger while plugging: if the
   odds move, a floating input decides.
1. **The part.** Swap U2 between cd:10 (rarely stuck) and cc:d8 (mostly
   stuck). cd:10 is no longer a known-good reference, so the swap needs
   many plug-ins per board to mean anything. If the fault follows the chip it is the part (lot, firmware,
   damage, counterfeit); if it stays, it is the board. Also photograph U2's
   top marking and date code on all five boards.
2. **Floating pins at start-up.** NC on 2, 10, 14 and 21, VSEL on 11, GPIO
   on 7, DP/DN on 18/19. Pin 2 sits between ISENP (VBUS, pin 1) and GND
   (pin 3); VSEL sits next to V18 (pin 12), and its "Reserved" codes are
   undocumented. With the board unplugged, measure pin 2 → 1 and 3 and pin
   11 → 12 with a needle probe (anything below a few MΩ is suspect). Then
   try DP/DN wired as in Figure 1.
3. **Power-on reset.** VBUS lingers at 0.8–2 V for minutes after unplugging.
   Plug-ins from 0 V fail too, but a few with VBUS discharged on purpose
   (100 Ω across C9 before plugging) would close the question.
4. **Diodes.** Ask their FAE with the evidence above: the loop timing, the
   V18 signature, the cut-and-pull-up result and 0x70.
5. Whatever the cause, the next PDB revision should follow Figure 1 for
   SDA/SCL (an I²C level shifter with U2's side on V5V) and DP/DN. That
   needs an ADR.

## Tools

- `firmware/bringup`: pinned to pioarduino 55.03.313,
  because `driver/i2s_std.h` needs Arduino 3.x. At boot it dumps U2's
  registers at 0x52 and 0x70 and configures the IMU with retries and INT1
  open-drain active-low, so IRQ shows U2's INT. Each report line has an
  IRQ low share and an edge log of SDA and IRQ. The IMU check reads back
  known registers (WHO_AM_I and CTRL1–3 = `6A 40 40 74`), so moving the
  board no longer counts as corruption. The CDC TX buffer is 4 KB, so the
  boot report survives the host's late port open. Single characters on the
  serial port run extras: `d` dumps all 256 registers of 0x52 and 0x70,
  timing each read into the gap between a stuck U2's SDA pulses; `1`–`4`
  abuse the bus (see theory 10); `q` releases the bus for 8 s and counts
  SDA falls per second. None of these writes to a device.

  For bring-up step 2: `p` prints U2's status, the negotiated and the
  measured voltage and current, and the source's PDOs; `r<n>` (for example
  `r2`) asks the source for fixed PDO n. That is the probe's only write to
  U2. It refuses PPS/AVS and anything above 28 V (`src/hardware/pd.h`, checked on the
  host by `test/test_pd.cpp`; the command is in the file's first lines).
  Each report line carries U2's measured voltage and current and the
  requested voltage, then the 5 V rail's voltage and current from the
  INA226 and both TMP102 temperatures (0x48 first). With the buck off the
  rail reads 0.00 V, 0.00 A; the TMP102s read 26.2 and 26.3 °C on cc:bc at
  20 V, on a board whose IMU says 20.5 °C and whose U2 says 28 °C.

  For bring-up step 3: `e` turns the 5 V buck on (GPIO45) for 30 s and has
  to be repeated to keep it on, so a lost console turns the rail off; `o`
  turns it off. `e` is refused unless the contract is 9 V or more, and
  every report turns the rail off if the contract drops, the INA226 reads
  more than 1 A (the limit for a first power-up without a load, a constant
  in `main.cpp`), a TMP102 reads more than 70 °C, or one of them cannot be
  read. A request (`r<n>`) for less than 9 V turns the rail off first. For
  what was exercised see "5 V rail without a load".

  Written on 2026-12-17 22:05 for the matrix as the load and run on cc:8c
  on 2026-12-19 (see "5 V rail with the matrix"): the eight
  LED data lines (GPIO 4–7, 15–18) are held low from the start of
  `setup()`; `a<n>` sets the rail's current limit in amperes (it boots at
  1 A), and the limit in force is never more than 90 % of the contract's
  power at 5 V (10.8 A at 20 V × 3 A) or the buck's 26 A; the report shows
  it (`rail ON 5.01 V 0.00 A of 4.9 A`). The buck's enable is released at
  boot and before an OTA update: a restart from software keeps the GPIOs
  as they were, so the build of 2026-12-17 (e736ba7, still on cd:10 and
  cc:bc) would most likely leave a running rail on, unwatched, through an
  OTA update or a crash. That is read from the sources, not measured. `e` also refuses a contract reading above 28 V: a stuck U2 disturbs the bus, and a read of all ones would otherwise pass as a contract.

  `s` prints the microphone's level in nine octave bands (31 Hz to 8 kHz)
  and its strongest frequency, averaged over about a second
  (`src/hardware/spectrum.h`, with its own small FFT, checked by
  `test/test_pd.cpp`).

  `c<MHz>` checks the microSD card at that bus clock (`c` alone: 20 MHz;
  `c40`: high speed): it asks the card who it is, reads its first 2 MB
  for the rate, mounts a FAT file system, lists up to eight names and
  prints the size and CRC-32 of `test.bin`. It writes nothing. `C<MHz>`
  does the same and then writes 1 MB to `probe.bin`, reads it back and
  deletes it. The FAT library of this build has no exFAT, which cards
  above 32 GB are sold with; `host/sdcard.py DEVICE` makes such a card
  FAT32 on the PC (everything on it is lost), puts the files of `sd/` and `test.bin` on it and
  prints the CRC-32 to expect. It works through udisks, without root, and
  needs `mkfs.vfat` (dosfstools) installed; it refuses anything but
  unmounted, removable USB media (`sdcard.py check` runs that rule).

  `F<name> <bytes> <CRC-32>` puts a file on the card in the badge, over USB
  only; `host/sdput.py` speaks it (ADR 0016). It switches the rail off. After
  it, and after Doom or a video, `c` works again only after a reset. On
  cc:8c the three videos took 24 s (2026-12-27).

  `f` is not a test but a toy: a little fluid on the matrix
  (`src/effects/fluid.h`, a particle and pressure-grid model, checked by
  `test/test_pd.cpp`: it lies level, and follows a 30 degree tilt). Since
  2026-12-21 it is an app of the badge's mode (`u`, below), and `f` starts
  that mode with the fluid. The accelerometer says which way is down; the
  top button (SW1) pours more in at the edge that is up, the bottom button
  (SW3) lets it out where the edge is down. No colour goes above 16 of
  255. On cc:8c it reached 33 frames a second with 1200 particles (23 ms
  per step), as its own command before 2026-12-21; the water moves by the
  time each frame took, so it keeps its pace.

  `i` takes a picture from the host and shows it until the next frame or
  until the rail goes off: `host/show.py ADDRESS SECONDS IMAGE...` sends
  images of 40 by 64 pixels, scaled to the 0 to 16 the probe allows per
  colour (it cuts anything higher down to 16), several in turn, and keeps
  the rail's hold time from running out meanwhile. For trying artwork on
  the real LEDs. A picture appears about a second after it is sent: the
  probe takes one command per report.

  `m` is the mascot (`src/effects/mascot.h`, checked by `test/test_pd.cpp`): the
  character of the user's sheet as a bust, drawn 60 times a second from
  layered parts on a canvas of three points per LED. The body is fixed to
  the badge; the head turns on a sprung neck to stay level with the world
  (up to 50 degrees), the goggles swing on their strap, and past the
  neck's reach a hand takes hold of the frame. Eyes, brows and mouth are
  drawn from a few numbers that glide between moods: calm, shock (shaken,
  or a bang), strain and panic (tilted far, upside down), dizzy, groove
  (beats of music), drowsy and asleep (left lying). The head's artwork is
  traced from the sheet by `host/mascot_art.py` into `src/art/mascot_art.h`;
  `host/mascot_preview.cpp` and `.py` render it on the PC. It is an app of
  the badge's mode too, and `m` starts that mode with the mascot. The top
  and bottom buttons make it brighter and dimmer (the mode's LIGHT step);
  `g<n>` sets its gamma in tenths (16). As its own command, before
  2026-12-21, on cc:8c a frame was drawn in 8 ms, while the last one was
  sent, at 60.0 frames a second.

  `u` starts the badge's mode (`src/core/badge.h`, checked by
  `test/test_pd.cpp`, [ADR 0008](adr/0008-badge-mode-menu-and-simulator.md))
  with the app chosen last. In an app the three buttons (SW1, SW2 on
  GPIO47, SW3, top to bottom) are the app's; the middle one held for 2.5 s
  opens the menu, with a bar along the top row while it is held. In the
  menu the top and bottom buttons move the cursor and the middle one
  chooses: the apps under SHOW and PLAY (the README lists them), and
  under SET, LIGHT (brightness in 8 steps, 4 as each app was tuned) and
  SOUND (whether apps hear the microphone). The menu closes on its own
  after 30 s. `b<n>` sets the LIGHT step. The choices are kept in NVS. It
  is refused unless the current now plus 2.8 A (every LED white at 16)
  fits the limit in force. It keeps the rail's hold time from running out,
  checks the rail four times a second and prints a line every second; `o`
  ends it. `pio run -e badge` builds the same firmware as the badge itself:
  no port 23, and Wi-Fi with OTA only after the menu's WIFI line or `n1`
  switches it on (ADR 0011); it asks the source for its highest
  fixed contract up to 20 V, allows the rail 6 A and starts the mode on its
  own, at boot and every 10 s while the rail is off (`o` or a picture from
  `i` stops that until `u`). It waits for 9 V measured on VBUS, and switches
  the rail off again if the mode is refused. The watchdog is paused while a
  console command runs. It is flashed over USB. Not yet run on a board.

  `x1` runs the radio to another badge without an app, so without the rail
  (ADR 0015): a line a second with the other badge's name, the signal both
  ways, the zone and the shared clock. Wi-Fi and MEET are off meanwhile,
  port 23 with them.
  `x0` ends it. Run on cc:8c on 2026-12-27 without another badge: it starts
  with 97 kB of internal RAM left and gives the radio back to Wi-Fi and MEET.

  For bring-up step 4, on cc:8c since 2026-12-19 16:40 (`src/hardware/led.h`, also
  checked by `test/test_pd.cpp`): all eight data lines are driven together
  by the LCD_CAM peripheral (see "All eight lanes"; until 16:39 it was
  DATA1 alone through the RMT peripheral). `w<n>` shows all lanes white at
  level n of 255 (`w0` is dark), `l<n>` lane n alone at level 16 (lane 1 is
  the top eight rows). Both are refused with the rail off, and if the
  current now plus what the frame is expected to add (5.85 mA per colour
  at full level, as measured) is over the limit in force. `k` runs a bar
  of four LEDs down all lanes at 60 frames per second and prints the rate
  it reached. The report line ends with `lanes` and the eight levels.

  With a git-ignored `src/wifi_secret.h` (`#define WIFI_NETWORKS` as
  `{"SSID", "password"}` pairs, as many as wanted, and `#define OTA_PASS`
  as a string) the probe joins the strongest of those networks in range
  (ADR 0011), prints its network, MAC,
  address and signal strength in every report line, mirrors its output to
  one TCP client on port 23 and takes the same commands from it, without a
  login. It also accepts password-protected OTA updates (`pio run -t upload
  --upload-port <address>` with `PLATFORMIO_UPLOAD_FLAGS=--auth=<OTA_PASS>`).
  Without the file it builds without Wi-Fi.
- `firmware/bringup/host/` (Python 3, pyserial; Pillow for screenshots):
  - `station.py`: logs every board that appears on any `/dev/ttyACM*`, keyed
    by MAC (the USB serial number), into `boards.log`.
  - `net.py`: the probe's console from the PC, over Wi-Fi or USB (`net.py
    <address or /dev/ttyACM0> <seconds> [command]`); the PC has no `nc`. Used for the contracts of
    2026-12-17. An OTA update of cd:10 worked the same evening.
  - `ripple.py`: peak to peak and rms of CH1 from captures taken AC
    coupled.
  - `load_run.py`: all lanes white at rising levels, each for a set time,
    with a table of rail and input figures per level, then dark with the
    fan on, then off. Stops early if the probe switches the rail off or
    refuses a frame, or a board sensor passes 55 °C. `load_run.py check`
    tests its parser without a board.
  - `scope.py`: UNI-T UPO1104 access with workarounds for its USBTMC quirks
    (documented in the file), among them the trigger source command
    (`:TRIGger:SOURce CHANnel<n>`, so the scope can trigger on any channel).
    `--selftest` checks the read path against the scope.
  - `capture.py`: records each plug-in trigger as JSON, 700 points per
    channel at the timebase set on the scope. `--force` triggers at once,
    as a check without a plug-in; `--once` stops after one capture. It
    starts the scope (`:RUN`) before arming, since a scope left in STOP did
    not arm on 2026-12-19. It retries a read that comes back empty
    and survives a lost capture; before 2026-12-17 17:25 one such reply
    ended it, which cost five plug-ins.
  - `verdict.py`: classifies the captures as stuck or healthy
    (`test_verdict.py`). It expects the probe placement used until
    2026-12-17 17:00.
  - `watch.py`: for the placement since then (CH1 U2's SDA pin, CH2 U2's
    SCL pin). Polls the scope every 5 s and logs off, healthy or stuck, so
    it needs no trigger; `watch.py check` tests the classification without
    a scope.

  The host tools were rebuilt from the session after the scratch copies
  were lost. All of them except `station.py` were run against the scope on
  2026-12-17. Captures go to `firmware/bringup/host/captures/`, which git
  ignores.

  The scope's deep memory cannot be used: read out in RAW mode it comes
  back as 10240-point pieces, some from another moment, and two reads of
  one stopped acquisition differ (seen at 70K and 700K depth). The 1 µs
  VCC edges of theory 9 come from such records; each lies inside one piece,
  but nothing about the timing between channels was taken from them. For
  detail use a faster timebase: 20 µs/div gives 0.4 µs per point.
