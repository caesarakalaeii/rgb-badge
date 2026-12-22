# ADR 0010: A picture stream over Wi-Fi

- Status: Proposed
- Date: 2026-12-21
- Changed by: ADR 0011 (the `badge` build streams too, while its Wi-Fi is on)

## Context

The user asked for a streaming mode: a script on the PC that puts a screen
onto the matrix, ideally over Wi-Fi. The bench firmware (`pdb`) already has
Wi-Fi with an open console on port 23 and password-protected OTA. Its `i`
command takes one picture per report line, about one a second. The badge's
apps get their input through `BadgeInput` (ADR 0008).

## Options considered

1. **Pictures through the console on port 23.** It is one command per
   report, shared with every other command. Too slow, and the console has
   no password.
2. **UDP datagrams.** A frame is 7.7 kB, so it would need splitting and
   reassembling, and the ESP-IDF build does not reassemble IP fragments.
3. **A TCP port of its own, behind the OTA password.** Chosen.

## Decision

- **The stream has a port of its own.** `main.cpp` (bench build; the `badge` build while its Wi-Fi is on, ADR 0011)
  listens on TCP port 7777. A client sends the OTA password and a newline,
  then frames of `BDG1` and 7680 LED levels: red, green and blue for each
  LED, row by row from the top left.
- **The badge keeps the latest whole frame.** It hands that frame to the
  apps as `BadgeInput::picture` while frames keep coming, for 2 s after the
  last one.
- **Guards:**
  - A wrong password, or a frame without its mark, ends the connection.
  - A new client replaces the old one.
- **The STREAM app** (`src/app_stream.h`) shows the picture times LIGHT,
  never above level 16. When a stream starts, the badge switches to it
  (`badge_choose()`).
- **`host/stream.py` does the picture work on the PC.**
  - `wf-recorder` captures the screen.
  - ffmpeg filters shrink it and double the colour.
  - Each colour goes from sRGB to linear light and to a level, white at 14.
  - A sideways picture is turned to the matrix's frame as `badge_set_wide()`
    has it.
  - The badge only copies levels, so the PC side can change without
    reflashing.
- **Wi-Fi modem sleep is off in the bench build.** It added 70–90 ms to
  every round trip, and a frame is larger than lwIP's TCP window, which
  held the stream to 3 frames a second.

## Consequences

- **Speed:**
  - 30 frames a second hold steady, measured on 2026-12-21 with the
    screen and with test bars.
  - About 40 is the ceiling. The badge reads the socket once per frame it
    draws, at most one TCP window (5.7 kB) a time.
- **The `badge` build streams only while the menu's WIFI line is on**
  (ADR 0011, off by default). Otherwise its STREAM app only waits.
- **Network exposure:**
  - Anyone on the network who knows the OTA password can draw on the
    badge, within the level-16 cap.
  - The password crosses the network in the clear, as with OTA.
  - The bench build was never meant for an untrusted network (ADR 0008).
- **Memory:** the stream's two frame buffers take 15 kB of internal RAM in
  the bench build. 115 kB were left with STREAM running.
- **Capture needs wlroots:** wf-recorder needs a Wayland compositor with
  wlr-screencopy. Other desktops would need another capture command in
  `stream.py`.
