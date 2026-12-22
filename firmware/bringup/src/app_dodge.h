// A wall dodger: a dot circles the core while rings of walls close in from
// every side, each with a way through. Top and bottom turn the dot (or
// tilting the badge does: the middle button switches before a round). The
// field turns, now and then the other way, its colours drift, and with SOUND
// on it pulses to the music's beat. The score is the time survived, in
// tenths of a second.
#pragma once
#include <stdio.h>
#include "badge_app.h"
#include "mascot.h"

// Angles are in sides of the hexagon, six to a turn, clockwise from the
// right; distances in LEDs from the centre to the middle of a side.
constexpr int DODGE_SIDES = 6;
constexpr float DODGE_SIDE = 2 * 3.14159265f / DODGE_SIDES;  // a side in radians
constexpr float DODGE_CX = 19.5f, DODGE_CY = 35.5f;  // the centre on the matrix: below the score
constexpr float DODGE_CORE = 3.5f;   // the hexagon in the middle
constexpr float DODGE_ORBIT = 7;     // the dot's distance from the centre
constexpr float DODGE_DOT = 0.6f;    // how near a wall may come to the dot's middle
constexpr float DODGE_WALL = 3;      // a wall's thickness
constexpr float DODGE_FAR = 42;      // where walls appear: past the matrix's corners
constexpr float DODGE_TURN = 8.5f;   // the dot's speed, sides a second
constexpr float DODGE_TILT = 0.35f, DODGE_TILT_DEAD = 0.06f;  // radians of lean for full speed, and for none
constexpr float DODGE_WAIT = 0.8f;   // seconds after a crash before a press starts the next round
constexpr int DODGE_RINGS = 24;

// A ring of walls as bits, side 0 at bit 0, and the time until the next ring
// in tenths of a second: patterns stay as fair when the walls come faster.
struct DodgeStep {
  uint8_t walls, room;
};
// The patterns, easiest first, each ended by a step without walls. Each
// comes turned and mirrored at random.
constexpr DodgeStep DODGE_STEPS[] = {
    {076, 8}, {0, 0},                                          // gate: one way through
    {066, 6}, {055, 8}, {0, 0},                                // doors: two ways, then turned by one
    {070, 7}, {007, 7}, {070, 8}, {0, 0},                      // halves: swap sides
    {025, 4}, {052, 4}, {025, 4}, {052, 7}, {0, 0},            // zigzag: a side over at every ring
    {076, 4}, {075, 4}, {073, 4}, {067, 4}, {057, 7}, {0, 0},  // stair: the way through walks round
    {076, 9}, {067, 8}, {0, 0},                                // about face: half a turn
};
constexpr int DODGE_PATTERNS = 6;

struct DodgeRing {
  float d;        // its inner edge
  uint8_t walls;  // as in DodgeStep
};

enum : uint8_t { DODGE_IDLE, DODGE_PLAY };

struct Dodge {
  float ang[LED_W * LED_H], rad[LED_W * LED_H];  // each LED's angle about the centre (sides) and distance
  DodgeRing ring[DODGE_RINGS];
  int rings;
  float time;       // seconds into the round
  float pos;        // the dot's angle on the field, 0 .. 6
  float spin, spin_v, spin_to, next_turn;  // the field's angle on the matrix (sides), its speed, the speed it heads for, and when it reverses
  float hue, pulse, since;         // colour (turns); what is left of a beat; seconds in this mode
  float tilt0;      // the lean at the start of the round counts as level
  float ahead;      // distance until the next ring comes in
  int step;         // the next step of the pattern, an index into DODGE_STEPS
  uint8_t turn, mirror;  // how the pattern is turned and whether mirrored
  uint16_t score;
  uint32_t rng;
  MascotEar ear;
  float heard;      // seconds the ear has listened: it needs a few to find the fan's level
  uint8_t mode;
  bool tilt, played;
};

inline float dodge_wrap(float p) { return p - DODGE_SIDES * floorf(p / DODGE_SIDES); }  // 0 .. 6

// How fast the walls come, LEDs a second, t seconds into a round.
inline float dodge_speed(float t) { return 13 + 13 * (1 - expf(-t / 70)); }

// Whether a wall at field angle p reaches the dot's distance from the centre.
inline bool dodge_wall_at(const Dodge &g, float p) {
  float u = dodge_wrap(p);
  int s = (int)u % DODGE_SIDES;
  float d = DODGE_ORBIT * cosf((u - s - 0.5f) * DODGE_SIDE);
  for (int i = 0; i < g.rings; i++)
    if (g.ring[i].walls >> s & 1 && g.ring[i].d < d + DODGE_DOT && g.ring[i].d + DODGE_WALL > d - DODGE_DOT) return true;
  return false;
}

inline void dodge_round(Dodge &g, const BadgeFrame &f) {
  g.tilt0 = atan2f(f.acc[0], f.acc[1]);
  g.mode = DODGE_PLAY, g.played = true;
  g.time = g.since = 0, g.rings = 0, g.score = 0;
  g.ahead = dodge_speed(0), g.step = -1;  // the first ring after a second
}

inline void dodge_app_start(void *state, uint32_t seed) {
  Dodge &g = *(Dodge *)state;
  for (int y = 0; y < LED_H; y++)
    for (int x = 0; x < LED_W; x++) {
      float dx = x - DODGE_CX, dy = y - DODGE_CY;
      g.ang[y * LED_W + x] = dodge_wrap(atan2f(dy, dx) / DODGE_SIDE);
      g.rad[y * LED_W + x] = sqrtf(dx * dx + dy * dy);
    }
  g.rng = seed | 1;
  g.pos = 4.5f;  // at the top
  g.spin_to = 0.3f, g.next_turn = 6;
  mascot_ear_begin(g.ear);
}

// The next ring of the patterns, at distance d.
inline void dodge_spawn(Dodge &g, float d) {
  if (g.step < 0 || !DODGE_STEPS[g.step].walls) {  // a new pattern: the harder ones come in with time
    int k = (int)(badge_random(g.rng) * fminf(DODGE_PATTERNS, 2 + g.time / 8));
    for (g.step = 0; k > 0; g.step++) k -= !DODGE_STEPS[g.step].walls;
    g.turn = (uint8_t)(badge_random(g.rng) * DODGE_SIDES), g.mirror = badge_random(g.rng) < 0.5f;
  }
  uint8_t w = DODGE_STEPS[g.step].walls, out = 0;
  for (int s = 0; s < DODGE_SIDES; s++)
    if (w >> s & 1) out |= 1 << ((g.mirror ? DODGE_SIDES - 1 - s : s) + g.turn) % DODGE_SIDES;
  if (g.rings < DODGE_RINGS) g.ring[g.rings++] = {d, out};
  g.ahead += DODGE_STEPS[g.step].room * 0.1f * dodge_speed(g.time) * fmaxf(1 - g.time / 600, 0.8f);
  g.step++;
}

inline void dodge_play(Dodge &g, BadgeFrame &f) {
  float dt = f.dt, v = dodge_speed(g.time);
  g.time += dt;
  g.score = (uint16_t)fminf(g.time * 10, 65535);
  for (int i = 0; i < g.rings; i++) g.ring[i].d -= v * dt;
  for (int i = 0; i < g.rings; i++)  // gone into the core
    if (g.ring[i].d + DODGE_WALL < DODGE_CORE - 1) g.ring[i--] = g.ring[--g.rings];
  for (g.ahead -= v * dt; g.ahead <= 0;) dodge_spawn(g, DODGE_FAR + g.ahead);

  // The dot: a wall beside it stops it at the wall's side.
  float go = (f.held & BADGE_BOTTOM ? 1 : 0) - (f.held & BADGE_TOP ? 1 : 0);
  if (g.tilt) {
    float lean = atan2f(f.acc[0], f.acc[1]) - g.tilt0;
    go = badge_clamp((fabsf(lean) - DODGE_TILT_DEAD) / (DODGE_TILT - DODGE_TILT_DEAD), 0, 1) * (lean > 0 ? 1 : -1);
  }
  if (go) {
    const float m = DODGE_DOT / (DODGE_ORBIT * DODGE_SIDE);  // the dot's half width in sides
    float to = g.pos + go * DODGE_TURN * dt;
    auto blocked = [&](float p) { return dodge_wall_at(g, p - m) || dodge_wall_at(g, p) || dodge_wall_at(g, p + m); };
    if (blocked(to)) to = go > 0 ? fminf(to, floorf(g.pos + m) + 1 - m - 1e-3f) : fmaxf(to, ceilf(g.pos - m) - 1 + m + 1e-3f);
    if (!blocked(to)) g.pos = dodge_wrap(to);
  }
  if (dodge_wall_at(g, g.pos)) {
    g.mode = DODGE_IDLE, g.since = 0;
    if (g.score > *f.best) *f.best = g.score;
  }
}

// A colour of full saturation round the hue circle (0 .. 1 a turn), 0 .. 1 a channel.
inline void dodge_hue(float h, float rgb[3]) {
  h = (h - floorf(h)) * 6;
  rgb[0] = badge_clamp(fabsf(h - 3) - 1, 0, 1);
  rgb[1] = badge_clamp(2 - fabsf(h - 2), 0, 1);
  rgb[2] = badge_clamp(2 - fabsf(h - 4), 0, 1);
}

// The field, the dot and the core into the frame. crash: 1 just after a crash, fading to 0.
inline void dodge_draw(const Dodge &g, const BadgeFrame &f, BadgeGrb grb, float crash) {
  float hue[3], back[3], wall[3], core[3], dot[3];
  dodge_hue(g.hue, hue);
  dodge_hue(g.hue + 0.5f, back);
  float bright = (9 + 5 * g.pulse) * f.light;
  for (int c = 0; c < 3; c++) {  // never above LED_MAX_LEVEL, so their mixtures are not either
    wall[c] = fminf(hue[c] * bright + crash * 8 * f.light, LED_MAX_LEVEL);
    core[c] = wall[c] * 0.3f;
    back[c] = fminf(back[c] * 1.4f * f.light, LED_MAX_LEVEL);
    dot[c] = fminf(12 * f.light, LED_MAX_LEVEL);
  }
  float zoom = 1 + 0.07f * g.pulse, core_r = DODGE_CORE + 0.8f * g.pulse;
  DodgeRing seen[DODGE_RINGS];  // only rings on the matrix
  int n = 0;
  for (int i = 0; i < g.rings; i++)
    if (g.ring[i].d < DODGE_FAR - 1) seen[n++] = g.ring[i];

  for (int y = 0, i = 0; y < LED_H; y++)
    for (int x = 0; x < LED_W; x++, i++) {
      float u = g.ang[i] - g.spin;  // both 0 .. 6
      u += u < 0 ? DODGE_SIDES : 0;
      int s = (int)u;
      s = s < DODGE_SIDES ? s : 0;
      float frac = u - s - 0.5f, w = frac * DODGE_SIDE, w2 = w * w;
      float d = g.rad[i] * (1 - w2 / 2 + w2 * w2 / 24) * zoom;  // its distance as the hexagon measures
      float cover = 0, rgb[3];
      if (d < core_r + 0.5f) {
        float rim = badge_clamp(d - core_r + 1.5f, 0, 1);  // a bright edge round a dim middle
        for (int c = 0; c < 3; c++) rgb[c] = core[c] + (wall[c] - core[c]) * rim;
      } else {
        int beside = frac < 0 ? (s ? s - 1 : DODGE_SIDES - 1) : (s < DODGE_SIDES - 1 ? s + 1 : 0);
        float edge = badge_clamp((0.5f - fabsf(frac)) * DODGE_SIDE * g.rad[i] + 0.5f, 0, 1);  // to the side's end, in LEDs
        for (int k = 0; k < n; k++)
          if (seen[k].walls >> s & 1) {
            float c = badge_clamp(fminf(d - seen[k].d, seen[k].d + DODGE_WALL - d) + 0.5f, 0, 1);
            if (!(seen[k].walls >> beside & 1)) c *= edge;
            cover = fmaxf(cover, c);
          }
        float bg = s & 1 ? 1 - cover : 0;
        for (int c = 0; c < 3; c++) rgb[c] = back[c] * bg + wall[c] * cover;
      }
      uint8_t *led = led_pixel(grb, x, y);  // green, red, blue
      led[0] = (uint8_t)(rgb[1] + 0.5f), led[1] = (uint8_t)(rgb[0] + 0.5f), led[2] = (uint8_t)(rgb[2] + 0.5f);
    }
  // The dot, on the matrix where the field's turn takes it.
  float a = (g.pos + g.spin) * DODGE_SIDE, r = DODGE_ORBIT / zoom;
  float px = DODGE_CX + r * cosf(a), py = DODGE_CY + r * sinf(a);
  for (int y = (int)py - 2; y <= (int)py + 2; y++)
    for (int x = (int)px - 2; x <= (int)px + 2; x++) {
      if (x < 0 || x >= LED_W || y < 0 || y >= LED_H) continue;
      float k = badge_clamp(1.9f - hypotf(x - px, y - py), 0, 1);
      if (k <= 0) continue;
      uint8_t *led = led_pixel(grb, x, y), out[3];
      const int from[3] = {1, 0, 2};  // led_pixel is green, red, blue
      for (int c = 0; c < 3; c++) out[c] = (uint8_t)(led[from[c]] * (1 - k) + dot[c] * k + 0.5f);
      led_set(grb, x, y, out);
    }
}

// Text centred on a dark band, so walls do not hide it.
inline void dodge_text(BadgeGrb grb, int y, const char *s, const uint8_t rgb[3], float light) {
  static const uint8_t BLACK[3] = {0, 0, 0};
  int w = badge_text_width(s), x0 = (LED_W - w) / 2;
  for (int yy = y - 1; yy <= y + 5; yy++)
    for (int x = x0 - 1; x <= x0 + w; x++)
      if (x >= 0 && x < LED_W && yy >= 0 && yy < LED_H) led_set(grb, x, yy, BLACK);
  uint8_t c[3];
  badge_colour(light, rgb, c);
  badge_text(grb, x0, y, s, c);
}

inline void dodge_app_frame(void *state, BadgeFrame &f, BadgeGrb grb) {
  static const uint8_t LIME[3] = {9, 16, 0}, GREY[3] = {5, 5, 5}, WHITE[3] = {10, 10, 10};
  Dodge &g = *(Dodge *)state;
  float dt = f.dt;
  g.since += dt;

  // The beat: from the music if there is one, else a slow pulse of its own.
  bool beat;
  mascot_listen(g.ear, f.sound, f.sound_n, dt, beat);
  g.heard += f.sound_n ? dt : 0;
  if (g.heard < 4) beat = false;  // the fan is still coming up and the ear finding its level
  if (beat) g.pulse = 1;
  else if (g.ear.since_beat > 3 && fmodf(g.since, 0.6f) < dt) g.pulse = fmaxf(g.pulse, 0.5f);
  g.pulse *= expf(-6 * dt);

  // The field turns, faster as the round goes on, and now and then the other way.
  float pace = g.mode == DODGE_PLAY ? fminf(0.6f + g.time / 60, 1.8f) : 0.3f;
  if ((g.next_turn -= dt) < 0) g.spin_to = -g.spin_to, g.next_turn = 4 + 5 * badge_random(g.rng);
  g.spin_to = copysignf(pace, g.spin_to);
  g.spin_v += (g.spin_to - g.spin_v) * fminf(3 * dt, 1);
  g.spin = dodge_wrap(g.spin + g.spin_v * dt);
  g.hue += dt * (g.mode == DODGE_PLAY ? 0.02f + g.time / 6000 : 0.01f);

  float crash = 0;
  if (g.mode == DODGE_PLAY) {
    dodge_play(g, f);
  } else {
    crash = g.played ? badge_clamp(1 - g.since / 0.6f, 0, 1) : 0;
    for (int i = 0; i < g.rings; i++) g.ring[i].d += 40 * dt;  // the walls fly off after a crash
    if (crash == 0) g.rings = 0;
    if (f.pressed & BADGE_MIDDLE) g.tilt = !g.tilt;
    if (f.pressed & (BADGE_TOP | BADGE_BOTTOM) && g.since > DODGE_WAIT) dodge_round(g, f);
  }

  dodge_draw(g, f, grb, crash);
  char line[16];
  if (g.mode == DODGE_PLAY) {
    snprintf(line, sizeof line, "%d.%d", g.score / 10, g.score % 10);
    dodge_text(grb, 1, line, WHITE, f.light);
    return;
  }
  if (g.played) {
    snprintf(line, sizeof line, "%d.%d", g.score / 10, g.score % 10);
    dodge_text(grb, 1, line, LIME, f.light);
    snprintf(line, sizeof line, "BEST %d.%d", *f.best / 10, *f.best % 10);
    dodge_text(grb, 8, line, GREY, f.light);
  } else {
    dodge_text(grb, 1, "DODGE", LIME, f.light);
  }
  dodge_text(grb, 57, g.tilt ? "TILT ON" : "TILT OFF", g.tilt ? LIME : GREY, f.light);
}

constexpr BadgeApp APP_DODGE = {"DODGE", BADGE_PLAY, sizeof(Dodge), true, dodge_app_start, dodge_app_frame};
