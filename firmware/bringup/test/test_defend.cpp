// g++ -std=c++17 -O2 -Isrc -o /tmp/test_defend test/test_defend.cpp && /tmp/test_defend
// The fixed shooter's rules on the host: the march, moving and tilting, one shot at a time, hits on bots,
// shields, the raid and the sign, waves, the bots landing, game over and the best score; and a simple
// player who stands under the nearest bot, fires and steps aside from shots clears waves.
#include <assert.h>
#include <stdio.h>
#include "badge_app.h"
#include "app_defend.h"

static DefendApp a;
static BadgeGrb grb;
static uint16_t best;
static float light = 1;

// One frame at 60 a second, held upright unless acc says otherwise.
static void step(uint8_t held = 0, uint8_t pressed = 0, float ax = 0, float az = 0) {
  BadgeFrame f = {1 / 60.0f, {ax, sqrtf(fmaxf(0, 1 - ax * ax - az * az)), az}, {0, 0, 0}, nullptr, 0, held, pressed, light, &best, 0};
  defend_app_frame(&a, f, grb);
  assert(a.mode != DEFEND_PLAY || (a.x >= DEFEND_GUN_W / 2.f && a.x <= LED_W - DEFEND_GUN_W / 2.f));
}
static void run(int n, uint8_t held = 0, float ax = 0, float az = 0) {
  for (int i = 0; i < n; i++) step(held, 0, ax, az);
}
static void tap() { step(BADGE_MIDDLE), step(); }
static int peak() {
  int most = 0;
  for (auto &lane : grb)
    for (uint8_t v : lane) most = v > most ? v : most;
  return most;
}
static int bits(const uint8_t s[4]) { return __builtin_popcount(s[0] | s[1] << 8 | s[2] << 16 | s[3] << 24); }
// Nothing shoots back or flies over, and the bots hold still, so a test sees only what it sets up.
static void calm() {
  a.fire = a.march = a.raid_t = 1e9f, a.raid_dir = 0;
  for (DefendShot &d : a.drop) d.live = false;
}
// The gun's shot leaves from the column of x.
static void aim(float x) { a.x = x, a.vx = 0; }

int main() {
  // The bots' formation fits the picture with room to march; the shields fit beside each other.
  assert(DEFEND_LEFT + DEFEND_DX * (DEFEND_COLS - 1) + 5 < LED_W && DEFEND_TOP + DEFEND_DY * DEFEND_ROWS < DEFEND_SHIELD_Y);
  for (int s = 1; s < DEFEND_SHIELDS; s++) assert(DEFEND_SHIELD_X[s] >= DEFEND_SHIELD_X[s - 1] + 8);
  assert(DEFEND_SHIELD_X[DEFEND_SHIELDS - 1] + 8 <= LED_W);

  // The start screen: top switches tilt; the middle button starts at once, without firing.
  a = {}, defend_app_start(&a, 1);
  step();
  assert(a.mode == DEFEND_TITLE && !a.tilt && peak() > 0);
  step(BADGE_TOP, BADGE_TOP), step();
  assert(a.tilt);
  step(BADGE_TOP, BADGE_TOP), step();
  assert(!a.tilt);
  step(BADGE_MIDDLE);
  assert(a.mode == DEFEND_PLAY && !a.shot.live && a.lives == DEFEND_LIVES && a.wave == 1 && a.score == 0);
  assert(a.alive == (1u << DEFEND_BOTS) - 1 && a.bx == DEFEND_LEFT && a.by == DEFEND_TOP && a.banner > 0);
  step();

  // The bots step across, their frame flipping at each step; the fewer there are, the faster.
  int bx = a.bx;
  uint8_t look = a.look;
  a.march = 0.001f, a.fire = 1e9f;
  step();
  assert(a.bx == bx + 1 && a.look != look);
  uint32_t all = a.alive;
  a.alive = 1;
  float lone = defend_march_s(a);
  a.alive = all;
  assert(defend_march_s(a) > 5 * lone);
  // At the right edge they come down and turn; at the left edge too. An edge is the last column with bots.
  a.bx = LED_W - 5 - DEFEND_DX * (DEFEND_COLS - 1), a.dir = 1, a.march = 0.001f;
  int by = a.by;
  step();
  assert(a.by == by + DEFEND_DROP && a.dir == -1 && a.bx == LED_W - 5 - DEFEND_DX * (DEFEND_COLS - 1));
  a.march = 0.001f;
  step();
  assert(a.bx == LED_W - 6 - DEFEND_DX * (DEFEND_COLS - 1) && a.by == by + DEFEND_DROP);
  for (int r = 0; r < DEFEND_ROWS; r++) a.alive &= ~(1u << (r * DEFEND_COLS));  // the left column gone
  a.bx = -DEFEND_DX, a.dir = -1, a.march = 0.001f;
  step();
  assert(a.dir == 1 && a.by == by + 2 * DEFEND_DROP && a.bx == -DEFEND_DX);
  a.alive = all, a.bx = DEFEND_LEFT, a.by = DEFEND_TOP, a.dir = 1;
  calm();

  // Bottom moves right, top left, up to the edges; the badge's roll does nothing until tilt is chosen.
  run(30, BADGE_BOTTOM);
  assert(a.vx > DEFEND_RUN * 0.9f);
  run(60, BADGE_BOTTOM);
  assert(a.x == LED_W - DEFEND_GUN_W / 2.f);
  run(30, BADGE_TOP);
  assert(a.vx < -DEFEND_RUN * 0.9f);
  run(30);
  assert(fabsf(a.vx) < 1);
  float x = a.x;
  run(30, 0, 0.4f);
  assert(fabsf(a.x - x) < 0.1f);
  a.tilt = true;
  run(30, 0, 0.4f);
  assert(a.vx > DEFEND_RUN * 0.9f);
  run(40, 0, 0.3f, 0.95f);  // lying flat
  assert(fabsf(a.vx) < 1);
  a.tilt = false;

  // The middle button fires the moment it goes down, one shot in flight at a time.
  for (auto &s : a.shield) memset(s, 0, 4);
  int col = DEFEND_LEFT + 2;  // the left column of bots, its middle
  aim(col + 0.5f);
  step(BADGE_MIDDLE);
  assert(a.shot.live && a.shot.x == col && a.shot.y < DEFEND_GUN_Y);
  float y = a.shot.y;
  run(3, BADGE_MIDDLE);
  step(), step(BADGE_MIDDLE);
  assert(a.shot.live && a.shot.y < y);
  // It takes the lowest bot in its column: 10 points for the bottom row, 20 for the one above.
  while (a.shot.live) step();
  int bottom = (DEFEND_ROWS - 1) * DEFEND_COLS;
  assert(!(a.alive >> bottom & 1) && a.score == DEFEND_POINTS[DEFEND_ROWS - 1] && __builtin_popcount(a.alive) == DEFEND_BOTS - 1);
  tap();
  while (a.shot.live) step();
  assert(!(a.alive >> (bottom - DEFEND_COLS) & 1) && a.score == DEFEND_POINTS[DEFEND_ROWS - 1] + DEFEND_POINTS[DEFEND_ROWS - 2]);
  // Between the columns it flies on to the top and is gone.
  aim(DEFEND_LEFT + 6.5f);
  int score = a.score;
  tap();
  while (a.shot.live) step();
  assert(a.score == score && __builtin_popcount(a.alive) == DEFEND_BOTS - 2);

  // A shield takes the shot: it loses LEDs, nothing else does.
  for (auto &s : a.shield) memcpy(s, DEFEND_SHIELD, 4);
  aim(DEFEND_SHIELD_X[1] + 4.5f);
  tap();
  while (a.shot.live) step();
  assert(bits(a.shield[1]) < bits(DEFEND_SHIELD) && a.score == score && bits(a.shield[0]) == bits(DEFEND_SHIELD));
  // A bot's shot bites from the top.
  int left = bits(a.shield[1]);
  a.drop[0] = {(float)DEFEND_SHIELD_X[1] + 2, DEFEND_SHIELD_Y - 5.f, true};
  run(30);
  assert(!a.drop[0].live && bits(a.shield[1]) < left && !(a.shield[1][0] & 0x80 >> 2));

  // The raid: a shot through it scores 50 to 200.
  aim(13.5f);
  for (auto &s : a.shield) memset(s, 0, 4);
  a.alive &= ~(0x1Fu << 5 | 0x1Fu << 10 | 0x1Fu << 15 | 0x1Fu);  // no bots in the way
  a.alive |= 1u << 4;
  score = a.score;
  tap();
  while (a.shot.y > DEFEND_RAID_Y + 5) step();
  a.raid_dir = 1, a.raid_x = 10;
  while (a.shot.live) step();
  assert(!a.raid_dir && a.score > score && a.score - score <= 200 && (a.score - score) % 50 == 0);
  // It comes by itself after a while, and flies off the far side.
  a.raid_t = 0.01f;
  step();
  assert(a.raid_dir);
  run(60 * 4);
  assert(!a.raid_dir && a.raid_t > 5);
  calm();

  // A bot's shot hits the sign: a life goes and everything waits while it breaks up; then a new sign in the middle.
  aim(30.5f);
  a.drop[0] = {30, DEFEND_GUN_Y - 3.f, true};
  run(10);
  assert(a.lives == DEFEND_LIVES - 1 && a.hit > 0 && !a.drop[0].live);
  bx = a.bx, a.march = 0.001f;
  run(10, BADGE_BOTTOM);
  tap();
  assert(a.bx == bx && a.x == 30.5f && !a.shot.live);
  run((int)(DEFEND_HIT_S * 60));
  assert(a.hit <= 0 && a.x == LED_W / 2 + 0.5f && a.mode == DEFEND_PLAY);

  // The last bot gone: the next wave, a step lower and faster, with new shields.
  calm();
  a.alive = 1u << 4, a.bx = DEFEND_LEFT, a.by = DEFEND_TOP;
  for (auto &s : a.shield) memset(s, 0, 4);
  aim(DEFEND_LEFT + DEFEND_DX * 4 + 2.5f);
  tap();
  while (a.shot.live) step();
  assert(a.wave == 2 && a.alive == (1u << DEFEND_BOTS) - 1 && a.by == DEFEND_TOP + DEFEND_DROP && bits(a.shield[2]) == bits(DEFEND_SHIELD));
  float wave2 = defend_march_s(a);
  a.wave = 1;
  assert(wave2 < defend_march_s(a));
  a.wave = 2;

  // Bots marching over a shield eat it.
  calm();
  a.by = DEFEND_SHIELD_Y - DEFEND_DY * (DEFEND_ROWS - 1) - 2, a.bx = DEFEND_LEFT, a.march = 0.001f;
  step();
  assert(bits(a.shield[0]) < bits(DEFEND_SHIELD));

  // The bots reach the sign: the game is over whatever lives are left, and a new best is kept.
  a.by = DEFEND_GUN_Y - DEFEND_DY * (DEFEND_ROWS - 1) - 3, a.march = 1e9f;
  step();
  assert(a.lives == 0 && a.hit > 0);
  run((int)(DEFEND_HIT_S * 60) + 1);
  assert(a.mode == DEFEND_OVER && best == a.score && a.record && best > 0);
  // Presses right after don't count; then top switches tilt and the middle button starts.
  tap();
  assert(a.mode == DEFEND_OVER);
  run(60);
  step(BADGE_TOP, BADGE_TOP), step();
  assert(a.tilt && a.mode == DEFEND_OVER);
  tap();
  assert(a.mode == DEFEND_PLAY && a.score == 0 && a.lives == DEFEND_LIVES && a.wave == 1);
  // A worse game leaves the best alone.
  uint16_t kept = best;
  a.by = DEFEND_GUN_Y, a.march = 1e9f;
  run((int)(DEFEND_HIT_S * 60) + 2);
  assert(a.mode == DEFEND_OVER && best == kept && !a.record);

  // A simple player: under the nearest column with bots, firing whenever it can, stepping aside from shots. It clears waves.
  int waves = 0;
  for (uint32_t seed = 1; seed <= 20; seed++) {
    a = {}, defend_app_start(&a, seed), step(), tap();
    for (int i = 0; i < 60 * 600 && a.mode == DEFEND_PLAY; i++) {
      float target = a.x, near = 1e9f;
      for (int b = 0; b < DEFEND_BOTS; b++)
        if (a.alive >> b & 1) {
          float bxm = a.bx + DEFEND_DX * (b % DEFEND_COLS) + 2.5f;
          if (fabsf(bxm - a.x) < near) near = fabsf(bxm - a.x), target = bxm;
        }
      for (const DefendShot &d : a.drop)  // a shot coming down on it: ten LEDs away from it, unless an edge is in the way
        if (d.live && d.y > DEFEND_GUN_Y - 14 && fabsf(d.x + 0.5f - a.x) < 6) {
          bool right = d.x + 0.5f < a.x ? a.x < 30 : a.x <= 10;
          target = a.x + (right ? 10 : -10);
        }
      uint8_t held = target > a.x + 0.6f ? BADGE_BOTTOM : target < a.x - 0.6f ? BADGE_TOP : 0;
      uint8_t wave = a.wave;
      step(held | (i % 2 ? BADGE_MIDDLE : 0));
      waves += a.wave > wave;
    }
  }
  printf("simple player: %d waves cleared in 20 games\n", waves);
  assert(waves >= 15);

  // Never above LED_MAX_LEVEL at the brightest LIGHT, still there at the dimmest.
  light = 2;
  a = {}, defend_app_start(&a, 3);
  for (int i = 0; i < 4000; i++) {
    step((i % 90 < 40 ? BADGE_TOP : i % 90 > 60 ? BADGE_BOTTOM : 0) | (i % 3 ? BADGE_MIDDLE : 0), i % 500 == 0 ? BADGE_BOTTOM : 0);
    assert(peak() <= LED_MAX_LEVEL);
  }
  light = 0.25f;
  step();
  assert(peak() > 0);
  puts("app_defend.h ok");
}
