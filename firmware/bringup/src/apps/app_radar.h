// Radar: the other badge, how near it is by its signal, and what it says about itself.
// It greets a badge that comes into range. The middle button changes between
// the picture and the numbers.
#pragma once
#include "core/badge_app.h"
#include "core/link.h"

constexpr float RADAR_HELLO_S = 3, RADAR_X = 20, RADAR_Y = 28, RADAR_R = 18;
constexpr uint8_t RADAR_COLOUR[4][3] = {{9, 16, 0}, {16, 11, 0}, {16, 5, 0}, {8, 1, 0}};  // by zone, near to far
constexpr uint8_t RADAR_GREY[3] = {5, 5, 5}, RADAR_DIM[3] = {0, 3, 1};

struct RadarApp {
  float t, hello;     // seconds: since the start, left of the greeting
  float show;         // the ring's radius, gliding
  bool numbers, was;  // the page; the other badge was here at the last frame
};

inline void badge_centre(BadgeGrb grb, int y, const char *s, const uint8_t rgb[3], float light) {
  uint8_t c[3];
  badge_colour(light, rgb, c);
  badge_text(grb, (LED_W - badge_text_width(s)) / 2, y, s, c);
}

// What every app with a link shows without one: in the simulator, or if the radio did not start.
inline bool link_missing(const BadgeFrame &f, BadgeGrb grb) {
  if (f.link) return false;
  badge_centre(grb, 26, "NO", RADAR_GREY, f.light);
  badge_centre(grb, 34, "RADIO", RADAR_GREY, f.light);
  return true;
}

inline void radar_ring(BadgeGrb grb, float r, float thick, const uint8_t rgb[3], float k) {
  const float c[3] = {(float)rgb[0], (float)rgb[1], (float)rgb[2]};
  for (int y = 0; y < LED_H; y++)
    for (int x = 0; x < LED_W; x++) badge_add(grb, x, y, c, k * fminf(1, thick - fabsf(hypotf(x + 0.5f - RADAR_X, y + 0.5f - RADAR_Y) - r)));
}

inline void radar_picture(const RadarApp &a, const Link &l, float light, BadgeGrb grb) {
  char s[16];
  for (int r = 6; r <= RADAR_R; r += 6) radar_ring(grb, r, 0.7f, RADAR_DIM, light);
  float angle = a.t * 2.5f;
  for (int k = 0; k < 14; k++) {  // the beam, and its fading trail
    const float green[3] = {1, 9, 3};
    float c = cosf(angle - 0.05f * k), n = sinf(angle - 0.05f * k);
    for (int r = 1; r < RADAR_R; r++) badge_add(grb, (int)(RADAR_X + r * c), (int)(RADAR_Y + r * n), green, light * 0.35f * (1 - k / 14.0f));
  }
  if (!link_here(l)) {
    badge_centre(grb, 1, l.out.name, RADAR_GREY, light);
    if (fmodf(a.t, 1) < 0.6f) badge_centre(grb, 54, "SEARCH", RADAR_GREY, light);
    return;
  }
  // The radio knows how near, not where: the other badge is a ring.
  const uint8_t *c = RADAR_COLOUR[l.zone];
  radar_ring(grb, a.show, 1.4f + 0.4f * sinf(a.t * 6), c, light);
  badge_centre(grb, 1, link_name(l), c, light);
  badge_centre(grb, 50, LINK_ZONES[l.zone], c, light);
  int trend = link_trend(l);
  snprintf(s, sizeof s, "%dDB%s", (int)l.rssi, trend > 0 ? " +" : trend < 0 ? " -" : "");
  badge_centre(grb, 58, s, RADAR_GREY, light);
}

inline void radar_row(BadgeGrb grb, int row, const char *name, const char *value, const uint8_t rgb[3], float light) {
  uint8_t c[3];
  badge_colour(light, RADAR_GREY, c);
  badge_text(grb, 0, 1 + 7 * row, name, c);
  badge_colour(light, rgb, c);
  badge_text(grb, LED_W - badge_text_width(value), 1 + 7 * row, value, c);
}

inline void radar_numbers(const Link &l, float light, BadgeGrb grb) {
  static const char *const APPS[] = {"-", "RADAR", "DUEL", "SYNC", "TAG"};
  const LinkPacket &p = l.in;
  const uint8_t *c = RADAR_COLOUR[l.zone];
  char s[16];
  if (!link_here(l)) return badge_centre(grb, 30, "NOBODY", RADAR_GREY, light);
  badge_centre(grb, 1, link_name(l), c, light);
  radar_row(grb, 1, "ZONE", LINK_ZONES[l.zone], c, light);
  snprintf(s, sizeof s, "%d", (int)l.rssi), radar_row(grb, 2, "HEAR", s, c, light);  // this badge hears the other, dBm
  snprintf(s, sizeof s, "%d", p.to == l.id ? p.heard : 0), radar_row(grb, 3, "HEARD", s, c, light);  // and is heard
  snprintf(s, sizeof s, "%u", p.motion), radar_row(grb, 4, "MOVE", s, c, light);
  snprintf(s, sizeof s, "%uC", p.temp), radar_row(grb, 5, "TEMP", s, c, light);
  snprintf(s, sizeof s, "%uV", p.volts), radar_row(grb, 6, "USB", s, c, light);
  snprintf(s, sizeof s, "%uW", p.watts), radar_row(grb, 7, "LEDS", s, c, light);
  radar_row(grb, 8, "APP", p.app < sizeof APPS / sizeof *APPS ? APPS[p.app] : "?", c, light);
}

inline void radar_app_frame(void *state, BadgeFrame &f, BadgeGrb grb) {
  RadarApp &a = *(RadarApp *)state;
  memset(grb, 0, sizeof(BadgeGrb));
  if (link_missing(f, grb)) return;
  Link &l = *f.link;
  a.t += f.dt, a.hello = fmaxf(0, a.hello - f.dt);
  if (f.pressed & BADGE_MIDDLE) a.numbers = !a.numbers;
  bool here = link_here(l);
  if (here && !a.was) a.hello = RADAR_HELLO_S;
  if (!here) a.hello = 0;
  a.was = here;
  float want = badge_clamp(3 + (-30 - l.rssi) * 0.3f, 3, RADAR_R);  // -30 dBm at the middle, -80 at the edge
  a.show += (want - a.show) * fminf(1, 4 * f.dt);
  if (a.hello > 0) {
    for (int k = 0; k < 3; k++) radar_ring(grb, 20 + fmodf(a.t * 12 + 8 * k, 24), 2, RADAR_COLOUR[k], 0.5f * f.light);  // outside the words
    badge_centre(grb, 20, "HELLO", RADAR_COLOUR[0], f.light);
    badge_centre(grb, 31, link_name(l), RADAR_COLOUR[1], f.light);
  } else if (a.numbers) {
    radar_numbers(l, f.light, grb);
  } else {
    radar_picture(a, l, f.light, grb);
  }
}

constexpr BadgeApp APP_RADAR = {"RADAR", BADGE_SHOW, sizeof(RadarApp), true, nullptr, radar_app_frame, false, LINK_RADAR};
