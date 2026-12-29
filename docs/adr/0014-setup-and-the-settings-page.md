# ADR 0014: SETUP and the settings page

- Status: Proposed
- Date: 2026-12-27
- Changes: ADR 0011 (networks can be added without rebuilding)
- Changed by: ADR 0017 (the badge's own network can stay up, and keeps its password)

## Context

Name, colours, scenes, networks and passwords could only be changed in the source. The owner should
be able to change them from a phone, whatever its browser.

## Options considered

1. **A page that talks to the badge over Bluetooth.** Only Chromium browsers can, and the page
   would have to be hosted somewhere. Rejected.
2. **A page served by the badge over Wi-Fi.** Works in every browser. Chosen.

## Decision

- **The page is there whenever the badge is on a network:** while the menu's WIFI line is on JOIN or OWN, or during SETUP.
  The running app goes on, and changes show at once.
- **No login.** Whoever is on the same network can open the page and change name, look, scenes, apps and
  switches. The user wanted it without a code.
- **SETUP in the menu** has to be open to change networks and passwords, so that needs the badge at hand. It stops
  the app and shows how to reach the page. Any single button closes it when let go,
  as do 10 minutes without a save.
- **Other web sites cannot reach the settings:** requests need a header of the page's own, and an address or a
  `.local` name as the host.
- **The page has the badge's three buttons.** They work like the real ones, also held, but cannot open SETUP or forget the
  networks in it: otherwise anyone on the network could change the passwords. While one is held the page keeps saying so. If the badge
  hears nothing for 1 s, it lets go.
- **The preview shows the matrix live,** up to ten times a second. Changes show once they are saved. In SETUP it stays dark.
  The brightest LED is always drawn at full brightness, whatever the badge's brightness.
- **The live picture and the buttons share one open connection,** a WebSocket on port 81 with its own task
  (`src/hardware/page_link.h`). The page asks for each picture, so none pile up on a slow network. A picture is
  3840 bytes, four bits per colour, and is only sent if it changed, or every 2 s as a sign of life.
- **Browsers let any web site open a WebSocket,** so the page has to say a random key first. It gets the key with the
  settings, which other sites cannot read.
- **Upside down, the badge can show a link as a QR code.** The page has the switch and the link, up to 78 characters:
  a code of 33 modules is the largest that fits. The app waits meanwhile. Not in RADAR, SYNC, DUEL, TAG or AQUARIUM.
- **Which network:** one the badge knows, such as the owner's hotspot. It looks again
  every 3 s, and the matrix counts down. If none comes up within 20 s, the
  badge opens its own, `BADGE-` and four digits of its hardware address. One it has found by then gets 10 s more
  to let it in.
- **The badge has the same address each time it joins a network.** It takes the one the network gives, learns the
  subnet from it, and moves to a number of its own in the upper half (`wifi_pin()`, from its hardware address). It
  stays with the given one if another device answers at its own, or if the gateway does not answer it there within
  2 s, as some networks only let addresses through that they gave. Asking the network for the last address again
  would be cleaner, but the prebuilt lwIP is made without it.
- **The matrix shows** a QR code (the page's address, or the login to the badge's own network), and the same as text.
  It follows the network: on the badge's own, the code changes from the login to the address once a phone has joined.
- **A network saved over the badge's own** is joined at once, and the matrix shows the address there. If it does not
  come up within 20 s, the badge opens its own again.
- **Top and bottom pressed together in SETUP forget all networks**, those of `wifi_secret.h` too, and the badge opens
  its own with a new password. The update and streaming passwords stay.
- **The badge's own network** has a random password of ten characters, which is in the QR code too. It stays the same until
  the networks are forgotten (ADR 0017).
- **The page** is in `web/`. `web_assets.py` packs it into the firmware.
- **`src/core/config.h`** turns settings into JSON and takes changes. A save is taken whole or not at all.
  The page sends only what was changed there, so it does not undo what changed on the badge.
- **The web server has its own task,** because it can wait seconds for a slow phone. It works on copies,
  and `loop()` puts the changes into the settings.
- **Passwords only go in.** The page can see whether they are set, not what they are.
- `wifi_secret.h` still works. It fills the settings until the page has saved networks, or they were forgotten in SETUP.
- **MEET pauses during SETUP.** Bluetooth starts after the running app has given its memory back.

## Consequences

- The fixed address only holds while the network keeps its subnet. A hotspot that picks a new one each time it is
  switched on still changes the first three numbers; the badge cannot prevent that.
- The network does not know that the fixed address is in use, and could give it to another device later.
- `badge-` and its four digits with `.local` stays the same in any case, where the phone or PC can look it up.
- The page uses plain HTTP. On a shared network, someone who can read its traffic sees the passwords saved, and anyone on it
  could set an update password while SETUP is open. Use the badge's own network or your own hotspot.
- Anyone on the same network can press the page's buttons, watch the matrix and change the link too.
- With WIFI on JOIN, opening RADAR, SYNC, DUEL, TAG or AQUARIUM with the page's buttons ends the page. Only the badge's own buttons lead back.
- Networks and passwords are stored unencrypted. Whoever has the badge and a USB cable can read them.
- Bluetooth takes about 72 kB of internal RAM. Measured with the rail off: 90 kB were left with MEET on.
- With WIFI on as well, `badge` had 22 kB left, less than the 30 kB the LEDs' DMA buffer needs, so the matrix could
  not have started. The buffer is taken at boot now, and 40 kB that need not be fast (the stream's and the
  microphone's buffers, a statistics table of Doom's) are in PSRAM or gone. Measured on cc:8c with MEET and
  WIFI on and the rail off: 31 kB left after the LEDs' buffer. Not yet tried with the LEDs on.
- Tried on the badge on 2026-12-27: opening the page from a PC, and scanning the QR code off the LEDs with a phone.
