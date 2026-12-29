// g++ -std=c++17 -O2 -Isrc -o /tmp/test_link test/test_link.cpp && /tmp/test_link
// Host check of src/core/link.h and the apps on it (RADAR, SYNC, DUEL, TAG, AQUARIUM): two whole badges with a
// radio between them that loses three packets in ten, and strangers who send whatever they like.
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include "core/badge.h"
#include "card.h"

void *badge_alloc(size_t n, bool) { return malloc(n); }
void badge_free(void *p) { free(p); }

struct Side {
  Badge b;
  Link l;
  BadgeGrb grb;
  uint8_t buttons;
  float acc[3];
  uint32_t boot, sent;
  bool on;
};
static Side A, B;  // A has the lower id
static uint32_t now;
static int dbm = -50, loss = 30;
static void (*tap)(const Side &from, const LinkPacket &);  // sees every packet sent

static void boot(Side &s, uint32_t id, uint32_t ms, const char *app) {
  badge_end(s.b);
  s = {};
  s.b.set = BADGE_DEFAULTS, s.b.set.app = (uint8_t)badge_app_index(app);
  s.boot = ms, s.on = true, s.acc[1] = 1;
  link_begin(s.l, id);
  assert(badge_begin(s.b, id * 77 + 5));
}
static void both(const char *app) {
  boot(A, 0xbb49cc8c, 1000, app), boot(B, 0xbb49cd10, 90000, app);  // the ids of the two real ones
  now = 0, dbm = -50, loss = 30, tap = nullptr;
}
static void frame(Side &s, Side &to) {
  if (!s.on) return;
  s.l.now = now + s.boot;
  BadgeInput in = {1 / 60.0f, {s.acc[0], s.acc[1], s.acc[2]}, {0, 0, 0}, nullptr, 0, s.buttons, (uint32_t)rand(), nullptr};
  in.link = &s.l;
  badge_frame(s.b, in, s.grb);
  if (now - s.sent < LINK_SEND_MS) return;
  s.sent = now;
  if (tap) tap(s, s.l.out);
  if (to.on && rand() % 100 >= loss) link_receive(to.l, (const uint8_t *)&s.l.out, sizeof s.l.out, dbm + rand() % 5 - 2, now + to.boot);
}
static void run(float seconds) {
  for (int i = 0; i < seconds * 60; i++) now += i % 3 ? 17 : 16, frame(A, B), frame(B, A);
}
static void press(Side &s, uint8_t button) {
  s.buttons = button, run(0.06f);
  s.buttons = 0, run(0.06f);
}
static void bump() {
  A.acc[0] = B.acc[0] = 1.5f, run(0.05f);
  A.acc[0] = B.acc[0] = 0, run(0.05f);
}
template <class T> static T &app(Side &s) { return *(T *)s.b.state; }

static int leaks, reveals;
static void duel_tap(const Side &from, const LinkPacket &p) {  // a choice goes out only after the other's hash came in
  DuelData d;
  memcpy(&d, p.data, sizeof d);
  if (!d.choice) return;
  reveals++;
  leaks += !app<DuelApp>(const_cast<Side &>(from)).have_hash;
}
static const uint8_t HAND[4] = {0, BADGE_TOP, BADGE_MIDDLE, BADGE_BOTTOM};
static void duel_round_of(int a, int b) {
  int round = app<DuelApp>(A).round;
  assert(app<DuelApp>(A).me.phase == DU_PICK && app<DuelApp>(B).me.phase == DU_PICK && app<DuelApp>(B).round == round);
  run(0.5f), press(A, HAND[a]), run(0.4f), press(B, HAND[b]);
  for (int i = 0; i < 40 && (app<DuelApp>(A).me.phase == DU_PICK || app<DuelApp>(B).me.phase == DU_PICK); i++) run(0.1f);
  assert(app<DuelApp>(A).theirs == b && app<DuelApp>(B).theirs == a && !app<DuelApp>(A).cheat && !app<DuelApp>(B).cheat);
  for (int i = 0; i < 60 && (app<DuelApp>(A).me.phase == DU_SHOWN || app<DuelApp>(B).me.phase == DU_SHOWN); i++) run(0.1f);
}

int main() {
  // The packet: only whole ones of this version from somebody else.
  assert(strcmp(link_nick(0xbb49cc8c), link_nick(0xbb49cd10)));
  both("RADAR");
  LinkPacket p = B.l.out;
  auto take = [&](const LinkPacket &q, int n) { return link_receive(A.l, (const uint8_t *)&q, n, -50, 1000); };
  assert(!take(p, sizeof p - 1) && take(p, sizeof p));
  p.magic[0] = 'X', assert(!take(p, sizeof p)), p.magic[0] = 'B';
  p.version++, assert(!take(p, sizeof p)), p.version--;
  p.id = A.l.id, assert(!take(p, sizeof p));

  // They find each other, share a clock although one has run for longer, and agree how near they are.
  both("RADAR");
  run(5);
  assert(link_same(A.l) && link_same(B.l));
  assert(abs((int)(link_clock(A.l) - link_clock(B.l))) < 30);
  assert(A.l.zone == LZ_CLOSE && B.l.zone == LZ_CLOSE);
  dbm = -80, run(6);
  assert(A.l.zone == LZ_FAR && B.l.zone == LZ_FAR);
  dbm = -30, run(6);
  assert(A.l.zone == LZ_TOUCH && B.l.zone == LZ_TOUCH);
  // A stranger further away does not take over; one that is much nearer does, unless the app holds on.
  p = B.l.out, p.id = 77;
  assert(!link_receive(A.l, (uint8_t *)&p, sizeof p, -40, A.l.now));
  A.l.hold = true, assert(!link_receive(A.l, (uint8_t *)&p, sizeof p, -10, A.l.now));
  A.l.hold = false, assert(link_receive(A.l, (uint8_t *)&p, sizeof p, -10, A.l.now) && A.l.in.id == 77);
  B.on = false, run(4);
  assert(!link_here(A.l));

  // Names of any length get across whole; one that is the same as one's own is shown by the animal.
  both("RADAR");
  assert(badge_clean_name(A.b.set.name, "Caesar, first of his name and of two badges", 43));
  run(2);
  assert(!strcmp(link_name(B.l), A.b.set.name) && strlen(link_name(B.l)) > 40);
  strcpy(B.b.set.name, A.b.set.name), run(2);
  assert(!strcmp(link_name(B.l), link_nick(A.l.id)));

  // SYNC: a change on either badge spreads to the other, and the last one stays.
  both("SYNC");
  run(2);
  press(A, BADGE_TOP), run(1.5f);
  assert(app<SyncApp>(A).me.pattern == 1 && app<SyncApp>(B).me.pattern == 1);
  press(B, BADGE_MIDDLE), run(1.5f), press(B, BADGE_BOTTOM), run(1.5f);
  assert(!memcmp(&app<SyncApp>(A).me, &app<SyncApp>(B).me, sizeof(SyncData)) && app<SyncApp>(A).me.theme == 1 && app<SyncApp>(A).me.swap == 1);
  A.buttons = B.buttons = BADGE_TOP, run(0.05f), A.buttons = 0, B.buttons = BADGE_BOTTOM, run(0.05f), B.buttons = 0, run(2);  // both at once
  assert(!memcmp(&app<SyncApp>(A).me, &app<SyncApp>(B).me, sizeof(SyncData)));

  // SHA-256 of "abc", from FIPS 180.
  uint8_t h[32];
  duel_sha256((const uint8_t *)"abc", 3, h);
  assert(h[0] == 0xba && h[1] == 0x78 && h[2] == 0x16 && h[3] == 0xbf && h[30] == 0x15 && h[31] == 0xad);
  assert(duel_beats(DU_ROCK, DU_SCISSORS) == 1 && duel_beats(DU_PAPER, DU_ROCK) == 1 && duel_beats(DU_SCISSORS, DU_PAPER) == 1);
  assert(duel_beats(DU_SCISSORS, DU_ROCK) == -1 && duel_beats(DU_ROCK, DU_ROCK) == 0);

  // DUEL: a knock starts it on both; a draw, a loss each, and A wins 2 to 1. Many times, as packets are lost at random.
  for (int game = 0; game < 40; game++) {
    both("DUEL");
    tap = duel_tap;
    run(2);
    if (game % 2) bump();
    else press(A, BADGE_MIDDLE), run(0.8f), press(B, BADGE_MIDDLE);  // or the two middle buttons
    for (int i = 0; i < 30 && (app<DuelApp>(A).me.phase != DU_PICK || app<DuelApp>(B).me.phase != DU_PICK); i++) run(0.1f);
    duel_round_of(DU_ROCK, DU_ROCK), duel_round_of(DU_ROCK, DU_SCISSORS), duel_round_of(DU_PAPER, DU_SCISSORS), duel_round_of(DU_SCISSORS, DU_PAPER);
    assert(app<DuelApp>(A).me.phase == DU_OVER && app<DuelApp>(B).me.phase == DU_OVER);
    assert(app<DuelApp>(A).wins == 2 && app<DuelApp>(A).losses == 1 && app<DuelApp>(B).wins == 1 && app<DuelApp>(B).losses == 2);
    assert(A.b.set.best[A.b.set.app] == 1 && B.b.set.best[B.b.set.app] == 0);
    run(DUEL_OVER_S + 2);
    assert(app<DuelApp>(A).me.phase == DU_FIND && app<DuelApp>(B).me.phase == DU_FIND);
  }
  assert(leaks == 0 && reveals > 0);
  // Nobody presses anything: the badges pick for themselves, and the game still ends the same for both.
  both("DUEL"), run(2), bump();
  for (int i = 0; i < 1200 && app<DuelApp>(A).me.phase != DU_OVER; i++) run(0.1f);
  run(1);
  assert(app<DuelApp>(B).me.phase == DU_OVER && app<DuelApp>(A).wins == app<DuelApp>(B).losses && app<DuelApp>(A).losses == app<DuelApp>(B).wins);
  // The other badge goes away in the middle: back to looking for one.
  both("DUEL"), run(2), bump(), run(2);
  assert(app<DuelApp>(A).me.phase == DU_PICK);
  B.on = false, run(9);
  assert(app<DuelApp>(A).me.phase == DU_FIND && !A.l.hold);
  // One that changes its choice after it has seen A's is caught.
  both("DUEL"), loss = 0, run(2), bump(), run(1);
  tap = [](const Side &from, const LinkPacket &out) {
    if (&from == &B && out.data[2]) const_cast<LinkPacket &>(out).data[2] = DU_PAPER;  // DuelData::choice
  };
  press(A, BADGE_TOP), press(B, BADGE_TOP), run(0.6f);
  assert(app<DuelApp>(A).me.phase == DU_SHOWN && app<DuelApp>(A).cheat && app<DuelApp>(A).wins == 1);

  // TAG: a touch turns it round, once per touch; both badges agree on how it stands and who has won.
  both("TAG"), run(2), bump(), run(1);
  TagApp &a = app<TagApp>(A), &b = app<TagApp>(B);
  assert(a.me.phase == TG_RUN && b.me.phase == TG_RUN);
  int it = a.me.it;
  run(TAG_SAFE_S + 1);
  assert(a.me.it == it && b.me.it == it);
  dbm = -25, run(2.5f);
  assert(a.me.it != it && b.me.it != it);
  run(TAG_SAFE_S + 3);  // still touching: that is no new tag
  assert(a.me.it != it);
  dbm = -60, run(3), dbm = -25, run(2.5f);
  assert(a.me.it == it && b.me.it == it);
  dbm = -60, run(TAG_S - 17);
  assert(a.me.phase == TG_OVER && b.me.phase == TG_OVER);
  assert(A.b.set.best[A.b.set.app] + B.b.set.best[B.b.set.app] == 1);
  run(TAG_OVER_S + 2);
  assert(a.me.phase == TG_READY && b.me.phase == TG_READY);
  bump(), run(1), B.on = false, run(5);
  assert(a.me.phase == TG_READY);

  // AQUARIUM: near each other, the grown fish of both swim off, the other's come and lay eggs on both badges, everybody
  // goes home, and the eggs hatch. Many times, as packets are lost at random.
  auto of = [](Side &s, uint8_t state) {
    int n = 0;
    for (const AquaFish &f : app<AquaApp>(s).fish) n += f.state == state;
    return n;
  };
  auto gone = [](Side &s) {  // all of its grown fish are beyond the glass
    const AquaApp &q = app<AquaApp>(s);
    for (const AquaFish &f : q.fish)
      if (aqua_grown(f) && fabsf(f.s) < q.hs + 5) return false;
    return true;
  };
  for (int visit = 0; visit < 20; visit++) {
    both("AQUARIUM");
    dbm = -65, run(5);  // in the same room is not near
    assert(app<AquaApp>(A).visit == 0 && app<AquaApp>(B).visit == 0);
    dbm = -45, run(1);
    for (int i = 0; i < 100 && (app<AquaApp>(A).visit == 0 || app<AquaApp>(B).visit == 0); i++) run(0.1f);
    AquaApp &qa = app<AquaApp>(A), &qb = app<AquaApp>(B);
    assert(qa.visit > 0 && qb.visit > 0 && fabsf(qa.visit - qb.visit) < 2 && qa.side == -qb.side);
    bool away_a = false, away_b = false;
    for (int i = 0; i < 90; i++) run(0.1f), away_a |= gone(A), away_b |= gone(B);
    assert(away_a && away_b);
    run(12 - qa.visit > 0 ? 12 - qa.visit : 0);
    for (int i = 0; i < AQUA_START; i++) assert(qa.guest[i].look == qb.fish[i].look && fabsf(qa.guest[i].s) < qa.hs);
    if (visit % 2) A.on = false, run(1), A.on = true;  // the radio is not needed any more
    run(AQUA_OVER_S - 10);
    assert(of(A, AQ_EGG) == AQUA_CAP - AQUA_START && of(B, AQ_EGG) == AQUA_CAP - AQUA_START);
    assert(qa.visit == 0 && qb.visit == 0 && of(A, AQ_FISH) == AQUA_START);
    for (const AquaFish &f : qa.fish) assert(f.state != AQ_FISH || !f.away);
    run(AQUA_HATCH_S * 1.5f);
    assert(of(A, AQ_EGG) == 0 && of(A, AQ_FISH) == AQUA_CAP && of(B, AQ_FISH) == AQUA_CAP);
    assert(qa.visit == 0);  // still near, but they rest
  }
  // The other badge goes off in the middle of it: the fish come home all the same.
  both("AQUARIUM"), run(8);
  assert(app<AquaApp>(A).visit > 0);
  B.on = false, run(AQUA_OVER_S + 2);
  assert(app<AquaApp>(A).visit == 0 && of(A, AQ_FISH) == AQUA_START);
  for (const AquaFish &f : app<AquaApp>(A).fish) assert(f.state != AQ_FISH || !f.away);
  // An empty tank gets eggs from the guests, and the other one from its own fish when they are back.
  both("AQUARIUM");
  dbm = -70, run(1), app<AquaApp>(B).fish[0].state = app<AquaApp>(B).fish[1].state = app<AquaApp>(B).fish[2].state = AQ_NONE;
  dbm = -45, run(AQUA_OVER_S + 8);
  assert(of(A, AQ_EGG) == AQUA_CAP - AQUA_START && of(B, AQ_EGG) == AQUA_CAP);

  // Strangers: any bytes behind a right head, at any moment, leave the apps standing (run this with -fsanitize=address,undefined too).
  for (const char *name : {"RADAR", "SYNC", "DUEL", "TAG", "AQUARIUM"}) {
    both(name);
    for (int i = 0; i < 6000; i++) {
      LinkPacket q;
      for (size_t k = 0; k < sizeof q; k++) ((uint8_t *)&q)[k] = (uint8_t)rand();
      memcpy(q.magic, "BDGL", 4), q.version = LINK_VERSION, q.id = rand() % 2 ? B.l.id : 5;
      if (rand() % 4) q.app = A.l.out.app, q.data[0] %= 5;
      link_receive(A.l, (uint8_t *)&q, sizeof q, -(rand() % 100), A.l.now);
      if (rand() % 30 == 0) A.buttons = (uint8_t)(rand() % 8);
      if (rand() % 100 == 0) A.acc[0] = (rand() % 30) * 0.1f;
      run(0.02f);
      if (A.b.menu || strcmp(BADGE_APPS[A.b.set.app].name, name)) both(name);
    }
  }
  puts("link.h, app_radar.h, app_sync.h, app_duel.h, app_tag.h and app_aquarium.h ok");
}
