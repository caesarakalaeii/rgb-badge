// Duel: rock, paper, scissors between two badges, first to two rounds. Knock
// the badges together, or press both middle buttons, to start. The top,
// middle and bottom buttons are rock, paper and scissors; too slow, and the
// badge picks. Both badges run the same game and neither is in charge: each
// first sends a hash of its choice, and the choice itself only once it has
// the other's hash, so neither can wait and see.
#pragma once
#include "apps/app_kaomoji.h"
#include "apps/app_radar.h"

enum : uint8_t { DU_FIND, DU_PICK, DU_SHOWN, DU_OVER };
enum : uint8_t { DU_ROCK = 1, DU_PAPER, DU_SCISSORS };
// What travels in the packet's data. choice is 0 until the other's hash is here.
struct DuelData {
  uint8_t phase, round, choice, spare;
  uint8_t hash[8], nonce[8];
};
static_assert(sizeof(DuelData) <= LINK_DATA, "too much for a packet");

constexpr int DUEL_WINS = 2;
constexpr float DUEL_PICK_S = 5, DUEL_SHOWN_S = 3, DUEL_OVER_S = 7;
constexpr float DUEL_ALONE_S = 4;  // the other badge is not in the game for this long: it is off

struct DuelApp {
  KaoApp kao;
  uint32_t rng;
  float t, alone, clock;
  uint8_t round, wins, losses, mine, theirs;
  bool have_hash, cheat, middle, left;  // left: the last game ended because the other badge went away
  uint8_t their_hash[8], nonce[8];  // the nonce goes into `me` only with the choice
  DuelData me;
};

// SHA-256 of up to 55 bytes, one block.
inline void duel_sha256(const uint8_t *in, int n, uint8_t out[32]) {
  static const uint32_t K[64] = {
      0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be,
      0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa,
      0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85,
      0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
      0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f,
      0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
  uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19}, w[64], v[8];
  uint8_t b[64] = {};
  memcpy(b, in, n);
  b[n] = 0x80, b[62] = (uint8_t)(n * 8 >> 8), b[63] = (uint8_t)(n * 8);
  auto ror = [](uint32_t x, int k) { return x >> k | x << (32 - k); };
  for (int i = 0; i < 16; i++) w[i] = (uint32_t)b[4 * i] << 24 | b[4 * i + 1] << 16 | b[4 * i + 2] << 8 | b[4 * i + 3];
  for (int i = 16; i < 64; i++)
    w[i] = w[i - 16] + w[i - 7] + (ror(w[i - 15], 7) ^ ror(w[i - 15], 18) ^ w[i - 15] >> 3) + (ror(w[i - 2], 17) ^ ror(w[i - 2], 19) ^ w[i - 2] >> 10);
  memcpy(v, h, sizeof v);
  for (int i = 0; i < 64; i++) {
    uint32_t t1 = v[7] + (ror(v[4], 6) ^ ror(v[4], 11) ^ ror(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + K[i] + w[i];
    uint32_t t2 = (ror(v[0], 2) ^ ror(v[0], 13) ^ ror(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
    memmove(v + 1, v, 7 * sizeof *v);
    v[4] += t1, v[0] = t1 + t2;
  }
  for (int i = 0; i < 32; i++) out[i] = (uint8_t)((h[i / 4] + v[i / 4]) >> (24 - 8 * (i % 4)));
}

// The hash a badge commits to: its id is part of it, so sending the other's back does not work.
inline void duel_hash(uint32_t id, uint8_t round, uint8_t choice, const uint8_t nonce[8], uint8_t out[8]) {
  uint8_t in[14] = {(uint8_t)(id >> 24), (uint8_t)(id >> 16), (uint8_t)(id >> 8), (uint8_t)id, round, choice}, all[32];
  memcpy(in + 6, nonce, 8);
  duel_sha256(in, sizeof in, all);
  memcpy(out, all, 8);
}

// Did `a` beat `b`: 1, 0 for a draw, -1.
inline int duel_beats(int a, int b) { return a == b ? 0 : (a - b + 3) % 3 == 1 ? 1 : -1; }

inline void duel_phase(DuelApp &a, uint8_t phase) { a.me.phase = phase, a.t = 0; }
inline void duel_round(DuelApp &a, uint8_t round) {
  memset(&a.me, 0, sizeof a.me);
  a.me.round = a.round = round, a.mine = a.theirs = 0, a.have_hash = a.cheat = false;
  duel_phase(a, DU_PICK);
}
inline void duel_leave(DuelApp &a, Link &l, bool left) {
  memset(&a.me, 0, sizeof a.me);
  a.left = left, a.alone = 0, l.hold = false;
  duel_phase(a, DU_FIND);
}

// Settles on a choice: the other badge gets its hash, which it cannot undo without the nonce.
inline void duel_pick(DuelApp &a, const Link &l, uint8_t choice) {
  a.mine = choice;
  for (uint8_t &n : a.nonce) n = (uint8_t)(badge_random(a.rng) * 256);
  duel_hash(l.id, a.round, choice, a.nonce, a.me.hash);
}

inline void duel_play(DuelApp &a, BadgeFrame &f) {
  Link &l = *f.link;
  DuelData d = {};  // what the other badge says; its phase is DU_FIND if it is not in this app
  if (link_same(l)) memcpy(&d, l.in.data, sizeof d);
  if (a.me.phase == DU_FIND) {
    // Both notice the knock by themselves; if one missed it, the other's start is enough.
    if (link_agreed(l) || (d.phase == DU_PICK && d.round == 1 && link_asked(l))) a.wins = a.losses = 0, a.alone = 0, l.hold = true, duel_round(a, 1);
    return;
  }
  if (a.me.phase == DU_OVER) {
    if (a.t > DUEL_OVER_S) duel_leave(a, l, false);
    return;
  }
  a.alone = d.phase == DU_FIND ? a.alone + f.dt : 0;
  if (a.alone > DUEL_ALONE_S) return duel_leave(a, l, true);

  if (a.me.phase == DU_PICK) {
    uint8_t down = f.pressed & (BADGE_TOP | BADGE_BOTTOM);
    if (f.held & BADGE_MIDDLE && !a.middle) down |= BADGE_MIDDLE;
    if (!a.mine && a.t > 0.4f && down) duel_pick(a, l, down & BADGE_TOP ? DU_ROCK : down & BADGE_MIDDLE ? DU_PAPER : DU_SCISSORS);
    if (!a.mine && a.t > DUEL_PICK_S) duel_pick(a, l, (uint8_t)(1 + (int)(badge_random(a.rng) * 3) % 3));
    static const uint8_t NONE[8] = {};
    if (d.round != a.round) return;
    if (!a.have_hash && memcmp(d.hash, NONE, 8)) memcpy(a.their_hash, d.hash, 8), a.have_hash = true;  // the first one counts
    if (!a.mine || !a.have_hash) return;
    a.me.choice = a.mine, memcpy(a.me.nonce, a.nonce, 8);
    if (!d.choice) return;
    uint8_t check[8];
    duel_hash(l.in.id, a.round, d.choice, d.nonce, check);
    a.theirs = d.choice, a.cheat = d.choice > DU_SCISSORS || memcmp(check, a.their_hash, 8);
    int won = a.cheat ? 1 : duel_beats(a.mine, a.theirs);
    a.wins += won > 0, a.losses += won < 0;
    duel_phase(a, DU_SHOWN);
  } else if (a.t > DUEL_SHOWN_S && ((d.phase == DU_SHOWN && d.round == a.round) || d.phase == DU_OVER || d.round > a.round)) {
    // Not before the other badge has the result too: it needs this one's choice for that, and that goes with the round.
    if (a.wins < DUEL_WINS && a.losses < DUEL_WINS) return duel_round(a, (uint8_t)(a.round + 1));
    *f.best += a.wins == DUEL_WINS && *f.best < 65535;
    duel_phase(a, DU_OVER);
  }
}

// The hands, 13 by 11.
constexpr const char *DUEL_ART[3][11] = {
    {"....#####....", "..#########..", ".####.#.#.##.", ".####.#.#.##.", "#####.#.#.###", "#############", "#######...###", ".#####.#####.", ".###########.", "..#########..", "...#######..."},
    {"....#.#.#....", "..#.#.#.#....", "..#.#.#.#....", "..#.#.#.#....", "..#######..##", "..#######.##.", "..##########.", "..#########..", "...#######...", "...######....", "....####....."},
    {"##.........##", ".##.......##.", "..##.....##..", "...##...##...", "....##.##....", ".....###.....", "....##.##....", "..####.####..", ".##..#.#..##.", ".##..#.#..##.", "..###...###.."},
};
constexpr uint8_t DUEL_COLOUR[3][3] = {{16, 6, 0}, {0, 10, 16}, {14, 0, 9}};
constexpr uint8_t DUEL_WIN[3] = {9, 16, 0}, DUEL_LOSE[3] = {16, 1, 0}, DUEL_DRAW[3] = {12, 9, 0};
inline void duel_hand(BadgeGrb grb, int choice, int x0, int y0, float light, bool dim = false) {
  uint8_t c[3];
  badge_colour(dim ? 0.2f * light : light, DUEL_COLOUR[choice - 1], c);
  for (int y = 0; y < 11; y++)
    for (int x = 0; x < 13; x++)
      if (DUEL_ART[choice - 1][y][x] == '#' && x + x0 >= 0 && x + x0 < LED_W) led_set(grb, x + x0, y + y0, c);
}

inline void duel_draw(DuelApp &a, BadgeFrame &f, BadgeGrb grb) {
  const Link &l = *f.link;
  char s[16];
  memset(grb, 0, sizeof(BadgeGrb));
  switch (a.me.phase) {
    case DU_FIND: {
      bool here = link_same(l);
      kao_pose(a.kao, here ? KF_HAPPY : KF_CALM, 30, 0.8f, f, grb);
      badge_centre(grb, 1, "DUEL", DUEL_WIN, f.light);
      if (a.left && a.t < 3) badge_centre(grb, 50, "LEFT", DUEL_LOSE, f.light);
      else badge_centre(grb, 50, here ? link_name(l) : "SEARCH", here ? DUEL_DRAW : RADAR_GREY, f.light, a.clock);
      if (here && fmodf(a.clock, 1) < 0.65f) badge_centre(grb, 58, "BUMP ME", DUEL_WIN, f.light);
      else if (!here) snprintf(s, sizeof s, "WINS %u", *f.best), badge_centre(grb, 58, s, RADAR_GREY, f.light);
      break;
    }
    case DU_PICK: {  // the three hands, each beside its button
      for (int c = 1; c <= 3; c++) duel_hand(grb, c, a.mine == c ? 22 + (int)roundf(sinf(a.clock * 12)) : 25, 5 + 22 * (c - 1), f.light, a.mine && a.mine != c);
      uint8_t c[3];
      badge_colour(f.light, RADAR_GREY, c);
      snprintf(s, sizeof s, "%u-%u", a.wins, a.losses), badge_text(grb, 2, 7, s, c);
      if (a.mine) snprintf(s, sizeof s, "WAIT");
      else snprintf(s, sizeof s, "%d", (int)ceilf(fmaxf(DUEL_PICK_S - a.t, 0))), badge_colour(f.light, DUEL_DRAW, c);
      badge_text(grb, a.mine ? 2 : 8, 29, s, c);
      break;
    }
    case DU_SHOWN: {  // the other's comes from above, this badge's from below; they meet
      float in = fminf(a.t / 0.35f, 1), hit = a.t > 0.35f && a.t < 0.6f ? 2 * sinf(a.t * 60) : 0;
      int won = a.cheat ? 1 : duel_beats(a.mine, a.theirs);
      bool blink = a.t > 0.8f && fmodf(a.t, 0.4f) > 0.25f;
      badge_centre(grb, 1, link_name(l), RADAR_GREY, f.light, a.t);
      if (a.theirs <= DU_SCISSORS) duel_hand(grb, a.theirs, 13 + (int)hit, (int)(8 + 6 * in), f.light, won > 0 && blink);
      duel_hand(grb, a.mine, 13 - (int)hit, (int)(46 - 6 * in), f.light, won < 0 && blink);
      if (a.t > 0.6f) badge_centre(grb, 30, a.cheat ? "CHEATER" : won > 0 ? "WIN" : won < 0 ? "LOSE" : "DRAW", won > 0 ? DUEL_WIN : won < 0 ? DUEL_LOSE : DUEL_DRAW, f.light);
      snprintf(s, sizeof s, "%u-%u", a.wins, a.losses), badge_centre(grb, 57, s, RADAR_GREY, f.light);
      break;
    }
    case DU_OVER: {
      bool won = a.wins == DUEL_WINS;
      kao_pose(a.kao, won ? KF_HAPPY : a.t < 3 ? KF_PANIC : KF_SAD, 40, 0.9f, f, grb);
      badge_centre(grb, 1, won ? "YOU WIN" : "YOU LOSE", won ? DUEL_WIN : DUEL_LOSE, f.light);
      snprintf(s, sizeof s, "%u-%u", a.wins, a.losses), badge_centre(grb, 58, s, RADAR_GREY, f.light);
      break;
    }
  }
}

inline void duel_app_start(void *state, uint32_t seed) {
  DuelApp &a = *(DuelApp *)state;
  kaomoji_app_start(&a.kao, seed);
  a.rng = seed, a.middle = true;
}

inline void duel_app_frame(void *state, BadgeFrame &f, BadgeGrb grb) {
  DuelApp &a = *(DuelApp *)state;
  if (!f.link) memset(grb, 0, sizeof(BadgeGrb));
  if (link_missing(f, grb)) return;
  a.t += f.dt, a.clock += f.dt;
  duel_play(a, f);
  a.middle = f.held & BADGE_MIDDLE;
  memcpy(f.link->out.data, &a.me, sizeof a.me);
  duel_draw(a, f, grb);
}

constexpr BadgeApp APP_DUEL = {"DUEL", BADGE_PLAY, sizeof(DuelApp), true, duel_app_start, duel_app_frame, false, LINK_DUEL};
