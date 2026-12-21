// A flapper, played with the badge turned its top edge to the left: a
// glowing goo droplet drifts through the gaps between the Bilu-Factory's
// steam pipes over a vat of goo. The middle button flaps the moment it goes
// down; with MOTION on (the top button on the start screen) a sharp jerk of
// the badge upward flaps too. A point for every gap; the gaps narrow and the
// pipes come faster as the score grows.
#pragma once
#include <stdio.h>
#include "badge_app.h"

// On the wide picture (badge_set_wide), in LEDs and seconds.
constexpr float FLAP_X = 16;                          // where the droplet flies
constexpr float FLAP_G = 100, FLAP_KICK = 33;         // gravity, and a flap's speed up (it rises some 5.5 LEDs)
constexpr float FLAP_R = 1.7f, FLAP_HIT = 1.2f;       // the droplet's radius as drawn, and as it hits things
constexpr float FLAP_PIPE_W = 5, FLAP_SPACING = 30;   // a pipe's width, and from one pipe to the next
constexpr float FLAP_HALF = 8, FLAP_HALF_MIN = 6.5f;  // half a gap's height at first, and at the narrowest
constexpr float FLAP_SHIFT = 14;                      // the most a gap moves up or down from the last
constexpr float FLAP_SLOW = 16, FLAP_FAST = 26;       // the pipes' speed at first, and at the fastest
constexpr float FLAP_FLOOR = WIDE_H - 1;              // the vat's surface: touching it ends the round
constexpr float FLAP_JERK = 0.7f;                     // g above gravity, along it, that flaps
constexpr float FLAP_WAIT = 0.8f;                     // after a crash, presses don't count yet
constexpr int FLAP_PIPES = 4;

enum : uint8_t { FLAP_TITLE, FLAP_PLAY, FLAP_OVER };

struct FlapPipe {
  float x, y, half;  // left edge; the gap's middle, and half its height
  bool passed;
};

struct FlapApp {
  uint32_t rng;
  uint8_t mode;
  bool motion;     // a jerk flaps too
  bool middle;     // the middle button was down at the last frame
  bool armed;      // the jerk detector has seen the badge calm since its last flap
  bool record;     // the last round beat the best
  float y, vy;     // the droplet
  float down[3];   // gravity: the acceleration smoothed over a second or so
  float t, wait;
  uint16_t score;
  FlapPipe p[FLAP_PIPES];
};

constexpr float FLAP_LIME[3] = {9, 16, 0}, FLAP_STEEL[3] = {3, 4, 7}, FLAP_SHINE[3] = {2, 2, 2},
                FLAP_MOUTH[3] = {6, 7, 10}, FLAP_STEAM[3] = {3, 3, 4}, FLAP_GOO[3] = {1, 4, 0};
constexpr uint8_t FLAP_TEXT[3] = {9, 16, 0}, FLAP_GREY[3] = {5, 5, 5}, FLAP_AMBER[3] = {16, 7, 0};

// Adds a colour times `a` (how much of the LED is covered, times LIGHT) to the LED at (x, y) of the wide picture.
inline void flap_add(BadgeGrb grb, int x, int y, const float rgb[3], float a) {
  if (x < 0 || x >= WIDE_W || y < 0 || y >= WIDE_H || a <= 0) return;
  uint8_t *led = led_pixel(grb, LED_W - 1 - y, x);  // as badge_set_wide; green, red, blue
  const int from[3] = {1, 0, 2};
  for (int c = 0; c < 3; c++) led[c] = (uint8_t)fminf(LED_MAX_LEVEL, led[c] + rgb[from[c]] * a + 0.5f);
}

// A rectangle from (x0, y0) to (x1, y1): LEDs on its edges get the part they cover, so it moves smoothly.
inline void flap_rect(BadgeGrb grb, float x0, float y0, float x1, float y1, const float rgb[3], float light) {
  for (int y = (int)floorf(fmaxf(y0, -1)); y < fminf(y1, WIDE_H); y++)
    for (int x = (int)floorf(fmaxf(x0, -1)); x < fminf(x1, WIDE_W); x++)
      flap_add(grb, x, y, rgb, light * (fminf(x1, x + 1) - fmaxf(x0, x)) * (fminf(y1, y + 1) - fmaxf(y0, y)));
}

// A disc with a soft edge.
inline void flap_disc(BadgeGrb grb, float cx, float cy, float r, const float rgb[3], float light) {
  for (int y = (int)floorf(cy - r); y < cy + r; y++)
    for (int x = (int)floorf(cx - r); x < cx + r; x++)
      flap_add(grb, x, y, rgb, light * fminf(1, fmaxf(0, r + 0.5f - hypotf(x + 0.5f - cx, y + 0.5f - cy))));
}

// The droplet: a glow, a fading trail behind it and a bright core.
inline void flap_droplet(BadgeGrb grb, float x, float y, float vy, float light) {
  flap_disc(grb, x, y, FLAP_R + 1.5f, FLAP_LIME, 0.1f * light);
  flap_disc(grb, x - 2.4f, y - vy * 0.04f, 0.8f, FLAP_LIME, 0.35f * light);
  flap_disc(grb, x, y, FLAP_R, FLAP_LIME, light);
}

inline int flap_text(BadgeGrb grb, int x, int y, const char *s, const uint8_t rgb[3]) {
  for (; *s; s++, x += 4)
    for (int row = 0; row < 5; row++)
      for (int col = 0; col < 3; col++)
        if (badge_glyph(*s) >> 3 * (4 - row) & 4 >> col) badge_set_wide(grb, x + col, y + row, rgb);
  return x;
}

// A pipe after the one furthest right, its gap near that one's.
inline void flap_spawn(FlapApp &a, FlapPipe &p) {
  const FlapPipe *last = &a.p[0];
  for (const FlapPipe &q : a.p)
    if (q.x > last->x) last = &q;
  float half = fmaxf(FLAP_HALF_MIN, FLAP_HALF - a.score * 0.075f);
  float y = last->y + (badge_random(a.rng) * 2 - 1) * FLAP_SHIFT;
  p = {last->x + FLAP_SPACING, fminf(WIDE_H - 3 - half, fmaxf(half + 2, y)), half, false};
}

inline void flap_new(FlapApp &a) {
  a.mode = FLAP_PLAY, a.record = false, a.score = 0, a.y = WIDE_H / 2.f, a.vy = 0;
  a.p[0] = {WIDE_W + 8.f, WIDE_H / 2.f, FLAP_HALF, false};
  for (int i = 1; i < FLAP_PIPES; i++) a.p[i].x = -1e9f;
  for (int i = 1; i < FLAP_PIPES; i++) flap_spawn(a, a.p[i]);
}

inline void flap_play(FlapApp &a, const BadgeFrame &f, bool flap) {
  float dt = f.dt, speed = fminf(FLAP_FAST, FLAP_SLOW + a.score * 0.4f);
  if (flap) a.vy = -FLAP_KICK;
  a.y += a.vy * dt + 0.5f * FLAP_G * dt * dt;
  a.vy += FLAP_G * dt;
  if (a.y < FLAP_R) a.y = FLAP_R, a.vy = fmaxf(a.vy, 0);  // the ceiling
  bool hit = a.y + FLAP_HIT > FLAP_FLOOR;
  for (FlapPipe &p : a.p) {
    p.x -= speed * dt;
    // Its mouths stick out an LED either side; past the gap's edge is pipe.
    hit |= FLAP_X + FLAP_HIT > p.x - 1 && FLAP_X - FLAP_HIT < p.x + FLAP_PIPE_W + 1 && fabsf(a.y - p.y) > p.half - FLAP_HIT;
    if (!p.passed && p.x + FLAP_PIPE_W + 1 < FLAP_X - FLAP_HIT) p.passed = true, a.score++;
  }
  for (FlapPipe &p : a.p)
    if (p.x < -FLAP_PIPE_W - 2) flap_spawn(a, p);
  if (hit) {
    a.mode = FLAP_OVER, a.wait = FLAP_WAIT;
    if (a.score > *f.best) *f.best = a.score, a.record = true;
  }
}

inline void flap_draw_play(const FlapApp &a, float light, BadgeGrb grb) {
  for (const FlapPipe &p : a.p) {
    if (p.x > WIDE_W + 1 || p.x < -FLAP_PIPE_W - 2) continue;
    float top = p.y - p.half, bottom = p.y + p.half;
    flap_rect(grb, p.x, 0, p.x + FLAP_PIPE_W, top - 2, FLAP_STEEL, light);
    flap_rect(grb, p.x, bottom + 2, p.x + FLAP_PIPE_W, FLAP_FLOOR, FLAP_STEEL, light);
    flap_rect(grb, p.x + 1, 0, p.x + 2, top - 2, FLAP_SHINE, light);
    flap_rect(grb, p.x + 1, bottom + 2, p.x + 2, FLAP_FLOOR, FLAP_SHINE, light);
    flap_rect(grb, p.x - 1, top - 2, p.x + FLAP_PIPE_W + 1, top, FLAP_MOUTH, light);
    flap_rect(grb, p.x - 1, bottom, p.x + FLAP_PIPE_W + 1, bottom + 2, FLAP_MOUTH, light);
    // Steam puffing from both mouths, a little, in turn.
    float puff = fmaxf(0, sinf(a.t * 4 + p.y)) * 1.5f;
    flap_rect(grb, p.x + 1, top, p.x + FLAP_PIPE_W - 1, top + puff, FLAP_STEAM, light * 0.6f);
    flap_rect(grb, p.x + 1, bottom - (1.5f - puff), p.x + FLAP_PIPE_W - 1, bottom, FLAP_STEAM, light * 0.6f);
  }
  flap_droplet(grb, FLAP_X, a.y, a.vy, light);
  char n[8];
  uint8_t c[3];
  snprintf(n, sizeof n, "%u", (unsigned)a.score);
  badge_colour(light, FLAP_GREY, c);
  flap_text(grb, (WIDE_W - badge_text_width(n)) / 2, 1, n, c);
}

// The start screen, and after a crash the same with the score: the controls and the best.
inline void flap_draw_menu(const FlapApp &a, const BadgeFrame &f, BadgeGrb grb) {
  uint8_t c[3];
  char n[16];
  auto line = [&](int y, const char *s, const uint8_t rgb[3]) {
    badge_colour(f.light, rgb, c);
    flap_text(grb, (WIDE_W - badge_text_width(s)) / 2, y, s, c);
  };
  if (a.mode == FLAP_TITLE) {
    line(3, "DRIP", FLAP_TEXT);
  } else {
    snprintf(n, sizeof n, "OVER %u", (unsigned)a.score);
    line(3, n, FLAP_AMBER);
  }
  flap_droplet(grb, WIDE_W - 7, 5.5f + 1.5f * sinf(a.t * 4), 6 * cosf(a.t * 4), f.light);
  line(12, "MID:FLAP", FLAP_GREY);
  line(19, a.motion ? "TOP:MOTION ON" : "TOP:MOTION OFF", FLAP_GREY);
  snprintf(n, sizeof n, "BEST %u", (unsigned)*f.best);
  if (!a.record || fmodf(a.t, 0.8f) < 0.55f) line(28, n, a.record ? FLAP_TEXT : FLAP_GREY);
}

inline void flap_app_start(void *state, uint32_t seed) { ((FlapApp *)state)->rng = seed; }

inline void flap_app_frame(void *state, BadgeFrame &f, BadgeGrb grb) {
  FlapApp &a = *(FlapApp *)state;
  a.t += f.dt;
  bool tap = f.held & BADGE_MIDDLE && !a.middle;
  a.middle = f.held & BADGE_MIDDLE;
  // A jerk upward: the acceleration along gravity well above gravity itself, then calm again before the next.
  float g = 0, along = 0;
  for (int c = 0; c < 3; c++) a.down[c] += (f.acc[c] - a.down[c]) * fminf(1, f.dt * 2), g += a.down[c] * a.down[c];
  g = sqrtf(g);
  for (int c = 0; c < 3; c++) along += f.acc[c] * a.down[c];
  along = g > 0.5f ? along / g - g : 0;
  bool jerk = a.armed && along > FLAP_JERK;
  if (jerk) a.armed = false;
  else if (along < FLAP_JERK / 3) a.armed = true;
  bool flap = tap || (a.motion && jerk);
  if (a.mode == FLAP_PLAY) {
    flap_play(a, f, flap);
  } else if ((a.wait -= f.dt) <= 0) {
    if (f.pressed & BADGE_TOP) a.motion = !a.motion;
    if (flap) flap_new(a), a.vy = -FLAP_KICK;
  }
  memset(grb, 0, sizeof(BadgeGrb));
  // The vat of goo along the bottom, rippling.
  for (int x = 0; x < WIDE_W; x++) flap_add(grb, x, WIDE_H - 1, FLAP_GOO, f.light * (1 + 0.6f * sinf(x * 0.7f + a.t * 3)));
  if (a.mode == FLAP_PLAY) flap_draw_play(a, f.light, grb);
  else flap_draw_menu(a, f, grb);
}

constexpr BadgeApp APP_FLAP = {"FLAP", BADGE_PLAY, sizeof(FlapApp), true, flap_app_start, flap_app_frame};
