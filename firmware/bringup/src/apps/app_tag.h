// Tag: one badge is it and hunts the other; close enough to touch, and it is
// the other way round. After a minute the badge that was it for less time
// has won. Knock the badges together, or press both middle buttons, to
// start. The badge with the lower id runs the game and sends how it stands;
// the other one shows that.
#pragma once
#include "apps/app_kaomoji.h"
#include "apps/app_radar.h"

enum : uint8_t { TG_READY, TG_RUN, TG_OVER };
constexpr float TAG_S = 60, TAG_SAFE_S = 5, TAG_OVER_S = 8;  // a game; nobody can be tagged at the start and after a tag; the result
struct TagData {
  uint8_t phase, it, left, safe;  // it: 1 if the badge with the lower id is it; left and safe in seconds
  uint8_t low[2], high[2];        // how long each was it, tenths of a second, low byte first
};
struct TagApp {
  KaoApp kao;
  float t, clock, safe, was_it[2];  // was_it: the lower id's time and the higher's, only on the badge that runs the game
  float flash, alone;
  bool apart, counted;  // they have been apart since the last tag; this result is in *best
  uint32_t rng;
  TagData me;
};

inline void tag_play(TagApp &a, BadgeFrame &f) {
  Link &l = *f.link;
  TagData d = {};
  if (link_same(l)) memcpy(&d, l.in.data, sizeof d);
  uint8_t was = a.me.it, phase = a.me.phase;
  if (!link_here(l)) {  // the other badge is off, or out of range: no game
    a.me = {}, l.hold = false;
  } else if (l.id > l.in.id) {
    if (d.phase == TG_READY || d.phase > TG_OVER) a.me = {}, l.hold = false;
    else if (a.me.phase != TG_READY || (d.phase == TG_RUN && link_asked(l))) a.me = d, l.hold = true;
  } else if (a.me.phase == TG_READY) {
    if (link_agreed(l)) {
      a.me = {}, a.me.phase = TG_RUN, a.me.it = badge_random(a.rng) < 0.5f;
      a.t = a.was_it[0] = a.was_it[1] = a.alone = 0, a.safe = TAG_SAFE_S, a.apart = false, l.hold = true;
    }
  } else if (a.me.phase == TG_RUN) {
    a.t += f.dt, a.safe = fmaxf(0, a.safe - f.dt);
    a.alone = d.phase == TG_READY ? a.alone + f.dt : 0;
    if (a.safe == 0) a.was_it[!a.me.it] += f.dt;
    a.apart |= l.zone != LZ_TOUCH;
    if (a.safe == 0 && a.apart && l.zone == LZ_TOUCH) a.me.it ^= 1, a.safe = TAG_SAFE_S, a.apart = false;
    if (a.t > TAG_S) a.me.phase = TG_OVER, a.t = 0;
    if (a.alone > 4) a.me = {}, l.hold = false;  // it is not playing
  } else if ((a.t += f.dt) > TAG_OVER_S) {
    a.me = {}, l.hold = false;
  }
  if (l.id < l.in.id && a.me.phase != TG_READY) {
    unsigned low = (unsigned)(a.was_it[0] * 10), high = (unsigned)(a.was_it[1] * 10);
    a.me.left = a.me.phase == TG_RUN ? (uint8_t)ceilf(fmaxf(0, TAG_S - a.t)) : 0, a.me.safe = (uint8_t)ceilf(a.safe);
    a.me.low[0] = (uint8_t)low, a.me.low[1] = (uint8_t)(low >> 8), a.me.high[0] = (uint8_t)high, a.me.high[1] = (uint8_t)(high >> 8);
  }
  if (a.me.phase == TG_RUN && (phase != TG_RUN || was != a.me.it)) a.flash = 0.8f;
}

inline void tag_draw(TagApp &a, BadgeFrame &f, BadgeGrb grb) {
  static const uint8_t RED[3] = {16, 1, 0}, GREEN[3] = {4, 16, 0}, AMBER[3] = {16, 8, 0};
  const Link &l = *f.link;
  bool lower = l.id < l.in.id, it = (a.me.it == 1) == lower;
  char s[16];
  if (a.me.phase == TG_READY) {
    bool here = link_same(l);
    a.counted = false;
    kao_pose(a.kao, here ? KF_SMILE : KF_CALM, 30, 0.8f, f, grb);
    badge_centre(grb, 1, "TAG", AMBER, f.light);
    badge_centre(grb, 50, here ? link_name(l) : "SEARCH", here ? AMBER : RADAR_GREY, f.light, a.clock);
    if (here && fmodf(a.clock, 1) < 0.65f) badge_centre(grb, 58, "BUMP ME", GREEN, f.light);
    else if (!here) snprintf(s, sizeof s, "WINS %u", *f.best), badge_centre(grb, 58, s, RADAR_GREY, f.light);
  } else if (a.me.phase == TG_RUN) {
    bool near = l.zone <= LZ_CLOSE;
    kao_pose(a.kao, a.me.safe ? (it ? KF_DIZZY : KF_SMILE) : it ? KF_GRUMPY : near ? KF_SHOCK : KF_CUTE, 34, 0.8f, f, grb);
    badge_centre(grb, 1, a.me.safe ? (it ? "WAIT" : "RUN!") : it ? "CATCH!" : "HIDE!", it ? RED : GREEN, f.light);
    snprintf(s, sizeof s, "%u", a.me.safe ? a.me.safe : a.me.left);
    badge_centre(grb, 58, s, a.me.safe ? AMBER : RADAR_GREY, f.light);
    // The nearer the other badge, the longer the bar: a hunter's nose, and a warning.
    float k = badge_clamp((l.rssi + 85) / (LINK_ZONE_DBM[LZ_TOUCH] + 85), 0, 1);
    uint8_t c[3];
    badge_colour(f.light, it ? RED : k > 0.75f && fmodf(a.clock, 0.3f) < 0.15f ? RED : AMBER, c);
    for (int x = 0; x < (int)(LED_W * k + 0.5f); x++) led_set(grb, x, 54, c), led_set(grb, x, 55, c);
    if (a.flash > 0)
      for (int y = 0; y < LED_H; y++)
        for (int x = 0; x < LED_W; x++)
          if (x < 2 || y < 2 || x >= LED_W - 2 || y >= LED_H - 2) badge_colour(f.light, it ? RED : GREEN, c), led_set(grb, x, y, c);
  } else {
    int low = a.me.low[0] | a.me.low[1] << 8, high = a.me.high[0] | a.me.high[1] << 8, mine = lower ? low : high, theirs = lower ? high : low;
    bool won = mine < theirs;
    if (!a.counted) a.counted = true, *f.best += won && *f.best < 65535;
    kao_pose(a.kao, won ? KF_HAPPY : mine == theirs ? KF_CALM : KF_SAD, 36, 0.8f, f, grb);
    badge_centre(grb, 1, won ? "YOU WIN" : mine == theirs ? "DRAW" : "YOU LOSE", won ? GREEN : mine == theirs ? AMBER : RED, f.light);
    snprintf(s, sizeof s, "%d:%d", mine / 10, theirs / 10);  // seconds as it: this badge, the other
    badge_centre(grb, 58, s, RADAR_GREY, f.light);
  }
}

inline void tag_app_start(void *state, uint32_t seed) {
  TagApp &a = *(TagApp *)state;
  kaomoji_app_start(&a.kao, seed);
  a.rng = seed;
}

inline void tag_app_frame(void *state, BadgeFrame &f, BadgeGrb grb) {
  TagApp &a = *(TagApp *)state;
  if (!f.link) memset(grb, 0, sizeof(BadgeGrb));
  if (link_missing(f, grb)) return;
  a.clock += f.dt, a.flash = fmaxf(0, a.flash - f.dt);
  tag_play(a, f);
  memcpy(f.link->out.data, &a.me, sizeof a.me);
  tag_draw(a, f, grb);
}

constexpr BadgeApp APP_TAG = {"TAG", BADGE_PLAY, sizeof(TagApp), true, tag_app_start, tag_app_frame, false, LINK_TAG};
