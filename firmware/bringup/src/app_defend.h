// A fixed shooter for All-Chat: rows of glitchy spam bots (chat bubbles,
// robots and hashtags in the platforms' colours) march from side to side
// and down towards the chat, and All-Chat's infinity sign at the bottom
// shoots them down, one shot in flight at a time. Top and bottom move it, or
// tilting the badge (the top button switches on the start screen); the
// middle button fires the moment it goes down. The fewer bots are left the
// faster they march. They drop shots, which eat into the three goo shields
// as the sign's own shots do, and now and then a raid rockets across the top
// for bonus points. A cleared wave brings a lower, faster one; the game ends
// when the sign has no lives left or the bots reach it.
#pragma once
#include <stdio.h>
#include "badge_app.h"

constexpr int DEFEND_COLS = 5, DEFEND_ROWS = 4, DEFEND_BOTS = DEFEND_COLS * DEFEND_ROWS;
constexpr int DEFEND_DX = 7, DEFEND_DY = 6;     // from one bot to the next; a bot is 5 by 4
constexpr int DEFEND_LEFT = 3, DEFEND_TOP = 12;  // the first wave's top left
constexpr int DEFEND_DROP = 2;                   // down at each edge
constexpr int DEFEND_RAID_Y = 7, DEFEND_SHIELD_Y = 50, DEFEND_GUN_Y = 58;  // the gun's barrel; the sign below it
constexpr int DEFEND_SHIELDS = 3, DEFEND_SHOTS = 3, DEFEND_POPS = 4, DEFEND_LIVES = 3;
constexpr int DEFEND_SHIELD_X[DEFEND_SHIELDS] = {3, 16, 29};  // each 8 wide and 4 high
constexpr float DEFEND_RUN = 32;     // the gun's speed, LEDs a second
constexpr float DEFEND_SHOT_V = 80;  // its shot's
constexpr float DEFEND_DROP_V = 24;  // a bot's shot's, at the first wave
constexpr float DEFEND_RAID_V = 14;
constexpr float DEFEND_TILT_FULL = 0.35f, DEFEND_TILT_DEAD = 0.05f;  // roll in radians for full speed, and for none
constexpr float DEFEND_FLAT = 0.9f;                                  // lying flatter than this (acc z in g), tilt doesn't steer
constexpr float DEFEND_HIT_S = 1.2f;  // the sign breaking up; everything else waits
constexpr float DEFEND_BANNER_S = 1.5f, DEFEND_WAIT = 0.8f;

// The bots, 5 by 4, two frames each: a row of bits a line, bit 4 the left column.
constexpr uint8_t DEFEND_LOOKS[3][2][4] = {
    {{0x1F, 0x15, 0x1F, 0x08}, {0x1F, 0x15, 0x1F, 0x02}},  // a chat bubble with eyes, its tail swapping sides
    {{0x04, 0x1F, 0x15, 0x0A}, {0x08, 0x1F, 0x15, 0x11}},  // a robot: antenna, a head with eyes, legs
    {{0x0A, 0x1F, 0x0A, 0x1F}, {0x1F, 0x0A, 0x1F, 0x0A}},  // a hashtag, flickering
};
constexpr uint8_t DEFEND_LOOK[DEFEND_ROWS] = {0, 1, 1, 2};
constexpr int DEFEND_POINTS[DEFEND_ROWS] = {30, 20, 20, 10};
constexpr uint8_t DEFEND_SHIELD[4] = {0x7E, 0xFF, 0xFF, 0xC3};  // bit 7 the left column
constexpr uint8_t DEFEND_RAID[3] = {0x7C, 0x3F, 0x7C};          // a rocket heading right, 7 wide, bit 6 the left column
constexpr uint8_t DEFEND_DOT[2] = {3, 3};                       // 1 or 2 wide: a shot, a puff, a life
// The sign, 9 by 3 under its barrel: the path round both loops through the middle, which the colours run along.
constexpr int DEFEND_GUN_W = 9, DEFEND_PATH = 16;
constexpr int8_t DEFEND_SIGN[DEFEND_PATH][2] = {{4, 1}, {5, 0}, {6, 0}, {7, 0}, {8, 1}, {7, 2}, {6, 2}, {5, 2},
                                                {4, 1}, {3, 0}, {2, 0}, {1, 0}, {0, 1}, {1, 2}, {2, 2}, {3, 2}};

// All-Chat's colours: purple, red, green and teal; a row of bots in each.
constexpr float DEFEND_PALETTE[4][3] = {{9, 4, 16}, {16, 0, 0}, {5, 16, 2}, {7, 13, 13}};
constexpr float DEFEND_GOO[3] = {4, 8, 0}, DEFEND_SHOT_C[3] = {10, 10, 10}, DEFEND_DROP_C[3] = {14, 3, 6},
                DEFEND_BARREL[3] = {6, 6, 6}, DEFEND_FLOOR[3] = {2, 1, 4};
constexpr uint8_t DEFEND_TEXT[3] = {9, 16, 0}, DEFEND_GREY[3] = {5, 5, 5}, DEFEND_AMBER[3] = {16, 7, 0};

enum : uint8_t { DEFEND_TITLE, DEFEND_PLAY, DEFEND_OVER };

struct DefendShot {
  float x, y;  // its column (whole LEDs) and its leading end
  bool live;
};

struct DefendPop {  // a bot or the raid going up: a burst, or the raid's points
  float x, y, t;    // t: seconds left
  uint8_t colour;
  int points;
};

struct DefendApp {
  uint32_t rng;
  uint32_t alive;              // a bit for each bot, row by row from the top left
  uint8_t mode, lives, wave, look, glitch, pops;  // look: the bots' frame; glitch: the bot glitching; pops: the next pop to use
  int8_t dir, raid_dir;        // the bots' way, -1 or 1; the raid's, 0 while there is none
  bool tilt, middle, record;   // tilt steers; the middle button was down at the last frame; the last game beat the best
  int bx, by;                  // the bots' top left
  float x, vx;                 // the gun's middle
  float roll[2];               // acc x and y, smoothed
  float march, fire, raid_t, raid_x, glitch_t;  // until the bots' next step, their next shot, the next raid; the raid; the glitch
  float hit, banner;           // over 0 while the sign breaks up, and while the wave's number shows
  float t, wait;
  int score;
  DefendShot shot, drop[DEFEND_SHOTS];
  DefendPop pop[DEFEND_POPS];
  uint8_t shield[DEFEND_SHIELDS][4];
};

// Adds a colour times `a` (LIGHT, or less where a thing covers part of the LED) to the LED at (x, y).
inline void defend_add(BadgeGrb grb, int x, int y, const float rgb[3], float a) {
  if (x < 0 || x >= LED_W || y < 0 || y >= LED_H || a <= 0) return;
  uint8_t *led = led_pixel(grb, x, y);  // green, red, blue
  const int from[3] = {1, 0, 2};
  for (int c = 0; c < 3; c++) led[c] = (uint8_t)fminf(LED_MAX_LEVEL, led[c] + rgb[from[c]] * a + 0.5f);
}

// A picture of bits `w` wide, its left edge at x (between two LEDs, it is shared between them), mirrored if `flip`.
inline void defend_sprite(BadgeGrb grb, float x, int y, const uint8_t *rows, int w, int h, bool flip, const float rgb[3], float light) {
  int x0 = (int)floorf(x);
  float f = x - x0;
  for (int r = 0; r < h; r++)
    for (int c = 0; c < w; c++)
      if (rows[r] >> (w - 1 - c) & 1) {
        int at = x0 + (flip ? w - 1 - c : c);
        defend_add(grb, at, y + r, rgb, light * (1 - f)), defend_add(grb, at + 1, y + r, rgb, light * f);
      }
}

inline int defend_gun_left(float x) { return (int)lroundf(x - DEFEND_GUN_W / 2.f); }

// The sign at its left edge, its colours running round it.
inline void defend_gun(BadgeGrb grb, int left, int top, float t, float light) {
  defend_add(grb, left + DEFEND_GUN_W / 2, top, DEFEND_BARREL, light);
  int run = (int)(t * 12);
  for (int i = 0; i < DEFEND_PATH; i++) defend_add(grb, left + DEFEND_SIGN[i][0], top + 1 + DEFEND_SIGN[i][1], DEFEND_PALETTE[(i + run) / 4 % 4], light);
}

inline float defend_march_s(const DefendApp &a) {  // between steps: faster with fewer bots and in later waves
  return (0.03f + 0.55f * __builtin_popcount(a.alive) / DEFEND_BOTS) / (1 + 0.15f * (a.wave - 1));
}

inline void defend_wave(DefendApp &a) {
  a.alive = (1u << DEFEND_BOTS) - 1, a.bx = DEFEND_LEFT, a.by = DEFEND_TOP + DEFEND_DROP * (a.wave > 5 ? 4 : a.wave - 1), a.dir = 1;
  a.march = defend_march_s(a), a.fire = 1.5f, a.banner = DEFEND_BANNER_S, a.shot.live = false;
  for (DefendShot &d : a.drop) d.live = false;
  for (auto &s : a.shield) memcpy(s, DEFEND_SHIELD, 4);
}

inline void defend_new(DefendApp &a) {
  a.mode = DEFEND_PLAY, a.record = false, a.score = 0, a.lives = DEFEND_LIVES, a.wave = 1, a.hit = 0;
  a.x = LED_W / 2 + 0.5f, a.vx = 0, a.raid_dir = 0, a.raid_t = 10 + 10 * badge_random(a.rng);
  defend_wave(a);
}

inline void defend_burst(DefendApp &a, float x, float y, uint8_t colour, int points) {
  a.pop[a.pops++ % DEFEND_POPS] = {x, y, points ? 1.f : 0.3f, colour, points};
}

// A shield's LED at (x, y) hit by a shot heading `way` (-1 up, 1 down): it goes, and the one after it on the
// shot's way, and half the time one beside; false if there was none.
inline bool defend_bite(DefendApp &a, int x, int y, int way) {
  int r = y - DEFEND_SHIELD_Y;
  if (r < 0 || r >= 4) return false;
  for (int s = 0; s < DEFEND_SHIELDS; s++) {
    int c = x - DEFEND_SHIELD_X[s];
    if (c < 0 || c >= 8 || !(a.shield[s][r] >> (7 - c) & 1)) continue;
    a.shield[s][r] &= ~(0x80 >> c);
    if (r + way >= 0 && r + way < 4) a.shield[s][r + way] &= ~(0x80 >> c);
    if (badge_random(a.rng) < 0.5f) a.shield[s][r] &= ~((badge_random(a.rng) < 0.5f ? 0x100 : 0x40) >> c);
    return true;
  }
  return false;
}

// The bot covering (x, y), or -1.
inline int defend_bot_at(const DefendApp &a, int x, int y) {
  int dx = x - a.bx, dy = y - a.by;
  if (dx < 0 || dy < 0 || dx % DEFEND_DX >= 5 || dy % DEFEND_DY >= 4) return -1;
  int c = dx / DEFEND_DX, r = dy / DEFEND_DY;
  if (c >= DEFEND_COLS || r >= DEFEND_ROWS || !(a.alive >> (r * DEFEND_COLS + c) & 1)) return -1;
  return r * DEFEND_COLS + c;
}

// One step of the bots: across, or down and back at an edge. Bots reaching the shields eat them.
inline void defend_march(DefendApp &a) {
  int lo = DEFEND_COLS, hi = -1;
  for (int i = 0; i < DEFEND_BOTS; i++)
    if (a.alive >> i & 1) lo = i % DEFEND_COLS < lo ? i % DEFEND_COLS : lo, hi = i % DEFEND_COLS > hi ? i % DEFEND_COLS : hi;
  int edge = a.dir > 0 ? a.bx + DEFEND_DX * hi + 5 : a.bx + DEFEND_DX * lo;
  if (a.dir > 0 ? edge >= LED_W : edge <= 0) a.by += DEFEND_DROP, a.dir = -a.dir;
  else a.bx += a.dir;
  a.look ^= 1;
  for (int i = 0; i < DEFEND_BOTS; i++) {
    if (!(a.alive >> i & 1)) continue;
    int x = a.bx + DEFEND_DX * (i % DEFEND_COLS), y = a.by + DEFEND_DY * (i / DEFEND_COLS);
    for (int r = 0; r < 4; r++)
      for (int s = 0; s < DEFEND_SHIELDS; s++)
        if (y + r >= DEFEND_SHIELD_Y && y + r < DEFEND_SHIELD_Y + 4) {
          int c = x - DEFEND_SHIELD_X[s];  // the bot's five columns over the shield's eight
          a.shield[s][y + r - DEFEND_SHIELD_Y] &= ~(c >= 0 ? 0xF8 >> c : 0xF8 << -c);
        }
  }
}

// The lowest bot in a column with any, now and then the one nearest the gun, drops a shot.
inline void defend_fire(DefendApp &a) {
  int slots = a.wave >= 3 ? DEFEND_SHOTS : DEFEND_SHOTS - 1;
  DefendShot *free = nullptr;
  for (int i = 0; i < slots; i++)
    if (!a.drop[i].live) free = &a.drop[i];
  if (!free) return;
  int best = -1;
  bool aim = badge_random(a.rng) < 0.4f;
  float far = 1e9f;
  for (int c = 0; c < DEFEND_COLS; c++)
    for (int r = DEFEND_ROWS - 1; r >= 0; r--) {
      if (!(a.alive >> (r * DEFEND_COLS + c) & 1)) continue;
      float d = aim ? fabsf(a.bx + DEFEND_DX * c + 2.5f - a.x) : badge_random(a.rng);
      if (d < far) far = d, best = r * DEFEND_COLS + c;
      break;
    }
  if (best >= 0) *free = {(float)(a.bx + DEFEND_DX * (best % DEFEND_COLS) + 2), (float)(a.by + DEFEND_DY * (best / DEFEND_COLS) + 4), true};
}

inline void defend_lose(DefendApp &a) {
  a.lives--, a.hit = DEFEND_HIT_S;
  defend_burst(a, a.x, DEFEND_GUN_Y + 2, 0, 0);
}

// The gun's shot, a LED at a time so it misses nothing: the raid, a bot, a shield or the top.
inline void defend_shoot(DefendApp &a, float dt) {
  float to = a.shot.y - DEFEND_SHOT_V * dt;
  while (a.shot.live && a.shot.y > to) {
    a.shot.y = fmaxf(to, a.shot.y - 1);
    int x = (int)a.shot.x, y = (int)floorf(a.shot.y);
    int bot = defend_bot_at(a, x, y);
    if (a.raid_dir && y >= DEFEND_RAID_Y && y < DEFEND_RAID_Y + 3 && x >= floorf(a.raid_x) && x <= a.raid_x + 7) {
      int points = 50 * (1 + (int)(badge_random(a.rng) * 4));
      a.score += points, a.raid_dir = 0, a.raid_t = 10 + 10 * badge_random(a.rng), a.shot.live = false;
      defend_burst(a, a.raid_x + 3.5f, DEFEND_RAID_Y + 1, 0, points);
    } else if (bot >= 0) {
      a.alive &= ~(1u << bot), a.score += DEFEND_POINTS[bot / DEFEND_COLS], a.shot.live = false;
      defend_burst(a, a.bx + DEFEND_DX * (bot % DEFEND_COLS) + 2.5f, a.by + DEFEND_DY * (bot / DEFEND_COLS) + 2, bot / DEFEND_COLS, 0);
    } else if (defend_bite(a, x, y, -1) || y < DEFEND_RAID_Y) {
      a.shot.live = false;
    }
  }
}

// The bots' shots, a LED at a time: a shield, the gun or the floor.
inline void defend_drops(DefendApp &a, float dt) {
  float v = DEFEND_DROP_V * fminf(1.6f, 1 + 0.1f * (a.wave - 1));
  int left = defend_gun_left(a.x);
  for (DefendShot &d : a.drop) {
    float to = d.y + v * dt;
    while (d.live && d.y < to) {
      d.y = fminf(to, d.y + 1);
      int x = (int)d.x, y = (int)floorf(d.y);
      if (defend_bite(a, x, y, 1) || y >= LED_H - 1) d.live = false;
      else if (a.hit <= 0 && y >= DEFEND_GUN_Y && x >= left && x < left + DEFEND_GUN_W) d.live = false, defend_lose(a);
    }
  }
}

inline void defend_play(DefendApp &a, const BadgeFrame &f, bool tap) {
  float dt = f.dt;
  a.banner -= dt;
  for (DefendPop &p : a.pop) p.t -= dt;
  if ((a.glitch_t -= dt) < -1) a.glitch = (uint8_t)(badge_random(a.rng) * DEFEND_BOTS), a.glitch_t = 0.15f;
  if (a.hit > 0) {  // the sign breaking up: the rest waits, then the next sign, or the end
    if ((a.hit -= dt) > 0) return;
    if (!a.lives) {
      a.mode = DEFEND_OVER, a.wait = DEFEND_WAIT;
      uint16_t score = a.score > 65535 ? 65535 : (uint16_t)a.score;
      if (score > *f.best) *f.best = score, a.record = true;
      return;
    }
    a.x = LED_W / 2 + 0.5f, a.vx = 0;
    for (DefendShot &d : a.drop) d.live = false;
  }
  // A button held steers; otherwise the badge's roll, if tilt is chosen and the badge isn't lying flat.
  float steer = (f.held & BADGE_BOTTOM ? 1.f : 0.f) - (f.held & BADGE_TOP ? 1.f : 0.f);
  if (!steer && a.tilt && fabsf(f.acc[2]) < DEFEND_FLAT) {
    float roll = atan2f(a.roll[0], a.roll[1]), past = fmaxf(0, fabsf(roll) - DEFEND_TILT_DEAD);
    steer = copysignf(fminf(1, past / (DEFEND_TILT_FULL - DEFEND_TILT_DEAD)), roll);
  }
  a.vx += (steer * DEFEND_RUN - a.vx) * fminf(1, dt * 15);
  a.x = badge_clamp(a.x + a.vx * dt, DEFEND_GUN_W / 2.f, LED_W - DEFEND_GUN_W / 2.f);
  if (tap && !a.shot.live) a.shot = {(float)(defend_gun_left(a.x) + DEFEND_GUN_W / 2), (float)DEFEND_GUN_Y, true};
  if ((a.march -= dt) <= 0) defend_march(a), a.march += defend_march_s(a);
  if ((a.fire -= dt) <= 0) defend_fire(a), a.fire = (0.6f + badge_random(a.rng)) / (1 + 0.15f * (a.wave - 1));
  if (a.raid_dir) {
    a.raid_x += a.raid_dir * DEFEND_RAID_V * dt;
    if (a.raid_x < -8 || a.raid_x > LED_W + 1) a.raid_dir = 0, a.raid_t = 10 + 10 * badge_random(a.rng);
  } else if ((a.raid_t -= dt) <= 0) {
    a.raid_dir = badge_random(a.rng) < 0.5f ? 1 : -1, a.raid_x = a.raid_dir > 0 ? -7 : LED_W;
  }
  if (a.shot.live) defend_shoot(a, dt);
  defend_drops(a, dt);
  if (!a.alive) {
    a.wave++;
    defend_wave(a);
    return;
  }
  for (int i = 0; i < DEFEND_BOTS; i++)  // the bots reached the sign: it is over
    if (a.alive >> i & 1 && a.by + DEFEND_DY * (i / DEFEND_COLS) + 4 > DEFEND_GUN_Y && a.hit <= 0) a.lives = 1, defend_lose(a);
}

inline void defend_draw_play(const DefendApp &a, float light, BadgeGrb grb) {
  for (int x = 0; x < LED_W; x++) defend_add(grb, x, LED_H - 1, DEFEND_FLOOR, light);  // the chat
  if (a.raid_dir) {
    defend_sprite(grb, a.raid_x, DEFEND_RAID_Y, DEFEND_RAID, 7, 3, a.raid_dir < 0, DEFEND_PALETTE[0], light);
    float tail = a.raid_dir > 0 ? a.raid_x - 1 - fmodf(a.t * 9, 2) : a.raid_x + 7 + fmodf(a.t * 9, 2);
    defend_sprite(grb, tail, DEFEND_RAID_Y + 1, DEFEND_DOT, 1, 1, false, DEFEND_PALETTE[3], light * 0.6f);
  }
  for (int i = 0; i < DEFEND_BOTS; i++) {
    if (!(a.alive >> i & 1)) continue;
    int r = i / DEFEND_COLS, x = a.bx + DEFEND_DX * (i % DEFEND_COLS), y = a.by + DEFEND_DY * r;
    const uint8_t *look = DEFEND_LOOKS[DEFEND_LOOK[r]][a.look];
    if (i == a.glitch && a.glitch_t > 0) {  // torn into red and teal, a LED off
      defend_sprite(grb, x - 1, y, look, 5, 4, false, DEFEND_PALETTE[1], light * 0.6f);
      defend_sprite(grb, x + 1, y, look, 5, 4, false, DEFEND_PALETTE[3], light * 0.6f);
    } else {
      defend_sprite(grb, x, y, look, 5, 4, false, DEFEND_PALETTE[r], light);
    }
  }
  for (int s = 0; s < DEFEND_SHIELDS; s++) defend_sprite(grb, DEFEND_SHIELD_X[s], DEFEND_SHIELD_Y, a.shield[s], 8, 4, false, DEFEND_GOO, light);
  if (a.hit <= 0) {
    defend_gun(grb, defend_gun_left(a.x), DEFEND_GUN_Y, a.t, light);
  } else {  // its pieces flying apart and fading
    float p = 1 - a.hit / DEFEND_HIT_S, out = 5 * (1 - (1 - p) * (1 - p));
    int left = defend_gun_left(a.x), run = (int)(a.t * 12);
    for (int i = 0; i < DEFEND_PATH; i++) {
      float dx = DEFEND_SIGN[i][0] - 4, dy = DEFEND_SIGN[i][1] - 1.5f;
      defend_add(grb, (int)lroundf(left + DEFEND_SIGN[i][0] + dx * out * 0.5f), (int)lroundf(DEFEND_GUN_Y + 1 + DEFEND_SIGN[i][1] + dy * out),
                 DEFEND_PALETTE[(i + run) / 4 % 4], light * (1 - p));
    }
  }
  if (a.shot.live) defend_sprite(grb, a.shot.x, (int)floorf(a.shot.y), DEFEND_DOT, 1, 2, false, DEFEND_SHOT_C, light);
  for (const DefendShot &d : a.drop)
    if (d.live) {
      int y = (int)floorf(d.y);
      defend_add(grb, (int)d.x, y, DEFEND_DROP_C, light);
      defend_add(grb, (int)d.x + (y / 2 % 2 ? 1 : -1), y - 1, DEFEND_DROP_C, light * 0.5f);  // a zigzag tail
      defend_add(grb, (int)d.x, y - 2, DEFEND_DROP_C, light * 0.3f);
    }
  uint8_t c[3];
  char n[16];
  for (const DefendPop &p : a.pop) {
    if (p.t <= 0) continue;
    if (p.points) {
      snprintf(n, sizeof n, "%d", p.points);
      badge_colour(light, DEFEND_GREY, c);
      badge_text(grb, (int)badge_clamp(p.x - badge_text_width(n) / 2.f, 0, LED_W - badge_text_width(n)), (int)p.y - 2, n, c);
      continue;
    }
    float q = 1 - p.t / 0.3f, rad = 1 + 2.5f * q;
    for (int k = 0; k < 8; k++)
      defend_add(grb, (int)floorf(p.x + rad * cosf(k * 0.785f)), (int)floorf(p.y + rad * sinf(k * 0.785f)), DEFEND_PALETTE[p.colour], light * (1 - q));
  }
  badge_colour(light, DEFEND_GREY, c);
  snprintf(n, sizeof n, "%d", a.score);
  badge_text(grb, 1, 1, n, c);
  for (int i = 0; i < a.lives; i++) defend_sprite(grb, LED_W - 3 - 3 * i, 2, DEFEND_DOT, 2, 2, false, DEFEND_PALETTE[0], light);
  if (a.banner > 0) {
    snprintf(n, sizeof n, "WAVE %d", a.wave);
    badge_colour(light, DEFEND_TEXT, c);
    badge_text(grb, (LED_W - badge_text_width(n)) / 2, 41, n, c);
  }
}

// The start screen, and after the last life the same with the score: the bots, the sign, the controls and the best.
inline void defend_draw_menu(const DefendApp &a, const BadgeFrame &f, BadgeGrb grb) {
  uint8_t c[3];
  char n[16];
  auto line = [&](int y, const char *s, const uint8_t rgb[3]) {
    badge_colour(f.light, rgb, c);
    badge_text(grb, (LED_W - badge_text_width(s)) / 2, y, s, c);
  };
  if (a.mode == DEFEND_TITLE) {
    line(3, "DEFEND", DEFEND_TEXT);
  } else {
    snprintf(n, sizeof n, "%d", a.score);
    line(3, "OVER", DEFEND_AMBER), line(10, n, DEFEND_TEXT);
  }
  int look = (int)(a.t * 2) & 1;
  for (int r = 0; r < DEFEND_ROWS; r++) defend_sprite(grb, 4 + 9 * r, 18, DEFEND_LOOKS[DEFEND_LOOK[r]][look], 5, 4, false, DEFEND_PALETTE[r], f.light);
  defend_gun(grb, (LED_W - DEFEND_GUN_W) / 2, 28, a.t, f.light);
  line(42, a.tilt ? "TOP:TILT" : "TOP:BTNS", DEFEND_GREY);
  line(49, "MID:FIRE", DEFEND_GREY);
  snprintf(n, sizeof n, "BEST %u", (unsigned)*f.best);
  if (!a.record || fmodf(a.t, 0.8f) < 0.55f) line(57, n, a.record ? DEFEND_TEXT : DEFEND_GREY);
}

inline void defend_app_start(void *state, uint32_t seed) { ((DefendApp *)state)->rng = seed; }

inline void defend_app_frame(void *state, BadgeFrame &f, BadgeGrb grb) {
  DefendApp &a = *(DefendApp *)state;
  a.t += f.dt;
  for (int i = 0; i < 2; i++) a.roll[i] += (f.acc[i] - a.roll[i]) * fminf(1, f.dt * 15);
  bool tap = f.held & BADGE_MIDDLE && !a.middle;
  a.middle = f.held & BADGE_MIDDLE;
  if (a.mode == DEFEND_PLAY) {
    defend_play(a, f, tap);
  } else if ((a.wait -= f.dt) <= 0) {
    if (f.pressed & BADGE_TOP) a.tilt = !a.tilt;
    if (tap || f.pressed & BADGE_BOTTOM) defend_new(a);
  }
  memset(grb, 0, sizeof(BadgeGrb));
  if (a.mode == DEFEND_PLAY) defend_draw_play(a, f.light, grb);
  else defend_draw_menu(a, f, grb);
}

constexpr BadgeApp APP_DEFEND = {"DEFEND", BADGE_PLAY, sizeof(DefendApp), true, defend_app_start, defend_app_frame};
