// g++ -std=c++17 -O2 -Isrc -o /tmp/test_dash test/test_dash.cpp && /tmp/test_dash
// The runner's rules on the host: jumping on the button, landing and
// crashing, pads and portals, restarts and attempts, the best, and that
// every level and the endless run can be played through.
#include <assert.h>
#include <stdio.h>
#include <algorithm>
#include <set>
#include <tuple>
#include <vector>
#include "badge_app.h"
#include "app_dash.h"

static DashApp a;
static BadgeGrb grb;
static uint16_t best;
static float light = 1;
constexpr float DT = 1 / 60.0f;

static void step(uint8_t held = 0, uint8_t pressed = 0) {
  BadgeFrame f = {DT, {-1, 0, 0}, {0, 0, 0}, nullptr, 0, held, pressed, light, &best, 0, nullptr};
  dash_app_frame(&a, f, grb);
}
static int peak() {
  int most = 0;
  for (auto &lane : grb)
    for (uint8_t v : lane) most = v > most ? v : most;
  return most;
}

// An endless run whose first columns are `course` (then flat floor up to column 60).
static void course(const char *s) {
  a = {}, dash_app_start(&a, 1);
  a.mode = DASH_ENDLESS, dash_begin(a);
  for (int c = 0; c < DASH_RING; c++) a.ring[c] = c < (int)strlen(s) ? s[c] : ' ';
  a.made = 60;
}
static void run(DashApp &s, int frames, bool held = false) {
  for (int i = 0; i < frames && !s.dead; i++) dash_step(s, DT, held);
}

// Whether some timing of jumps takes the cube from s to column `to`, with
// the physics alone; plan gets the button for every frame. It runs without
// jumping, and after a crash tries a jump at each landing before it, latest
// first.
static std::set<std::tuple<int, int, int, int>> seen;
static float furthest;  // where the cube got to, for a level that cannot be played through
static bool solve(DashApp s, float to, std::vector<char> &plan) {
  std::vector<std::pair<DashApp, size_t>> ground;
  size_t base = plan.size();
  while (!s.dead && s.x < to) {
    if (s.grounded) {
      if (!seen.insert({(int)plan.size(), (int)lroundf(s.y * 1000), (int)lroundf(s.vy * 100), s.grav}).second) break;
      ground.push_back({s, plan.size()});
    }
    dash_step(s, DT, false), plan.push_back(0);
    furthest = fmaxf(furthest, s.x);
  }
  if (!s.dead && s.x >= to) return true;
  for (int i = (int)ground.size() - 1; i >= 0 && i >= (int)ground.size() - 40; i--) {
    DashApp b = ground[i].first;
    plan.resize(ground[i].second);
    dash_step(b, DT, true), plan.push_back(1);
    if (!b.dead && solve(b, to, plan)) return true;
  }
  plan.resize(base);
  return false;
}
static bool solvable(const DashApp &s, float to, std::vector<char> &plan) {
  seen.clear(), plan.clear(), furthest = 0;
  if (solve(s, to, plan)) return true;
  fprintf(stderr, "stuck at column %.1f\n", furthest);
  return false;
}

int main() {
  // Every level is written in known columns, starts with a run-up and ends on the floor.
  for (const char *const *c = DASH_COLUMNS; c < DASH_COLUMNS + sizeof DASH_COLUMNS / sizeof *DASH_COLUMNS; c++) assert(strlen(*c) == 1 + DASH_ROWS);
  for (int m = 0; m < DASH_LEVELS; m++) {
    const char *l = DASH_LEVEL[m].course;
    for (const char *p = l; *p; p++) assert(dash_rows(*p));
    for (int c = 0; c < 8; c++) assert(l[c] == ' ');
    assert(l[strlen(l) - 1] == ' ');
  }
  for (const char *const *p = DASH_PIECES; p < DASH_PIECES + sizeof DASH_PIECES / sizeof *DASH_PIECES; p++)
    for (const char *k = *p; *k; k++) assert(dash_rows(*k));

  // The start screen: top and bottom choose the level, round; a middle press starts it.
  a = {}, dash_app_start(&a, 1);
  step();
  assert(a.screen == DASH_SELECT && a.mode == 0 && peak() > 0);
  step(BADGE_TOP, BADGE_TOP), step();
  assert(a.mode == DASH_ENDLESS);
  step(BADGE_BOTTOM, BADGE_BOTTOM), step(), step(BADGE_BOTTOM, BADGE_BOTTOM), step();
  assert(a.mode == 1);
  step(0, BADGE_MIDDLE);
  assert(a.screen == DASH_RUN && a.attempt == 1 && !a.dead);
  step();
  assert(a.grounded && a.vy == 0 && a.y == 7.5f);

  // On the floor it runs at its pace; holding the button jumps at once, and again at every landing.
  course("");
  float x0 = a.x;
  run(a, 60);
  assert(a.grounded && fabsf(a.x - x0 - DASH_SPEED) < 0.01f && a.y == 7.5f);
  int jumps = 0;
  float top = 9;
  for (int i = 0; i < 120; i++) {
    bool was = a.grounded;
    dash_step(a, DT, true);
    jumps += was && !a.grounded;
    top = fminf(top, a.y);
  }
  assert(jumps == 5 && !a.dead);  // one every 0.45 s
  assert(fabsf(7.5f - top - DASH_JUMP * DASH_JUMP / (2 * DASH_G)) < 0.1f);  // 2.2 tiles high
  // It turns a quarter in each jump and lands square.
  run(a, 60);
  assert(a.grounded && fabsf(remainderf(a.angle, 3.14159265f / 2)) < 0.01f);

  // Into a spike, a block's side or a gap: a crash. Then the run restarts with the next attempt.
  course("        ^");
  run(a, 120);
  assert(a.dead && a.x < 8.5f);
  course("        #");
  run(a, 120);
  assert(a.dead && a.x < 8);
  course("        __");
  run(a, 120);
  assert(a.dead && a.x < 10.5f);  // falling in, it hits the far side
  a.screen = DASH_RUN, a.attempt = 1;
  for (int i = 0; i < 60 && a.attempt == 1; i++) step();
  assert(a.attempt == 2 && !a.dead && a.x < 1 && a.screen == DASH_RUN);
  // A one-tile gap it runs over.
  course("        _");
  run(a, 120);
  assert(!a.dead && a.x > 15);

  // A jump in time lands on the block, and running off it the cube drops back to the floor.
  std::vector<char> plan;
  course("        ######");
  assert(solvable(a, 16, plan));
  course("        ######");
  bool on_block = false;
  for (char p : plan) dash_step(a, DT, p), on_block |= a.grounded && a.y == 6.5f;
  assert(on_block && !a.dead);
  run(a, 30);
  assert(a.grounded && a.y == 7.5f);
  // Under a slab a tile over the floor it runs through.
  course("        ======");
  run(a, 120);
  assert(!a.dead && a.x > 15);

  // A pad throws it higher than a jump.
  course("        p");
  top = 9;
  for (int i = 0; i < 90; i++) dash_step(a, DT, false), top = fminf(top, a.y);
  assert(!a.dead && 7.5f - top > 3.5f);
  // A portal turns gravity over: the cube falls to the ceiling and runs on it; the next one turns it back.
  course("        U[[[[[[[[[[[[[D");
  run(a, 90);
  assert(!a.dead && a.grav == -1 && a.grounded && a.y == 2.5f);
  dash_step(a, DT, true);
  assert(a.vy > 0);
  run(a, 120);
  assert(!a.dead && a.grav == 1 && a.grounded && a.y == 7.5f);

  // Every level can be played through, and playing it through at the start screen's middle press finishes it.
  for (int m = 0; m < DASH_LEVELS; m++) {
    a = {}, dash_app_start(&a, 1);
    a.mode = m;
    step(0, BADGE_MIDDLE);
    assert(solvable(a, a.len + 1.f, plan));
    printf("  level %d: %d columns, %.1f s, %d jumps\n", m + 1, a.len, plan.size() * DT, (int)std::count(plan.begin(), plan.end(), 1));
    for (char p : plan) step(p ? BADGE_MIDDLE : 0);
    for (int i = 0; i < 60 && a.screen == DASH_RUN; i++) step();
    assert(a.screen == DASH_DONE && a.best[m] == 100 && a.attempt == 1);
    step(0, BADGE_MIDDLE);
    assert(a.screen == DASH_SELECT && a.mode == m);
  }
  // The endless run, whatever its pieces, can be played far.
  for (uint32_t seed = 1; seed <= 12; seed++) {
    a = {}, dash_app_start(&a, seed);
    a.mode = DASH_ENDLESS, dash_begin(a);
    assert(solvable(a, 500, plan));
  }

  // A crash part of the way through a level keeps that %, a worse one leaves it.
  a = {}, dash_app_start(&a, 1);
  step(0, BADGE_MIDDLE);
  a.x = a.len * 0.42f, a.y = 7.5f;
  while (!a.dead) step();
  assert(a.best[0] >= 42 && a.best[0] < 50);
  uint8_t kept = a.best[0];
  for (int i = 0; i < 60; i++) step();
  while (!a.dead) step();
  assert(a.best[0] == kept && a.attempt == 2);
  // In the endless run the distance is the best, kept over power cycles.
  best = 0;
  a = {}, dash_app_start(&a, 1);
  a.mode = DASH_ENDLESS;
  step(0, BADGE_MIDDLE);
  while (!a.dead) step();
  assert(best >= 3 && best == (int)a.x && a.record);
  // Top or bottom in a run goes back to the start screen.
  for (int i = 0; i < 60; i++) step();
  step(BADGE_TOP, BADGE_TOP);
  assert(a.screen == DASH_SELECT);

  // Never above LED_MAX_LEVEL at the brightest LIGHT, still there at the dimmest.
  light = 2;
  for (int m = 0; m <= DASH_LEVELS; m++) {
    a = {}, dash_app_start(&a, 7);
    a.mode = m;
    step(0, BADGE_MIDDLE);
    for (int i = 0; i < 2000; i++) {
      step(i % 40 < 12 ? BADGE_MIDDLE : 0);
      assert(peak() <= LED_MAX_LEVEL);
    }
  }
  light = 0.25f;
  step();
  assert(peak() > 0);
  puts("app_dash.h ok");
}
