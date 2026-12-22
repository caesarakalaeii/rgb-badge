// Echo: a memory game. The badge plays a growing sequence of signals, each
// with its own colour and its own part of the picture, and the player gives
// it back. Five signals: the top, middle and bottom buttons light the band
// beside them, and tilting the badge left or right lights that edge. Every
// round won adds a step and plays the whole sequence a little faster. A
// wrong signal, or none for five seconds, ends the game. The score is the
// longest sequence given back.
#pragma once
#include <stdio.h>
#include "badge_app.h"

enum : uint8_t { ECHO_TOP, ECHO_MID, ECHO_BOTTOM, ECHO_LEFT, ECHO_RIGHT, ECHO_PADS };
enum : uint8_t { ECHO_TITLE, ECHO_SHOW, ECHO_INPUT, ECHO_GOOD, ECHO_WRONG, ECHO_OVER };
constexpr int ECHO_MAX = 99;                                  // the longest sequence there is
constexpr float ECHO_TILT_ON = 0.42f, ECHO_TILT_OFF = 0.2f;  // gravity's share across the badge: 25 degrees is a tilt, under 12 level again
constexpr float ECHO_LEAD = 0.6f;                             // dark before a sequence plays
constexpr float ECHO_LATE = 5;                                // seconds without a signal: too slow, a mistake
constexpr float ECHO_GOOD_S = 0.7f, ECHO_WRONG_S = 1.5f;      // how long a won round and a mistake show
constexpr float ECHO_WAIT = 0.8f;                             // after a mistake, presses don't count yet
constexpr float ECHO_RIPPLE_S = 0.5f;                         // a signal's ripple runs this long

// A signal's place on the picture (x0, y0 to x1, y1, the ends excluded), the
// point its ripple spreads from (the button beside it, or its edge), its colour.
struct EchoPad {
  int8_t x0, y0, x1, y1;
  float cx, cy;
  float rgb[3];
};
constexpr EchoPad ECHO_PAD[ECHO_PADS] = {
    {4, 0, 36, 20, 40, 10, {16, 7, 0}},    // top: amber
    {4, 22, 36, 42, 40, 32, {9, 16, 0}},   // middle: lime
    {4, 44, 36, 64, 40, 54, {0, 10, 16}},  // bottom: cyan
    {0, 0, 3, 64, 1.5f, 32, {16, 0, 10}},  // tilt left: magenta
    {37, 0, 40, 64, 38.5f, 32, {6, 3, 16}}, // tilt right: violet
};
constexpr float ECHO_RED[3] = {16, 0, 0}, ECHO_WHITE[3] = {6, 6, 6};
constexpr uint8_t ECHO_TEXT[3] = {9, 16, 0}, ECHO_GREY[3] = {5, 5, 5}, ECHO_BLACK[3] = {0, 0, 0};

struct EchoApp {
  uint32_t rng;
  uint8_t phase;
  uint8_t len, pos, score;  // the sequence's length; steps given back this round; the longest sequence given back
  int8_t tilt;              // -1 tilted left, 1 right, 0 level
  int8_t wave;              // the pad of the last signal given
  bool middle, record;      // the middle button was down at the last frame; the last game beat the best
  float t, clock;           // seconds in this phase, and since the app started
  float wave_t;             // seconds since that signal
  float roll;               // gravity's share across the badge, smoothed: + is its right side down
  float glow[ECHO_PADS];    // how lit each pad is, 0 to 1
  uint8_t seq[ECHO_MAX];
};

// How long a step of a sequence this long shows, and the dark after it.
inline float echo_on(int len) { return fmaxf(0.2f, 0.6f * powf(0.92f, (float)(len - 1))); }
inline float echo_gap(int len) { return 0.1f + 0.35f * echo_on(len); }

inline void echo_extend(EchoApp &a) { a.seq[a.len++] = (uint8_t)(badge_random(a.rng) * ECHO_PADS); }

inline void echo_new(EchoApp &a) {
  a.phase = ECHO_SHOW, a.t = 0, a.len = a.pos = a.score = 0, a.record = false;
  echo_extend(a);
}

// While a sequence plays: the step now on (its index), and how long it has been on; -1 between steps.
inline int echo_step_now(const EchoApp &a, float *age = nullptr) {
  float period = echo_on(a.len) + echo_gap(a.len), u = a.t - ECHO_LEAD;
  int k = (int)floorf(u / period);
  if (a.phase != ECHO_SHOW || u < 0 || k >= a.len || u - k * period >= echo_on(a.len)) return -1;
  if (age) *age = u - k * period;
  return k;
}
inline int echo_showing(const EchoApp &a) {
  int k = echo_step_now(a);
  return k < 0 ? -1 : a.seq[k];
}

inline void echo_end(EchoApp &a, uint16_t *best, uint8_t phase) {
  a.phase = phase, a.t = 0;
  if (a.score > *best) *best = a.score, a.record = true;
}

// A signal from the player: the next step, or a mistake.
inline void echo_give(EchoApp &a, int pad, uint16_t *best) {
  a.glow[pad] = 1, a.wave = (int8_t)pad, a.wave_t = 0;
  if (pad != a.seq[a.pos]) return echo_end(a, best, ECHO_WRONG);
  a.t = 0;
  if (++a.pos == a.len) a.score = a.len, a.phase = ECHO_GOOD;
}

// Adds a colour times `k` to the LED at (x, y).
inline void echo_add(BadgeGrb grb, int x, int y, const float rgb[3], float k) {
  if (x < 0 || x >= LED_W || y < 0 || y >= LED_H || k <= 0) return;
  uint8_t *led = led_pixel(grb, x, y);  // green, red, blue
  const int from[3] = {1, 0, 2};
  for (int c = 0; c < 3; c++) led[c] = (uint8_t)fminf(LED_MAX_LEVEL, led[c] + rgb[from[c]] * k + 0.5f);
}

// A pad: a rim (at `rest` when it is dark) and, as it glows, a fill inside; dx shakes it
// sideways. The edges are too narrow for a rim: chevrons pointing out along them instead.
inline void echo_pad(BadgeGrb grb, int p, float glow, const float rgb[3], int dx, float rest, float light) {
  const EchoPad &q = ECHO_PAD[p];
  for (int y = q.y0; y < q.y1; y++)
    for (int x = q.x0; x < q.x1; x++) {
      int tip = y % 8 - 2 < 0 ? 2 - y % 8 : y % 8 - 2;  // a chevron's column from its tip, 0 to 2; more is between chevrons
      bool rim = p < ECHO_LEFT ? x == q.x0 || x == q.x1 - 1 || y == q.y0 || y == q.y1 - 1 : (p == ECHO_LEFT ? x : 2 - (x - q.x0)) == tip;
      echo_add(grb, x + dx, y, rgb, light * (rim ? rest + (1 - rest) * glow : 0.4f * glow));
    }
}

// A ring spreading over a pad from its point: the motion that goes with a signal.
inline void echo_ripple(BadgeGrb grb, int p, float age, float light) {
  if (p < 0 || age >= ECHO_RIPPLE_S) return;
  const EchoPad &q = ECHO_PAD[p];
  float r = 2 + age * 80, k = light * (1 - age / ECHO_RIPPLE_S);
  for (int y = q.y0; y < q.y1; y++)
    for (int x = q.x0; x < q.x1; x++) {
      float d = fabsf(hypotf(x + 0.5f - q.cx, y + 0.5f - q.cy) - r);
      if (d < 2) echo_add(grb, x, y, ECHO_WHITE, k * (1 - d / 2));
    }
}

inline void echo_line(BadgeGrb grb, int y, const char *s, const uint8_t rgb[3], float light, int dx = 0) {
  uint8_t c[3];
  badge_colour(light, rgb, c);
  badge_text(grb, (LED_W - badge_text_width(s)) / 2 + dx, y, s, c);
}

inline void echo_draw(const EchoApp &a, const BadgeFrame &f, BadgeGrb grb) {
  memset(grb, 0, sizeof(BadgeGrb));
  float glow[ECHO_PADS];
  memcpy(glow, a.glow, sizeof glow);
  const float *rgb[ECHO_PADS];
  for (int p = 0; p < ECHO_PADS; p++) rgb[p] = ECHO_PAD[p].rgb;
  int dx = 0;
  if (a.phase == ECHO_TITLE || a.phase == ECHO_OVER) {  // each pad in turn, slowly: the colours and places to learn
    float u = a.clock / 0.5f;
    glow[(int)u % ECHO_PADS] = fmaxf(glow[(int)u % ECHO_PADS], 0.4f * sinf(3.14159265f * (u - floorf(u))));
  } else if (a.phase == ECHO_GOOD) {  // all five softly at once: a round won
    for (float &g : glow) g = fmaxf(g, 0.5f * sinf(3.14159265f * a.t / ECHO_GOOD_S));
  } else if (a.phase == ECHO_WRONG) {  // red and shaking, then the signal that was wanted blinks
    dx = (int)roundf(2.5f * sinf(a.t * 45) * fmaxf(0, 1 - a.t / 0.7f));
    if (a.t < 0.7f && fmodf(a.t, 0.14f) < 0.08f)
      for (int p = 0; p < ECHO_PADS; p++) rgb[p] = ECHO_RED, glow[p] = 0.6f;
    else if (a.t >= 0.7f)
      glow[a.seq[a.pos]] = fmodf(a.t - 0.7f, 0.3f) < 0.18f ? 1 : 0;
  }
  // The rims wake up when it is the player's turn.
  float rest = a.phase == ECHO_SHOW || a.phase == ECHO_GOOD ? 0.12f : 0.3f;
  for (int p = 0; p < ECHO_PADS; p++) echo_pad(grb, p, glow[p], rgb[p], dx, rest, f.light);
  float age;
  int k = echo_step_now(a, &age);
  if (k >= 0) echo_ripple(grb, a.seq[k], age, f.light);
  else if (a.phase == ECHO_INPUT || a.phase == ECHO_GOOD) echo_ripple(grb, a.wave, a.wave_t, f.light);

  char n[16];
  if (a.phase == ECHO_TITLE || a.phase == ECHO_OVER) {
    echo_line(grb, 8, a.phase == ECHO_TITLE ? "ECHO" : "OVER", ECHO_TEXT, f.light);
    if (a.phase == ECHO_OVER) snprintf(n, sizeof n, "%u", (unsigned)a.score), echo_line(grb, 30, n, ECHO_TEXT, f.light);
    else if (fmodf(a.clock, 1) < 0.6f) echo_line(grb, 30, "PRESS", ECHO_GREY, f.light);
    snprintf(n, sizeof n, "BEST %u", (unsigned)*f.best);
    if (!a.record || fmodf(a.clock, 0.8f) < 0.55f) echo_line(grb, 52, n, a.record ? ECHO_TEXT : ECHO_GREY, f.light);
  } else {  // the score in the middle, dark while the middle pad is lit
    snprintf(n, sizeof n, "%u", (unsigned)a.score);
    echo_line(grb, 30, n, glow[ECHO_MID] > 0.7f ? ECHO_BLACK : ECHO_GREY, f.light, dx);
  }
}

inline void echo_app_start(void *state, uint32_t seed) { ((EchoApp *)state)->rng = seed; }

inline void echo_app_frame(void *state, BadgeFrame &f, BadgeGrb grb) {
  EchoApp &a = *(EchoApp *)state;
  a.t += f.dt, a.clock += f.dt, a.wave_t += f.dt;
  // The signals given in this frame: the buttons as they go down, a tilt as it passes 25 degrees.
  int given = (f.pressed & BADGE_TOP ? 1 << ECHO_TOP : 0) | (f.pressed & BADGE_BOTTOM ? 1 << ECHO_BOTTOM : 0) |
              (f.held & BADGE_MIDDLE && !a.middle ? 1 << ECHO_MID : 0);
  a.middle = f.held & BADGE_MIDDLE;
  float g = sqrtf(f.acc[0] * f.acc[0] + f.acc[1] * f.acc[1] + f.acc[2] * f.acc[2]);
  a.roll += ((g > 0.3f ? f.acc[0] / g : 0) - a.roll) * fminf(1, f.dt * 15);
  if (!a.tilt && fabsf(a.roll) > ECHO_TILT_ON) a.tilt = a.roll < 0 ? -1 : 1, given |= 1 << (a.tilt < 0 ? ECHO_LEFT : ECHO_RIGHT);
  else if (fabsf(a.roll) < ECHO_TILT_OFF) a.tilt = 0;
  for (float &v : a.glow) v = fmaxf(0, v - f.dt * 5);

  switch (a.phase) {
    case ECHO_TITLE:
    case ECHO_OVER:
      if ((a.phase == ECHO_TITLE || a.t > ECHO_WAIT) && given & (1 << ECHO_TOP | 1 << ECHO_MID | 1 << ECHO_BOTTOM)) echo_new(a);
      break;
    case ECHO_SHOW:
      if (echo_showing(a) >= 0) a.glow[echo_showing(a)] = 1;
      if (a.t >= ECHO_LEAD + a.len * (echo_on(a.len) + echo_gap(a.len)) - echo_gap(a.len)) a.phase = ECHO_INPUT, a.t = 0, a.pos = 0;
      break;
    case ECHO_INPUT:
      for (int p = 0; p < ECHO_PADS && a.phase == ECHO_INPUT; p++)
        if (given >> p & 1) echo_give(a, p, f.best);
      if (a.phase == ECHO_INPUT && a.t > ECHO_LATE) echo_end(a, f.best, ECHO_WRONG);
      break;
    case ECHO_GOOD:
      if (a.t < ECHO_GOOD_S) break;
      if (a.len == ECHO_MAX) echo_end(a, f.best, ECHO_OVER);
      else echo_extend(a), a.phase = ECHO_SHOW, a.t = 0;
      break;
    case ECHO_WRONG:
      if (a.t >= ECHO_WRONG_S) a.phase = ECHO_OVER, a.t = 0;
      break;
  }
  echo_draw(a, f, grb);
}

constexpr BadgeApp APP_ECHO = {"ECHO", BADGE_PLAY, sizeof(EchoApp), true, echo_app_start, echo_app_frame};
