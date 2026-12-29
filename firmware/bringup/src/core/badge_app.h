// What an app of the badge's mode sees, and helpers for drawing. An app is
// one header, src/apps/app_<name>.h, that defines a BadgeApp; src/core/apps.h lists
// them in menu order, and src/core/badge.h runs them (docs/adr/0008). No Arduino
// dependency: the badge, the browser simulator and the host tests run the
// same code. The rules for an app:
// - Colours are LED levels, 0 to LED_MAX_LEVEL (16), at f.light == 1 (the
//   LIGHT step as tuned); multiply by f.light. The core cuts every colour at
//   16 whatever the app draws. 16 is bright at arm's length, and a matrix
//   full of it takes 2.8 A and heats the badge: keep most of the picture dark.
// - All of its state lives in the block of `bytes` the core hands to start()
//   and frame(), zeroed before start(). No other allocation and no mutable
//   statics: the menu stops and restarts apps.
// - frame() draws the whole picture every time (grb holds the last frame,
//   or the menu's) and takes a few ms at most on the ESP32-S3 (240 MHz,
//   single-precision floating point only): the badge runs at 60 frames a
//   second and sends each frame while the next one is drawn.
#pragma once
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "core/look.h"
#include "core/meet.h"
#include "hardware/led.h"

struct Link;  // link.h: the other badge

typedef uint8_t BadgeGrb[LANES][LANE_LEDS * 3];  // a frame: green, red, blue per LED, lane by lane (led.h)

enum : uint8_t { BADGE_TOP = 1, BADGE_MIDDLE = 2, BADGE_BOTTOM = 4 };

// What the platform hands to the core each frame.
struct BadgeInput {
  float dt;            // seconds since the last frame
  float acc[3];        // acceleration in g as the matrix sees it: x to the right, y down, z out of the back
  float gyro[3];       // turning in degrees per second about those axes, right-handed: +z is clockwise seen from the front
  const float *sound;  // the microphone's samples since the last frame, 16 kHz, full scale 1
  int sound_n;
  uint8_t buttons;     // the BADGE_* buttons held now
  uint32_t seed;       // a few random bits
  // A picture streamed from a PC (host/stream.py), or null: LED levels, red,
  // green, blue for each of the 40 x 64 LEDs, row by row from the top left.
  const uint8_t *picture = nullptr;
  Link *link = nullptr;  // the radio to another badge, its `now` set; null without one
  uint8_t page_buttons = 0;  // as buttons, held on the settings page; they cannot open SETUP
};

// What an app gets each frame.
struct BadgeFrame {
  float dt;            // seconds since the last frame, 0.005 to 0.05
  float acc[3];        // as in BadgeInput: lying still and upright, (0, 1, 0)
  float gyro[3];
  const float *sound;  // as in BadgeInput; none while the SOUND setting is off
  int sound_n;
  uint8_t held;        // the BADGE_* buttons held now
  // BADGE_TOP and BADGE_BOTTOM: went down in this frame. BADGE_MIDDLE: a short
  // press ended in this frame (holding it for BADGE_MENU_HOLD_S opens the menu instead).
  uint8_t pressed;
  float light;         // the LIGHT setting as a factor, 0.25 to 2 (1 as tuned)
  uint16_t *best;      // this app's best score (AQUARIUM: its limit and its fish), kept over power cycles; 0 at first
  int8_t light_step;   // the app may set it: +1 one LIGHT step brighter, -1 dimmer
  const uint8_t *picture = nullptr;  // as in BadgeInput
  const char *name = BADGE_DEFAULT_NAME;  // the owner's, from the settings
  const Meet *meet = nullptr;  // the badges about; null while the MEET setting is off
  const BadgeLook *look = &BADGE_DEFAULT_LOOK;
  Link *link = nullptr;  // the other badge, for an app with BadgeApp::link; null without a radio
};

// A file from the microSD card, whole and in memory, or null; from the platform. One at a time: the
// next one replaces it, and the core drops it when the app stops. Its address is a multiple of 4.
const uint8_t *badge_file(const char *name, size_t &bytes);
void badge_file_drop();
extern "C" const char *badge_file_error();  // why it was null, for the matrix; empty if the card is fine but has no such file

enum : uint8_t { BADGE_SHOW, BADGE_PLAY };  // the menu's two groups

struct BadgeApp {
  const char *name;  // in the menu: capitals and digits, 9 characters at most
  uint8_t group;     // BADGE_SHOW or BADGE_PLAY
  size_t bytes;      // its state; 0 for none
  bool fast;         // the state in internal RAM if it can be spared (PSRAM is much slower)
  void (*start)(void *state, uint32_t seed);  // may be null
  void (*frame)(void *state, BadgeFrame &f, BadgeGrb grb);
  bool holds_middle = false;  // holding the middle button is part of the game: the menu takes longer to open
  uint8_t link = 0;  // LINK_* (link.h) if it talks to another badge: the radio is that link's while it runs
};

// A 3 by 5 font, capitals, digits and a few signs: one octal digit per row,
// the top row first; 4 is the left column, 1 the right.
inline uint16_t badge_glyph(char c) {
  static const uint16_t AZ[26] = {025755, 065656, 034443, 065556, 074647, 074644, 034553, 055755, 072227,
                                  011152, 055655, 044447, 057755, 065555, 025552, 065644, 025563, 065655,
                                  034216, 072222, 055557, 055552, 055775, 055255, 055222, 071247};
  static const uint16_t DIGITS[10] = {075557, 026227, 061247, 061216, 055711, 074616, 034757, 071122, 075757, 075716};
  if (c >= 'A' && c <= 'Z') return AZ[c - 'A'];
  if (c >= '0' && c <= '9') return DIGITS[c - '0'];
  switch (c) {
    case '>': return 042124;
    case '<': return 012421;
    case '-': return 000700;
    case '.': return 000002;
    case ':': return 002020;
    case '!': return 022202;
    case '?': return 061202;
    case '/': return 011244;
    case '_': return 000007;
    case '^': return 025000;
    case '+': return 002720;
  }
  return 0;
}

inline int badge_text_width(const char *s) { return s && *s ? 4 * (int)strlen(s) - 1 : 0; }

// Text with its top left at (x, y), four LEDs a character. Returns the x after it.
inline int badge_text(BadgeGrb grb, int x, int y, const char *s, const uint8_t rgb[3]) {
  for (; *s; s++, x += 4)
    for (int row = 0; row < 5; row++)
      for (int col = 0; col < 3; col++)
        if ((badge_glyph(*s) >> 3 * (4 - row) & 4 >> col) && x + col >= 0 && x + col < LED_W && y + row >= 0 && y + row < LED_H)
          led_set(grb, x + col, y + row, rgb);
  return x;
}

// A colour of LED levels at the LIGHT factor: never dark if it is meant to show.
inline void badge_colour(float light, const uint8_t rgb[3], uint8_t out[3]) {
  for (int c = 0; c < 3; c++) {
    int v = (int)(rgb[c] * light + 0.5f);
    out[c] = !rgb[c] ? 0 : v < 1 ? 1 : v > LED_MAX_LEVEL ? LED_MAX_LEVEL : v;
  }
}

// Text across the middle. What does not fit runs through again and again: `t` is how long it has, in seconds.
constexpr float BADGE_RUN_SPEED = 18;  // LEDs a second
constexpr int BADGE_RUN_GAP = 12;      // LEDs before it comes round again
inline void badge_centre(BadgeGrb grb, int y, const char *s, const uint8_t rgb[3], float light, float t = 0) {
  uint8_t c[3];
  badge_colour(light, rgb, c);
  const int w = badge_text_width(s);
  if (w <= LED_W) return (void)badge_text(grb, (LED_W - w) / 2, y, s, c);
  const int x = -(int)fmodf(t * BADGE_RUN_SPEED, w + BADGE_RUN_GAP);
  badge_text(grb, x, y, s, c), badge_text(grb, x + w + BADGE_RUN_GAP, y, s, c);
}

// A random number from 0 to 1, stepping `state` on: a linear congruential
// generator, so any state works, 0 too.
inline float badge_random(uint32_t &state) {
  state = state * 1664525u + 1013904223u;
  return (state >> 8) * (1.0f / 16777216);
}

inline float badge_clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

// For apps drawn with the badge turned a quarter to the left, its top edge
// to the left (as Doom and Bad Apple were on the first matrix): (x, y) on a
// picture WIDE_W wide and WIDE_H high, from its top left. Gravity on that
// picture is (f.acc[1], -f.acc[0]).
constexpr int WIDE_W = LED_H, WIDE_H = LED_W;
inline void badge_set_wide(BadgeGrb grb, int x, int y, const uint8_t rgb[3]) {
  if (x >= 0 && x < WIDE_W && y >= 0 && y < WIDE_H) led_set(grb, LED_W - 1 - y, x, rgb);
}

// For drawing that moves by less than an LED: adds a colour (LED levels,
// red, green, blue) times a, the share of the LED it covers, to the LED at
// (x, y), never above LED_MAX_LEVEL.
inline void badge_add(BadgeGrb grb, int x, int y, const float rgb[3], float a) {
  if (x < 0 || x >= LED_W || y < 0 || y >= LED_H || a <= 0) return;
  uint8_t *led = led_pixel(grb, x, y);  // green, red, blue
  const int from[3] = {1, 0, 2};
  for (int c = 0; c < 3; c++) led[c] = (uint8_t)fminf(LED_MAX_LEVEL, led[c] + rgb[from[c]] * a + 0.5f);
}

// The same on the sideways picture of badge_set_wide().
inline void badge_add_wide(BadgeGrb grb, int x, int y, const float rgb[3], float a) {
  if (x >= 0 && x < WIDE_W && y >= 0 && y < WIDE_H) badge_add(grb, LED_W - 1 - y, x, rgb, a);
}

// Paints a colour over the LED at (x, y) of the sideways picture, k of the
// way (1 covers it), never above LED_MAX_LEVEL.
inline void badge_put_wide(BadgeGrb grb, int x, int y, const float rgb[3], float k) {
  if (x < 0 || x >= WIDE_W || y < 0 || y >= WIDE_H || k <= 0) return;
  uint8_t *led = led_pixel(grb, LED_W - 1 - y, x);  // green, red, blue
  const int from[3] = {1, 0, 2};
  k = fminf(k, 1);
  for (int c = 0; c < 3; c++) led[c] = (uint8_t)fminf(LED_MAX_LEVEL, led[c] * (1 - k) + rgb[from[c]] * k + 0.5f);
}

// An app that is not there yet: its name, and SOON.
inline void badge_placeholder(BadgeGrb grb, const char *name, float light) {
  static const uint8_t GREY[3] = {5, 5, 5};
  uint8_t c[3];
  badge_colour(light, GREY, c);
  memset(grb, 0, sizeof(BadgeGrb));
  badge_text(grb, (LED_W - badge_text_width(name)) / 2, 26, name, c);
  badge_text(grb, (LED_W - badge_text_width("SOON")) / 2, 34, "SOON", c);
}
