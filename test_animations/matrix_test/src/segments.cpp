// Numbers the 8 segments (one chain of 8 rows each): DATAn's chain shows the
// digit n, five times across, upright with the badge held normally. Wired
// right, they read 1 to 8 from top to bottom.
#include "matrix.h"

constexpr uint8_t BRIGHTNESS = 16;
static_assert(milliamps(WHITE, BRIGHTNESS) <= BUDGET_MA, "BRIGHTNESS is too high for the supply");

const char *const GLYPHS[CHAINS][7] = {
    {"  #  ", " ##  ", "  #  ", "  #  ", "  #  ", "  #  ", " ### "},
    {" ### ", "#   #", "    #", "   # ", "  #  ", " #   ", "#####"},
    {"#####", "   # ", "  #  ", "   # ", "    #", "#   #", " ### "},
    {"   # ", "  ## ", " # # ", "#  # ", "#####", "   # ", "   # "},
    {"#####", "#    ", "#### ", "    #", "    #", "#   #", " ### "},
    {"  ## ", " #   ", "#    ", "#### ", "#   #", "#   #", " ### "},
    {"#####", "    #", "   # ", "  #  ", " #   ", " #   ", " #   "},
    {" ### ", "#   #", "#   #", " ### ", "#   #", "#   #", " ### "},
};

CRGB leds[NUM_LEDS];

void setup() {
  addMatrixLeds(leds);
  FastLED.setBrightness(BRIGHTNESS);
  for (int y = 0; y < HEIGHT; y++)
    for (int x = 0; x < WIDTH; x++) {
      int row = y % 8, col = (x + 7) % 8;  // 5-wide digits every 8 columns from x = 1
      bool lit = row < 7 && col < 5 && GLYPHS[y / 8][row][col] == '#';
      leds[ledIndex(x, y)] = lit ? CRGB::White : CRGB::Black;
    }
}

void loop() {
  FastLED.show();  // again and again, in case the matrix is powered up later
  delay(100);
}
