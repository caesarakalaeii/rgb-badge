// g++ -std=c++17 -O2 -Isrc -o /tmp/test_aquarium test/test_aquarium.cpp && /tmp/test_aquarium
// The aquarium on the host: level water and fish at any angle, feeding, growing, dying, taking out, eggs, the
// limit and its menu, and what is kept. Two badges visiting each other are in test/test_link.cpp.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <initializer_list>
#include "apps/app_aquarium.h"

static AquaApp a;
static BadgeGrb grb;
static uint16_t best;
static float roll = 0, light = 1;  // roll in degrees: turned clockwise

static void frame(uint8_t pressed = 0, float spin = 0, float jolt = 0) {
  const float r = roll * 3.14159265f / 180;
  BadgeFrame f = {1 / 60.0f, {sinf(r) + jolt, cosf(r), 0}, {0, 0, spin}, nullptr, 0, 0, pressed, light, &best, 0};
  aqua_app_frame(&a, f, grb);
}
static void run(float seconds) {
  for (int i = 0; i < seconds * 60; i++) frame();
}
static void begin(uint16_t kept = 0, uint32_t seed = 1) {
  best = kept, a = {}, roll = 0, aqua_app_start(&a, seed), frame();
}
static int count(uint8_t state) {
  int n = 0;
  for (const AquaFish &f : a.fish) n += f.state == state;
  return n;
}
static AquaFish &first(uint8_t state) {
  for (AquaFish &f : a.fish)
    if (f.state == state) return f;
  abort();
}
static int peak() {
  int most = 0;
  for (auto &lane : grb)
    for (uint8_t v : lane) most = v > most ? v : most;
  return most;
}
// The place on the matrix, from its top left.
static float px(const AquaFish &f) { return LED_W * 0.5f + f.s * a.dy + f.h * a.dx; }
static float py(const AquaFish &f) { return LED_H * 0.5f + f.h * a.dy - f.s * a.dx; }
static void in_the_water() {
  for (const AquaFish &f : a.fish) {
    if (f.state != AQ_FISH || f.away) continue;
    assert(px(f) > 0 && px(f) < LED_W && py(f) > 0 && py(f) < LED_H && f.h > a.top - 2 && f.h < a.sand + 2);
  }
}

int main() {
  // However it is held, the right share of the matrix is above the surface and in the sand.
  for (float degrees = -180; degrees < 180; degrees += 7) {
    const float r = degrees * 3.14159265f / 180;
    a = {}, a.dx = sinf(r), a.dy = cosf(r), aqua_measure(a);
    int air = 0, sand = 0;
    for (int y = 0; y < LED_H; y++)
      for (int x = 0; x < LED_W; x++) {
        const float h = (x + 0.5f - LED_W / 2) * a.dx + (y + 0.5f - LED_H / 2) * a.dy;
        air += h < a.top, sand += h > a.sand;
      }
    assert(fabsf(air / 2560.0f - AQUA_AIR) < 0.02f && fabsf(sand / 2560.0f - AQUA_SAND) < 0.02f);
  }

  // Turned either way, by the accelerometer alone, down is down again and the fish are in the water.
  begin();
  assert(count(AQ_FISH) == AQUA_START && a.cap == AQUA_CAP);
  for (float to : {30.0f, 90.0f, 180.0f, -90.0f, -45.0f, 0.0f}) {
    roll = to, run(4);
    const float r = to * 3.14159265f / 180;
    assert(fabsf(a.dx - sinf(r)) < 0.02f && fabsf(a.dy - cosf(r)) < 0.02f);
    in_the_water();
  }
  // Turned with the gyro, the horizon keeps up at once: a quarter turn in half a second, never more than 3 degrees off.
  for (int i = 0; i < 30; i++) {
    roll += 3, frame(0, 180);
    const float r = roll * 3.14159265f / 180;
    assert(a.dx * sinf(r) + a.dy * cosf(r) > 0.9986f);
  }
  // Lying flat, with no gravity in the matrix's plane, the horizon stays.
  begin();
  for (int i = 0; i < 300; i++) {
    BadgeFrame f = {1 / 60.0f, {0.02f, -0.02f, 1}, {0, 0, 0}, nullptr, 0, 0, 0, 1, &best, 0};
    aqua_app_frame(&a, f, grb);
  }
  assert(a.dy > 0.999f);
  // A jolt makes waves and frightens the fish; both calm down.
  begin(), run(3);
  for (int i = 0; i < 12; i++) frame(0, 0, i < 6 ? 1.2f : -1.2f);
  float swell = 0;
  for (int i = 0; i < 30; i++) {
    frame();
    for (float w : a.wave) swell = fmaxf(swell, fabsf(w));
  }
  assert(swell > 1.5f && first(AQ_FISH).fright > 0);
  run(15);
  for (float w : a.wave) assert(fabsf(w) < 0.5f);
  assert(first(AQ_FISH).fright == 0);
  // Moved about, the water rolls: high waves, but no LED's height changes its speed abruptly. Left alone it lies flat again.
  begin(), run(2);
  float crest = 0, rough = 0, before = 0, last = 0;
  for (int i = 0; i < 600; i++) {
    const float t = i / 60.0f, spin = 60 * cosf(3 * t);
    roll = 20 * sinf(3 * t), frame(0, spin, 0.2f * sinf(12 * t) + 0.03f * sinf(44 * t));
    const float now = aqua_surface(a, AQUA_COLS / 2 + 10);
    if (i > 120) crest = fmaxf(crest, fabsf(now)), rough = fmaxf(rough, fabsf(now - 2 * last + before));
    before = last, last = now;
  }
  assert(crest > 2 && crest < 8 && rough < 0.03f);
  roll = 0, run(20);
  for (int i = 0; i < AQUA_COLS; i++) assert(fabsf(aqua_surface(a, i)) < 0.2f);

  // A young fish finds the food and grows by it; nothing is left over.
  begin();
  for (int i = 1; i < AQUA_MAX; i++) a.fish[i].state = AQ_NONE;
  a.fish[0].grown = 0.2f;
  frame(BADGE_TOP), run(20);
  assert(a.fish[0].grown > 0.2f + 2 * AQUA_MEAL);
  // Without food it takes AQUA_GROW_S.
  begin();
  a.fish[0].grown = 0, run(60);
  assert(a.fish[0].grown > 50 / AQUA_GROW_S && a.fish[0].grown < 70 / AQUA_GROW_S);

  // Every fish has two to four hours; then it floats up belly first and is gone.
  for (uint32_t seed = 0; seed < 50; seed++) {
    begin(0, seed);
    for (const AquaFish &f : a.fish) assert(f.state == AQ_NONE || (f.life >= 7200 && f.life <= 14400));
  }
  begin();
  a.fish[0].age = (uint16_t)(a.fish[0].life - 2), run(4);
  assert(a.fish[0].state == AQ_DEAD && aqua_count(a) == AQUA_START - 1);
  run(20);
  assert(a.fish[0].h < a.top + 3);
  run(8);
  assert(a.fish[0].state == AQ_NONE);

  // Bottom takes out one at a time, the oldest first; an empty tank stays empty until it is fed.
  begin();
  a.fish[1].age = 500, frame(BADGE_BOTTOM);
  assert(a.fish[1].state == AQ_NONE && count(AQ_FISH) == AQUA_START - 1);
  for (int i = 0; i < 5; i++) frame(BADGE_BOTTOM);
  assert(aqua_count(a) == 0 && best >> 8 == 1);
  run(5);
  assert(aqua_count(a) == 0);
  begin(best);
  assert(aqua_count(a) == 0);  // also after a power cycle
  frame(BADGE_TOP), run(10);
  assert(count(AQ_FISH) == 1 && !first(AQ_FISH).away);
  in_the_water();

  // An egg hatches into a small fish with its looks.
  AquaFish *egg = aqua_add(a, AQ_EGG, 22, 0, a.sand);
  assert(egg && count(AQ_EGG) == 1);
  run(AQUA_HATCH_S * 1.5f + 1);
  assert(egg->state == AQ_FISH && egg->look == 22 && egg->grown < 0.1f);

  // The menu: middle opens it, top and bottom change the limit within its ends, and neither feeds nor takes out.
  begin();
  frame(BADGE_MIDDLE);
  assert(a.menu);
  for (int i = 0; i < 20; i++) frame(BADGE_TOP);
  assert(a.cap == AQUA_MAX && aqua_count(a) == AQUA_START);
  for (const AquaBit &b : a.flake) assert(b.left <= 0);
  frame(BADGE_MIDDLE);
  assert(!a.menu);
  // Never more than the limit, eggs included.
  for (int i = 0; i < 20; i++) aqua_add(a, AQ_EGG, 0, 0, 0);
  assert(aqua_count(a) == AQUA_MAX);
  // Lowering it takes the surplus out, the eggs first or last does not matter, but never the last one.
  frame(BADGE_MIDDLE);
  for (int i = 0; i < 20; i++) frame(BADGE_BOTTOM);
  assert(a.cap == 1 && aqua_count(a) == 1);
  run(AQUA_MENU_S + 1);
  assert(!a.menu);  // it closes by itself
  // The limit and the number of fish are kept; nonsense in the store is not believed.
  begin(best);
  assert(a.cap == 1 && aqua_count(a) == 1);
  begin(0xFFFF);
  assert(a.cap == AQUA_CAP && aqua_count(a) == AQUA_CAP);

  // Any input for long: no colour too bright, no fish out of the water, no number gone bad.
  uint32_t r = 5;
  for (float l : {0.25f, 1.0f, 2.0f}) {
    begin(AQUA_MAX), light = l;
    for (int i = 0; i < 20000; i++) {
      const float spin = badge_random(r) < 0.5f ? 0 : 400 * badge_random(r) - 200;
      roll += spin / 60;
      frame(badge_random(r) < 0.02f ? 1 << (int)(3 * badge_random(r)) : 0, spin, badge_random(r) < 0.1f ? 4 * badge_random(r) - 2 : 0);
      assert(peak() > 0 && peak() <= LED_MAX_LEVEL && aqua_count(a) <= a.cap);
      for (const AquaFish &f : a.fish) assert(isfinite(f.s + f.h + f.vs + f.vh));
      for (float w : a.wave) assert(isfinite(w));
      in_the_water();
    }
  }
  puts("app_aquarium.h ok");
}
