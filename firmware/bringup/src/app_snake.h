// Snake: a glowing goo snake crawls the field, eats, grows and must never
// bite itself. Top turns it left and bottom right, relative to where it
// heads; with TILT on (the middle button on the start screen) it also heads
// the way the badge leans: to a side, or its top tipped away or towards you
// from how it was held at the start. It speeds up as it grows. The walls
// kill: the field's edge is the badge's own edge, and a snake leaving one
// side to come back on the other is hard to follow on 40 by 64 LEDs. The
// score is its length.
#pragma once
#include <stdio.h>
#include "badge_app.h"

// The field: cells of 2 by 2 LEDs inside a dim wall, the score above it.
constexpr int SNAKE_W = 19, SNAKE_H = 28, SNAKE_CELLS = SNAKE_W * SNAKE_H, SNAKE_RING = SNAKE_CELLS + 1;
constexpr int SNAKE_X0 = 1, SNAKE_Y0 = 7;           // the field's top left LED
constexpr int SNAKE_START = 3;                       // its length at the start
constexpr float SNAKE_SLOW = 6, SNAKE_FAST = 14;     // steps a second at the start, and at most
constexpr float SNAKE_TILT = 0.26f;                  // radians of lean (15 degrees) that steer
constexpr float SNAKE_WAIT = 1;                      // after a crash: it flashes, presses don't count yet
// Headings clockwise from up; a turn adds 1 (right) or 3 (left).
constexpr int SNAKE_DX[4] = {0, 1, 0, -1}, SNAKE_DY[4] = {-1, 0, 1, 0};

enum : uint8_t { SNAKE_TITLE, SNAKE_PLAY, SNAKE_OVER };

struct SnakeApp {
  uint32_t rng;
  uint8_t mode, heading;
  uint8_t turns[2], queued;  // button turns not taken yet, a step each
  bool tilt, record;
  uint16_t head, len, score, food;
  int16_t gulp;     // the cell (from the head) the last meal is passing down the body; -1 none
  float move;       // how far the step under way is, 0 to 1: the picture lags it smoothly
  float t, wait;
  float acc[3];     // smoothed
  float pitch0;     // the top's tip at the start of the round, which counts as level
  uint16_t body[SNAKE_RING];        // cells (y * SNAKE_W + x), a ring from body[head]; one past the tail is where it just left
  uint8_t occupied[SNAKE_CELLS];
};

constexpr float SNAKE_LIME[3] = {9, 16, 0}, SNAKE_HEAD[3] = {12, 16, 5}, SNAKE_FOOD[3] = {16, 5, 0},
                SNAKE_WALL[3] = {1, 2, 3}, SNAKE_RED[3] = {16, 0, 0};
constexpr uint8_t SNAKE_TEXT[3] = {9, 16, 0}, SNAKE_GREY[3] = {5, 5, 5}, SNAKE_AMBER[3] = {16, 7, 0};

inline float snake_rate(int len) { return fminf(SNAKE_FAST, SNAKE_SLOW + (len - SNAKE_START) * 0.15f); }
inline int snake_cell(const SnakeApp &a, int i) { return a.body[(a.head + i) % SNAKE_RING]; }

// Food on a free cell at random; false if there is none left.
inline bool snake_food(SnakeApp &a) {
  int k = (int)(badge_random(a.rng) * (SNAKE_CELLS - a.len));
  for (int c = 0; c < SNAKE_CELLS; c++)
    if (!a.occupied[c] && k-- == 0) return a.food = (uint16_t)c, true;
  return false;
}

inline void snake_new(SnakeApp &a) {
  a.mode = SNAKE_PLAY, a.record = false, a.heading = 0, a.queued = 0, a.move = 0, a.gulp = -1;
  a.head = 0, a.len = a.score = SNAKE_START;
  memset(a.occupied, 0, sizeof a.occupied);
  for (int i = 0; i <= a.len; i++) a.body[i] = (uint16_t)((SNAKE_H - 10 + (i < a.len ? i : a.len - 1)) * SNAKE_W + SNAKE_W / 2);
  for (int i = 0; i < a.len; i++) a.occupied[a.body[i]] = 1;
  snake_food(a);
}

inline void snake_end(SnakeApp &a, uint16_t *best) {
  a.mode = SNAKE_OVER, a.wait = SNAKE_WAIT;
  if (a.score > *best) *best = a.score, a.record = true;
}

// One step: a button turn if one waits, else the way the badge leans (`want`, -1 none), never straight back.
inline void snake_step(SnakeApp &a, int want, uint16_t *best) {
  if (a.queued) a.heading = (a.heading + a.turns[0]) & 3, a.turns[0] = a.turns[1], a.queued--;
  else if (want >= 0 && want != (a.heading ^ 2)) a.heading = (uint8_t)want;
  int c = a.body[a.head], x = c % SNAKE_W + SNAKE_DX[a.heading], y = c / SNAKE_W + SNAKE_DY[a.heading];
  if (x < 0 || x >= SNAKE_W || y < 0 || y >= SNAKE_H) return snake_end(a, best);
  int n = y * SNAKE_W + x;
  bool eat = n == a.food;
  if (!eat) a.occupied[snake_cell(a, a.len - 1)] = 0;  // the tail moves on: the head may take its cell
  if (a.occupied[n]) return snake_end(a, best);
  a.head = (uint16_t)((a.head + SNAKE_RING - 1) % SNAKE_RING), a.body[a.head] = (uint16_t)n, a.occupied[n] = 1;
  if (a.gulp >= 0 && ++a.gulp >= a.len) a.gulp = -1;
  if (!eat) return;
  a.len++, a.score = a.len, a.gulp = 0;
  a.body[(a.head + a.len) % SNAKE_RING] = (uint16_t)snake_cell(a, a.len - 1);  // the tail stays for this step
  if (!snake_food(a)) snake_end(a, best);
}

// Puts a colour times k on the LED at (x, y) unless it is brighter already, so overlapping squares don't add up.
inline void snake_put(BadgeGrb grb, int x, int y, const float rgb[3], float k) {
  if (x < 0 || x >= LED_W || y < 0 || y >= LED_H || k <= 0) return;
  uint8_t *led = led_pixel(grb, x, y);  // green, red, blue
  const int from[3] = {1, 0, 2};
  for (int c = 0; c < 3; c++) led[c] = (uint8_t)fmaxf(led[c], fminf(LED_MAX_LEVEL, rgb[from[c]] * k + 0.5f));
}

// A square centred at (x, y) reaching r LEDs either way; LEDs on its edges get the part they cover, so it moves smoothly.
inline void snake_square(BadgeGrb grb, float x, float y, float r, const float rgb[3], float k) {
  for (int j = (int)floorf(y - r); j < y + r; j++)
    for (int i = (int)floorf(x - r); i < x + r; i++)
      snake_put(grb, i, j, rgb, k * (fminf(x + r, i + 1) - fmaxf(x - r, i)) * (fminf(y + r, j + 1) - fmaxf(y - r, j)));
}

inline float snake_x(int c) { return SNAKE_X0 + 2 * (c % SNAKE_W) + 1; }
inline float snake_y(int c) { return SNAKE_Y0 + 2 * (c / SNAKE_W) + 1; }

// The snake as it moves, brightest at the head; the head and the tail end slide a step behind the game.
inline void snake_draw_snake(const SnakeApp &a, float light, BadgeGrb grb) {
  float m = a.mode == SNAKE_PLAY ? a.move : 1;
  bool flash = a.mode == SNAKE_OVER && fmodf(a.wait, 0.2f) > 0.1f;
  for (int i = 0; i <= a.len; i++) {
    int c = snake_cell(a, i);
    float x = snake_x(c), y = snake_y(c);
    if (i == 0 || i == a.len) {  // the head slides in from the cell behind it, the tail end on into the next
      int o = snake_cell(a, i ? i - 1 : 1);
      float s = i ? m : 1 - m;
      x += (snake_x(o) - x) * s, y += (snake_y(o) - y) * s;
    }
    float k = light * fmaxf(0.15f, 1 - 0.85f * fmaxf(0, i - m) / a.len);
    snake_square(grb, x, y, i == a.gulp ? 1.5f : 1, flash ? SNAKE_RED : i ? SNAKE_LIME : SNAKE_HEAD, i == a.gulp ? k * 1.5f : k);
  }
}

inline void snake_line(BadgeGrb grb, int y, const char *s, const uint8_t rgb[3], float light) {
  uint8_t c[3];
  badge_colour(light, rgb, c);
  badge_text(grb, (LED_W - badge_text_width(s)) / 2, y, s, c);
}

inline void snake_draw(const SnakeApp &a, const BadgeFrame &f, BadgeGrb grb) {
  memset(grb, 0, sizeof(BadgeGrb));
  char n[16];
  if (a.mode == SNAKE_PLAY || a.wait > 0) {
    for (int x = 0; x < LED_W; x++) snake_put(grb, x, SNAKE_Y0 - 1, SNAKE_WALL, f.light), snake_put(grb, x, LED_H - 1, SNAKE_WALL, f.light);
    for (int y = SNAKE_Y0; y < LED_H; y++) snake_put(grb, 0, y, SNAKE_WALL, f.light), snake_put(grb, LED_W - 1, y, SNAKE_WALL, f.light);
    // The food, pulsing inside a soft glow.
    float pulse = 0.5f + 0.5f * sinf(a.t * 7), fx = snake_x(a.food), fy = snake_y(a.food);
    for (int y = (int)fy - 4; y < fy + 4; y++)
      for (int x = (int)fx - 4; x < fx + 4; x++)
        snake_put(grb, x, y, SNAKE_FOOD, f.light * (0.06f + 0.1f * pulse) * fmaxf(0, 1 - hypotf(x + 0.5f - fx, y + 0.5f - fy) / 4));
    snake_square(grb, fx, fy, 1, SNAKE_FOOD, f.light * (0.55f + 0.45f * pulse));
    snake_draw_snake(a, f.light, grb);
    snprintf(n, sizeof n, "%u", (unsigned)a.score);
    snake_line(grb, 0, n, SNAKE_GREY, f.light);
    return;
  }
  // The start screen, and after a crash the same with the score: a snake wriggling, the controls, the best.
  if (a.mode == SNAKE_TITLE) snake_line(grb, 2, "GOO", SNAKE_TEXT, f.light);
  else snprintf(n, sizeof n, "OVER %u", (unsigned)a.score), snake_line(grb, 2, n, SNAKE_AMBER, f.light);
  for (int i = 9; i >= 0; i--)
    snake_square(grb, 30 - 2.2f * i, 15 + 2.5f * sinf(a.t * 5 - i * 0.6f), 1, i ? SNAKE_LIME : SNAKE_HEAD, f.light * (1 - 0.08f * i));
  snake_line(grb, 24, "TOP:LEFT", SNAKE_GREY, f.light);
  snake_line(grb, 31, "BOT:RIGHT", SNAKE_GREY, f.light);
  snake_line(grb, 38, "MID:TILT", SNAKE_GREY, f.light);
  snake_line(grb, 45, a.tilt ? "ON" : "OFF", a.tilt ? SNAKE_TEXT : SNAKE_GREY, f.light);
  snprintf(n, sizeof n, "BEST %u", (unsigned)*f.best);
  if (!a.record || fmodf(a.t, 0.8f) < 0.55f) snake_line(grb, 56, n, a.record ? SNAKE_TEXT : SNAKE_GREY, f.light);
}

inline void snake_app_start(void *state, uint32_t seed) { ((SnakeApp *)state)->rng = seed; }

inline void snake_app_frame(void *state, BadgeFrame &f, BadgeGrb grb) {
  SnakeApp &a = *(SnakeApp *)state;
  a.t += f.dt;
  for (int c = 0; c < 3; c++) a.acc[c] += (f.acc[c] - a.acc[c]) * fminf(1, f.dt * 15);
  float g = sqrtf(a.acc[0] * a.acc[0] + a.acc[1] * a.acc[1] + a.acc[2] * a.acc[2]);
  float roll = g > 0.3f ? asinf(badge_clamp(a.acc[0] / g, -1, 1)) : 0, pitch = atan2f(a.acc[2], a.acc[1]);
  if (a.mode == SNAKE_PLAY) {
    if (f.pressed & BADGE_TOP && a.queued < 2) a.turns[a.queued++] = 3;
    if (f.pressed & BADGE_BOTTOM && a.queued < 2) a.turns[a.queued++] = 1;
    pitch = remainderf(pitch - a.pitch0, 2 * 3.14159265f);
    int want = -1;
    if (a.tilt && fmaxf(fabsf(roll), fabsf(pitch)) > SNAKE_TILT) want = fabsf(roll) > fabsf(pitch) ? (roll > 0 ? 1 : 3) : (pitch > 0 ? 0 : 2);
    for (a.move += f.dt * snake_rate(a.len); a.move >= 1 && a.mode == SNAKE_PLAY; a.move -= 1) snake_step(a, want, f.best);
  } else if ((a.wait -= f.dt) <= 0) {
    if (f.pressed & BADGE_MIDDLE) a.tilt = !a.tilt;
    if (f.pressed & (BADGE_TOP | BADGE_BOTTOM)) snake_new(a), a.pitch0 = pitch;
  }
  snake_draw(a, f, grb);
}

constexpr BadgeApp APP_SNAKE = {"SNAKE", BADGE_PLAY, sizeof(SnakeApp), true, snake_app_start, snake_app_frame};
