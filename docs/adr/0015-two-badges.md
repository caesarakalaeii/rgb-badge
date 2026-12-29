# ADR 0015: Two badges talk over ESP-NOW

- Status: Proposed
- Date: 2026-12-27
- Changes: ADR 0011 and ADR 0013 (Wi-Fi and MEET are off while one of these apps runs)
- Changed by: ADR 0017 (the badge's own network stays up beside them)

## Context

MEET (ADR 0013) lets badges notice and greet each other in KAOMOJI and SAVER.
Two badges should also show how near they are and play against each
other (rock, paper, scissors first). There is no common network at a
congress, and the ESP32-S3 has one 2.4 GHz radio for Wi-Fi and Bluetooth.

What other badges do with being near each other:

- Queercon 11 counts the badges around it and gives points for meeting one;
  Fri3d Friends greets a friend's badge that comes into range.
- CrowdClock keeps light shows in step over ESP-NOW: every badge broadcasts
  its clock and takes over one that is further ahead. THcon 2026 spreads
  colours from badge to badge.
- BSides Cape Town 2016 converts the badge that comes too close.
- Fri3d Friends and the Open Source Badge pair by pressing a button on both.

## Options considered

1. **Bluetooth LE.** Espressif lists direction finding and Channel Sounding as
   unsupported on the ESP32-S3, so it knows no more than ESP-NOW does, the
   signal's strength, and takes 72 kB of internal RAM. It stays what MEET uses, which only needs near and far and
   has to run beside Wi-Fi. Rejected for these apps.
2. **Both on one Wi-Fi network.** Needs an access point everywhere. Rejected.
3. **ESP-NOW for data, Wi-Fi FTM for the distance** by the time of flight. This
   was built first. Tried with two badges on 2026-12-27, the metres it gave
   were useless, while the zones by signal strength fitted. Rejected.
4. **ESP-NOW for data and for the signal's strength.** Chosen.

## Decision

- **Only for apps that ask for it.** `BadgeApp::link` names the protocol.
  While such an app runs, the badge leaves its Wi-Fi network and has the
  radio on channel 6. MEET's Bluetooth and the settings page stop first, and
  all of them come back when the app is left. SETUP goes before the link.
- **One packet, ten times a second, with the whole state** (`src/core/link.h`).
  Nothing is acknowledged or repeated; a lost packet costs 100 ms.
- **Zones and dB, no metres.** TOUCH, CLOSE, ROOM and FAR come from the
  smoothed signal. A body in between makes a badge seem further away.
- **Names.** The packet carries the owner's whole name from the settings. If both
  badges have the same one, the other is shown by an animal, always the same
  for the same badge.
- **DUEL commits before it reveals.** Each badge sends a hash of its choice
  and a random number, and both of those only after it has the other's hash.
- **TAG has a referee,** the badge with the lower id. DUEL, SYNC and AQUARIUM have none.
- **AQUARIUM needs the radio only to start a visit.** The packet lists the grown fish. From then on each
  badge plays its part by its own clock, so a badge that goes away in the middle strands no fish.
- **No contact swap, points for meetings or mesh.** With two badges there is
  nobody else to meet.

## Consequences

- No MEET while one of these apps runs, and no OTA update, stream or settings
  page either, unless WIFI is on OWN (ADR 0017).
- The first four apps and the radio take 25 kB of flash.
- Packets are neither encrypted nor signed. Anyone nearby can read them, pose
  as a badge or spoil a game. `link_receive()` and the apps check what they
  use, and `test/test_link.cpp` feeds them random packets. The packets reach
  neither the rail, nor the PD contract, nor any setting. A visit in AQUARIUM can
  add eggs, up to the owner's limit, and so change the number of fish it keeps.
- One other badge at a time: the nearest, or the one a game is running with.
- The radio uses the badge's hardware address, unlike MEET, so a badge can be
  recognised again while one of these apps runs.
- Badges with different versions of the packets (`LINK_VERSION`) do not see
  each other.
- CLOSE has been tried with two badges and fits. The limits of the other zones
  are guesses, and TAG depends on TOUCH.
