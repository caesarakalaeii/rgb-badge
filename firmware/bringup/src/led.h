// One lane of the matrix for the bring-up probe: 320 WS2812B-type LEDs
// (XL-1010RGBC-2812B) on one data line, sent with the RMT peripheral. No
// Arduino dependency: test/test_pd.cpp runs on the host.
#pragma once
#include <stdint.h>

const int LANE_LEDS = 320;

// RMT tick rate and the bit timing in ticks of 25 ns. These are FastLED's
// WS2812B figures, which test_animations/matrix_test drove this matrix
// with: a zero is 250 ns high, a one 875 ns, every bit 1.25 us.
const uint32_t WS_TICK_HZ = 40000000;
const uint32_t WS_T0H = 10, WS_T1H = 35, WS_BIT = 50;

// One bit as an RMT symbol word: duration0 in bits 14:0, level0 in bit 15,
// duration1 in bits 30:16, level1 in bit 31. High first, then low.
inline uint32_t ws_symbol(bool one) {
  uint32_t high = one ? WS_T1H : WS_T0H;
  return high | 1u << 15 | (WS_BIT - high) << 16;
}

// The 24 symbols of one LED. The LEDs take green first, then red, then
// blue, each with its top bit first.
inline void ws_led(uint32_t sym[24], uint8_t r, uint8_t g, uint8_t b) {
  uint32_t grb = (uint32_t)g << 16 | (uint32_t)r << 8 | b;
  for (int i = 0; i < 24; i++) sym[i] = ws_symbol(grb >> (23 - i) & 1);
}

// Current a lane is expected to draw above its idle current when all its
// LEDs show white at a level of 0-255. Measured with the INA226 on
// 2026-12-19 on lane 1 at levels 8, 16, 32 and 64: 5.6 to 5.9 mA per colour
// at full level, linear in the level. (The README assumed 5 mA.)
const double LED_MA_PER_COLOUR = 5.85;

inline double lane_amps(int level) { return LANE_LEDS * 3 * LED_MA_PER_COLOUR * level / 255 / 1000; }
