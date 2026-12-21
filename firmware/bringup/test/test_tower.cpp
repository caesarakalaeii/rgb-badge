// g++ -std=c++17 -O2 -Isrc -o /tmp/test_tower test/test_tower.cpp && /tmp/test_tower
// TOWER (src/app_tower.h) on the host: moving and dropping the block,
// landing, the tower's lean under tilt and wind, the collapse, the score
// and the best score.
#include <assert.h>
#include <stdio.h>
#include "badge_app.h"
#include "app_tower.h"

static BadgeGrb grb;
static uint16_t best;
static Tower t;
static float light = 1;

static int peak() {
  int top = 0;
  for (auto &lane : grb)
    for (uint8_t v : lane) top = v > top ? v : top;
  return top;
}
// Where the spirit level's bubble is on the bottom row: the brightest LED there.
static int bubble() {
  int at = -1, top = 0;
  for (int x = 0; x < LED_W; x++) {
    const uint8_t *l = led_pixel(grb, x, LED_H - 1);
    if (l[0] + l[1] + l[2] > top) top = l[0] + l[1] + l[2], at = x;
  }
  return at;
}
static void step(uint8_t held, uint8_t pressed, float ax = 0) {
  BadgeFrame f = {1 / 60.0f, {ax, 1, 0}, {0, 0, 0}, nullptr, 0, held, pressed, light, &best, 0};
  tower_app_frame(&t, f, grb);
  assert(peak() <= LED_MAX_LEVEL);
}
static void run(uint8_t held, int frames, float ax = 0) {
  for (int i = 0; i < frames; i++) step(held, 0, ax);
}
static void drop() {  // the middle button: it drops as it goes down, not on its release
  step(BADGE_MIDDLE, 0);
  assert(t.falling);
  run(BADGE_MIDDLE, 5);
  step(0, BADGE_MIDDLE);
  run(0, 90);
  assert(!t.falling);
}
static void calm() { t.gust = t.wind = 0, t.next_gust = 1e9f; }  // no wind unless a test asks for it

int main() {
  tower_app_start(&t, 1);
  calm();
  assert(t.mode == TOWER_PLAY && t.n == 0 && t.hang == TOWER_MID);

  // Top moves the block left, bottom right, as far as the edges.
  run(BADGE_TOP, 20);
  assert(t.hang < TOWER_MID - 3);
  run(BADGE_TOP, 200);
  assert(t.hang == TOWER_BW / 2);
  run(BADGE_BOTTOM, 300);
  assert(t.hang == LED_W - TOWER_BW / 2);

  // A block dropped over the tower lands on it and scores.
  t.hang = TOWER_MID;
  drop();
  assert(t.n == 1 && t.mode == TOWER_PLAY && fabsf(t.off[0]) < 0.01f);
  for (int i = 0; i < 5; i++) drop();
  assert(t.n == 6 && tower_failing(t) < 0);

  // Upright and calm it stands; a slight tilt leans it, the way the badge leans.
  // The spirit level on the bottom row shows how far the load hangs out: its bubble moves the same way.
  run(0, 1200);
  assert(t.mode == TOWER_PLAY && fabsf(tower_x(t, t.n - 1) - TOWER_MID) < 0.2f);
  assert(abs(bubble() - LED_W / 2) <= 1);
  run(0, 120, 0.1f);
  assert(t.mode == TOWER_PLAY && tower_x(t, t.n - 1) > TOWER_MID + 0.5f);
  assert(bubble() > LED_W / 2 + 2);
  run(0, 300);
  assert(fabsf(tower_x(t, t.n - 1) - TOWER_MID) < 0.3f);

  // A gust is shown with streaks before it blows, then pushes the tower its way.
  t.next_gust = 0, t.gust_dir = 1;
  step(0, 0);
  t.gust_dir = 1;
  run(0, 30);
  assert(t.streaks > 0 && t.wind == 0);
  run(0, 120);
  assert(t.wind > 0 && tower_x(t, t.n - 1) > TOWER_MID + 0.5f);
  calm();
  run(0, 600);

  // A block hanging over the edge tips off: the round ends and the score is the tower without it.
  t.hang = tower_x(t, t.n - 1) + TOWER_BW * 0.7f;
  step(BADGE_MIDDLE, 0);
  run(0, 120);
  assert(t.mode == TOWER_FALL && t.score == 6);
  run(0, 240);
  assert(t.mode == TOWER_OVER && best == 6);
  step(BADGE_TOP, BADGE_TOP);  // a press starts the next round
  assert(t.mode == TOWER_PLAY && t.n == 0);
  calm();

  // Leaning the badge hard brings a tall tower down; a lower score keeps the best.
  for (int i = 0; i < 4; i++) drop();
  assert(t.n == 4);
  run(0, 600, 0.7f);
  assert(t.mode != TOWER_PLAY && t.score == 4);
  run(0, 600);
  assert(t.mode == TOWER_OVER && best == 6);

  // The collapse: the blocks above the failing level fall, and the camera comes down to see them land.
  step(0, BADGE_MIDDLE);
  calm();
  for (int i = 0; i < 12; i++) drop();
  assert(t.n == 12 && t.cam > 10);
  t.off[4] = TOWER_BW * 0.4f, t.off[5] = TOWER_BW * 0.4f;  // too much hangs out above level 4
  run(0, 2);
  assert(t.mode == TOWER_FALL && t.n <= 5 && t.bodies >= 7);
  light = 2;
  run(0, 300);
  assert(t.cam < 1);
  for (int i = 0; i < t.bodies; i++) {  // at rest, down low, and none on another with its middle out past the edge
    const TowerBody &b = t.body[i];
    assert(b.rest && b.y < TOWER_BH * 4);
    for (int j = 0; j < t.bodies; j++) {
      const TowerBody &o = t.body[j];
      float bw = b.a ? TOWER_BH : TOWER_BW, ow = o.a ? TOWER_BH : TOWER_BW, oh = o.a ? TOWER_BW : TOWER_BH, bh = b.a ? TOWER_BW : TOWER_BH;
      bool on = fabsf(b.y - bh / 2 - (o.y + oh / 2)) < 0.01f && fabsf(b.x - o.x) < (bw + ow) / 2 - 1;
      assert(!on || fabsf(b.x - o.x) < ow / 2);
    }
  }

  puts("app_tower.h ok");
}
