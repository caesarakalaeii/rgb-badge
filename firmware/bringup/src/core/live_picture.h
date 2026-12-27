// The matrix as the settings page gets it: LED levels in four bits each, red, green, blue, row by
// row from the top left, the first of each pair in the high bits.
#pragma once
#include "core/badge_app.h"

constexpr int LIVE_PICTURE = LED_W * LED_H * 3 / 2;

inline void live_pack(BadgeGrb grb, uint8_t out[LIVE_PICTURE]) {
  const int from[3] = {1, 0, 2};
  int at = 0;
  memset(out, 0, LIVE_PICTURE);
  for (int y = 0; y < LED_H; y++)
    for (int x = 0; x < LED_W; x++)
      for (int c : from) {
        const uint8_t level = led_pixel(grb, x, y)[c];
        out[at / 2] |= (level < 15 ? level : 15) << (at % 2 ? 0 : 4);
        at++;
      }
}
