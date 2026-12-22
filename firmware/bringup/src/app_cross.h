// A lane crosser on the Bilu-Factory floor: a goo blob hops from the bottom
// to the four pods at the top, over lanes of carts, forklifts and a tugger
// train, then across a river of goo on drifting crates and conveyor belts
// that carry it along. The middle button hops forward the moment it goes
// down; top and bottom hop left and right. Traffic, the goo, a full pod, the
// pods' walls and the clock each cost a blob. Fill all four pods for the
// next level, which runs faster. Points: 10 for every row gained on a trip,
// 50 for a pod and 10 for every second left on the clock.
#pragma once
#include <stdio.h>
#include "badge_app.h"

// Rows go up from the start (0) to the pods (10), each CROSS_LANE LEDs high.
constexpr int CROSS_ROWS = 11, CROSS_LANE = 5, CROSS_TOP = 7;  // the pods' row starts at this y
constexpr int CROSS_PODS = 4, CROSS_LIVES = 3;
constexpr float CROSS_HOP = 5;          // a hop sideways, in LEDs
constexpr float CROSS_START = 20;       // where a blob sets off; pods are in the middle of each ten LEDs
constexpr float CROSS_HIT = 1.5f;       // half the blob's width as traffic hits it
constexpr float CROSS_GRIP = 1;         // how far past a crate's or belt's end the blob's middle still rides
constexpr float CROSS_POD = 3;          // how far from a pod's middle the blob still gets in
constexpr float CROSS_TIME = 30;        // seconds for a trip
constexpr float CROSS_HOP_S = 0.1f;     // a hop as drawn
constexpr float CROSS_END_S = 1;        // a lost blob as drawn, before the next sets off
constexpr float CROSS_BANNER_S = 1.5f;  // the level's number shown on the middle walkway
constexpr float CROSS_WAIT = 0.8f;      // after the last blob, presses don't count yet

enum : uint8_t { CROSS_FLOOR, CROSS_CART, CROSS_FORK, CROSS_TRAIN, CROSS_CRATE, CROSS_BELT, CROSS_PODROW };

// A row: its things repeat every `period` LEDs (longer than the picture and a thing, so none shows twice).
struct CrossLane {
  uint8_t kind;
  float speed;          // LEDs a second at level 1, + to the right
  uint8_t len, period;  // each thing's length
  uint8_t n, at[6];     // how many things, and where each starts in the period
};
constexpr CrossLane CROSS_LANES[CROSS_ROWS] = {
    {CROSS_FLOOR, 0, 0, 0, 0, {}},
    {CROSS_CART, -8, 4, 48, 3, {0, 16, 32}},
    {CROSS_FORK, 7, 6, 52, 3, {0, 17, 34}},
    {CROSS_CART, -13, 4, 60, 4, {0, 8, 30, 38}},
    {CROSS_TRAIN, 18, 13, 64, 1, {0}},
    {CROSS_FLOOR, 0, 0, 0, 0, {}},
    {CROSS_CRATE, -8, 5, 56, 4, {0, 6, 28, 34}},
    {CROSS_BELT, 6, 14, 60, 2, {0, 30}},
    {CROSS_CRATE, -11, 5, 64, 6, {0, 6, 12, 32, 38, 44}},
    {CROSS_BELT, 9, 10, 54, 2, {0, 27}},
    {CROSS_PODROW, 0, 0, 0, 0, {}},
};

enum : uint8_t { CROSS_TITLE, CROSS_PLAY, CROSS_OVER };
enum : uint8_t { CROSS_SPLAT, CROSS_SINK };  // how a blob was lost: run over or hit a wall, or into the goo or out of time

struct CrossApp {
  uint32_t rng;
  uint8_t mode, row, far, lives, level, pods, cause;  // far: the furthest row on this trip; pods: one bit for each full pod
  bool middle, record;  // the middle button was down at the last frame; the last game beat the best
  float x;              // the blob's middle across
  float fx, fy, hop;    // a hop's start as drawn, from where it lands; hop goes from 1 to 0 as it is drawn
  float left;           // seconds left for this trip
  float end;            // over 0 while a lost blob is drawn
  float banner;         // over 0 while the level's number shows
  float t, wait;
  int score;
  float phase[CROSS_ROWS];  // how far each row's things have moved, 0 to its period
};

constexpr float CROSS_LIME[3] = {9, 16, 0}, CROSS_TAPE[3] = {2, 1, 0}, CROSS_MARK[3] = {1, 1, 1},
                CROSS_GOO[3] = {1, 3, 0}, CROSS_WALL[3] = {2, 2, 3}, CROSS_POD_C[3] = {1, 2, 0},
                CROSS_CART_C[3] = {1, 5, 8}, CROSS_ROOF[3] = {1, 2, 4}, CROSS_LAMP[3] = {7, 8, 5},
                CROSS_FORK_C[3] = {12, 7, 0}, CROSS_GUARD[3] = {4, 2, 0}, CROSS_IRON[3] = {4, 4, 5},
                CROSS_TRAIN_C[3] = {9, 1, 1}, CROSS_NOSE[3] = {12, 5, 2}, CROSS_LINK[3] = {2, 2, 2},
                CROSS_CRATE_C[3] = {5, 2, 0}, CROSS_PLANK[3] = {8, 4, 0}, CROSS_BELT_C[3] = {3, 4, 7},
                CROSS_ROLL[3] = {6, 4, 0}, CROSS_LATE[3] = {12, 6, 0}, CROSS_RED[3] = {14, 0, 0};
constexpr uint8_t CROSS_TEXT[3] = {9, 16, 0}, CROSS_GREY[3] = {5, 5, 5}, CROSS_AMBER[3] = {16, 7, 0};

inline float cross_pace(int level) { return fminf(2.5f, 1 + 0.25f * (level - 1)); }
inline float cross_y(int row) { return CROSS_TOP + (CROSS_ROWS - 1 - row) * CROSS_LANE; }  // a row's top edge

// Whether a thing in `row` covers some of x - h to x + h.
inline bool cross_touch(const CrossApp &a, int row, float x, float h) {
  const CrossLane &l = CROSS_LANES[row];
  for (int i = 0; i < l.n; i++) {
    float s = fmodf(l.at[i] + a.phase[row], l.period);
    if ((x + h > s && x - h < s + l.len) || (x + h > s - l.period && x - h < s - l.period + l.len)) return true;
  }
  return false;
}

// Adds a colour times `a` (how much of the LED is covered, times LIGHT) to the LED at (x, y).
inline void cross_add(BadgeGrb grb, int x, int y, const float rgb[3], float a) {
  if (x < 0 || x >= LED_W || y < 0 || y >= LED_H || a <= 0) return;
  uint8_t *led = led_pixel(grb, x, y);  // green, red, blue
  const int from[3] = {1, 0, 2};
  for (int c = 0; c < 3; c++) led[c] = (uint8_t)fminf(LED_MAX_LEVEL, led[c] + rgb[from[c]] * a + 0.5f);
}

// A rectangle from (x0, y0) to (x1, y1): LEDs on its edges get the part they cover, so it moves smoothly.
inline void cross_rect(BadgeGrb grb, float x0, float y0, float x1, float y1, const float rgb[3], float light) {
  for (int y = (int)floorf(fmaxf(y0, 0)); y < fminf(y1, LED_H); y++)
    for (int x = (int)floorf(fmaxf(x0, -1)); x < fminf(x1, LED_W); x++)
      cross_add(grb, x, y, rgb, light * (fminf(x1, x + 1) - fmaxf(x0, x)) * (fminf(y1, y + 1) - fmaxf(y0, y)));
}

inline void cross_disc(BadgeGrb grb, float cx, float cy, float r, const float rgb[3], float light) {
  for (int y = (int)floorf(cy - r); y < cy + r; y++)
    for (int x = (int)floorf(cx - r); x < cx + r; x++)
      cross_add(grb, x, y, rgb, light * badge_clamp(r + 0.5f - hypotf(x + 0.5f - cx, y + 0.5f - cy), 0, 1));
}

// The blob: a soft ellipse, `s` times its size, and two dark eyes while it is big enough to have them.
// It is painted over what is under it (each LED goes the part it covers of the way to lime), so it shows on a crate or a belt.
inline void cross_blob(BadgeGrb grb, float cx, float cy, float s, float light) {
  float rx = 2.2f * s, ry = 1.7f * s;
  for (int y = (int)floorf(cy - ry); y < cy + ry; y++)
    for (int x = (int)floorf(cx - rx); x < cx + rx; x++) {
      float dx = (x + 0.5f - cx) / rx, dy = (y + 0.5f - cy) / ry;
      float a = badge_clamp((1 - sqrtf(dx * dx + dy * dy)) * fminf(rx, ry) + 0.5f, 0, 1);
      if (x < 0 || x >= LED_W || y < 0 || y >= LED_H || a <= 0) continue;
      uint8_t *led = led_pixel(grb, x, y);  // green, red, blue
      const int from[3] = {1, 0, 2};
      for (int c = 0; c < 3; c++) led[c] = (uint8_t)fminf(LED_MAX_LEVEL, led[c] + (CROSS_LIME[from[c]] * light - led[c]) * a + 0.5f);
    }
  int ey = (int)floorf(cy - 0.4f);
  for (int side = -1; side <= 1 && s > 0.8f && ey >= 0 && ey < LED_H; side += 2) {
    int ex = (int)floorf(cx + side * 1.5f);
    if (ex < 0 || ex >= LED_W) continue;
    uint8_t *eye = led_pixel(grb, ex, ey);
    eye[0] = eye[0] ? 1 : 0, eye[1] = eye[2] = 0;
  }
}

// One thing of a row: `s` its left end, `y` the row's top. Drawn heading right, mirrored when it heads left.
inline void cross_thing(BadgeGrb grb, const CrossLane &l, float s, float y, float light) {
  float len = l.len;
  bool right = l.speed > 0;
  auto box = [&](float u0, float u1, float v0, float v1, const float rgb[3]) {  // u from its back to its front
    if (right) cross_rect(grb, s + u0, y + v0, s + u1, y + v1, rgb, light);
    else cross_rect(grb, s + len - u1, y + v0, s + len - u0, y + v1, rgb, light);
  };
  switch (l.kind) {
    case CROSS_CART:  // a roof, a body and a lamp in front
      box(1, 3, 1, 2, CROSS_ROOF), box(0, 3, 2, 4, CROSS_CART_C), box(3, 4, 2, 4, CROSS_LAMP);
      break;
    case CROSS_FORK:  // a guard over the driver, the body, the mast and the forks in front
      box(0, 3, 1, 2, CROSS_GUARD), box(0, 3, 2, 4, CROSS_FORK_C), box(3, 4, 1, 4, CROSS_IRON), box(4, 6, 3, 4, CROSS_IRON);
      break;
    case CROSS_TRAIN:  // three wagons on links, the front one with a bright nose
      for (int w = 0; w < 3; w++) box(5 * w, 5 * w + 3, 1, 4, CROSS_TRAIN_C);
      box(3, 5, 3, 4, CROSS_LINK), box(8, 10, 3, 4, CROSS_LINK), box(12, 13, 1, 4, CROSS_NOSE);
      break;
    case CROSS_CRATE:  // planks at both ends
      box(0, len, 1, 4, CROSS_CRATE_C), box(0, 1, 1, 4, CROSS_PLANK), box(len - 1, len, 1, 4, CROSS_PLANK);
      break;
    case CROSS_BELT:  // two edges, rollers between
      box(0, len, 1, 2, CROSS_BELT_C), box(0, len, 3, 4, CROSS_BELT_C);
      for (int u = 1; u < len - 1; u += 3) box(u, u + 1, 2, 3, CROSS_ROLL);
      break;
  }
}

// A row at `y`: its floor, the goo or the pods' wall, and its things.
inline void cross_lane(BadgeGrb grb, const CrossApp &a, int row, float y, float light) {
  const CrossLane &l = CROSS_LANES[row];
  int top = (int)y;
  if (l.kind == CROSS_FLOOR) {  // a walkway between hazard tape
    for (int x = 0; x < LED_W; x += 4) cross_rect(grb, x, y, x + 2, y + 1, CROSS_TAPE, light), cross_rect(grb, x + 2, y + 4, x + 4, y + 5, CROSS_TAPE, light);
  } else if (l.kind == CROSS_PODROW) {  // a wall with four pods in it, the empty ones glowing at the back
    for (int i = 0; i <= CROSS_PODS; i++) cross_rect(grb, fmaxf(0, 10 * i - 2), y, fminf(LED_W, 10 * i + 2), y + CROSS_LANE, CROSS_WALL, light);
    for (int i = 0; i < CROSS_PODS; i++) {
      if (a.pods >> i & 1) cross_blob(grb, 10 * i + 5, y + 2.5f, 1, light);
      else cross_rect(grb, 10 * i + 3, y, 10 * i + 7, y + 1, CROSS_POD_C, light * (1.5f + sinf(a.t * 4 + i)));
    }
  } else if (l.kind >= CROSS_CRATE) {  // goo, its ripples drifting
    for (int v = 0; v < CROSS_LANE; v++)
      for (int x = 0; x < LED_W; x++) {
        int y = top + v;
        float w = sinf(x * 0.45f - a.t * 1.8f + y * 2.4f) * sinf(x * 0.21f + a.t * 0.9f - y * 1.3f);
        cross_add(grb, x, y, CROSS_GOO, light * (w > 0.45f ? 1.4f : 0.6f));
      }
  } else if (CROSS_LANES[row + 1].kind != CROSS_FLOOR) {  // dashes between lanes of traffic
    for (int x = 1; x < LED_W; x += 5) cross_rect(grb, x, y, x + 2, y + 1, CROSS_MARK, light);
  }
  for (int i = 0; i < l.n; i++) {
    float s = fmodf(l.at[i] + a.phase[row], l.period);
    cross_thing(grb, l, s, y, light);
    if (s + l.len > l.period) cross_thing(grb, l, s - l.period, y, light);
  }
}

inline void cross_set_off(CrossApp &a) {
  a.row = a.far = 0, a.x = CROSS_START, a.hop = 0, a.left = CROSS_TIME;
}

inline void cross_new(CrossApp &a) {
  a.mode = CROSS_PLAY, a.record = false, a.score = 0, a.lives = CROSS_LIVES, a.level = 1, a.pods = 0, a.end = 0;
  a.banner = CROSS_BANNER_S;
  for (int r = 0; r < CROSS_ROWS; r++) a.phase[r] = CROSS_LANES[r].period * badge_random(a.rng);
  cross_set_off(a);
}

inline void cross_lose(CrossApp &a, uint8_t cause) { a.end = CROSS_END_S, a.cause = cause, a.lives--; }

// A hop forward (up) or sideways (side -1 or 1). The drawing slides from where the blob was drawn.
inline void cross_hop(CrossApp &a, int up, int side) {
  float e = a.hop * a.hop, was_x = a.x + a.fx * e, was_y = cross_y(a.row) + a.fy * e;
  a.row += up;
  if (side) a.x = badge_clamp(a.x + side * CROSS_HOP, fminf(a.x, 2), fmaxf(a.x, LED_W - 2));
  a.fx = was_x - a.x, a.fy = was_y - cross_y(a.row), a.hop = 1;
  if (a.row > a.far) a.far = a.row, a.score += 10;
  if (a.row < CROSS_ROWS - 1) return;
  int pod = (int)badge_clamp(floorf(a.x / 10), 0, CROSS_PODS - 1);
  if (fabsf(a.x - (10 * pod + 5)) > CROSS_POD || a.pods >> pod & 1) return cross_lose(a, CROSS_SPLAT);
  a.pods |= 1 << pod, a.score += 50 + 10 * (int)a.left;
  if (a.pods == (1 << CROSS_PODS) - 1) a.pods = 0, a.level++, a.banner = CROSS_BANNER_S;
  cross_set_off(a);
}

// One frame of the game without drawing: the rows move, the blob hops, rides and is lost.
inline void cross_step(CrossApp &a, const BadgeFrame &f, bool tap) {
  float dt = f.dt, pace = a.mode == CROSS_PLAY ? cross_pace(a.level) : 1;
  for (int r = 0; r < CROSS_ROWS; r++) {
    const CrossLane &l = CROSS_LANES[r];
    if (l.n) a.phase[r] = fmodf(a.phase[r] + l.speed * pace * dt + l.period, l.period);
  }
  if (a.mode != CROSS_PLAY) {
    if ((a.wait -= dt) <= 0 && (tap || f.pressed & (BADGE_TOP | BADGE_BOTTOM))) cross_new(a);
    return;
  }
  a.banner -= dt, a.hop = fmaxf(0, a.hop - dt / CROSS_HOP_S);
  if (a.end > 0) {
    if ((a.end -= dt) > 0) return;
    if (a.lives) return cross_set_off(a);
    a.mode = CROSS_OVER, a.wait = CROSS_WAIT;
    uint16_t score = a.score > 65535 ? 65535 : (uint16_t)a.score;
    if (score > *f.best) *f.best = score, a.record = true;
    return;
  }
  if (tap) cross_hop(a, 1, 0);
  if (f.pressed & BADGE_TOP && a.end <= 0) cross_hop(a, 0, -1);
  if (f.pressed & BADGE_BOTTOM && a.end <= 0) cross_hop(a, 0, 1);
  if (a.end > 0) return;
  const CrossLane &l = CROSS_LANES[a.row];
  bool goo = l.kind == CROSS_CRATE || l.kind == CROSS_BELT;
  if (goo) a.x += l.speed * pace * dt;  // riding
  a.left -= dt;
  if (l.n && !goo && cross_touch(a, a.row, a.x, CROSS_HIT)) cross_lose(a, CROSS_SPLAT);
  else if ((goo && !cross_touch(a, a.row, a.x, CROSS_GRIP)) || a.x < 0 || a.x > LED_W || a.left <= 0) cross_lose(a, CROSS_SINK);
}

inline void cross_draw_play(const CrossApp &a, float light, BadgeGrb grb) {
  for (int r = 0; r < CROSS_ROWS; r++)
    if (r != CROSS_ROWS / 2 || a.banner <= 0) cross_lane(grb, a, r, cross_y(r), light);
  float e = a.hop * a.hop, x = a.x + a.fx * e, y = cross_y(a.row) + a.fy * e + 2.5f;
  if (a.end <= 0) {
    cross_blob(grb, x, y, 1 + 0.25f * sinf(3.14159f * a.hop), light);
  } else if (a.cause == CROSS_SPLAT) {  // droplets flying apart
    float p = 1 - a.end / CROSS_END_S, out = 6 * (1 - (1 - p) * (1 - p));
    for (int i = 0; i < 6; i++)
      cross_disc(grb, x + out * cosf(i * 1.047f + 0.5f), y + 0.7f * out * sinf(i * 1.047f + 0.5f), 0.7f, CROSS_LIME, light * (1 - p));
  } else {  // shrinking, a ring of ripples spreading
    float p = 1 - a.end / CROSS_END_S;
    cross_blob(grb, x, y, fmaxf(0, 1 - 1.6f * p), light);
    for (int i = 0; i < 10; i++)
      cross_disc(grb, x + (1 + 4 * p) * cosf(i * 0.628f), y + (1 + 2 * p) * sinf(i * 0.628f), 0.5f, CROSS_LIME, 0.5f * light * (1 - p));
  }
  uint8_t c[3];
  char n[16];
  badge_colour(light, CROSS_GREY, c);
  snprintf(n, sizeof n, "%d", a.score);
  badge_text(grb, 1, 1, n, c);
  for (int i = 0; i < a.lives; i++) cross_rect(grb, LED_W - 3 - 3 * i, 2, LED_W - 1 - 3 * i, 4, CROSS_LIME, light);
  if (a.banner > 0) {
    snprintf(n, sizeof n, "LEVEL %d", a.level);
    badge_colour(light, CROSS_TEXT, c);
    badge_text(grb, (LED_W - badge_text_width(n)) / 2, (int)cross_y(CROSS_ROWS / 2), n, c);
  }
  // The clock along the bottom edge: amber in its last ten seconds, red and blinking in its last five.
  bool hurry = a.left < 5;
  const float *clock = hurry ? CROSS_RED : a.left < 10 ? CROSS_LATE : CROSS_LIME;
  if (!hurry || fmodf(a.t, 0.5f) < 0.3f) cross_rect(grb, 0, LED_H - 1, LED_W * fmaxf(0, a.left) / CROSS_TIME, LED_H, clock, light * 0.5f);
}

// The start screen, and after the last blob the same with the score: a road and the goo, the controls and the best.
inline void cross_draw_menu(const CrossApp &a, const BadgeFrame &f, BadgeGrb grb) {
  uint8_t c[3];
  char n[16];
  auto line = [&](int y, const char *s, const uint8_t rgb[3]) {
    badge_colour(f.light, rgb, c);
    badge_text(grb, (LED_W - badge_text_width(s)) / 2, y, s, c);
  };
  if (a.mode == CROSS_TITLE) {
    line(3, "CROSS", CROSS_TEXT);
  } else {
    snprintf(n, sizeof n, "%d", a.score);
    line(3, "OVER", CROSS_AMBER), line(10, n, CROSS_TEXT);
  }
  cross_lane(grb, a, 2, 17, f.light);
  cross_lane(grb, a, 9, 22, f.light);
  float phase = fmodf(a.t, 1.2f) / 1.2f;  // the blob hopping on the spot
  cross_blob(grb, LED_W / 2, 32.5f - 6 * fmaxf(0, sinf(phase * 6.2832f)), 1, f.light);
  line(42, "MID:HOP", CROSS_GREY);
  line(49, "T/B:SIDE", CROSS_GREY);
  snprintf(n, sizeof n, "BEST %u", (unsigned)*f.best);
  if (!a.record || fmodf(a.t, 0.8f) < 0.55f) line(57, n, a.record ? CROSS_TEXT : CROSS_GREY);
}

inline void cross_app_start(void *state, uint32_t seed) { ((CrossApp *)state)->rng = seed; }

inline void cross_app_frame(void *state, BadgeFrame &f, BadgeGrb grb) {
  CrossApp &a = *(CrossApp *)state;
  a.t += f.dt;
  bool tap = f.held & BADGE_MIDDLE && !a.middle;
  a.middle = f.held & BADGE_MIDDLE;
  cross_step(a, f, tap);
  memset(grb, 0, sizeof(BadgeGrb));
  if (a.mode == CROSS_PLAY) cross_draw_play(a, f.light, grb);
  else cross_draw_menu(a, f, grb);
}

constexpr BadgeApp APP_CROSS = {"CROSS", BADGE_PLAY, sizeof(CrossApp), true, cross_app_start, cross_app_frame};
