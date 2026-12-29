# ADR 0016: Videos on the microSD card

- Status: Proposed
- Date: 2026-12-27

## Context

BADAPPLE, DOOMDEMO and CRYSIS were C arrays in the firmware: 3.7 MB of its
5.3 MB, in an app partition of 6.6 MB. Every OTA update sent them again. They
were also 11 MB of generated headers in the repository. The badge has a
microSD card already, for Doom's data, but has to come apart to change it.

## Decision

- **The videos are files,** `sd/<name>.vid`, with the same codes as before
  behind a short head (`src/effects/video.h`). The host tools write them.
- **An app loads its file whole into PSRAM** when it starts, through
  `badge_file()`, and plays it from there. A slow card can then not hold up a
  frame. There is one file at a time, of at most 4 MB.
- **A file is checked before it plays,** and wrong codes in it cannot lead
  outside it. `test/test_video.cpp` plays damaged ones.
- **Without the file** the app shows NOT ON THE CARD, and the middle button
  looks again. If something else is wrong it says NO CARD, NOT FAT32, BAD CARD,
  TOO BIG or NO MEMORY (added 2026-12-29).
- **The card is mounted at boot,** and everything read from it goes through one
  buffer of 4 kB that is taken then (added 2026-12-29). The driver takes
  DMA memory for each access to PSRAM, and with Bluetooth, Wi-Fi and an app
  there was none: the apps said NOT ON THE CARD about files that were there.
- **`F` on the USB console puts a file on the card,** `host/sdput.py` sends
  it. The board reads it back before it replaces the old one. The rail is off
  meanwhile, as nothing would watch it.
- **The simulator** gets the same files from its server.
- **Small art stays in the firmware:** the mascot, the saver's pictures and the
  settings page are 40 kB together and have to work without a card.

## Consequences

- `badge` takes 1.9 MB of flash instead of 5.3 MB, with MEET and the settings
  page in it (30 % of the partition).
- A badge updated from an older firmware shows NOT ON THE CARD until its files
  are there. An update over Wi-Fi does not bring them.
- Starting a video takes up to half a second. Measured for the card alone:
  4.7 MB/s. Measured on cc:8c on 2026-12-29 with 3 kB of internal RAM left: 0.31 to
  0.75 s, and the files' CRC-32 were right. Doom's WAD was read whole as well.
- The card costs 5 kB of internal RAM from the boot on, with or without an app that uses it.
- Doom keeps 4 MB of PSRAM once it has run, which leaves room for the largest
  video (1.8 MB).
