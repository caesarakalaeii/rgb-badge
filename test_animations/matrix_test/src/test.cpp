// Bring-up test for the 40 x 64 matrix board (cad/led_bage.*) on an ESP32 dev
// board. It cycles through patterns that show dead LEDs, swapped lanes, broken
// chains and a wrong x/y mapping. Space in the serial monitor holds a pattern.
#include "matrix.h"

constexpr uint8_t BRIGHTNESS = 16;  // of 255
static_assert(milliamps(WHITE, BRIGHTNESS) <= BUDGET_MA, "BRIGHTNESS is too high for the supply");

CRGB leds[NUM_LEDS];

struct Pattern {
  const char *name;
  uint16_t frames;
  uint16_t frameMs;
  void (*draw)(uint16_t frame);
};

const Pattern PATTERNS[] = {
    // One LED walks down every chain: shows the data order and where a chain breaks.
    {"chase", CHAIN_LEN, 5,
     [](uint16_t frame) {
       FastLED.clear();
       for (int chain = 0; chain < CHAINS; chain++) leds[chain * CHAIN_LEN + frame] = CRGB::White;
     }},
    // Every chain in its own colour, red (DATA1, top) to pink (DATA8, bottom):
    // shows swapped or dead lanes.
    {"lanes", 40, 100,
     [](uint16_t) {
       for (int chain = 0; chain < CHAINS; chain++)
         fill_solid(leds + chain * CHAIN_LEN, CHAIN_LEN, CHSV(chain * 32, 255, 255));
     }},
    // Solid colours: show dead LEDs and dead colour channels.
    {"red", 40, 100, [](uint16_t) { fill_solid(leds, NUM_LEDS, CRGB(255, 0, 0)); }},
    {"green", 40, 100, [](uint16_t) { fill_solid(leds, NUM_LEDS, CRGB(0, 255, 0)); }},
    {"blue", 40, 100, [](uint16_t) { fill_solid(leds, NUM_LEDS, CRGB(0, 0, 255)); }},
    {"white", 40, 100, [](uint16_t) { fill_solid(leds, NUM_LEDS, CRGB::White); }},
    // A row sweeps top to bottom, then a column left to right: checks ledIndex().
    {"rows", HEIGHT, 60,
     [](uint16_t frame) {
       FastLED.clear();
       for (int x = 0; x < WIDTH; x++) leds[ledIndex(x, frame)] = CRGB::White;
     }},
    {"columns", WIDTH, 100,
     [](uint16_t frame) {
       FastLED.clear();
       for (int y = 0; y < HEIGHT; y++) leds[ledIndex(frame, y)] = CRGB::White;
     }},
};

void setup() {
  Serial.begin(115200);
  addMatrixLeds(leds);
  FastLED.setBrightness(BRIGHTNESS);
}

void loop() {
  static size_t current = 0;
  static bool held = false;
  const Pattern &pattern = PATTERNS[current];
  for (uint16_t frame = 0; frame < pattern.frames; frame++) {
    pattern.draw(frame);
    FastLED.show();
    if (frame == 0) {
      uint32_t sum = 0;
      for (const CRGB &led : leds) sum += led.r + led.g + led.b;
      Serial.printf("%s: about %.1f A\n", pattern.name, milliamps(sum, BRIGHTNESS) / 1000);
    }
    delay(pattern.frameMs);
    if (Serial.read() == ' ') {
      held = !held;
      Serial.println(held ? "holding this pattern" : "cycling");
    }
  }
  if (!held) current = (current + 1) % (sizeof PATTERNS / sizeof *PATTERNS);
}
