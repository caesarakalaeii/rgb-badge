# ADR 0017: The badge can keep its own network open

- Status: Proposed
- Date: 2026-12-29
- Changes: ADR 0011 (WIFI has three values), ADR 0014 (the own network's password
  stays) and ADR 0015 (Wi-Fi can stay on beside the apps for two badges)

## Context

The settings page was hard to reach from a phone. Its hotspot can pick a new
subnet when it is switched on, so even a fixed host number moves, and a phone may
not look up `.local` names on its own hotspot. AQUARIUM runs for hours and
needs the radio on channel 6 for other badges, which took the badge off the
network and the page with it.

## Options considered

1. **A phone's hotspot, as before.** The phone chooses address and channel.
   Kept as JOIN, for home and for OTA.
2. **Bluetooth.** A web page can only use it in Chromium browsers and has to be
   hosted over HTTPS, it takes 72 kB of internal RAM, and it does not run beside
   the packets between badges. Rejected.
3. **Own network and joined network at once.** The radio has one channel, that of
   the joined network, so the apps for two badges would lose theirs. Rejected.
4. **The badge's own network, kept open.** Chosen, as OWN.

## Decision

- **WIFI is OFF, JOIN or OWN.** OFF stays the default. A stored ON is JOIN.
- **OWN opens the network that SETUP already had,** `BADGE-` and four digits, always
  at 192.168.4.1. SETUP then goes straight to it and shows how to join.
- **It is on channel 6, like the packets between badges,** so both run at once. A
  badge with OWN and one without still find each other.
- **One password for SETUP and OWN,** since a phone keeps one per network name. It
  is made once and stored. Top and bottom together in SETUP make a new one.
- **Ten characters out of 32, 50 random bits.** The eight digits SETUP had are
  too few for a network that stays up: a login that was overheard can be tried out
  offline. It is made with the radio on, when the random numbers are real ones.
- **The page, OTA and the stream run there as on a joined network.**
- **MEET pauses,** and its menu line shows `-`: Bluetooth cannot start beside a
  network of the badge's own.
- **An app that leaves too little internal RAM is started again,** in PSRAM, when
  the network opens.

## Consequences

- The address can be bookmarked.
- The network has no internet. Phones differ in what they do then: some ask
  whether to stay, and one that prefers mobile data may not reach the page from
  its normal browser. The sign-in notice that phones show opens the page too.
- OTA needs the PC on the badge's network.
- Whoever has the password can use the page, which has no login, just like
  anyone on a joined network.
- Measured on cc:8c on 2026-12-29 with the rail off, so without an app: 77 kB of
  internal RAM left with the own network and the page, 66 kB with the packets
  between badges as well.
- JOIN together with MEET left 9 kB on the same day. The page did not answer
  until MEET was switched off. On that phone's hotspot the fixed address held,
  but the `.local` name got no answer from another device.
- Not yet tried: the same with an app running, and how phones behave.
