// An aquarium with ASCII fish, ><('>. Everything in it has its place in the world, not on the matrix:
// s along the horizon, h down, in LEDs from the matrix's middle. So the fish and the water stay level
// however the badge is held; the glass turns around them. Shaking makes waves and frightens the fish.
// Top feeds them (an empty tank gets a new fish), bottom takes one out, middle opens the tank's own
// menu for the most fish it may hold. They grow, and die of age after two to four hours.
//
// When another badge with this app is near, the grown fish swim off and visit its tank, and its fish
// come here; the guests lay eggs, which hatch. Only the start of a visit needs the radio: from then on
// each badge plays its part by itself, so nothing can be lost on the way.
#pragma once
#include "core/badge_app.h"
#include "core/link.h"

constexpr int AQUA_MAX = 10, AQUA_CAP = 6, AQUA_START = 3;  // fish and eggs: the menu's limit, as set at first, in a new tank
constexpr int AQUA_FLAKES = 16, AQUA_PINCH = 4, AQUA_BUBBLES = 16;
constexpr int AQUA_LIFE_MIN_S = 2 * 3600, AQUA_LIFE_MAX_S = 4 * 3600;
constexpr float AQUA_GROW_S = 900, AQUA_MEAL = 0.1f;        // from egg to grown without food; what a flake adds of that
constexpr float AQUA_HATCH_S = 40, AQUA_DEAD_S = 25, AQUA_FLAKE_S = 25, AQUA_MENU_S = 10;
constexpr float AQUA_AIR = 0.14f, AQUA_SAND = 0.05f;        // shares of the matrix
// A visit, in seconds from its start: the guests come, lay, leave; the own fish come home; it is over.
constexpr float AQUA_COME_S = 5, AQUA_LAY_S = 13, AQUA_LEAVE_S = 15, AQUA_HOME_S = 19, AQUA_LAY_HOME_S = 25, AQUA_OVER_S = 27;
constexpr float AQUA_REST_S = 120;                          // until the next visit
constexpr int AQUA_COLS = 78;                               // the surface, one height per LED along the horizon
constexpr float AQUA_WAVE = 30, AQUA_THICK = 12;            // how fast waves run, LEDs a second; how soon short ones fade
constexpr float AQUA_SWELL = 3.2f;                          // LEDs from the still surface to a crest, stirred up
constexpr float AQUA_FRIGHT_G = 0.6f;                       // a jolt that frightens the fish

enum : uint8_t { AQ_NONE, AQ_EGG, AQ_FISH, AQ_DEAD };
constexpr uint8_t AQUA_COLOUR[8][3] = {{16, 6, 0}, {14, 11, 0}, {16, 2, 7}, {6, 15, 0}, {12, 12, 12}, {16, 1, 0}, {10, 3, 16}, {0, 14, 7}};
constexpr const char *AQUA_KIND[4] = {"><>", "><)>", "><('>", "><(('>"};

struct AquaFish {
  uint8_t state, look;  // look: AQUA_KIND in bits 0 and 1, AQUA_COLOUR in bits 2 to 4
  bool left, away, out;  // looks left; may be beyond the glass; on its way out
  uint16_t age, life;   // seconds
  float s, h, vs, vh, to_s, to_h;
  float grown;          // 1: grown up
  float wait;           // seconds until it wants to be elsewhere; until an egg hatches or a dead fish is gone
  float fright;         // seconds left
};
struct AquaBit { float s, h, left; };  // a flake or a bubble, and its seconds left
struct AquaData { uint8_t phase, n, look[AQUA_MAX]; };  // in the packet: AQ_HOME..., and the grown fish
static_assert(sizeof(AquaData) <= LINK_DATA, "the grown fish must fit in the packet");
enum : uint8_t { AQ_HOME, AQ_READY, AQ_VISIT };

struct AquaApp {
  bool begun, menu, on_side;  // on_side: the horizon runs along the matrix's long edge
  uint8_t cap, seed_look;
  uint32_t rng;
  float dx, dy, slow[3];  // down in the world as the matrix sees it, a unit vector; the acceleration, smoothed
  float hs, hh, top, sand;  // half the matrix along s and h; the h of the still surface and of the sand
  float t, second, idle;
  float wave[AQUA_COLS], speed[AQUA_COLS];  // the surface above its rest
  float push;             // what drives it, smoothed: a hand's tremor makes no waves
  float stir;             // 0 to 1: how much it was moved lately, which is how high the swell goes
  AquaFish fish[AQUA_MAX], guest[AQUA_MAX];
  AquaBit flake[AQUA_FLAKES], bubble[AQUA_BUBBLES];
  float visit, rest;  // seconds since the visit began, 0 without one; until the next may begin
  int side;           // the way out: +1 along s, or -1
  bool laid;
};

inline float aqua_between(AquaApp &a, float lo, float hi) { return lo + (hi - lo) * badge_random(a.rng); }
inline bool aqua_grown(const AquaFish &f) { return f.state == AQ_FISH && f.grown >= 1; }
inline int aqua_count(const AquaApp &a) {
  int n = 0;
  for (const AquaFish &f : a.fish) n += f.state == AQ_EGG || f.state == AQ_FISH;
  return n;
}

// A letter of a fish: five rows as badge_glyph() has them, and how far on the next one starts.
inline uint16_t aqua_glyph(char c, int &advance) {
  advance = c == '\'' ? 2 : c == '(' || c == ')' ? 3 : 4;
  return c == '\'' ? 044000 : c == '(' ? 024442 : c == ')' ? 042224 : badge_glyph(c);
}
inline const char *aqua_text(const AquaFish &f) { return f.grown < 1 ? AQUA_KIND[0] : AQUA_KIND[f.look & 3]; }
inline bool aqua_fry(const AquaFish &f) { return f.grown < 0.4f; }
inline float aqua_half(const AquaFish &f) {  // half its length
  int w = -1, advance;
  if (aqua_fry(f)) return 3;
  for (const char *c = aqua_text(f); *c; c++) aqua_glyph(*c, advance), w += advance;
  return w * 0.5f;
}

// How far below the matrix's highest corner the level lies that has the share q of the matrix above it
// (q small). The heights in a tilted rectangle are spread as a trapezium: the sum of two even spreads.
inline float aqua_level(float dx, float dy, float q) {
  const float a = LED_W * fabsf(dx), b = LED_H * fabsf(dy), wide = fmaxf(a, b), slim = fminf(a, b);
  return q * 2 * wide < slim ? sqrtf(2 * q * wide * slim) : q * wide + slim * 0.5f;
}
inline void aqua_measure(AquaApp &a) {
  a.hs = LED_W * 0.5f * fabsf(a.dy) + LED_H * 0.5f * fabsf(a.dx);
  a.hh = LED_W * 0.5f * fabsf(a.dx) + LED_H * 0.5f * fabsf(a.dy);
  a.top = aqua_level(a.dx, a.dy, AQUA_AIR) - a.hh, a.sand = a.hh - aqua_level(a.dx, a.dy, AQUA_SAND);
  if (fabsf(a.dx) > 1.2f * fabsf(a.dy)) a.on_side = true;  // between the two it stays as it was
  if (fabsf(a.dy) > 1.2f * fabsf(a.dx)) a.on_side = false;
}

// Moves a place to where something of that half size is in the water and within the glass.
inline void aqua_keep(const AquaApp &a, float &s, float &h, float half_s, float half_h) {
  const float ex = fabsf(a.dy) * half_s + fabsf(a.dx) * half_h, ey = fabsf(a.dx) * half_s + fabsf(a.dy) * half_h;
  for (int i = 0; i < 2; i++) {
    h = badge_clamp(h, a.top + half_h, a.sand - half_h);
    const float x = badge_clamp(s * a.dy + h * a.dx, ex - LED_W * 0.5f, LED_W * 0.5f - ex);
    const float y = badge_clamp(h * a.dy - s * a.dx, ey - LED_H * 0.5f, LED_H * 0.5f - ey);
    s = x * a.dy - y * a.dx, h = x * a.dx + y * a.dy;
  }
}

inline int aqua_col(float s) { return (int)badge_clamp(s + AQUA_COLS / 2, 0, AQUA_COLS - 1); }

inline void aqua_bubbles(AquaApp &a, float s, float h, int n) {
  for (AquaBit &b : a.bubble)
    if (n > 0 && b.left <= 0) b = {s + aqua_between(a, -3, 3), h + aqua_between(a, -2, 2), 12}, n--;
}

inline AquaFish *aqua_add(AquaApp &a, uint8_t state, uint8_t look, float s, float h) {
  if (aqua_count(a) >= a.cap) return nullptr;
  for (int pass = 0; pass < 2; pass++)  // a dead fish makes room if nothing else does
    for (AquaFish &f : a.fish) {
      if (f.state != (pass ? AQ_DEAD : AQ_NONE)) continue;
      f = {};
      f.state = state, f.look = look & 31, f.s = f.to_s = s, f.h = f.to_h = h;
      f.life = (uint16_t)aqua_between(a, AQUA_LIFE_MIN_S, AQUA_LIFE_MAX_S);
      if (state == AQ_EGG) f.wait = AQUA_HATCH_S * aqua_between(a, 0.8f, 1.5f);
      return &f;
    }
  return nullptr;
}
inline uint8_t aqua_new_look(AquaApp &a) {  // no two alike in a row
  a.seed_look = (uint8_t)(a.seed_look + 5 + 8 * (int)aqua_between(a, 0, 2));
  return a.seed_look & 31;
}

// Takes one out: the oldest fish to be seen, else one that is away, else an egg.
inline void aqua_take(AquaApp &a) {
  AquaFish *which = nullptr;
  auto rank = [](const AquaFish &f) { return f.state == AQ_EGG ? 0 : f.away ? 1 : 2 + f.age; };
  for (AquaFish &f : a.fish)
    if ((f.state == AQ_FISH || f.state == AQ_EGG) && (!which || rank(f) > rank(*which))) which = &f;
  if (!which) return;
  aqua_bubbles(a, which->s, which->h, 6);
  which->state = AQ_NONE;
}

inline void aqua_feed(AquaApp &a) {
  if (!aqua_count(a))
    if (AquaFish *f = aqua_add(a, AQ_FISH, aqua_new_look(a), -a.hs - 10, 0)) f->grown = 0.5f, f->away = true, f->to_s = 0;
  const float at = aqua_between(a, -0.5f, 0.5f) * a.hs;
  int n = AQUA_PINCH;
  for (AquaBit &b : a.flake)
    if (n > 0 && b.left <= 0) {
      b = {at + aqua_between(a, -5, 5), a.top - aqua_between(a, 1, 6), AQUA_FLAKE_S}, n--;
      a.speed[aqua_col(b.s)] -= 12;
    }
}

// Which way is down, by the gyro at once and by the accelerometer in the long run; lying flat it stays as it
// was. Returns the jolt: what the acceleration has beyond its smoothed self, along s and h.
inline void aqua_sense(AquaApp &a, const BadgeFrame &f, float &jolt_s, float &jolt_h) {
  float jolt[2], turn = -f.gyro[2] * f.dt * 0.01745329f;  // the badge turns clockwise, the world the other way
  for (int i = 0; i < 3; i++) a.slow[i] += (f.acc[i] - a.slow[i]) * fminf(1, 3 * f.dt);
  for (int i = 0; i < 2; i++) jolt[i] = f.acc[i] - a.slow[i];
  if (hypotf(f.acc[0], f.acc[1]) > 0.3f) {  // slowly if it is only a little off, or every step would rock the horizon
    const float off = atan2f(a.dx * f.acc[1] - a.dy * f.acc[0], a.dx * f.acc[0] + a.dy * f.acc[1]);
    turn += off * fminf(1, (0.8f + 4 * off * off) * f.dt);
  }
  const float c = cosf(turn), n = sinf(turn), x = a.dx * c - a.dy * n, y = a.dx * n + a.dy * c, r = 1 / hypotf(x, y);
  a.dx = x * r, a.dy = y * r;
  jolt_s = jolt[0] * a.dy - jolt[1] * a.dx, jolt_h = jolt[0] * a.dx + jolt[1] * a.dy;
}

// The surface: a wave equation between the two walls. A jolt or a turn makes the water climb one of them.
inline void aqua_waves(AquaApp &a, float slope, float dt) {
  const int lo = aqua_col(-a.hs), hi = aqua_col(a.hs), steps = (int)ceilf(dt * 60);  // small enough to be stable
  const float step = dt / steps;
  a.push += (slope - a.push) * fminf(1, 6 * dt);
  slope = badge_clamp(a.push, -0.7f, 0.7f);
  for (int k = 0; k < steps; k++) {
    for (int i = lo; i <= hi; i++) {
      const float before = i > lo ? a.wave[i - 1] - a.wave[i] : -slope, after = i < hi ? a.wave[i + 1] - a.wave[i] : slope;
      a.speed[i] += (AQUA_WAVE * AQUA_WAVE * (before + after) - 1.5f * a.speed[i]) * step;
    }
    float last = a.speed[lo];  // neighbours drag each other along
    for (int i = lo; i <= hi; i++) {
      const float mine = a.speed[i], after = i < hi ? a.speed[i + 1] : mine;
      a.speed[i] += AQUA_THICK * (last + after - 2 * mine) * step, last = mine;
    }
    for (int i = lo; i <= hi; i++) a.wave[i] = badge_clamp((a.wave[i] + a.speed[i] * step) * (1 - 0.3f * step), -9, 9);
  }
  for (int i = 0; i < lo; i++) a.wave[i] = a.wave[lo], a.speed[i] = 0;
  for (int i = hi + 1; i < AQUA_COLS; i++) a.wave[i] = a.wave[hi], a.speed[i] = 0;
}

// The surface above its rest at a column: the waves from the walls, and a swell that rolls while the water is
// stirred. Its shape does not depend on how the badge is moved, only its height does, slowly: it cannot jitter.
inline float aqua_surface(const AquaApp &a, int col) {
  return a.wave[col] + AQUA_SWELL * a.stir * (0.62f * sinf(col * 0.23f - a.t * 2.1f) + 0.38f * sinf(col * 0.36f + a.t * 1.5f + 1));
}

inline void aqua_swim(AquaApp &a, AquaFish *school, AquaFish &f, float jolt_s, float jolt_h, float dt) {
  const float half = aqua_half(f), tall = aqua_fry(f) ? 1.5f : 2.5f;
  f.wait -= dt, f.fright = fmaxf(0, f.fright - dt);
  AquaBit *food = nullptr;
  if (!f.away) {
    float least = 1e9f;
    for (AquaBit &b : a.flake) {
      const float d = fabsf(b.s - f.s) + fabsf(b.h - f.h);
      if (b.left > 0 && b.h > a.top && d < least) least = d, food = &b;
    }
    if (food) {  // its mouth goes there
      f.left = food->s < f.s;
      f.to_s = food->s + (f.left ? half : -half), f.to_h = food->h;
      if (fabsf(f.to_s - f.s) < 3 && fabsf(f.to_h - f.h) < tall + 2) food->left = 0, f.grown = fminf(1, f.grown + AQUA_MEAL), f.wait = 0;
    } else if (f.wait <= 0) {
      f.to_s = aqua_between(a, -a.hs, a.hs), f.to_h = aqua_between(a, a.top, a.sand), f.wait = aqua_between(a, 3, 9);
    }
    aqua_keep(a, f.to_s, f.to_h, half, tall);
  }
  const float ds = f.to_s - f.s, dh = f.to_h - f.h;
  if (!food && fabsf(ds) > 2) f.left = ds < 0;
  const float fast = f.away ? 20 : f.fright > 0 ? 30 : food ? 14 : aqua_fry(f) ? 9 : 6, turn = fminf(1, 3 * dt);
  f.vs += (badge_clamp(ds * 1.5f, -fast, fast) - f.vs) * turn + jolt_s * 90 * dt;
  f.vh += (badge_clamp(dh * 1.5f, -fast * 0.6f, fast * 0.6f) - f.vh) * turn + jolt_h * 90 * dt;
  for (int i = 0; i < AQUA_MAX; i++) {  // they keep above or below each other
    const AquaFish &o = school[i];
    const float gap = f.h - o.h;
    if (&o == &f || o.state != AQ_FISH || o.away || fabsf(gap) > 6 || fabsf(f.s - o.s) > half + aqua_half(o)) continue;
    f.vh += (gap > 0 || (gap == 0 && &f > &o) ? 25 : -25) * dt;
  }
  f.s += f.vs * dt, f.h += f.vh * dt;
  if (f.away && !f.out && fabsf(f.s) < a.hs - half) f.away = false, f.wait = aqua_between(a, 5, 9);
  if (!f.away) aqua_keep(a, f.s, f.h, half, tall);
}

inline void aqua_send(const AquaApp &a, AquaFish &f) {  // off beyond the glass
  f.away = f.out = true, f.to_s = a.side * (a.hs + 14), f.to_h = f.h;
}
inline void aqua_call(AquaApp &a, AquaFish &f) {  // in, down to where the eggs go
  f.away = true, f.out = false, f.to_s = aqua_between(a, -0.6f, 0.6f) * a.hs, f.to_h = a.sand - 4;
}

inline void aqua_lay(AquaApp &a, AquaFish *parents) {
  uint8_t other = 0;  // of this tank: an egg has the kind of one parent and the colour of the other
  for (const AquaFish &f : a.fish)
    if (aqua_grown(f)) other = f.look;
  for (int round = 0; round < 2; round++)
    for (int i = 0; i < AQUA_MAX; i++) {
      const AquaFish p = parents[i];
      if (!aqua_grown(p)) continue;
      const uint8_t mix = aqua_between(a, 0, 2) < 1 ? (p.look & 3) | (other & 28) : (other & 3) | (p.look & 28);
      aqua_add(a, AQ_EGG, mix, p.s + (round ? 3.0f : -3.0f), a.sand);
    }
}

inline void aqua_visit(AquaApp &a, Link *l, float dt) {
  const float was = a.visit;
  auto at = [&](float s) { return was < s && a.visit >= s; };
  a.rest = fmaxf(0, a.rest - dt);
  AquaData peer = {};
  int grown = 0;
  for (const AquaFish &f : a.fish) grown += aqua_grown(f);
  const bool ready = l && was <= 0 && a.rest <= 0 && link_same(*l) && l->zone <= LZ_CLOSE;
  if (ready) memcpy(&peer, l->in.data, sizeof peer);
  if (peer.n > AQUA_MAX) peer.n = 0;
  if (was > 0) a.visit += dt;
  else if (ready && (peer.phase == AQ_READY || peer.phase == AQ_VISIT) && grown + peer.n > 0) {
    a.visit = dt, a.laid = false, a.side = l->id < l->in.id ? 1 : -1;
    memset(a.guest, 0, sizeof a.guest);
    for (int i = 0; i < peer.n; i++) a.guest[i].state = AQ_FISH, a.guest[i].look = peer.look[i] & 31, a.guest[i].grown = 1;
    for (AquaFish &f : a.fish)
      if (aqua_grown(f)) aqua_send(a, f);
  }
  const bool guests = a.guest[0].state == AQ_FISH;
  for (AquaFish &g : a.guest) {
    if (g.state != AQ_FISH) continue;
    if (at(AQUA_COME_S)) g.s = a.side * (a.hs + aqua_between(a, 11, 22)), g.h = aqua_between(a, a.top + 4, a.sand - 4), aqua_call(a, g);
    if (at(AQUA_LEAVE_S)) aqua_send(a, g);
    if (!g.out && !g.away) g.wait = 9;  // it stays by its eggs
  }
  for (AquaFish &f : a.fish)
    if (f.out && a.visit >= AQUA_HOME_S) aqua_call(a, f);
  // Without guests (the other tank had no grown fish) the own ones lay when they are back.
  if (!a.laid && a.visit >= (guests ? AQUA_LAY_S : AQUA_LAY_HOME_S)) a.laid = true, aqua_lay(a, guests ? a.guest : a.fish);
  if (a.visit >= AQUA_OVER_S) a.visit = 0, a.rest = AQUA_REST_S, memset(a.guest, 0, sizeof a.guest);
  if (!l) return;
  AquaData me = {};
  me.phase = a.visit > 0 ? AQ_VISIT : ready ? AQ_READY : AQ_HOME;
  for (const AquaFish &f : a.fish)
    if (aqua_grown(f)) me.look[me.n++] = f.look;
  memcpy(l->out.data, &me, sizeof me);
}

// Everything grows older by a second.
inline void aqua_age(AquaApp &a) {
  for (AquaFish &f : a.fish) {
    if (f.state != AQ_FISH) continue;
    f.age++, f.grown = fminf(1, f.grown + 1 / AQUA_GROW_S);
    if (f.age >= f.life && !f.away) f.state = AQ_DEAD, f.wait = AQUA_DEAD_S;
    if (!f.away && aqua_between(a, 0, 12) < 1) aqua_bubbles(a, f.s, f.h - 3, 1);
  }
}

inline void aqua_live(AquaApp &a, const BadgeFrame &f, Link *l) {
  const float dt = f.dt;
  float jolt_s, jolt_h;
  aqua_sense(a, f, jolt_s, jolt_h);
  aqua_measure(a);
  aqua_waves(a, 1.5f * jolt_s - f.gyro[2] * 0.004f, dt);
  const float moved = fmaxf(0, 4.5f * hypotf(jolt_s, jolt_h) + 0.014f * hypotf(hypotf(f.gyro[0], f.gyro[1]), f.gyro[2]) - 0.1f);
  a.stir += (fminf(moved, 1) - a.stir) * dt * (moved > a.stir ? 2.0f : 0.35f);
  if (hypotf(jolt_s, jolt_h) > AQUA_FRIGHT_G)
    for (AquaFish &fish : a.fish)
      if (fish.state == AQ_FISH && fish.fright <= 0) {
        fish.fright = 1.5f, fish.wait = 0;
        a.speed[aqua_col(fish.s)] -= 25;
        if (!fish.away) aqua_bubbles(a, fish.s, fish.h, 1);
      }
  aqua_visit(a, l, dt);
  for (AquaFish &fish : a.fish) {
    if (fish.state == AQ_FISH) aqua_swim(a, a.fish, fish, jolt_s, jolt_h, dt);
    if (fish.state == AQ_EGG) {
      fish.h = a.sand - 0.5f, aqua_keep(a, fish.s, fish.h, 1.5f, 1);
      if ((fish.wait -= dt) > 0) continue;
      fish.state = AQ_FISH, fish.wait = 0, aqua_bubbles(a, fish.s, fish.h, 3);
    }
    if (fish.state == AQ_DEAD) {  // belly up to the surface
      fish.h -= 5 * dt, aqua_keep(a, fish.s, fish.h, aqua_half(fish), 1);
      if ((fish.wait -= dt) <= 0) fish.state = AQ_NONE;
    }
  }
  if (a.visit >= AQUA_COME_S)
    for (AquaFish &g : a.guest)
      if (g.state == AQ_FISH) aqua_swim(a, a.guest, g, jolt_s, jolt_h, dt);
  for (AquaBit &b : a.flake) {
    if (b.left <= 0) continue;
    b.left -= dt;
    const bool wet = b.h > a.top;
    b.h += (wet ? 4 : 14) * dt, b.s += jolt_s * 20 * dt;
    if (wet) aqua_keep(a, b.s, b.h, 0.5f, 0.5f);
  }
  for (AquaBit &b : a.bubble)
    if (b.left > 0 && (b.left -= dt, b.h -= 13 * dt, b.h < a.top)) b.left = 0;
  if ((a.second += dt) >= 1) a.second -= 1, aqua_age(a);
}

// The LED (u, v) from a place, u along the horizon and v down, to the nearest quarter turn. What stands at
// `step` along u is moved up or down to stay on the horizon: a word becomes a stair of upright letters, which
// can still be read at any angle.
inline void aqua_plot(const AquaApp &a, BadgeGrb grb, float s, float h, int u, int v, const uint8_t rgb[3], int step = 0) {
  const float cx = LED_W * 0.5f + s * a.dy + h * a.dx, cy = LED_H * 0.5f + h * a.dy - s * a.dx;
  int x, y;
  if (a.on_side) {
    const int way = a.dx > 0 ? -1 : 1;
    y = (int)floorf(cy) + way * u, x = (int)floorf(cx - way * step * a.dy / a.dx) - way * v;
  } else {
    const int way = a.dy > 0 ? 1 : -1;
    x = (int)floorf(cx) + way * u, y = (int)floorf(cy - way * step * a.dx / a.dy) + way * v;
  }
  if (x >= 0 && x < LED_W && y >= 0 && y < LED_H) led_set(grb, x, y, rgb);
}

inline void aqua_draw_fish(const AquaApp &a, BadgeGrb grb, const AquaFish &f, float light) {
  static const uint8_t PALE[3] = {4, 4, 5}, FRY[3] = {046, 031, 046};  // ><> in three rows
  const bool dead = f.state == AQ_DEAD;
  uint8_t c[3];
  badge_colour(light, dead ? PALE : AQUA_COLOUR[f.look >> 2 & 7], c);
  const int half = (int)aqua_half(f), way = f.left ? -1 : 1;
  const int tail = dead ? 0 : (int)lroundf(0.8f * sinf(a.t * (f.fright > 0 || f.away ? 20 : 9) + f.look));  // it wags
  if (aqua_fry(f)) {
    for (int v = 0; v < 3; v++)
      for (int u = 0; u < 6; u++)
        if (FRY[v] >> (5 - u) & 1) aqua_plot(a, grb, f.s, f.h, way * (u - 3), v - 1, c, way * (u / 2 * 2 - 2));
    return;
  }
  int at = -half, advance;
  for (const char *letter = aqua_text(f); *letter; letter++, at += advance) {
    const uint16_t glyph = aqua_glyph(*letter, advance);
    const int wag = at == -half ? tail : 0;
    for (int row = 0; row < 5; row++)
      for (int col = 0; col < 3; col++)
        if (glyph >> 3 * (4 - row) & 4 >> col) aqua_plot(a, grb, f.s, f.h, way * (at + col), (dead ? 2 - row : row - 2) + wag, c, way * (at + 1));
  }
}

inline void aqua_draw(const AquaApp &a, BadgeGrb grb, float light) {
  static const uint8_t WEED[3] = {0, 6, 1}, FLAKE[3] = {16, 9, 1}, BUBBLE[3] = {5, 9, 12}, EGG[3] = {15, 9, 7};
  static const uint8_t SAND[2][3] = {{6, 4, 1}, {4, 2, 0}}, FOAM[3] = {4, 10, 14};
  uint8_t sand[2][3], foam[3], deep[4][3], c[3];
  auto mix = [](uint8_t to[3], const uint8_t rgb[3], float k) {
    for (int i = 0; i < 3; i++) to[i] = (uint8_t)(to[i] + (rgb[i] - to[i]) * k + 0.5f);
  };
  for (int i = 0; i < 2; i++) badge_colour(light, SAND[i], sand[i]);
  badge_colour(light, FOAM, foam);
  for (int i = 0; i < 4; i++) {  // darker with the depth
    const uint8_t blue[3] = {0, (uint8_t)(i < 2 ? 1 : 0), (uint8_t)(5 - i)};
    badge_colour(light, blue, deep[i]);
  }
  float ray[AQUA_COLS];  // the light that falls in, as a step up in `deep`
  for (int i = 0; i < AQUA_COLS; i++) ray[i] = 0.9f * fmaxf(0, sinf(i * 0.45f + 2 * sinf(a.t * 0.3f)) + sinf(i * 0.21f - a.t * 0.5f) - 0.6f);
  const float per_h = 4 / (a.sand - a.top);
  float surface[AQUA_COLS + 1];
  for (int i = 0; i < AQUA_COLS; i++) surface[i] = aqua_surface(a, i);
  surface[AQUA_COLS] = surface[AQUA_COLS - 1];
  for (int y = 0; y < LED_H; y++)
    for (int x = 0; x < LED_W; x++) {
      const float px = x + 0.5f - LED_W * 0.5f, py = y + 0.5f - LED_H * 0.5f, s = px * a.dy - py * a.dx, h = px * a.dx + py * a.dy;
      const int col = aqua_col(s);
      const float part = badge_clamp(s + AQUA_COLS / 2 - col, 0, 1), under = h - a.top + surface[col] + (surface[col + 1] - surface[col]) * part;
      if (under < -1) continue;
      // Every edge is shared by the LEDs on both sides of it, so that it glides instead of jumping.
      uint8_t rgb[3] = {};
      mix(rgb, deep[(int)badge_clamp((h - a.top) * per_h - ray[col], 0, 3)], badge_clamp(under + 0.5f, 0, 1));
      if (h > a.sand - 0.5f) mix(rgb, sand[(x * 7 + y * 13) % 5 < 2], fminf(1, h - a.sand + 0.5f));
      if (under < 1) mix(rgb, foam, 1 - fabsf(under));
      led_set(grb, x, y, rgb);
    }
  badge_colour(light, WEED, c);
  for (int k = 0; k < 2; k++) {  // two weeds of brackets
    float s = (k ? 0.55f : -0.65f) * a.hs, h = a.sand;
    aqua_keep(a, s, h, 2, 0);
    s += 0.3f;  // upright it would stand right between two columns, and flicker
    for (int v = 0; v < (k ? 14 : 20); v++) {
      const int bend = (v / 5 + (int)(a.t * 0.8f)) & 1, row = v % 5, u = (row == 0 || row == 4) != (bend == 1);
      aqua_plot(a, grb, s + u, h - 1 - v, 0, 0, c);
    }
  }
  for (const AquaFish &f : a.fish)
    if (f.state == AQ_EGG) {  // an o, which shakes before it hatches
      const int shake = f.wait < 5 && fmodf(f.wait, 0.4f) < 0.2f;
      badge_colour(light, EGG, c);
      for (int k = 0; k < 4; k++) aqua_plot(a, grb, f.s, f.h, (k == 1) - (k == 0) + shake, (k == 3) - (k == 2) - 1, c);
    }
  badge_colour(light, FLAKE, c);
  for (const AquaBit &b : a.flake)
    if (b.left > 0) aqua_plot(a, grb, b.s, b.h, 0, 0, c);
  if (a.visit >= AQUA_COME_S)
    for (const AquaFish &g : a.guest)
      if (g.state == AQ_FISH) aqua_draw_fish(a, grb, g, light);
  for (const AquaFish &f : a.fish)
    if (f.state == AQ_FISH || f.state == AQ_DEAD) aqua_draw_fish(a, grb, f, light);
  badge_colour(light, BUBBLE, c);
  for (const AquaBit &b : a.bubble)
    if (b.left > 0) aqua_plot(a, grb, b.s, b.h, 0, 0, c);
}

inline void aqua_draw_menu(const AquaApp &a, BadgeGrb grb, float light) {
  static const uint8_t GREY[3] = {5, 5, 5}, LIME[3] = {9, 16, 0}, AMBER[3] = {16, 7, 0};
  char s[12];
  badge_centre(grb, 8, "MAX FISH", LIME, light);
  badge_centre(grb, 20, "+", GREY, light);
  snprintf(s, sizeof s, "%d", a.cap), badge_centre(grb, 28, s, AMBER, light);
  badge_centre(grb, 36, "-", GREY, light);
  snprintf(s, sizeof s, "NOW %d", aqua_count(a)), badge_centre(grb, 50, s, GREY, light);
}

inline void aqua_app_start(void *state, uint32_t seed) {
  AquaApp &a = *(AquaApp *)state;
  a.rng = seed, a.dy = a.slow[1] = 1, a.seed_look = (uint8_t)(seed >> 3);
  aqua_measure(a);
}

inline void aqua_app_frame(void *state, BadgeFrame &f, BadgeGrb grb) {
  AquaApp &a = *(AquaApp *)state;
  memset(grb, 0, sizeof(BadgeGrb));
  if (!a.begun) {
    // Kept over a power cycle, in place of a best score: the most fish in the low byte, those there and one
    // more in the high one. Ages are not: the fish start again, grown up.
    const int cap = *f.best & 255, stock = *f.best >> 8;
    a.begun = true, a.cap = (uint8_t)(cap >= 1 && cap <= AQUA_MAX ? cap : AQUA_CAP);
    for (int i = 0; i < (stock ? stock - 1 : AQUA_START) && i < a.cap; i++)
      if (AquaFish *fish = aqua_add(a, AQ_FISH, aqua_new_look(a), aqua_between(a, -a.hs, a.hs), aqua_between(a, a.top, a.sand))) fish->grown = 1;
  }
  a.t = fmodf(a.t + f.dt, 62.831853f);  // ten turns: every speed in tenths comes round
  if (f.pressed & BADGE_MIDDLE) {
    a.menu = !a.menu, a.idle = 0;
  } else if (a.menu) {
    a.idle = f.pressed ? 0 : a.idle + f.dt;
    a.cap = (uint8_t)badge_clamp(a.cap + (f.pressed & BADGE_TOP ? 1 : 0) - (f.pressed & BADGE_BOTTOM ? 1 : 0), 1, AQUA_MAX);
    while (aqua_count(a) > a.cap) aqua_take(a);
    if (a.idle > AQUA_MENU_S) a.menu = false;
  } else {
    if (f.pressed & BADGE_TOP) aqua_feed(a);
    if (f.pressed & BADGE_BOTTOM) aqua_take(a);
  }
  aqua_live(a, f, f.link);
  *f.best = (uint16_t)(a.cap | (aqua_count(a) + 1) << 8);
  if (a.menu) aqua_draw_menu(a, grb, f.light);
  else aqua_draw(a, grb, f.light);
}

constexpr BadgeApp APP_AQUARIUM = {"AQUARIUM", BADGE_SHOW, sizeof(AquaApp), true, aqua_app_start, aqua_app_frame, false, LINK_AQUARIUM};
