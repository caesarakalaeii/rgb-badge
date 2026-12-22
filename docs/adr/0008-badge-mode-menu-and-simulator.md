# ADR 0008: The badge's own mode, its menu, and a browser simulator

- Status: Proposed
- Date: 2026-12-21
- Changed by: ADR 0011 (Wi-Fi in the `badge` build, off by default)

## Context

Bring-up of the PDB is through (steps 1 to 4 of `docs/pdb-spec.md` §8,
see `docs/pdb-bringup-u2.md`). The badge is to be worn at 40C3 at the end
of December 2026. Until now everything on the matrix ran as commands of the
bring-up probe (`firmware/bringup/src/main.cpp`): `m` for the mascot, `f`
for the fluid. Each command had its own frame loop. Each needed the Wi-Fi
console to ask for a contract and switch the rail on. The console is an
open TCP port 23 without a login, and the probe also takes OTA updates. Both
are fine on a bench network and must not run at a congress.

The badge needs:

- to start on its own from a power bank,
- a way to choose what it shows, and a few settings, with its three side
  buttons,
- a faster way to work on that menu and its apps than flashing the board
  for every change.

The mascot and the fluid are already plain C++ headers without Arduino
(`mascot.h`, `fluid.h`). `test/test_pd.cpp` and `host/mascot_preview.cpp`
run them on the PC.

## Options considered

**Where the badge's mode lives:**

1. **A new PlatformIO project for the badge.** It would need the probe's
   rail control, PD requests, LED driver, IMU and microphone code, so that
   code would have to be split out of `main.cpp` or copied. Rejected for
   now: too big a change days before the congress.
2. **The probe with a build flag.** `-DBADGE` drops Wi-Fi and OTA and
   starts the badge's mode at boot. Rail, PD and watchdog code stay one
   copy, and the bench probe keeps working. Chosen.

**How the simulator runs the code:**

1. **A script language on the badge and in the browser** (Lua, a small
   JavaScript). It needs an interpreter on the ESP32, and the mascot and
   fluid would have to be ported. Rejected.
2. **Emulating the ESP32-S3** (Wokwi and similar). It doesn't model the
   LCD_CAM lane driver or this board's peripherals. Rejected.
3. **The same C++ headers compiled to WebAssembly.** The badge, the host
   test and the browser run one source. Chosen.

**Where the simulator compiles:**

1. **A C++ compiler in the browser** (clang compiled to WebAssembly):
   tens of MB and fragile. Rejected.
2. **A small local server that calls clang.** clang, wasm-ld and a WASI
   sysroot are ordinary packages. The same server can also flash the badge.
   Chosen.

## Decision

- **The badge's mode is plain C++ without Arduino, one header per job:**
  - `src/badge_app.h` is the contract for an app: a `BadgeApp` (name, menu
    group, size of its state, start and frame functions) and the
    `BadgeFrame` it gets each frame. The frame carries dt, the acceleration
    and turning in the matrix's frame, the microphone's samples, the
    buttons held and pressed, the LIGHT factor and the app's best score.
    The file also has drawing helpers: a 3 × 5 font and sideways pictures.
  - Each app is one header, `src/app_<name>.h`. `src/apps.h` lists the
    apps in menu order, and the first one is what a new badge shows.
  - `src/badge.h` is the core. It runs one app at a time plus the menu,
    and draws into the lanes' GRB buffer.
  - The core gives each app one zeroed block of memory from the platform
    (`badge_alloc()`, internal RAM or PSRAM as the app asks) and frees it
    when the app is left. Apps keep no other state, so the menu can stop
    and restart them. Doom is the one exception: its engine keeps globals.
  - The parallel work on 13 apps, then 9 more, needed this split. Each app's author
    touches only its own files.
- **Controls, as the user set them:**
  - In an app, all three buttons belong to the app.
  - Holding the middle button for 5 s opens the menu. A bar along the top
    row shows how long is left.
  - A short middle press goes to the app when the button is released.
    Apps that need the press at once watch the held state.
  - In the menu, the top and bottom buttons move the cursor and the middle
    one chooses.
- **Menu:**
  - It is one scrolling list with three headings: SHOW (screen saver,
    mascot, kaomoji, fluid, Bad Apple, a recorded Doom demo), PLAY (the
    games) and SET (LIGHT, brightness in 8 steps of a quarter of each app's
    tuned brightness; SOUND, on or off; WIFI, on or off, ADR 0011). The cursor skips the headings.
  - Nine lines fit, and the list scrolls to keep the cursor in the middle.
  - Text uses a 3 × 5 font. The cursor line is lime, the others grey, the
    headings amber.
  - After 15 s without a button press the menu closes and returns to the app.
  - The app, the brightness, the sound setting and each app's best score
    are kept in NVS.
- **Power:**
  - `badge_frame()` limits every colour of every frame to `LED_MAX_LEVEL`
    (16), whatever an app draws. So `badge_max_amps()` (2.8 A, all LEDs
    white at 16) bounds the mode's load. That also holds for code edited in
    the simulator and flashed from there.
  - The rail's watchdog (contract, current, temperature) runs four times a
    second while the mode runs.
- **The `badge` build** (`pio run -e badge`):
  - It is the probe compiled with `-DBADGE`: no TCP console, and Wi-Fi
    with OTA only when the menu switches it on (ADR 0011). The USB console
    stays.
  - At boot, and every 10 s while the rail is off, it asks the source for
    its highest fixed contract up to 20 V. It waits until the AP33772S
    measures 9 V or more on VBUS, not just until the contract says so.
  - It allows the rail 6 A: the idle matrix's 1.45 A, the fan, and 2.8 A
    for the LEDs, with room to spare. The contract's own budget
    (`rail_budget_a()`) can still lower that limit.
  - It switches the rail on and starts the mode.
  - The Arduino loop watchdog resets a hung loop. A reset switches the
    rail off at boot.
- **The simulator** (`firmware/bringup/sim/`):
  - `sim.cpp` compiles `badge.h` to WebAssembly with clang
    (`--target=wasm32-wasip1`, a reactor module without imports).
  - `serve.py` serves the page on 127.0.0.1 only. It builds the WebAssembly
    from the current sources, lets the page read and save the files in
    `src/`, and can flash the `badge` build over USB.
  - The page shows the matrix as round LEDs and has the three buttons, tilt,
    lying flat, shaking, turning (dragging the LEDs drives the gyroscope)
    and the PC's microphone.
  - It also has an editor for the sources, with build errors shown.
  - The server never lists, reads or writes `src/wifi_secret.h`.
  - Every POST must carry a custom header, which a cross-site form can't
    send, and the Host header must be the loopback address. That blocks
    other web pages from writing sources or flashing the board through it.

## Consequences

- The probe commands `m` and `f` now start the badge's mode with that app,
  and `u` starts it with the app chosen last. `b<n>` now sets the
  brightness step 1 to 8, where it used to be a percentage of the mascot's
  brightness. The probe's frame loops for the fluid and the mascot are gone.
- The badge build has no wireless updates. Flashing needs USB to a PC,
  which only offers 5 V, so the rail stays off while flashing. To run, the
  badge goes back onto a PD source.
- The badge build asks for 20 V at most. That is a deviation from ADR
  0005's "highest contract up to 28 V", until 28 V has been run with a
  240 W cable. 20 V × 3 A is far more than the mode needs.
- The badge build keeps the probe's commands on its USB console, for
  looking into a badge on the spot. The loop watchdog is paused while a
  command runs, because some block for seconds (`d`, `q`, `c`). The white
  load steps (`w`, `k`) still go above level 16 on purpose. They need a PC
  on USB and a deliberate command.
- If the rail's limit can't take `badge_max_amps()` on top of what it
  already draws (a weak source), the mode is refused and the rail switched
  off. The badge stays dark and tries again every 10 s.
- The simulator needs clang with the wasm32 target, wasm-ld and a WASI
  sysroot (Arch: `clang`, `lld`, `wasi-libc`; `WASI_SYSROOT` points
  elsewhere). Code that only exists in `main.cpp` (the rail, PD, LED driver)
  is not simulated.
- New apps are written against `badge_app.h` only, so they run in the
  simulator and in `test/test_pd.cpp` unchanged. The host test runs every
  app through 20 s of every input and prints how long a frame takes; the
  badge takes about 90 times as long as this PC.
