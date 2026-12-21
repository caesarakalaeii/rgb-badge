// g++ -std=c++17 -O2 -Isrc -o /tmp/test_kaomoji test/test_kaomoji.cpp && /tmp/test_kaomoji
// Host check of src/app_kaomoji.h: the faces for the mascot's moods, the pokes, the colour
// themes, the change from one face to the next, and never above LED_MAX_LEVEL.
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "badge_app.h"
#include "app_kaomoji.h"

static KaoApp a;
static BadgeGrb grb;
static uint16_t best;
static float acc[3] = {0, 1, 0}, light = 1;
static float sound[267];
static int sound_n, lit;

static void step(uint8_t pressed = 0) {
  BadgeFrame f = {1 / 60.0f, {acc[0], acc[1], acc[2]}, {0, 0, 0}, sound_n ? sound : nullptr, sound_n, pressed, pressed, light, &best, 0};
  kaomoji_app_frame(&a, f, grb);
  lit = 0;
  for (int lane = 0; lane < LANES; lane++)
    for (int i = 0; i < LANE_LEDS * 3; i++) assert(grb[lane][i] <= LED_MAX_LEVEL), lit += grb[lane][i] > 0;
}
static void steps(int n) {
  for (int i = 0; i < n; i++) step();
}
static int colour(int c) {  // the summed levels of red (0), green (1) or blue (2)
  int sum = 0;
  for (int y = 0; y < LED_H; y++)
    for (int x = 0; x < LED_W; x++) sum += led_pixel(grb, x, y)[c == 0 ? 1 : c == 1 ? 0 : 2];
  return sum;
}
static bool calm() { return a.shown == KF_CALM || a.shown == KF_CUTE || a.shown == KF_SMILE; }

int main() {
  kaomoji_app_start(&a, 1);
  steps(60);
  assert(a.shown == KF_CALM && lit > 60 && lit < 900);  // a face, and mostly dark

  // The top button cheers it up; three pokes in a row and it is in love. The face does not
  // jump: it squashes, changes, and springs back.
  step(BADGE_TOP);
  assert(a.shown == KF_CALM && a.swap > 0);
  steps(15);
  assert(a.shown == KF_HAPPY && a.swap == 0);
  step(BADGE_TOP), steps(5), step(BADGE_TOP), steps(15);
  assert(a.shown == KF_LOVE);
  steps(6 * 60);
  assert(calm());
  // The bottom one makes it grumpy, then sad.
  step(BADGE_BOTTOM), steps(15);
  assert(a.shown == KF_GRUMPY);
  step(BADGE_BOTTOM), steps(5), step(BADGE_BOTTOM), steps(15);
  assert(a.shown == KF_SAD);
  steps(6 * 60);
  assert(calm());

  // The middle one changes the colours, round and round: lime has no blue, the next one has.
  assert(a.theme == 0 && colour(2) == 0 && colour(1) > colour(0));
  step(BADGE_MIDDLE);
  assert(a.theme == 1 && colour(2) > 0);
  for (int i = 1; i < KAO_THEMES; i++) step(BADGE_MIDDLE), steps(30), assert(lit > 60);
  assert(a.theme == 0);

  // Upside down it panics (and flips the table); upright again it calms down.
  acc[1] = -1, steps(120);
  assert(a.shown == KF_PANIC);
  acc[1] = 1, steps(240);
  assert(calm());

  // Shaken: a fright at once, dizzy when it stops.
  for (int i = 0; i < 120; i++) {
    acc[0] = i & 1 ? 0.8f : -0.8f, step();
    if (i == 15) assert(a.shown == KF_SHOCK);
  }
  acc[0] = 0, steps(60);
  assert(a.shown == KF_DIZZY);
  steps(5 * 60);
  assert(calm());

  // Music: bass on the beat twice a second. It grooves, its arms swing from side to side.
  int swings = 0;
  for (int i = 0; i < 8 * 60; i++) {
    for (int n = 0; n < 267; n++) sound[n] = i % 30 < 5 ? 0.4f * sinf(n * 0.0236f) : 0.002f * (rand() % 100 - 50) / 50;
    sound_n = 267;
    int8_t side = a.dance;
    step();
    swings += a.dance != side;
  }
  assert(a.shown == KF_GROOVE && swings > 8);
  sound_n = 0, steps(6 * 60);
  assert(calm());

  // Left lying still it gets drowsy, then falls asleep; a poke wakes it.
  steps(25 * 60);
  assert(a.shown == KF_DROWSY);
  steps(20 * 60);
  assert(a.shown == KF_ASLEEP);
  step(BADGE_TOP), steps(15);
  assert(a.shown == KF_HAPPY);
  steps(6 * 60);
  assert(calm());

  // The calm face changes now and then by itself (a nudge every 10 s keeps it awake).
  bool seen[KF_COUNT] = {};
  for (int i = 0; i < 60 * 60; i++) acc[0] = i % 600 < 2 ? 0.1f : 0, step(), seen[a.shown] = true;
  assert(seen[KF_CALM] && seen[KF_CUTE] && seen[KF_SMILE]);

  // Everything at once, at the brightest LIGHT: never above LED_MAX_LEVEL, never dark.
  light = 2;
  for (int i = 0; i < 6000; i++) {
    acc[0] = sinf(i * 0.01f) + (i % 300 < 30 ? (i & 1 ? 0.7f : -0.7f) : 0), acc[1] = cosf(i * 0.01f), acc[2] = i % 1000 > 700;
    step((uint8_t)(rand() % 40 == 0 ? 1 << rand() % 3 : 0));
    assert(lit > 30);
  }
  puts("app_kaomoji.h ok");
}
