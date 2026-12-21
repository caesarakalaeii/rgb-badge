// g++ -std=c++17 -O2 -Isrc -o /tmp/test_safari test/test_safari.cpp && /tmp/test_safari
// The photo safari (src/app_safari.h) on the host: looking round with the
// gyroscope and the buttons, what a photo scores, a roll and its result.
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "badge_app.h"
#include "app_safari.h"

static SafariApp app;
static uint8_t grb[LANES][LANE_LEDS * 3];
static uint16_t best;
static uint8_t last_held;
static int peak;

// Frames of 1/60 s, upright, with these buttons held, turning this fast (degrees a second).
static void run(int frames, uint8_t held = 0, float gx = 0, float gy = 0, float light = 1) {
  for (int i = 0; i < frames; i++) {
    uint8_t pressed = held & ~last_held & (BADGE_TOP | BADGE_BOTTOM);
    last_held = held;
    BadgeFrame f = {1 / 60.0f, {0, 1, 0}, {gx, gy, 0}, nullptr, 0, held, pressed, light, &best, 0};
    APP_SAFARI.frame(&app, f, grb);
    for (auto &lane : grb)
      for (uint8_t v : lane) peak = v > peak ? v : peak;
  }
}

static int lit() {
  int n = 0;
  for (auto &lane : grb)
    for (uint8_t v : lane) n += v;
  return n;
}

// How far the view has turned since `from`, -120 to 120 LEDs.
static float turned(float from) { return safari_wrap(app.cam_x - from + SAFARI_W / 2, SAFARI_W) - SAFARI_W / 2; }

// Every animal behind the camera, still; the first one, if asked, where the view's
// centre is plus dx, its feet at row y of the world, doing `state`.
static void place(int kind = -1, uint8_t state = SAFARI_IDLE, float dx = 0, float y = 0) {
  for (SafariAnimal &n : app.animal)
    n.x = safari_wrap(app.cam_x + LED_W / 2 + SAFARI_W / 2, SAFARI_W), n.state = SAFARI_IDLE, n.t = 0, n.left = 99;
  if (kind < 0) return;
  SafariAnimal &n = app.animal[0];
  n.kind = kind, n.state = state, n.x = safari_wrap(app.cam_x + LED_W / 2 + dx, SAFARI_W), n.y = y, n.vx = 1, n.phase = 1;
}

static int score() { return safari_score(app).points; }

// A snap, then the photo shown until it goes.
static void snap() {
  run(1, BADGE_MIDDLE);
  run((int)(SAFARI_REVIEW_S * 60) + 2);
}

int main() {
  for (const SafariKind &k : SAFARI_KINDS)  // every picture is w by h
    for (const char *art : k.art) assert(strlen(art) == (size_t)k.w * k.h && k.peek <= k.h);
  APP_SAFARI.start(&app, 7);
  run(1);
  assert(app.mode == SAFARI_PLAY && app.film == SAFARI_FILM && app.score == 0 && lit() > 0);

  // Turning right (+y, the back towards the right) looks right: 60 degrees is a screen.
  float x0 = app.cam_x;
  run(60, 0, 0, 60);
  assert(fabsf(turned(x0) - LED_W) < 1);
  run(60, 0, 0, -60);
  assert(fabsf(turned(x0)) < 1);
  // Looking up (+x, the back towards the sky) moves the view up; it comes back level by
  // itself, and never past the world's top.
  run(30, 0, 30);
  assert(app.cam_y < SAFARI_CAM_Y - 8);
  run(600);
  assert(fabsf(app.cam_y - SAFARI_CAM_Y) < 1);
  run(60, 0, 300);
  assert(app.cam_y == 0);
  run(600);
  // The buttons pan as well: bottom to the right, top to the left.
  x0 = app.cam_x;
  run(60, BADGE_BOTTOM);
  assert(turned(x0) > 30 && turned(x0) < 90);
  run(120, BADGE_TOP);
  assert(turned(x0) < -30);
  run(30);
  // The gyroscope's rest offset (some 2 degrees a second, docs/pdb-bringup-u2.md) is learnt:
  // 20 s of it moves the view a few LEDs, not the 27 it would.
  x0 = app.cam_x;
  run(1200, 0, 1.5f, -2);
  assert(fabsf(turned(x0)) < 6 && fabsf(app.cam_y - SAFARI_CAM_Y) < 2);
  run(1200);

  // What a photo scores: an animal in it, more the closer to the centre, the nearer and the
  // more of it shows, and much more doing something.
  place();
  assert(score() == 0);
  int feet = (int)app.cam_y + LED_H / 2 + 5;  // a ten-high animal centred
  place(SAFARI_GOO, SAFARI_IDLE, 0, feet);
  int idle = score();
  assert(idle > 30);
  place(SAFARI_GOO, SAFARI_IDLE, 12, feet);
  assert(score() < idle && score() > 0);
  place(SAFARI_GOO, SAFARI_IDLE, 20, feet);
  assert(score() < idle / 2 && score() > 0);  // half of it out of the picture
  place(SAFARI_GOO, SAFARI_IDLE, 0, SAFARI_NEAR - 3);
  assert(score() < idle / 2 && score() > 0);  // far off and small
  place(SAFARI_GOO, SAFARI_HIDE, 0, feet);
  run(30);  // ducked into the grass
  assert(score() < idle && score() > 0);
  place(SAFARI_GOO, SAFARI_SLEEP, 0, feet);
  assert(score() > idle * 3 / 2);
  place(SAFARI_FOX, SAFARI_ACT, 0, feet);
  assert(score() > idle * 5 / 2);
  place(SAFARI_GOO, SAFARI_IDLE, SAFARI_W / 2, feet);
  assert(score() == 0);
  for (int kind = 0; kind < SAFARI_KINDS_N; kind++) {  // every kind can be caught
    place(kind, SAFARI_IDLE, 0, SAFARI_KINDS[kind].flies ? feet - 20 : feet);
    assert(score() > 0);
  }

  // The middle button snaps at once when it goes down: the film counts down, the photo's
  // points add up, a flash, and the photo shows for a while; holding or pressing again
  // meanwhile does nothing, and the view stays.
  place(SAFARI_FOX, SAFARI_ACT, 0, feet);
  int want = score(), before = lit();
  run(1, BADGE_MIDDLE);
  assert(app.mode == SAFARI_REVIEW && app.film == SAFARI_FILM - 1 && app.score == want && app.shot == want);
  assert(lit() > 3 * before);
  x0 = app.cam_x;
  run(20, BADGE_MIDDLE, 0, 100);
  run(1);
  run(1, BADGE_MIDDLE);
  assert(app.film == SAFARI_FILM - 1 && app.cam_x == x0);
  run((int)(SAFARI_REVIEW_S * 60));
  assert(app.mode == SAFARI_PLAY);
  run(1);
  // The roll's other photos; after the last one the result, and the best score kept.
  for (int i = 1; i < SAFARI_FILM; i++) {
    place();
    assert(app.mode == SAFARI_PLAY);
    snap();
  }
  assert(app.mode == SAFARI_RESULTS && app.score == want && best == want && app.new_best);
  // A press starts the next roll, but not one in the first moment.
  run(1, BADGE_TOP);
  run(1);
  assert(app.mode == SAFARI_RESULTS);
  run(60);
  run(1, BADGE_MIDDLE);
  assert(app.mode == SAFARI_PLAY && app.film == SAFARI_FILM && app.score == 0);
  run(1);
  // A worse roll leaves the best alone.
  for (int i = 0; i < SAFARI_FILM; i++) {
    place();
    snap();
  }
  assert(app.mode == SAFARI_RESULTS && app.score == 0 && best == want && !app.new_best);
  run(60);
  run(1, BADGE_BOTTOM);
  assert(app.mode == SAFARI_PLAY);

  // Never brighter than LED_MAX_LEVEL, at the brightest LIGHT too, flash and all.
  run(60, 0, 20, 30, 2);
  run(1, BADGE_MIDDLE, 0, 0, 2);
  run(200, 0, 0, 0, 2);
  assert(peak <= LED_MAX_LEVEL);
  puts("safari ok");
}
