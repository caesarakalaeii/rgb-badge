// Blend: 2048 with colours. Tiles slide across a 4 by 4 board; two of a
// colour that meet merge into the next colour of the ladder (blue, cyan,
// green, lime, yellow, orange, red, magenta, violet, lavender, white), and a
// new tile comes after every move. Tilt the badge sharply toward an edge to
// slide everything that way, from whatever pose it was held in; or the
// buttons: top up, bottom down, and with the middle one held, top left and
// bottom right. The score is the sum of the merges, as in the original; the
// round ends when nothing can move.
#pragma once
#include <stdio.h>
#include "badge_app.h"

constexpr int BLEND_RANKS = 11;
// The ladder in LED levels at LIGHT 1: round the colour wheel from blue, then paler to white.
constexpr float BLEND_LADDER[BLEND_RANKS][3] = {{0, 2, 16}, {0, 12, 12}, {0, 16, 2},  {9, 16, 0},  {16, 14, 0}, {16, 6, 0},
                                                {16, 0, 0}, {16, 0, 10}, {6, 0, 16}, {12, 8, 16}, {16, 16, 16}};
constexpr float BLEND_SLIDE_S = 0.1f, BLEND_POP_S = 0.15f;  // a slide; then a merge's pop and a new tile's growth
constexpr float BLEND_TILT = 0.4f, BLEND_LEVEL = 0.12f;     // radians from the rest pose that slide; back under the second, it re-arms
constexpr float BLEND_REST_S = 1;      // the rest pose follows the badge this slowly, so a slow turn slides nothing
constexpr float BLEND_HOLD_S = 1.5f;   // held tipped this long, the tipped pose is the new rest
constexpr float BLEND_QUIET_S = 0.4f;  // after a button, tilt waits: pressing one tips a hanging badge
constexpr float BLEND_WAIT = 1;        // after the last move, presses don't count yet
constexpr int BLEND_Y0 = 24;           // the board's top row; above it the score, the best and the ladder

enum : uint8_t { BLEND_LEFT, BLEND_RIGHT, BLEND_UP, BLEND_DOWN, BLEND_NONE };
enum : uint8_t { BLEND_TITLE, BLEND_PLAY, BLEND_OVER };
enum : uint8_t { BLEND_MERGED = 1, BLEND_NEW };

struct BlendSlide {
  uint8_t from, to, rank;  // a tile of the last move; cells are 4 * row + column
};

struct BlendApp {
  uint32_t rng;
  uint8_t mode;
  uint8_t cell[16];  // ranks 1 to BLEND_RANKS, 0 for empty
  uint8_t pop[16];   // BLEND_MERGED or BLEND_NEW in the last move
  BlendSlide slide[16];
  uint8_t slides;
  uint8_t top;       // the highest rank this round
  bool armed;        // tilt may slide: the badge has been back near its rest pose
  bool record;       // the last round beat the best
  float g[3];        // gravity's direction, smoothed
  float rest[2];     // the pose tilt is measured from: roll and pitch in radians
  float quiet;       // tilt waits this long yet
  float tipped;      // how long tilt has been disarmed
  float anim;        // since the last move
  float t, wait;
  uint32_t score;
};

constexpr uint8_t BLEND_TEXT[3] = {9, 16, 0}, BLEND_GREY[3] = {5, 5, 5}, BLEND_AMBER[3] = {16, 7, 0};

// A rectangle from (x0, y0) to (x1, y1): LEDs on its edges get the part they cover, so it moves smoothly.
inline void blend_rect(BadgeGrb grb, float x0, float y0, float x1, float y1, const float rgb[3], float a) {
  for (int y = (int)floorf(y0); y < y1; y++)
    for (int x = (int)floorf(x0); x < x1; x++)
      badge_add(grb, x, y, rgb, a * (fminf(x1, x + 1) - fmaxf(x0, x)) * (fminf(y1, y + 1) - fmaxf(y0, y)));
}

// A tile of a rank centred on (cx, cy), 8 LEDs square times `s`: a dim body inside a bright rim.
inline void blend_tile(BadgeGrb grb, float cx, float cy, float s, int rank, float light) {
  const float *rgb = BLEND_LADDER[rank - 1];
  float h = 4 * s, x0 = cx - h, y0 = cy - h, x1 = cx + h, y1 = cy + h;
  blend_rect(grb, x0, y0, x1, y1, rgb, light * 0.35f);
  if (h < 1.5f) return;
  blend_rect(grb, x0, y0, x1, y0 + 1, rgb, light * 0.65f);
  blend_rect(grb, x0, y1 - 1, x1, y1, rgb, light * 0.65f);
  blend_rect(grb, x0, y0 + 1, x0 + 1, y1 - 1, rgb, light * 0.65f);
  blend_rect(grb, x1 - 1, y0 + 1, x1, y1 - 1, rgb, light * 0.65f);
}

inline float blend_cx(int cell) { return 10 * (cell % 4) + 5.f; }
inline float blend_cy(int cell) { return BLEND_Y0 + 10 * (cell / 4) + 5.f; }

// The cell at place k (0 at the edge the tiles go to) of line i, sliding in direction dir.
inline int blend_at(uint8_t dir, int i, int k) {
  switch (dir) {
    case BLEND_LEFT: return 4 * i + k;
    case BLEND_RIGHT: return 4 * i + 3 - k;
    case BLEND_UP: return 4 * k + i;
    default: return 4 * (3 - k) + i;
  }
}

// Slides every tile toward an edge, merging pairs of a rank (each tile once); two whites make one white.
// Returns whether anything moved; if not, nothing changes.
inline bool blend_slide(BlendApp &a, uint8_t dir) {
  uint8_t cell[16] = {}, pop[16] = {};
  BlendSlide slide[16];
  int slides = 0;
  uint32_t score = a.score;
  bool moved = false;
  for (int i = 0; i < 4; i++) {
    int out = 0, last = -1;  // the next free place; the last tile placed, while it may still merge
    for (int k = 0; k < 4; k++) {
      int from = blend_at(dir, i, k), r = a.cell[from], to;
      if (!r) continue;
      if (last >= 0 && cell[last] == r) {
        to = last, last = -1;
        cell[to] = r < BLEND_RANKS ? r + 1 : r, pop[to] = BLEND_MERGED, score += 2u << r;
      } else {
        to = last = blend_at(dir, i, out++), cell[to] = r;
      }
      slide[slides++] = {(uint8_t)from, (uint8_t)to, (uint8_t)r};
      moved |= to != from;
    }
  }
  if (!moved) return false;
  memcpy(a.cell, cell, 16), memcpy(a.pop, pop, 16), memcpy(a.slide, slide, sizeof slide);
  a.slides = slides, a.score = score;
  for (uint8_t r : cell) a.top = r > a.top ? r : a.top;
  return true;
}

// A new tile in an empty cell: mostly the first colour, now and then the second.
inline void blend_spawn(BlendApp &a) {
  int free = 0;
  for (uint8_t r : a.cell) free += !r;
  for (int c = 0, pick = (int)(badge_random(a.rng) * free); c < 16; c++)
    if (!a.cell[c] && !pick--) {
      a.cell[c] = badge_random(a.rng) < 0.9f ? 1 : 2, a.pop[c] = BLEND_NEW;
      a.top = a.cell[c] > a.top ? a.cell[c] : a.top;
      break;
    }
}

// No empty cell and no two neighbours alike: nothing can move.
inline bool blend_stuck(const BlendApp &a) {
  for (int c = 0; c < 16; c++)
    if (!a.cell[c] || (c % 4 < 3 && a.cell[c] == a.cell[c + 1]) || (c < 12 && a.cell[c] == a.cell[c + 4])) return false;
  return true;
}

inline void blend_new(BlendApp &a) {
  memset(a.cell, 0, 16), memset(a.pop, 0, 16);
  a.mode = BLEND_PLAY, a.record = false, a.score = 0, a.top = 0, a.slides = 0, a.anim = BLEND_SLIDE_S;
  blend_spawn(a), blend_spawn(a);
}

inline void blend_move(BlendApp &a, uint8_t dir, uint16_t *best) {
  if (!blend_slide(a, dir)) return;
  blend_spawn(a);
  a.anim = 0;
  if (!blend_stuck(a)) return;
  a.mode = BLEND_OVER, a.wait = BLEND_WAIT;
  uint16_t score = a.score > 65535 ? 65535 : (uint16_t)a.score;
  if (score > *best) *best = score, a.record = true;
}

// A sharp tilt from the rest pose: the edge that went down, or BLEND_NONE. Roll is gravity's lean
// toward the right edge, pitch its turn round the left-right axis toward the bottom edge; as angles
// they read a tip the same lying flat, held up at a slant or hanging.
inline uint8_t blend_tilt(BlendApp &a, const BadgeFrame &f) {
  float n = sqrtf(f.acc[0] * f.acc[0] + f.acc[1] * f.acc[1] + f.acc[2] * f.acc[2]);
  if (n < 0.5f) return BLEND_NONE;  // falling or thrown: no pose to read
  for (int c = 0; c < 3; c++) a.g[c] += (f.acc[c] / n - a.g[c]) * fminf(1, f.dt * 15);
  float roll = asinf(badge_clamp(a.g[0], -1, 1)), pitch = atan2f(a.g[1], a.g[2]);
  float dx = roll - a.rest[0], dy = remainderf(pitch - a.rest[1], 6.2831853f);
  if (f.held) a.quiet = BLEND_QUIET_S;
  if ((a.quiet -= f.dt) > 0 || (!a.armed && (a.tipped += f.dt) > BLEND_HOLD_S)) {  // this pose is the rest
    a.rest[0] = roll, a.rest[1] = pitch, a.armed = true;
    return BLEND_NONE;
  }
  float d = fmaxf(fabsf(dx), fabsf(dy));
  if (!a.armed) {
    a.armed = d < BLEND_LEVEL;
    return BLEND_NONE;
  }
  float k = fminf(1, f.dt / BLEND_REST_S);
  a.rest[0] += dx * k, a.rest[1] += dy * k;
  if (d < BLEND_TILT) return BLEND_NONE;
  a.armed = false, a.tipped = 0;
  return fabsf(dx) > fabsf(dy) ? (dx > 0 ? BLEND_RIGHT : BLEND_LEFT) : (dy > 0 ? BLEND_DOWN : BLEND_UP);
}

// Text centred across, its top at y, each dot of the font `scale` LEDs square.
inline void blend_text(BadgeGrb grb, int y, const char *s, int scale, const uint8_t rgb[3], float light) {
  uint8_t c[3];
  badge_colour(light, rgb, c);
  int x0 = (LED_W - badge_text_width(s) * scale) / 2;
  for (int i = 0; s[i]; i++)
    for (int row = 0; row < 5 * scale; row++)
      for (int col = 0; col < 3 * scale; col++) {
        int x = x0 + 4 * scale * i + col;
        if (badge_glyph(s[i]) >> 3 * (4 - row / scale) & 4 >> col / scale && x >= 0 && x < LED_W) led_set(grb, x, y + row, c);
      }
}

// The board: dim empty slots, the tiles sliding, then merges popping (a flash of their own colour, so the
// hue stays clear) and the new tile growing.
inline void blend_draw_board(const BlendApp &a, float light, BadgeGrb grb) {
  static const float SLOT[3] = {1, 1, 1};
  for (int c = 0; c < 16; c++)
    blend_rect(grb, blend_cx(c) - 4, blend_cy(c) - 4, blend_cx(c) + 4, blend_cy(c) + 4, SLOT, light);
  if (a.anim < BLEND_SLIDE_S) {
    float u = a.anim / BLEND_SLIDE_S, e = 1 - (1 - u) * (1 - u);
    for (int i = 0; i < a.slides; i++) {
      const BlendSlide &s = a.slide[i];
      blend_tile(grb, blend_cx(s.from) + (blend_cx(s.to) - blend_cx(s.from)) * e,
                 blend_cy(s.from) + (blend_cy(s.to) - blend_cy(s.from)) * e, 1, s.rank, light);
    }
    return;
  }
  float u = fminf(1, (a.anim - BLEND_SLIDE_S) / BLEND_POP_S);
  for (int c = 0; c < 16; c++) {
    if (!a.cell[c]) continue;
    bool merged = a.pop[c] == BLEND_MERGED;
    float s = merged ? 1 + 0.12f * sinf(3.14159f * u) : a.pop[c] == BLEND_NEW ? u : 1;
    blend_tile(grb, blend_cx(c), blend_cy(c), s, a.cell[c], light);
    if (merged && u < 1)
      blend_rect(grb, blend_cx(c) - 3 * s, blend_cy(c) - 3 * s, blend_cx(c) + 3 * s, blend_cy(c) + 3 * s,
                 BLEND_LADDER[a.cell[c] - 1], light * 0.65f * (1 - u));
  }
}

// Above the board: the score, the best, and the ladder with the colours reached so far lit.
inline void blend_draw_head(const BlendApp &a, const BadgeFrame &f, BadgeGrb grb) {
  char n[16];
  snprintf(n, sizeof n, "%u", (unsigned)(a.score > 99999 ? 99999 : a.score));
  blend_text(grb, 1, n, 2, BLEND_TEXT, f.light);
  snprintf(n, sizeof n, "BEST %u", (unsigned)*f.best);
  if (!a.record || fmodf(a.t, 0.8f) < 0.55f) blend_text(grb, 13, n, 1, a.record ? BLEND_TEXT : BLEND_GREY, f.light);
  for (int r = 1; r <= BLEND_RANKS; r++) {
    float x = 4 + 3 * (r - 1);
    blend_rect(grb, x, 19, x + 2, 22, BLEND_LADDER[r - 1], f.light * (r <= a.top ? 1 : 0.15f));
  }
}

// The start screen: the name in the ladder's colours, two tiles merging up it, the controls, the best.
inline void blend_draw_title(const BlendApp &a, const BadgeFrame &f, BadgeGrb grb) {
  static const char NAME[] = "BLEND";
  for (int i = 0; i < 5; i++) {
    char s[2] = {NAME[i], 0};
    const float *l = BLEND_LADDER[2 * i];
    uint8_t rgb[3] = {(uint8_t)l[0], (uint8_t)l[1], (uint8_t)l[2]}, c[3];
    badge_colour(f.light, rgb, c);
    badge_text(grb, 10 + 4 * i, 2, s, c);
  }
  // Every 1.2 s two tiles of a colour slide together and pop into the next.
  float p = fmodf(a.t, 1.2f) / 1.2f;
  int r = 1 + (int)(a.t / 1.2f) % (BLEND_RANKS - 1);
  if (p < 0.55f) {
    float e = badge_clamp((p - 0.35f) / 0.2f, 0, 1), apart = 10 * (1 - e * e);
    blend_tile(grb, 20 - apart, 14, 1, r, f.light), blend_tile(grb, 20 + apart, 14, 1, r, f.light);
  } else {
    blend_tile(grb, 20, 14, 1 + 0.25f * sinf(3.14159f * fminf(1, (p - 0.55f) / 0.15f)), r + 1, f.light);
  }
  blend_text(grb, 22, "TILT:SLIDE", 1, BLEND_GREY, f.light);
  blend_text(grb, 29, "TOP:UP", 1, BLEND_GREY, f.light);
  blend_text(grb, 36, "BTM:DOWN", 1, BLEND_GREY, f.light);
  blend_text(grb, 43, "M+T:LEFT", 1, BLEND_GREY, f.light);
  blend_text(grb, 50, "M+B:RIGHT", 1, BLEND_GREY, f.light);
  char n[16];
  snprintf(n, sizeof n, "BEST %u", (unsigned)*f.best);
  blend_text(grb, 58, n, 1, BLEND_TEXT, f.light);
}

inline void blend_app_start(void *state, uint32_t seed) {
  BlendApp &a = *(BlendApp *)state;
  a.rng = seed, a.quiet = BLEND_QUIET_S;
}

inline void blend_app_frame(void *state, BadgeFrame &f, BadgeGrb grb) {
  BlendApp &a = *(BlendApp *)state;
  a.t += f.dt, a.anim += f.dt;
  uint8_t dir = blend_tilt(a, f);
  if (a.mode == BLEND_PLAY) {
    if (f.pressed & BADGE_TOP) dir = f.held & BADGE_MIDDLE ? BLEND_LEFT : BLEND_UP;
    else if (f.pressed & BADGE_BOTTOM) dir = f.held & BADGE_MIDDLE ? BLEND_RIGHT : BLEND_DOWN;
    if (dir != BLEND_NONE) blend_move(a, dir, f.best);
  } else if ((a.wait -= f.dt) <= 0 && f.pressed) {
    blend_new(a);
  }
  memset(grb, 0, sizeof(BadgeGrb));
  if (a.mode == BLEND_TITLE) return blend_draw_title(a, f, grb);
  blend_draw_head(a, f, grb);
  blend_draw_board(a, f.light * (a.mode == BLEND_OVER ? badge_clamp(a.wait + 0.3f, 0.3f, 1) : 1), grb);
  if (a.mode == BLEND_OVER && a.wait < 0.5f) {
    static const uint8_t DARK[3] = {0, 0, 0};
    for (int y = 40; y < 49; y++)
      for (int x = 0; x < LED_W; x++) led_set(grb, x, y, DARK);
    blend_text(grb, 42, "OVER", 1, BLEND_AMBER, f.light);
  }
}

constexpr BadgeApp APP_BLEND = {"BLEND", BADGE_PLAY, sizeof(BlendApp), true, blend_app_start, blend_app_frame};
