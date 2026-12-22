// A tower to stack: a block hangs at the top, top and bottom move it left
// and right, and the middle button drops it (as it goes down). The tower
// sways: every level is a damped spring that softens with the load above
// it, and a load that hangs out pulls it over further. Leaning the badge
// leans gravity: keep the tower upright in the world. A gust of wind, which
// streaks show coming, pushes like a lean: lean against it. A level whose
// load leaves its support, the way gravity and wind together point, brings
// everything above it down. The score is the number of blocks placed.
#pragma once
#include <stdio.h>
#include "badge_app.h"

// Heights h are in LEDs up from the top of the pedestal the tower stands on.
constexpr float TOWER_BW = 10, TOWER_BH = 4;     // a block, LEDs wide and high
constexpr float TOWER_MID = LED_W / 2;           // the pedestal's middle
constexpr float TOWER_GROUND = 58;               // the matrix row of h = 0 while the view is at the bottom
constexpr float TOWER_FLOOR = -3;                // the floor beside the pedestal
constexpr float TOWER_HANG_Y = 8;                // the matrix row of the hanging block's top
constexpr float TOWER_VIEW = 34;                 // the tower's top stays this far above the ground row
constexpr float TOWER_MOVE = 16;                 // the hanging block's speed, LEDs a second
constexpr float TOWER_GRAVITY = 120;             // LEDs a second squared, for what falls
constexpr float TOWER_K = 60, TOWER_DAMP = 0.25f;  // a level's spring per block above it, and its damping ratio
constexpr float TOWER_PULL = 1;                  // how hard a load that hangs out pulls its level over, per LED
constexpr float TOWER_PUSH = 20;                 // a level's push sideways for a lean of gravity of 1 (45 degrees)
constexpr float TOWER_WARN = 1.5f, TOWER_RISE = 0.6f, TOWER_HOLD = 1.4f, TOWER_EASE = 0.8f;  // a gust, seconds
constexpr float TOWER_WAIT = 1;                  // seconds of the score before a press starts the next round
constexpr int TOWER_MAX = 99;                    // blocks
constexpr int TOWER_STREAKS = 24;

struct TowerBody {  // a block falling free
  float x, y, vx, vy, a, va;  // middle (x, h), velocity, angle (clockwise) and its rate
  uint8_t colour;
  bool rest;  // come to rest: others land on it
};
struct TowerStreak {  // a streak of wind, on the matrix
  float x, y, v, len;
};

enum : uint8_t { TOWER_PLAY, TOWER_FALL, TOWER_OVER };

struct Tower {
  int n;                         // blocks standing
  float off[TOWER_MAX];          // each block placed against the one below (the first against the pedestal)
  float u[TOWER_MAX], uv[TOWER_MAX];  // and its sway on top of that, LEDs and LEDs a second
  float hang;                    // the hanging block's middle
  bool falling;                  // a dropped block is on its way down
  float fall_x, fall_h, fall_v;  // its middle, bottom and speed
  TowerBody body[TOWER_MAX + 1];
  int bodies;
  TowerStreak streak[TOWER_STREAKS];
  int streaks;
  float next_gust, gust, gust_dir, wind;  // seconds to the next gust, into this one, its way (+1 right), its push as a lean
  float cam;                     // how far the view has come up
  float level0;                  // the badge's lean at the start of the round counts as level
  bool levelled;
  float since;                   // seconds in this mode
  uint16_t score;
  uint32_t rng;
  uint8_t mode, held;
  bool played;
};

inline float tower_random(Tower &t) {  // xorshift32, 0 to 1; the tests' towers are built on its sequence
  t.rng ^= t.rng << 13;
  t.rng ^= t.rng >> 17;
  t.rng ^= t.rng << 5;
  return (t.rng >> 8) / 16777216.0f;
}

// The middle of block i as it stands now.
inline float tower_x(const Tower &t, int i) {
  float x = TOWER_MID;
  for (int j = 0; j <= i; j++) x += t.off[j] + t.u[j];
  return x;
}

// For every level i, how far the load on it (blocks i and up) hangs out of
// the support below (block i - 1, or the pedestal), along gravity: slope is
// the sideways pull of gravity against the downward one.
inline void tower_loads(const Tower &t, float slope, float out[]) {
  float x[TOWER_MAX], above = 0;
  for (int i = 0; i < t.n; i++) x[i] = (i ? x[i - 1] : TOWER_MID) + t.off[i] + t.u[i];
  for (int i = t.n - 1; i >= 0; i--) {
    above += x[i];
    int m = t.n - i;
    out[i] = above / m - (i ? x[i - 1] : TOWER_MID) + slope * m * TOWER_BH / 2;
  }
}

// The lowest level whose load has left its support, or -1.
inline int tower_failing(const Tower &t, float slope = 0) {
  float e[TOWER_MAX];
  tower_loads(t, slope, e);
  for (int i = 0; i < t.n; i++)
    if (fabsf(e[i]) > TOWER_BW / 2) return i;
  return -1;
}

inline void tower_round(Tower &t) {
  t.mode = TOWER_PLAY, t.n = t.bodies = t.streaks = 0, t.score = 0;
  t.falling = t.levelled = false, t.hang = TOWER_MID;
  t.since = t.gust = t.wind = 0, t.next_gust = 6;
}

inline void tower_app_start(void *state, uint32_t seed) {
  Tower &t = *(Tower *)state;
  t.rng = seed | 1;
  tower_round(t);
}

// Everything from level k up falls, toppling the way it hangs out.
inline void tower_topple(Tower &t, int k, float slope) {
  float e[TOWER_MAX];
  tower_loads(t, slope, e);
  float spin = (e[k] > 0 ? 1 : -1) * (1 + tower_random(t)), sway = 0;
  for (int j = 0; j < k; j++) sway += t.uv[j];
  for (int j = k; j < t.n && t.bodies < TOWER_MAX + 1; j++) {
    sway += t.uv[j];
    float r = (j - k + 0.5f) * TOWER_BH;  // above the edge it tips over
    t.body[t.bodies++] = {tower_x(t, j), j * TOWER_BH + TOWER_BH / 2, sway + spin * r * (0.8f + 0.4f * tower_random(t)), 0,
                          0, spin * (0.7f + 0.6f * tower_random(t)), (uint8_t)(j % 4), false};
  }
  t.n = k;
  if (t.mode == TOWER_PLAY) t.mode = TOWER_FALL, t.since = 0;
}

// The tower's sway, one step: each level a spring softened by the load on
// it, pushed by the lean of gravity and the wind (slope, sideways against down).
inline void tower_sway(Tower &t, float slope, float dt) {
  float e[TOWER_MAX];
  tower_loads(t, 0, e);
  for (int i = 0; i < t.n; i++) {
    float k = TOWER_K / (t.n - i), a = -k * t.u[i] - 2 * TOWER_DAMP * sqrtf(k) * t.uv[i] + TOWER_PULL * e[i] + TOWER_PUSH * slope;
    t.uv[i] += a * dt;
    t.u[i] += t.uv[i] * dt;
  }
}

inline void tower_wind(Tower &t, float dt) {
  if (t.gust <= 0 && t.n >= 3 && t.mode == TOWER_PLAY && (t.next_gust -= dt) <= 0) t.gust = 1e-6f, t.gust_dir = tower_random(t) < 0.5f ? -1 : 1;
  float blow = 0;
  if (t.gust > 0) {
    float g = (t.gust += dt) - TOWER_WARN;
    blow = g < 0 ? 0 : g < TOWER_RISE ? g / TOWER_RISE : g < TOWER_RISE + TOWER_HOLD ? 1 : 1 - (g - TOWER_RISE - TOWER_HOLD) / TOWER_EASE;
    if (blow < 0) t.gust = 0, blow = 0, t.next_gust = fmaxf(3.5f, 5 + 5 * tower_random(t) - t.n * 0.1f);
  }
  t.wind = t.gust_dir * blow * fminf(0.06f + 0.012f * t.n, 0.35f) * (1 + 0.25f * sinf(9 * t.gust));  // it flutters
  // Streaks from the side it blows from: a few while it comes, more while it blows.
  if (t.gust > 0 && tower_random(t) < dt * (blow > 0 ? 24 : 12) && t.streaks < TOWER_STREAKS)
    t.streak[t.streaks++] = {t.gust_dir > 0 ? -6.0f : LED_W + 6.0f, 10 + 52 * tower_random(t), t.gust_dir * (35 + 20 * tower_random(t)), 3 + 3 * tower_random(t)};
  for (int i = 0; i < t.streaks; i++) {
    t.streak[i].x += t.streak[i].v * dt;
    if (t.streak[i].x < -10 || t.streak[i].x > LED_W + 10) t.streak[i--] = t.streak[--t.streaks];
  }
}

// Falling blocks: they bounce on the floor, or on blocks come to rest
// there, and come to rest flat on a side; one whose middle is out past the
// edge of the block under it slides off.
inline void tower_bodies(Tower &t, float slope, float dt) {
  for (int i = 0; i < t.bodies; i++) {
    TowerBody &b = t.body[i];
    if (b.rest) continue;
    b.vy -= TOWER_GRAVITY * dt, b.vx += slope * TOWER_GRAVITY * dt;
    b.x += b.vx * dt, b.y += b.vy * dt, b.a += b.va * dt;
    float c = fabsf(cosf(b.a)), s = fabsf(sinf(b.a)), hx = TOWER_BW / 2 * c + TOWER_BH / 2 * s, hy = TOWER_BW / 2 * s + TOWER_BH / 2 * c;
    float ground = TOWER_FLOOR, slide = 0;  // slide: +1 or -1 if its middle is out past the edge under it
    for (int j = 0; j < t.bodies; j++) {
      const TowerBody &o = t.body[j];
      if (!o.rest || o.y > b.y) continue;
      float ox = o.a ? TOWER_BH / 2 : TOWER_BW / 2, oy = o.a ? TOWER_BW / 2 : TOWER_BH / 2;  // at rest it lies or stands
      if (fabsf(o.x - b.x) < ox + hx - 1 && o.y + oy > ground)
        ground = o.y + oy, slide = fabsf(b.x - o.x) < ox ? 0 : b.x > o.x ? 1 : -1;
    }
    if (b.y - hy < ground) {
      b.y = ground + hy;
      b.vy = b.vy < -10 ? -0.3f * b.vy : 0;
      b.vx *= 0.6f, b.va *= 0.5f;
      if (!b.vy && slide) b.vx = 15 * slide, b.va = 3 * slide;  // tips off the edge
      else if (!b.vy) {  // down to stay: flat on its long side or standing on its short one
        b.rest = true;
        b.a = c > s ? 0 : 1.5707963f;
        b.y = ground + (c > s ? TOWER_BH : TOWER_BW) / 2;
      }
    }
  }
}

// A box of colour rgb (LED levels) at matrix (cx, cy), half sizes hw, hh,
// turned clockwise by a, its edges smoothed; its bottom row darker, so stacked blocks part.
inline void tower_box(BadgeGrb grb, float cx, float cy, float hw, float hh, float a, const uint8_t rgb[3]) {
  float c = cosf(a), s = sinf(a), rx = fabsf(hw * c) + fabsf(hh * s) + 1, ry = fabsf(hw * s) + fabsf(hh * c) + 1;
  for (int y = (int)floorf(cy - ry); y <= (int)(cy + ry); y++)
    for (int x = (int)floorf(cx - rx); x <= (int)(cx + rx); x++) {
      if (x < 0 || x >= LED_W || y < 0 || y >= LED_H) continue;
      float dx = x + 0.5f - cx, dy = y + 0.5f - cy, lx = dx * c + dy * s, ly = -dx * s + dy * c;
      float k = badge_clamp(0.5f + fminf(hw - fabsf(lx), hh - fabsf(ly)), 0, 1);
      if (k <= 0) continue;
      k *= ly > hh - 1 ? 0.4f : 1;
      uint8_t *led = led_pixel(grb, x, y);  // green, red, blue
      const int from[3] = {1, 0, 2};
      for (int ch = 0; ch < 3; ch++) led[ch] = (uint8_t)(led[ch] + (rgb[from[ch]] - led[ch]) * k + 0.5f);
    }
}

// Text centred on a dark band.
inline void tower_text(BadgeGrb grb, int x, int y, const char *s, const uint8_t rgb[3], float light) {
  static const uint8_t BLACK[3] = {0, 0, 0};
  int w = badge_text_width(s);
  if (x < 0) x = (LED_W - w) / 2;
  for (int yy = y - 1; yy <= y + 5; yy++)
    for (int xx = x - 1; xx <= x + w; xx++)
      if (xx >= 0 && xx < LED_W && yy >= 0 && yy < LED_H) led_set(grb, xx, yy, BLACK);
  uint8_t c[3];
  badge_colour(light, rgb, c);
  badge_text(grb, x, y, s, c);
}

inline void tower_draw(const Tower &t, const BadgeFrame &f, float slope, BadgeGrb grb) {
  static const uint8_t BLOCK[4][3] = {{6, 12, 0}, {0, 8, 7}, {12, 6, 0}, {8, 2, 9}};  // lime first: the brand's
  static const uint8_t STAR[12][2] = {{3, 5}, {31, 9}, {17, 15}, {8, 24}, {36, 28}, {24, 35}, {5, 41}, {29, 47}, {14, 52}, {38, 57}, {21, 2}, {11, 60}};
  memset(grb, 0, sizeof(BadgeGrb));
  float l = f.light;
  uint8_t rgb[3];
  auto colour = [&](const uint8_t c[3], float k) {  // at the LIGHT setting, k times as bright
    for (int ch = 0; ch < 3; ch++) rgb[ch] = (uint8_t)fminf(c[ch] * k * l + 0.5f, LED_MAX_LEVEL);
    return rgb;
  };
  // Stars far behind, drifting down slowly as the view goes up.
  uint8_t dim[3];
  static const uint8_t STARLIGHT[3] = {1, 1, 2};
  badge_colour(l, STARLIGHT, dim);
  for (auto &s : STAR) {
    int y = (int)(s[1] + t.cam * 0.25f) % LED_H;
    if (y < TOWER_GROUND + t.cam - 1) led_set(grb, s[0], y, dim);
  }
  float y0 = TOWER_GROUND + t.cam;  // the matrix row of h = 0
  static const uint8_t FLOOR[3] = {2, 1, 0}, PEDESTAL[3] = {4, 3, 2}, GUIDE[3] = {2, 2, 2}, STREAK[3] = {4, 5, 7};
  for (int y = (int)(y0 - TOWER_FLOOR); y < LED_H; y++)
    for (int x = 0; x < LED_W; x++) led_set(grb, x, y, colour(FLOOR, 1));
  tower_box(grb, TOWER_MID, y0 - TOWER_FLOOR / 2, TOWER_BW / 2 + 1, -TOWER_FLOOR / 2, 0, colour(PEDESTAL, 1));
  float x = TOWER_MID;
  for (int i = 0; i < t.n; i++) {
    x += t.off[i] + t.u[i];
    tower_box(grb, x, y0 - (i + 0.5f) * TOWER_BH, TOWER_BW / 2, TOWER_BH / 2, 0, colour(BLOCK[i % 4], 1));
  }
  for (int i = 0; i < t.bodies; i++)
    tower_box(grb, t.body[i].x, y0 - t.body[i].y, TOWER_BW / 2, TOWER_BH / 2, t.body[i].a, colour(BLOCK[t.body[i].colour], 1));
  if (t.mode == TOWER_PLAY) {
    float top = y0 - t.n * TOWER_BH - 1;  // where the block would land: a faint line
    for (int gx = (int)(t.hang - TOWER_BW / 2 + 0.5f); gx < (int)(t.hang + TOWER_BW / 2 + 0.5f); gx++)
      if (gx >= 0 && gx < LED_W && top >= 0 && top < LED_H) led_set(grb, gx, (int)top, colour(GUIDE, 1));
    if (t.falling)
      tower_box(grb, t.fall_x, y0 - t.fall_h - TOWER_BH / 2, TOWER_BW / 2, TOWER_BH / 2, 0, colour(BLOCK[t.n % 4], 1));
    else {
      for (int y = 0; y < TOWER_HANG_Y; y++) led_set(grb, (int)t.hang, y, colour(GUIDE, 1));  // the crane's cable
      tower_box(grb, t.hang, TOWER_HANG_Y + TOWER_BH / 2, TOWER_BW / 2, TOWER_BH / 2, 0, colour(BLOCK[t.n % 4], 1));
    }
  }
  if (t.mode == TOWER_PLAY && t.n) {  // a spirit level on the bottom row: how far the most strained level's load hangs out
    static const uint8_t BAR[3] = {1, 1, 1}, CALM[3] = {6, 12, 0}, TENSE[3] = {12, 6, 0}, DANGER[3] = {16, 0, 0};
    float e[TOWER_MAX], worst = 0;
    tower_loads(t, slope, e);
    for (int i = 0; i < t.n; i++) worst = fabsf(e[i]) > fabsf(worst) ? e[i] : worst;
    float k = worst / (TOWER_BW / 2), at = TOWER_MID + 15 * badge_clamp(k, -1, 1);
    for (int x = (int)TOWER_MID - 16; x < (int)TOWER_MID + 16; x++) led_set(grb, x, LED_H - 1, colour(BAR, 1));
    const uint8_t *c = fabsf(k) < 0.5f ? CALM : fabsf(k) < 0.8f ? TENSE : DANGER;
    for (int x = (int)roundf(at) - 1; x <= (int)roundf(at); x++) led_set(grb, x, LED_H - 1, colour(c, 1));
  }
  for (int i = 0; i < t.streaks; i++)  // brightest at the head
    for (int k = 0; k < (int)t.streak[i].len; k++) {
      int sx = (int)(t.streak[i].x - (t.streak[i].v > 0 ? k : -k)), sy = (int)t.streak[i].y;
      if (sx >= 0 && sx < LED_W) led_set(grb, sx, sy, colour(STREAK, 1 - k / t.streak[i].len));
    }
}

inline void tower_app_frame(void *state, BadgeFrame &f, BadgeGrb grb) {
  static const uint8_t LIME[3] = {9, 16, 0}, GREY[3] = {5, 5, 5}, WHITE[3] = {10, 10, 10};
  Tower &t = *(Tower *)state;
  float dt = f.dt;
  bool drop = f.held & ~t.held & BADGE_MIDDLE;  // at once as it goes down
  t.held = f.held;
  t.since += dt;
  if (!t.levelled) t.level0 = f.acc[0], t.levelled = true;
  tower_wind(t, dt);
  float slope = badge_clamp((f.acc[0] - t.level0) / fmaxf(f.acc[1], 0.4f), -1.5f, 1.5f) + t.wind;  // sideways pull against down

  if (t.mode == TOWER_OVER && f.pressed && t.since > TOWER_WAIT) {
    tower_round(t);
  } else if (t.mode == TOWER_PLAY) {
    t.hang = badge_clamp(t.hang + ((f.held & BADGE_BOTTOM ? 1 : 0) - (f.held & BADGE_TOP ? 1 : 0)) * TOWER_MOVE * dt,
                         TOWER_BW / 2, LED_W - TOWER_BW / 2);
    if (drop && !t.falling) t.falling = true, t.fall_x = t.hang, t.fall_v = 0, t.fall_h = TOWER_GROUND + t.cam - TOWER_HANG_Y - TOWER_BH;
    if (t.falling) {
      t.fall_v += TOWER_GRAVITY * dt;
      t.fall_h -= t.fall_v * dt;
      float top = t.n * TOWER_BH, under = t.n ? tower_x(t, t.n - 1) : TOWER_MID;
      if (t.fall_h <= top && fabsf(t.fall_x - under) < TOWER_BW && t.n < TOWER_MAX) {  // lands
        t.falling = false;
        t.off[t.n] = t.fall_x - under, t.u[t.n] = t.uv[t.n] = 0;
        t.n++;
        if (tower_failing(t, slope) == t.n - 1) tower_topple(t, t.n - 1, slope);
        else t.score = (uint16_t)t.n;
      } else if (t.fall_h < TOWER_FLOOR) {  // missed: it falls past
        t.falling = false;
        t.body[t.bodies++] = {t.fall_x, TOWER_FLOOR + TOWER_BH / 2, 0, -t.fall_v, 0, 0, (uint8_t)(t.n % 4), false};
        t.mode = TOWER_FALL, t.since = 0;
      }
    }
  }
  tower_sway(t, slope, dt);
  int k = tower_failing(t, slope);
  if (k >= 0) tower_topple(t, k, slope);
  tower_bodies(t, slope, dt);
  if (t.mode == TOWER_FALL && t.since > 3) t.mode = TOWER_OVER, t.since = 0, t.played = true;
  if (t.mode == TOWER_OVER && t.score > *f.best) *f.best = t.score;
  float cam_to = t.mode == TOWER_PLAY ? fmaxf(0, t.n * TOWER_BH - TOWER_VIEW) : 0;
  t.cam += (cam_to - t.cam) * fminf(2 * dt, 1);

  tower_draw(t, f, slope, grb);
  char line[16];
  if (t.mode == TOWER_OVER) {
    snprintf(line, sizeof line, "%d", t.score);
    tower_text(grb, -1, 14, line, LIME, f.light);
    snprintf(line, sizeof line, "BEST %d", *f.best);
    tower_text(grb, -1, 21, line, GREY, f.light);
    return;
  }
  if (t.mode == TOWER_PLAY && !t.played && !t.n) tower_text(grb, -1, 24, "TOWER", LIME, f.light);
  snprintf(line, sizeof line, "%d", t.score);
  tower_text(grb, 1, 1, line, WHITE, f.light);
}

constexpr BadgeApp APP_TOWER = {"TOWER", BADGE_PLAY, sizeof(Tower), true, tower_app_start, tower_app_frame};
