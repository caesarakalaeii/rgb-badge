// Plays Bad Apple!! in black and white on a loop, from flash, at the video's
// 30 fps. ../badapple.py turns ../../bad_apple.mp4 into 1-bit 40 x 64 frames
// before each build. Like Doom, the picture is turned a quarter turn: hold the
// badge with its top edge to the left. Once a second it prints what it shows.
#include "matrix.h"

constexpr uint32_t FPS = 30;
// The brightest frames are all white, which at this brightness is the test
// firmware's white pattern: about 20 W measured on the bench.
constexpr uint8_t BRIGHTNESS = 16;
static_assert(milliamps(WHITE, BRIGHTNESS) <= BUDGET_MA, "BRIGHTNESS is too high for the supply");
constexpr size_t FRAME_BYTES = HEIGHT * ((WIDTH + 7) / 8);

// .pio/badapple.bin, linked in by board_build.embed_files
extern const uint8_t framesStart[] asm("_binary__pio_badapple_bin_start");
extern const uint8_t framesEnd[] asm("_binary__pio_badapple_bin_end");
const uint32_t FRAME_COUNT = (framesEnd - framesStart) / FRAME_BYTES;

CRGB leds[NUM_LEDS];

void setup() {
  Serial.begin(115200);
  addMatrixLeds(leds);
  FastLED.setBrightness(BRIGHTNESS);
}

void loop() {
  static uint32_t start = millis(), last = UINT32_MAX, shown = 0, since = millis(), sum = 0;
  // The frame the clock says is due, so a slow show() skips frames instead of
  // slowing the video down.
  uint32_t n = (millis() - start) * FPS / 1000;
  if (n >= FRAME_COUNT) {
    start = millis();
    n = 0;
  }
  if (n != last) {
    const uint8_t *frame = framesStart + n * FRAME_BYTES;
    sum = 0;
    for (int y = 0; y < HEIGHT; y++)
      for (int x = 0; x < WIDTH; x++) {
        bool white = framePixel(frame, x, y);
        leds[ledIndex(x, y)] = white ? CRGB::White : CRGB::Black;
        sum += white * 3 * 255;
      }
    FastLED.show();
    shown++;
    last = n;
  }
  if (millis() - since >= 1000) {
    Serial.printf("frame %u of %u, %u fps, about %.1f A\n", n, FRAME_COUNT, shown,
                  milliamps(sum, BRIGHTNESS) / 1000);
    shown = 0;
    since = millis();
  }
}
