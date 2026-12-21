// Pictures streamed from a PC over Wi-Fi (host/stream.py captures the
// screen): each LED shows the levels it is sent, times LIGHT. Without a
// stream it waits and says where to send to. The platform switches to it
// when a stream starts (src/main.cpp).
#pragma once
#include "badge_app.h"

struct StreamApp {
  float time;
};

inline void stream_app_frame(void *state, BadgeFrame &f, BadgeGrb grb) {
  StreamApp &a = *(StreamApp *)state;
  a.time += f.dt;
  if (f.picture) {
    for (int y = 0; y < LED_H; y++)
      for (int x = 0; x < LED_W; x++) {
        uint8_t rgb[3];
        for (int c = 0; c < 3; c++) rgb[c] = (uint8_t)fminf(f.picture[(y * LED_W + x) * 3 + c] * f.light + 0.5f, LED_MAX_LEVEL);
        led_set(grb, x, y, rgb);
      }
    return;
  }
  static const uint8_t GREY[3] = {5, 5, 5}, LIME[3] = {9, 16, 0};
  uint8_t c[3];
  memset(grb, 0, sizeof(BadgeGrb));
  badge_colour(f.light, LIME, c);
  badge_text(grb, (LED_W - badge_text_width("STREAM")) / 2, 20, "STREAM", c);
  badge_colour(f.light, GREY, c);
  badge_text(grb, (LED_W - badge_text_width("WAITING")) / 2, 30, fmodf(a.time, 2) < 1.5f ? "WAITING" : "", c);
  badge_text(grb, (LED_W - badge_text_width("PORT 7777")) / 2, 40, "PORT 7777", c);
}

constexpr BadgeApp APP_STREAM = {"STREAM", BADGE_SHOW, sizeof(StreamApp), true, nullptr, stream_app_frame};
