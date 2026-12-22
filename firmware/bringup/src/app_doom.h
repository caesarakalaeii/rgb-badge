// Doom, playable: the real engine (doomgeneric, GPL-2.0-or-later) and the
// shareware IWAD from the microSD card, /sd/doom1.wad. Only the badge build
// has the engine: doom/doom.py fetches and builds it with
// doom/doomgeneric_badge.c and defines BADGE_DOOM. Elsewhere (the host
// tests, the simulator) the app says BADGE ONLY.
//
// Held sideways, its top edge to the left: Doom's 320 x 200 shrinks by 5 to
// 64 x 40, each LED the average light of its 25 pixels. Controls:
// - tilt like a steering wheel: turn. Tilt the top edge away: walk forward;
//   towards you: back. Upright is wherever you held it when play began
//   (opening and closing Doom's menu takes it again).
// - middle: fire. top: use (doors, switches; after dying, play again).
//   bottom held: strafe (the tilt sidesteps); tapped: the next weapon.
// - top and bottom together: Doom's menu, or out of it. In the menu top and
//   bottom move, middle chooses: New Game, then middle twice more, plays E1M1.
// The bottom row is the health. At the end of a level: kills, items and
// secrets in percent, and the best kills.
//
// The engine keeps its state in its own globals and cannot start twice: it
// starts at the first middle press (not at boot, so a crash cannot loop) and
// later visits carry on where the game was. Its heap (4 MB, with the big
// tables doom/doomgeneric.patch moves there), screens and 32 kB stack live in
// PSRAM for good once started. Its other tables take 69 kB of internal RAM in
// the badge build, whether it runs or not; the app's own block is 20 kB.
#pragma once
#include "badge_app.h"

// What the buttons mean, from doom_badge_mode().
enum : int { DOOM_OFF, DOOM_FAILED, DOOM_ASK, DOOM_MENU, DOOM_TALLY, DOOM_PLAY, DOOM_SHOW };
// Doom's keys (doomkeys.h); NEXT is bound to the next weapon by the backend.
enum : int {
  DOOM_KEY_ENTER = 13, DOOM_KEY_ESCAPE = 27, DOOM_KEY_NEXT = ']', DOOM_KEY_USE = 0xa2, DOOM_KEY_FIRE = 0xa3,
  DOOM_KEY_UP = 0xad, DOOM_KEY_DOWN = 0xaf, DOOM_KEY_STRAFE = 0xb8,
};
// The tilt to Doom's mouse steps (doom_badge_tick): no turning within TURN_DEAD g of
// upright, all of TURN_MAX from TURN_FULL; walking the same in radians of the top edge.
constexpr float DOOM_TURN_DEAD = 0.08f, DOOM_TURN_FULL = 0.45f, DOOM_WALK_DEAD = 0.1f, DOOM_WALK_FULL = 0.4f;
constexpr int DOOM_TURN_MAX = 120, DOOM_WALK_MAX = 50;
constexpr float DOOM_TIC_S = 1 / 35.0f, DOOM_TAP_S = 0.25f;  // a bottom press shorter than TAP_S picks a weapon
// The picture: LED level = 16 * light * min(1, GAIN * linear ^ EXP). EXP below 1/2.2 lifts
// the dark (Doom is dark and LEDs have few levels), above it adds contrast.
constexpr float DOOM_GAIN = 1.5f, DOOM_EXP = 0.7f;  // 0.6 A on average at LIGHT 1 (host run, E1M1 and a demo)

#ifdef BADGE_DOOM
#include <stdio.h>
extern "C" {  // doom/doomgeneric_badge.c
int doom_badge_start(const char *path);
int doom_badge_tick(int turn, int forward);
void doom_badge_key(int down, int key);
const char *doom_badge_error(void);
int doom_badge_mode(void);
const unsigned char *doom_badge_screen(unsigned char rgb[768]);
int doom_badge_health(void);
void doom_badge_tally(int pct[3]);
}
#endif

struct DoomApp {
  uint8_t held;            // the buttons at the last frame
  int keys[3];             // the key each button (top, middle, bottom) holds down, 0 for none
  bool chord, loading;     // top and bottom sent Escape in this press; LOADING is shown, start next frame
  int mode;                // doom_badge_mode() at the last frame
  float bottom_s, tic_s;   // how long bottom has been held; time owed to the engine
  float neutral;           // the top edge's tilt that walks nowhere, radians
  float light;             // the LIGHT that levels was made for
  uint16_t linear[256];    // a palette value as linear light, 12 bits
  uint8_t levels[4096];    // average linear light to LED level
  uint16_t pic[WIDE_H][WIDE_W][3];  // the last picture, average linear light per LED
};

// Text across the sideways picture, centred, grey as in the menu.
inline void doom_text(BadgeGrb grb, int y, const char *s, float light) {
  static const uint8_t GREY[3] = {5, 5, 5};
  uint8_t c[3];
  badge_colour(light, GREY, c);
  int x = (WIDE_W - badge_text_width(s)) / 2;
  for (; *s; s++, x += 4)
    for (int row = 0; row < 5; row++)
      for (int col = 0; col < 3; col++)
        if (badge_glyph(*s) >> 3 * (4 - row) & 4 >> col) badge_set_wide(grb, x + col, y + row, c);
}

#ifdef BADGE_DOOM
inline float doom_shape(float v, float dead, float full) {
  float m = (fabsf(v) - dead) / (full - dead);
  return (m < 0 ? 0 : m > 1 ? 1 : m) * (v < 0 ? -1 : 1);
}

inline void doom_tables(DoomApp &a, float light) {
  a.light = light;
  for (int i = 0; i < 256; i++) a.linear[i] = (uint16_t)(4095 * powf(i / 255.0f, 2.2f) + 0.5f);
  for (int i = 0; i < 4096; i++) {
    float v = DOOM_GAIN * powf(i / 4095.0f, DOOM_EXP);
    v = LED_MAX_LEVEL * light * (v < 1 ? v : 1) + 0.5f;
    a.levels[i] = (uint8_t)(v < LED_MAX_LEVEL ? v : LED_MAX_LEVEL);
  }
}

// Shrinks Doom's picture by 5 into pic, averaging light, not palette values.
inline void doom_shrink(DoomApp &a) {
  uint8_t rgb[768];
  uint16_t lin[256][3];
  const uint8_t *screen = doom_badge_screen(rgb);
  for (int i = 0; i < 768; i++) lin[i / 3][i % 3] = a.linear[rgb[i]];
  for (int y = 0; y < WIDE_H; y++)
    for (int x = 0; x < WIDE_W; x++) {
      uint32_t sum[3] = {0, 0, 0};
      for (int dy = 0; dy < 5; dy++)
        for (const uint8_t *p = screen + (5 * y + dy) * 320 + 5 * x, *end = p + 5; p < end; p++)
          for (int c = 0; c < 3; c++) sum[c] += lin[*p][c];
      for (int c = 0; c < 3; c++) a.pic[y][x][c] = (uint16_t)(sum[c] / 25);
    }
}

// The key a button sends now, by what Doom shows.
inline int doom_key(int mode, int button) {
  static const int MENU[3] = {DOOM_KEY_UP, DOOM_KEY_ENTER, DOOM_KEY_DOWN}, GAME[3] = {DOOM_KEY_USE, DOOM_KEY_FIRE, DOOM_KEY_STRAFE};
  return mode == DOOM_ASK ? DOOM_KEY_ESCAPE : mode == DOOM_MENU ? MENU[button] : GAME[button];
}

inline void doom_buttons(DoomApp &a, BadgeFrame &f, int mode) {
  for (int b = 0; b < 3; b++) {
    uint8_t bit = (uint8_t)(1 << b);
    if (f.held & bit && !(a.held & bit)) doom_badge_key(1, a.keys[b] = doom_key(mode, b));
    if (!(f.held & bit) && a.held & bit && a.keys[b]) {
      doom_badge_key(0, a.keys[b]);
      if (b == 2 && a.bottom_s < DOOM_TAP_S && !a.chord && a.keys[b] == DOOM_KEY_STRAFE)
        doom_badge_key(1, DOOM_KEY_NEXT), doom_badge_key(0, DOOM_KEY_NEXT);
      a.keys[b] = 0;
    }
  }
  a.bottom_s = f.held & BADGE_BOTTOM ? a.bottom_s + f.dt : 0;
  bool both = (f.held & (BADGE_TOP | BADGE_BOTTOM)) == (BADGE_TOP | BADGE_BOTTOM);
  if (both && !a.chord) doom_badge_key(1, DOOM_KEY_ESCAPE), doom_badge_key(0, DOOM_KEY_ESCAPE);
  a.chord = both || (a.chord && f.held & (BADGE_TOP | BADGE_BOTTOM));
}

inline void doom_draw(DoomApp &a, BadgeFrame &f, BadgeGrb grb, int mode) {
  for (int y = 0; y < WIDE_H; y++)
    for (int x = 0; x < WIDE_W; x++) {
      const uint8_t c[3] = {a.levels[a.pic[y][x][0]], a.levels[a.pic[y][x][1]], a.levels[a.pic[y][x][2]]};
      badge_set_wide(grb, x, y, c);
    }
  if (mode == DOOM_PLAY) {  // health along the bottom: green, amber from 50, red from 25
    static const uint8_t FIT[3] = {0, 10, 0}, HURT[3] = {14, 6, 0}, DYING[3] = {14, 0, 0};
    int health = doom_badge_health(), n = health * WIDE_W / 100;
    uint8_t c[3];
    badge_colour(f.light, health > 50 ? FIT : health > 25 ? HURT : DYING, c);
    for (int x = 0; x < WIDE_W && x < n; x++) badge_set_wide(grb, x, WIDE_H - 1, c);
  } else if (mode == DOOM_TALLY) {  // Doom's own tally is unreadable at 64 x 40
    int pct[3];
    doom_badge_tally(pct);
    if (pct[0] > *f.best) *f.best = (uint16_t)pct[0];
    memset(grb, 0, sizeof(BadgeGrb));
    const char *what[4] = {"KILLS", "ITEMS", "SECRET", "BEST"};
    for (int i = 0; i < 4; i++) {
      char line[16];
      snprintf(line, sizeof line, "%s %d", what[i], i < 3 ? pct[i] : *f.best);
      doom_text(grb, 3 + 9 * i, line, f.light);
    }
  }
}
#endif

inline void doom_app_start(void *, uint32_t) {
#ifdef BADGE_DOOM
  // Keys held when the app was left (the middle one, to open the badge's menu) go up.
  static const int KEYS[] = {DOOM_KEY_FIRE, DOOM_KEY_USE, DOOM_KEY_STRAFE, DOOM_KEY_UP, DOOM_KEY_DOWN, DOOM_KEY_ENTER};
  for (int key : KEYS) doom_badge_key(0, key);
#endif
}

inline void doom_app_frame(void *state, BadgeFrame &f, BadgeGrb grb) {
  DoomApp &a = *(DoomApp *)state;
  memset(grb, 0, sizeof(BadgeGrb));
#ifndef BADGE_DOOM
  (void)a;
  doom_text(grb, 9, "DOOM", f.light);
  doom_text(grb, 18, "BADGE ONLY", f.light);
#else
  int mode = doom_badge_mode();
  if (mode == DOOM_OFF) {
    if (a.loading) {
      a.loading = false;
      doom_badge_start("/sd/doom1.wad");
      mode = doom_badge_mode();
    } else {
      a.loading = f.held & BADGE_MIDDLE && !(a.held & BADGE_MIDDLE);
      doom_text(grb, 9, "DOOM", f.light);
      doom_text(grb, 22, a.loading ? "LOADING" : "PRESS", f.light);
      a.held = f.held;
      return;
    }
  }
  if (mode == DOOM_FAILED) {  // why, in capitals: 16 characters fit, a longer message scrolls
    char line[112];
    const char *why = doom_badge_error();
    snprintf(line, sizeof line, strlen(why) > 16 ? "                %s" : "%s", why);
    int len = (int)strlen(line), at = len > 16 ? (int)(a.tic_s += f.dt * 8) % len : 0;
    for (char *c = line; *c; c++) *c = *c >= 'a' && *c <= 'z' ? *c - 32 : *c;
    line[at + 16 < len ? at + 16 : len] = 0;
    doom_text(grb, 9, "DOOM", f.light);
    doom_text(grb, 22, line + at, f.light);
    a.held = f.held;
    return;
  }
  if (a.light != f.light) doom_tables(a, f.light);
  doom_buttons(a, f, mode);
  a.held = f.held;
  int turn = 0, forward = 0;
  if (mode == DOOM_PLAY) {
    float gx = f.acc[1], gy = -f.acc[0], pitch = atan2f(f.acc[2], sqrtf(gx * gx + gy * gy));
    if (a.mode != DOOM_PLAY) a.neutral = pitch;
    turn = (int)roundf(DOOM_TURN_MAX * doom_shape(gx, DOOM_TURN_DEAD, DOOM_TURN_FULL));
    forward = (int)roundf(DOOM_WALK_MAX * doom_shape(pitch - a.neutral, DOOM_WALK_DEAD, DOOM_WALK_FULL));
  }
  a.mode = mode;
  // One tic when one is due, never more: a slow frame slows the game instead of skipping.
  if ((a.tic_s += f.dt) >= DOOM_TIC_S) {
    a.tic_s = a.tic_s - DOOM_TIC_S < DOOM_TIC_S ? a.tic_s - DOOM_TIC_S : DOOM_TIC_S;
    if (doom_badge_tick(turn, forward)) doom_shrink(a);
    mode = doom_badge_mode();
  }
  if (mode != DOOM_FAILED) doom_draw(a, f, grb, mode);
#endif
}

constexpr BadgeApp APP_DOOM = {"DOOM", BADGE_PLAY, sizeof(DoomApp), true, doom_app_start, doom_app_frame};
