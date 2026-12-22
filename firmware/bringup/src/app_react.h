// Reaction: wait while the field glows dim red, press the moment it lights
// up. Two players, one button each: the top button plays the top half, the
// bottom button the bottom half. A press before the light is a false start
// and gives the round away; the first to win three rounds wins the match.
// With one player (the middle button on the start screen switches) the whole
// screen is theirs, either button plays, and the best time is kept. The
// middle button goes back to the start screen from anywhere.
#pragma once
#include <stdio.h>
#include "badge_app.h"

enum : uint8_t { REACT_START, REACT_WAIT, REACT_GO, REACT_SHOW, REACT_OVER };
constexpr float REACT_WAIT_MIN = 1.5f, REACT_WAIT_MAX = 5;  // the dim wait before the light, seconds
constexpr float REACT_SLOW_S = 3;    // nobody pressed this long after the light: they have gone
constexpr float REACT_SHOW_S = 2.5f; // a round's result stays this long, then the next round begins
constexpr float REACT_LOCK_S = 1;    // after a match, presses this soon are the last round's mashing
constexpr int REACT_WINS = 3;
// Colours of LED levels at f.light 1: the players (lime on top, cyan below), their half
// when it lights up, the wait and its word, a false start, a loser's time.
constexpr uint8_t REACT_COLOUR[2][3] = {{9, 16, 0}, {0, 10, 16}}, REACT_FILL[2][3] = {{4, 8, 0}, {0, 5, 8}};
constexpr uint8_t REACT_DIM[3] = {2, 0, 0}, REACT_WAITING[3] = {6, 0, 0}, REACT_RED[3] = {16, 2, 0}, REACT_GREY[3] = {5, 5, 5}, REACT_BLACK[3] = {0, 0, 0};

struct ReactApp {
  uint8_t phase;
  bool solo;       // one player
  bool flat;       // lying on a table: the top half turns round to face its player across it
  bool record;     // the time just shown is a new best
  float t;         // seconds in this phase
  float lit;       // seconds since the light came on
  float wait;      // how long this round's wait lasts
  uint16_t ms[2];  // the players' times in this round, 0 for none yet
  bool early[2];   // pressed before the light
  int8_t winner;   // of this round: 0 the top player, 1 the bottom one, -1 nobody
  uint8_t wins[2];
  uint32_t rng;
};

inline void react_app_start(void *state, uint32_t seed) { ((ReactApp *)state)->rng = seed | 1; }

inline void react_round(ReactApp &a) {
  a.rng ^= a.rng << 13, a.rng ^= a.rng >> 17, a.rng ^= a.rng << 5;
  a.wait = REACT_WAIT_MIN + (REACT_WAIT_MAX - REACT_WAIT_MIN) * (a.rng >> 8) / 16777216.0f;
  a.phase = REACT_WAIT, a.t = a.lit = 0, a.winner = -1, a.record = false;
  a.ms[0] = a.ms[1] = 0, a.early[0] = a.early[1] = false;
}

inline uint16_t react_ms(float s) { return s < 9.999f ? (uint16_t)(s * 1000 + 0.5f) : 9999; }

// Where a half is drawn: rows top .. top+h-1, turned round if flip.
struct ReactPen {
  uint8_t (*grb)[LANE_LEDS * 3];
  int top, h;
  bool flip;
  float light;
};

inline void react_dot(const ReactPen &p, int x, int y, const uint8_t c[3]) {
  if (x < 0 || x >= LED_W || y < 0 || y >= p.h) return;
  if (p.flip) x = LED_W - 1 - x, y = p.h - 1 - y;
  led_set(p.grb, x, p.top + y, c);
}

// The whole half in a colour, k times as bright: no minimum, so it can fade out.
inline void react_fill(const ReactPen &p, const uint8_t rgb[3], float k) {
  uint8_t c[3];
  for (int i = 0; i < 3; i++) c[i] = (uint8_t)(rgb[i] * k * p.light + 0.5f);
  if (c[0] | c[1] | c[2])
    for (int y = 0; y < p.h; y++)
      for (int x = 0; x < LED_W; x++) react_dot(p, x, y, c);
}

// Text centred across, its top at y, every dot of the font scale LEDs square.
inline void react_text(const ReactPen &p, int y, const char *s, int scale, const uint8_t rgb[3]) {
  uint8_t c[3];
  badge_colour(p.light, rgb, c);
  int x0 = (LED_W - badge_text_width(s) * scale) / 2;
  for (int i = 0; s[i]; i++)
    for (int row = 0; row < 5 * scale; row++)
      for (int col = 0; col < 3 * scale; col++)
        if (badge_glyph(s[i]) >> 3 * (4 - row / scale) & 4 >> col / scale) react_dot(p, x0 + 4 * scale * i + col, y + row, c);
}

// A time in ms, as large as it fits.
inline void react_number(const ReactPen &p, int y, unsigned ms, const uint8_t rgb[3]) {
  char s[6];
  snprintf(s, sizeof s, "%u", ms);
  react_text(p, ms > 999 ? y + 3 : y, s, ms > 999 ? 2 : 3, rgb);
}

// Rounds won, as three marks along the bottom of the half; the newest one blinks for a moment.
inline void react_pips(const ReactPen &p, int wins, int player, bool fresh, float t, bool cut) {
  static const uint8_t NONE[3] = {1, 1, 1};
  uint8_t on[3], off[3];
  badge_colour(p.light, cut ? REACT_BLACK : REACT_COLOUR[player], on);
  badge_colour(p.light, cut ? REACT_BLACK : NONE, off);
  for (int i = 0; i < REACT_WINS; i++) {
    bool won = i < wins && !(fresh && i == wins - 1 && t < 0.8f && fmodf(t, 0.2f) < 0.1f);
    for (int y = p.h - 5; y < p.h - 2; y++)
      for (int x = 0; x < 4; x++) react_dot(p, 11 + 7 * i + x, y, won ? on : off);
  }
}

// One player's half (or, alone, the whole screen).
inline void react_draw(const ReactApp &a, const ReactPen &p, int me, uint16_t best) {
  int mid = a.solo ? 14 : 3;  // where the big text goes
  switch (a.phase) {
    case REACT_START:
      react_text(p, mid, a.solo ? "1P" : me ? "P2" : "P1", 3, REACT_COLOUR[me]);
      if (fmodf(a.t, 1) < 0.6f) react_text(p, mid + 18, "PRESS", 1, REACT_GREY);
      if (a.solo && best) {
        react_text(p, 42, "BEST", 1, REACT_GREY);
        react_number(p, 48, best, REACT_GREY);
      }
      return;
    case REACT_WAIT:
      react_fill(p, REACT_DIM, 1);
      react_text(p, mid + 5, "WAIT", 1, REACT_WAITING);
      break;
    case REACT_GO:
      react_fill(p, REACT_FILL[me], 1);
      break;
    case REACT_SHOW: {
      if (a.winner == me) react_fill(p, REACT_FILL[me], fmaxf(1 - a.t / 0.4f, 0));  // the light fades
      const uint8_t *c = a.winner == me ? REACT_COLOUR[me] : REACT_GREY;
      if (a.early[me]) {
        react_text(p, mid + 3, "EARLY", 2, REACT_RED);
      } else if (a.ms[me]) {  // the winner's time counts up
        react_number(p, mid, a.winner == me ? (unsigned)(a.ms[me] * fminf(a.t / 0.3f, 1)) : a.ms[me], c);
        react_text(p, mid + 17, "MS", 1, c);
      } else if (a.winner == me) {
        react_text(p, mid, "+1", 3, c);  // the other started too soon
      }
      if (a.solo && !a.early[0]) {
        if (!a.record || fmodf(a.t, 0.5f) < 0.35f) react_text(p, 42, a.record ? "NEW BEST" : "BEST", 1, a.record ? REACT_COLOUR[0] : REACT_GREY);
        react_number(p, 48, best, a.record ? REACT_COLOUR[0] : REACT_GREY);
      }
      break;
    }
    case REACT_OVER: {
      bool won = a.wins[me] >= REACT_WINS;
      if (won) {
        react_fill(p, REACT_FILL[me], fmaxf(1 - a.t / 0.6f, 0));
        if (fmodf(a.t, 0.8f) < 0.6f) react_text(p, mid, "WIN", 3, REACT_COLOUR[me]);
      } else {
        react_text(p, mid + 3, "LOSE", 2, REACT_GREY);
      }
      break;
    }
  }
  if (!a.solo) react_pips(p, a.wins[me], me, a.phase == REACT_SHOW && a.winner == me, a.t, a.phase == REACT_GO);
}

inline void react_app_frame(void *state, BadgeFrame &f, BadgeGrb grb) {
  ReactApp &a = *(ReactApp *)state;
  a.t += f.dt;
  float z = fabsf(f.acc[2]);
  a.flat = z > 0.85f || (a.flat && z > 0.6f);
  bool hit[2] = {(f.pressed & BADGE_TOP) != 0, (f.pressed & BADGE_BOTTOM) != 0};
  if (a.solo) hit[0] = hit[0] || hit[1], hit[1] = false;
  bool any = hit[0] || hit[1];
  if (f.pressed & BADGE_MIDDLE) {
    if (a.phase == REACT_START) a.solo = !a.solo;
    a.phase = REACT_START, a.t = 0, any = false;
  }
  switch (a.phase) {
    case REACT_START:
      if (any) a.wins[0] = a.wins[1] = 0, react_round(a);
      break;
    case REACT_WAIT:
      if (any) {  // too soon: the other player takes the round
        a.early[0] = hit[0], a.early[1] = hit[1];
        a.winner = a.solo || (hit[0] && hit[1]) ? -1 : hit[0] ? 1 : 0;
        if (a.winner >= 0) a.wins[a.winner]++;
        a.phase = REACT_SHOW, a.t = 0;
      } else if (a.t >= a.wait) {
        a.phase = REACT_GO, a.t = a.lit = 0;
      }
      break;
    case REACT_GO:
      a.lit += f.dt;
      if (any) {
        for (int p = 0; p < 2; p++)
          if (hit[p]) a.ms[p] = react_ms(a.lit);
        a.winner = hit[0] && hit[1] ? -1 : hit[0] ? 0 : 1;
        if (a.winner >= 0) a.wins[a.winner]++;
        if (a.solo && (!*f.best || a.ms[0] < *f.best)) *f.best = a.ms[0], a.record = true;
        a.phase = REACT_SHOW, a.t = 0;
      } else if (a.lit > REACT_SLOW_S) {
        a.phase = REACT_START, a.t = 0;
      }
      break;
    case REACT_SHOW:
      a.lit += f.dt;
      for (int p = 0; p < 2; p++)  // the slower player still learns their time
        if (hit[p] && !a.ms[p] && a.winner >= 0 && !a.early[0] && !a.early[1]) a.ms[p] = react_ms(a.lit);
      if (a.t >= REACT_SHOW_S) {
        if (!a.solo && (a.wins[0] >= REACT_WINS || a.wins[1] >= REACT_WINS)) a.phase = REACT_OVER, a.t = 0;
        else react_round(a);
      }
      break;
    case REACT_OVER:
      if (any && a.t > REACT_LOCK_S) a.wins[0] = a.wins[1] = 0, react_round(a);
      break;
  }

  memset(grb, 0, sizeof(BadgeGrb));
  if (a.solo) {
    react_draw(a, {grb, 0, LED_H, false, f.light}, 0, *f.best);
  } else {
    react_draw(a, {grb, 0, LED_H / 2, a.flat, f.light}, 0, *f.best);
    react_draw(a, {grb, LED_H / 2, LED_H / 2, false, f.light}, 1, *f.best);
  }
}

constexpr BadgeApp APP_REACT = {"REACT", BADGE_PLAY, sizeof(ReactApp), true, react_app_start, react_app_frame};
