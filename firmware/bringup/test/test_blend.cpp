// g++ -std=c++17 -O2 -Isrc -o /tmp/test_blend test/test_blend.cpp && /tmp/test_blend
// The colour 2048 on the host: slides and merges, the score, new tiles, the end of a round,
// the best score, the buttons, tilt (a sharp one slides once, a slow one never), the ladder's colours.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "badge_app.h"
#include "app_blend.h"

static BlendApp a;
static BadgeGrb grb;
static uint16_t best;
static float light = 1;
static float acc[3] = {0, 0, 1};  // lying flat

static void step(uint8_t held = 0, uint8_t pressed = 0) {
  BadgeFrame f = {1 / 60.0f, {acc[0], acc[1], acc[2]}, {0, 0, 0}, nullptr, 0, held, pressed, light, &best, 0};
  blend_app_frame(&a, f, grb);
}
static void run(int n, uint8_t held = 0) {
  for (int i = 0; i < n; i++) step(held);
}
static void press(uint8_t button, uint8_t also = 0) { step(button | also, button & ~BADGE_MIDDLE), step(also); }
static int peak() {
  int most = 0;
  for (auto &lane : grb)
    for (uint8_t v : lane) most = v > most ? v : most;
  return most;
}
// The board from 16 ranks, row by row from the top.
static void put(const char *rows) {
  for (int c = 0; c < 16; c++) a.cell[c] = rows[c] == '.' ? 0 : rows[c] - '0';
}
static bool is(const char *rows) {
  for (int c = 0; c < 16; c++)
    if (a.cell[c] != (rows[c] == '.' ? 0 : rows[c] - '0')) return false;
  return true;
}
static int tiles() {
  int n = 0;
  for (uint8_t r : a.cell) n += r != 0;
  return n;
}
// Tilts to (x, y) of gravity across the screen, z making it 1 g, at once or over `frames`.
static void tilt(float x, float y, int frames = 1) {
  float x0 = acc[0], y0 = acc[1];
  for (int i = 1; i <= frames; i++) {
    acc[0] = x0 + (x - x0) * i / frames, acc[1] = y0 + (y - y0) * i / frames;
    acc[2] = sqrtf(fmaxf(0, 1 - acc[0] * acc[0] - acc[1] * acc[1]));
    step();
  }
}

int main() {
  // Slides: tiles go to the edge, two of a rank merge into the next one, each tile merges once a move.
  a = {}, blend_app_start(&a, 1);
  put("1111" "1.12" "2112" "....");
  assert(blend_slide(a, BLEND_LEFT));
  assert(is("22.." "22.." "222." "....") && a.score == 4 + 4 + 4 + 4);
  put("1111" "1.12" "2112" "....");
  assert(blend_slide(a, BLEND_RIGHT) && is("..22" "..22" ".222" "...."));
  put("1..." "1..." "2..." "2...");
  a.score = 0;
  assert(blend_slide(a, BLEND_UP) && is("2..." "3..." "...." "....") && a.score == 4 + 8);
  put("1..." "1..." "2..." "2...");
  assert(blend_slide(a, BLEND_DOWN) && is("...." "...." "2..." "3..."));
  // A merge shows its pop, a moved tile comes from where it was.
  assert(a.pop[12] == BLEND_MERGED && a.pop[8] == BLEND_MERGED);
  // Nothing to move: no slide, the board and its animation left alone.
  put("12.." "3..." "...." "....");
  a.score = 0;
  assert(!blend_slide(a, BLEND_LEFT) && !blend_slide(a, BLEND_UP) && is("12.." "3..." "...." "...."));
  assert(a.score == 0);
  // White is the top of the ladder: two whites make one, and score.
  put("...." "...." "...." "....");
  a.cell[0] = a.cell[1] = BLEND_RANKS;
  assert(blend_slide(a, BLEND_LEFT) && a.cell[0] == BLEND_RANKS && a.cell[1] == 0 && a.score == 4096);

  // A new tile after every move, in an empty cell, the lowest or next rank.
  for (uint32_t seed = 1; seed < 50; seed++) {
    a = {}, blend_app_start(&a, seed);
    blend_new(a);
    assert(a.mode == BLEND_PLAY && tiles() == 2 && a.score == 0);
    for (int c = 0; c < 16; c++) assert(a.cell[c] <= 2);
  }
  // The round ends when nothing can move or merge, and keeps the best.
  a = {}, blend_app_start(&a, 3), best = 0;
  blend_new(a);
  put("3456" "5634" "3456" ".634");
  a.score = 500;
  press(BADGE_TOP);  // up: nothing moves
  assert(a.mode == BLEND_PLAY && is("3456" "5634" "3456" ".634"));
  press(BADGE_TOP, BADGE_MIDDLE);  // left: the bottom row slides, the new tile fills the corner, nothing can move
  assert(tiles() == 16 && a.mode == BLEND_OVER && best == 500 && a.record);
  assert(blend_stuck(a));
  put("1212" "2121" "1212" "2211");
  assert(!blend_stuck(a));
  // Right after the end presses don't count; then any button starts a new round.
  a.mode = BLEND_OVER, a.wait = BLEND_WAIT;
  press(BADGE_TOP);
  assert(a.mode == BLEND_OVER);
  run(70);
  press(BADGE_TOP);
  assert(a.mode == BLEND_PLAY && a.score == 0 && tiles() == 2 && !a.record);

  // Buttons: top up, bottom down; with the middle held, top left and bottom right. A middle press alone moves nothing.
  put("...." ".1.." "...." "....");
  press(BADGE_TOP);
  assert(a.cell[1] == 1 && tiles() == 2);
  put("...." ".1.." "...." "....");
  press(BADGE_BOTTOM);
  assert(a.cell[13] == 1);
  put("...." ".1.." "...." "....");
  press(BADGE_TOP, BADGE_MIDDLE);
  assert(a.cell[4] == 1);
  put("...." ".1.." "...." "....");
  press(BADGE_BOTTOM, BADGE_MIDDLE);
  assert(a.cell[7] == 1);
  put("...." ".1.." "...." "....");
  step(BADGE_MIDDLE), step(0, BADGE_MIDDLE);
  assert(is("...." ".1.." "...." "...."));

  // Tilt: a sharp tip of an edge down slides that way, once; level again, it slides again.
  run(60);
  put("...." ".1.." "...." "....");
  tilt(0.5f, 0, 6), run(10);
  assert(a.cell[7] == 1 && tiles() == 2);
  put("...." ".1.." "...." "....");
  run(60);
  assert(is("...." ".1.." "...." "...."));  // held tipped: no more
  tilt(0, 0, 6), run(30);
  assert(is("...." ".1.." "...." "...."));  // back level: no slide back
  tilt(0, -0.5f, 6), run(10);
  assert(a.cell[1] == 1);
  put("...." ".1.." "...." "....");
  tilt(0, 0, 6), run(30), tilt(-0.5f, 0, 6), run(10);
  assert(a.cell[4] == 1);
  tilt(0, 0, 6), run(30);
  // From any pose: held up at 45 degrees, tipping its bottom down slides down.
  acc[0] = 0, acc[1] = 0.7f, acc[2] = 0.7f;
  run(150);
  put("...." ".1.." "...." "....");
  tilt(0, 0.98f, 8), run(10);
  assert(a.cell[13] == 1);
  // A slow turn slides nothing: the rest pose follows it.
  tilt(0, 0.7f, 8), run(120);
  put("...." ".1.." "...." "....");
  tilt(-0.7f, 0, 600);
  assert(is("...." ".1.." "...." "...."));
  // Right after a button the badge may tip from the push: no tilt.
  run(120);
  put("...." ".1.." "...." "....");
  press(BADGE_TOP);
  assert(a.cell[1] == 1);
  put("...." ".1.." "...." "....");
  tilt(0, 0, 4), run(60);
  assert(is("...." ".1.." "...." "...."));

  // The ladder: every colour stays apart from every other on the LEDs, and none is dark.
  for (int i = 0; i < BLEND_RANKS; i++)
    for (int j = 0; j < i; j++) {
      float d = 0;
      for (int c = 0; c < 3; c++) d += fabsf(BLEND_LADDER[i][c] - BLEND_LADDER[j][c]);
      assert(d >= 6);
    }

  // Never above LED_MAX_LEVEL at the brightest LIGHT, still there at the dimmest; a long random game ends.
  light = 2;
  a = {}, blend_app_start(&a, 9);
  run(5);
  assert(a.mode == BLEND_TITLE && peak() > 0);
  press(BADGE_TOP);
  assert(a.mode == BLEND_PLAY);
  srand(5);
  for (int i = 0; i < 20000 && a.mode == BLEND_PLAY; i++) {
    static const uint8_t keys[4] = {BADGE_TOP, BADGE_BOTTOM, BADGE_TOP | BADGE_MIDDLE, BADGE_BOTTOM | BADGE_MIDDLE};
    uint8_t k = keys[rand() % 4];
    if (i % 2) step(k, k & ~BADGE_MIDDLE);
    else step();
    assert(peak() <= LED_MAX_LEVEL);
  }
  assert(a.mode == BLEND_OVER && a.top >= 4);
  run(30);
  assert(peak() <= LED_MAX_LEVEL);
  light = 0.25f;
  step();
  assert(peak() > 0);
  puts("app_blend.h ok");
}
