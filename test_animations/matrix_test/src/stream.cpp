// Shows frames streamed over the serial port, such as Doom from doom/.
// A frame is an Adalight header ("Ada", the LED count - 1 as two bytes, and
// their XOR with 0x55) followed by 40 x 64 RGB pixels, row by row from the top
// left as seen from the front. Once a second it prints what it shows.
#include "matrix.h"

constexpr uint32_t BAUD = 2000000;     // the CH340's maximum, same as doom/Makefile
constexpr uint8_t MAX_BRIGHTNESS = 64;  // bright frames get less, see safeBrightness()
constexpr uint8_t COUNT[] = {(NUM_LEDS - 1) >> 8, (NUM_LEDS - 1) & 0xff,
                             ((NUM_LEDS - 1) >> 8) ^ ((NUM_LEDS - 1) & 0xff) ^ 0x55};

CRGB leds[NUM_LEDS];
uint8_t frame[NUM_LEDS * 3];

bool readFrame() {
  uint8_t count[sizeof COUNT];
  return Serial.find("Ada") && Serial.readBytes(count, sizeof count) == sizeof count &&
         memcmp(count, COUNT, sizeof count) == 0 &&
         Serial.readBytes(frame, sizeof frame) == sizeof frame;
}

void setup() {
  Serial.setRxBufferSize(2 * sizeof frame);  // bytes keep arriving during show()
  Serial.begin(BAUD);
  Serial.setTimeout(100);
  addMatrixLeds(leds);
}

void loop() {
  static uint32_t shown = 0, since = millis();
  static uint8_t brightness = 0;
  static float ma = 0;
  if (readFrame()) {
    uint32_t sum = 0;
    for (int y = 0; y < HEIGHT; y++)
      for (int x = 0; x < WIDTH; x++) {
        const uint8_t *rgb = frame + (y * WIDTH + x) * 3;
        leds[ledIndex(x, y)] = CRGB(rgb[0], rgb[1], rgb[2]);
        sum += rgb[0] + rgb[1] + rgb[2];
      }
    brightness = safeBrightness(sum, MAX_BRIGHTNESS);
    ma = milliamps(sum, brightness);
    FastLED.setBrightness(brightness);
    FastLED.show();
    shown++;
  }
  if (millis() - since >= 1000) {
    Serial.printf("%u fps, brightness %u, about %.1f A\n", shown, brightness, ma / 1000);
    shown = 0;
    since = millis();
  }
}
