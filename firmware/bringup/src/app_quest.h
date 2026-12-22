// Quest: a side-scrolling platformer, played with the badge turned its top
// edge to the left. Caesar in miniature runs and jumps through the
// Bilu-Factory's halls, over pipes, catwalks, conveyor belts and vats of hot
// sludge, collecting glowing goo drops and stomping rogue cleaning bots and
// sparks on his way to each hall's exit. Top runs left, bottom right (or
// leaning the badge: top switches it on the start screen); the middle button
// jumps the moment it goes down, higher the longer it is held. Three lives,
// one more for every 30 drops; the score is kept as the best.
#pragma once
#include <stdio.h>
#include "badge_app.h"

// The world is a grid of tiles 4 LEDs square, 10 rows high (the wide
// picture's height), 16 across the picture. In tiles and seconds:
constexpr int QUEST_TILE = 4, QUEST_ROWS = 10, QUEST_COLS = 128;  // QUEST_COLS: room for the longest hall
constexpr float QUEST_RUN = 6.5f, QUEST_ACCEL = 40, QUEST_STOP = 35;  // running: top speed, speeding up, slowing down
constexpr float QUEST_JUMP = 14.5f;                // a jump's speed up
constexpr float QUEST_G_HOLD = 32, QUEST_G = 85;   // gravity going up with the button held (3.3 tiles high), and else (1.2)
constexpr float QUEST_FALL = 16;                   // the fastest fall
constexpr float QUEST_BOUNCE = 10;                 // off a stomped foe, more with the button held
constexpr float QUEST_BELT = 2.5f;                 // a conveyor's pace
constexpr float QUEST_HALF = 0.35f, QUEST_TALL = 0.95f;  // the hero's half width, and height
constexpr float QUEST_GRACE = 0.1f;                // a jump still goes this long after running off an edge, or pressed this long before landing
constexpr float QUEST_BOT = 1.6f;                  // a cleaning bot's pace
constexpr float QUEST_LOOK = 2;                    // the camera looks this far ahead of the way the hero runs
constexpr float QUEST_TILT = 0.35f, QUEST_TILT_DEAD = 0.06f;  // radians of lean for full speed, and for none
constexpr float QUEST_DYING = 1.2f, QUEST_CLEARING = 2;       // seconds of a lost life, and of a hall's end
constexpr int QUEST_LIVES = 3, QUEST_FOES = 16, QUEST_UP = 30;  // QUEST_UP: drops for a life more

// A hall, row by row from the top: '#' steel, '=' pipe, '-' catwalk (stood
// on from above, jumped through from below), '<' '>' conveyor belts, 'V'
// sludge, 'o' a goo drop, 'c' a cleaning bot, 's' a spark, 'E' the exit
// (its lower half; the tile above it is drawn with it), '@' where the hero
// starts. The top row is left free for the score.
struct QuestLevel {
  const char *name;
  const char *rows[QUEST_ROWS];
};
constexpr QuestLevel QUEST_LEVEL[] = {
    {"1 INTAKE",
     {"....................................................................................",
      "....................................................................................",
      "....................................................................................",
      "....................................................................................",
      ".......o...................................................ooo......................",
      "......o.o...............o.o.o............................................s..........",
      "........................=====...---.......................#.....................E...",
      ".@..........#....c..........................c............##.............ooo.....E...",
      "#####################..#########...#############>>>>>>#####...######################",
      "#####################..#########...########################...######################"}},
    {"2 PIPEWORK",
     {"................................................................................................",
      "................................................................................................",
      "........................................................................ooo.....................",
      "..............oooo......................................................===.....................",
      "..............====.........o...............oo...oo............s......==.......c.................",
      "..........................===.................c.............................----................",
      ".........====............................##########...............==........................E...",
      ".@..ooo......c.....................c.....##########.................................c.......E...",
      "####################...##VVVVV#######################<<<<<<##...################################",
      "####################...######################################...################################"}},
    {"3 SLUDGE",
     {"....................................................................................................",
      "....................................................................................................",
      ".............................s......................................................................",
      "..............................................................s.............oooo....................",
      ".....................................................oo.....................----....................",
      ".......o......oo............====...............c......................................s.............",
      "..............--............................------.........==.............#......#..............E...",
      ".@...................c..##........##ooo............................c..c...#......#..............E...",
      "######VVV###VVVVVV########VVVVVVVV######VVV#VVVVVVVV#####VVVVVV############VVVVVV###################",
      "####################################################################################################"}},
    {"4 FURNACE",
     {"........................................................................................................",
      "........................................................................................................",
      ".......................................................................s................................",
      "..........................oo............................................................................",
      "................s........----...........................s................................o..............",
      "......................c..............................==.......s.........==..............................",
      "........ooo.........----..............##........##..................==.............................E....",
      ".@......................c.............##....c...##..........oooo...............c..c..#.............E....",
      "#####<<<<<<<<##...#############VVVVV####>>>>>>>>####....###<<<<<<##VVVVVVVV#############...#############",
      "###############...##################################....################################...#############"}},
};
constexpr int QUEST_LEVELS = sizeof QUEST_LEVEL / sizeof *QUEST_LEVEL;

enum : uint8_t { QUEST_TITLE, QUEST_PLAY, QUEST_CLEAR, QUEST_OVER };
enum : uint8_t { QUEST_BOT_FOE, QUEST_SPARK };

struct QuestFoe {
  float x, y;    // a bot's bottom middle, a spark's middle
  float hx, hy;  // a spark's home, which it hovers round
  float vx, t;   // a bot's pace; seconds about (a spark hovers by it, a bot's wheels turn)
  float gone;    // seconds since it was stomped; 0 while it is about
  uint8_t kind;
};

struct QuestApp {
  uint8_t screen, level;
  bool tilt;            // leaning the badge runs too
  bool middle;          // the middle button was down at the last frame
  bool ground, hold;    // standing; the jump button still held since the jump
  bool dead, won, record;
  float x, y, vx, vy;   // the hero's bottom middle, in tiles from the hall's top left
  float facing;         // -1 left, 1 right
  float coyote, buffer; // time left to jump after an edge, and of a press before landing
  float cam, look;      // the column at the picture's left edge; the camera's lead
  float t, timer;       // seconds on; seconds in this phase (a hall's start, a life lost, a hall cleared)
  float tilt0;          // the lean at the start of the game counts as upright
  int lives, drops, score, len, foes;
  QuestFoe foe[QUEST_FOES];
  char map[QUEST_ROWS][QUEST_COLS];
};

inline char quest_tile(const QuestApp &a, int c, int r) {
  if (c < 0 || c >= a.len) return '#';  // walls at both ends
  return r < 0 || r >= QUEST_ROWS ? '.' : a.map[r][c];
}
inline bool quest_solid(char t) { return t == '#' || t == '=' || t == '<' || t == '>'; }

// A hall into the map: its foes and the hero taken out to where they start.
inline void quest_load(QuestApp &a, const char *const rows[QUEST_ROWS]) {
  a.len = (int)strlen(rows[0]), a.foes = 0;
  a.dead = a.won = false, a.vx = a.vy = 0, a.facing = 1, a.hold = false, a.coyote = a.buffer = 0, a.timer = 0;
  for (int r = 0; r < QUEST_ROWS; r++)
    for (int c = 0; c < a.len; c++) {
      char t = a.map[r][c] = rows[r][c];
      if (t == '@') a.x = c + 0.5f, a.y = r + 1.f, a.map[r][c] = '.';
      if ((t == 'c' || t == 's') && a.foes < QUEST_FOES) {
        QuestFoe &f = a.foe[a.foes++];
        f = {c + 0.5f, t == 'c' ? r + 1.f : r + 0.5f, c + 0.5f, r + 0.5f, -QUEST_BOT, (float)c, 0, t == 'c' ? QUEST_BOT_FOE : QUEST_SPARK};
        a.map[r][c] = '.';
      }
    }
  a.ground = true;
  a.cam = badge_clamp(a.x - 6, 0, a.len - 16.f), a.look = 0;
}

// Calls each(column, row) for every tile the hero's box overlaps.
template <class Each>
inline void quest_overlap(const QuestApp &a, Each each) {
  for (int c = (int)floorf(a.x - QUEST_HALF); c <= (int)floorf(a.x + QUEST_HALF - 1e-4f); c++)
    for (int r = (int)floorf(a.y - QUEST_TALL); r <= (int)floorf(a.y - 1e-4f); r++) each(c, r);
}

// A step of the hero, dt seconds: dir -1 runs left, 1 right, 0 neither; jump: the button went down; held: it is down.
inline void quest_hero(QuestApp &a, float dt, float dir, bool jump, bool held) {
  a.buffer = jump ? QUEST_GRACE : a.buffer - dt;
  a.coyote = a.ground ? QUEST_GRACE : a.coyote - dt;
  a.hold &= held;
  if (a.buffer > 0 && a.coyote > 0) a.vy = -QUEST_JUMP, a.hold = true, a.ground = false, a.buffer = a.coyote = 0;
  float rate = (dir ? QUEST_ACCEL : QUEST_STOP) * dt;
  a.vx += badge_clamp(dir * QUEST_RUN - a.vx, -rate, rate);
  if (dir) a.facing = dir > 0 ? 1 : -1;
  float carry = 0;  // a belt under the feet
  if (a.ground)
    for (int c = (int)floorf(a.x - QUEST_HALF); c <= (int)floorf(a.x + QUEST_HALF); c++) {
      char t = quest_tile(a, c, (int)floorf(a.y + 0.01f));
      carry = t == '>' ? QUEST_BELT : t == '<' ? -QUEST_BELT : carry;
    }
  int n = (int)ceilf(dt * 240);
  for (int i = 0; i < n; i++) {
    float h = dt / n, move = a.vx + carry;
    a.x += move * h;
    quest_overlap(a, [&](int c, int r) {  // into a wall: back out to its face
      if (!quest_solid(quest_tile(a, c, r))) return;
      a.x = move > 0 ? c - QUEST_HALF - 1e-4f : c + 1 + QUEST_HALF + 1e-4f;
      a.vx = 0;
    });
    float was = a.y;
    a.vy = fminf(a.vy + (a.vy < 0 && a.hold ? QUEST_G_HOLD : QUEST_G) * h, QUEST_FALL);
    a.y += a.vy * h;
    a.ground = false;
    quest_overlap(a, [&](int c, int r) {  // onto a floor, or the head against a ceiling
      char t = quest_tile(a, c, r);
      if (a.vy >= 0 && (quest_solid(t) || (t == '-' && was <= r + 1e-3f))) a.y = (float)r, a.vy = 0, a.ground = true;
      else if (a.vy < 0 && quest_solid(t)) a.y = r + 1 + QUEST_TALL, a.vy = 0;
    });
  }
  quest_overlap(a, [&](int c, int r) {
    char t = quest_tile(a, c, r);
    if (t == 'V' && a.y > r + 0.25f) a.dead = true;  // into the sludge
    if (t == 'E') a.won = true;
    if (t == 'o') {
      a.map[r][c] = '.', a.score += 10;
      if (++a.drops % QUEST_UP == 0) a.lives++;
    }
  });
  if (a.y > QUEST_ROWS + 1) a.dead = true;  // down a pit
}

// The foes' step: bots roll along their floor and turn at walls and edges, sparks hover round their homes.
inline void quest_foes(QuestApp &a, float dt) {
  for (int i = 0; i < a.foes; i++) {
    QuestFoe &f = a.foe[i];
    if (f.gone) {
      f.gone += dt;
      continue;
    }
    f.t += dt;
    if (f.kind == QUEST_SPARK) {
      f.x = f.hx + 1.5f * sinf(f.t * 1.1f), f.y = f.hy + 0.8f * sinf(f.t * 2.6f);
      continue;
    }
    float to = f.x + f.vx * dt;
    int ahead = (int)floorf(to + (f.vx > 0 ? 0.5f : -0.5f)), row = (int)floorf(f.y - 0.5f);
    char under = quest_tile(a, ahead, row + 1);
    if (quest_solid(quest_tile(a, ahead, row)) || !(quest_solid(under) || under == '-')) f.vx = -f.vx;
    else f.x = to;
  }
}

// The hero against the foes: from above a stomp, else a life lost.
inline void quest_meet(QuestApp &a) {
  for (int i = 0; i < a.foes; i++) {
    QuestFoe &f = a.foe[i];
    if (f.gone) continue;
    float top = f.kind == QUEST_BOT_FOE ? f.y - 0.7f : f.y - 0.4f, bottom = f.kind == QUEST_BOT_FOE ? f.y : f.y + 0.4f;
    if (fabsf(a.x - f.x) > QUEST_HALF + 0.4f || a.y < top || a.y - QUEST_TALL > bottom) continue;
    if (a.vy > 0 && a.y < top + 0.5f) {
      f.gone = 1e-3f, a.score += 50;
      a.vy = -(a.middle ? QUEST_JUMP : QUEST_BOUNCE), a.hold = a.middle;
    } else {
      a.dead = true;
    }
  }
}

inline void quest_start_level(QuestApp &a) {
  quest_load(a, QUEST_LEVEL[a.level].rows);
  a.screen = QUEST_PLAY;
}

// --- Drawing, on the wide picture ---

// Text in the 3 by 5 font, on a dark band unless band is false.
inline void quest_text(BadgeGrb grb, int x, int y, const char *s, const uint8_t rgb[3], bool band = true) {
  static const uint8_t DARK[3] = {0, 0, 0};
  if (band)
    for (int yy = y - 1; yy <= y + 5; yy++)
      for (int xx = x - 1; xx <= x + badge_text_width(s); xx++) badge_set_wide(grb, xx, yy, DARK);
  for (; *s; s++, x += 4)
    for (int row = 0; row < 5; row++)
      for (int col = 0; col < 3; col++)
        if (badge_glyph(*s) >> 3 * (4 - row) & 4 >> col) badge_set_wide(grb, x + col, y + row, rgb);
}
inline void quest_centre(BadgeGrb grb, int y, const char *s, const uint8_t rgb[3], float light, bool band = true) {
  uint8_t c[3];
  badge_colour(light, rgb, c);
  quest_text(grb, (WIDE_W - badge_text_width(s)) / 2, y, s, c, band);
}

constexpr float QUEST_STEEL[3] = {3, 4, 7}, QUEST_LIME[3] = {9, 16, 0}, QUEST_SLUDGE[3] = {12, 3, 0},
                QUEST_BELT_C[3] = {9, 6, 0}, QUEST_PIPE[3] = {8, 4, 1}, QUEST_GRATE[3] = {4, 4, 5};

// The hall at LED (X, y), X counted from column 0's left edge: its colour, and how much of the LED it covers.
inline float quest_world(const QuestApp &a, int X, int y, float rgb[3]) {
  int c = X >> 2, u = X & 3, r = y / QUEST_TILE, v = y % QUEST_TILE;  // X is never below 0
  char t = quest_tile(a, c, r);
  const float *col = QUEST_STEEL;
  float k = 0;
  switch (t) {
    case '#': {  // a bright rim where the steel meets air, brightest on top; a dim fill
      auto air = [&](int dc, int dr) { return !quest_solid(quest_tile(a, c + dc, r + dr)); };
      bool top = v == 0 && air(0, -1);
      bool rim = top || (u == 0 && air(-1, 0)) || (u == 3 && air(1, 0)) || (v == 3 && air(0, 1));
      k = top ? 1.6f : rim ? 1 : 0.3f;
      break;
    }
    case '=': {  // a pipe three LEDs thick, a shine on top, a flange at each tile's left
      static const float shade[4] = {1.1f, 0.5f, 0.2f, 0};
      col = QUEST_PIPE, k = u == 0 ? (v == 3 ? 0.3f : 1.3f) : shade[v];
      if (!k) return rgb[0] = rgb[1] = rgb[2] = 0;
      break;
    }
    case '-':
      if (v != 0) return 0;
      col = QUEST_GRATE, k = (X & 1) ? 1 : 0.4f;
      break;
    case '<':
    case '>': {  // a belt: stripes running its way on top, dark below
      if (v == 0) {
        float run = X - (t == '>' ? 1 : -1) * a.t * QUEST_BELT * QUEST_TILE;
        col = QUEST_BELT_C, k = run - 4 * floorf(run / 4) < 2 ? 1 : 0.3f;
      } else {
        k = v == 3 ? 0.3f : 0.15f;
      }
      break;
    }
    case 'V': {  // hot sludge: a rippling surface, darker below
      col = QUEST_SLUDGE;
      bool surface = quest_tile(a, c, r - 1) != 'V';
      k = surface ? (v == 0 ? 0 : v == 1 ? 0.75f + 0.25f * sinf(X * 1.3f + a.t * 5) : 0.45f) : 0.35f;
      break;
    }
    default:
      rgb[0] = rgb[1] = rgb[2] = 0;
      return 0;
  }
  for (int i = 0; i < 3; i++) rgb[i] = col[i] * k;
  return 1;
}

// A sprite from rows of characters, one LED each, its top left at (x, y); `flip` mirrors it.
inline void quest_sprite(BadgeGrb grb, int x, int y, const char *const rows[], int h, bool flip, float light, float fade = 1) {
  static const float HAIR[3] = {7, 3, 1}, SKIN[3] = {11, 6, 3}, EYE[3] = {1, 0, 0}, PANTS[3] = {3, 3, 6},
                     WHITE[3] = {7, 8, 9}, RED[3] = {14, 0, 0}, WHEEL[3] = {2, 2, 2};
  for (int r = 0; r < h; r++) {
    int w = (int)strlen(rows[r]);
    for (int i = 0; i < w; i++) {
      const float *c = nullptr;
      switch (rows[r][flip ? w - 1 - i : i]) {
        case 'h': c = HAIR; break;
        case 's': c = SKIN; break;
        case 'e': c = EYE; break;
        case 'g': c = QUEST_LIME; break;
        case 'p': c = PANTS; break;
        case 'w': c = WHITE; break;
        case 'r': c = RED; break;
        case 'k': c = WHEEL; break;
      }
      if (c) badge_put_wide(grb, x + i, y + r, c, light * fade);
    }
  }
}

inline void quest_draw_play(const QuestApp &a, const BadgeFrame &f, BadgeGrb grb) {
  float cam = a.cam * QUEST_TILE;  // the hall's LED at the picture's left edge
  int base = (int)floorf(cam);
  float fr = cam - base;
  // The hall a column of LEDs at a time, each LED of the picture the two LEDs of the hall it spans
  // blended, so it scrolls smoothly; behind, pipes on the back wall at half the pace.
  float prev[WIDE_H][4], next[WIDE_H][4];
  static const float BACK[3] = {1, 1, 1.5f};
  for (int sx = -1; sx < WIDE_W; sx++) {
    for (int y = 0; y < WIDE_H; y++) next[y][3] = quest_world(a, base + sx + 1, y, next[y]);
    if (sx >= 0) {
      float p = cam * 0.5f + sx;
      p -= 24 * floorf(p / 24);  // a pipe 2 LEDs wide every 24, its joints every 8 LEDs down
      float pipe = badge_clamp(2 - p, 0, 1) + badge_clamp(p - 23, 0, 1);
      for (int y = 0; y < WIDE_H; y++) {
        float cover = prev[y][3] * (1 - fr) + next[y][3] * fr, back = pipe * (y % 8 ? 0.7f : 1.4f) * (1 - cover), rgb[3];
        for (int i = 0; i < 3; i++) rgb[i] = fminf(LED_MAX_LEVEL, f.light * (prev[y][i] * (1 - fr) + next[y][i] * fr + BACK[i] * back));
        uint8_t *led = led_pixel(grb, LED_W - 1 - y, sx);
        led[0] = (uint8_t)(rgb[1] + 0.5f), led[1] = (uint8_t)(rgb[0] + 0.5f), led[2] = (uint8_t)(rgb[2] + 0.5f);
      }
    }
    memcpy(prev, next, sizeof prev);
  }
  // Drops and the exit, over the hall.
  int c0 = (int)a.cam;
  for (int c = c0; c <= c0 + 17 && c < a.len; c++)
    for (int r = 0; r < QUEST_ROWS; r++) {
      float sx = (c - a.cam) * QUEST_TILE, sy = (float)r * QUEST_TILE;
      if (a.map[r][c] == 'o') {  // a glowing drop, bobbing
        float cx = sx + 2, cy = sy + 2 + 0.6f * sinf(a.t * 4 + c * 0.9f);
        for (int y = (int)cy - 2; y <= cy + 2; y++)
          for (int x = (int)floorf(cx) - 2; x <= cx + 2; x++)
            badge_put_wide(grb, x, y, QUEST_LIME, f.light * badge_clamp(1.7f - hypotf(x + 0.5f - cx, y + 0.5f - cy), 0, 1));
      }
      if (a.map[r][c] == 'E' && quest_tile(a, c, r - 1) != 'E') {  // the exit, two tiles high: a frame round goo rising
        int x0 = (int)lroundf(sx), y0 = (int)sy;
        for (int y = 0; y < 8; y++)
          for (int x = 0; x < 4; x++) {
            bool frame = x == 0 || x == 3 || y == 0;
            float rise = fmodf(y + a.t * 6, 4) / 4;
            badge_put_wide(grb, x0 + x, y0 + y, frame ? QUEST_STEEL : QUEST_LIME, f.light * (frame ? 1.4f : 0.25f + 0.6f * rise));
          }
      }
    }
  // The foes.
  static const char *const BOT[2][3] = {{".ww.", "wwrw", "k..k"}, {".ww.", "wwrw", ".kk."}};
  static const char *const FLAT[1] = {"wwrw"};
  static const float SPARK[3] = {14, 12, 3}, SPARK_EDGE[3] = {3, 6, 12};
  for (int i = 0; i < a.foes; i++) {
    const QuestFoe &e = a.foe[i];
    int sx = (int)lroundf((e.x - a.cam) * QUEST_TILE), sy = (int)lroundf(e.y * QUEST_TILE);
    if (sx < -4 || sx > WIDE_W + 4 || e.gone > 0.5f) continue;
    if (e.kind == QUEST_BOT_FOE) {
      if (e.gone) quest_sprite(grb, sx - 2, sy - 1, FLAT, 1, e.vx < 0, f.light, 1 - e.gone * 2);
      else quest_sprite(grb, sx - 2, sy - 3, BOT[(int)(e.t * 6) & 1], 3, e.vx < 0, f.light);
    } else {  // a crackling ball: a bright core, its edge LEDs flickering
      float fade = e.gone ? 1 - e.gone * 2 : 1;
      for (int y = -1; y <= 1; y++)
        for (int x = -1; x <= 1; x++) {
          bool core = !x || !y, lit = ((int)(e.t * 20) + x * 3 + y * 5) % 3 != 0;
          badge_put_wide(grb, sx + x, sy + y, core ? SPARK : SPARK_EDGE, f.light * fade * (core ? 1 : lit ? 0.8f : 0));
        }
    }
  }
  // The hero: hair, face, the lime goggles round his neck, legs; running, they swap.
  static const char *const HERO[2][4] = {{"hhh", "sse", "ggg", "p.p"}, {"hhh", "sse", "ggg", ".p."}};
  int hx = (int)lroundf((a.x - a.cam) * QUEST_TILE - 1.5f), hy = (int)lroundf(a.y * QUEST_TILE) - 4;
  if (!a.dead && !a.won) {
    bool step = a.ground ? fabsf(a.vx) > 0.5f && fmodf(a.t, 0.2f) < 0.1f : true;
    quest_sprite(grb, hx, hy, HERO[step], 4, a.facing < 0, f.light);
  } else if (a.won) {  // into the exit, fading
    quest_sprite(grb, hx, hy, HERO[0], 4, false, f.light, badge_clamp(1 - a.timer, 0, 1));
  } else {  // burst into goo
    float s = a.timer, fade = badge_clamp(1 - s / 0.8f, 0, 1);
    for (int i = 0; i < 8; i++) {
      float dir = i * 0.785f + 0.4f, v = 10 + 5 * (i % 3);
      badge_put_wide(grb, (int)lroundf(hx + 1.5f + cosf(dir) * v * s), (int)lroundf(hy + 2 + sinf(dir) * v * s + 40 * s * s), QUEST_LIME, f.light * fade);
    }
  }
  // The score, top left, and the lives as dots, top right.
  static const uint8_t GREY[3] = {5, 5, 5}, LIME[3] = {9, 16, 0};
  char n[12];
  uint8_t c[3];
  snprintf(n, sizeof n, "%d", a.score);
  badge_colour(f.light, GREY, c);
  quest_text(grb, 1, 0, n, c);
  for (int i = 0; i < a.lives && i < 8; i++) badge_put_wide(grb, WIDE_W - 2 - 2 * i, 1, QUEST_LIME, f.light);
  if (a.screen == QUEST_PLAY && a.timer < 1.5f && !a.dead) quest_centre(grb, 14, QUEST_LEVEL[a.level].name, LIME, f.light);
  if (a.screen == QUEST_CLEAR) quest_centre(grb, 14, "CLEAR", LIME, f.light);
}

// The start screen, and the end of a game with its score: the controls and the best.
inline void quest_draw_menu(const QuestApp &a, const BadgeFrame &f, BadgeGrb grb) {
  static const uint8_t LIME[3] = {9, 16, 0}, GREY[3] = {5, 5, 5}, AMBER[3] = {16, 7, 0};
  char n[20];
  if (a.screen == QUEST_TITLE) {
    quest_centre(grb, 2, "QUEST", LIME, f.light, false);
  } else {
    snprintf(n, sizeof n, "OVER %d", a.score);
    quest_centre(grb, 2, n, AMBER, f.light, false);
  }
  quest_centre(grb, 9, a.tilt ? "TOP:TILT ON" : "TOP:TILT OFF", GREY, f.light, false);
  quest_centre(grb, 16, "MID:GO", GREY, f.light, false);
  snprintf(n, sizeof n, "BEST %u", (unsigned)*f.best);
  if (!a.record || fmodf(a.t, 0.8f) < 0.55f) quest_centre(grb, 23, n, a.record ? LIME : GREY, f.light, false);
  // The hero running along a pipe towards a bot, and jumping it.
  static const char *const HERO[2][4] = {{"hhh", "sse", "ggg", "p.p"}, {"hhh", "sse", "ggg", ".p."}};
  static const char *const BOT[3] = {".ww.", "rwww", "k..k"};
  for (int x = 0; x < WIDE_W; x++) badge_put_wide(grb, x, 36, QUEST_PIPE, f.light * (x % 4 ? 1 : 1.4f));
  float p = fmodf(a.t, 3) / 3, hop = badge_clamp((p - 0.45f) / 0.25f, 0, 1);
  quest_sprite(grb, (int)(p * 70) - 4, 32 - (int)lroundf(16 * hop * (1 - hop)), HERO[fmodf(a.t, 0.2f) < 0.1f], 4, false, f.light);
  quest_sprite(grb, 40, 33, BOT, 3, false, f.light);
}

inline void quest_app_frame(void *state, BadgeFrame &f, BadgeGrb grb) {
  QuestApp &a = *(QuestApp *)state;
  a.t += f.dt, a.timer += f.dt;
  bool jump = f.held & BADGE_MIDDLE && !a.middle;
  a.middle = f.held & BADGE_MIDDLE;
  if (a.screen == QUEST_TITLE || a.screen == QUEST_OVER) {
    if (f.pressed & BADGE_TOP) a.tilt = !a.tilt;
    if (a.timer > 0.8f && (jump || f.pressed & BADGE_BOTTOM)) {
      a.level = 0, a.lives = QUEST_LIVES, a.score = a.drops = 0, a.record = false;
      a.tilt0 = atan2f(f.acc[1], -f.acc[0]);
      quest_start_level(a);
    }
  } else if (a.screen == QUEST_CLEAR) {
    if (a.timer > QUEST_CLEARING) a.level = (a.level + 1) % QUEST_LEVELS, quest_start_level(a);
  } else if (a.dead) {
    if (a.timer > QUEST_DYING) {
      if (--a.lives > 0) {
        quest_start_level(a);
      } else {
        a.screen = QUEST_OVER, a.timer = 0;
        if (a.score > *f.best) *f.best = (uint16_t)(a.score > 65535 ? 65535 : a.score), a.record = true;
      }
    }
  } else {
    // Buttons held run; else, with TILT on, the lean against the start's (gravity on the wide picture).
    float dir = (f.held & BADGE_BOTTOM ? 1.f : 0.f) - (f.held & BADGE_TOP ? 1.f : 0.f);
    if (!dir && a.tilt) {
      float lean = atan2f(f.acc[1], -f.acc[0]) - a.tilt0, past = fmaxf(0, fabsf(lean) - QUEST_TILT_DEAD);
      dir = copysignf(fminf(1, past / (QUEST_TILT - QUEST_TILT_DEAD)), lean);
    }
    quest_hero(a, f.dt, dir, jump, a.middle);
    quest_foes(a, f.dt);
    quest_meet(a);
    if (a.dead) a.timer = 0;
    if (a.won) a.screen = QUEST_CLEAR, a.timer = 0, a.score += 200;
  }
  // The camera follows, leading the way the hero runs.
  if (a.screen == QUEST_PLAY && !a.dead) {
    a.look += (QUEST_LOOK * (a.vx / QUEST_RUN) - a.look) * fminf(1, f.dt * 2);
    float to = badge_clamp(a.x + a.look - 7, 0, a.len - 16.f);
    a.cam += (to - a.cam) * fminf(1, f.dt * 6);
  }
  memset(grb, 0, sizeof(BadgeGrb));
  if (a.screen == QUEST_PLAY || a.screen == QUEST_CLEAR) quest_draw_play(a, f, grb);
  else quest_draw_menu(a, f, grb);
}

constexpr BadgeApp APP_QUEST = {"QUEST", BADGE_PLAY, sizeof(QuestApp), true, nullptr, quest_app_frame};
