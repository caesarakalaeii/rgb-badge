# ADR 0011: Wi-Fi in the badge build, off by default

- Status: Proposed
- Date: 2026-12-22
- Changes: ADR 0008 (the `badge` build had no Wi-Fi) and ADR 0010 (the
  stream was in the bench build only)
- Changed by: ADR 0012 (the stream has its own password, settings are stored by name), ADR 0014 (networks are set on a page), ADR 0017 (WIFI is OFF, JOIN or OWN)

## Context

The `badge` build (ADR 0008) left Wi-Fi out, so it took no OTA updates and
could not show STREAM (ADR 0010). The user wants the standalone badge with
Wi-Fi as well, off until switched on. The bench build's Wi-Fi brings three
services:

- the console on TCP port 23, which has no login and can ask for a PD
  contract and switch the 5 V rail on;
- OTA updates behind the OTA password (a challenge, not sent in the clear);
- the picture stream on TCP port 7777 behind the same password, sent in the
  clear.

The badge goes to 40C3, a network nobody should trust.

## Options considered

1. **The bench build on the badge.** Its console would be open to the
   congress network. Rejected.
2. **Wi-Fi in the badge build, always on.** It would keep looking for the
   home network all congress long, and costs internal RAM even then.
   Rejected.
3. **Wi-Fi in the badge build behind a menu setting, off by default, and
   without the port 23 console.** Chosen.

## Decision

- **A WIFI line under SET in the menu**, ON or OFF, kept with the other
  settings. `BadgeSettings::wifi` takes the byte that was padding after
  `sound`, so settings stored by earlier firmware still load; a
  `static_assert` in `badge.h` holds the size.
- **The badge build follows the setting at once.** `net_poll()` goes on the
  network when it turns on and leaves it, radio
  off, when it turns off. The bench build is always on, as before.
- **Several networks.** `wifi_secret.h` lists them in `WIFI_NETWORKS`
  (home and a phone's hotspot). Both builds scan in the background and join
  the strongest listed network in range (`src/hardware/wifi_pick.h`). A link down
  for 15 s, or a join that does not come up, scans again. `WiFiMulti` does
  the same, but its `run()` blocks for seconds, which would stall the frames
  and trip the watchdog. Networks are only added by rebuilding: with three
  buttons, typing a password on the badge is not practical.
- **The badge build opens OTA and the stream, never the console on port 23.**
  The USB console stays.
- **OTA pauses the loop watchdog.** An upload holds `loop()` for some 40 s,
  and the badge build's watchdog resets after 5 s; it comes back if the
  upload fails. A good upload restarts the board.
- **`n0`, `n1` and `n2` on the USB console** switch Wi-Fi as the menu does, for the
  bench.

## Consequences

- Linking Wi-Fi costs the badge build 34 kB of static internal RAM even
  while it is off (169 kB instead of 135 kB at link time). The fluid
  (122 kB) should still fit in internal RAM next to Doom's engine; this is
  to be checked on the board's "kB internal RAM left" line.
- With Wi-Fi on, apps keep 70 kB of internal RAM back for it, as in the bench
  build, so the fluid goes to PSRAM. Wi-Fi switched on over an app already in
  internal RAM starts with what is left.
- Anyone on the joined network who knows the OTA password can draw on the
  badge (ADR 0010), within the level-16 cap. Nobody can reach the rail or
  the PD contract over the network.
- The badge only joins the networks listed in `wifi_secret.h`, at congress
  too; the congress network (WPA2-Enterprise) is left out on purpose.
- The bench build shows the WIFI line too, but stays on the network
  whatever it says.
- One USB flash moves a board from the earlier badge build, which took no
  OTA, to this one.
