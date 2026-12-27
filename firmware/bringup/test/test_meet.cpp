// g++ -std=c++17 -O2 -Wall -Wextra -Isrc -o /tmp/test_meet test/test_meet.cpp && /tmp/test_meet
// Host check of src/core/meet.h, the name's font, and what the name badge and the kaomoji make of a meeting.
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include "apps/app_kaomoji.h"
#include "apps/app_saver.h"
#include "core/badge.h"
#include "card.h"

void *badge_alloc(size_t bytes, bool) { return malloc(bytes); }
void badge_free(void *p) { free(p); }

static const float STILL[3] = {0, 1, 0}, KNOCK[3] = {1.5f, 1, 0};
static Meet m;
static MeetBeacon caesar = {0xCAE5A5, 7, "CAESAR"};

static void pass(float seconds, int dbm) {  // a beacon every fifth frame; 0: none
  for (int i = 0; i < (int)(seconds * 60); i++) {
    if (dbm && i % 5 == 0) meet_hear(m, caesar, dbm);
    meet_tick(m, STILL, 1 / 60.0f);
  }
}

static void test_name() {
  char name[BADGE_NAME_MAX + 1] = "OLD";
  assert(badge_clean_name(name, "bimsy", 5) && !strcmp(name, "BIMSY"));
  assert(badge_clean_name(name, "  a\x01\xff b  ", 8) && !strcmp(name, "A B"));
  const std::string LONG(100, 'x');
  assert(badge_clean_name(name, LONG.c_str(), LONG.size()) && strlen(name) == BADGE_NAME_MAX);
  assert(badge_clean_name(name, "abcdefghijklmn", 14) && !strcmp(name, "ABCDEFGHIJKLMN"));
  assert(!badge_clean_name(name, "\n\x80  ", 4) && !strcmp(name, "ABCDEFGHIJKLMN"));
  for (const NameGlyph &g : NAME_GLYPHS) {
    assert(badge_glyph(g.c));
    for (const char *row : g.rows) assert(strlen(row) == NAME_GLYPH_W);
  }
  auto lit = [](const char *text, float time) {
    int n = 0;
    for (int y = 0; y < SAVER_TOP; y++)
      for (int x = 0; x < LED_W; x++) n += saver_name_at(text, time, x, y);
    return n;
  };
  assert(lit("CAESAR", 0) == lit("CAESAR", 5) && lit("CAESAR", 0) > 100);
  bool moved = false;
  for (int y = 0; y < SAVER_TOP; y++)
    for (int x = 0; x < LED_W; x++) moved |= saver_name_at("ABCDEFGHIJ", 0, x, y) != saver_name_at("ABCDEFGHIJ", 1, x, y);
  assert(moved);
  // The small text: still where it fits; else it runs through, and is never gone for longer than the gap.
  static BadgeGrb was, grb;
  const uint8_t WHITE[3] = {9, 9, 9};
  auto small = [&](const char *text, float time) {
    memcpy(was, grb, sizeof grb), memset(grb, 0, sizeof grb);
    badge_centre(grb, 20, text, WHITE, 1, time);
    int n = 0;
    for (int x = 0; x < LED_W; x++)
      for (int y = 0; y < LED_H; y++) n += led_pixel(grb, x, y)[0] > 0;
    return n;
  };
  small("TENLETTERS", 0), small("TENLETTERS", 3);
  assert(!memcmp(was, grb, sizeof grb));
  small("ELEVENCHARS", 0), small("ELEVENCHARS", 1);
  assert(memcmp(was, grb, sizeof grb));
  for (float time = 0; time < 40; time += 0.05f) assert(small(name, time) > 20);
}

static void test_beacon() {
  uint8_t raw[MEET_BYTES];
  MeetBeacon b;
  size_t n = meet_pack(caesar, raw);
  assert(n == MEET_HEAD + 6 && n + 2 + 3 <= 31);
  assert(meet_parse(raw, n, b) && b.id == caesar.id && b.bumps == 7 && !strcmp(b.name, "CAESAR"));
  // A name longer than a beacon holds is cut, and what goes out still fits into 31 bytes.
  MeetBeacon most = {5, 0, ""};
  assert(badge_clean_name(most.name, "a name of twenty-six chars", 26));
  n = meet_pack(most, raw);
  assert(n == MEET_BYTES && n + 2 + 3 <= 31 && meet_parse(raw, n, b) && !strcmp(b.name, "A NAME OF TWENTY"));
  n = meet_pack(caesar, raw);
  for (size_t cut = 0; cut <= MEET_HEAD; cut++) assert(!meet_parse(raw, cut, b));
  uint8_t longer[MEET_BYTES + 1] = {};
  memcpy(longer, raw, n);
  assert(!meet_parse(longer, sizeof longer, b));
  raw[2] = 'X';
  assert(!meet_parse(raw, n, b));
}

static void test_meeting() {
  meet_begin(m);
  pass(3, -90);
  assert(m.event == MEET_NONE && m.nearest == MEET_FAR);
  pass(2.5f, -65);
  assert(m.event == MEET_ARRIVED && !strcmp(m.event_name, "CAESAR") && m.nearest == MEET_NEAR);
  pass(5, -65);
  assert(m.event == MEET_NONE);
  pass(3, -76);
  assert(m.nearest == MEET_NEAR);  // the slack
  pass(3, -45);
  assert(m.nearest == MEET_CLOSE && m.close_t > 1);

  // A knock on one badge alone is nothing; on both it is a high five, once, whoever is first.
  meet_tick(m, KNOCK, 1 / 60.0f);
  pass(3, -45);
  assert(m.event == MEET_NONE && m.bumps == 1);
  caesar.bumps++;
  pass(0.5f, -45);
  assert(m.event == MEET_NONE);
  meet_tick(m, KNOCK, 1 / 60.0f);
  assert(m.event == MEET_HIGH_FIVE);
  pass(5, -45);
  assert(m.event == MEET_NONE);
  meet_tick(m, KNOCK, 1 / 60.0f);
  pass(0.5f, -45);
  caesar.bumps++;
  pass(0.2f, -45);
  assert(m.event == MEET_HIGH_FIVE);

  // Gone: silent, then told once. Back soon: no second greeting. Back much later: greeted.
  pass(10, 0);
  assert(m.event == MEET_NONE && m.nearest == MEET_CLOSE);
  pass(6, 0);
  assert(m.event == MEET_LEFT && m.nearest == MEET_FAR);
  pass(10, 0);
  pass(2, -50);
  assert(m.event == MEET_NONE && m.nearest == MEET_CLOSE);
  pass(MEET_FORGET_S + 5, 0);
  pass(2, -50);
  assert(m.event == MEET_ARRIVED);

  // Far away knocks do not count, and a hall full of badges does not push out the one that is here.
  for (uint32_t id = 1; id < 200; id++) meet_hear(m, {id, 0, "CROWD"}, -95);
  assert(meet_slot(m, caesar.id).beacon.id == caesar.id);
  pass(1, -50);
  assert(m.nearest == MEET_CLOSE);
}

static void test_apps() {
  static BadgeGrb grb;
  Meet seen = {};
  auto draw = [&](const BadgeApp &app, void *state, int frames) {
    for (int i = 0; i < frames; i++) {
      BadgeFrame f = {1 / 60.0f, {0, 1, 0}, {0, 0, 0}, nullptr, 0, 0, 0, 1, nullptr, 0};
      f.meet = &seen;
      seen.event_t += f.dt;
      app.frame(state, f, grb);
    }
  };
  auto tell = [&](MeetEvent e) { seen.event = e, seen.event_t = 0, strcpy(seen.event_name, "CAESAR"); };
  KaoApp *kao = (KaoApp *)calloc(1, sizeof(KaoApp));
  APP_KAOMOJI.start(kao, 1);
  draw(APP_KAOMOJI, kao, 60);
  tell(MEET_ARRIVED), draw(APP_KAOMOJI, kao, 30);
  assert(kao->shown == KF_SHOCK);
  draw(APP_KAOMOJI, kao, 90);
  assert(kao->shown == KF_HAPPY);
  tell(MEET_NONE), seen.nearest = MEET_NEAR, draw(APP_KAOMOJI, kao, 30);
  assert(kao->shown == KF_CUTE);
  seen.nearest = MEET_CLOSE, draw(APP_KAOMOJI, kao, 30);
  assert(kao->shown == KF_SMILE);
  seen.close_t = KAO_COSY_S + 1, draw(APP_KAOMOJI, kao, 30);
  assert(kao->shown == KF_LOVE);
  tell(MEET_HIGH_FIVE), draw(APP_KAOMOJI, kao, 30);
  assert(kao->shown == KF_HAPPY);
  tell(MEET_LEFT), seen.nearest = MEET_FAR, draw(APP_KAOMOJI, kao, 30);
  assert(kao->shown == KF_SAD);
  free(kao);

  SaverApp *saver = (SaverApp *)calloc(1, sizeof(SaverApp));
  APP_SAVER.start(saver, 1);
  auto edge = [&] { return led_pixel(grb, 0, SAVER_BOX_Y)[0] > 0 && led_pixel(grb, LED_W - 1, SAVER_BOX_Y)[0] > 0; };
  tell(MEET_ARRIVED), draw(APP_SAVER, saver, 5);
  assert(edge());
  tell(MEET_NONE), draw(APP_SAVER, saver, 120);
  assert(!edge());
  free(saver);
}

static void test_setting() {
  static Badge b;
  static BadgeGrb grb;
  b.set = BADGE_DEFAULTS;
  assert(badge_begin(b, 1) && !b.set.meet && !strcmp(b.set.name, "UWU"));
  meet_hear(b.meet, caesar, -40);
  BadgeInput in = {1 / 60.0f, {0, 1, 0}, {0, 0, 0}, nullptr, 0, 0, 1};
  for (int i = 0; i < 120; i++) badge_frame(b, in, grb);
  assert(b.meet.event == MEET_NONE);
  b.set.name[0] = 0;
  badge_end(b);
  assert(badge_begin(b, 1) && !strcmp(b.set.name, "UWU"));
  badge_end(b);
}

int main() {
  test_name(), test_beacon(), test_meeting(), test_apps(), test_setting();
  puts("meet.h ok");
}
