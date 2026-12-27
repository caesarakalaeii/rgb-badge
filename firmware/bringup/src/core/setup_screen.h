// What the matrix shows while SETUP is open: a QR code and a few short lines under it. The
// platform fills it in (src/hardware/setup_portal.h).
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "core/qr.h"

constexpr int SETUP_QR_VERSION = 3;  // 29 modules a side, which leaves room for the lines
constexpr int SETUP_LINES = 4, SETUP_LINE_MAX = 10, SETUP_LINE_STEP = 6;
constexpr uint8_t SETUP_INK[3] = {5, 12, 3};

struct SetupScreen {
  QrCode qr;
  char lines[SETUP_LINES][SETUP_LINE_MAX + 1];
};

inline void setup_begin(SetupScreen &s) {
  s = {};
  strcpy(s.lines[0], "SETUP"), strcpy(s.lines[1], "WAIT");
}

// While the badge looks for a network: the seconds left; 0 if it is over, but one is being joined.
inline void setup_wait(SetupScreen &s, uint32_t left_ms) {
  if (left_ms) snprintf(s.lines[1], sizeof s.lines[1], "WAIT %u", (unsigned)((left_ms + 999) / 1000 % 100));
  else strcpy(s.lines[1], "JOINING");
}

inline void setup_draw(const SetupScreen &s, float light, BadgeGrb grb) {
  uint8_t ink[3];
  badge_colour(light, SETUP_INK, ink);
  memset(grb, 0, sizeof(BadgeGrb));
  qr_draw(s.qr, 0, light, grb);
  const int side = qr_side(s.qr);
  int lines = 0;
  while (lines < SETUP_LINES && s.lines[lines][0]) lines++;
  int y = side + (LED_H - side - lines * SETUP_LINE_STEP + 1) / 2;
  for (int i = 0; i < lines; i++, y += SETUP_LINE_STEP)
    badge_text(grb, (LED_W - badge_text_width(s.lines[i])) / 2, y, s.lines[i], ink);
}
