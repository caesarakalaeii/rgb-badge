// Host check of src/app_stream.h:
//   g++ -std=c++17 -O2 -Isrc -o /tmp/test_stream test/test_stream.cpp && /tmp/test_stream
#include <cassert>
#include <cstdio>
#include "badge_app.h"
#include "app_stream.h"

int main() {
  static uint8_t grb[LANES][LANE_LEDS * 3], picture[LED_W * LED_H * 3];
  StreamApp a = {};
  BadgeFrame f = {};
  f.dt = 1 / 60.0f, f.light = 1;
  // No stream: it waits, saying so, and lights little.
  stream_app_frame(&a, f, grb);
  int lit = 0;
  for (auto &lane : grb)
    for (uint8_t v : lane) lit += v > 0;
  assert(lit > 20 && lit < 600);
  // A picture: each LED shows its levels, red, green, blue from the top left, times LIGHT, never above 16.
  for (int i = 0; i < LED_W * LED_H * 3; i++) picture[i] = (uint8_t)(i % 15);
  picture[0] = 14, picture[1] = 0, picture[2] = 3;
  f.picture = picture;
  stream_app_frame(&a, f, grb);
  const uint8_t *led = led_pixel(grb, 0, 0);  // green, red, blue
  assert(led[1] == 14 && led[0] == 0 && led[2] == 3);
  int k = ((63 * LED_W) + 39) * 3;
  led = led_pixel(grb, 39, 63);
  assert(led[1] == picture[k] && led[0] == picture[k + 1] && led[2] == picture[k + 2]);
  f.light = 2;
  stream_app_frame(&a, f, grb);
  assert(led_pixel(grb, 0, 0)[1] == 16 && led_pixel(grb, 0, 0)[2] == 6);
  f.light = 0.25f;
  stream_app_frame(&a, f, grb);
  assert(led_pixel(grb, 0, 0)[1] == 4 && led_pixel(grb, 0, 0)[2] == 1);
  puts("app_stream.h ok");
}
