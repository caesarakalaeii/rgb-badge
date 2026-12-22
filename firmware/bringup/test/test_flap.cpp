// g++ -std=c++17 -O2 -Isrc -o /tmp/test_flap test/test_flap.cpp && /tmp/test_flap
// The flapper's rules on the host: flapping on the button's edge or a jerk, gaps, scoring, game over and the best score.
#include <assert.h>
#include <stdio.h>
#include "badge_app.h"
#include "app_flap.h"

static FlapApp a;
static BadgeGrb grb;
static uint16_t best;
static float light = 1;
static float acc[3] = {-1, 0, 0};  // held sideways, its top edge to the left

static void step(uint8_t held = 0, uint8_t pressed = 0) {
  BadgeFrame f = {1 / 60.0f, {acc[0], acc[1], acc[2]}, {0, 0, 0}, nullptr, 0, held, pressed, light, &best, 0};
  flap_app_frame(&a, f, grb);
}
static void run(int n, uint8_t held = 0) {
  for (int i = 0; i < n; i++) step(held);
}
static int peak() {
  int most = 0;
  for (auto &lane : grb)
    for (uint8_t v : lane) most = v > most ? v : most;
  return most;
}
static void clear() {
  for (FlapPipe &p : a.p) p.x = 1e4f;
}

int main() {
  // New pipes come a spacing apart, their gaps on the picture and never too far from the last one.
  for (uint32_t seed = 1; seed < 40; seed++) {
    a = {}, flap_app_start(&a, seed);
    flap_new(a);
    for (int i = 0; i < 500; i++) {
      a.score = i / 10;
      FlapPipe &p = a.p[i % FLAP_PIPES], &last = a.p[(i + FLAP_PIPES - 1) % FLAP_PIPES];
      flap_spawn(a, p);
      assert(p.x == last.x + FLAP_SPACING && fabsf(p.y - last.y) <= FLAP_SHIFT);
      assert(p.y - p.half > 1.999f && p.y + p.half < WIDE_H - 2.999f && p.half >= FLAP_HALF_MIN && !p.passed);
    }
  }

  // The start screen: top switches the motion flap on and off.
  a = {}, flap_app_start(&a, 1);
  step();
  assert(a.mode == FLAP_TITLE && !a.motion && peak() > 0);
  step(BADGE_TOP, BADGE_TOP), step();
  assert(a.motion);
  step(BADGE_TOP, BADGE_TOP), step();
  assert(!a.motion);
  // The middle button flaps the moment it goes down, and that starts the round.
  step(BADGE_MIDDLE);
  assert(a.mode == FLAP_PLAY && a.vy < 0 && a.score == 0);
  clear();
  // Held, it flaps only once; a short press ending (pressed) is no flap either.
  run(40, BADGE_MIDDLE);
  assert(a.vy > 0);
  step(0, BADGE_MIDDLE);
  assert(a.vy > 0);
  // Tapping keeps it up; the ceiling stops it.
  for (int i = 0; i < 200; i++) {
    step(i % 6 == 0 ? BADGE_MIDDLE : 0);
    assert(a.y >= FLAP_R - 0.01f);
  }
  assert(a.mode == FLAP_PLAY && a.y < WIDE_H / 2);

  // Through a gap: one point, once.
  a.p[0] = {FLAP_X + 3, 20, 7, false};
  for (int i = 0; i < 90; i++) a.y = 20, a.vy = 0, step();
  assert(a.mode == FLAP_PLAY && a.score == 1 && a.p[0].passed);
  for (int i = 0; i < 30; i++) a.y = 20, a.vy = 0, step();
  assert(a.score == 1);
  // Into a pipe: the round is over, the best kept.
  a.p[1] = {FLAP_X - 1, 5, 4, false};
  step();
  assert(a.mode == FLAP_OVER && best == 1 && a.record);
  // Presses right after don't count; then a tap starts again, and flaps.
  step(BADGE_MIDDLE), step();
  assert(a.mode == FLAP_OVER);
  run(60);
  step(BADGE_MIDDLE);
  assert(a.mode == FLAP_PLAY && a.score == 0 && a.vy < 0);
  // Left alone it drops into the goo vat; a worse round leaves the best alone.
  clear();
  run(300);
  assert(a.mode == FLAP_OVER && best == 1 && !a.record);

  // Motion on: a sharp jerk upward starts and flaps, holding still does not.
  run(60);
  step(BADGE_TOP, BADGE_TOP);
  assert(a.motion);
  run(60);
  assert(a.mode == FLAP_OVER);
  acc[0] = -1.9f, step(), acc[0] = -1;
  assert(a.mode == FLAP_PLAY && a.vy < 0);
  clear();
  run(30);
  assert(a.vy > 0);
  acc[0] = -1.9f, step(), acc[0] = -1;
  assert(a.vy < 0);
  // Tilting slowly is no jerk.
  run(30);
  for (int i = 0; i < 60; i++) acc[0] = -cosf(i * 0.01f), acc[1] = sinf(i * 0.01f), step();
  assert(a.vy > 0);
  acc[0] = -1, acc[1] = 0;
  // Motion off: the same jerk does nothing.
  a.motion = false;
  run(10);
  acc[0] = -1.9f, step(), acc[0] = -1;
  assert(a.vy > 0);

  // Never above LED_MAX_LEVEL at the brightest LIGHT, still there at the dimmest.
  light = 2;
  for (int i = 0; i < 3000; i++) {
    step(i % 25 < 2 ? BADGE_MIDDLE : 0);
    assert(peak() <= LED_MAX_LEVEL);
  }
  light = 0.25f;
  step();
  assert(peak() > 0);
  puts("app_flap.h ok");
}
