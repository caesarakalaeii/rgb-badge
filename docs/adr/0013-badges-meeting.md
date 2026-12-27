# ADR 0013: Badges that notice each other

- Status: Proposed
- Date: 2026-12-27

## Context

Two badges near each other should react. The badge has one antenna and no compass, so it can
tell roughly how near another one is, but not its direction or position. The name on the badge was
drawn into the source.

## Decision

- **The core notices, the apps react.** `src/core/meet.h` keeps the badges about and tells the
  running app through `BadgeFrame::meet`. KAOMOJI changes its face, SAVER shows a short box.
- **Bluetooth beacons without a connection.** Each badge sends a random number, its name and a count of
  the knocks it felt, ten times a second (`src/hardware/beacon_radio.h`).
- **Three ranges:** far, near and close, from the smoothed signal strength. A range has to hold for a while
  before it counts, so faces do not flicker in a crowd.
- **High five:** both badges feel a knock within 1.5 s while close.
- **MEET is off by default.** The number and the Bluetooth address are new each time it is switched on.
- **The name is a setting**, `UWU` until it is changed, of up to 64 characters. One that does not fit on the matrix
  runs through. A beacon has room for the first 16.

## Consequences

- While MEET is on, anyone nearby can read the name, and a fixed name can be recognised again.
- Beacons are not signed. Anyone can pretend to be a badge, which can only trigger greetings.
- The signal limits, the knock's strength and the memory kept back for Bluetooth are guesses until tried on
  two badges.
