// g++ -std=c++17 -O2 -Isrc -o /tmp/test_react test/test_react.cpp && /tmp/test_react
// Host check of src/app_react.h: rounds, false starts, ties, the match to three, the
// one-player best time, and never above LED_MAX_LEVEL.
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include "badge_app.h"
#include "app_react.h"

static ReactApp a;
static BadgeGrb grb;
static uint16_t best;
static float acc_z;

static void step(uint8_t pressed = 0) {
  BadgeFrame f = {1 / 60.0f, {0, 1, acc_z}, {0, 0, 0}, nullptr, 0, pressed, pressed, 1, &best, 0};
  react_app_frame(&a, f, grb);
  for (int lane = 0; lane < LANES; lane++)
    for (int i = 0; i < LANE_LEDS * 3; i++) assert(grb[lane][i] <= LED_MAX_LEVEL);
}
static void steps(int n) {
  for (int i = 0; i < n; i++) step();
}
// The summed levels of one colour (0 red, 1 green, 2 blue) over rows y0 .. y1-1.
static int light(int y0, int y1, int c) {
  int sum = 0;
  for (int y = y0; y < y1; y++)
    for (int x = 0; x < LED_W; x++) sum += led_pixel(grb, x, y)[c == 0 ? 1 : c == 1 ? 0 : 2];
  return sum;
}
static void until_go() {
  for (int i = 0; a.phase == REACT_WAIT; i++) assert(i < 6 * 60), step();
  assert(a.phase == REACT_GO);
}

int main() {
  react_app_start(&a, 12345);
  assert(a.phase == REACT_START && !a.solo);
  // The middle button switches between one and two players on the start screen.
  step(BADGE_MIDDLE);
  assert(a.solo && a.phase == REACT_START);
  step(BADGE_MIDDLE);
  assert(!a.solo);

  // Two players. A press starts a round: a dim wait of 1.5 to 5 seconds.
  step(BADGE_TOP);
  assert(a.phase == REACT_WAIT && a.wait >= 1.5f && a.wait <= 5);
  steps(10);
  assert(light(0, 64, 0) > 0 && light(0, 64, 1) < light(0, 64, 0));  // dim red
  // The bottom player presses too soon: the round goes to the top one.
  step(BADGE_BOTTOM);
  assert(a.phase == REACT_SHOW && a.early[1] && !a.early[0] && a.winner == 0 && a.wins[0] == 1 && a.wins[1] == 0);
  steps(10);
  assert(light(32, 64, 0) > 0);  // EARLY in red, below
  // The result stays a while, then the next round begins by itself.
  steps(3 * 60);
  assert(a.phase == REACT_WAIT);
  until_go();
  step();
  assert(light(0, 32, 1) > 2000 && light(32, 64, 2) > 2000);  // both halves lit, each in its player's colour
  // The bottom player, 15 frames after the light: 250 ms; the top one later still gets a time.
  steps(13);
  step(BADGE_BOTTOM);
  assert(a.phase == REACT_SHOW && a.winner == 1 && a.wins[1] == 1 && a.ms[1] >= 240 && a.ms[1] <= 260);
  steps(5);
  step(BADGE_TOP);
  assert(a.ms[0] > a.ms[1] && a.wins[0] == 1);
  steps(3 * 60);
  // Both in the same frame: a tie, nobody scores.
  until_go();
  steps(10);
  step(BADGE_TOP | BADGE_BOTTOM);
  assert(a.winner == -1 && a.ms[0] == a.ms[1] && a.wins[0] == 1 && a.wins[1] == 1);
  steps(3 * 60);
  // Nobody presses after the light: they have gone, back to the start screen.
  until_go();
  steps(4 * 60);
  assert(a.phase == REACT_START);

  // A match to three: the top player wins it.
  step(BADGE_TOP);
  assert(a.wins[0] == 0 && a.wins[1] == 0);
  for (int round = 0; round < 3; round++) {
    until_go();
    steps(12);
    step(BADGE_TOP);
    assert(a.winner == 0 && a.wins[0] == round + 1);
    steps(3 * 60);
  }
  assert(a.phase == REACT_OVER);
  assert(light(0, 32, 1) > light(32, 64, 1));  // the winner's half shines
  // Presses right at the end don't start the next match; later ones do, from nil.
  step(BADGE_BOTTOM);
  assert(a.phase == REACT_OVER);
  steps(60);
  step(BADGE_BOTTOM);
  assert(a.phase == REACT_WAIT && a.wins[0] == 0 && a.wins[1] == 0);
  // The middle button goes back to the start screen from anywhere.
  step(BADGE_MIDDLE);
  assert(a.phase == REACT_START && !a.solo);

  // Lying on a table, the top half turns round for the player across it.
  assert(!a.flat);
  acc_z = 1;
  step();
  assert(a.flat);
  acc_z = 0.7f;  // a little lifted: still flat
  step();
  assert(a.flat);
  acc_z = 0;
  step();
  assert(!a.flat);

  // One player: either button plays, the time shows, the best (lowest) is kept; 0 means none yet.
  step(BADGE_MIDDLE);
  assert(a.solo && best == 0);
  step(BADGE_BOTTOM);
  until_go();
  steps(17);
  step(BADGE_BOTTOM);
  assert(a.phase == REACT_SHOW && a.winner == 0 && a.ms[0] >= 290 && a.ms[0] <= 310 && best == a.ms[0] && a.record);
  uint16_t first = best;
  steps(3 * 60);
  until_go();
  steps(29);
  step(BADGE_TOP);
  assert(a.ms[0] > first && best == first && !a.record);  // slower: the best stays
  steps(3 * 60);
  until_go();
  steps(11);
  step(BADGE_TOP);
  assert(a.ms[0] < first && best == a.ms[0] && a.record);  // faster: a new best
  uint16_t fast = best;
  steps(3 * 60);
  assert(a.phase == REACT_WAIT);
  step(BADGE_TOP);  // too soon: no time, the best stays
  assert(a.phase == REACT_SHOW && a.early[0] && a.ms[0] == 0 && best == fast);

  // Random waits over many rounds: all within 1.5 to 5 s, and not all alike.
  float lo = 9, hi = 0;
  for (int i = 0; i < 200; i++) {
    react_round(a);
    lo = a.wait < lo ? a.wait : lo, hi = a.wait > hi ? a.wait : hi;
  }
  assert(lo >= 1.5f && hi <= 5 && hi - lo > 3);

  // Mashing every button for a while never breaks it.
  for (int i = 0; i < 5000; i++) step((uint8_t)(rand() % 8));
  puts("app_react.h ok");
}
