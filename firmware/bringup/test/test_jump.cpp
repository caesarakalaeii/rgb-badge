// g++ -std=c++17 -O2 -Isrc -o /tmp/test_jump test/test_jump.cpp && /tmp/test_jump
// The jumper's rules on the host: bouncing, steering, landing, scoring, game over and the best score.
#include <assert.h>
#include <stdio.h>
#include "badge_app.h"
#include "app_jump.h"

static JumpApp a;
static BadgeGrb grb;
static uint16_t best;
static float light = 1;

// One frame at 60 a second, held upright unless acc says otherwise.
static void step(uint8_t held = 0, uint8_t pressed = 0, float ax = 0, float az = 0) {
  BadgeFrame f = {1 / 60.0f, {ax, sqrtf(fmaxf(0, 1 - ax * ax - az * az)), az}, {0, 0, 0}, nullptr, 0, held, pressed, light, &best, 0};
  jump_app_frame(&a, f, grb);
  assert(a.x >= 0 && a.x < LED_W);
}
static void run(int n, uint8_t held = 0, float ax = 0, float az = 0) {
  for (int i = 0; i < n; i++) step(held, 0, ax, az);
}
static int peak() {
  int most = 0;
  for (auto &lane : grb)
    for (uint8_t v : lane) most = v > most ? v : most;
  return most;
}
// Only the start platform is left: nothing above to land on, nothing new made.
static void alone() {
  for (int i = 1; i < JUMP_PLATFORMS; i++) a.p[i].h = 1e6f;
  a.top = 1e6f;
}

int main() {
  // Every solid platform can be reached from the one below; breaking ones sit between them.
  assert(JUMP_V * JUMP_V / (2 * JUMP_G) > JUMP_GAP_MAX + 2);
  for (uint32_t seed = 1; seed < 40; seed++) {
    a = {}, jump_app_start(&a, seed);
    a.top = 0;
    for (int i = 0; i < 2000; i++) {
      JumpPlatform p;
      float below = a.top;
      jump_spawn(a, p);
      assert(p.x >= 0 && p.x + p.w <= LED_W && p.w >= 5);
      if (p.kind == JUMP_RUST) assert(p.h > below && p.h < below + JUMP_GAP_MIN && a.top == below);
      else assert(p.h == a.top && p.h - below >= JUMP_GAP_MIN && p.h - below <= JUMP_GAP_MAX);
    }
  }

  // The start screen: the middle button switches between tilt and the buttons.
  a = {}, jump_app_start(&a, 1);
  step();
  assert(a.mode == JUMP_TITLE && !a.buttons && peak() > 0);
  step(0, BADGE_MIDDLE);
  assert(a.buttons);
  step(0, BADGE_MIDDLE);
  assert(!a.buttons);

  // Top starts. Left alone the blob keeps bouncing on the start platform, as high as a jump goes.
  step(BADGE_TOP, BADGE_TOP);
  assert(a.mode == JUMP_PLAY && a.score == 0);
  alone();
  float high = 0, low = 1e9f;
  for (int i = 0; i < 600; i++) {
    step();
    high = fmaxf(high, a.h), low = fminf(low, a.h);
  }
  assert(a.mode == JUMP_PLAY && low > -0.01f && fabsf(high - JUMP_V * JUMP_V / (2 * JUMP_G)) < 1.5f);
  assert(a.score == (int)high && a.x == LED_W / 2);

  // The buttons steer: bottom right, top left; the sides wrap round. (The start pipe made as wide as the picture.)
  a.p[0].x = 0, a.p[0].w = LED_W;
  run(20, BADGE_BOTTOM);
  assert(a.vx > JUMP_RUN * 0.8f);
  a.x = LED_W - 0.5f;
  run(5, BADGE_BOTTOM);
  assert(a.x < 5);
  run(30, BADGE_TOP);
  assert(a.vx < -JUMP_RUN * 0.8f);
  run(30);
  assert(fabsf(a.vx) < 1);

  // Tilt steers too: right side down goes right; not while the badge lies flat.
  run(30, 0, 0.4f);
  assert(a.vx > JUMP_RUN * 0.8f);
  run(40, 0, 0.3f, 0.95f);
  assert(fabsf(a.vx) < 1);
  run(40, 0, -0.4f);
  assert(a.vx < -JUMP_RUN * 0.8f);

  // With buttons chosen, tilt does nothing.
  a.buttons = true;
  run(40, 0, 0.5f);
  assert(fabsf(a.vx) < 1);
  a.buttons = false;

  // Landing from above bounces; rising through a platform does not stop the blob.
  JumpPlatform &p = a.p[1];
  p = {};
  p.x = a.x - 3, p.w = 7, p.h = a.h + 4;
  a.vy = 60;
  run(10);
  assert(a.vy < 60 && a.h > p.h);  // went through
  while (a.vy > 0) step();
  while (a.h > p.h + 0.5f) step();
  step(), step();
  assert(a.vy > 0 && a.h >= p.h && a.squash > 0);
  // A breaking platform breaks and lets the blob fall through.
  float rust_h = a.h + 6;
  p = {};
  p.x = a.x - 3, p.w = 7, p.h = rust_h, p.kind = JUMP_RUST;
  while (!(a.vy < 0 && a.h < rust_h - 2)) step();
  assert(p.broken);
  // A vent launches higher than a jump.
  JumpPlatform &v = a.p[2];
  v = {};
  v.x = a.x - 3, v.w = 7, v.h = a.h - 3, v.vent = true;
  while (a.vy < 0) step();
  assert(a.vy > JUMP_V * 1.3f);
  // The score is the height climbed; the camera follows up, never down.
  int score = a.score;
  float cam = a.cam;
  while (a.vy > 0) step();
  assert(a.score > score && a.cam > cam);

  // Nothing left to land on: the blob falls off the bottom and the round is over, a new best kept.
  for (int i = 0; i < JUMP_PLATFORMS; i++) a.p[i].h = 1e6f;
  while (a.mode == JUMP_PLAY) step();
  assert(a.mode == JUMP_OVER && best == a.score && best > 0);
  // Presses right after the fall don't count (a button may still be down); then top starts again.
  step(BADGE_TOP, BADGE_TOP);
  assert(a.mode == JUMP_OVER);
  run(60);
  step(BADGE_BOTTOM, BADGE_BOTTOM);
  assert(a.mode == JUMP_PLAY && a.score == 0);
  // A worse round leaves the best alone.
  uint16_t was = best = 60000;
  alone();
  for (int i = 0; i < JUMP_PLATFORMS; i++) a.p[i].h = 1e6f;
  while (a.mode == JUMP_PLAY) step();
  assert(a.mode == JUMP_OVER && best == was);

  // Never above LED_MAX_LEVEL at the brightest LIGHT, still there at the dimmest.
  light = 2;
  for (int i = 0; i < 2000; i++) {
    step(i % 90 < 40 ? BADGE_TOP : 0, i % 400 == 100 ? BADGE_BOTTOM : 0, 0.3f * sinf(i * 0.01f));
    assert(peak() <= LED_MAX_LEVEL);
  }
  light = 0.25f;
  step();
  assert(peak() > 0);
  puts("app_jump.h ok");
}
