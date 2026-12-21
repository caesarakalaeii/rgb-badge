// g++ -std=c++17 -O2 -Wall -Wextra -Isrc -o /tmp/test_doom test/test_doom.cpp && /tmp/test_doom
// The Doom app's side (src/app_doom.h) against a fake engine behind the same
// doom_badge_* functions as doom/doomgeneric_badge.c: when it starts the
// engine, the pace of the tics, what the buttons and the tilt send in each of
// Doom's modes, the picture, the health bar and the tally.
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#define BADGE_DOOM
#include "app_doom.h"

// The fake engine.
static int starts, ticks, last_turn, last_forward, mode_now = DOOM_OFF, health = 100, tally[3];
static bool start_ok = true, tick_ok = true;
static char started_with[64], error_now[32];
static int events[64][2], n_events;
static unsigned char screen[320 * 200], palette[768];

extern "C" {
int doom_badge_start(const char *path) {
  starts++;
  snprintf(started_with, sizeof started_with, "%s", path);
  if (!start_ok) return strcpy(error_now, "NO WAD"), mode_now = DOOM_FAILED, 0;
  return mode_now = DOOM_SHOW, 1;
}
int doom_badge_tick(int turn, int forward) {
  ticks++, last_turn = turn, last_forward = forward;
  if (!tick_ok) strcpy(error_now, "R_FINDPLANE: NO MORE"), mode_now = DOOM_FAILED;
  return tick_ok;
}
void doom_badge_key(int down, int key) {
  assert(n_events < 64);
  events[n_events][0] = down, events[n_events++][1] = key;
}
const char *doom_badge_error(void) { return error_now; }
int doom_badge_mode(void) { return mode_now; }
const unsigned char *doom_badge_screen(unsigned char rgb[768]) {
  memcpy(rgb, palette, 768);
  return screen;
}
int doom_badge_health(void) { return health; }
void doom_badge_tally(int pct[3]) { memcpy(pct, tally, sizeof tally); }
}

static DoomApp app;
static BadgeGrb grb;
static uint16_t best;
static BadgeFrame f;

static void frame(uint8_t held, float dt = 1 / 60.0f, float ax = -1, float ay = 0, float az = 0) {
  uint8_t pressed = held & ~app.held & (BADGE_TOP | BADGE_BOTTOM);
  f = {dt, {ax, ay, az}, {0, 0, 0}, nullptr, 0, held, pressed, 1, &best, 0};
  doom_app_frame(&app, f, grb);
}
static int peak() {
  int most = 0;
  for (auto &lane : grb)
    for (uint8_t v : lane) most = v > most ? v : most;
  return most;
}
static int lit() {
  int n = 0;
  for (int y = 0; y < LED_H; y++)
    for (int x = 0; x < LED_W; x++) n += led_pixel(grb, x, y)[0] || led_pixel(grb, x, y)[1] || led_pixel(grb, x, y)[2];
  return n;
}
// A pixel of the sideways picture as red, green, blue.
static const uint8_t *wide(int x, int y, uint8_t rgb[3]) {
  const uint8_t *l = led_pixel(grb, LED_W - 1 - y, x);
  rgb[0] = l[1], rgb[1] = l[0], rgb[2] = l[2];
  return rgb;
}
static bool sent(int down, int key) {
  for (int i = 0; i < n_events; i++)
    if (events[i][0] == down && events[i][1] == key) return true;
  return false;
}

int main() {
  memset(&app, 0, sizeof app);
  doom_app_start(&app, 1);
  // Not started until a middle press: then LOADING for a frame, and the engine starts once, on the card's WAD.
  for (int i = 0; i < 60; i++) frame(0);
  assert(starts == 0 && lit() > 0 && peak() <= LED_MAX_LEVEL);
  frame(BADGE_MIDDLE);
  assert(starts == 0);
  frame(0);
  assert(starts == 1 && !strcmp(started_with, "/sd/doom1.wad"));
  // 35 tics a second at 60 frames a second; at 30 frames a second one a frame (slower, never piling up).
  ticks = 0;
  for (int i = 0; i < 600; i++) frame(0);
  assert(ticks >= 349 && ticks <= 351);
  ticks = 0;
  for (int i = 0; i < 300; i++) frame(0, 1 / 30.0f);
  assert(ticks == 300);
  // The title (or a demo): the buttons are fire, use and strafe, which also open Doom's menu.
  n_events = 0;
  frame(BADGE_MIDDLE);
  assert(n_events == 1 && sent(1, DOOM_KEY_FIRE));
  // Doom's menu: top up, bottom down, middle chooses. A key goes up as the key it went down as.
  mode_now = DOOM_MENU;
  frame(0);
  assert(sent(0, DOOM_KEY_FIRE));
  n_events = 0;
  frame(BADGE_TOP), frame(0), frame(BADGE_BOTTOM), frame(0), frame(BADGE_MIDDLE);
  assert(sent(1, DOOM_KEY_UP) && sent(0, DOOM_KEY_UP) && sent(1, DOOM_KEY_DOWN) && sent(0, DOOM_KEY_DOWN) && sent(1, DOOM_KEY_ENTER));
  mode_now = DOOM_PLAY;
  n_events = 0;
  frame(0);
  assert(n_events == 1 && sent(0, DOOM_KEY_ENTER));
  // Playing: middle fires while held, top uses, bottom strafes while held and, tapped, picks the next weapon.
  n_events = 0;
  frame(BADGE_MIDDLE), frame(BADGE_MIDDLE | BADGE_TOP), frame(0);
  assert(sent(1, DOOM_KEY_FIRE) && sent(1, DOOM_KEY_USE) && sent(0, DOOM_KEY_FIRE) && sent(0, DOOM_KEY_USE));
  n_events = 0;
  frame(BADGE_BOTTOM), frame(0);
  assert(sent(1, DOOM_KEY_STRAFE) && sent(0, DOOM_KEY_STRAFE) && sent(1, DOOM_KEY_NEXT) && sent(0, DOOM_KEY_NEXT));
  n_events = 0;
  for (int i = 0; i < 30; i++) frame(BADGE_BOTTOM);
  frame(0);
  assert(sent(0, DOOM_KEY_STRAFE) && !sent(1, DOOM_KEY_NEXT));
  // Top and bottom together: Escape, Doom's menu or out of it.
  n_events = 0;
  frame(BADGE_TOP), frame(BADGE_TOP | BADGE_BOTTOM), frame(BADGE_TOP | BADGE_BOTTOM), frame(0);
  assert(sent(1, DOOM_KEY_ESCAPE) && sent(0, DOOM_KEY_ESCAPE) && !sent(1, DOOM_KEY_NEXT));
  int escapes = 0;
  for (int i = 0; i < n_events; i++) escapes += events[i][1] == DOOM_KEY_ESCAPE && events[i][0];
  assert(escapes == 1);
  // A question (quit? nightmare?): any button says no.
  mode_now = DOOM_ASK;
  n_events = 0;
  frame(BADGE_MIDDLE), frame(0);
  assert(sent(1, DOOM_KEY_ESCAPE) && !sent(1, DOOM_KEY_FIRE));
  // The tilt, held sideways: upright is still, wherever play began; a steering-wheel tilt to the
  // right turns right, the top edge tilted away walks forward, towards you back. Not in the menu.
  mode_now = DOOM_MENU;
  frame(0);
  mode_now = DOOM_PLAY;
  float c = cosf(0.5f), s = sinf(0.5f);  // play begins tilted back half a radian
  frame(0, 1 / 30.0f, -c, 0, s);
  frame(0, 1 / 30.0f, -c, 0, s);
  assert(last_turn == 0 && last_forward == 0);
  frame(0, 1 / 30.0f, -c * cosf(0.4f), c * sinf(0.4f), s);
  assert(last_turn > 40 && last_forward == 0);
  frame(0, 1 / 30.0f, -c * cosf(0.4f), -c * sinf(0.4f), s);
  assert(last_turn < -40);
  frame(0, 1 / 30.0f, -cosf(0.9f), 0, sinf(0.9f));
  assert(last_turn == 0 && last_forward == DOOM_WALK_MAX);
  frame(0, 1 / 30.0f, -cosf(0.25f), 0, sinf(0.25f));
  assert(last_forward < 0);
  mode_now = DOOM_MENU;
  frame(0, 1 / 30.0f, -cosf(0.9f), 0.5f, sinf(0.9f));
  assert(last_turn == 0 && last_forward == 0);
  mode_now = DOOM_PLAY;
  // The picture: 5 by 5 pixels to an LED, the badge turned with its top edge to the left.
  memset(screen, 0, sizeof screen);
  memset(palette, 0, sizeof palette);
  palette[3] = palette[4] = palette[5] = 255;    // 1: white
  palette[6] = palette[7] = palette[8] = 128;    // 2: mid grey
  for (int y = 0; y < 5; y++)
    for (int x = 0; x < 5; x++) screen[y * 320 + x] = 1, screen[y * 320 + 5 + x] = 2, screen[y * 320 + 10 + x] = (x + y) % 2;
  frame(0, 1 / 30.0f);
  uint8_t a[3], b[3], d[3], e[3];
  assert(wide(0, 0, a)[0] == LED_MAX_LEVEL && a[1] == a[0] && a[2] == a[0]);
  assert(wide(1, 0, b)[0] > 0 && b[0] < a[0] && !wide(3, 0, e)[0] && !wide(0, 1, e)[0]);
  assert(wide(2, 0, d)[0] > b[0]);  // half white is brighter than mid grey: averaged as light, not as numbers
  // At half the LIGHT nothing goes above half the levels.
  f.light = 0.5f;
  doom_app_frame(&app, f, grb);
  assert(peak() <= LED_MAX_LEVEL / 2 && wide(0, 0, a)[0] == LED_MAX_LEVEL / 2);
  // Health along the bottom of the picture: all of it at 100, a quarter at 25, none when dead.
  memset(screen, 0, sizeof screen);
  frame(0, 1 / 30.0f);
  int row = 0;
  for (int x = 0; x < WIDE_W; x++) row += wide(x, WIDE_H - 1, a)[1] > 0;
  assert(row == WIDE_W);
  health = 25;
  frame(0, 1 / 30.0f);
  row = 0;
  for (int x = 0; x < WIDE_W; x++) row += wide(x, WIDE_H - 1, a)[0] > 0;
  assert(row == WIDE_W / 4 && !wide(WIDE_W / 4, WIDE_H - 1, a)[0]);
  health = 0;
  frame(0, 1 / 30.0f);
  assert(lit() == 0);
  // The level's tally: kills, items and secrets in percent, and the best kills, kept.
  mode_now = DOOM_TALLY;
  tally[0] = 85, tally[1] = 40, tally[2] = 0;
  frame(0);
  assert(best == 85 && lit() > 50 && peak() <= LED_MAX_LEVEL);
  tally[0] = 60;
  frame(0);
  assert(best == 85);
  // Left (the badge's menu) and back: start() lets go of every key Doom may still hold down.
  n_events = 0;
  memset(&app, 0, sizeof app);
  doom_app_start(&app, 2);
  assert(sent(0, DOOM_KEY_FIRE) && sent(0, DOOM_KEY_USE) && sent(0, DOOM_KEY_STRAFE));
  // The engine stops with an error: it says so and is not run again.
  mode_now = DOOM_PLAY;
  tick_ok = false;
  frame(0, 1 / 30.0f);
  ticks = 0;
  for (int i = 0; i < 60; i++) frame(BADGE_MIDDLE * (i % 2));
  assert(ticks == 0 && lit() > 0 && peak() <= LED_MAX_LEVEL);
  // No WAD on the card: it says so, and a press does not try again.
  memset(&app, 0, sizeof app);
  doom_app_start(&app, 3);
  mode_now = DOOM_OFF, start_ok = false, starts = 0;
  frame(BADGE_MIDDLE), frame(0), frame(0);
  assert(starts == 1 && mode_now == DOOM_FAILED && lit() > 0);
  frame(BADGE_MIDDLE), frame(0), frame(0);
  assert(starts == 1);
  puts("app_doom.h ok");
}
