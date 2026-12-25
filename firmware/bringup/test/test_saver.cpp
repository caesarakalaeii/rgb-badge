// g++ -std=c++17 -O2 -Wall -Wextra -Isrc -o /tmp/test_saver test/test_saver.cpp && /tmp/test_saver
// The screen saver on the host: its scenes, their order and timing, the buttons, the pictures
// it holds, and that its light stays low and changes smoothly.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "badge_app.h"
#include "app_saver.h"

static BadgeGrb grb;
static SaverApp *app;

// The name's rows show the name, whole and steady, and nothing else.
static void check_name(float light) {
  uint8_t want[3];
  int lit = 0;
  for (int c = 0; c < 3; c++) want[c] = saver_level(SAVER_NAME_COLOUR[c] * light);
  for (int y = 0; y < SAVER_TOP; y++)
    for (int x = 0; x < LED_W; x++) {
      const uint8_t *l = led_pixel(grb, x, y);
      bool on = saver_name_at(x, y);
      lit += on;
      assert(l[1] == (on ? want[0] : 0) && l[0] == (on ? want[1] : 0) && l[2] == (on ? want[2] : 0));
    }
  assert(lit > 100);
}

static void frame(uint8_t pressed = 0, float light = 1) {
  BadgeFrame f = {1 / 60.0f, {0, 1, 0}, {0, 0, 0}, nullptr, 0, 0, pressed, light, nullptr, 0};
  saver_app_frame(app, f, grb);
  check_name(light);  // in every frame of this test: held, swirling, paused
}
static void run(float seconds, float light = 1) {
  for (int i = 0; i < (int)(seconds * 60 + 0.5f); i++) frame(0, light);
}
static int level(int x, int y, int c) { return led_pixel(grb, x, y)[c]; }
static int peak() {
  int p = 0;
  for (int y = 0; y < LED_H; y++)
    for (int x = 0; x < LED_W; x++)
      for (int c = 0; c < 3; c++) p = level(x, y, c) > p ? level(x, y, c) : p;
  return p;
}
static long total() {  // the frame's light: its levels added up
  long t = 0;
  for (int y = 0; y < LED_H; y++)
    for (int x = 0; x < LED_W; x++)
      for (int c = 0; c < 3; c++) t += level(x, y, c);
  return t;
}
static void wait_for(int scene) {  // until that scene is held
  for (int i = 0; i < 60 * 120 && !(app->scene == scene && app->morph >= 1); i++) frame();
  assert(app->scene == scene && app->morph >= 1);
}

int main() {
  app = (SaverApp *)calloc(1, APP_SAVER.bytes);
  assert(APP_SAVER.bytes == sizeof(SaverApp) && APP_SAVER.group == BADGE_SHOW && APP_SAVER.fast);
  APP_SAVER.start(app, 1);

  // Every scene fits the matrix and the points it has room for; each has something to show.
  static SaverPoint pts[SAVER_MAX];
  int wedge[SAVER_WEDGES + 1];
  for (int s = 0; s < SAVER_SCENE_COUNT; s++) {
    int n = saver_build(pts, wedge, saver_scene(s));
    assert(n > 20 && n <= SAVER_MAX && wedge[0] == 0 && wedge[SAVER_WEDGES] == n);
    for (int i = 0; i < n; i++) assert(pts[i].x < LED_W && pts[i].y >= SAVER_TOP && pts[i].y < LED_H);
    for (int k = 0; k < SAVER_WEDGES; k++)
      for (int i = wedge[k]; i < wedge[k + 1]; i++) assert(pts[i].order >> 7 == k && pts[i].order == saver_order(pts[i].x, pts[i].y));
  }

  // One emote, one soldering iron, and All-Chat's mark.
  int emotes = 0, irons = 0, marks = 0;
  for (int s = 0; s < SAVER_SCENE_COUNT; s++) {
    const SaverArt *art = saver_scene(s).art;
    emotes += art == &SAVER_EMOTE, irons += art == &SAVER_IRON, marks += art == &SAVER_ALLCHAT;
  }
  assert(emotes == 1 && irons == 1 && marks == 1);

  // It begins with All-Chat's mark swirling in out of the dark, then holds it.
  assert(app->scene == 0 && app->morph < 1);
  frame();
  long first = total();
  run(saver_scene(0).enter_s + 0.05f);
  assert(app->scene == 0 && app->morph >= 1 && total() > first);

  // On its own it goes through every scene in order and around again; the light stays low
  // (never above level 16, nothing near a full screen) and changes smoothly from frame to frame.
  long most = 0, sum = 0, jump = 0, frames = 0, before = total();
  clock_t t0 = clock();
  int seen = 0;
  for (int s = 1; s <= SAVER_SCENE_COUNT; s++) {
    while (!(app->scene == s % SAVER_SCENE_COUNT && app->morph >= 1)) {
      frame();
      long t = total();
      assert(peak() <= LED_MAX_LEVEL);
      most = t > most ? t : most, sum += t, frames++;
      jump = labs(t - before) > jump ? labs(t - before) : jump, before = t;
      assert(frames < 60 * 200);
    }
    seen |= 1 << app->scene;
  }
  assert(seen == (1 << SAVER_SCENE_COUNT) - 1);
  const long full = (long)LED_W * LED_H * 3 * LED_MAX_LEVEL;
  printf("  %.0f us a frame on this host\n", (clock() - t0) * 1e6 / CLOCKS_PER_SEC / frames);
  printf("  a loop: %.0f s, light at most %.0f %% of a white screen, %.1f %% on average, at most %.2f %% more or less a frame\n",
         frames / 60.0, 100.0 * most / full, 100.0 * sum / frames / full, 100.0 * jump / full);
  fflush(stdout);
  assert(most < full / 4 && sum / frames < full / 10 && jump < full / 50);

  // Held, the 40C3 logo is exactly its picture: each LED of the art at its level, nothing else.
  int logo = 0;
  while (saver_scene(logo).art != &SAVER_LOGO40C3) logo++;
  wait_for(logo);
  run(0.5f);  // the swirl's trails gone, the eye still asleep
  const SaverScene sc = saver_scene(logo);
  int lit = 0, want = 0;
  for (int y = 0; y < SAVER_TOP; y++)
    for (int x = 0; x < LED_W; x++) want += saver_name_at(x, y);
  for (int i = 0; i < SAVER_LOGO40C3.n; i++) {
    const uint8_t *l = SAVER_LOGO40C3.leds + 6 * i;
    int x = l[0] + (LED_W - SAVER_LOGO40C3.w) / 2, y = l[1] + sc.art_y;
    for (int c = 0; c < 3; c++) assert(abs(led_pixel(grb, x, y)[c] - (c == 0 ? l[3] : c == 1 ? l[2] : l[4]) / 16.0f) <= 0.5f);  // grb order
  }
  for (int y = 0; y < LED_H; y++)
    for (int x = 0; x < LED_W; x++) lit += level(x, y, 0) || level(x, y, 1) || level(x, y, 2);
  for (int i = 0; i < SAVER_LOGO40C3.n; i++) {
    const uint8_t *l = SAVER_LOGO40C3.leds + 6 * i;
    want += l[2] >= 8 || l[3] >= 8 || l[4] >= 8;
  }
  for (const char *const *line = sc.lines; *line; line++)
    for (const char *ch = *line; *ch; ch++)
      for (int b = 0; b < 15; b++) want += saver_glyph(*ch) >> b & 1;
  assert(lit == want);
  // Brighter LIGHT, brighter picture, never above 16.
  long at1 = total();
  frame(0, 2);
  assert(total() > at1 * 3 / 2 && peak() <= LED_MAX_LEVEL);

  // Bottom goes to the next scene at once, top to the one before; around the ends too.
  frame(BADGE_BOTTOM);
  assert(app->scene == logo + 1 && app->morph < 1);
  frame(BADGE_TOP);
  frame(BADGE_TOP);
  assert(app->scene == logo - 1);
  wait_for(logo - 1);
  for (int i = 0; i < logo; i++) frame(BADGE_TOP);
  assert(app->scene == SAVER_SCENE_COUNT - 1);
  frame(BADGE_BOTTOM);
  assert(app->scene == 0);

  // Middle pauses: the scene stays however long; middle again, and it goes on.
  wait_for(0);
  frame(BADGE_MIDDLE);
  assert(app->paused);
  run(60);
  assert(app->scene == 0 && app->morph >= 1);
  frame(BADGE_MIDDLE);
  assert(!app->paused);
  run(saver_scene(0).hold_s + saver_scene(1).enter_s + 0.1f);
  assert(app->scene == 1);

  // The 40C3 logo then wakes: its eye has a pupil, which moves; and it shuts.
  wait_for(logo);
  const int ex = (int)SAVER_EYE_X, ey = (int)SAVER_EYE_Y;
  assert(level(ex, ey, 0) == 0);
  run(SAVER_EYE_AT + 1);
  assert(level(ex, ey, 0) > 0 && level(ex - 5, ey, 0) == 0);
  run(1);
  assert(level(ex - 4, ey, 0) > 0 && level(ex + 3, ey, 0) == 0);
  run(0.8f);
  assert(level(ex - 5, ey, 0) > 0 && level(ex + 5, ey, 0) > 0);

  // Each way in ends as the scene is held: nothing jumps when it arrives (but for a trail or a blink).
  for (int s = 0; s < SAVER_SCENE_COUNT; s++) {
    wait_for((s + SAVER_SCENE_COUNT - 1) % SAVER_SCENE_COUNT);
    while (!(app->scene == s && app->morph > 0.995f)) frame();
    static BadgeGrb last;
    memcpy(last, grb, sizeof grb);
    run(0.1f);
    int off = 0;
    for (int l = 0; l < LANES; l++)
      for (int i = 0; i < LANE_LEDS * 3; i++) off += abs(last[l][i] - grb[l][i]) > 3;
    assert(off < 90);  // about 30 LEDs; a picture an LED out of place changes far more
  }

  // The emote drives in from the right, overshoots its place and comes to rest on it.
  int car = 0;
  while (saver_scene(car).enter != SAVER_BY_DRIVE) car++;
  assert(saver_scene(car).art == &SAVER_EMOTE && saver_car(0) == LED_W && saver_car(0.4f) < -1);
  assert(fabsf(saver_car(saver_scene(car).enter_s)) < 0.5f);
  // Characters are found from their points, and their places from their numbers.
  for (int s = 0; s < SAVER_SCENE_COUNT; s++) {
    const SaverScene &c = saver_scene(s);
    int n = saver_build(pts, wedge, c), last = -1;
    for (int i = 0; i < n; i++) {
      int k = saver_char(c, pts[i]), x, y;
      if (k < 0) continue;
      saver_char_at(c, k, x, y);
      assert(pts[i].x >= x && pts[i].x < x + 3 && pts[i].y >= y && pts[i].y < y + 5);
      last = k > last ? k : last;
    }
    assert(last == saver_chars(c) - 1);
  }

  // The soldering iron smokes: something moves above its tip while it is held.
  int iron = 0;
  while (saver_scene(iron).art != &SAVER_IRON) iron++;
  wait_for(iron);
  run(0.5f);
  static BadgeGrb was;
  memcpy(was, grb, sizeof grb);
  run(0.5f);
  assert(memcmp(was, grb, sizeof grb));

  free(app);
  puts("app_saver.h ok");
}
