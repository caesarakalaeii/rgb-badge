// g++ -std=c++17 -O2 -Isrc -o /tmp/test_maze test/test_maze.cpp && /tmp/test_maze
// The tilt maze on the host: the mazes (every cell reachable, one way through, holes off it),
// the ball (gravity, walls it never enters), a player that tilts it along the way and clears
// the levels in time, holes, the clock, the score and the best.
#include <assert.h>
#include <stdio.h>
#include "badge_app.h"
#include "app_maze.h"

static MazeApp a;
static BadgeGrb grb;
static uint16_t best;
static float light = 1;
static float acc[3] = {0, 0, 1};  // lying flat

static void step(uint8_t held = 0, uint8_t pressed = 0) {
  BadgeFrame f = {1 / 60.0f, {acc[0], acc[1], acc[2]}, {0, 0, 0}, nullptr, 0, held, pressed, light, &best, 0};
  maze_app_frame(&a, f, grb);
}
static void run(int n) {
  for (int i = 0; i < n; i++) step();
}
static void press(uint8_t button) { step(button, button), step(); }
static int peak() {
  int most = 0;
  for (auto &lane : grb)
    for (uint8_t v : lane) most = v > most ? v : most;
  return most;
}
static void tilt(float x, float y) { acc[0] = x, acc[1] = y, acc[2] = sqrtf(fmaxf(0, 1 - x * x - y * y)); }
static float cx(int c) { return 4 * (c % MAZE_W) + 2.5f; }
static float cy(int c) { return 4 * (c / MAZE_W) + 2.5f; }
static int here() { return (int)(a.y / 4) * MAZE_W + (int)(a.x / 4); }
// The ball overlaps no wall.
static bool clear_of_walls() {
  for (int py = (int)a.y - 3; py <= (int)a.y + 3; py++)
    for (int px = (int)a.x - 3; px <= (int)a.x + 3; px++)
      if (maze_wall(a, px, py) && hypotf(a.x - badge_clamp(a.x, px, px + 1), a.y - badge_clamp(a.y, py, py + 1)) < MAZE_R - 0.01f)
        return false;
  return true;
}
// Steps from each cell to the goal, through the maze.
static int dist[MAZE_W * MAZE_H_MAX];
static void distances() {
  int n = MAZE_W * a.h, queue[MAZE_W * MAZE_H_MAX], head = 0, tail = 0;
  for (int c = 0; c < n; c++) dist[c] = -1;
  dist[a.goal] = 0, queue[tail++] = a.goal;
  while (head < tail) {
    int c = queue[head++];
    const int next[4] = {c % MAZE_W ? c - 1 : -1, c % MAZE_W < MAZE_W - 1 ? c + 1 : -1, c - MAZE_W, c + MAZE_W};
    for (int d : next)
      if (d >= 0 && d < n && dist[d] < 0 && maze_linked(a, c, d)) dist[d] = dist[c] + 1, queue[tail++] = d;
  }
}
// A player: rolls the ball along the straight run of the way ahead, as fast as it can still stop at its end.
static void play_frame() {
  int target = here(), dir = 0;
  for (;;) {
    int c = target, next = -1;
    const int around[4] = {c - 1, c + 1, c - MAZE_W, c + MAZE_W};
    for (int d : around)
      if (d >= 0 && d < MAZE_W * a.h && maze_linked(a, c, d) && dist[d] == dist[c] - 1) next = d;
    if (next < 0 || (dir && next - c != dir)) break;
    dir = next - c, target = next;
  }
  float vx = badge_clamp(3 * (cx(target) - a.x), -25, 25), vy = badge_clamp(3 * (cy(target) - a.y), -25, 25);
  tilt(badge_clamp(0.08f * (vx - a.vx), -0.5f, 0.5f), badge_clamp(0.08f * (vy - a.vy), -0.5f, 0.5f));
  step();
}

int main() {
  // Mazes: every cell reachable, no loops (one way between any two cells), the goal on the bottom row,
  // the way to it marked, holes only beside it and only from level 3.
  for (int level = 1; level <= 12; level++)
    for (uint32_t seed = 1; seed < 30; seed++) {
      a = {}, maze_app_start(&a, seed);
      a.level = level;
      maze_make(a);
      int n = MAZE_W * a.h, links = 0, holes = 0, way = 0;
      assert(a.h == (4 + 4 * level < MAZE_H_MAX ? 4 + 4 * level : MAZE_H_MAX));
      for (int c = 0; c < n; c++) {
        if (c % MAZE_W < MAZE_W - 1) links += maze_linked(a, c, c + 1);
        if (c < n - MAZE_W) links += maze_linked(a, c, c + MAZE_W);
      }
      assert(links == n - 1);
      distances();
      for (int c = 0; c < n; c++) assert(dist[c] >= 0);
      assert(a.goal / MAZE_W == a.h - 1 && dist[0] + 1 == a.way);
      for (int c = 0; c < n; c++) {
        way += (a.cell[c] & MAZE_WAY) != 0;
        if (a.cell[c] & MAZE_HOLE) {
          holes++;
          assert(!(a.cell[c] & MAZE_WAY) && c != 0);
          bool beside = false;
          const int around[4] = {c - 1, c + 1, c - MAZE_W, c + MAZE_W};
          for (int d : around) beside |= d >= 0 && d < n && maze_linked(a, c, d) && (a.cell[d] & MAZE_WAY);
          assert(beside);
        }
      }
      assert(way == a.way && (level < 3 ? holes == 0 : holes > 0));
      // The outside is wall all round; a corridor is open across its 3 LEDs.
      for (int px = -1; px <= 4 * MAZE_W + 1; px++) assert(maze_wall(a, px, 0) && maze_wall(a, px, 4 * a.h));
      for (int py = -1; py <= 4 * a.h + 1; py++) assert(maze_wall(a, 0, py) && maze_wall(a, 4 * MAZE_W, py));
      assert(!maze_wall(a, 1, 1) && !maze_wall(a, 3, 3) && maze_wall(a, 4, 4));
    }

  // The start screen; any button starts level 1, which shows its name a moment before the ball rolls.
  a = {}, maze_app_start(&a, 7), best = 0;
  run(5);
  assert(a.mode == MAZE_TITLE && peak() > 0);
  press(BADGE_TOP);
  assert(a.mode == MAZE_READY && a.level == 1 && a.score == 0);
  tilt(0, 0.5f), run(30);
  assert(a.x == 2.5f && a.y == 2.5f);
  run(60);
  assert(a.mode == MAZE_PLAY);
  float time = a.time;

  // Gravity: upright the ball falls and comes to rest on a wall, never in one; flat it stays.
  tilt(0, 1);
  for (int i = 0; i < 300; i++) step(), assert(clear_of_walls());
  assert(fabsf(a.vy) < 0.5f && maze_wall(a, (int)a.x, (int)(a.y + MAZE_R + 0.5f)));
  assert(a.time < time);
  tilt(0, 0);
  float x = a.x, y = a.y;
  run(60);
  assert(fabsf(a.x - x) < 0.01f && fabsf(a.y - y) < 0.01f);
  // Shaken about, still never in a wall.
  for (int i = 0; i < 3000; i++) {
    tilt(0.6f * sinf(i * 0.031f), 0.6f * cosf(i * 0.047f));
    step();
    assert(clear_of_walls() && a.x > 0 && a.y > 0 && a.x < 4 * MAZE_W && a.y < 4 * a.h);
    if (a.mode != MAZE_PLAY) break;
  }

  // A player who knows the way clears the levels in time, with seconds to spare.
  a = {}, maze_app_start(&a, 11);
  press(BADGE_BOTTOM);
  for (int level = 1; level <= 9; level++) {
    while (a.mode == MAZE_READY) step();
    assert(a.mode == MAZE_PLAY && a.level == level);
    distances();
    float limit = a.time;
    uint16_t before = a.score;
    while (a.mode == MAZE_PLAY || a.mode == MAZE_FALL) play_frame(), assert(clear_of_walls());
    assert(a.mode == MAZE_CLEAR);
    printf("  level %d: %2d cells, %4.1f s of %4.1f\n", level, a.way, limit - a.time, limit), fflush(stdout);
    assert(a.time > 0.3f * limit && a.score == before + 10 + (int)a.time);
    run(90);
    tilt(0, 0);
  }

  // A hole: the ball drops in and comes back at the start, the clock still running.
  for (int c = 0; c < MAZE_W * a.h; c++)
    if (a.cell[c] & MAZE_HOLE) {
      while (a.mode != MAZE_PLAY) step();
      tilt(0, 0);
      a.x = cx(c) + 0.5f, a.y = cy(c), a.vx = a.vy = 0;
      step();
      assert(a.mode == MAZE_FALL);
      time = a.time;
      run(60);
      assert(a.mode == MAZE_PLAY && a.x == 2.5f && a.y == 2.5f && a.time < time);
      break;
    }

  // Out of time: the round is over, the best kept; presses right after don't count, then one starts again.
  uint16_t score = a.score;
  a.time = 0.05f;
  run(5);
  assert(a.mode == MAZE_OVER && best == score && a.record && score > 0);
  press(BADGE_TOP);
  assert(a.mode == MAZE_OVER);
  run(70);
  press(BADGE_MIDDLE);
  assert(a.mode == MAZE_READY && a.level == 1 && a.score == 0 && !a.record);

  // Deep levels scroll: the view follows the ball down to the bottom.
  a.level = 8, maze_level(a);
  while (a.mode != MAZE_PLAY) step();
  tilt(0, 0);
  for (int c = MAZE_W * (a.h - 1);; c++)
    if (!(a.cell[c] & MAZE_HOLE) && c != a.goal) {
      a.x = cx(c), a.y = cy(c);
      break;
    }
  run(120);
  assert(a.mode == MAZE_PLAY && a.cam == 4 * a.h + 1 - MAZE_VIEW);
  // Never above LED_MAX_LEVEL at the brightest LIGHT, still there at the dimmest.
  light = 2;
  for (int i = 0; i < 4000; i++) {
    tilt(0.5f * sinf(i * 0.013f), 0.7f * cosf(i * 0.003f));
    step(i % 400 ? 0 : BADGE_TOP, i % 400 ? 0 : BADGE_TOP);
    assert(peak() <= LED_MAX_LEVEL);
  }
  light = 0.25f;
  step();
  assert(peak() > 0);
  puts("app_maze.h ok");
}
