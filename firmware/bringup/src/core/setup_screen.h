// What the matrix shows while SETUP is open: a QR code and a few short lines under it. The
// platform fills it in (src/hardware/setup_portal.h).
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "hardware/led.h"

constexpr int SETUP_QR_MAX = 29, SETUP_QUIET = 4;  // modules a side; the light border a reader needs
constexpr int SETUP_LINES = 4, SETUP_LINE_MAX = 10, SETUP_LINE_STEP = 6;
constexpr uint8_t SETUP_PAPER[3] = {6, 6, 6}, SETUP_INK[3] = {5, 12, 3};

struct SetupScreen {
  uint8_t qr_n;                    // modules a side, 0: no code yet
  uint32_t qr[SETUP_QR_MAX];       // a row each, bit x: the module is dark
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
  uint8_t paper[3], ink[3];
  badge_colour(light, SETUP_PAPER, paper), badge_colour(light, SETUP_INK, ink);
  memset(grb, 0, sizeof(BadgeGrb));
  const int side = s.qr_n ? s.qr_n + 2 * SETUP_QUIET : 0, left = (LED_W - side) / 2;
  for (int y = 0; y < side; y++)
    for (int x = 0; x < side; x++) {
      int mx = x - SETUP_QUIET, my = y - SETUP_QUIET;
      bool dark = mx >= 0 && my >= 0 && mx < s.qr_n && my < s.qr_n && s.qr[my] >> mx & 1;
      if (!dark) led_set(grb, left + x, y, paper);
    }
  int lines = 0;
  while (lines < SETUP_LINES && s.lines[lines][0]) lines++;
  int y = side + (LED_H - side - lines * SETUP_LINE_STEP + 1) / 2;
  for (int i = 0; i < lines; i++, y += SETUP_LINE_STEP)
    badge_text(grb, (LED_W - badge_text_width(s.lines[i])) / 2, y, s.lines[i], ink);
}
