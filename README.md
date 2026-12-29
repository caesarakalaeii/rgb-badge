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

### Matrix Bring-Up Test

[`test_animations/matrix_test/`](test_animations/matrix_test/) drives the matrix board from a plain ESP32 dev board, for use before the PDB exists. It has four firmwares:

- `test` (default): cycles through eight patterns: a chase along every chain, one colour per lane, solid red, green, blue and white, and a row and a column sweep. Brightness is fixed at 16/255, which the firmware estimates at about 5 A for a white frame.
- `stream`: shows 40 × 64 RGB frames sent over the serial port at 2 Mbaud, with an Adalight header. Brightness is up to 64/255 and is lowered for each frame that would go over the same 5 A estimate. It prints frames per second, brightness and estimated current once a second.
- `badapple`: plays Bad Apple!! in black and white on a loop from flash, at 30 fps, see [Bad Apple](#bad-apple).
- `segments`: static. Each chain of 8 rows shows its DATA number five times across, upright, so a correctly wired board reads 1 to 8 from top to bottom (`pio run -e segments -t upload`).

Both share the power budget in `src/matrix.h`: every frame stays at or below half of a 10 A supply by the firmware's estimate, and the build fails if the limits are changed so that it doesn't.

Wiring: DATA1–DATA8 (J1 pins 8–1) go to GPIO 32, 33, 25, 26, 27, 14, 12, 13. J1 has no ground pin, so tie the ESP's GND to the supply's GND.

```bash
cd test_animations/matrix_test
pio run -t upload        # build and flash the test patterns
pio device monitor       # pattern names and estimated current; space holds a pattern
python3 test_mapping.py  # checks the firmware's x/y mapping against the PCB
```

#### Doom

`doom/` builds [doomgeneric](https://github.com/ozkl/doomgeneric) (pinned commit, Xlib window, no sound) with the shareware DOOM1.WAD and sends every frame it can to the badge. Doom's 320 × 200 picture is averaged down to 64 × 40 and turned a quarter turn, so hold the badge with its top edge to the left. The title screen plays the demos on its own; play with the arrow keys, Ctrl (fire), Space (use) and Enter/Escape (menus). F11 raises Doom's gamma if the badge looks too dark. It needs a C compiler, libX11, git and curl.

```bash
cd test_animations/matrix_test
pio run -e stream -t upload  # flash the stream firmware
make -C doom                 # fetch, build and start Doom (PORT=/dev/ttyUSB0 by default)
```

#### Bad Apple

The `badapple` firmware plays `test_animations/bad_apple.mp4` from the ESP32's flash on its own, no PC needed. Before each build, `badapple.py` has ffmpeg shrink the 4:3 video to 53 × 40, cut it at mid grey into black and white, and turn it a quarter turn like Doom (hold the badge with its top edge to the left), as 6572 frames of 320 bytes (2.1 MB, so it uses the 3 MB `huge_app.csv` partition of a 4 MB ESP32). White is drawn at the test firmware's brightness of 16/255, so the brightest frames, which are all white, draw the same as the test's white pattern, about 20 W on the bench. It prints the frame, frames per second and estimated current once a second. It needs ffmpeg.

```bash
cd test_animations/matrix_test
pio run -e badapple -t upload  # convert the video, build and flash
python3 test_badapple.py       # checks every frame the firmware reads against the video
```

### Badge Firmware

`firmware/bringup/` builds two firmwares for the PDB from one source. Networks and passwords are set on the badge's settings page (SETUP in its menu). To build some in, create the git-ignored `src/wifi_secret.h` with `#define WIFI_NETWORKS {"SSID", "password"}, {"SSID", "password"}` (as many networks as wanted) and `#define OTA_PASS "..."`. To stream pictures, add `#define STREAM_PASS "..."`. It must differ from `OTA_PASS`, because the stream sends it unencrypted.

- `pdb`: the bring-up probe for the bench. It has a serial and Wi-Fi console with commands for the PD contract, the rail, the LEDs, the IMU, the microphone and the microSD card ([`docs/pdb-bringup-u2.md`](docs/pdb-bringup-u2.md)).
- `badge`: the badge itself. Its Wi-Fi is off until the menu's WIFI line switches it on; then it takes OTA updates and streams, but opens no TCP console ([ADR 0011](docs/adr/0011-wifi-in-the-badge-build.md), [ADR 0017](docs/adr/0017-the-badges-own-network.md)). At boot it asks the power bank for its highest fixed contract up to 20 V, switches the 5 V rail on with a 6 A limit and starts the badge's mode. While the rail is off it tries again every 10 s ([ADR 0008](docs/adr/0008-badge-mode-menu-and-simulator.md)).
- `bims`: `badge` with only the apps in its `custom_apps` list in `platformio.ini`, and only the name badge's scenes in `custom_scenes`, in that order (`allchat`, `motto`, `iron`, `logo`, `citizens`, `emote`). Copy it to make your own selection. Leaving out DOOM also leaves out its engine, which frees 69 kB of internal RAM.

The badge's mode (`src/core/badge.h`) runs one app at a time and has a menu for choosing the app and changing the settings:

- In an app, all three side buttons belong to the app.
- Holding the middle button for 2.5 s opens the menu (5 s in DASH, BLEND and DOOM, where holding it is part of the game). A bar along the top row shows how long is left.
- In the menu, the top and bottom buttons move the cursor and the middle button chooses. The menu is one scrolling list under three headings: SHOW, PLAY and SET. SET has LIGHT (brightness, 8 steps; 4 is each app as tuned), SOUND (whether apps hear the microphone) and WIFI: OFF (the default), JOIN (the badge joins the strongest network in range that it knows, such as home or a phone's hotspot) or OWN (it opens its own network, `BADGE-` and four digits). With either, the settings page, OTA updates and streaming work.
- With WIFI on OWN the settings page is always at `http://192.168.4.1`, also while an app talks to another badge. SETUP shows the QR code and the password to join; both stay the same until the networks are forgotten in SETUP. The network has no internet, and MEET pauses while it is up.
- The menu closes on its own after 30 s.
- The badge keeps the app, the settings and each game's best score over a power cycle. They are stored by the app's name, so changing the app list does not mix them up. AQUARIUM keeps its limit and its number of fish in place of a score, so the settings page's reset of the scores resets them too.
- MEET (off by default) sends the badge's name over Bluetooth and notices other badges that do the same: KAOMOJI reacts to them, and SAVER says hello. Knocking two badges together is a high five. Anyone nearby can read the name while it is on.
- SETUP opens the settings page: name, colours, scenes, apps in the menu, networks and passwords. Scan the QR code on the matrix, or type the address under it. The badge uses a network it knows or, after 20 s, opens its own ([ADR 0014](docs/adr/0014-setup-and-the-settings-page.md)). On a network it shows its address, and the code opens the page there; on its own network the code first joins the phone and then opens the page. Once the page has given it a network, it changes over to that. The top and bottom buttons pressed together forget all networks and start again with the badge's own. Any single button closes SETUP. While WIFI is on JOIN or OWN, the page is there without SETUP too, for anyone on the same network, but networks and passwords only change while SETUP is open.
- On a network it knows, the badge has the same address every time, so the page can be bookmarked. If a phone's hotspot picks a new subnet when it is switched on, the first three numbers still change ([ADR 0014](docs/adr/0014-setup-and-the-settings-page.md)).
- The name is `UWU` until it is set. It can have up to 64 characters: one that does not fit runs through. MEET sends the first 16.
- No frame shows any colour above 16 of 255.

The sources are in `src/`: `core` (the mode, its menu and settings), `apps`, `art` (pictures and clips, mostly generated), `effects` (fluid, mascot, video) and `hardware` (LEDs, power, sound, Wi-Fi choice).

The apps, one header each (`src/apps/app_<name>.h`, listed in `src/core/apps.h`; `src/core/badge_app.h` is what an app may use):

| App | What it is | Buttons (top / middle / bottom) |
|---|---|---|
| SAVER | The name badge: the owner's name stands at the top at all times. Under it, scene follows scene, each with its own way in: All-Chat's ∞ with its colour snake (swirling in as LED particles) and its motto (scrolling up like chat), a smoking soldering iron that solders the words SOLDER WITH ME!, the official 40C3 logo (CC0, from the [40C3 style guide](https://events.ccc.de/congress/2026/infos/styleguide/)) with an eye that looks around and blinks (swirling in) and its motto (typed), and one of Caesar's emotes, which drives into frame and off again. `host/saver_art.py` converts `art/saver/` into `src/art/saver_art.h`; the name and the scenes are in `src/apps/app_saver.h`. | previous scene / pause / next scene |
| MASCOT | Caesar's character as a bust that reacts to tilt, shaking and sound | brighter / – / dimmer |
| KAOMOJI | The owner's name at the top, and under it big text faces driven by the mascot's moods: calm, shock, panic, dizzy, dancing to beats, asleep | cheer it up / colour theme / annoy it |
| FLUID | Water that stays level with the world | pour in / – / let out |
| AQUARIUM | ASCII fish, `><('>`, in water that stays level with the world, and so do they; shaking makes waves and frightens them. Young ones grow with time and food, and each dies of age after two to four hours. When another badge with AQUARIUM is near, the grown fish swim off to visit it, its fish come here, and the guests lay eggs that hatch ([Two badges](#two-badges)) | feed / most fish allowed, 1 to 10 (then top: more, bottom: fewer, middle: back) / take one out |
| BADAPPLE | Bad Apple!! sideways (top edge to the left), 4 greys, 30 fps, from the [microSD card](#files-on-the-card) (`host/badapple_art.py`) | back 10 s / pause / forward 10 s |
| DOOMDEMO | 80 s of Doom's own demo, recorded at 35 fps in colour, sideways, from the card (`host/doomdemo_record.py`) | back 10 s / pause / forward 10 s |
| CRYSIS | The first 48 s of a Crysis recording, in colour, sideways, from the card. `host/clip_art.py VIDEO NAME [START_S [SECONDS [FPS]]]` turns any video into such a file (the recording itself is not in the repo) | back 10 s / pause / forward 10 s |
| STREAM | Pictures streamed from a PC over Wi-Fi (`host/stream.py`, see [Streaming](#streaming)); the badge switches to it when a stream starts | – |
| RADAR | The other badge: how near it is, its signal, whether it comes or goes, and what it says about itself; greets it when it comes into range ([Two badges](#two-badges)) | – / picture or numbers / – |
| SYNC | A light show that badges near each other do in step, side by side as one wide picture; a change on one spreads to the other | next pattern / colours / swap left and right |
| JUMP | A goo blob bouncing up the Bilu-Factory's pipes; steered by tilt, or by the buttons | left / tilt or buttons (start screen) / right |
| FLAP | A goo droplet through steam pipes, sideways; a sharp upward jerk can flap too | motion on/off (start screen) / flap / – |
| REACT | Reaction test: the colour changes after a random wait, first press wins; two players or one | player 1 / one or two players / player 2 |
| DODGE | Circle a hexagon while walls close in; the walls pulse to the music's beat | anticlockwise / tilt on/off (start screen) / clockwise |
| TOWER | Stack swaying blocks; lean the badge against the sway and the gusts of wind | left / drop / right |
| SAFARI | The badge is a camera onto a 360° night jungle: turn it to find animals, take 6 photos | pan left / photo / pan right |
| DOOM | Doom, playable, sideways: the real engine ([doomgeneric](https://github.com/ozkl/doomgeneric), fetched and built into both firmwares by `doom/doom.py`; the host tests and the simulator show BADGE ONLY) and the shareware `DOOM1.WAD` from the microSD card as `/sd/doom1.wad` (FAT32). Starts at the first middle press, then carries on where it was. Tilt like a steering wheel to turn, tilt the top edge away or towards you to walk; top and bottom together open Doom's menu (top/bottom move, middle chooses). The bottom row is the health. | use / fire / strafe while held, next weapon when tapped |
| ECHO | A memory game: repeat a growing sequence of five signals, the three buttons and tilting left or right, each with its colour and place | the top, middle and bottom pads |
| BLEND | 2048 with colours: tilt to slide the tiles, two of a colour merge into the next of an 11-step ladder | up / held: shift (top left, bottom right) / down |
| CROSS | Get a goo blob across factory traffic and a river of goo into four pods; three lives, faster levels | hop left / hop forward / hop right |
| DASH | A rhythm runner, sideways: jump spikes and gaps to the beat, three levels and an endless mode | choose a level (start screen) / jump, held to keep jumping / choose a level |
| QUEST | A platformer, sideways: a small Caesar through four Bilu-Factory halls, stomping cleaning bots and sparks | run left / jump (held: higher) / run right |
| MAZE | Tilt a ball through generated mazes against the clock; holes from level 3 | start |
| DEFEND | Spam bots march on the chat and the All-Chat ∞ shoots back; shields, raids, waves | left / fire / right |
| SNAKE | A goo snake that grows as it eats; walls end it | turn left / tilt on or off (start screen) / turn right |
| DUEL | Rock, paper, scissors against another badge, first to two rounds ([Two badges](#two-badges)) | rock / paper, and start / scissors |
| TAG | One badge hunts the other; a touch swaps the roles. After 60 s the one that was it for less time wins | – / start / – |

Every app has its own host test, `test/test_<name>.cpp` (the videos share `test/test_video.cpp`, the apps for two badges `test/test_link.cpp`), and `test/test_pd.cpp` runs every app through 20 s of every input and prints how long a frame takes on the PC; the badge takes about 90 times as long.

```bash
cd firmware/bringup
pio run -e badge -t upload   # flash the badge over USB (a PC gives 5 V only, so the LEDs stay dark until it is back on a power bank)
PLATFORMIO_UPLOAD_FLAGS=--auth=OTA_PASS pio run -e badge -t upload --upload-port ADDRESS   # over Wi-Fi, with WIFI on JOIN, or on OWN at 192.168.4.1
for t in test/test_*.cpp; do g++ -std=c++17 -O2 -Isrc -o /tmp/t "$t" && /tmp/t || break; done   # every host test
```

#### Two badges

RADAR, SYNC, DUEL, TAG and AQUARIUM talk to another badge that runs the same app (RADAR sees one in any of the five). They need no network: the badges talk directly over the Wi-Fi radio, so with WIFI on JOIN a badge leaves its network while one of these apps runs: no OTA update, stream or settings page until it is left. With WIFI on OWN the badge's network stays up beside them. MEET pauses either way ([ADR 0015](docs/adr/0015-two-badges.md)).

- To start DUEL or TAG, knock the badges together, or press both middle buttons within 2.5 s.
- In AQUARIUM a visit starts by itself in the zones CLOSE and TOUCH and takes about half a minute; the next one can start two minutes later. A tank that is full, eggs included, gets no eggs. An empty tank gets a new fish when it is fed.
- How near the other badge is comes from its signal, in dB; the radio cannot tell the direction. RADAR shows the strength and the zone, TOUCH, CLOSE, ROOM or FAR. The limits are `LINK_ZONE_DBM` in `src/core/link.h`. CLOSE has been tried with two badges and fits; the others are still guesses.
- Both badges need the same version of this firmware's packets (`LINK_VERSION`), or they do not see each other.
- `x1` on the USB console runs the radio without an app and prints a line a second, for trying the signal without a power bank; `x0` ends it.

#### Files on the card

The videos and Doom's data are files on the microSD card (FAT32), not in the firmware ([ADR 0016](docs/adr/0016-videos-on-the-card.md)). Without its file an app shows NOT ON THE CARD (Doom: NO WAD); NO CARD, NOT FAT32, BAD CARD and NO MEMORY say what else can be wrong. An OTA update does not bring them, so put them on once for each badge, over USB:

```bash
cd firmware/bringup
python3 host/sdput.py /dev/ttyACM0                # all of sd/: Bad Apple, the Doom demo, Crysis
make -C ../../test_animations/matrix_test/doom doom1.wad   # Doom's shareware data
python3 host/sdput.py /dev/ttyACM0 ../../test_animations/matrix_test/doom/doom1.wad
python3 host/sdcard.py /dev/sdX                   # or, with the card in the PC: format it (EVERYTHING ON IT IS LOST) and copy sd/ to it
```

#### Streaming

`host/stream.py` puts the PC's screen, or a part of it, on the badge over Wi-Fi at 30 frames a second (up to about 40). It works with the bench firmware `pdb`, and with the `badge` build while its WIFI setting is on JOIN or OWN. It captures with `wf-recorder`, so it needs a Wayland compositor with wlr-screencopy (Hyprland, Sway). It shrinks the picture by area, doubles the colour, and turns it from sRGB into the LEDs' linear light. The badge takes the frames on TCP port 7777 after `STREAM_PASS` from `src/wifi_secret.h` (or `BADGE_PASSWORD`), switches to STREAM, and keeps its LIGHT setting ([ADR 0010](docs/adr/0010-picture-stream-over-wifi.md)).

```bash
cd firmware/bringup
python3 host/stream.py ADDRESS          # the whole screen, the badge turned sideways (top edge to the left)
python3 host/stream.py ADDRESS --pick   # a region picked with the mouse (slurp)
python3 host/stream.py ADDRESS --tall   # upright, 40 x 64
python3 host/stream.py ADDRESS --test   # moving colour bars
python3 host/stream.py check                   # the conversion, without a badge
```

#### Simulator

`firmware/bringup/sim/` runs `src/core/badge.h` in the browser. The page compiles the same C++ to WebAssembly and shows it on a 40 × 64 LED matrix. It has the three buttons (also on the arrow keys and Enter), tilt, lying flat, shaking and the PC's microphone. Its editor saves the files in `src/` and rebuilds; build errors appear on the page. A button flashes the `badge` build to a board on USB. The server answers only on 127.0.0.1 and never shows `src/wifi_secret.h`. It needs clang with the wasm32 target, wasm-ld and a WASI sysroot (Arch: `clang lld wasi-libc`; set `WASI_SYSROOT` if it is not in `/usr/share/wasi-sysroot`), and `nix develop` does not provide them yet.

```bash
python3 firmware/bringup/sim/serve.py        # then open http://127.0.0.1:8000/
node firmware/bringup/sim/test_sim.mjs       # end to end: server, build, menu and apps in WebAssembly, the server's guards
```

### Enclosure

`cad/enclosure/enclosure.py` writes `cad/enclosure/enclosure.step`: a back shell, a front ring, a fan cover, three button pins and a USB cable gland to print, with the matrix board and its caps and the PDB as reference blocks, and the real fan from `cad/enclosure/fan.step` (the right-hand fan, drawn in Onshape), as a starting point for editing in Onshape. The laptop's left-hand fan is the mirror image; `cad/enclosure/enclosure_left_fan.step` is the same badge around that fan, with its own `back_shell_left_fan.stl` and `fan_cover_left_fan.stl`. The front ring and the pins fit both. A MacBook Pro blower fan sits behind the PDB's lower half and draws fresh air through the side walls and the fan cover. It blows that air up past the PDB's parts, round a rounded corner at the top, and down a 4 mm channel, sealed along the PDB's edges, along the back of the whole matrix and out through the bottom wall ([ADR 0007](docs/adr/0007-active-cooling-and-enclosure.md)). The front ring plugs the matrix's two lanyard eyelets, so the channel's air stays in. Once the USB-C plug is in, a gland slides onto the cable and fills the opening in the top wall; it is printed for 4.0, 4.5 and 5.0 mm cables (`usb_gland_4.5.stl` and so on). Screws are M2 throughout: 6 mm for the PDB and the fan cover, 8 mm for the ring. There is no microSD or Qwiic hole: the badge comes apart to change the card. The script checks, for both fans, that each printed part is one piece, that the shell stays inside its outline and that no parts overlap, and writes the printed parts as STL in print orientation (`back_shell.stl` and `fan_cover.stl` back face down, `front_ring.stl` front face down, `button_pins.stl`, all three pins, on their flat tops, the glands on their flanges). The pins are loose plungers that reach the PDB's side buttons through the holes in the right wall; put them in from inside before the PDB, flange inwards. If a press does nothing or a pin rattles, turn `BUTTON_GAP`. The fan has 0.8 mm of room on each side, 0.3 mm above and below. The shell needs supports under the posts over the fan, the wall below the PDB, the fan plate, the top room's front wall and the rail over the button pins, all inside it; the bottom vents, the side intake slots and the button holes (pointed tops), H1's post and its web to the wall, the board's ledges and the other rails print without them.

```bash
uv run --python 3.13 --with 'build123d<0.15' python cad/enclosure/enclosure.py
```

`cad/enclosure/orca/` holds OrcaSlicer profiles for an Anet E12 (300 × 300 mm bed, 0.4 mm nozzle, Bowden, Marlin) and PLA: 0.12 mm layers, 3 walls, 210 °C, flow 1.18 (20 % over the calibrated 0.98, against the wall separation of the first prints), tree supports only where parts hang in the air. Orca has no Anet profiles of its own; the files also import into the Orca app. Two complete badges, one for each fan, are three plates: each shell (about 11 h 10 min each), then both rings, both fan covers, two sets of pins and two glands of each size together (about 4 h):

```bash
cd cad/enclosure
P="orca/anet_e12_machine.json;orca/anet_e12_process.json"; F=orca/anet_e12_filament.json
orca-slicer --load-settings "$P" --load-filaments $F --arrange 1 --orient 0 --slice 0 --outputdir gcode/shell back_shell.stl
orca-slicer --load-settings "$P" --load-filaments $F --arrange 1 --orient 0 --slice 0 --outputdir gcode/shell_left_fan back_shell_left_fan.stl
orca-slicer --load-settings "$P" --load-filaments $F --arrange 1 --orient 0 --slice 0 --outputdir gcode/parts front_ring.stl front_ring.stl fan_cover.stl fan_cover_left_fan.stl button_pins.stl button_pins.stl usb_gland_4.0.stl usb_gland_4.5.stl usb_gland_5.0.stl usb_gland_4.0.stl usb_gland_4.5.stl usb_gland_5.0.stl
```

Or all of it on one plate, about 26 h. Orca's arrange can't fit it, so `cad/enclosure/plate.py` lays the parts out by hand: the shells and rings in a pinwheel 17 mm or more from the bed's edges, and inside each ring a fan cover (1 mm narrower each side than the ring's opening for this), a set of pins and one gland of each size. It checks that the parts stay 2.5 mm apart (1 mm inside a ring), that the shells' brims stay off the rings and the purge line, and writes `one_plate.3mf`:

```bash
cd cad/enclosure
uv run --python 3.13 --with 'build123d<0.15' --with numpy-stl python plate.py
orca-slicer --load-settings "orca/anet_e12_machine.json;orca/anet_e12_process.json" --load-filaments orca/anet_e12_filament.json --arrange 0 --orient 0 --slice 0 --export-3mf one_plate_project.3mf --outputdir gcode/one_plate one_plate.3mf
```

`gcode/one_plate/one_plate_project.3mf` opens in the Orca app with the settings and the slice in it.

On a warped bed, keep to its middle: both shells on one plate (about 22 h, `--arrange 1` with `back_shell.stl back_shell_left_fan.stl`), and the small parts nested in the two rings (about 4 h), laid out by `plate.py small`, which writes `small_parts.3mf` to slice with `--arrange 0` like `one_plate.3mf`.

`cad/enclosure/export_boards.py` exports both boards from KiCad with their 3D models, placed where the enclosure puts them, into `cad/enclosure/boards.step`, and reports any real part that runs into either shell or either fan. The matrix gets its tall parts only, not the LEDs and 0603 caps. Most models come from the KiCad 3D library in `/usr/share/kicad/3dmodels` (Arch: `kicad-library-3d`); the library has none for the VH and CLIK-Mate connectors, the PDB's buttons and one QFN, so those parts are missing.

```bash
uv run --python 3.13 --with 'build123d<0.15' python cad/enclosure/export_boards.py
```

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

3. **Firmware Architecture** ([ADR 0008](docs/adr/0008-badge-mode-menu-and-simulator.md))
   - Done: 8-lane parallel output through LCD_CAM with DMA, 60 frames per second
   - Done: every frame capped at level 16 of 255; rail watchdog for contract, current and temperature
   - Done: badge mode with a menu (mascot, fluid, brightness, sound) and a browser simulator running the same code
   - Done in code, not yet run on a board: the `badge` build's own PD request and rail start-up
   - Open: the rail limit derated from measured temperatures, 28 V with a 240 W cable, more apps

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
**Last Updated:** 2026-12-21
