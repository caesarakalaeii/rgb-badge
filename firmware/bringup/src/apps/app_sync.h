// Sync: a light show that badges near each other do together. They run on one
// clock (link.h: the one furthest ahead wins), so the pictures fall into step
// by themselves, and side by side they are one picture twice as wide. A
// change on one badge spreads to the other: top is the next pattern, middle
// the next colours, bottom swaps which badge is the left half. A badge alone
// does the show by itself.
#pragma once
#include "apps/app_kaomoji.h"
#include "apps/app_radar.h"

enum : uint8_t { SY_FIREFLY, SY_WAVE, SY_COMET, SY_COUNT };
struct SyncData {
  uint8_t rev, pattern, theme, swap;  // rev goes up by one with every change: the newer one wins
};
constexpr float SYNC_JOINED_S = 2;
struct SyncApp {
  SyncData me;
  float joined;  // seconds left of the flash when another badge joins
  bool was;
};

inline void sync_app_frame(void *state, BadgeFrame &f, BadgeGrb grb) {
  SyncApp &a = *(SyncApp *)state;
  memset(grb, 0, sizeof(BadgeGrb));
  if (link_missing(f, grb)) return;
  Link &l = *f.link;
  bool both = link_same(l);
  if (both) {
    SyncData d;
    memcpy(&d, l.in.data, sizeof d);
    int8_t newer = (int8_t)(d.rev - a.me.rev);
    if ((newer > 0 || (!newer && l.in.id < l.id)) && d.pattern < SY_COUNT && d.theme < KAO_THEMES) a.me = d, a.me.swap = d.swap & 1;
  }
  if (f.pressed) a.me.rev++;
  if (f.pressed & BADGE_TOP) a.me.pattern = (a.me.pattern + 1) % SY_COUNT;
  if (f.pressed & BADGE_MIDDLE) a.me.theme = (a.me.theme + 1) % KAO_THEMES;
  if (f.pressed & BADGE_BOTTOM) a.me.swap ^= 1;
  memcpy(l.out.data, &a.me, sizeof a.me);
  if (both && !a.was) a.joined = SYNC_JOINED_S;
  a.was = both, a.joined = fmaxf(0, a.joined - f.dt);

  // This badge's part of the picture: all of it, or its left or right half.
  int wide = both ? 2 * LED_W : LED_W, x0 = both && (l.id < l.in.id) == (bool)a.me.swap ? LED_W : 0;
  uint32_t clock = link_clock(l);
  float t = (clock % 3600000) * 0.001f;
  const uint8_t(*theme)[3] = KAO_THEME[a.me.theme];
  float ink[3], accent[3];
  for (int c = 0; c < 3; c++) ink[c] = theme[0][c], accent[c] = theme[1][c];
  if (!(theme[0][0] | theme[0][1] | theme[0][2]))  // the rainbow: one colour after the other
    for (int c = 0; c < 3; c++) ink[c] = 14 * badge_clamp(fabsf(fmodf(t * 0.5f + 2.0f * c, 6) - 3) - 1, 0, 1);
  // The comet flies from end to end and back, on a sine up and down.
  float run = fmodf(t / (both ? 3.2f : 1.8f), 2), cx = (run < 1 ? run : 2 - run) * (wide - 1), dir = run < 1 ? 1 : -1;
  for (int y = 0; y < LED_H; y++)
    for (int x = 0; x < LED_W; x++) {
      float px = x0 + x + 0.5f, py = y + 0.5f, k = 0, k2 = 0;
      if (a.me.pattern == SY_FIREFLY) {  // a flash that spreads and fades, every two seconds
        float u = fmodf(t, 2), d = hypotf(px - wide * 0.5f, py - LED_H * 0.5f);
        k = fmaxf(0, 1 - fabsf(d - 34 * u) / 5) * fmaxf(0, 1 - u / 1.6f), k2 = fmaxf(0, 1 - d / 7) * expf(-4 * u);
      } else if (a.me.pattern == SY_WAVE) {  // two waves that cross
        k = fmaxf(0, sinf(px * 0.16f + py * 0.05f - 3 * t) * 3 - 2), k2 = fmaxf(0, sinf(px * 0.08f - py * 0.2f + 2 * t) * 4 - 3.2f);
      } else {
        float behind = (cx - px) * dir, cy = LED_H * 0.5f + 20 * sinf(t * 1.9f - fmaxf(behind, 0) * 0.06f);
        float d = hypotf(fmaxf(-behind, 0), py - cy);
        k = fmaxf(0, 1 - d / 3.5f) * (behind > 0 ? fmaxf(0, 1 - behind / 26) : 1), k2 = fmaxf(0, 1 - hypotf(px - cx, py - cy) / 3);
      }
      if (k > 0) badge_add(grb, x, y, ink, k * f.light);
      if (k2 > 0) badge_add(grb, x, y, accent, k2 * f.light);
    }
  if (a.joined > 0) badge_centre(grb, 29, link_name(l), theme[1], f.light, SYNC_JOINED_S - a.joined);
}

constexpr BadgeApp APP_SYNC = {"SYNC", BADGE_SHOW, sizeof(SyncApp), true, nullptr, sync_app_frame, false, LINK_SYNC};
