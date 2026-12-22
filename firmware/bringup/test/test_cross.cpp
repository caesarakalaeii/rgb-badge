// g++ -std=c++17 -O2 -Isrc -o /tmp/test_cross test/test_cross.cpp && /tmp/test_cross
// The lane crosser's rules on the host: hopping, traffic, riding the goo, the pods, the clock, levels,
// scoring, game over and the best score; and a careful player who looks half a second ahead gets across.
#include <assert.h>
#include <stdio.h>
#include "badge_app.h"
#include "app_cross.h"

static CrossApp a;
static BadgeGrb grb;
static uint16_t best;
static float light = 1;

static BadgeFrame frame(uint8_t held, uint8_t pressed, uint16_t *keep) {
  return {1 / 60.0f, {0, 1, 0}, {0, 0, 0}, nullptr, 0, held, pressed, light, keep, 0};
}
static void step(uint8_t held = 0, uint8_t pressed = 0) {
  BadgeFrame f = frame(held, pressed, &best);
  cross_app_frame(&a, f, grb);
}
static void run(int n) {
  for (int i = 0; i < n; i++) step();
}
static void tap() { step(BADGE_MIDDLE), step(); }
static void side(uint8_t button) { step(button, button), step(); }
static int peak() {
  int most = 0;
  for (auto &lane : grb)
    for (uint8_t v : lane) most = v > most ? v : most;
  return most;
}
// Moves a row's things so that nothing covers x, with room to spare for a few frames.
static void park(int row, float x) {
  for (a.phase[row] = 0; cross_touch(a, row, x, 5); a.phase[row] += 0.25f) assert(a.phase[row] < CROSS_LANES[row].period);
}
// Moves a row's things so that one is under x, with room to spare.
static void ride(int row, float x) {
  for (a.phase[row] = 0; !(cross_touch(a, row, x - 3, 0) && cross_touch(a, row, x, 0) && cross_touch(a, row, x + 3, 0)); a.phase[row] += 0.25f)
    assert(a.phase[row] < CROSS_LANES[row].period);
}
// The blob straight onto `row`, clear of everything, with the clock full.
static void put(int row, float x) {
  a.row = a.far = row, a.x = x, a.hop = 0, a.left = CROSS_TIME;
}

// Whether the blob is still there after an action (0 wait, 1 forward, 2 left, 3 right) and `frames` more frames.
static bool safe(int action, int frames) {
  CrossApp b = a;
  uint16_t keep = 65535;
  BadgeFrame f = frame(0, action == 2 ? BADGE_TOP : action == 3 ? BADGE_BOTTOM : 0, &keep);
  cross_step(b, f, action == 1);
  f.pressed = 0;
  for (int i = 0; i < frames && b.end <= 0; i++) cross_step(b, f, false);
  return b.end <= 0;
}

int main() {
  // Every row's things fit their period without overlapping, and none shows twice on the picture.
  for (const CrossLane &l : CROSS_LANES) {
    if (!l.n) continue;
    assert(l.period >= LED_W + l.len && l.at[l.n - 1] + l.len <= l.period && l.speed != 0);
    for (int i = 1; i < l.n; i++) assert(l.at[i] >= l.at[i - 1] + l.len);
  }
  // The pods sit a whole number of hops from the start.
  for (int i = 0; i < CROSS_PODS; i++) assert(fmodf(fabsf(10 * i + 5 - CROSS_START), CROSS_HOP) == 0);

  // The start screen shows; a middle press starts at once, without a hop.
  a = {}, cross_app_start(&a, 1);
  step();
  assert(a.mode == CROSS_TITLE && peak() > 0);
  step(BADGE_MIDDLE);
  assert(a.mode == CROSS_PLAY && a.row == 0 && a.x == CROSS_START && a.lives == CROSS_LIVES && a.level == 1 && a.score == 0);
  step();

  // The middle button hops forward the moment it goes down, once however long it is held; 10 points for a new row.
  park(1, CROSS_START);
  step(BADGE_MIDDLE);
  assert(a.row == 1 && a.score == 10 && a.hop > 0);
  for (int i = 0; i < 10; i++) step(BADGE_MIDDLE);
  assert(a.row == 1 && a.end <= 0);
  step();
  // Top hops left, bottom right, a hop's width; never off the picture, and never the wrong way.
  park(1, CROSS_START - CROSS_HOP), park(1, CROSS_START);
  side(BADGE_TOP);
  assert(a.x == CROSS_START - CROSS_HOP && a.row == 1);
  side(BADGE_BOTTOM);
  assert(a.x == CROSS_START);
  put(0, 1);
  side(BADGE_TOP);
  assert(a.x == 1);
  put(0, LED_W - 3);
  side(BADGE_BOTTOM);
  assert(a.x == LED_W - 2);

  // Traffic runs the blob over: a life goes, and after a moment the next blob sets off from the start.
  put(1, CROSS_START);
  for (a.phase[1] = 0; !cross_touch(a, 1, CROSS_START, 0); a.phase[1] += 0.25f) {}
  step();
  assert(a.end > 0 && a.cause == CROSS_SPLAT && a.lives == CROSS_LIVES - 1);
  side(BADGE_TOP), tap();  // no hops while it is lost
  assert(a.row == 1);
  run((int)(CROSS_END_S * 60) + 2);
  assert(a.end <= 0 && a.row == 0 && a.x == CROSS_START && a.left > CROSS_TIME - 0.1f && a.mode == CROSS_PLAY);
  // Rows count again on the next trip, but not twice on one.
  int score = a.score;
  put(4, CROSS_START), a.far = 0, park(4, CROSS_START);
  tap();
  assert(a.row == 5 && a.score == score + 10);
  put(4, CROSS_START), a.far = 5, park(4, CROSS_START);
  tap();
  assert(a.row == 5 && a.score == score + 10);

  // Hopping into bare goo loses a blob; onto a crate it rides with it.
  a.lives = 3, put(5, CROSS_START), score = a.score;
  for (a.phase[6] = 0; cross_touch(a, 6, CROSS_START, CROSS_GRIP + 1); a.phase[6] += 0.25f) {}
  tap();
  assert(a.end > 0 && a.cause == CROSS_SINK && a.lives == 2);
  run((int)(CROSS_END_S * 60) + 2);
  put(5, CROSS_START), ride(6, CROSS_START);
  tap();
  run(30);
  assert(a.end <= 0 && a.row == 6 && fabsf(a.x - (CROSS_START + CROSS_LANES[6].speed * 32 / 60)) < 0.01f);
  // Carried off the picture, it is lost.
  a.x = 0.5f, ride(6, 2);
  run(20);
  assert(a.end > 0 && a.cause == CROSS_SINK);
  run((int)(CROSS_END_S * 60) + 2);

  // The clock running out loses a blob too.
  a.lives = 3, put(0, CROSS_START), a.left = 0.1f;
  run(10);
  assert(a.end > 0 && a.lives == 2);
  run((int)(CROSS_END_S * 60) + 2);

  // Into a pod: 50 points and 10 for each whole second left; the next blob sets off.
  a.lives = 3, put(9, 15.5f), ride(9, 15.5f), a.left = 12.5f, score = a.score;
  tap();
  assert(a.pods == 2 && a.score == score + 10 + 50 + 120 && a.row == 0 && a.left > CROSS_TIME - 0.1f && a.end <= 0);
  // A full pod, or the wall between pods, loses the blob.
  put(9, 15), ride(9, 15);
  tap();
  assert(a.end > 0 && a.cause == CROSS_SPLAT && a.pods == 2);
  run((int)(CROSS_END_S * 60) + 2);
  put(9, 20), ride(9, 20);
  tap();
  assert(a.end > 0 && a.pods == 2);
  run((int)(CROSS_END_S * 60) + 2);
  // All four pods full: the next level, faster, with empty pods.
  a.lives = 3;
  for (int i = 0; i < CROSS_PODS; i++) {
    if (i == 1) continue;
    put(9, 10 * i + 5.f), ride(9, 10 * i + 5.f);
    tap();
  }
  assert(a.level == 2 && a.pods == 0 && a.banner > 0 && cross_pace(2) > cross_pace(1));
  float was = a.phase[1];
  step();
  assert(fabsf(fmodf(a.phase[1] - was + 48, 48) - (48 + CROSS_LANES[1].speed * cross_pace(2) / 60)) < 0.01f);

  // The last blob lost: the game is over and a new best is kept.
  a.lives = 1, put(0, CROSS_START), a.left = 0.01f;
  run((int)(CROSS_END_S * 60) + 3);
  assert(a.mode == CROSS_OVER && a.lives == 0 && best == a.score && a.record && best > 0);
  // Presses right after don't count; then any button starts the next game.
  tap();
  assert(a.mode == CROSS_OVER);
  run(60);
  side(BADGE_BOTTOM);
  assert(a.mode == CROSS_PLAY && a.score == 0 && a.lives == CROSS_LIVES && a.level == 1);
  // A worse game leaves the best alone.
  uint16_t kept = best;
  a.lives = 1, a.left = 0.01f;
  run((int)(CROSS_END_S * 60) + 3);
  assert(a.mode == CROSS_OVER && best == kept && !a.record);

  // A careful player, one move at a time, looking half a second ahead, gets blobs home on every game.
  int homes = 0, levels = 0;
  for (uint32_t seed = 1; seed <= 20; seed++) {
    a = {}, cross_app_start(&a, seed), step(), tap();
    for (int i = 0; i < 60 * 900 && a.mode == CROSS_PLAY; i++) {
      int act = 0;
      if (a.end <= 0 && a.hop == 0) act = safe(1, 30) ? 1 : safe(0, 30) ? 0 : safe(2, 30) ? 2 : safe(3, 30) ? 3 : 0;
      uint8_t pods = a.pods, level = a.level;
      step(act == 1 ? BADGE_MIDDLE : 0, act == 2 ? BADGE_TOP : act == 3 ? BADGE_BOTTOM : 0);
      homes += a.level > level || a.pods != pods;
      levels += a.level > level;
    }
  }
  printf("careful player: %d pods filled and %d levels cleared in 20 games\n", homes, levels);
  assert(homes >= 80 && levels >= 8);

  // Never above LED_MAX_LEVEL at the brightest LIGHT, still there at the dimmest.
  light = 2;
  a = {}, cross_app_start(&a, 3);
  for (int i = 0; i < 3000; i++) {
    step(i % 13 == 0 ? BADGE_MIDDLE : 0, i % 29 == 0 ? BADGE_TOP : i % 31 == 0 ? BADGE_BOTTOM : 0);
    assert(peak() <= LED_MAX_LEVEL);
  }
  light = 0.25f;
  step();
  assert(peak() > 0);
  puts("app_cross.h ok");
}
