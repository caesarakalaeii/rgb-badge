// A vertical jumper: a little goo blob climbs the Bilu-Factory, bouncing by
// itself from pipe to pipe. Tilt steers, or the top and bottom buttons; the
// sides wrap round. Belts move, rusty pipes break, steam vents launch, and
// the higher it gets the wider the gaps and the narrower the pipes. The
// score is the height climbed, in LEDs. On the start screen the middle
// button switches between tilt and buttons, top or bottom starts.
#pragma once
#include <stdio.h>
#include "badge_app.h"

// In LEDs and seconds. Heights go up from the start pipe.
constexpr float JUMP_G = 200, JUMP_V = 90, JUMP_VENT_V = 135;     // gravity, a bounce (20 LEDs high), a vent's launch
constexpr float JUMP_RUN = 40;                                    // sideways at full steer
constexpr float JUMP_TILT_FULL = 0.35f, JUMP_TILT_DEAD = 0.05f;  // roll in radians for full steer, and for none
constexpr float JUMP_FLAT = 0.9f;                                // lying flatter than this (acc z in g), tilt doesn't steer
constexpr float JUMP_GAP_MIN = 7, JUMP_GAP_MAX = 17;              // between solid pipes, always under a bounce
constexpr float JUMP_HARD = 4000;                                 // from this height on it is as hard as it gets
constexpr float JUMP_FOLLOW = 36;                                 // the blob stays at most this high above the bottom
constexpr float JUMP_WAIT = 0.8f;                                 // after a fall, presses don't count yet
constexpr int JUMP_PLATFORMS = 20;

enum : uint8_t { JUMP_TITLE, JUMP_PLAY, JUMP_OVER };
enum : uint8_t { JUMP_PIPE, JUMP_BELT, JUMP_RUST };  // still, moving, breaking

struct JumpPlatform {
  float x, w, h, vx;  // left edge, width, the height of its top; belts move
  float age;          // since it was made, broke, or its vent blew
  uint8_t kind;
  bool vent, broken;
};

struct JumpApp {
  uint32_t rng;
  uint8_t mode;
  bool buttons;        // steered by the buttons only
  bool record;         // the last round beat the best
  float x, h, vx, vy;  // the blob's bottom middle
  float squash;        // 1 on landing, back to 0 soon after
  float cam;           // the height at the bottom edge of the picture
  float top;           // the highest solid pipe so far
  float roll[2];       // acc x and y, smoothed
  float t, wait;
  int score;
  JumpPlatform p[JUMP_PLATFORMS];
};

constexpr float JUMP_LIME[3] = {9, 16, 0}, JUMP_STEEL[3] = {3, 4, 7}, JUMP_CAP[3] = {3, 3, 3},
                JUMP_BELT_C[3] = {8, 6, 0}, JUMP_RUST_C[3] = {8, 1, 0}, JUMP_VENT_C[3] = {1, 8, 9},
                JUMP_STEAM[3] = {4, 5, 6}, JUMP_WALL[3] = {1, 1, 1};
constexpr uint8_t JUMP_TEXT[3] = {9, 16, 0}, JUMP_GREY[3] = {5, 5, 5}, JUMP_AMBER[3] = {16, 7, 0};

// Adds a colour times `a` (how much of the LED is covered, times LIGHT) to the LED at (x, y). x wraps round like the playfield.
inline void jump_add(BadgeGrb grb, int x, int y, const float rgb[3], float a) {
  if (y < 0 || y >= LED_H || a <= 0) return;
  uint8_t *led = led_pixel(grb, (x % LED_W + LED_W) % LED_W, y);  // green, red, blue
  const int from[3] = {1, 0, 2};
  for (int c = 0; c < 3; c++) led[c] = (uint8_t)fminf(LED_MAX_LEVEL, led[c] + rgb[from[c]] * a + 0.5f);
}

// A rectangle from (x0, y0) to (x1, y1) in LEDs: LEDs on its edges get the part they cover, so it moves smoothly.
inline void jump_rect(BadgeGrb grb, float x0, float y0, float x1, float y1, const float rgb[3], float light) {
  for (int y = (int)floorf(fmaxf(y0, -1)); y < fminf(y1, LED_H); y++)
    for (int x = (int)floorf(x0); x < x1; x++)
      jump_add(grb, x, y, rgb, light * (fminf(x1, x + 1) - fmaxf(x0, x)) * (fminf(y1, y + 1) - fmaxf(y0, y)));
}

// The blob: an ellipse with soft edges, sitting on `bottom`, squashed on landing and stretched by speed.
inline void jump_blob(BadgeGrb grb, float cx, float bottom, float vy, float squash, float light) {
  float stretch = fminf(fabsf(vy) / JUMP_V, 1.5f) * 0.15f;
  float rx = 2.2f * (1 + 0.3f * squash - stretch), ry = 1.7f * (1 - 0.35f * squash + stretch), cy = bottom - ry;
  for (int y = (int)floorf(cy - ry); y < cy + ry; y++)
    for (int x = (int)floorf(cx - rx); x < cx + rx; x++) {
      float dx = (x + 0.5f - cx) / rx, dy = (y + 0.5f - cy) / ry;
      jump_add(grb, x, y, JUMP_LIME, light * fminf(1, fmaxf(0, (1 - sqrtf(dx * dx + dy * dy)) * fminf(rx, ry) + 0.5f)));
    }
  int ey = (int)floorf(cy - 0.4f);
  for (int side = -1; side <= 1 && ey >= 0 && ey < LED_H; side += 2) {  // two dark eyes
    uint8_t *eye = led_pixel(grb, ((int)floorf(cx + side) % LED_W + LED_W) % LED_W, ey);
    eye[0] = eye[0] ? 1 : 0, eye[1] = eye[2] = 0;
  }
}

// A new platform above the highest: a solid one a gap higher, or now and then a breaking one in that gap.
inline void jump_spawn(JumpApp &a, JumpPlatform &p) {
  float hard = fminf(a.top / JUMP_HARD, 1);
  p = {};
  p.w = 9 - floorf(3.99f * hard * badge_random(a.rng));
  p.x = floorf(badge_random(a.rng) * (LED_W - p.w + 1));
  if (badge_random(a.rng) < 0.1f + 0.2f * hard) {
    p.kind = JUMP_RUST, p.h = a.top + 2 + (JUMP_GAP_MIN - 3) * badge_random(a.rng);
    return;
  }
  p.h = a.top += JUMP_GAP_MIN + (JUMP_GAP_MAX - JUMP_GAP_MIN - 3) * hard + 3 * badge_random(a.rng);
  if (badge_random(a.rng) < 0.1f + 0.4f * hard) p.kind = JUMP_BELT, p.vx = (badge_random(a.rng) < 0.5f ? -8 : 8) * (1 + 2 * hard);
  else p.vent = badge_random(a.rng) < 0.08f;
}

inline void jump_new(JumpApp &a) {
  a.mode = JUMP_PLAY, a.record = false;
  a.x = LED_W / 2, a.h = 0, a.vx = 0, a.vy = JUMP_V, a.squash = 0, a.cam = -8, a.top = 0, a.score = 0;
  a.p[0] = {LED_W / 2 - 5, 10, 0, 0, 0, JUMP_PIPE, false, false};
  for (int i = 1; i < JUMP_PLATFORMS; i++) jump_spawn(a, a.p[i]);
}

inline void jump_play(JumpApp &a, const BadgeFrame &f) {
  float dt = f.dt;
  // A button held steers; otherwise the badge's roll, unless it lies flat or the buttons are chosen.
  float steer = (f.held & BADGE_BOTTOM ? 1.f : 0.f) - (f.held & BADGE_TOP ? 1.f : 0.f);
  if (!steer && !a.buttons && fabsf(f.acc[2]) < JUMP_FLAT) {
    float roll = atan2f(a.roll[0], a.roll[1]), past = fmaxf(0, fabsf(roll) - JUMP_TILT_DEAD);
    steer = copysignf(fminf(1, past / (JUMP_TILT_FULL - JUMP_TILT_DEAD)), roll);
  }
  a.vx += (steer * JUMP_RUN - a.vx) * fminf(1, dt * 12);
  a.x = fmodf(a.x + a.vx * dt + LED_W, LED_W);
  float was = a.h;
  a.h += a.vy * dt - 0.5f * JUMP_G * dt * dt;
  a.vy -= JUMP_G * dt;
  a.squash = fmaxf(0, a.squash - dt * 6);
  for (JumpPlatform &p : a.p) {
    p.age += dt;
    if (p.kind == JUMP_BELT) {
      p.x += p.vx * dt;
      if (p.x < 0 || p.x > LED_W - p.w) p.vx = -p.vx, p.x = fmaxf(0, fminf(LED_W - p.w, p.x));
    }
    // Landing: falling through its top this frame, over it (the blob is some 4 LEDs wide).
    if (a.vy > 0 || p.broken || was < p.h || a.h > p.h) continue;
    bool over = false;
    for (float x = a.x - LED_W; x <= a.x + LED_W; x += LED_W) over |= x > p.x - 1.5f && x < p.x + p.w + 1.5f;
    if (!over) continue;
    if (p.kind == JUMP_RUST) {
      p.broken = true, p.age = 0;
      continue;
    }
    bool vent = p.vent && fabsf(a.x - (p.x + p.w / 2)) < 2.5f;
    a.h = p.h, a.vy = vent ? JUMP_VENT_V : JUMP_V, a.squash = 1;
    if (vent) p.age = 0;
  }
  a.cam = fmaxf(a.cam, a.h - JUMP_FOLLOW);
  if ((int)a.h > a.score) a.score = (int)a.h;
  for (JumpPlatform &p : a.p)
    if (p.h < a.cam - 3 || (p.broken && p.age > 0.6f)) jump_spawn(a, p);
  if (a.h < a.cam - 6) {  // fell off the bottom
    a.mode = JUMP_OVER, a.wait = JUMP_WAIT;
    uint16_t score = a.score > 65535 ? 65535 : (uint16_t)a.score;
    if (score > *f.best) *f.best = score, a.record = true;
  }
}

inline void jump_platform(BadgeGrb grb, const JumpPlatform &p, float y, float light) {
  if (p.kind == JUMP_RUST) {  // two halves with a crack; broken, they fall apart and fade
    float age = p.broken ? p.age : 0, drop = 40 * age * age, apart = 6 * age, fade = light * fmaxf(0, 1 - age / 0.6f);
    jump_rect(grb, p.x - apart, y + drop, p.x + p.w / 2 - 0.5f - apart, y + drop + 1, JUMP_RUST_C, fade);
    jump_rect(grb, p.x + p.w / 2 + 0.5f + apart, y + drop, p.x + p.w + apart, y + drop + 1, JUMP_RUST_C, fade);
    return;
  }
  jump_rect(grb, p.x, y, p.x + p.w, y + 1, p.kind == JUMP_BELT ? JUMP_BELT_C : JUMP_STEEL, light);
  if (p.kind == JUMP_PIPE) {  // brighter flanges at the ends
    jump_rect(grb, p.x, y, p.x + 1, y + 1, JUMP_CAP, light);
    jump_rect(grb, p.x + p.w - 1, y, p.x + p.w, y + 1, JUMP_CAP, light);
  }
  if (p.vent) {
    float mid = p.x + p.w / 2;
    jump_rect(grb, mid - 1, y - 1, mid + 1, y, JUMP_VENT_C, light);
    if (p.age < 0.5f) jump_rect(grb, mid - 1, y - 1 - 14 * p.age, mid + 1, y - 1, JUMP_STEAM, light * (1 - 2 * p.age));
  }
}

inline void jump_draw_play(const JumpApp &a, float light, BadgeGrb grb) {
  // The factory's back wall: two dim pipes with joints, scrolling at half speed.
  int shift = (int)floorf(a.cam * 0.5f);
  for (int y = 0; y < LED_H; y++) {
    float joint = light * ((y - shift) % 12 ? 1 : 2);
    jump_add(grb, 5, y, JUMP_WALL, joint), jump_add(grb, 34, y, JUMP_WALL, joint);
  }
  for (const JumpPlatform &p : a.p) {
    float y = LED_H - (p.h - a.cam);
    if (y > -16 && y < LED_H + 1) jump_platform(grb, p, y, light);
  }
  jump_blob(grb, a.x, LED_H - (a.h - a.cam), a.vy, a.squash, light);
  char n[8];
  uint8_t c[3];
  snprintf(n, sizeof n, "%d", a.score);
  static const uint8_t DARK[3] = {0, 0, 0};
  for (int y = 0; y < 7; y++)  // the score on its own dark patch, over the pipes
    for (int x = 0; x < badge_text_width(n) + 2; x++) led_set(grb, x, y, DARK);
  badge_colour(light, JUMP_GREY, c);
  badge_text(grb, 1, 1, n, c);
}

// The start screen, and after a fall the same with the score: a blob bouncing on a pipe, the controls, the best.
inline void jump_draw_menu(const JumpApp &a, const BadgeFrame &f, BadgeGrb grb) {
  uint8_t c[3];
  char n[16];
  auto line = [&](int y, const char *s, const uint8_t rgb[3]) {
    badge_colour(f.light, rgb, c);
    badge_text(grb, (LED_W - badge_text_width(s)) / 2, y, s, c);
  };
  if (a.mode == JUMP_TITLE) {
    line(3, "GOO", JUMP_TEXT), line(10, "CLIMB", JUMP_TEXT);
  } else {
    snprintf(n, sizeof n, "%d", a.score);
    line(3, "OVER", JUMP_AMBER), line(10, n, JUMP_TEXT);
  }
  float phase = fmodf(a.t, 0.9f) / 0.9f;
  JumpPlatform demo = {LED_W / 2 - 5, 10, 0, 0, 1, JUMP_PIPE, false, false};
  jump_platform(grb, demo, 36, f.light);
  jump_blob(grb, LED_W / 2, 36 - 64 * phase * (1 - phase), JUMP_V * (1 - 2 * phase), fmaxf(0, 1 - phase * 8), f.light);
  line(42, a.buttons ? "MID:BTNS" : "MID:TILT", JUMP_GREY);
  line(49, "TOP:GO", JUMP_GREY);
  snprintf(n, sizeof n, "BEST %u", (unsigned)*f.best);
  if (!a.record || fmodf(a.t, 0.8f) < 0.55f) line(57, n, a.record ? JUMP_TEXT : JUMP_GREY);
}

inline void jump_app_start(void *state, uint32_t seed) { ((JumpApp *)state)->rng = seed; }

inline void jump_app_frame(void *state, BadgeFrame &f, BadgeGrb grb) {
  JumpApp &a = *(JumpApp *)state;
  a.t += f.dt;
  for (int i = 0; i < 2; i++) a.roll[i] += (f.acc[i] - a.roll[i]) * fminf(1, f.dt * 15);
  if (a.mode == JUMP_PLAY) {
    jump_play(a, f);
  } else if ((a.wait -= f.dt) <= 0) {
    if (f.pressed & BADGE_MIDDLE) a.buttons = !a.buttons;
    if (f.pressed & (BADGE_TOP | BADGE_BOTTOM)) jump_new(a);
  }
  memset(grb, 0, sizeof(BadgeGrb));
  if (a.mode == JUMP_PLAY) jump_draw_play(a, f.light, grb);
  else jump_draw_menu(a, f, grb);
}

constexpr BadgeApp APP_JUMP = {"JUMP", BADGE_PLAY, sizeof(JumpApp), true, jump_app_start, jump_app_frame};
