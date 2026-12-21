// g++ -std=c++17 -O2 -Isrc -o /tmp/test_dodge test/test_dodge.cpp && /tmp/test_dodge
// DODGE (src/app_dodge.h) on the host: the buttons, tilting, walls that
// block and hit, the score, the best score, the beat, and a player that
// knows the rules surviving minutes of every pattern (the patterns are fair).
#include <assert.h>
#include <stdio.h>
#include "badge_app.h"
#include "app_dodge.h"

static BadgeGrb grb;
static uint16_t best;
static Dodge g;
static float light = 1;

static int peak() {
  int top = 0;
  for (auto &lane : grb)
    for (uint8_t v : lane) top = v > top ? v : top;
  return top;
}
static int lit() {
  int n = 0;
  for (int y = 0; y < LED_H; y++)
    for (int x = 0; x < LED_W; x++) n += led_pixel(grb, x, y)[0] + led_pixel(grb, x, y)[1] + led_pixel(grb, x, y)[2] > 0;
  return n;
}
static void step(uint8_t held, uint8_t pressed, float ax = 0, const float *sound = nullptr, int n = 0) {
  BadgeFrame f = {1 / 60.0f, {ax, 1, 0}, {0, 0, 0}, sound, n, held, pressed, light, &best, 0};
  dodge_app_frame(&g, f, grb);
  assert(peak() <= LED_MAX_LEVEL);
}
static void run(uint8_t held, int frames, float ax = 0) {
  for (int i = 0; i < frames; i++) step(held, 0, ax);
}
static void press(uint8_t k) {  // the middle one counts on its release
  if (k == BADGE_MIDDLE) step(k, 0), step(0, k);
  else step(k, k), step(0, 0);
}
static void begin_round() {
  run(0, 60);
  press(BADGE_TOP);
  assert(g.mode == DODGE_PLAY);
  g.rings = 0, g.ahead = 1e9f;  // no walls unless a test puts them there
}

int main() {
  dodge_app_start(&g, 1);
  assert(g.mode == DODGE_IDLE && !g.played && !g.tilt);
  run(0, 30);
  assert(lit() > 50 && lit() < LED_W * LED_H / 2);  // the field turns behind the title; mostly dark

  // The middle button switches tilting on and off before a round.
  press(BADGE_MIDDLE);
  assert(g.tilt);
  press(BADGE_MIDDLE);
  assert(!g.tilt);

  // Top turns the dot anticlockwise, bottom clockwise.
  begin_round();
  float p0 = g.pos;
  run(BADGE_TOP, 6);
  float moved = dodge_wrap(p0 - g.pos);
  assert(fabsf(moved - 6 / 60.0f * DODGE_TURN) < 0.01f);
  run(BADGE_BOTTOM, 6);
  assert(fabsf(dodge_wrap(g.pos - p0 + 3) - 3) < 0.01f);

  // A wall beside the dot stops it; it is no hit.
  g.pos = 0.5f;
  g.ring[0] = {DODGE_ORBIT - 1, 1 << 1};
  g.rings = 1;
  run(BADGE_BOTTOM, 6);
  assert(g.mode == DODGE_PLAY && g.pos > 0.8f && g.pos < 1);
  run(BADGE_TOP, 3);  // and away again
  assert(g.pos < 0.8f);
  // Round a corner the dot comes nearest the centre: a wall that has passed the middle of
  // its side still reaches it there, and stops it.
  g.pos = 5.11f;
  g.ring[0] = {2.9f, 1 << 4};
  run(BADGE_TOP, 1);
  assert(g.mode == DODGE_PLAY && g.pos >= 5);

  // A wall that reaches the dot ends the round: the score is the time, and it is the best.
  g.rings = 0, g.pos = 0.5f;
  g.time = 12.34f;
  g.ring[0] = {DODGE_ORBIT + 1, 077};
  g.rings = 1;
  run(0, 30);
  assert(g.mode == DODGE_IDLE && g.played && g.score == 123 && best == 123);
  press(BADGE_TOP);  // too soon after the crash: no new round yet
  assert(g.mode == DODGE_IDLE);

  // A worse round keeps the best.
  begin_round();
  g.time = 5;
  g.ring[0] = {DODGE_ORBIT + 1, 077};
  g.rings = 1;
  run(0, 30);
  assert(g.mode == DODGE_IDLE && g.score == 50 && best == 123);

  // Tilted: leaning the badge clockwise turns the dot clockwise; a little lean is nothing.
  run(0, 60);
  press(BADGE_MIDDLE);
  assert(g.tilt);
  begin_round();
  p0 = g.pos;
  run(0, 10, 0.03f);
  assert(fabsf(g.pos - p0) < 1e-4f);
  run(0, 10, 0.5f);
  assert(dodge_wrap(g.pos - p0) > 0.5f && dodge_wrap(g.pos - p0) < 3);
  run(0, 10, -0.5f);
  assert(fabsf(dodge_wrap(g.pos - p0 + 3) - 3) < 0.05f);

  // The walls come faster as time goes on, and every frame stays dark enough.
  float slow = dodge_speed(0), fast = dodge_speed(120);
  assert(fast > 1.5f * slow);

  // A beat in the music makes the walls pulse (after the ear has had a few seconds to settle).
  static float beat[267];
  memset(&g, 0, sizeof g);
  dodge_app_start(&g, 2);
  bool pulsed = false;
  for (int i = 0; i < 600; i++) {
    bool on = i % 30 < 4;  // a 60 Hz thump twice a second
    for (int k = 0; k < 267; k++) beat[k] = on ? 0.5f * sinf(k * 2 * 3.14159f * 60 / 16000) : 0.002f * sinf(k * 1.3f);
    step(0, 0, 0, beat, 267);
    pulsed |= i > 300 && g.pulse > 0.8f;
  }
  assert(pulsed);

  // Someone who knows the rules lives through three minutes of patterns: aim for the
  // nearest opening of the next ring that no wall at the dot's distance is in the way of.
  memset(&g, 0, sizeof g);
  dodge_app_start(&g, 3);
  light = 2;
  run(0, 60);
  press(BADGE_BOTTOM);
  int frames = 0;
  for (; frames < 180 * 60 && g.mode == DODGE_PLAY; frames++) {
    float dp = DODGE_ORBIT * cosf(DODGE_SIDE / 2);
    const DodgeRing *next = nullptr;
    for (int i = 0; i < g.rings; i++)
      if (g.ring[i].d > dp - DODGE_DOT && (!next || g.ring[i].d < next->d)) next = &g.ring[i];
    uint8_t held = 0;
    if (next) {
      int here = (int)g.pos % DODGE_SIDES, best_go = 99;
      for (int go = -3; go <= 3; go++) {
        int to = (here + go + DODGE_SIDES) % DODGE_SIDES;
        if (next->walls >> to & 1) continue;
        bool clear = true;
        for (int k = 1; k <= abs(go); k++) clear &= !dodge_wall_at(g, here + (go > 0 ? k : -k) + 0.5f);
        if (clear && abs(go) < abs(best_go)) best_go = go;
      }
      float aim = best_go == 99 ? g.pos : here + best_go + 0.5f, off = aim - g.pos;
      held = off > 0.12f ? BADGE_BOTTOM : off < -0.12f ? BADGE_TOP : 0;
    }
    step(held, 0);
  }
  printf("the bot lived %.1f s\n", frames / 60.0f);
  assert(frames >= 180 * 60);

  puts("app_dodge.h ok");
}
