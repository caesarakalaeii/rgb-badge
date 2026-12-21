// The matrix for the bring-up probe: eight lanes of 320 WS2812B-type LEDs
// (XL-1010RGBC-2812B), sent all at once over an 8-bit parallel bus (the
// ESP32-S3's LCD_CAM peripheral), lane n on bus bit n-1. No Arduino
// dependency: test/test_pd.cpp runs on the host.
#pragma once
#include <stdint.h>
#include <string.h>

const int LANES = 8;
const int LANE_LEDS = 320;

// Every LED bit takes four bus bytes of 312.5 ns: all lanes high, the bit
// itself twice, all low. A zero is then 312 ns high and a one 937 ns, every
// bit 1.25 us. FastLED drove this matrix with 250 and 875 ns. 3.2 MHz is
// 160 MHz / 50, so the bus clock is exact.
const uint32_t LED_SLOT_HZ = 3200000;
const int LED_SLOTS_PER_BIT = 4;
// Zero bytes after the frame, so the lines end low. The LEDs latch after
// more than 200 us of low, which the time until the next frame provides.
// 64 keeps the frame a multiple of the DMA burst size.
const int LED_TAIL_BYTES = 64;
const int LED_SLOT_BYTES = LANE_LEDS * 24 * LED_SLOTS_PER_BIT + LED_TAIL_BYTES;

// The matrix seen from the front: 40 LEDs wide and 64 high, (0, 0) top left.
// Lane 1 is the top eight rows, lane 8 the bottom eight. A lane snakes: left
// to right on even rows, right to left on odd ones.
const int LED_W = 40, LED_H = LANES * LANE_LEDS / LED_W;

// The three bytes (green, red, blue) of the LED at (x, y) in a frame.
inline uint8_t *led_pixel(uint8_t grb[LANES][LANE_LEDS * 3], int x, int y) {
  const int rows = LANE_LEDS / LED_W;
  return grb[y / rows] + ((y % rows) * LED_W + (y % 2 ? LED_W - 1 - x : x)) * 3;
}

// The brightest a picture may make a colour, of 255. More is blinding at
// arm's length (the white load steps go higher on purpose).
const uint8_t LED_MAX_LEVEL = 16;

// Sets the LED at (x, y) to red, green, blue, each cut down to LED_MAX_LEVEL.
inline void led_set(uint8_t grb[LANES][LANE_LEDS * 3], int x, int y, const uint8_t rgb[3]) {
  uint8_t *led = led_pixel(grb, x, y);
  const int from[3] = {1, 0, 2};
  for (int c = 0; c < 3; c++) led[c] = rgb[from[c]] < LED_MAX_LEVEL ? rgb[from[c]] : LED_MAX_LEVEL;
}

// The bus bytes for one frame. grb[lane] holds that lane's LEDs in sending
// order: green, red, blue for each, top bit first.
inline void lanes_encode(uint8_t *out, const uint8_t grb[LANES][LANE_LEDS * 3]) {
  for (int byte = 0; byte < LANE_LEDS * 3; byte++)
    for (int bit = 7; bit >= 0; bit--) {
      uint8_t ones = 0;
      for (int lane = 0; lane < LANES; lane++) ones |= (grb[lane][byte] >> bit & 1) << lane;
      *out++ = 0xFF;
      *out++ = ones;
      *out++ = ones;
      *out++ = 0;
    }
  memset(out, 0, LED_TAIL_BYTES);
}

// One lane white at a level of 0-255.
inline void lane_white(uint8_t grb[LANE_LEDS * 3], uint8_t level) { memset(grb, level, LANE_LEDS * 3); }

// Current a lane is expected to draw above its idle current when all its
// LEDs show white at a level of 0-255. Measured with the INA226 on
// 2026-12-19 on lane 1 at levels 8, 16, 32 and 64: 5.6 to 5.9 mA per colour
// at full level, linear in the level. (The README assumed 5 mA.)
const double LED_MA_PER_COLOUR = 5.85;

inline double lane_amps(int level) { return LANE_LEDS * 3 * LED_MA_PER_COLOUR * level / 255 / 1000; }

// The same for all eight lanes, each white at its own level.
inline double lanes_amps(const int level[LANES]) {
  double amps = 0;
  for (int lane = 0; lane < LANES; lane++) amps += lane_amps(level[lane]);
  return amps;
}
