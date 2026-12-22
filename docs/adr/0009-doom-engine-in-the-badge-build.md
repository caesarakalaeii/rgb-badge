# ADR 0009: Doom's engine in the badge build

- Status: Proposed
- Date: 2026-12-21

## Context

The DOOM app (ADR 0008) is to run the real engine on the badge, not a
recording. doomgeneric (GPL-2.0-or-later, compatible with the repo's
AGPL-3.0) is about 1.5 MB of C, keeps its state in globals, ends the program
on errors, and has about 300 kB of static tables. The badge build has
275 kB of internal RAM free for its heap at boot, and the core, the host
tests and the browser simulator include every app header.

## Options considered

1. Vendor the engine into the repo: 1.5 MB of someone else's C to keep.
2. Fetch the engine at build time at a pinned commit; keep only our backend
   and a small patch.
3. Put the engine's tables into PSRAM through `CONFIG_SPIRAM_ALLOW_BSS_SEG_EXTERNAL_MEMORY`:
   needs pioarduino's `custom_sdkconfig`, which rebuilds the whole framework
   from ESP-IDF, untested on the boards.
4. Move the biggest tables into the engine's own heap (its zone, in PSRAM)
   with a patch to the fetched source.

## Decision

Options 2 and 4. `firmware/bringup/doom/doom.py`, a PlatformIO post-script of
`env:pdb` (and so of `env:badge`, which extends it), clones doomgeneric at the commit the PC build uses into
`.pio/doomgeneric`, applies `doom/doomgeneric.patch` (seven arrays and two
tables, 231 kB, from internal RAM to the zone) and links the engine with
`doom/doomgeneric_badge.c`, the badge's backend, as one library. The env
defines `BADGE_DOOM`; without it `src/app_doom.h` only shows BADGE ONLY, so
the host tests and the simulator need no engine. The link wraps `I_Error`
(back to the app, which shows the message) and the screen wipe (it would
block for a second). The engine runs one tic per call on a task with a
32 kB stack in PSRAM while the loop waits; its clock counts those tics, so
it stops while other apps run. It starts at the first middle press, not at
boot, so a crash cannot loop. The WAD is read from the microSD card on
demand through ESP-IDF's FAT VFS (`badge_sd_mount()` in `main.cpp`); 4 MB of
zone stay in PSRAM once Doom has run.

## Consequences

- The badge build needs network access once, for the clone; after that it
  builds offline.
- Both firmwares carry Doom, so it can be tried on the bench build over
  Wi-Fi (added 2026-12-21). With Wi-Fi as well, the bench build had 109 kB
  of internal RAM left with KAOMOJI running; the fluid gets PSRAM there.
- Doom costs 69 kB of internal RAM in the badge build whether it runs or
  not (206 kB left for the heap at boot instead of 275 kB), and 312 kB of
  flash. Apps that ask for fast memory may get PSRAM when internal RAM is
  short; the fluid (122 kB) is the first to notice.
- Holding the middle button for 5 s opens the badge's menu even while
  firing.
- While Doom holds the card mounted, the probe's `c` command refuses.
