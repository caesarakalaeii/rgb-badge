// g++ -std=c++17 -O2 -Isrc -o /tmp/test_echo test/test_echo.cpp && /tmp/test_echo
// The memory game's rules on the host: the shown sequence, the five inputs (tilts with hysteresis), rounds, mistakes, the best.
#include <assert.h>
#include <stdio.h>
#include "badge_app.h"
#include "app_echo.h"

static EchoApp a;
static BadgeGrb grb;
static uint16_t best;
static float light = 1;
static float roll = 0;  // degrees the badge is turned in its plane, + its right side down

static void step(uint8_t held = 0, uint8_t pressed = 0) {
  float r = roll * 3.14159265f / 180;
  BadgeFrame f = {1 / 60.0f, {sinf(r), cosf(r), 0}, {0, 0, 0}, nullptr, 0, held, pressed, light, &best, 0};
  echo_app_frame(&a, f, grb);
}
static void run(int n) {
  for (int i = 0; i < n; i++) step();
}
static void tilt(float degrees) {
  roll = degrees;
  run(15);
}
// One input as a player gives it: a button pressed and let go, or a tilt and back.
static void give(int pad) {
  if (pad == ECHO_LEFT || pad == ECHO_RIGHT) {
    tilt(pad == ECHO_LEFT ? -35 : 35), tilt(0);
    return;
  }
  uint8_t b = pad == ECHO_TOP ? BADGE_TOP : pad == ECHO_MID ? BADGE_MIDDLE : BADGE_BOTTOM;
  step(b, b == BADGE_MIDDLE ? 0 : b), step(0, b == BADGE_MIDDLE ? b : 0), run(4);
}
static void until(uint8_t phase) {
  for (int i = 0; i < 60 * 30 && a.phase != phase; i++) step();
  assert(a.phase == phase);
}
// Straight to the player's turn with a sequence of our choosing.
static void expect(const char *pads) {
  a.phase = ECHO_INPUT, a.t = 0, a.pos = 0, a.len = (uint8_t)strlen(pads);
  for (int i = 0; pads[i]; i++) a.seq[i] = (uint8_t)(pads[i] - '0');
}
static int peak() {
  int most = 0;
  for (auto &lane : grb)
    for (uint8_t v : lane) most = v > most ? v : most;
  return most;
}

int main() {
  // Steps show for less time as the sequence grows, never too short to see.
  for (int n = 2; n < ECHO_MAX; n++) assert(echo_on(n) <= echo_on(n - 1) && echo_on(n) >= 0.2f && echo_gap(n) >= 0.1f);
  assert(echo_on(1) > 0.5f && echo_on(20) < 0.3f);

  // The start screen; any button starts with one step to remember.
  a = {}, echo_app_start(&a, 3);
  run(30);
  assert(a.phase == ECHO_TITLE && peak() > 0);
  step(BADGE_TOP, BADGE_TOP), step();
  assert(a.phase == ECHO_SHOW && a.len == 1 && a.score == 0);
  // Every step of a sequence shows, in order, apart from the next; presses meanwhile don't count.
  a.len = 6;
  for (int i = 0; i < 6; i++) a.seq[i] = (uint8_t)(i * 3 % ECHO_PADS);
  a.seq[3] = a.seq[2];  // the same pad twice: still two flashes
  char seen[16] = {};
  int n = 0, last = -1;
  while (a.phase == ECHO_SHOW) {
    int now = echo_showing(a);
    if (now != last && now >= 0) seen[n++] = (char)('0' + now);
    last = now;
    step(n == 2 ? BADGE_BOTTOM : 0, n == 2 ? BADGE_BOTTOM : 0);
  }
  assert(n == 6 && a.phase == ECHO_INPUT && a.pos == 0);
  for (int i = 0; i < 6; i++) assert(seen[i] == '0' + a.seq[i]);

  // Repeating it right: a round won, one step more, shown again.
  a.len = 1;
  for (int round = 1; round <= 5; round++) {
    until(ECHO_INPUT);
    assert(a.len == round && a.score == round - 1);
    for (int i = 0; i < a.len; i++) give(a.seq[i]);
    assert(a.phase == ECHO_GOOD || a.phase == ECHO_SHOW);
  }
  until(ECHO_INPUT);
  assert(a.len == 6 && a.score == 5);
  // All five inputs come up in a long sequence.
  int used = 0;
  a.len = 0;
  for (int i = 0; i < 40; i++) echo_extend(a), used |= 1 << a.seq[i];
  assert(a.len == 40);
  assert(used == 31);

  // Tilts: past about 25 degrees counts once; it must come back under about 12 before it counts again.
  expect("3341");
  tilt(-20);
  assert(a.pos == 0);
  tilt(-30);
  assert(a.pos == 1);
  tilt(-40), tilt(-20), tilt(-35);
  assert(a.pos == 1);
  tilt(-5), tilt(-30);
  assert(a.pos == 2);
  tilt(0), tilt(30);
  assert(a.pos == 3);
  // The middle button counts the moment it goes down, once: its release is no second press.
  tilt(0);
  step(BADGE_MIDDLE);
  assert(a.phase == ECHO_GOOD);
  expect("11");
  step(BADGE_MIDDLE), step(BADGE_MIDDLE), step(0, BADGE_MIDDLE);
  assert(a.pos == 0);
  step(BADGE_MIDDLE), step(0, BADGE_MIDDLE);
  assert(a.pos == 1);
  step(BADGE_MIDDLE);
  assert(a.phase == ECHO_GOOD);

  // A mistake: the wrong signal, then game over with the best kept.
  until(ECHO_INPUT);
  uint8_t score = a.score;
  give((a.seq[0] + 1) % ECHO_PADS);
  assert(a.phase == ECHO_WRONG && best == score && a.record);
  // Presses during the mistake and right after it don't count; then any button starts again.
  until(ECHO_OVER);
  give(ECHO_TOP);
  assert(a.phase == ECHO_OVER);
  run(60);
  give(ECHO_BOTTOM);
  assert(a.phase == ECHO_SHOW && a.len == 1 && a.score == 0);
  // Too slow is a mistake too; a worse round leaves the best alone.
  until(ECHO_INPUT);
  run((int)(ECHO_LATE * 60) - 10);
  assert(a.phase == ECHO_INPUT);
  run(20);
  assert(a.phase == ECHO_WRONG && best == score && !a.record);
  until(ECHO_OVER);

  // Never above LED_MAX_LEVEL at the brightest LIGHT, still there at the dimmest.
  light = 2;
  uint32_t r = 5;
  for (int i = 0; i < 6000; i++) {
    if (a.phase == ECHO_INPUT && i % 20 == 0) give(a.seq[a.pos]);
    if (a.phase == ECHO_OVER && badge_random(r) < 0.01f) give(ECHO_MID);
    roll = a.phase == ECHO_WRONG ? 30 : 0;
    step();
    assert(peak() <= LED_MAX_LEVEL);
  }
  light = 0.25f;
  step();
  assert(peak() > 0);
  puts("app_echo.h ok");
}
