// Maze: tilt the badge to roll a steel ball through a maze to the glowing
// goo at the bottom, against the clock. The ball rolls under real gravity
// (lying flat it stays put; held up it falls), slows by friction and bounces
// off the walls. Each level is a new maze, taller than the last (from level
// 3 the view scrolls) with less time per cell, and from level 3 on holes sit
// just off the way through: roll into one and the ball starts over, the clock
// still running. Clearing a level scores 10 and the seconds left; the round
// ends when time runs out.
#pragma once
#include <stdio.h>
#include "badge_app.h"

// In LEDs and seconds. The maze is MAZE_W cells across: corridors 3 LEDs wide, walls 1.
constexpr int MAZE_W = 9, MAZE_H_MAX = 40;  // cells across, and the most down
constexpr int MAZE_TOP = 7;                 // the maze's top screen row; the score and the clock above it
constexpr int MAZE_VIEW = LED_H - MAZE_TOP; // rows of maze on screen: 14 cells and a wall
constexpr float MAZE_G = 90;                // acceleration per g of gravity across the screen
constexpr float MAZE_DEAD = 0.03f;          // g across the screen that rolls nothing: the accelerometer's offset, flat
constexpr float MAZE_DRAG = 1.2f;           // rolling friction, per second
constexpr float MAZE_BOUNCE = 0.35f, MAZE_REST = 3;  // what a wall gives back, and under what speed into it nothing
constexpr float MAZE_R = 1.2f, MAZE_VMAX = 50;      // the ball's radius, and its fastest
constexpr float MAZE_READY_S = 1, MAZE_FALL_S = 0.6f, MAZE_CLEAR_S = 1.2f, MAZE_WAIT = 1;
constexpr int MAZE_CELLS = MAZE_W * MAZE_H_MAX;

enum : uint8_t { MAZE_TITLE, MAZE_READY, MAZE_PLAY, MAZE_FALL, MAZE_CLEAR, MAZE_OVER };
// A cell's bits: a wall to its east, one to its south, a hole in it, on the way to the goal, reached while digging.
enum : uint8_t { MAZE_E = 1, MAZE_S = 2, MAZE_HOLE = 4, MAZE_WAY = 8, MAZE_SEEN = 16 };

struct MazeApp {
  uint32_t rng;
  uint8_t mode, level, h;  // h: cells down
  bool record;             // the last round beat the best
  uint8_t cell[MAZE_CELLS];
  uint16_t from[MAZE_CELLS], stack[MAZE_CELLS];  // for digging: where each cell was reached from, the walk back
  uint16_t goal, way;      // the goal cell, and the cells on the way to it
  float x, y, vx, vy;      // the ball's middle, in LEDs from the maze's top left
  float cam;               // the maze row at the top of the view
  float time;              // seconds left
  float anim, t, wait;     // in this mode; since the start; presses don't count yet
  uint16_t score, gain;    // gain: what the last level scored
};

constexpr float MAZE_BALL[3] = {10, 10, 11}, MAZE_SHINE[3] = {8, 8, 6}, MAZE_GOO[3] = {9, 16, 0}, MAZE_PIT[3] = {14, 0, 2};
constexpr float MAZE_WALLS[3][3] = {{2, 4, 8}, {5, 1, 8}, {0, 6, 5}};  // a colour for each level in turn, none near the pits' red
constexpr uint8_t MAZE_TEXT[3] = {9, 16, 0}, MAZE_GREY[3] = {5, 5, 5}, MAZE_AMBER[3] = {16, 7, 0}, MAZE_RED[3] = {16, 1, 0};

// Whether neighbouring cells c and d are open to each other.
inline bool maze_linked(const MazeApp &a, int c, int d) {
  int lo = c < d ? c : d;
  return !(a.cell[lo] & (c - d == 1 || d - c == 1 ? MAZE_E : MAZE_S));
}

// Whether the maze's LED (px, py) is wall: walls are every 4th row and column, corridors between; outside is wall.
inline bool maze_wall(const MazeApp &a, int px, int py) {
  if (px <= 0 || py <= 0 || px >= 4 * MAZE_W || py >= 4 * a.h) return true;
  bool vx = px % 4 == 0, vy = py % 4 == 0;
  if (vx == vy) return vx;           // a corner post, or inside a cell
  int c = py / 4 * MAZE_W + px / 4;  // the cell right of or below this LED
  return vx ? a.cell[c - 1] & MAZE_E : a.cell[c - MAZE_W] & MAZE_S;
}

// A maze for the level: dug by a random walk that backs up at dead ends, so it has long winding
// corridors and exactly one way between any two cells. The start is the top left cell, the goal
// the bottom row's cell furthest along the walk; holes go beside the way there.
inline void maze_make(MazeApp &a) {
  int h = a.h = 4 + 4 * a.level < MAZE_H_MAX ? 4 + 4 * a.level : MAZE_H_MAX, n = MAZE_W * h, depth = 1, deepest = 0;
  for (int c = 0; c < n; c++) a.cell[c] = MAZE_E | MAZE_S;
  a.cell[0] |= MAZE_SEEN, a.stack[0] = 0, a.goal = n - 1;
  while (depth) {
    int c = a.stack[depth - 1], next[4], k = 0;
    if (c % MAZE_W && !(a.cell[c - 1] & MAZE_SEEN)) next[k++] = c - 1;
    if (c % MAZE_W < MAZE_W - 1 && !(a.cell[c + 1] & MAZE_SEEN)) next[k++] = c + 1;
    if (c >= MAZE_W && !(a.cell[c - MAZE_W] & MAZE_SEEN)) next[k++] = c - MAZE_W;
    if (c < n - MAZE_W && !(a.cell[c + MAZE_W] & MAZE_SEEN)) next[k++] = c + MAZE_W;
    if (!k) {
      depth--;
      continue;
    }
    int d = next[(int)(badge_random(a.rng) * k)];
    a.cell[c < d ? c : d] &= ~(c - d == 1 || d - c == 1 ? MAZE_E : MAZE_S);
    a.cell[d] |= MAZE_SEEN, a.from[d] = c, a.stack[depth++] = d;
    if (d >= n - MAZE_W && depth > deepest) deepest = depth, a.goal = d;
  }
  a.way = 1;
  for (int c = a.goal; c; c = a.from[c]) a.cell[c] |= MAZE_WAY, a.way++;
  a.cell[0] |= MAZE_WAY;
  // Holes: cells off the way but open to it, so a ball that runs past a turn drops in.
  int holes = a.level < 3 ? 0 : 2 * (a.level - 2) < 12 ? 2 * (a.level - 2) : 12;
  for (int tries = 0; holes && tries < 400; tries++) {
    int c = (int)(badge_random(a.rng) * n);
    if (a.cell[c] & (MAZE_WAY | MAZE_HOLE)) continue;
    const int around[4] = {c % MAZE_W ? c - 1 : -1, c % MAZE_W < MAZE_W - 1 ? c + 1 : -1, c - MAZE_W, c + MAZE_W};
    for (int d : around)
      if (d >= 0 && d < n && a.cell[d] & MAZE_WAY && maze_linked(a, c, d)) {
        a.cell[c] |= MAZE_HOLE, holes--;
        break;
      }
  }
}

// The view's top row that keeps the ball in the middle, within the maze; a short maze sits in the middle.
inline float maze_view(const MazeApp &a) {
  float bottom = 4 * a.h + 1 - MAZE_VIEW;
  if (bottom < 0) return floorf(bottom / 2);
  return badge_clamp(roundf(a.y - MAZE_VIEW / 2), 0, bottom);
}

inline void maze_level(MazeApp &a) {
  a.level++;
  maze_make(a);
  a.mode = MAZE_READY, a.anim = 0;
  a.x = a.y = 2.5f, a.vx = a.vy = 0, a.cam = maze_view(a);
  // Seconds for the way through: fewer a cell as the levels go on.
  a.time = 10 + a.way * fmaxf(0.7f, 1.4f - 0.08f * a.level);
}

inline void maze_new(MazeApp &a) {
  a.level = 0, a.score = 0, a.record = false;
  maze_level(a);
}

// Pushes the ball out of every wall LED it overlaps; it bounces back off them, or stops if slow.
inline void maze_collide(MazeApp &a) {
  for (int py = (int)floorf(a.y - MAZE_R); py <= (int)floorf(a.y + MAZE_R); py++)
    for (int px = (int)floorf(a.x - MAZE_R); px <= (int)floorf(a.x + MAZE_R); px++) {
      if (!maze_wall(a, px, py)) continue;
      float dx = a.x - badge_clamp(a.x, px, px + 1), dy = a.y - badge_clamp(a.y, py, py + 1), d = sqrtf(dx * dx + dy * dy);
      if (d >= MAZE_R || d < 1e-4f) continue;
      float nx = dx / d, ny = dy / d, vn = a.vx * nx + a.vy * ny;
      a.x += nx * (MAZE_R - d), a.y += ny * (MAZE_R - d);
      if (vn < 0) {
        float k = vn < -MAZE_REST ? 1 + MAZE_BOUNCE : 1;
        a.vx -= k * vn * nx, a.vy -= k * vn * ny;
      }
    }
}

inline void maze_roll(MazeApp &a, const BadgeFrame &f) {
  float gx = f.acc[0], gy = f.acc[1], g = sqrtf(gx * gx + gy * gy);
  float k = g > MAZE_DEAD ? MAZE_G * (g - MAZE_DEAD) / g : 0;
  a.vx += (gx * k - a.vx * MAZE_DRAG) * f.dt, a.vy += (gy * k - a.vy * MAZE_DRAG) * f.dt;
  float v = sqrtf(a.vx * a.vx + a.vy * a.vy);
  if (v > MAZE_VMAX) a.vx *= MAZE_VMAX / v, a.vy *= MAZE_VMAX / v, v = MAZE_VMAX;
  int steps = 1 + (int)(v * f.dt / 0.25f);  // no more than a quarter LED at a time, so it can't pass a wall
  for (int i = 0; i < steps; i++) {
    a.x += a.vx * f.dt / steps, a.y += a.vy * f.dt / steps;
    maze_collide(a);
  }
  int c = (int)(a.y / 4) * MAZE_W + (int)(a.x / 4);
  float hx = a.x - (4 * (c % MAZE_W) + 2.5f), hy = a.y - (4 * (c / MAZE_W) + 2.5f);
  if (a.cell[c] & MAZE_HOLE && hx * hx + hy * hy < 1.3f * 1.3f) {
    a.mode = MAZE_FALL, a.anim = 0, a.vx = a.vy = 0;
  } else if (c == a.goal && hx * hx + hy * hy < 1.5f * 1.5f) {
    a.mode = MAZE_CLEAR, a.anim = 0, a.gain = 10 + (uint16_t)a.time;
    a.score = a.score + a.gain > 65535 ? 65535 : a.score + a.gain;
  }
}

// badge_add(), below the score and seconds.
inline void maze_add(BadgeGrb grb, int x, int y, const float rgb[3], float a) {
  if (y >= MAZE_TOP) badge_add(grb, x, y, rgb, a);
}

// A disc with a soft edge at (cx, cy) on the screen; with `inner`, a ring with that much dark in the middle.
inline void maze_disc(BadgeGrb grb, float cx, float cy, float r, const float rgb[3], float light, float inner = -1) {
  for (int y = (int)floorf(cy - r); y < cy + r; y++)
    for (int x = (int)floorf(cx - r); x < cx + r; x++) {
      float d = hypotf(x + 0.5f - cx, y + 0.5f - cy);
      maze_add(grb, x, y, rgb, light * (badge_clamp(r + 0.5f - d, 0, 1) - badge_clamp(inner + 0.5f - d, 0, 1)));
    }
}

inline void maze_draw_play(const MazeApp &a, float light, BadgeGrb grb) {
  // The walls, row by row of the view: blended between two maze rows while the view scrolls.
  const float *wall = MAZE_WALLS[(a.level - 1) % 3];
  int top = (int)floorf(a.cam);
  float part = a.cam - top;
  for (int sy = 0; sy < MAZE_VIEW; sy++)
    for (int px = 0; px <= 4 * MAZE_W; px++) {
      int my = top + sy;
      float w = (my >= 0 && my <= 4 * a.h && maze_wall(a, px, my) ? 1 - part : 0) +
                (part > 0 && my + 1 >= 0 && my + 1 <= 4 * a.h && maze_wall(a, px, my + 1) ? part : 0);
      maze_add(grb, px + 1, MAZE_TOP + sy, wall, light * w);
    }
  // Holes: red pits, dark in the middle; the goal: lime goo, pulsing. ox, oy: from the maze to the screen.
  float pulse = 0.5f + 0.5f * sinf(a.t * 5), ox = 1, oy = MAZE_TOP - a.cam;
  for (int c = 0; c < MAZE_W * a.h; c++) {
    float cx = 4 * (c % MAZE_W) + 2.5f + ox, cy = 4 * (c / MAZE_W) + 2.5f + oy;
    if (a.cell[c] & MAZE_HOLE && cy > MAZE_TOP - 3 && cy < LED_H + 3)
      maze_disc(grb, cx, cy, 1.5f, MAZE_PIT, light * (0.5f + 0.5f * pulse), 0.5f);
  }
  float glow = a.mode == MAZE_CLEAR ? 1 : 0.35f + 0.4f * pulse;
  maze_disc(grb, 4 * (a.goal % MAZE_W) + 2.5f + ox, 4 * (a.goal / MAZE_W) + 2.5f + oy, 1.5f, MAZE_GOO, light * glow);
  // The ball: a soft disc with a highlight up and to the left; it shrinks into a hole, and into the goo.
  float r = MAZE_R;
  if (a.mode == MAZE_FALL) r *= fmaxf(0, 1 - a.anim / (MAZE_FALL_S * 0.6f));
  if (a.mode == MAZE_CLEAR) r *= fmaxf(0, 1 - a.anim / (MAZE_CLEAR_S * 0.5f));
  if (r > 0.1f) {
    maze_disc(grb, a.x + ox, a.y + oy, r, MAZE_BALL, light);
    maze_disc(grb, a.x + ox - 0.4f * r, a.y + oy - 0.4f * r, 0.4f * r, MAZE_SHINE, light);
  }
}

// Text centred across with its top at y, on a dark band a row wider all round.
inline void maze_banner(BadgeGrb grb, int y, const char *s, const uint8_t rgb[3], float light) {
  static const uint8_t DARK[3] = {0, 0, 0};
  for (int by = y - 2; by < y + 7; by++)
    for (int x = 0; x < LED_W; x++) led_set(grb, x, by, DARK);
  uint8_t c[3];
  badge_colour(light, rgb, c);
  badge_text(grb, (LED_W - badge_text_width(s)) / 2, y, s, c);
}

// The score on the left, the seconds left on the right: red when few, blinking when fewer.
inline void maze_draw_head(const MazeApp &a, float light, BadgeGrb grb) {
  char n[8];
  uint8_t c[3];
  snprintf(n, sizeof n, "%u", (unsigned)a.score);
  badge_colour(light, MAZE_TEXT, c);
  badge_text(grb, 0, 0, n, c);
  int s = (int)ceilf(a.time);
  snprintf(n, sizeof n, "%d", s);
  badge_colour(light, s <= 10 ? MAZE_RED : MAZE_GREY, c);
  if (s > 5 || a.mode != MAZE_PLAY || fmodf(a.t, 0.5f) < 0.35f) badge_text(grb, LED_W - badge_text_width(n), 0, n, c);
}

// The start screen, and after time runs out the same with the score: a ball rolling to the goo, how to play, the best.
inline void maze_draw_menu(const MazeApp &a, const BadgeFrame &f, BadgeGrb grb) {
  uint8_t c[3];
  char n[16];
  auto line = [&](int y, const char *s, const uint8_t rgb[3]) {
    badge_colour(f.light, rgb, c);
    badge_text(grb, (LED_W - badge_text_width(s)) / 2, y, s, c);
  };
  if (a.mode == MAZE_TITLE) {
    line(3, "MAZE", MAZE_TEXT);
  } else {
    line(3, "TIME UP", MAZE_AMBER);
    snprintf(n, sizeof n, "%u", (unsigned)a.score);
    line(10, n, MAZE_TEXT);
  }
  // A corridor with the ball rolling along it, faster and faster, into the pulsing goo.
  for (int x = 4; x < 36; x++) maze_add(grb, x, 18, MAZE_WALLS[0], f.light), maze_add(grb, x, 24, MAZE_WALLS[0], f.light);
  float p = fmodf(a.t, 2.5f) / 2.5f, bx = 6.5f + 26 * fminf(1, p / 0.7f) * fminf(1, p / 0.7f);
  maze_disc(grb, 32.5f, 21.5f, 1.5f, MAZE_GOO, f.light * (0.35f + 0.4f * (0.5f + 0.5f * sinf(a.t * 5))));
  float r = MAZE_R * badge_clamp((0.8f - p) / 0.1f, 0, 1);
  if (r > 0.1f) {
    maze_disc(grb, bx, 21.5f, r, MAZE_BALL, f.light);
    maze_disc(grb, bx - 0.4f * r, 21.5f - 0.4f * r, 0.4f * r, MAZE_SHINE, f.light);
  }
  if (a.mode == MAZE_TITLE) {
    line(30, "TILT", MAZE_GREY), line(37, "TO ROLL", MAZE_GREY);
  } else {
    snprintf(n, sizeof n, "LEVEL %u", (unsigned)a.level);
    line(30, n, MAZE_GREY);
  }
  if (a.wait <= 0 && fmodf(a.t, 1) < 0.6f) line(46, "PRESS", MAZE_GREY);
  snprintf(n, sizeof n, "BEST %u", (unsigned)*f.best);
  if (!a.record || fmodf(a.t, 0.8f) < 0.55f) line(57, n, a.record ? MAZE_TEXT : MAZE_GREY);
}

inline void maze_app_start(void *state, uint32_t seed) { ((MazeApp *)state)->rng = seed; }

inline void maze_app_frame(void *state, BadgeFrame &f, BadgeGrb grb) {
  MazeApp &a = *(MazeApp *)state;
  a.t += f.dt, a.anim += f.dt;
  switch (a.mode) {
    case MAZE_READY:
      if (a.anim >= MAZE_READY_S) a.mode = MAZE_PLAY;
      break;
    case MAZE_PLAY:
    case MAZE_FALL:
      if ((a.time -= f.dt) <= 0) {
        a.time = 0, a.mode = MAZE_OVER, a.wait = MAZE_WAIT;
        if (a.score > *f.best) *f.best = a.score, a.record = true;
      } else if (a.mode == MAZE_PLAY) {
        maze_roll(a, f);
      } else if (a.anim < MAZE_FALL_S) {  // slipping into the middle of the pit
        int c = (int)(a.y / 4) * MAZE_W + (int)(a.x / 4);
        a.x += (4 * (c % MAZE_W) + 2.5f - a.x) * fminf(1, f.dt * 12), a.y += (4 * (c / MAZE_W) + 2.5f - a.y) * fminf(1, f.dt * 12);
      } else {
        a.mode = MAZE_PLAY, a.x = a.y = 2.5f;
      }
      break;
    case MAZE_CLEAR:
      if (a.anim >= MAZE_CLEAR_S) maze_level(a);
      break;
    default:
      if ((a.wait -= f.dt) <= 0 && f.pressed) maze_new(a);
  }
  a.cam += (maze_view(a) - a.cam) * fminf(1, f.dt * 6);
  if (fabsf(maze_view(a) - a.cam) < 0.02f) a.cam = maze_view(a);
  memset(grb, 0, sizeof(BadgeGrb));
  if (a.mode == MAZE_TITLE || a.mode == MAZE_OVER) return maze_draw_menu(a, f, grb);
  maze_draw_play(a, f.light, grb);
  maze_draw_head(a, f.light, grb);
  char n[16];
  if (a.mode == MAZE_READY) snprintf(n, sizeof n, "LEVEL %u", (unsigned)a.level), maze_banner(grb, 30, n, MAZE_TEXT, f.light);
  if (a.mode == MAZE_CLEAR) snprintf(n, sizeof n, "+%u", (unsigned)a.gain), maze_banner(grb, 30, n, MAZE_TEXT, f.light);
}

constexpr BadgeApp APP_MAZE = {"MAZE", BADGE_PLAY, sizeof(MazeApp), true, maze_app_start, maze_app_frame};
