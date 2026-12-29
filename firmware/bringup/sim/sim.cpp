// The badge's mode (src/core/badge.h) in the browser: built to WebAssembly by
// sim/serve.py, driven by sim/index.html, which hands over the buttons, the
// tilt and the microphone each frame and draws the LEDs that come back.
//
//   clang++ --target=wasm32-wasip1 --sysroot=/usr/share/wasi-sysroot -O2 -std=c++17 \
//     -fno-exceptions -mexec-model=reactor -Isrc -o sim.wasm sim/sim.cpp
//
// A reactor module: JS calls _initialize() once (static constructors), then
// begin(). WASI imports the C library may pull in (snprintf) get stubs from the page.
#include <stdlib.h>
#include "core/badge.h"

void *badge_alloc(size_t bytes, bool) { return malloc(bytes); }
void badge_free(void *p) { free(p); }

// The card's files (sd/), which the page puts here before it begins: the name into file_name(), the bytes to file_add().
static struct { char name[16]; uint8_t *bytes; size_t n; } files[8];
static char file_named[16];
const uint8_t *badge_file(const char *name, size_t &bytes) {
  for (auto &f : files)
    if (f.bytes && !strcmp(f.name, name)) return bytes = f.n, f.bytes;
  return nullptr;
}
void badge_file_drop() {}
const char *badge_file_error() { return ""; }

static Badge badge;
static uint8_t grb[LANES][LANE_LEDS * 3];
static uint8_t rgb[LED_W * LED_H * 3];  // what JS reads: red, green, blue per LED, row by row from the top left
static float sound[4096];               // what JS writes: the microphone's samples since the last frame

#define EXPORT(name) extern "C" __attribute__((export_name(#name)))

// Starts again with the given app, and everything else as from a fresh store.
EXPORT(begin) int begin(int app) {
  badge_end(badge);
  badge.set = BADGE_DEFAULTS;
  badge.set.app = (uint8_t)app;
  return badge_begin(badge, (uint32_t)app * 2654435761u + 12345);
}

EXPORT(file_name) char *file_name() { return file_named; }
EXPORT(file_add) uint8_t *file_add(int n) {  // null if there is no room
  for (auto &f : files) {
    if (f.bytes) continue;
    memcpy(f.name, file_named, sizeof f.name);
    f.name[sizeof f.name - 1] = 0;
    return f.n = (size_t)n, f.bytes = (uint8_t *)malloc(n);
  }
  return nullptr;
}

EXPORT(sound_buffer) float *sound_buffer() { return sound; }
EXPORT(sound_capacity) int sound_capacity() { return sizeof sound / sizeof *sound; }

// One frame; returns the LEDs. Acceleration in g and turning in degrees per
// second as BadgeInput has them; sound_n samples are taken from sound_buffer().
EXPORT(frame) uint8_t *frame(float dt, int buttons, float ax, float ay, float az, float gx, float gy, float gz, int sound_n, int seed) {
  BadgeInput in = {dt, {ax, ay, az}, {gx, gy, gz}, sound, sound_n < 0 ? 0 : sound_n > sound_capacity() ? sound_capacity() : sound_n,
                   (uint8_t)buttons, (uint32_t)seed, nullptr};
  badge_frame(badge, in, grb);
  for (int y = 0; y < LED_H; y++)
    for (int x = 0; x < LED_W; x++) {
      const uint8_t *led = led_pixel(grb, x, y);
      uint8_t *out = rgb + (y * LED_W + x) * 3;
      out[0] = led[1], out[1] = led[0], out[2] = led[2];
    }
  return rgb;
}

EXPORT(menu_open) int menu_open() { return badge.menu; }
EXPORT(app) int app() { return badge.set.app; }
EXPORT(brightness) int brightness() { return badge.set.brightness; }
EXPORT(sound_on) int sound_on() { return badge.set.sound; }
EXPORT(menu_hold) float menu_hold() { return badge.hold; }
EXPORT(app_count) int app_count() { return BADGE_APP_COUNT; }
EXPORT(menu_line) int menu_line() { return badge.sel; }
EXPORT(app_line) int app_line(int i) { return badge_line_of(badge, (int8_t)i); }
EXPORT(app_name) const char *app_name(int i) { return i >= 0 && i < BADGE_APP_COUNT ? BADGE_APPS[i].name : ""; }
