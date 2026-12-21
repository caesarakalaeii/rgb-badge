// g++ -std=c++17 -O2 -Isrc -o /tmp/test_snake test/test_snake.cpp && /tmp/test_snake
// The snake's rules on the host: turning, tilt steering, eating, growing, speed, walls, biting itself and the best score.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "badge_app.h"
#include "app_snake.h"

static SnakeApp a;
static BadgeGrb grb;
static uint16_t best;
static float light = 1;
static float roll = 0, pitch = 0;  // degrees: right side down; top tipped away

static void frame(uint8_t held = 0, uint8_t pressed = 0) {
  float r = roll * 3.14159265f / 180, p = pitch * 3.14159265f / 180;
  BadgeFrame f = {1 / 60.0f, {sinf(r), cosf(r) * cosf(p), cosf(r) * sinf(p)}, {0, 0, 0}, nullptr, 0, held, pressed, light, &best, 0};
  snake_app_frame(&a, f, grb);
}
static void run(int n) {
  for (int i = 0; i < n; i++) frame();
}
static void press(uint8_t b) { frame(b, b == BADGE_MIDDLE ? 0 : b), frame(0, b == BADGE_MIDDLE ? b : 0); }
static int head() { return a.body[a.head]; }
static int cx(int c) { return c % SNAKE_W; }
static int cy(int c) { return c / SNAKE_W; }
// Runs frames until the snake has taken n more steps (or died).
static void steps(int n) {
  for (int i = 0; i < n && a.mode == SNAKE_PLAY; i++) {
    int h = a.head;
    while (a.head == h && a.mode == SNAKE_PLAY) frame();
  }
}
// The body and the occupied cells agree; the food is on a free cell.
static void check() {
  int count = 0;
  for (int c = 0; c < SNAKE_CELLS; c++) count += a.occupied[c];
  assert(count == a.len);
  for (int i = 0; i < a.len; i++) assert(a.occupied[snake_cell(a, i)]);
  for (int i = 1; i < a.len; i++) assert(abs(cx(snake_cell(a, i)) - cx(snake_cell(a, i - 1))) + abs(cy(snake_cell(a, i)) - cy(snake_cell(a, i - 1))) == 1);
  assert(!a.occupied[a.food] && a.score == a.len);
}
static int peak() {
  int most = 0;
  for (auto &lane : grb)
    for (uint8_t v : lane) most = v > most ? v : most;
  return most;
}

int main() {
  // Faster as it grows, up to a limit.
  for (int n = SNAKE_START + 1; n < SNAKE_CELLS; n++) assert(snake_rate(n) >= snake_rate(n - 1) && snake_rate(n) <= SNAKE_FAST);
  assert(snake_rate(SNAKE_START) == SNAKE_SLOW && snake_rate(60) > 1.5f * SNAKE_SLOW);

  // The start screen: the middle button switches tilt steering; top or bottom starts.
  a = {}, snake_app_start(&a, 1);
  run(10);
  assert(a.mode == SNAKE_TITLE && !a.tilt && peak() > 0);
  press(BADGE_MIDDLE);
  assert(a.tilt);
  press(BADGE_MIDDLE);
  assert(!a.tilt);
  press(BADGE_TOP);
  assert(a.mode == SNAKE_PLAY && a.len == SNAKE_START && a.heading == 0);
  check();
  // It goes up a cell a step, a step every 1/rate seconds.
  int was = head();
  run((int)(60 / SNAKE_SLOW) + 1);
  assert(head() == was - SNAKE_W);
  // Top turns it left, bottom right, at the next step; two quick presses turn it round.
  press(BADGE_TOP);
  steps(1);
  assert(a.heading == 3 && cx(head()) == cx(was) - 1);
  press(BADGE_BOTTOM), press(BADGE_BOTTOM);
  steps(1);
  assert(a.heading == 0);
  steps(1);
  assert(a.heading == 1);
  check();

  // Eating: the food just ahead is eaten, it grows by one, new food appears on a free cell.
  a.food = (uint16_t)(head() + 1);
  steps(1);
  assert(a.len == SNAKE_START + 1 && a.score == SNAKE_START + 1);
  check();
  // The tail stays put for the step it grows: the cell behind it stays occupied.
  steps(1);
  check();
  // A snake of four can chase its own tail round a square: the tail leaves as the head comes.
  a.food = 0;
  for (int i = 0; i < 12; i++) press(BADGE_BOTTOM), steps(1), check();
  assert(a.mode == SNAKE_PLAY && a.len == SNAKE_START + 1);
  // One longer, it bites itself.
  a.food = (uint16_t)snake_cell(a, 0) + (a.heading == 1 ? 1 : a.heading == 3 ? -1 : a.heading == 0 ? -SNAKE_W : SNAKE_W);
  steps(1);
  assert(a.len == SNAKE_START + 2);
  press(BADGE_BOTTOM), steps(1), press(BADGE_BOTTOM), steps(1), press(BADGE_BOTTOM), steps(1);
  assert(a.mode == SNAKE_OVER && best == SNAKE_START + 2 && a.record);

  // Presses right after don't count; then top starts again, the best kept.
  press(BADGE_TOP);
  assert(a.mode == SNAKE_OVER);
  run(90);
  press(BADGE_TOP);
  assert(a.mode == SNAKE_PLAY && a.len == SNAKE_START && !a.record);
  // Straight on it hits the wall: the round ends, a worse score leaves the best alone.
  steps(SNAKE_H + 1);
  assert(a.mode == SNAKE_OVER && best == SNAKE_START + 2 && !a.record);

  // Tilt steering: lean right, it heads right; tip the top away, up; never straight back on itself.
  run(90);
  press(BADGE_MIDDLE);
  assert(a.tilt);
  pitch = 20, run(30);  // how it is held at the start counts as level
  press(BADGE_BOTTOM);
  assert(a.mode == SNAKE_PLAY && a.heading == 0);
  steps(2);
  assert(a.heading == 0);
  roll = 25, steps(1);
  assert(a.heading == 1);
  roll = 0, pitch = 40, steps(1);
  assert(a.heading == 0);
  roll = -25, pitch = 20, steps(1);
  assert(a.heading == 3);
  roll = 0, pitch = 0, steps(1);
  assert(a.heading == 2);
  roll = 25, steps(1);
  assert(a.heading == 1);
  roll = -25, steps(1);
  assert(a.heading == 1);
  // A button turn still works with tilt on, and goes first.
  roll = 0, pitch = 20, run(10);
  press(BADGE_TOP), steps(1);
  assert(a.heading == 0);
  roll = 0, pitch = 20;

  // Played at random for long: the body, the cells and the food always agree; food never lands on the snake.
  uint32_t r = 9;
  for (int game = 0; game < 30; game++) {
    run(60);
    press(BADGE_TOP);
    assert(a.mode == SNAKE_PLAY);
    while (a.mode == SNAKE_PLAY) {
      if (badge_random(r) < 0.4f) a.food = (uint16_t)snake_cell(a, 0) + (a.heading == 1 ? 1 : a.heading == 3 ? -1 : a.heading == 0 ? -SNAKE_W : SNAKE_W);
      if (a.food >= SNAKE_CELLS || a.occupied[a.food]) snake_food(a);
      if (badge_random(r) < 0.3f) press(badge_random(r) < 0.5f ? BADGE_TOP : BADGE_BOTTOM);
      steps(1);
      if (a.mode == SNAKE_PLAY) check();
    }
    assert(best >= a.score);
  }

  // Never above LED_MAX_LEVEL at the brightest LIGHT, still there at the dimmest.
  light = 2;
  for (int i = 0; i < 3000; i++) {
    frame(i % 40 == 0 ? BADGE_TOP : 0, i % 40 == 0 ? BADGE_TOP : 0);
    assert(peak() <= LED_MAX_LEVEL);
  }
  light = 0.25f;
  frame();
  assert(peak() > 0);
  puts("app_snake.h ok");
}
