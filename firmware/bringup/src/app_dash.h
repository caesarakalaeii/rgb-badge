// Dash: a rhythm runner, played with the badge turned its top edge to the
// left. A glowing cube slides through the Bilu-Factory's machine halls at a
// steady pace, the obstacles set to a beat. The middle button jumps the
// moment it goes down, and held it jumps again at every landing. Spikes and
// gaps end the run, blocks are to land on, not to run into; yellow pads
// throw the cube high and portals turn gravity over and back. Three levels
// and an endless run of random pieces (top and bottom choose); a crash
// starts the run again at once and counts the attempts. With SOUND on the
// backdrop pulses to the music, else to the levels' own beat. The best:
// each level's furthest %, kept while the app runs, and the endless
// distance in tiles, kept over power cycles.
#pragma once
#include <stdio.h>
#include "badge_app.h"
#include "mascot.h"

// The world is a grid of tiles 4 LEDs square, 10 rows high: the whole height
// of the wide picture (badge_set_wide). In tiles and seconds:
constexpr int DASH_TILE = 4, DASH_ROWS = 10;
constexpr float DASH_SPEED = 9;                  // the cube's pace: at 135 beats a minute, 4 tiles a beat
constexpr float DASH_G = 95, DASH_JUMP = 20.4f;  // gravity, and a jump's speed: 2.2 tiles high, a beat long
constexpr float DASH_PAD = 27;                   // a pad's throw: 3.8 tiles high
constexpr float DASH_FALL = 26;                  // the fastest fall
constexpr float DASH_LAND = 0.3f;                // how far into a block the cube may come and still land on it
constexpr float DASH_HALF = 0.45f;               // half the cube's width against blocks (drawn, it is 1 wide)
constexpr float DASH_SPIKE = 0.35f;              // half its size against spikes, whose points are spared too
constexpr float DASH_VIEW = 4;                   // the cube's distance from the picture's left edge
constexpr float DASH_BOOM = 0.9f;                // from a crash to the next attempt
constexpr int DASH_RING = 64, DASH_AHEAD = 24;   // endless: the columns kept, and made ahead of the cube

// The kinds of column the levels are written in: a key, then the tiles from
// the top row down. '#' block, '^' spike pointing up, 'v' down, 'p' pad,
// 'U' a portal to the ceiling, 'D' back to the floor. The floor is the
// bottom two rows, the ceiling (where there is one) the top two.
constexpr const char *DASH_COLUMNS[] = {
    " ........##",  // floor
    "_..........",  // gap
    "^.......^##",  // spike
    "#.......###",  // a block
    "2......####",  // two blocks high
    "3.....#####",  // three
    "=......#.##",  // a slab a tile over the floor: run under it or on it
    "-.....#..##",  // a slab two tiles over the floor
    "m......#^##",  // a slab over a spike
    "o......#...",  // a slab over a gap
    "p.......p##",  // a pad
    "U##UUUUUU##",  // a portal up, where a ceiling starts
    "D##DDDDDD##",  // a portal down
    "[##......##",  // floor and ceiling
    "v##v.....##",  // a spike from the ceiling
    "T###.....##",  // a block from the ceiling
    "Y####....##",  // two
    "A##.....^##",  // a spike on the floor, under a ceiling
    "(##........",  // ceiling over a gap
    "w##.#....##",  // a slab a tile under the ceiling
    "n##v#....##",  // ... over a spike
};

struct DashLevel {
  const char *name;
  float hue;  // of its blocks, 0 .. 1 round the colour circle
  const char *course;
};
// A column a character; the obstacles mostly fall on every fourth column, the beat.
constexpr DashLevel DASH_LEVEL[] = {
    {"1 BELT", 0.55f,
     "                "
     "   ^       ^    "
     "   ^   ^       #"
     "       #       ^"
     "^      __      #"
     "^       2       "
     "   ^^      ___  "
     "     p   33     "
     "   #   #   #    "
     "   ^^      ^    "
     "   2   ^   ^^   "
     "                "},
    {"2 VATS", 0.8f,
     "                "
     "   ^^      #^   "
     "   2   3        "
     "   ==mm==      ^"
     "^      ___     #"
     "  p  ---        "
     "   #   #   #^^  "
     "   U[[[[[[v[[[[["
     "T[[[[vv[[[[[D   "
     "   ^^      ^^   "
     "     oo__oo     "
     "   ^   ^^   ^   "
     "                "},
    {"3 CORE", 0.02f,
     "                "
     "   ^^^     #^^  "
     "   2   3   ^^^  "
     "     p -----^^--"
     "--     ___ ___  "
     "  ==mmmm==   ^^ "
     "   U[[[[[[v[[[vv"
     "[[T[[[[Y[[[((((["
     "[[vv[[[D      ^^"
     "^  #   2   3  __"
     "_   oo__oo__oo  "
     "  p  ---^^---   "
     "   ^   ^^  ^^^  "
     "                "},
};
constexpr int DASH_LEVELS = sizeof DASH_LEVEL / sizeof *DASH_LEVEL, DASH_ENDLESS = DASH_LEVELS;

// The endless run: pieces put together at random, easiest first, the harder
// ones coming in with the distance; each starts and ends on the floor.
constexpr const char *DASH_PIECES[] = {
    "^", "#", "__", "#   #", "2", "==", "^   ^",
    "^^", "#^", "___", "#  2", "p   33", "==mm==", "^   ^^",
    "2   3", "oo__oo", "#^^", "U[[[[[v[[[[T[[[[[D", "p  ---m--", "^^^", "U[[[[vv[[[[(([[D",
};
constexpr int DASH_PIECE_COUNT = sizeof DASH_PIECES / sizeof *DASH_PIECES;

enum : uint8_t { DASH_SELECT, DASH_RUN, DASH_DONE };

struct DashApp {
  uint32_t rng, seed;  // seed: the endless run's pieces this attempt
  uint8_t screen, mode;  // mode: a level, or DASH_ENDLESS
  bool grounded, dead;
  int8_t grav;           // 1 falling to the floor, -1 to the ceiling
  float x, y, vy;        // the cube's middle, in tiles from the top left of column 0
  float angle;           // its turn, radians
  float boom;            // seconds since the crash
  float t, pulse;        // seconds on; what is left of a beat
  int attempt, len;      // len: the level's columns
  int made;              // endless: columns made so far
  uint8_t best[DASH_LEVELS];  // each level's best % while the app runs
  bool record;           // the last crash beat the best
  char ring[DASH_RING];  // endless: the columns' keys
  MascotEar ear;
  float heard;  // seconds the ear has listened: it needs a few to find the fan's level
};

// The tiles of a column kind, top row first, or null for a key there is none of.
inline const char *dash_rows(char key) {
  for (const char *c : DASH_COLUMNS)
    if (*c == key) return c + 1;
  return nullptr;
}

// The tiles of column c: before the start and past the end, floor.
inline const char *dash_column(const DashApp &a, int c) {
  char key = ' ';
  if (a.mode == DASH_ENDLESS) key = c >= 0 && c < a.made && c >= a.made - DASH_RING ? a.ring[c % DASH_RING] : ' ';
  else if (c >= 0 && c < a.len) key = DASH_LEVEL[a.mode].course[c];
  return dash_rows(key);
}
inline char dash_tile(const DashApp &a, int c, int r) { return r < 0 || r >= DASH_ROWS ? '.' : dash_column(a, c)[r]; }

// Endless: pieces on until the course reaches DASH_AHEAD columns past the cube.
inline void dash_make(DashApp &a) {
  while (a.made < a.x + DASH_AHEAD) {
    float hard = fminf(1, 0.25f + a.made / 600.f);
    int gap = 3 + (int)(4 * (1 - hard) * badge_random(a.seed) + 0.5f);
    const char *p = DASH_PIECES[(int)(badge_random(a.seed) * DASH_PIECE_COUNT * hard)];
    for (int i = 0; i < gap; i++, a.made++) a.ring[a.made % DASH_RING] = ' ';
    for (; *p; p++, a.made++) a.ring[a.made % DASH_RING] = *p;
  }
}

// The cube back at the start, for the next attempt.
inline void dash_restart(DashApp &a) {
  a.x = 0.5f, a.y = DASH_ROWS - 2.5f, a.vy = 0, a.grav = 1, a.angle = 0;
  a.grounded = true, a.dead = a.record = false, a.boom = 0;
  if (a.mode == DASH_ENDLESS) a.seed = (uint32_t)(badge_random(a.rng) * 4294967040.f), a.made = 0, dash_make(a);
}

inline void dash_begin(DashApp &a) {
  a.screen = DASH_RUN, a.attempt = 1;
  a.len = a.mode == DASH_ENDLESS ? 0 : (int)strlen(DASH_LEVEL[a.mode].course);
  dash_restart(a);
}

// Whether the boxes [x0, x1] by [y0, y1] and the cube's of half size h overlap.
inline bool dash_hits(const DashApp &a, float h, float x0, float y0, float x1, float y1) {
  return a.x + h > x0 && a.x - h < x1 && a.y + h > y0 && a.y - h < y1;
}

// One step of the cube, h seconds: on, down (or up), landing on blocks or bumping into them, crashing.
inline void dash_move(DashApp &a, float h) {
  a.x += DASH_SPEED * h;
  a.vy = badge_clamp(a.vy + a.grav * DASH_G * h, -DASH_FALL, DASH_FALL);
  a.y += a.vy * h;
  a.grounded = false;
  int c0 = (int)floorf(a.x - 1), r0 = (int)floorf(a.y - 1);
  for (int pass = 0; pass < 2; pass++)
    for (int c = c0; c <= c0 + 2; c++)
      for (int r = r0; r <= r0 + 2; r++) {
        if (dash_tile(a, c, r) != '#') continue;
        bool over = a.x + DASH_HALF > c && a.x - DASH_HALF < c + 1;
        if (pass == 0 && over && a.y + 0.5f > r && a.y - 0.5f < r + 1) {
          // Its face on the side gravity pulls to, and on the other: landing, or bumping the head.
          float feet = a.grav > 0 ? r : r + 1, head = a.grav > 0 ? r + 1 : r;
          if (a.vy * a.grav >= 0 && (a.y + 0.5f * a.grav - feet) * a.grav <= DASH_LAND)
            a.y = feet - 0.5f * a.grav, a.vy = 0, a.grounded = true;
          else if (a.vy * a.grav < 0 && (head - (a.y - 0.5f * a.grav)) * a.grav <= DASH_LAND)
            a.y = head + 0.5f * a.grav, a.vy = 0;
        }
        if (pass == 1 && over && a.y + 0.499f > r && a.y - 0.499f < r + 1) a.dead = true;  // into its side
      }
  for (int c = c0; c <= c0 + 2; c++)
    for (int r = r0; r <= r0 + 2; r++) switch (dash_tile(a, c, r)) {
        case '^': a.dead |= dash_hits(a, DASH_SPIKE, c + 0.38f, r + 0.45f, c + 0.62f, r + 1); break;
        case 'v': a.dead |= dash_hits(a, DASH_SPIKE, c + 0.38f, r, c + 0.62f, r + 0.55f); break;
        case 'p':
          if (a.vy * a.grav >= 0 && dash_hits(a, DASH_HALF, c, r + 0.6f, c + 1, r + 1)) a.vy = -DASH_PAD, a.grounded = false;
          break;
      }
  char here = dash_tile(a, (int)floorf(a.x), (int)floorf(a.y));
  if (here == 'U' || here == 'D') a.grav = here == 'U' ? -1 : 1;
  a.dead |= a.y > DASH_ROWS + 0.5f || a.y < -0.5f;  // fell out through a gap
}

// The physics of a frame: a jump if the button is held on the ground, then small steps.
inline void dash_step(DashApp &a, float dt, bool held) {
  if (a.dead) return;
  if (a.mode == DASH_ENDLESS) dash_make(a);
  if (held && a.grounded) a.vy = -a.grav * DASH_JUMP, a.grounded = false;
  int n = (int)ceilf(dt * 240);
  for (int i = 0; i < n && !a.dead; i++) dash_move(a, dt / n);
  // A quarter turn a jump, the way it goes; on the ground it settles square.
  const float quarter = 3.14159265f / 2;
  if (a.grounded) a.angle += (quarter * roundf(a.angle / quarter) - a.angle) * fminf(1, dt * 25);
  else a.angle += a.grav * quarter * DASH_G / (2 * DASH_JUMP) * dt;
}

// How far into the level, 0 .. 100.
inline int dash_percent(const DashApp &a) { return a.len ? (int)badge_clamp(100 * a.x / a.len, 0, 100) : 0; }

// --- Drawing, on the wide picture ---

// Text in the 3 by 5 font (and a % sign), on a dark band so the world does not hide it.
inline int dash_text(BadgeGrb grb, int x, int y, const char *s, const uint8_t rgb[3], bool band = true) {
  static const uint8_t DARK[3] = {0, 0, 0};
  if (band)
    for (int yy = y - 1; yy <= y + 5; yy++)
      for (int xx = x - 1; xx <= x + badge_text_width(s); xx++) badge_set_wide(grb, xx, yy, DARK);
  for (; *s; s++, x += 4) {
    uint16_t g = *s == '%' ? 051245 : badge_glyph(*s);
    for (int row = 0; row < 5; row++)
      for (int col = 0; col < 3; col++)
        if (g >> 3 * (4 - row) & 4 >> col) badge_set_wide(grb, x + col, y + row, rgb);
  }
  return x;
}

// A colour of full brightness round the colour circle (0 .. 1), each channel 0 .. 1.
inline void dash_hue(float h, float rgb[3]) {
  h = (h - floorf(h)) * 6;
  rgb[0] = badge_clamp(fabsf(h - 3) - 1, 0, 1);
  rgb[1] = badge_clamp(2 - fabsf(h - 2), 0, 1);
  rgb[2] = badge_clamp(2 - fabsf(h - 4), 0, 1);
}

// How much of each LED of a tile a spike covers, in eighths, point up; and a pad.
constexpr uint8_t DASH_SPIKE_ART[4][4] = {{0, 6, 6, 0}, {1, 8, 8, 1}, {5, 8, 8, 5}, {8, 8, 8, 8}};
constexpr uint8_t DASH_PAD_ART[4][4] = {{0, 0, 0, 0}, {0, 0, 0, 0}, {0, 3, 3, 0}, {5, 8, 8, 5}};

// The world at LED (X, y), X counted from column 0's left edge: its colour, and how much of the LED it covers.
inline float dash_world(const DashApp &a, int X, int y, const char *col, const char *left, const char *right,
                        const float hue[3], float rgb[3]) {
  int r = y / DASH_TILE, v = y % DASH_TILE, u = X - DASH_TILE * (int)floorf((float)X / DASH_TILE);
  auto solid = [&](const char *c, int row) { return row < 0 || row >= DASH_ROWS || c[row] == '#'; };
  static const float WHITE[3] = {13, 12, 11}, PAD[3] = {14, 10, 0}, UP[3] = {12, 0, 11}, DOWN[3] = {0, 10, 12};
  const float *c = WHITE;
  float k = 0;
  rgb[0] = rgb[1] = rgb[2] = 0;
  switch (col[r]) {
    case '#': {  // a bright rim where the block meets air, a dim fill
      bool rim = (u == 0 && !solid(left, r)) || (u == 3 && !solid(right, r)) || (v == 0 && !solid(col, r - 1)) ||
                 (v == 3 && !solid(col, r + 1));
      float b = rim ? 9 * (1 + 0.4f * a.pulse) : 1.2f;
      for (int i = 0; i < 3; i++) rgb[i] = hue[i] * b;
      return 1;
    }
    case '^': k = DASH_SPIKE_ART[v][u] / 8.f; break;
    case 'v': k = DASH_SPIKE_ART[3 - v][u] / 8.f; break;
    case 'p': k = DASH_PAD_ART[v][u] / 8.f, c = PAD; break;
    case 'U':
    case 'D': {  // a bar of light, stripes running the way it sends the cube
      if (u != 1 && u != 2) return 0;
      float run = y + (col[r] == 'U' ? 1 : -1) * a.t * 24;
      k = run - 6 * floorf(run / 6) < 3 ? 1 : 0.4f, c = col[r] == 'U' ? UP : DOWN;
      break;
    }
    default: return 0;
  }
  for (int i = 0; i < 3; i++) rgb[i] = c[i] * k;
  return k;
}

// The cube: a square turned by `angle`, edges smoothed, a bright rim round a dark face. k fades it.
inline void dash_cube(BadgeGrb grb, float cx, float cy, float angle, float k) {
  static const float RIM[3] = {9, 16, 0}, FACE[3] = {1, 3, 0};
  float cs = cosf(angle), sn = sinf(angle);
  for (int y = (int)floorf(cy - 3); y <= cy + 3; y++)
    for (int x = (int)floorf(cx - 3); x <= cx + 3; x++) {
      float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
      float d = fmaxf(fabsf(dx * cs + dy * sn), fabsf(dy * cs - dx * sn));  // the square's own distance
      badge_put_wide(grb, x, y, RIM, k * badge_clamp(2.5f - d, 0, 1));
      badge_put_wide(grb, x, y, FACE, k * badge_clamp(1.3f - d, 0, 1));
    }
}

inline void dash_draw_run(const DashApp &a, const BadgeFrame &f, BadgeGrb grb) {
  float hue[3];
  dash_hue(a.mode == DASH_ENDLESS ? a.x / 400 : DASH_LEVEL[a.mode].hue, hue);
  float cam = (a.x - DASH_VIEW) * DASH_TILE;  // the world LED at the picture's left edge
  int base = (int)floorf(cam);
  float fr = cam - base;
  // The world a column of LEDs at a time, each LED of the picture the two world LEDs it spans blended:
  // it moves smoothly. Behind, the hall's pillars at half the pace, pulsing.
  float prev[WIDE_H][4], next[WIDE_H][4];
  for (int sx = -1; sx < WIDE_W; sx++) {
    int X = base + sx + 1, c = (int)floorf((float)X / DASH_TILE);
    const char *col = dash_column(a, c), *left = dash_column(a, c - 1), *right = dash_column(a, c + 1);
    for (int y = 0; y < WIDE_H; y++) next[y][3] = dash_world(a, X, y, col, left, right, hue, next[y]);
    if (sx >= 0) {
      float p = cam * 0.5f + sx;
      p -= 12 * floorf(p / 12);  // a pillar 2 LEDs wide every 12
      float pillar = (badge_clamp(2 - p, 0, 1) + badge_clamp(p - 11, 0, 1)) * (0.6f + 2.4f * a.pulse);
      for (int y = 0; y < WIDE_H; y++) {
        float cover = prev[y][3] * (1 - fr) + next[y][3] * fr, rgb[3];
        for (int i = 0; i < 3; i++)
          rgb[i] = fminf(LED_MAX_LEVEL, f.light * ((prev[y][i] * (1 - fr) + next[y][i] * fr) + hue[i] * pillar * (1 - cover)));
        uint8_t *led = led_pixel(grb, LED_W - 1 - y, sx);
        led[0] = (uint8_t)(rgb[1] + 0.5f), led[1] = (uint8_t)(rgb[0] + 0.5f), led[2] = (uint8_t)(rgb[2] + 0.5f);
      }
    }
    memcpy(prev, next, sizeof prev);
  }
  // The attempt, written on the hall near the start.
  char n[24];
  static const uint8_t GREY[3] = {5, 5, 5}, LIME[3] = {9, 16, 0}, WHITE[3] = {10, 10, 10};
  uint8_t c[3];
  badge_colour(f.light, GREY, c);
  snprintf(n, sizeof n, "ATTEMPT %d", a.attempt);
  dash_text(grb, (int)lroundf(DASH_TILE * 1.5f - cam), 3, n, c, false);

  float cx = DASH_VIEW * DASH_TILE, cy = a.y * DASH_TILE;
  if (!a.dead) {
    dash_cube(grb, cx, cy, a.angle, f.light);
  } else {  // in pieces, flying apart and fading
    static const float LIMEF[3] = {9, 16, 0};
    float s = a.boom, fade = f.light * badge_clamp(1 - s / 0.7f, 0, 1);
    dash_cube(grb, cx, cy, a.angle, f.light * badge_clamp(1 - s * 8, 0, 1));
    for (int i = 0; i < 10; i++) {
      float dir = i * 0.628f + 0.3f, v = 14 + 9 * (i % 3);
      badge_put_wide(grb, (int)lroundf(cx + cosf(dir) * v * s), (int)lroundf(cy + sinf(dir) * v * s + a.grav * 30 * s * s), LIMEF, fade);
    }
  }

  // Along the top, how far into the level, the best so far marked; or the endless distance.
  if (a.mode == DASH_ENDLESS) {
    snprintf(n, sizeof n, "%d", (int)a.x);
    badge_colour(f.light, GREY, c);
    dash_text(grb, WIDE_W - badge_text_width(n), 0, n, c);
  } else {
    static const float TRACK[3] = {1, 1, 1}, FILL[3] = {6, 12, 0}, MARK[3] = {12, 12, 12};
    int done = dash_percent(a) * WIDE_W / 100, mark = a.best[a.mode] * WIDE_W / 100;
    for (int x = 0; x < WIDE_W; x++) badge_put_wide(grb, x, 0, x < done ? FILL : x == mark && mark ? MARK : TRACK, f.light);
  }
  if (a.dead) {  // how far this attempt got, and the best
    if (a.mode == DASH_ENDLESS) snprintf(n, sizeof n, "%d", (int)a.x);
    else snprintf(n, sizeof n, "%d%%", dash_percent(a));
    badge_colour(f.light, a.record ? LIME : WHITE, c);
    dash_text(grb, (WIDE_W - badge_text_width(n)) / 2, 12, n, c);
    if (a.mode == DASH_ENDLESS) snprintf(n, sizeof n, "BEST %u", (unsigned)*f.best);
    else snprintf(n, sizeof n, "BEST %d%%", a.best[a.mode]);
    badge_colour(f.light, GREY, c);
    dash_text(grb, (WIDE_W - badge_text_width(n)) / 2, 20, n, c);
  }
}

// The start screen: the level to play (top and bottom choose) and its best, the cube hopping; or a finished level.
inline void dash_draw_menu(const DashApp &a, const BadgeFrame &f, BadgeGrb grb) {
  static const uint8_t LIME[3] = {9, 16, 0}, GREY[3] = {5, 5, 5}, DIM[3] = {3, 3, 3};
  uint8_t c[3];
  char n[24];
  auto line = [&](int y, const char *s, const uint8_t rgb[3]) {
    badge_colour(f.light, rgb, c);
    dash_text(grb, (WIDE_W - badge_text_width(s)) / 2, y, s, c, false);
  };
  float hue[3], ground[3];
  dash_hue(a.mode == DASH_ENDLESS ? a.t / 20 : DASH_LEVEL[a.mode].hue, hue);
  for (int i = 0; i < 3; i++) ground[i] = hue[i] * 9;
  for (int x = 0; x < WIDE_W; x++) badge_put_wide(grb, x, 36, ground, f.light);
  float phase = fmodf(a.t, 0.9f) / 0.9f, hop = fminf(1, phase * 2);
  dash_cube(grb, 56, 34 - 2.2f * DASH_TILE * 4 * hop * (1 - hop), 3.14159265f / 2 * hop, f.light);
  if (a.screen == DASH_DONE) {
    line(2, DASH_LEVEL[a.mode].name, GREY);
    line(9, "COMPLETE", LIME);
    snprintf(n, sizeof n, a.attempt == 1 ? "%d ATTEMPT" : "%d ATTEMPTS", a.attempt);
    line(16, n, GREY);
    return;
  }
  line(2, "DASH", LIME);
  line(10, a.mode == DASH_ENDLESS ? "ENDLESS" : DASH_LEVEL[a.mode].name, GREY);
  badge_colour(f.light, DIM, c);
  dash_text(grb, 1, 10, "<", c, false), dash_text(grb, WIDE_W - 4, 10, ">", c, false);
  if (a.mode == DASH_ENDLESS) snprintf(n, sizeof n, "BEST %u", (unsigned)*f.best);
  else snprintf(n, sizeof n, "BEST %d%%", a.best[a.mode]);
  line(18, n, GREY);
  line(26, "MID:GO", DIM);
}

inline void dash_app_start(void *state, uint32_t seed) {
  DashApp &a = *(DashApp *)state;
  a.rng = seed;
  mascot_ear_begin(a.ear);
}

inline void dash_app_frame(void *state, BadgeFrame &f, BadgeGrb grb) {
  DashApp &a = *(DashApp *)state;
  a.t += f.dt;
  // The beat: the music's if there is some, else every fourth column of the run, as the levels are set.
  bool beat;
  mascot_listen(a.ear, f.sound, f.sound_n, f.dt, beat);
  a.heard += f.sound_n ? f.dt : 0;
  if (a.heard < 4) beat = false;  // the fan coming up, the ear finding its level
  float was = a.x;

  if (a.screen == DASH_SELECT) {
    if (f.pressed & BADGE_TOP) a.mode = (a.mode + DASH_LEVELS) % (DASH_LEVELS + 1);
    if (f.pressed & BADGE_BOTTOM) a.mode = (a.mode + 1) % (DASH_LEVELS + 1);
    if (f.pressed & BADGE_MIDDLE) dash_begin(a), was = a.x;
  } else if (a.screen == DASH_DONE) {
    if (f.pressed) a.screen = DASH_SELECT;
  } else if (f.pressed & (BADGE_TOP | BADGE_BOTTOM)) {
    a.screen = DASH_SELECT;
  } else if (a.dead) {
    if ((a.boom += f.dt) > DASH_BOOM) dash_restart(a), a.attempt++, was = a.x;
  } else {
    dash_step(a, f.dt, f.held & BADGE_MIDDLE);
    if (a.mode != DASH_ENDLESS && a.x >= a.len) {
      a.screen = DASH_DONE, a.best[a.mode] = 100;
    } else if (a.dead && a.mode == DASH_ENDLESS) {
      if ((int)a.x > *f.best) *f.best = (uint16_t)fminf(a.x, 65535), a.record = true;
    } else if (a.dead && dash_percent(a) > a.best[a.mode]) {
      a.best[a.mode] = (uint8_t)dash_percent(a), a.record = true;
    }
  }
  if (a.ear.since_beat > 3 ? floorf(a.x / 4) != floorf(was / 4) || (a.screen != DASH_RUN && fmodf(a.t, 0.444f) < f.dt) : beat)
    a.pulse = 1;
  a.pulse *= expf(-6 * f.dt);

  memset(grb, 0, sizeof(BadgeGrb));
  if (a.screen == DASH_RUN) dash_draw_run(a, f, grb);
  else dash_draw_menu(a, f, grb);
}

constexpr BadgeApp APP_DASH = {"DASH", BADGE_PLAY, sizeof(DashApp), true, dash_app_start, dash_app_frame};
