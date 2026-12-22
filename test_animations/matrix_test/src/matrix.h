// Wiring and power budget shared by the test and stream firmwares.
#pragma once
#include <FastLED.h>

#include "mapping.h"

// Wiring: DATAn drives chain n and sits on J1 pin 9-n. These are 8 neighbouring
// pins on a 30-pin dev board. J1 has no ground pin, so the ESP's GND must also
// be tied to the supply's GND.
#define DATA1_PIN 32
#define DATA2_PIN 33
#define DATA3_PIN 25
#define DATA4_PIN 26
#define DATA5_PIN 27
#define DATA6_PIN 14
#define DATA7_PIN 12
#define DATA8_PIN 13

inline void addMatrixLeds(CRGB *leds) {
  FastLED.addLeds<WS2812B, DATA1_PIN, GRB>(leds + 0 * CHAIN_LEN, CHAIN_LEN);
  FastLED.addLeds<WS2812B, DATA2_PIN, GRB>(leds + 1 * CHAIN_LEN, CHAIN_LEN);
  FastLED.addLeds<WS2812B, DATA3_PIN, GRB>(leds + 2 * CHAIN_LEN, CHAIN_LEN);
  FastLED.addLeds<WS2812B, DATA4_PIN, GRB>(leds + 3 * CHAIN_LEN, CHAIN_LEN);
  FastLED.addLeds<WS2812B, DATA5_PIN, GRB>(leds + 4 * CHAIN_LEN, CHAIN_LEN);
  FastLED.addLeds<WS2812B, DATA6_PIN, GRB>(leds + 5 * CHAIN_LEN, CHAIN_LEN);
  FastLED.addLeds<WS2812B, DATA7_PIN, GRB>(leds + 6 * CHAIN_LEN, CHAIN_LEN);
  FastLED.addLeds<WS2812B, DATA8_PIN, GRB>(leds + 7 * CHAIN_LEN, CHAIN_LEN);
  FastLED.setDither(DISABLE_DITHER);  // dithering flickers at low brightness
}

constexpr float MA_PER_CHANNEL = 5;       // one colour fully on, from the README
constexpr float MA_IDLE = 1;              // per dark LED, a guess: not measured yet
constexpr float SUPPLY_LIMIT_MA = 10000;  // bench supply
// The figures above are not calibrated on this board, so every frame has to
// stay below half of what the supply can deliver.
constexpr float BUDGET_MA = SUPPLY_LIMIT_MA / 2;
constexpr uint32_t WHITE = NUM_LEDS * 3 * 255;  // R + G + B of an all-white frame

// Estimated supply current for a frame whose R, G and B values add up to `sum`.
constexpr float milliamps(uint32_t sum, uint8_t brightness) {
  return NUM_LEDS * MA_IDLE + sum / 255.0f * MA_PER_CHANNEL * brightness / 255;
}

// `max`, or less if that would take a frame whose colours add up to `sum`
// over BUDGET_MA.
constexpr uint8_t safeBrightness(uint32_t sum, uint8_t max) {
  return milliamps(sum, max) <= BUDGET_MA
             ? max
             : (BUDGET_MA - milliamps(0, 0)) / (sum / 255.0f * MA_PER_CHANNEL) * 255;
}

static_assert(safeBrightness(0, 255) == 255, "a dark frame needs no limit");
static_assert(safeBrightness(WHITE, 255) == 16, "white fits the budget at 16, not more");
