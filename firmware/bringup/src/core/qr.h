// QR codes on the matrix, a module per LED. The platform makes them (src/hardware/qr_encode.h).
#pragma once
#include <stdint.h>
#include <string.h>
#include "core/badge_app.h"

constexpr int QR_VERSION = 4, QR_MAX = 33, QR_TEXT_MAX = 78;  // the largest that fits: modules a side, and the bytes it holds
constexpr int QR_QUIET = 4;  // the light border a reader wants
constexpr uint8_t QR_PAPER[3] = {6, 6, 6};

struct QrCode {
  uint8_t n;              // modules a side, 0: no code
  uint64_t rows[QR_MAX];  // bit x: the module is dark
};

// The side of the code with its border, which is a little thinner where the matrix ends.
inline int qr_side(const QrCode &code) {
  const int side = code.n + 2 * QR_QUIET;
  return !code.n ? 0 : side < LED_W ? side : LED_W;
}

// turned: upright for somebody who sees the matrix upside down; `top` then counts from its bottom.
inline void qr_draw(const QrCode &code, int top, float light, BadgeGrb grb, bool turned = false) {
  uint8_t paper[3];
  badge_colour(light, QR_PAPER, paper);
  const int side = qr_side(code), left = (LED_W - side) / 2, border = (side - code.n) / 2;
  for (int y = 0; y < side; y++)
    for (int x = 0; x < side; x++) {
      const int mx = x - border, my = y - border;
      const bool dark = mx >= 0 && my >= 0 && mx < code.n && my < code.n && code.rows[my] >> mx & 1;
      const int at_x = left + x, at_y = top + y;
      if (!dark) led_set(grb, turned ? LED_W - 1 - at_x : at_x, turned ? LED_H - 1 - at_y : at_y, paper);
    }
}
